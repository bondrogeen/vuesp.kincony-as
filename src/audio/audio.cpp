#include "./audio.h"

#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <driver/i2s.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../config/ConfigStore.h"
#include "../const/features.h"
#include "../files/storage.h"
#include "../storage/sd_manager.h"
#include "../utils/log.h"
#include "./audio_ring.h"
#include "./mp3_source.h"
#include "./pcm.h"
#include "./wav.h"
#if VUESP_SCRIPT
#include "../runner/bytecode/BytecodeService.h"
#endif

// INMP441 microphone on I2S0 RX: WS 3, SCK 2, SD 4.
static const uint8_t kMicWsPin = 3;
static const uint8_t kMicSckPin = 2;
static const uint8_t kMicSdPin = 4;

// MAX98357A amplifier on I2S1 TX: LRC 6, BCLK 7, DIN 8.
// GPIO5/SD_MODE is not driven, as in the official KinCony example.
static const uint8_t kAmpLrcPin = 6;
static const uint8_t kAmpBclkPin = 7;
static const uint8_t kAmpDinPin = 8;

static const uint32_t kSampleRate = 16000;
static const uint16_t kMicChunkFrames = 256;
static const uint32_t kMicReadTimeoutMs = 100;
static const float kPi = 3.14159265358979323846f;

// I2S0 RX (INMP441) DMA: 8 descriptors x 512 frames (32-bit) = 4096 frames
// = 256 ms at 16 kHz. The audio_in task owns I2S0 RX exclusively.
static const uint8_t kRxDmaBufCount = 8;
static const uint16_t kRxDmaBufLen = 512;

// I2S1 TX (MAX98357A) DMA: 8 descriptors x 512 frames. The audio task owns
// I2S1 exclusively; the main/async tasks never call i2s_write on I2S1.
static const uint8_t kTxDmaBufCount = 8;
static const uint16_t kTxDmaBufLen = 512;
static const uint16_t kOutChunkFrames = 512;
static const uint16_t kSourceChunkFrames = 2048;
static const uint16_t kBeepChunkFrames = 512;
static const uint8_t kAudioTaskIdleMs = 10;
static const uint32_t kI2sWriteTimeoutMs = 100;
static const size_t kAudioRingPreferredBytes = 256u * 1024u;
static const size_t kAudioRingSdramFallbackBytes = 128u * 1024u;
static const size_t kAudioRingInternalFallbackBytes = 64u * 1024u;
static const size_t kAudioRingHighWaterBytes = 64u * 1024u;
static const size_t kRecordRingPreferredBytes = 256u * 1024u;
static const size_t kRecordRingSdramFallbackBytes = 128u * 1024u;
static const size_t kRecordRingInternalFallbackBytes = 64u * 1024u;
static const size_t kRecordRingMinimalBytes = 8u * 1024u;
static const size_t kRecordChunkBytes = 4096u;
static const uint32_t kRecordTaskIdleMs = 10;
static const uint32_t kRecordTaskWaitMs = 5;
static const uint32_t kRecordFinalizeDrainMs = 5;
static const size_t kCaptureTaskStackBytes = 4096u;
static const size_t kRecordTaskStackBytes = 4096u;
static const size_t kMp3InputBytes = 16u * 1024u;
static const uint32_t kMp3FallbackBitrateKbps = 128;
static const size_t kMp3RingReserveBytes =
    (size_t)(MINIMP3_MAX_SAMPLES_PER_FRAME / 2) * sizeof(int16_t);
static const uint32_t kMp3StartupMaxAttempts = 256;

static const uint32_t kRecordMinSeconds = 1;
static const uint32_t kRecordMaxSeconds = 600;
static const uint32_t kRecordDefaultSeconds = 60;
// 16 kHz mono signed 16-bit = 32000 bytes/s = 32 bytes/ms.
static const uint32_t kRecordBytesPerMs = 32;
static const uint8_t kMicGainMin = 1;
static const uint8_t kMicGainMax = 32;
static const uint8_t kMicGainDefault = 16;
static const uint8_t kSpeakerVolumeMax = 100;
static const uint8_t kSpeakerVolumeDefault = 100;
static constexpr uint16_t kAudioConfigVersion = 1;

struct IAudioConfig {
  uint8_t micGain;
  uint8_t volume;
};

static_assert(sizeof(IAudioConfig) == 2, "audio config must be 2 bytes");

static volatile uint8_t micGain = kMicGainDefault;
static volatile uint8_t speakerVolume = kSpeakerVolumeDefault;

static inline int16_t micPcm16(int32_t raw) {
  int32_t v = raw >> 16;
  if (v > 32767) v = 32767;
  if (v < -32768) v = -32768;
  return pcmApplyGain((int16_t)v, micGain);
}

static uint8_t micLevelFromRms(float rms) {
  int level = (int)(sqrtf(rms) * 400.0f);
  if (level < 0) level = 0;
  if (level > 100) level = 100;
  return (uint8_t)level;
}

static const size_t kAudioMaxNameLen = 63;
static const size_t kAudioFullPathSize = 80;
static const size_t kAudioRequestPathSize = 96;
static const uint8_t kWavChunkGuard = 64;

static SemaphoreHandle_t audioMutex = nullptr;

enum AudioRequestCommand : uint8_t {
  AUDIO_REQ_NONE = 0,
  AUDIO_REQ_PLAY,
  AUDIO_REQ_PLAY_STOP
};

struct IAudioRequest {
  AudioRequestCommand command;
  char path[kAudioRequestPathSize];
  bool loop;
  uint16_t seconds;
};

static portMUX_TYPE audioRequestMux = portMUX_INITIALIZER_UNLOCKED;
static IAudioRequest audioRequest = {AUDIO_REQ_NONE, {0}, false, 0};

static portMUX_TYPE audioSettingsMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool settingsPending = false;
static volatile uint8_t pendingMicGain = kMicGainDefault;
static volatile uint8_t pendingVolume = kSpeakerVolumeDefault;

static bool micReady = false;
static bool txReady = false;
static volatile uint8_t micLevel = 0;

static portMUX_TYPE storageInfoMux = portMUX_INITIALIZER_UNLOCKED;
static uint64_t storageFsFreeBytes = 0;
static uint64_t storageSdFreeBytes = 0;
static bool storageSdReadyCached = false;
static const uint32_t kStorageInfoRefreshMs = 2000;
static uint32_t lastStorageInfoMs = 0;
static bool storageInfoRefreshed = false;

static portMUX_TYPE audioEventMux = portMUX_INITIALIZER_UNLOCKED;
static bool pendingRecordDone = false;
static bool pendingRecordOk = false;
static bool pendingPlayDone = false;
static bool pendingPlayOk = false;

// Play/stop commands are handed to the audio task through a single pending
// slot; the latest command always wins so a stop cannot be lost behind a
// pending start.
enum AudioPlayCommand : uint8_t {
  PLAY_CMD_NONE = 0,
  PLAY_CMD_START,
  PLAY_CMD_STOP
};

struct IPlayCommand {
  AudioPlayCommand command;
  char path[kAudioRequestPathSize];
  bool loop;
};

static portMUX_TYPE playCommandMux = portMUX_INITIALIZER_UNLOCKED;
static IPlayCommand playCommand = {PLAY_CMD_NONE, {0}, false};

// Record start/stop commands use their own slot; the latest command wins so a
// stop is never lost behind a pending start. The audio_rec task owns FS/I2S0
// recording state and executes commands; callers only post to this slot.
enum RecordCommand : uint8_t {
  REC_CMD_NONE = 0,
  REC_CMD_START,
  REC_CMD_STOP
};

struct IRecordCommand {
  RecordCommand command;
  char path[kAudioRequestPathSize];
  uint16_t seconds;
};

static portMUX_TYPE recordCommandMux = portMUX_INITIALIZER_UNLOCKED;
static IRecordCommand recordCommand = {REC_CMD_NONE, {0}, 0};

struct IBeepRequest {
  uint16_t freq;
  uint16_t ms;
};

static portMUX_TYPE beepRequestMux = portMUX_INITIALIZER_UNLOCKED;
static bool beepRequested = false;
static uint16_t beepReqFreq = 1000;
static uint16_t beepReqMs = 150;

// Everything below is owned by the audio task after audioTaskMain starts.
static TaskHandle_t audioTaskHandle = nullptr;
static volatile bool audioTaskReady = false;
static AudioRing pcmRing = {nullptr, 0, 0, 0, 0};
// At least one full MP3 frame (1152 mono samples = 2304 bytes) must fit.
static uint8_t pcmRingMinimal[4096];

// Capture (audio_in) writes recordRing; writer (audio_rec) consumes it.
static TaskHandle_t audioInTaskHandle = nullptr;
static volatile bool audioInTaskReady = false;
static TaskHandle_t recordTaskHandle = nullptr;
static volatile bool recordTaskReady = false;
static AudioRing recordRing = {nullptr, 0, 0, 0, 0};
static uint8_t recordRingMinimal[kRecordRingMinimalBytes];
static uint8_t recordIoChunk[kRecordChunkBytes];
// audio_in and audio_rec run on different tasks (and may preempt each other);
// serialize access to the record ring counters/data.
static portMUX_TYPE recordRingMux = portMUX_INITIALIZER_UNLOCKED;

static void recordRingResetLocked() {
  portENTER_CRITICAL(&recordRingMux);
  audioRingReset(&recordRing);
  portEXIT_CRITICAL(&recordRingMux);
}

static size_t recordRingWriteBytes(const uint8_t* src, size_t len) {
  portENTER_CRITICAL(&recordRingMux);
  const size_t written = audioRingWrite(&recordRing, src, len);
  portEXIT_CRITICAL(&recordRingMux);
  return written;
}

static size_t recordRingAvailableBytes() {
  portENTER_CRITICAL(&recordRingMux);
  const size_t available = audioRingAvailable(&recordRing);
  portEXIT_CRITICAL(&recordRingMux);
  return available;
}

static size_t recordRingReadBytes(uint8_t* dst, size_t len) {
  portENTER_CRITICAL(&recordRingMux);
  const size_t got = audioRingRead(&recordRing, dst, len);
  portEXIT_CRITICAL(&recordRingMux);
  return got;
}

static volatile uint32_t underrunCount = 0;
static bool beepActive = false;
static uint32_t beepFreq = 1000;
static uint32_t beepFramesLeft = 0;
static float beepPhase = 0.0f;
static int16_t outChunk[kOutChunkFrames];
static uint32_t speakerRate = kSampleRate;

// Recording status is read from HTTP/script tasks; the audio_rec task owns
// the file and writes status scalars. recordCaptureActive tells audio_in to
// push PCM into recordRing. recordPathFull is filled before recordActive=true
// and cleared after recordActive=false (like playPathFull).
static volatile bool recordActive = false;
static volatile bool recordStarting = false;
static volatile bool recordCaptureActive = false;
static volatile bool recordUseSd = false;
static volatile uint32_t recordOverflowCount = 0;
static fs::File recordFile;
static char recordPathFull[kAudioFullPathSize];
static volatile uint32_t recordElapsedMs = 0;
static volatile uint32_t recordMaxMs = 0;
static volatile uint32_t recordBytes = 0;

// Playback status scalars are read from script/HTTP tasks; the audio task owns
// the rest of the playback state. playPathFull is written only while
// playActive is false (start fills it before activation, stop clears it after
// deactivation).
enum PlaybackFormat : uint8_t {
  PLAY_FORMAT_NONE = 0,
  PLAY_FORMAT_WAV,
  PLAY_FORMAT_MP3
};

static volatile bool playActive = false;
static volatile bool playLoop = false;
static volatile uint32_t playDurationMs = 0;
static volatile uint32_t playPositionMs = 0;
static char playPathFull[kAudioFullPathSize];
static bool playEof = false;
static fs::File playFile;
static PlaybackFormat playFormat = PLAY_FORMAT_NONE;
static uint16_t playChannels = 1;
static uint8_t playBits = 16;
static uint16_t playBlockAlign = 2;
static uint32_t playSampleRate = kSampleRate;
static uint32_t playDataOffset = 0;
static uint32_t playDataSize = 0;
static uint32_t playDataRead = 0;
static uint64_t playConsumedSamples = 0;
static uint8_t playRaw[kSourceChunkFrames * 4];
static int16_t playMono[kSourceChunkFrames];
// MP3 state is large (~30 KB) and owned by the audio task; keep it static.
static uint32_t mp3DataOffset = 0;
static Mp3Source mp3Source;
static uint8_t mp3Input[kMp3InputBytes];
static int16_t mp3Pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];

#if VUESP_SCRIPT
static bool valueToInt(const Value& value, int32_t& out) {
  if (value.type == VAL_INT) {
    out = value.intVal;
    return true;
  }
  if (value.type == VAL_UINT) {
    out = (int32_t)value.uintVal;
    return true;
  }
  if (value.type == VAL_FLOAT) {
    out = (int32_t)value.floatVal;
    return true;
  }
  return false;
}

static bool valueToString(const Value& value, char* out, size_t capacity) {
  if (value.type != VAL_STRING || !out || capacity == 0) return false;
  const char* data = value.stringVal.data;
  const size_t len = value.stringVal.len;
  if (!data || len == 0 || len + 1 > capacity) return false;
  if (memchr(data, '\0', len) != nullptr) return false;
  memcpy(out, data, len);
  out[len] = '\0';
  return true;
}
#endif

static void audioLock() {
  if (audioMutex) xSemaphoreTake(audioMutex, portMAX_DELAY);
}

static void audioUnlock() {
  if (audioMutex) xSemaphoreGive(audioMutex);
}

static bool enqueueAudioRequest(AudioRequestCommand command, const char* path,
                                bool loop, uint16_t seconds, bool overwrite) {
  const char* source = (path && path[0]) ? path : "";
  const size_t len = strlen(source);
  if (len >= kAudioRequestPathSize) return false;

  portENTER_CRITICAL(&audioRequestMux);
  if (!overwrite && audioRequest.command != AUDIO_REQ_NONE) {
    portEXIT_CRITICAL(&audioRequestMux);
    return false;
  }
  audioRequest.command = command;
  audioRequest.loop = loop;
  audioRequest.seconds = seconds;
  memcpy(audioRequest.path, source, len + 1);
  portEXIT_CRITICAL(&audioRequestMux);
  return true;
}

static IAudioRequest takeAudioRequest() {
  IAudioRequest request = {AUDIO_REQ_NONE, {0}, false, 0};
  portENTER_CRITICAL(&audioRequestMux);
  if (audioRequest.command != AUDIO_REQ_NONE) {
    request = audioRequest;
    audioRequest.command = AUDIO_REQ_NONE;
  }
  portEXIT_CRITICAL(&audioRequestMux);
  return request;
}

static uint8_t clampMicGain(uint8_t value) {
  if (value < kMicGainMin) return kMicGainMin;
  if (value > kMicGainMax) return kMicGainMax;
  return value;
}

static uint8_t clampSpeakerVolume(uint8_t value) {
  if (value > kSpeakerVolumeMax) return kSpeakerVolumeMax;
  return value;
}

static bool takeSettingsRequest(uint8_t& outMicGain, uint8_t& outVolume) {
  bool has = false;
  portENTER_CRITICAL(&audioSettingsMux);
  if (settingsPending) {
    outMicGain = pendingMicGain;
    outVolume = pendingVolume;
    settingsPending = false;
    has = true;
  }
  portEXIT_CRITICAL(&audioSettingsMux);
  return has;
}

static bool audioCharAllowed(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

static bool audioEndsWithExt(const char* name, size_t len, const char* ext) {
  if (!name || !ext) return false;
  const size_t extLen = strlen(ext);
  if (len < extLen) return false;
  const char* tail = name + len - extLen;
  for (size_t i = 0; i < extLen; i++) {
    char a = tail[i];
    char b = ext[i];
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    if (a != b) return false;
  }
  return true;
}

static bool audioEndsWithWavOnly(const char* name, size_t len) {
  return audioEndsWithExt(name, len, ".wav");
}

static bool audioEndsWithMp3(const char* name, size_t len) {
  return audioEndsWithExt(name, len, ".mp3");
}

// Supported playback/storage extensions are .wav and .mp3.
static bool audioEndsWithWav(const char* name, size_t len) {
  return audioEndsWithWavOnly(name, len) || audioEndsWithMp3(name, len);
}

static bool audioHasDot(const char* name, size_t len) {
  for (size_t i = 0; i < len; i++) {
    if (name[i] == '.') return true;
  }
  return false;
}

bool audioResolvePath(const char* input, bool addWav, char* outPath,
                      size_t outCapacity, bool& outSd) {
  outSd = false;
  if (!input || !outPath || outCapacity == 0) return false;

  const char* p = input;
  if (p[0] == 's' && p[1] == 'd' && p[2] == ':') {
    outSd = true;
    p += 3;
  }
  while (*p == '/') p++;
  if (!*p) return false;
  if (strncmp(p, "audio/", 6) == 0) p += 6;

  char name[kAudioMaxNameLen + 1];
  size_t len = 0;
  bool lastDot = false;
  for (; *p; p++) {
    const char c = *p;
    if (!audioCharAllowed(c)) return false;
    if (c == '.') {
      if (len == 0 || lastDot) return false;
      lastDot = true;
    } else {
      lastDot = false;
    }
    if (len >= kAudioMaxNameLen) return false;
    name[len++] = c;
  }
  name[len] = '\0';
  if (len == 0) return false;

  if (!audioEndsWithWav(name, len)) {
    if (!addWav) return false;
    if (audioHasDot(name, len)) return false;
    if (len + 4 > kAudioMaxNameLen) return false;
    memcpy(name + len, ".wav", 4);
    len += 4;
    name[len] = '\0';
  }

  const int written = snprintf(outPath, outCapacity, "/audio/%s", name);
  if (written <= 0 || (size_t)written >= outCapacity) return false;
  return true;
}

bool audioSanitizeFileName(const char* input, bool appendWav, char* outName,
                           size_t outCapacity) {
  if (!input || !outName || outCapacity == 0) return false;

  const char* base = input;
  for (const char* p = input; *p; p++) {
    if (*p == '/' || *p == '\\') base = p + 1;
  }

  size_t len = 0;
  bool lastDot = false;
  for (const char* p = base; *p; p++) {
    char mapped = audioCharAllowed(*p) ? *p : '_';
    if (mapped == '.') {
      if (len == 0 || lastDot) mapped = '_';
    }
    if (len >= kAudioMaxNameLen || len + 1 >= outCapacity) return false;
    outName[len++] = mapped;
    lastDot = (mapped == '.');
  }
  outName[len] = '\0';
  if (len == 0) return false;

  if (!audioEndsWithWav(outName, len)) {
    if (!appendWav) return false;
    if (audioHasDot(outName, len)) return false;
    if (len + 4 > kAudioMaxNameLen || len + 5 > outCapacity) return false;
    memcpy(outName + len, ".wav", 4);
    len += 4;
    outName[len] = '\0';
  }
  return true;
}

static fs::FS* audioVolume(bool useSd) {
#if VUESP_STORAGE_SD
  if (useSd) return &sdFs();
#else
  if (useSd) return nullptr;
#endif
  return &LittleFS;
}

static bool ensureAudioStorage(bool useSd) {
  if (!useSd) return true;
#if VUESP_STORAGE_SD
  if (sdReady()) return true;
  uint64_t total = 0;
  uint64_t used = 0;
  return sdInfo(total, used);
#else
  return false;
#endif
}

bool audioMakeRecordPath(bool useSd, char* outPath, size_t outCapacity) {
  if (!outPath || outCapacity == 0) return false;
  fs::FS* volume = audioVolume(useSd);
  if (!volume) return false;

  uint32_t maxNumber = 0;
  fs::File dir = volume->open("/audio", "r");
  if (dir && dir.isDirectory()) {
    fs::File entry = dir.openNextFile();
    while (entry) {
      if (!entry.isDirectory()) {
        const char* raw = entry.name();
        if (raw) {
          const char* base = raw;
          for (const char* p = raw; *p; p++) {
            if (*p == '/' || *p == '\\') base = p + 1;
          }
          const size_t blen = strlen(base);
          if (blen > 8 && strncmp(base, "rec-", 4) == 0 &&
              audioEndsWithWavOnly(base, blen)) {
            const size_t digitsEnd = blen - 4;
            uint32_t number = 0;
            bool valid = true;
            for (size_t i = 4; i < digitsEnd; i++) {
              const char c = base[i];
              if (c < '0' || c > '9') {
                valid = false;
                break;
              }
              if (number > 100000u) {
                valid = false;
                break;
              }
              number = number * 10u + (uint32_t)(c - '0');
            }
            if (valid && digitsEnd > 4 && number > maxNumber) {
              maxNumber = number;
            }
          }
        }
      }
      entry.close();
      entry = dir.openNextFile();
    }
    dir.close();
  }

  const uint32_t next = maxNumber + 1;
  const int written =
      snprintf(outPath, outCapacity,
               useSd ? "sd:/audio/rec-%04u.wav" : "/audio/rec-%04u.wav",
               (unsigned)next);
  return written > 0 && (size_t)written < outCapacity;
}

static void putLe32(uint8_t* p, uint32_t value) {
  p[0] = (uint8_t)(value & 0xFF);
  p[1] = (uint8_t)((value >> 8) & 0xFF);
  p[2] = (uint8_t)((value >> 16) & 0xFF);
  p[3] = (uint8_t)((value >> 24) & 0xFF);
}

static bool readExact(fs::File& file, uint8_t* buffer, size_t len) {
  size_t offset = 0;
  while (offset < len) {
    const size_t got = file.read(buffer + offset, len - offset);
    if (got == 0) return false;
    offset += got;
  }
  return true;
}

static bool parseWavFile(fs::File& file, WavInfo& info) {
  info = WavInfo();
  const uint32_t fileSize = (uint32_t)file.size();
  if (fileSize < kWavRiffHeaderSize + kWavChunkHeaderSize) return false;
  if (!file.seek(0)) return false;

  uint8_t riff[kWavRiffHeaderSize];
  if (!readExact(file, riff, sizeof(riff))) return false;
  uint32_t riffSize = 0;
  if (!wavParseRiffHeader(riff, sizeof(riff), riffSize)) return false;
  (void)riffSize;

  WavInfo parsed = {};
  bool haveFmt = false;
  bool haveData = false;
  uint32_t pos = (uint32_t)kWavRiffHeaderSize;

  for (uint8_t guard = 0;
       guard < kWavChunkGuard && (uint64_t)pos + 8 <= fileSize; guard++) {
    uint8_t chunkHeader[kWavChunkHeaderSize];
    if (!file.seek(pos) ||
        !readExact(file, chunkHeader, sizeof(chunkHeader))) {
      return false;
    }
    char id[5];
    uint32_t chunkSize = 0;
    if (!wavParseChunkHeader(chunkHeader, sizeof(chunkHeader), id,
                             chunkSize)) {
      return false;
    }
    const uint32_t payload = pos + (uint32_t)kWavChunkHeaderSize;
    if (strcmp(id, "fmt ") == 0) {
      if (chunkSize < kWavFmtMinSize ||
          (uint64_t)payload + kWavFmtMinSize > fileSize) {
        return false;
      }
      uint8_t fmt[kWavFmtMinSize];
      if (!readExact(file, fmt, sizeof(fmt))) return false;
      WavInfo fmtInfo = {};
      if (!wavParseFmt(fmt, sizeof(fmt), fmtInfo)) return false;
      parsed = fmtInfo;
      haveFmt = true;
    } else if (strcmp(id, "data") == 0) {
      if (!haveFmt || payload > fileSize) return false;
      parsed.dataOffset = payload;
      parsed.dataSize = chunkSize;
      haveData = true;
      break;
    }

    const uint64_t next =
        (uint64_t)payload + wavChunkPaddedSize(chunkSize);
    if (next > fileSize) return false;
    pos = (uint32_t)next;
  }

  if (!haveFmt || !haveData) return false;
  if (parsed.dataOffset >= fileSize || parsed.blockAlign == 0) return false;
  const uint32_t available = fileSize - parsed.dataOffset;
  uint32_t dataSize =
      parsed.dataSize > available ? available : parsed.dataSize;
  dataSize -= dataSize % parsed.blockAlign;
  if (dataSize == 0) return false;
  parsed.dataSize = dataSize;
  info = parsed;
  return true;
}

static size_t mp3FileRead(void* ctx, uint8_t* dst, size_t maxLen) {
  if (!ctx || !dst || maxLen == 0) return 0;
  return ((fs::File*)ctx)->read(dst, maxLen);
}

// Skips a leading ID3v2 tag (syncsafe size + optional ID3v2.4 footer).
static bool findMp3DataOffset(fs::File& file, uint32_t& outOffset) {
  outOffset = 0;
  const uint64_t fileSize = (uint64_t)file.size();
  if (fileSize < 10) return file.seek(0);
  if (!file.seek(0)) return false;
  uint8_t header[10];
  if (!readExact(file, header, sizeof(header))) return false;
  if (header[0] != 'I' || header[1] != 'D' || header[2] != '3') {
    return file.seek(0);
  }
  const uint32_t tagSize = ((uint32_t)(header[6] & 0x7F) << 21) |
                           ((uint32_t)(header[7] & 0x7F) << 14) |
                           ((uint32_t)(header[8] & 0x7F) << 7) |
                           ((uint32_t)(header[9] & 0x7F));
  const uint64_t footer = (header[5] & 0x10) ? 10ULL : 0ULL;
  const uint64_t offset = 10ULL + (uint64_t)tagSize + footer;
  if (offset >= fileSize) return false;
  outOffset = (uint32_t)offset;
  return file.seek(outOffset);
}

// Only called from the audio task; speakerRate is initialized before the task
// starts and never touched from the main/async tasks.
static bool setSpeakerRateTask(uint32_t rate) {
  if (!txReady) return false;
  if (speakerRate == rate) return true;
  const esp_err_t err = i2s_set_sample_rates(I2S_NUM_1, rate);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] speaker i2s_set_sample_rates(%u): %d\n",
              (unsigned)rate, (int)err);
#endif
    return false;
  }
  speakerRate = rate;
  i2s_zero_dma_buffer(I2S_NUM_1);
  return true;
}

static void emitAudioEvent(const char* name, bool ok) {
#if VUESP_SCRIPT
  bytecodeService.vm().emitEvent(name, 1, ok ? 1 : 0);
#else
  (void)name;
  (void)ok;
#endif
}

// Public audio calls may come from the AsyncTCP task (HTTP API) and playback
// events come from the audio task, so their script events are queued and
// emitted from loopAudio on the main task.
static void queueAudioEvent(const char* name, bool ok) {
#if VUESP_SCRIPT
  portENTER_CRITICAL(&audioEventMux);
  if (strcmp(name, "record_done") == 0) {
    pendingRecordOk = ok;
    pendingRecordDone = true;
  } else if (strcmp(name, "play_done") == 0) {
    pendingPlayOk = ok;
    pendingPlayDone = true;
  }
  portEXIT_CRITICAL(&audioEventMux);
#else
  (void)name;
  (void)ok;
#endif
}

static void flushQueuedAudioEvents() {
#if VUESP_SCRIPT
  bool recordDone = false;
  bool recordOk = false;
  bool playDone = false;
  bool playOk = false;
  portENTER_CRITICAL(&audioEventMux);
  if (pendingRecordDone) {
    recordDone = true;
    recordOk = pendingRecordOk;
    pendingRecordDone = false;
  }
  if (pendingPlayDone) {
    playDone = true;
    playOk = pendingPlayOk;
    pendingPlayDone = false;
  }
  portEXIT_CRITICAL(&audioEventMux);
  if (recordDone) emitAudioEvent("record_done", recordOk);
  if (playDone) emitAudioEvent("play_done", playOk);
#endif
}

static void setupMic() {
  i2s_config_t config = {};
  config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  config.sample_rate = kSampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = 0;
  config.dma_buf_count = kRxDmaBufCount;
  config.dma_buf_len = kRxDmaBufLen;
  config.use_apll = false;
  config.tx_desc_auto_clear = false;
  config.fixed_mclk = 0;
  config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.bits_per_chan = I2S_BITS_PER_CHAN_DEFAULT;

  esp_err_t err = i2s_driver_install(I2S_NUM_0, &config, 0, nullptr);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] mic i2s_driver_install: %d\n", (int)err);
#endif
    return;
  }

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kMicSckPin;
  pins.ws_io_num = kMicWsPin;
  pins.data_out_num = I2S_PIN_NO_CHANGE;
  pins.data_in_num = kMicSdPin;

  err = i2s_set_pin(I2S_NUM_0, &pins);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] mic i2s_set_pin: %d\n", (int)err);
#endif
    i2s_driver_uninstall(I2S_NUM_0);
    return;
  }

  micReady = true;
}

static void setupSpeaker() {
  i2s_config_t config = {};
  config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  config.sample_rate = kSampleRate;
  config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
  config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  config.intr_alloc_flags = 0;
  config.dma_buf_count = kTxDmaBufCount;
  config.dma_buf_len = kTxDmaBufLen;
  config.use_apll = false;
  config.tx_desc_auto_clear = true;
  config.fixed_mclk = 0;
  config.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  config.bits_per_chan = I2S_BITS_PER_CHAN_DEFAULT;

  esp_err_t err = i2s_driver_install(I2S_NUM_1, &config, 0, nullptr);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] speaker i2s_driver_install: %d\n", (int)err);
#endif
    return;
  }

  i2s_pin_config_t pins = {};
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = kAmpBclkPin;
  pins.ws_io_num = kAmpLrcPin;
  pins.data_out_num = kAmpDinPin;
  pins.data_in_num = I2S_PIN_NO_CHANGE;

  err = i2s_set_pin(I2S_NUM_1, &pins);
  if (err != ESP_OK) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] speaker i2s_set_pin: %d\n", (int)err);
#endif
    i2s_driver_uninstall(I2S_NUM_1);
    return;
  }

  txReady = true;
}

static bool hasPendingPlayCommand() {
  portENTER_CRITICAL(&playCommandMux);
  const bool pending = playCommand.command != PLAY_CMD_NONE;
  portEXIT_CRITICAL(&playCommandMux);
  return pending;
}

static IPlayCommand takePlayCommand() {
  IPlayCommand cmd = {PLAY_CMD_NONE, {0}, false};
  portENTER_CRITICAL(&playCommandMux);
  if (playCommand.command != PLAY_CMD_NONE) {
    cmd = playCommand;
    playCommand.command = PLAY_CMD_NONE;
  }
  portEXIT_CRITICAL(&playCommandMux);
  return cmd;
}

static void setPlayCommand(AudioPlayCommand command, const char* path,
                           bool loop) {
  const size_t capacity = sizeof(playCommand.path);
  portENTER_CRITICAL(&playCommandMux);
  playCommand.command = command;
  playCommand.loop = loop;
  if (command == PLAY_CMD_START && path) {
    size_t len = strlen(path);
    if (len >= capacity) len = capacity - 1;
    memcpy(playCommand.path, path, len);
    playCommand.path[len] = '\0';
  } else {
    playCommand.path[0] = '\0';
  }
  portEXIT_CRITICAL(&playCommandMux);
}

static bool hasPendingBeepRequest() {
  bool pending = false;
  portENTER_CRITICAL(&beepRequestMux);
  pending = beepRequested;
  portEXIT_CRITICAL(&beepRequestMux);
  return pending;
}

static bool takeBeepRequest(IBeepRequest& out) {
  bool has = false;
  portENTER_CRITICAL(&beepRequestMux);
  if (beepRequested) {
    out.freq = beepReqFreq;
    out.ms = beepReqMs;
    beepRequested = false;
    has = true;
  }
  portEXIT_CRITICAL(&beepRequestMux);
  return has;
}

static void clearPendingBeepRequest() {
  portENTER_CRITICAL(&beepRequestMux);
  beepRequested = false;
  portEXIT_CRITICAL(&beepRequestMux);
}

static void setupAudioRing() {
  uint8_t* buffer = (uint8_t*)heap_caps_malloc(
      kAudioRingPreferredBytes, MALLOC_CAP_SPIRAM);
  size_t size = kAudioRingPreferredBytes;
  if (!buffer) {
    buffer = (uint8_t*)heap_caps_malloc(kAudioRingSdramFallbackBytes,
                                        MALLOC_CAP_SPIRAM);
    size = kAudioRingSdramFallbackBytes;
  }
  if (!buffer) {
    buffer = (uint8_t*)heap_caps_malloc(
        kAudioRingInternalFallbackBytes,
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    size = kAudioRingInternalFallbackBytes;
  }
  if (!buffer) {
    buffer = pcmRingMinimal;
    size = sizeof(pcmRingMinimal);
  }
  audioRingInit(&pcmRing, buffer, size);
#if VUESP_LOG_LEVEL >= 1
  VUESP_LOG(1, "[audio] pcm ring: %u bytes\n", (unsigned)size);
#endif
}

static void setupRecordRing() {
  uint8_t* buffer = (uint8_t*)heap_caps_malloc(kRecordRingPreferredBytes,
                                               MALLOC_CAP_SPIRAM);
  size_t size = kRecordRingPreferredBytes;
  if (!buffer) {
    buffer = (uint8_t*)heap_caps_malloc(kRecordRingSdramFallbackBytes,
                                        MALLOC_CAP_SPIRAM);
    size = kRecordRingSdramFallbackBytes;
  }
  if (!buffer) {
    buffer = (uint8_t*)heap_caps_malloc(
        kRecordRingInternalFallbackBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    size = kRecordRingInternalFallbackBytes;
  }
  if (!buffer) {
    buffer = recordRingMinimal;
    size = sizeof(recordRingMinimal);
  }
  audioRingInit(&recordRing, buffer, size);
#if VUESP_LOG_LEVEL >= 1
  VUESP_LOG(1, "[audio] record ring: %u bytes\n", (unsigned)size);
#endif
}

enum AudioWriteResult : uint8_t {
  AUDIO_WRITE_OK = 0,
  AUDIO_WRITE_ERROR,
  AUDIO_WRITE_ABORTED
};

// Blocking I2S1 write with partial-write and timeout retry. ESP_ERR_TIMEOUT
// only means the DMA pipeline was busy waiting for space; it is not fatal.
static AudioWriteResult writeI2sBlocking(const int16_t* samples, size_t bytes,
                                         bool abortOnCommand) {
  if (!txReady) return AUDIO_WRITE_ERROR;
  const uint8_t* data = (const uint8_t*)samples;
  size_t offset = 0;
  bool errorLogged = false;
  while (offset < bytes) {
    if (abortOnCommand && hasPendingPlayCommand()) {
      return AUDIO_WRITE_ABORTED;
    }
    size_t written = 0;
    const esp_err_t err = i2s_write(
        I2S_NUM_1, data + offset, bytes - offset, &written,
        pdMS_TO_TICKS(kI2sWriteTimeoutMs));
    if (written > 0) offset += written;
    if (err == ESP_OK) {
      if (written == 0) vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    if (err == ESP_ERR_TIMEOUT) {
      continue;
    }
    if (!errorLogged) {
      errorLogged = true;
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOG(1, "[audio] speaker i2s_write: %d\n", (int)err);
#endif
    }
    return AUDIO_WRITE_ERROR;
  }
  return AUDIO_WRITE_OK;
}

static void clearBeepState() {
  beepActive = false;
  beepFramesLeft = 0;
  beepPhase = 0.0f;
}

static bool startBeep(uint16_t freq, uint16_t ms) {
  if (!txReady) return false;
  if (speakerRate != kSampleRate) {
    if (!setSpeakerRateTask(kSampleRate)) return false;
  }
  beepFreq = freq;
  const uint32_t frames = ((uint32_t)ms * kSampleRate) / 1000U;
  beepFramesLeft = frames;
  beepPhase = 0.0f;
  beepActive = frames > 0;
  return beepActive;
}

static void serviceBeepBlock() {
  if (!beepActive || !txReady) {
    beepActive = false;
    return;
  }
  uint32_t frames = beepFramesLeft;
  if (frames > kBeepChunkFrames) frames = kBeepChunkFrames;
  if (frames == 0) {
    beepActive = false;
    return;
  }

  const uint8_t volume = speakerVolume;
  float phase = beepPhase;
  for (uint32_t i = 0; i < frames; i++) {
    const int16_t sample =
        (int16_t)(sinf(phase * 2.0f * kPi) * 6000.0f);
    outChunk[i] = pcmApplyVolume(sample, volume);
    phase += (float)beepFreq / (float)kSampleRate;
    if (phase >= 1.0f) phase -= 1.0f;
  }

  const AudioWriteResult result =
      writeI2sBlocking(outChunk, frames * sizeof(int16_t), true);
  if (result == AUDIO_WRITE_ERROR) {
    clearBeepState();
    return;
  }
  if (result == AUDIO_WRITE_ABORTED) return;
  beepPhase = phase;
  beepFramesLeft -= frames;
  if (beepFramesLeft == 0) beepActive = false;
}

static void stopPlaybackTask(bool natural, bool notify) {
  if (!playActive) return;

  if (playFile) playFile.close();
  playActive = false;
  playLoop = false;
  playPathFull[0] = '\0';
  playFormat = PLAY_FORMAT_NONE;
  playChannels = 1;
  playBits = 16;
  playBlockAlign = 2;
  playSampleRate = kSampleRate;
  playDataOffset = 0;
  playDataSize = 0;
  playDataRead = 0;
  playConsumedSamples = 0;
  mp3DataOffset = 0;
  mp3Source.initialized = false;
  mp3Source.eof = false;
  playEof = false;
  playDurationMs = 0;
  playPositionMs = 0;
  audioRingReset(&pcmRing);

  bool restoreOk = true;
  if (txReady) {
    if (!natural) i2s_zero_dma_buffer(I2S_NUM_1);
    if (speakerRate != kSampleRate) {
      restoreOk = setSpeakerRateTask(kSampleRate);
    }
  }
  if (notify) queueAudioEvent("play_done", natural && restoreOk);
}

static bool startPlaybackTask(const char* fullPath, bool loop) {
  if (!txReady) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] playback stopped: speaker not ready\n");
#endif
    return false;
  }
  if (!pcmRing.data || pcmRing.capacity == 0) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] playback stopped: ring not ready\n");
#endif
    return false;
  }

  char logical[kAudioFullPathSize];
  bool useSd = false;
  if (!audioResolvePath(fullPath, true, logical, sizeof(logical), useSd)) {
#if VUESP_LOG_LEVEL >= 2
    VUESP_LOG(2, "[audio] play: invalid path\n");
#endif
    return false;
  }
  if (useSd && !ensureAudioStorage(true)) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] play: SD not ready\n");
#endif
    return false;
  }
  fs::FS* volume = audioVolume(useSd);
  if (!volume) return false;

  fs::File file = volume->open(logical, "r");
  if (!file || file.isDirectory()) {
    if (file) file.close();
#if VUESP_LOG_LEVEL >= 2
    VUESP_LOG(2, "[audio] play: open failed\n");
#endif
    return false;
  }

  char full[kAudioFullPathSize];
  if (useSd) {
    snprintf(full, sizeof(full), "sd:%s", logical);
  } else {
    snprintf(full, sizeof(full), "%s", logical);
  }

  if (audioEndsWithMp3(logical, strlen(logical))) {
    uint32_t dataOffset = 0;
    if (!findMp3DataOffset(file, dataOffset)) {
      file.close();
#if VUESP_LOG_LEVEL >= 2
      VUESP_LOG(2, "[audio] play: invalid MP3 header\n");
#endif
      return false;
    }
    const uint32_t fileSize = (uint32_t)file.size();
    if (dataOffset >= fileSize) {
      file.close();
      return false;
    }
    const uint32_t dataBytes = fileSize - dataOffset;

    mp3SourceInit(&mp3Source, mp3Input, sizeof(mp3Input));
    mp3SourceReset(&mp3Source);

    size_t firstSamples = 0;
    uint32_t sampleRate = 0;
    uint32_t bitrateKbps = 0;
    int decodeResult = 0;
    uint32_t attempts = 0;
    for (;;) {
      decodeResult = mp3SourceDecode(
          &mp3Source, mp3FileRead, &file, mp3Pcm,
          sizeof(mp3Pcm) / sizeof(mp3Pcm[0]), &firstSamples, &sampleRate,
          &bitrateKbps);
      if (decodeResult != 0) break;
      if (hasPendingPlayCommand()) {
        file.close();
        return false;
      }
      if (++attempts >= kMp3StartupMaxAttempts) {
        file.close();
#if VUESP_LOG_LEVEL >= 1
        VUESP_LOG(1, "[audio] play: MP3 sync failed\n");
#endif
        return false;
      }
      if ((attempts & 7u) == 0) vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (decodeResult != 1 || firstSamples == 0 || sampleRate == 0) {
      file.close();
#if VUESP_LOG_LEVEL >= 2
      VUESP_LOG(2, "[audio] play: unsupported MP3\n");
#endif
      return false;
    }
    if (!setSpeakerRateTask(sampleRate)) {
      file.close();
      return false;
    }
    i2s_zero_dma_buffer(I2S_NUM_1);
    audioRingReset(&pcmRing);

    const uint32_t bitrate =
        bitrateKbps > 0 ? bitrateKbps : kMp3FallbackBitrateKbps;
    const uint32_t durationMs =
        (uint32_t)(((uint64_t)dataBytes * 8ULL) / (uint64_t)bitrate);

    playFile = file;
    playLoop = loop;
    playFormat = PLAY_FORMAT_MP3;
    playChannels = 1;
    playBits = 16;
    playBlockAlign = 2;
    playSampleRate = sampleRate;
    playDataOffset = dataOffset;
    mp3DataOffset = dataOffset;
    playDataSize = dataBytes;
    playDataRead = 0;
    playConsumedSamples = 0;
    playEof = false;
    playDurationMs = durationMs;
    playPositionMs = 0;
    underrunCount = 0;
    snprintf(playPathFull, sizeof(playPathFull), "%s", full);

    const uint8_t volume = speakerVolume;
    for (size_t i = 0; i < firstSamples; i++) {
      mp3Pcm[i] = pcmApplyVolume(mp3Pcm[i], volume);
    }
    const size_t monoBytes = firstSamples * sizeof(int16_t);
    const size_t written =
        audioRingWrite(&pcmRing, (const uint8_t*)mp3Pcm, monoBytes);
    if (written < monoBytes) {
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOG(1, "[audio] mp3 first frame short: %u/%u\n",
                (unsigned)written, (unsigned)monoBytes);
#endif
    }
    playActive = true;
    return true;
  }

  WavInfo info = {};
  if (!parseWavFile(file, info)) {
    file.close();
#if VUESP_LOG_LEVEL >= 2
    VUESP_LOG(2, "[audio] play: unsupported WAV\n");
#endif
    return false;
  }
  if (!file.seek(info.dataOffset)) {
    file.close();
    return false;
  }

  if (!setSpeakerRateTask(info.sampleRate)) {
    file.close();
    return false;
  }
  i2s_zero_dma_buffer(I2S_NUM_1);
  audioRingReset(&pcmRing);

  playFile = file;
  playLoop = loop;
  playFormat = PLAY_FORMAT_WAV;
  playChannels = info.channels;
  playBits = (uint8_t)info.bitsPerSample;
  playBlockAlign = info.blockAlign;
  playSampleRate = info.sampleRate;
  playDataOffset = info.dataOffset;
  playDataSize = info.dataSize;
  playDataRead = 0;
  playConsumedSamples = 0;
  mp3DataOffset = 0;
  playEof = false;
  const uint32_t frames = info.dataSize / info.blockAlign;
  const uint32_t durationMs =
      (uint32_t)(((uint64_t)frames * 1000ULL) / info.sampleRate);
  playDurationMs = durationMs;
  playPositionMs = 0;
  underrunCount = 0;
  snprintf(playPathFull, sizeof(playPathFull), "%s", full);
  playActive = true;
  return true;
}

static bool handleSourceEndTask() {
  if (playLoop && playDataSize > 0) {
    if (!playFile.seek(playDataOffset)) {
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOG(1, "[audio] playback loop seek failed\n");
#endif
      return false;
    }
    playDataRead = 0;
    return true;
  }
  playEof = true;
  return true;
}

static void updatePlayPositionTask() {
  if (playSampleRate == 0) return;
  const uint32_t elapsedMs =
      (uint32_t)((playConsumedSamples * 1000ULL) / playSampleRate);
  const uint32_t duration = playDurationMs;
  if (playLoop && duration > 0) {
    playPositionMs = elapsedMs % duration;
  } else if (duration > 0 && elapsedMs > duration) {
    playPositionMs = duration;
  } else {
    playPositionMs = elapsedMs;
  }
}

static void waitDmaDrainTask(uint32_t sampleRate) {
  if (!txReady || sampleRate == 0) return;
  const uint32_t dmaFrames =
      (uint32_t)kTxDmaBufCount * (uint32_t)kTxDmaBufLen;
  uint32_t waitMs =
      (uint32_t)(((uint64_t)dmaFrames * 1000ULL) / sampleRate);
  waitMs += 10;
  if (waitMs > 700) waitMs = 700;
  uint32_t waited = 0;
  while (waited < waitMs) {
    if (hasPendingPlayCommand()) break;
    const uint32_t remaining = waitMs - waited;
    const uint32_t step = remaining < 10 ? remaining : 10;
    vTaskDelay(pdMS_TO_TICKS(step));
    waited += step;
  }
}

static void servicePlaybackTask() {
  if (!txReady) {
    stopPlaybackTask(false, true);
    return;
  }
  if (!pcmRing.data || pcmRing.capacity == 0) {
    stopPlaybackTask(false, true);
    return;
  }

  const size_t highWater = pcmRing.capacity < kAudioRingHighWaterBytes
                               ? pcmRing.capacity
                               : kAudioRingHighWaterBytes;
  while (!playEof && audioRingAvailable(&pcmRing) < highWater) {
    if (hasPendingPlayCommand()) return;

    if (playFormat == PLAY_FORMAT_MP3) {
      const size_t freeBytes = audioRingFree(&pcmRing);
      if (freeBytes < kMp3RingReserveBytes) break;
      size_t samples = 0;
      uint32_t sampleRate = 0;
      uint32_t bitrateKbps = 0;
      const int result = mp3SourceDecode(
          &mp3Source, mp3FileRead, &playFile, mp3Pcm,
          sizeof(mp3Pcm) / sizeof(mp3Pcm[0]), &samples, &sampleRate,
          &bitrateKbps);
      if (result == 1) {
        const uint8_t volume = speakerVolume;
        for (size_t i = 0; i < samples; i++) {
          mp3Pcm[i] = pcmApplyVolume(mp3Pcm[i], volume);
        }
        const size_t monoBytes = samples * sizeof(int16_t);
        const size_t written =
            audioRingWrite(&pcmRing, (const uint8_t*)mp3Pcm, monoBytes);
        if (written < monoBytes) {
#if VUESP_LOG_LEVEL >= 1
          VUESP_LOG(1, "[audio] mp3 ring write short: %u/%u\n",
                    (unsigned)written, (unsigned)monoBytes);
#endif
        }
        continue;
      }
      if (result == 0) {
        // Junk skipped or incomplete frame; let the consumer run before the
        // next attempt so the task never spins without yielding.
        break;
      }
      // End of MP3 stream.
      if (playLoop) {
        if (!playFile.seek(mp3DataOffset)) {
#if VUESP_LOG_LEVEL >= 1
          VUESP_LOG(1, "[audio] playback loop seek failed\n");
#endif
          stopPlaybackTask(false, true);
          return;
        }
        mp3SourceReset(&mp3Source);
        continue;
      }
      playEof = true;
      break;
    }

    const size_t freeBytes = audioRingFree(&pcmRing);
    if (freeBytes < sizeof(int16_t)) break;

    if (playDataRead >= playDataSize) {
      if (!handleSourceEndTask()) {
        stopPlaybackTask(false, true);
        return;
      }
      if (playEof) break;
      continue;
    }

    const uint32_t bytesLeft = playDataSize - playDataRead;
    uint32_t framesLeft = bytesLeft / playBlockAlign;
    if (framesLeft == 0) {
      if (!handleSourceEndTask()) {
        stopPlaybackTask(false, true);
        return;
      }
      if (playEof) break;
      continue;
    }

    uint32_t frames = framesLeft;
    if (frames > kSourceChunkFrames) frames = kSourceChunkFrames;
    const uint32_t freeFrames = (uint32_t)(freeBytes / sizeof(int16_t));
    if (frames > freeFrames) frames = freeFrames;
    if (frames == 0) break;

    const size_t wantBytes = (size_t)frames * playBlockAlign;
    size_t got = 0;
    while (got < wantBytes) {
      const size_t part = playFile.read(playRaw + got, wantBytes - got);
      if (part == 0) break;
      got += part;
    }
    const uint32_t framesRead = (uint32_t)(got / playBlockAlign);
    if (framesRead == 0) {
      playDataRead = playDataSize;
      if (!handleSourceEndTask()) {
        stopPlaybackTask(false, true);
        return;
      }
      if (playEof) break;
      continue;
    }

    const size_t useBytes = (size_t)framesRead * playBlockAlign;
    playDataRead += (uint32_t)useBytes;
    if (useBytes < got) {
      playFile.seek(playDataOffset + playDataRead);
    }
    const size_t samples = pcmToMonoS16(
        playRaw, useBytes, (uint8_t)playChannels, playBits, playMono,
        kSourceChunkFrames);
    if (samples > 0) {
      const uint8_t volume = speakerVolume;
      for (size_t i = 0; i < samples; i++) {
        playMono[i] = pcmApplyVolume(playMono[i], volume);
      }
      const size_t monoBytes = samples * sizeof(int16_t);
      const size_t written =
          audioRingWrite(&pcmRing, (const uint8_t*)playMono, monoBytes);
      if (written < monoBytes) {
#if VUESP_LOG_LEVEL >= 1
        VUESP_LOG(1, "[audio] ring write short: %u/%u\n",
                  (unsigned)written, (unsigned)monoBytes);
#endif
      }
    }
  }

  const size_t available = audioRingAvailable(&pcmRing);
  if (available == 0) {
    if (playEof) {
      waitDmaDrainTask(playSampleRate);
      stopPlaybackTask(true, true);
      return;
    }
    underrunCount = underrunCount + 1;
    vTaskDelay(pdMS_TO_TICKS(1));
    return;
  }

  const size_t chunkBytes = kOutChunkFrames * sizeof(int16_t);
  size_t want = available < chunkBytes ? available : chunkBytes;
  want &= ~(size_t)1;
  if (want == 0) {
    underrunCount = underrunCount + 1;
    vTaskDelay(pdMS_TO_TICKS(1));
    return;
  }
  const size_t got =
      audioRingRead(&pcmRing, (uint8_t*)outChunk, want);
  if (got == 0) return;
  const AudioWriteResult result =
      writeI2sBlocking(outChunk, got, true);
  if (result == AUDIO_WRITE_ERROR) {
    stopPlaybackTask(false, true);
  } else if (result == AUDIO_WRITE_OK) {
    playConsumedSamples += got / sizeof(int16_t);
    updatePlayPositionTask();
  }
}

static void audioTaskMain(void*) {
  if (txReady) i2s_zero_dma_buffer(I2S_NUM_1);
  for (;;) {
    bool activity = false;

    const IPlayCommand cmd = takePlayCommand();
    if (cmd.command == PLAY_CMD_STOP) {
      if (playActive) stopPlaybackTask(false, true);
      activity = true;
    } else if (cmd.command == PLAY_CMD_START) {
      clearBeepState();
      if (playActive) stopPlaybackTask(false, true);
      if (!startPlaybackTask(cmd.path, cmd.loop)) {
        queueAudioEvent("play_done", false);
      }
      activity = true;
    }

    if (playActive) {
      if (!beepActive && hasPendingBeepRequest()) {
        stopPlaybackTask(false, true);
      } else {
        servicePlaybackTask();
        activity = true;
      }
    }

    if (!playActive) {
      if (!beepActive) {
        IBeepRequest request = {0, 0};
        if (takeBeepRequest(request)) {
          startBeep(request.freq, request.ms);
          activity = true;
        }
      }
      if (beepActive) {
        serviceBeepBlock();
        activity = true;
      }
    }

    if (!activity && !playActive && !beepActive) {
      vTaskDelay(pdMS_TO_TICKS(kAudioTaskIdleMs));
    }
  }
}

static void startAudioTask() {
  if (audioTaskHandle) return;
  // minimp3 keeps ~17 KB of decode scratch on the calling stack; keep enough
  // headroom for it plus the audio task's own state.
  static const uint32_t kAudioTaskStackBytes = 32u * 1024u;
  const BaseType_t created = xTaskCreatePinnedToCore(
      audioTaskMain, "audio_out", kAudioTaskStackBytes, nullptr, 20,
      &audioTaskHandle, 0);
  if (created != pdPASS) {
    audioTaskHandle = nullptr;
    audioTaskReady = false;
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] audio_out task create failed\n");
#endif
    return;
  }
  audioTaskReady = true;
}

static void takeRecordCommandTask(IRecordCommand& out) {
  out.command = REC_CMD_NONE;
  out.path[0] = '\0';
  out.seconds = 0;
  portENTER_CRITICAL(&recordCommandMux);
  if (recordCommand.command != REC_CMD_NONE) {
    out = recordCommand;
    recordCommand.command = REC_CMD_NONE;
  }
  portEXIT_CRITICAL(&recordCommandMux);
}

static size_t writeRecordBytes(fs::File& file, const uint8_t* data,
                               size_t len) {
  const uint8_t* ptr = data;
  size_t left = len;
  size_t total = 0;
  while (left > 0) {
    const size_t written = file.write(ptr, left);
    if (written == 0) break;
    ptr += written;
    left -= written;
    total += written;
  }
  return total;
}

static void finalizeRecordingTask(bool writeOk) {
  if (!recordActive) return;

  recordCaptureActive = false;
  if (kRecordFinalizeDrainMs > 0) {
    // Let audio_in finish a chunk that was already being converted, then drain
    // whatever is still buffered in recordRing.
    vTaskDelay(pdMS_TO_TICKS(kRecordFinalizeDrainMs));
  }

  bool ok = writeOk;
  const uint32_t maxBytes = recordMaxMs * kRecordBytesPerMs;
  while (ok && recordBytes < maxBytes) {
    const size_t available = recordRingAvailableBytes();
    if (available == 0) break;
    const uint32_t remaining = maxBytes - recordBytes;
    size_t want = available;
    if (want > sizeof(recordIoChunk)) want = sizeof(recordIoChunk);
    if (want > remaining) want = remaining;
    want &= ~(size_t)1;
    if (want == 0) break;
    const size_t got = recordRingReadBytes(recordIoChunk, want);
    if (got == 0) break;
    const size_t written = writeRecordBytes(recordFile, recordIoChunk, got);
    recordBytes = recordBytes + (uint32_t)written;
    recordElapsedMs = recordBytes / kRecordBytesPerMs;
    if (written < got) {
      ok = false;
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOG(1, "[audio] record write failed\n");
#endif
      break;
    }
  }

  bool finalizeOk = ok;
  if (recordFile) {
    // LittleFS rewrites the whole file on a write after seek, so only patch
    // the header on SD/FAT; LittleFS files keep the streaming header.
    if (recordUseSd) {
      uint8_t value[4];
      putLe32(value, recordBytes + 36u);
      if (!recordFile.seek(4) || recordFile.write(value, 4) != 4) {
        finalizeOk = false;
#if VUESP_LOG_LEVEL >= 1
        VUESP_LOG(1, "[audio] record header patch failed\n");
#endif
      }
      putLe32(value, recordBytes);
      if (!recordFile.seek(40) || recordFile.write(value, 4) != 4) {
        finalizeOk = false;
#if VUESP_LOG_LEVEL >= 1
        VUESP_LOG(1, "[audio] record data size patch failed\n");
#endif
      }
    }
    recordFile.close();
  } else {
    finalizeOk = false;
  }

  recordCaptureActive = false;
  recordUseSd = false;
  recordActive = false;
  recordPathFull[0] = '\0';
  recordElapsedMs = 0;
  recordMaxMs = 0;
  recordBytes = 0;
  queueAudioEvent("record_done", finalizeOk);
}

static bool startRecordingTask(const IRecordCommand& cmd) {
  recordStarting = true;
  recordUseSd = false;

  char logical[kAudioFullPathSize];
  bool useSd = false;
  if (!cmd.path[0]) {
    char autoPath[kAudioFullPathSize + 16];
    if (!audioMakeRecordPath(false, autoPath, sizeof(autoPath)) ||
        !audioResolvePath(autoPath, true, logical, sizeof(logical), useSd)) {
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOG(1, "[audio] record start: auto path failed\n");
#endif
      recordStarting = false;
      return false;
    }
  } else if (!audioResolvePath(cmd.path, true, logical, sizeof(logical),
                               useSd)) {
#if VUESP_LOG_LEVEL >= 2
    VUESP_LOG(2, "[audio] record start: invalid path\n");
#endif
    recordStarting = false;
    return false;
  }

  if (useSd && !ensureAudioStorage(true)) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] record start: SD not ready\n");
#endif
    recordStarting = false;
    return false;
  }
  fs::FS* volume = audioVolume(useSd);
  if (!volume) {
    recordStarting = false;
    return false;
  }

  storage::ensureDir(*volume, "/audio");
  fs::File file = volume->open(logical, "w");
  if (!file || file.isDirectory()) {
    if (file) file.close();
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] record start: open failed\n");
#endif
    recordStarting = false;
    return false;
  }

  uint8_t header[kWavPcm16MonoHeaderSize];
  if (useSd) {
    wavBuildPcm16MonoHeader(header, 0, kSampleRate);
  } else {
    // Streaming WAV header: avoid seek/write patching on LittleFS.
    wavBuildPcm16MonoHeader(header, 0xFFFFFFFFu, kSampleRate);
    putLe32(header + 4, 0xFFFFFFFFu);
  }
  if (writeRecordBytes(file, header, sizeof(header)) != sizeof(header)) {
    file.close();
    volume->remove(logical);
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] record start: header write failed\n");
#endif
    recordStarting = false;
    return false;
  }

  uint16_t seconds = cmd.seconds;
  if (seconds == 0) seconds = (uint16_t)kRecordDefaultSeconds;
  if (seconds < kRecordMinSeconds) seconds = (uint16_t)kRecordMinSeconds;
  if (seconds > kRecordMaxSeconds) seconds = (uint16_t)kRecordMaxSeconds;

  recordCaptureActive = false;
  recordRingResetLocked();
  recordOverflowCount = 0;
  if (useSd) {
    snprintf(recordPathFull, sizeof(recordPathFull), "sd:%s", logical);
  } else {
    snprintf(recordPathFull, sizeof(recordPathFull), "%s", logical);
  }
  recordFile = file;
  recordUseSd = useSd;
  recordMaxMs = (uint32_t)seconds * 1000u;
  recordElapsedMs = 0;
  recordBytes = 0;
  recordActive = true;
  recordCaptureActive = true;
  recordStarting = false;
  return true;
}

static void audioInTaskMain(void*) {
  int32_t raw[kMicChunkFrames];
  int16_t pcm[kMicChunkFrames];
  for (;;) {
    size_t bytesRead = 0;
    const esp_err_t err =
        i2s_read(I2S_NUM_0, raw, sizeof(raw), &bytesRead,
                 pdMS_TO_TICKS(kMicReadTimeoutMs));
    if (err != ESP_OK) {
      if (err != ESP_ERR_TIMEOUT) {
#if VUESP_LOG_LEVEL >= 1
        VUESP_LOG(1, "[audio] mic i2s_read: %d\n", (int)err);
#endif
      }
      continue;
    }
    if (bytesRead == 0) continue;
    const size_t count = bytesRead / sizeof(int32_t);
    if (count == 0) continue;

    float sum = 0.0f;
    for (size_t i = 0; i < count; i++) {
      const int16_t sample = micPcm16(raw[i]);
      pcm[i] = sample;
      const float normalized = (float)sample / 32768.0f;
      sum += normalized * normalized;
    }
    const float rms = sqrtf(sum / (float)count);
    micLevel = micLevelFromRms(rms);

    if (!recordCaptureActive) continue;
    const size_t want = count * sizeof(int16_t);
    const size_t written =
        recordRingWriteBytes((const uint8_t*)pcm, want);
    if (written < want) {
      recordOverflowCount = recordOverflowCount + 1;
    }
  }
}

static void audioRecordTaskMain(void*) {
  for (;;) {
    IRecordCommand cmd;
    takeRecordCommandTask(cmd);
    if (cmd.command == REC_CMD_START) {
      if (!recordActive) {
        if (!startRecordingTask(cmd)) {
          queueAudioEvent("record_done", false);
        }
      }
    } else if (cmd.command == REC_CMD_STOP) {
      if (recordActive) {
        finalizeRecordingTask(true);
      }
    }

    if (!recordActive) {
      vTaskDelay(pdMS_TO_TICKS(kRecordTaskIdleMs));
      continue;
    }

    const uint32_t maxBytes = recordMaxMs * kRecordBytesPerMs;
    if (recordBytes >= maxBytes) {
      finalizeRecordingTask(true);
      continue;
    }

    const uint32_t remaining = maxBytes - recordBytes;
    const size_t chunkLimit =
        remaining < kRecordChunkBytes ? (size_t)remaining : kRecordChunkBytes;
    const size_t available = recordRingAvailableBytes();
    if (available < chunkLimit) {
      vTaskDelay(pdMS_TO_TICKS(kRecordTaskWaitMs));
      continue;
    }
    const size_t want = available < chunkLimit ? available : chunkLimit;
    const size_t got = recordRingReadBytes(recordIoChunk, want);
    if (got == 0) {
      vTaskDelay(pdMS_TO_TICKS(kRecordTaskWaitMs));
      continue;
    }
    const size_t written = writeRecordBytes(recordFile, recordIoChunk, got);
    recordBytes = recordBytes + (uint32_t)written;
    recordElapsedMs = recordBytes / kRecordBytesPerMs;
    if (written < got) {
#if VUESP_LOG_LEVEL >= 1
      VUESP_LOG(1, "[audio] record write failed\n");
#endif
      finalizeRecordingTask(false);
      continue;
    }
    if (recordBytes >= maxBytes) {
      finalizeRecordingTask(true);
    }
  }
}

static void startAudioInTask() {
  if (audioInTaskHandle) return;
  if (!micReady) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] audio_in task skipped: mic not ready\n");
#endif
    return;
  }
  const BaseType_t created = xTaskCreatePinnedToCore(
      audioInTaskMain, "audio_in", kCaptureTaskStackBytes, nullptr, 21,
      &audioInTaskHandle, 1);
  if (created != pdPASS) {
    audioInTaskHandle = nullptr;
    audioInTaskReady = false;
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] audio_in task create failed\n");
#endif
    return;
  }
  audioInTaskReady = true;
}

static void startAudioRecordTask() {
  if (recordTaskHandle) return;
  const BaseType_t created = xTaskCreatePinnedToCore(
      audioRecordTaskMain, "audio_rec", kRecordTaskStackBytes, nullptr, 5,
      &recordTaskHandle, 1);
  if (created != pdPASS) {
    recordTaskHandle = nullptr;
    recordTaskReady = false;
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] audio_rec task create failed\n");
#endif
    return;
  }
  recordTaskReady = true;
}

#if VUESP_SCRIPT
static bool micLevelHandler(uint8_t, const Value*, Value& result, void*) {
  result.type = VAL_UINT;
  result.uintVal = audioMicLevel();
  return true;
}

static bool beepHandler(uint8_t paramCount, const Value* params, Value& result,
                        void*) {
  if (paramCount < 1 || !params) return false;

  int32_t frequency = 1000;
  if (!valueToInt(params[0], frequency)) return false;
  int32_t duration = 150;
  if (paramCount >= 2) {
    if (!valueToInt(params[1], duration)) return false;
  }

  if (frequency < 100) frequency = 100;
  if (frequency > 10000) frequency = 10000;
  if (duration < 20) duration = 20;
  if (duration > 5000) duration = 5000;

  audioBeep((uint16_t)frequency, (uint16_t)duration);
  result.type = VAL_INT;
  result.intVal = 1;
  return true;
}

static uint16_t clampRecordSeconds(int32_t seconds) {
  if (seconds <= 0) return (uint16_t)kRecordDefaultSeconds;
  if (seconds < (int32_t)kRecordMinSeconds) return (uint16_t)kRecordMinSeconds;
  if (seconds > (int32_t)kRecordMaxSeconds) return (uint16_t)kRecordMaxSeconds;
  return (uint16_t)seconds;
}

static bool playHandler(uint8_t paramCount, const Value* params, Value& result,
                        void*) {
  if (paramCount < 1 || paramCount > 2 || !params) return false;
  char path[kAudioFullPathSize + 16];
  if (!valueToString(params[0], path, sizeof(path))) return false;
  bool loop = false;
  if (paramCount >= 2) {
    int32_t value = 0;
    if (!valueToInt(params[1], value)) return false;
    loop = value != 0;
  }
  result.type = VAL_INT;
  result.intVal = audioPlayFile(path, loop) ? 1 : 0;
  return true;
}

static bool playStopHandler(uint8_t, const Value*, Value& result, void*) {
  audioStopPlayback();
  result.type = VAL_INT;
  result.intVal = 1;
  return true;
}

static bool recordHandler(uint8_t paramCount, const Value* params,
                               Value& result, void*) {
  if (paramCount > 2) return false;
  char path[kAudioFullPathSize + 16];
  const char* pathArg = nullptr;
  int32_t seconds = (int32_t)kRecordDefaultSeconds;

  if (paramCount >= 1) {
    if (!params) return false;
    if (params[0].type == VAL_STRING) {
      if (!valueToString(params[0], path, sizeof(path))) return false;
      pathArg = path;
    } else if (!valueToInt(params[0], seconds)) {
      return false;
    }
  }
  if (paramCount >= 2) {
    if (!valueToInt(params[1], seconds)) return false;
  }

  result.type = VAL_INT;
  result.intVal =
      audioRecordStart(pathArg, clampRecordSeconds(seconds)) ? 1 : 0;
  return true;
}

static bool recordStopHandler(uint8_t, const Value*, Value& result, void*) {
  result.type = VAL_INT;
  result.intVal = audioRecordStop() ? 1 : 0;
  return true;
}
#endif

void audioRefreshStorageInfo() {
  uint64_t fsFree = 0;
  const uint64_t fsTotal = LittleFS.totalBytes();
  const uint64_t fsUsed = LittleFS.usedBytes();
  if (fsTotal > fsUsed) fsFree = fsTotal - fsUsed;

  bool sdReadyNow = false;
  uint64_t sdFree = 0;
#if VUESP_STORAGE_SD
  sdReadyNow = sdReady();
  if (sdReadyNow) {
    uint64_t sdTotal = 0;
    uint64_t sdUsed = 0;
    if (sdInfo(sdTotal, sdUsed) && sdTotal > sdUsed) {
      sdFree = sdTotal - sdUsed;
    }
  }
#endif

  portENTER_CRITICAL(&storageInfoMux);
  storageFsFreeBytes = fsFree;
  storageSdFreeBytes = sdFree;
  storageSdReadyCached = sdReadyNow;
  portEXIT_CRITICAL(&storageInfoMux);
}

uint64_t audioFsFreeBytes() {
  portENTER_CRITICAL(&storageInfoMux);
  const uint64_t value = storageFsFreeBytes;
  portEXIT_CRITICAL(&storageInfoMux);
  return value;
}

uint64_t audioSdFreeBytes() {
  portENTER_CRITICAL(&storageInfoMux);
  const uint64_t value = storageSdFreeBytes;
  portEXIT_CRITICAL(&storageInfoMux);
  return value;
}

bool audioSdReadyCached() {
  portENTER_CRITICAL(&storageInfoMux);
  const bool value = storageSdReadyCached;
  portEXIT_CRITICAL(&storageInfoMux);
  return value;
}

void audioSetup() {
  if (!audioMutex) audioMutex = xSemaphoreCreateMutex();
  setupMic();
  setupSpeaker();

  IAudioConfig blob = {kMicGainDefault, kSpeakerVolumeDefault};
  if (configStore.read("audio", &blob, sizeof(blob), kAudioConfigVersion) ==
      TConfigStatus::Ok) {
    const uint8_t loadedMicGain = clampMicGain(blob.micGain);
    const uint8_t loadedVolume = clampSpeakerVolume(blob.volume);
    audioLock();
    micGain = loadedMicGain;
    speakerVolume = loadedVolume;
    audioUnlock();
  }

  audioRefreshStorageInfo();
  storageInfoRefreshed = true;
  lastStorageInfoMs = millis();

  setupAudioRing();
  setupRecordRing();
  startAudioTask();
  startAudioInTask();
  startAudioRecordTask();

#if VUESP_SCRIPT
  bytecodeService.vm().registerFunction(3, beepHandler);
  bytecodeService.vm().registerFunction(4, micLevelHandler);
  bytecodeService.vm().registerFunction(9, playHandler);
  bytecodeService.vm().registerFunction(10, playStopHandler);
  bytecodeService.vm().registerFunction(11, recordHandler);
  bytecodeService.vm().registerFunction(12, recordStopHandler);
#endif
}

void loopAudio(uint32_t now) {
  if (!recordActive && !recordStarting &&
      (!storageInfoRefreshed ||
       (uint32_t)(now - lastStorageInfoMs) >= kStorageInfoRefreshMs)) {
    audioRefreshStorageInfo();
    lastStorageInfoMs = now;
    storageInfoRefreshed = true;
  }

  uint8_t requestedMicGain = 0;
  uint8_t requestedVolume = 0;
  if (takeSettingsRequest(requestedMicGain, requestedVolume)) {
    const uint8_t nextMicGain = clampMicGain(requestedMicGain);
    const uint8_t nextVolume = clampSpeakerVolume(requestedVolume);
    bool changed = false;
    audioLock();
    if (nextMicGain != micGain || nextVolume != speakerVolume) {
      micGain = nextMicGain;
      speakerVolume = nextVolume;
      changed = true;
    }
    audioUnlock();
    if (changed) {
      const IAudioConfig blob = {nextMicGain, nextVolume};
      configStore.write("audio", &blob, sizeof(blob), kAudioConfigVersion);
    }
  }

  const IAudioRequest request = takeAudioRequest();
  if (request.command == AUDIO_REQ_PLAY) {
    audioPlayFile(request.path, request.loop);
  } else if (request.command == AUDIO_REQ_PLAY_STOP) {
    audioStopPlayback();
  }

  flushQueuedAudioEvents();
}

void audioBeep(uint16_t freq, uint16_t ms) {
  if (freq < 100) freq = 100;
  if (freq > 10000) freq = 10000;
  if (ms < 20) ms = 20;
  if (ms > 5000) ms = 5000;
  if (!txReady || !audioTaskReady) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] beep: speaker not ready\n");
#endif
    return;
  }

  portENTER_CRITICAL(&beepRequestMux);
  beepReqFreq = freq;
  beepReqMs = ms;
  beepRequested = true;
  portEXIT_CRITICAL(&beepRequestMux);
}

uint8_t audioMicLevel() {
  return micLevel;
}

bool audioRequestSettings(uint8_t micGainValue, uint8_t volume) {
  const uint8_t nextMicGain = clampMicGain(micGainValue);
  const uint8_t nextVolume = clampSpeakerVolume(volume);
  portENTER_CRITICAL(&audioSettingsMux);
  pendingMicGain = nextMicGain;
  pendingVolume = nextVolume;
  settingsPending = true;
  portEXIT_CRITICAL(&audioSettingsMux);
  return true;
}

uint8_t audioMicGain() {
  return micGain;
}

uint8_t audioSpeakerVolume() {
  return speakerVolume;
}

bool audioRecordStart(const char* pathOrNull, uint16_t seconds) {
  if (seconds == 0) seconds = (uint16_t)kRecordDefaultSeconds;
  if (seconds < kRecordMinSeconds) seconds = (uint16_t)kRecordMinSeconds;
  if (seconds > kRecordMaxSeconds) seconds = (uint16_t)kRecordMaxSeconds;

  if (!micReady || !audioInTaskReady || !recordTaskReady) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] record start: audio not ready\n");
#endif
    return false;
  }
  if (!recordRing.data || recordRing.capacity == 0) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] record start: ring not ready\n");
#endif
    return false;
  }

  const char* source = (pathOrNull && pathOrNull[0]) ? pathOrNull : "";
  if (source[0]) {
    char logical[kAudioFullPathSize];
    bool useSd = false;
    if (!audioResolvePath(source, true, logical, sizeof(logical), useSd)) {
#if VUESP_LOG_LEVEL >= 2
      VUESP_LOG(2, "[audio] record start: invalid path\n");
#endif
      return false;
    }
  }
  const size_t len = strlen(source);
  if (len >= kAudioRequestPathSize) return false;

  portENTER_CRITICAL(&recordCommandMux);
  if (recordActive || recordStarting ||
      recordCommand.command == REC_CMD_START) {
    portEXIT_CRITICAL(&recordCommandMux);
#if VUESP_LOG_LEVEL >= 2
    VUESP_LOG(2, "[audio] record start: busy\n");
#endif
    return false;
  }
  recordCommand.command = REC_CMD_START;
  recordCommand.seconds = seconds;
  memcpy(recordCommand.path, source, len + 1);
  portEXIT_CRITICAL(&recordCommandMux);
  return true;
}

bool audioRecordStop() {
  portENTER_CRITICAL(&recordCommandMux);
  const bool active = recordActive || recordStarting ||
                      recordCommand.command != REC_CMD_NONE;
  if (active) {
    recordCommand.command = REC_CMD_STOP;
    recordCommand.path[0] = '\0';
    recordCommand.seconds = 0;
  }
  portEXIT_CRITICAL(&recordCommandMux);
  return active;
}

bool audioIsRecording() { return recordActive; }

const char* audioRecordFile() {
  return recordActive ? recordPathFull : "";
}

uint32_t audioRecordElapsedMs() {
  return recordActive ? recordElapsedMs : 0;
}

uint32_t audioRecordMaxMs() {
  return recordActive ? recordMaxMs : 0;
}

bool audioPlayFile(const char* path, bool loop) {
  if (!path || !path[0]) return false;
  if (!txReady || !audioTaskReady) {
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[audio] play: speaker not ready\n");
#endif
    return false;
  }

  char logical[kAudioFullPathSize];
  bool useSd = false;
  if (!audioResolvePath(path, true, logical, sizeof(logical), useSd)) {
#if VUESP_LOG_LEVEL >= 2
    VUESP_LOG(2, "[audio] play: invalid path\n");
#endif
    return false;
  }

  char full[kAudioRequestPathSize];
  const int written = useSd
                          ? snprintf(full, sizeof(full), "sd:%s", logical)
                          : snprintf(full, sizeof(full), "%s", logical);
  if (written <= 0 || (size_t)written >= sizeof(full)) return false;

  clearPendingBeepRequest();
  setPlayCommand(PLAY_CMD_START, full, loop);
  return true;
}

void audioStopPlayback() {
  if (!audioTaskReady) return;
  setPlayCommand(PLAY_CMD_STOP, nullptr, false);
}

bool audioRequestRecordStart(const char* pathOrNull, uint16_t seconds) {
  return audioRecordStart(pathOrNull, seconds);
}

bool audioRequestRecordStop() {
  return audioRecordStop();
}

bool audioRequestPlay(const char* path, bool loop) {
  if (!path || !path[0]) return false;
  char logical[kAudioFullPathSize];
  bool useSd = false;
  if (!audioResolvePath(path, true, logical, sizeof(logical), useSd)) {
    return false;
  }
  return enqueueAudioRequest(AUDIO_REQ_PLAY, path, loop, 0, false);
}

bool audioRequestPlayStop() {
  return enqueueAudioRequest(AUDIO_REQ_PLAY_STOP, nullptr, false, 0, true);
}

bool audioIsPlaying() { return playActive; }

const char* audioPlayFile() {
  return playActive ? playPathFull : "";
}

uint32_t audioPlayPositionMs() {
  return playActive ? playPositionMs : 0;
}

uint32_t audioPlayDurationMs() {
  return playActive ? playDurationMs : 0;
}

bool audioPlayLoop() {
  return playActive ? playLoop : false;
}

uint32_t audioUnderrunCount() {
  return underrunCount;
}

uint32_t audioRecordOverflowCount() {
  return recordOverflowCount;
}
