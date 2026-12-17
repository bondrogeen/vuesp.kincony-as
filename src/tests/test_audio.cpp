#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../audio/audio_ring.h"
#include "../audio/mp3_source.h"
#include "../audio/pcm.h"
#include "../audio/wav.h"

static int failures = 0;

static void expect(bool condition, const char* message) {
  if (!condition) {
    printf("FAIL: %s\n", message);
    failures++;
  }
}

static void writeLe16(uint8_t* p, uint16_t value) {
  p[0] = (uint8_t)(value & 0xFF);
  p[1] = (uint8_t)((value >> 8) & 0xFF);
}

static void writeLe32(uint8_t* p, uint32_t value) {
  p[0] = (uint8_t)(value & 0xFF);
  p[1] = (uint8_t)((value >> 8) & 0xFF);
  p[2] = (uint8_t)((value >> 16) & 0xFF);
  p[3] = (uint8_t)((value >> 24) & 0xFF);
}

static size_t appendChunk(uint8_t* out, size_t pos, const char* id,
                          const uint8_t* payload, uint32_t size) {
  memcpy(out + pos, id, 4);
  writeLe32(out + pos + 4, size);
  if (size > 0 && payload) memcpy(out + pos + 8, payload, size);
  pos += 8 + size;
  if (size & 1u) out[pos++] = 0;
  return pos;
}

static size_t buildWav(uint8_t* out, uint16_t format, uint16_t channels,
                       uint32_t sampleRate, uint16_t bits, uint32_t dataSize,
                       const uint8_t* data, bool unknownChunk) {
  size_t pos = 12;
  if (unknownChunk) {
    const uint8_t list[3] = {1, 2, 3};
    pos = appendChunk(out, pos, "LIST", list, sizeof(list));
  }
  uint8_t fmt[16];
  writeLe16(fmt + 0, format);
  writeLe16(fmt + 2, channels);
  writeLe32(fmt + 4, sampleRate);
  const uint16_t blockAlign =
      (uint16_t)(channels * (bits / 8));
  writeLe32(fmt + 8, sampleRate * blockAlign);
  writeLe16(fmt + 12, blockAlign);
  writeLe16(fmt + 14, bits);
  pos = appendChunk(out, pos, "fmt ", fmt, sizeof(fmt));
  pos = appendChunk(out, pos, "data", data, dataSize);
  memcpy(out, "RIFF", 4);
  writeLe32(out + 4, (uint32_t)(pos - 8));
  memcpy(out + 8, "WAVE", 4);
  return pos;
}

static void testRiffAndChunkHeaders() {
  uint8_t header[12] = {'R', 'I', 'F', 'F', 0x24, 0, 0, 0,
                        'W', 'A', 'V', 'E'};
  uint32_t riffSize = 0;
  expect(wavParseRiffHeader(header, sizeof(header), riffSize), "parse RIFF");
  expect(riffSize == 0x24, "RIFF size");
  expect(!wavParseRiffHeader(header, 11, riffSize), "reject short RIFF");
  expect(!wavParseRiffHeader(nullptr, sizeof(header), riffSize),
         "reject null RIFF");
  header[0] = 'R';
  header[3] = 'X';
  expect(!wavParseRiffHeader(header, sizeof(header), riffSize),
         "reject RIFX");

  uint8_t chunk[8] = {'d', 'a', 't', 'a', 0x78, 0x56, 0x34, 0x12};
  char id[5];
  uint32_t size = 0;
  expect(wavParseChunkHeader(chunk, sizeof(chunk), id, size),
         "parse chunk header");
  expect(strcmp(id, "data") == 0, "chunk id");
  expect(size == 0x12345678u, "chunk size little endian");
  expect(!wavParseChunkHeader(chunk, 7, id, size), "reject short chunk");
  expect(!wavParseChunkHeader(nullptr, 8, id, size), "reject null chunk");

  expect(wavChunkPaddedSize(0) == 0, "pad 0");
  expect(wavChunkPaddedSize(3) == 4, "pad 3");
  expect(wavChunkPaddedSize(4) == 4, "pad 4");
  expect(wavChunkPaddedSize(5) == 6, "pad 5");
}

static void testFmtValidation() {
  uint8_t fmt[16];
  WavInfo info = {};

  // Mono 16-bit 16 kHz.
  writeLe16(fmt + 0, 1);
  writeLe16(fmt + 2, 1);
  writeLe32(fmt + 4, 16000);
  writeLe32(fmt + 8, 32000);
  writeLe16(fmt + 12, 2);
  writeLe16(fmt + 14, 16);
  expect(wavParseFmt(fmt, sizeof(fmt), info), "mono 16-bit fmt");
  expect(info.audioFormat == 1 && info.channels == 1, "mono channels");
  expect(info.sampleRate == 16000 && info.bitsPerSample == 16, "mono rate");
  expect(info.byteRate == 32000 && info.blockAlign == 2, "mono byte rate");

  // Stereo 8-bit 8 kHz.
  writeLe16(fmt + 0, 1);
  writeLe16(fmt + 2, 2);
  writeLe32(fmt + 4, 8000);
  writeLe32(fmt + 8, 16000);
  writeLe16(fmt + 12, 2);
  writeLe16(fmt + 14, 8);
  expect(wavParseFmt(fmt, sizeof(fmt), info), "stereo 8-bit fmt");
  expect(info.channels == 2 && info.bitsPerSample == 8, "stereo 8-bit params");
  expect(info.sampleRate == 8000 && info.blockAlign == 2, "stereo 8k params");

  // Stereo 16-bit 96 kHz upper bound.
  writeLe16(fmt + 0, 1);
  writeLe16(fmt + 2, 2);
  writeLe32(fmt + 4, 96000);
  writeLe32(fmt + 8, 384000);
  writeLe16(fmt + 12, 4);
  writeLe16(fmt + 14, 16);
  expect(wavParseFmt(fmt, sizeof(fmt), info), "stereo 16-bit 96 kHz");
  expect(info.blockAlign == 4 && info.byteRate == 384000, "96k byte rate");

  // Non-PCM format.
  writeLe16(fmt + 0, 3);
  expect(!wavParseFmt(fmt, sizeof(fmt), info), "reject non-PCM");

  // Unsupported bits, channels and rates.
  writeLe16(fmt + 0, 1);
  writeLe16(fmt + 2, 1);
  writeLe32(fmt + 4, 16000);
  writeLe32(fmt + 8, 48000);
  writeLe16(fmt + 12, 3);
  writeLe16(fmt + 14, 24);
  expect(!wavParseFmt(fmt, sizeof(fmt), info), "reject 24-bit");

  writeLe16(fmt + 12, 4);
  writeLe16(fmt + 14, 16);
  writeLe16(fmt + 2, 3);
  expect(!wavParseFmt(fmt, sizeof(fmt), info), "reject 3 channels");

  writeLe16(fmt + 2, 1);
  writeLe16(fmt + 12, 2);
  writeLe32(fmt + 4, 7999);
  expect(!wavParseFmt(fmt, sizeof(fmt), info), "reject 7999 Hz");

  writeLe32(fmt + 4, 96001);
  expect(!wavParseFmt(fmt, sizeof(fmt), info), "reject 96001 Hz");

  writeLe32(fmt + 4, 16000);
  writeLe16(fmt + 12, 4);
  expect(!wavParseFmt(fmt, sizeof(fmt), info), "reject bad block align");

  expect(!wavParseFmt(fmt, 15, info), "reject short fmt");
  expect(!wavParseFmt(nullptr, 16, info), "reject null fmt");
}

static void testParseBufferAndBuilder() {
  uint8_t wav[256];
  const uint8_t samples[8] = {1, 0, 2, 0, 3, 0, 4, 0};
  size_t total = buildWav(wav, 1, 1, 16000, 16, sizeof(samples), samples,
                          true);
  WavInfo info = {};
  expect(wavParseBuffer(wav, total, info), "parse WAV with unknown chunk");
  expect(info.audioFormat == 1 && info.channels == 1, "parsed fmt fields");
  expect(info.sampleRate == 16000 && info.bitsPerSample == 16,
         "parsed rate/bits");
  expect(info.dataOffset == 56, "data offset skips padded unknown chunk");
  expect(info.dataSize == sizeof(samples), "data size");

  // Data must come after fmt.
  uint8_t badOrder[64];
  size_t pos = 12;
  pos = appendChunk(badOrder, pos, "data", samples, 2);
  uint8_t fmt[16];
  writeLe16(fmt + 0, 1);
  writeLe16(fmt + 2, 1);
  writeLe32(fmt + 4, 16000);
  writeLe32(fmt + 8, 32000);
  writeLe16(fmt + 12, 2);
  writeLe16(fmt + 14, 16);
  pos = appendChunk(badOrder, pos, "fmt ", fmt, sizeof(fmt));
  memcpy(badOrder, "RIFF", 4);
  writeLe32(badOrder + 4, (uint32_t)(pos - 8));
  memcpy(badOrder + 8, "WAVE", 4);
  expect(!wavParseBuffer(badOrder, pos, info), "reject data before fmt");

  // Truncated data chunk.
  expect(!wavParseBuffer(wav, total - 1, info), "reject truncated data");

  // Missing data chunk.
  uint8_t noData[64];
  pos = 12;
  pos = appendChunk(noData, pos, "fmt ", fmt, sizeof(fmt));
  memcpy(noData, "RIFF", 4);
  writeLe32(noData + 4, (uint32_t)(pos - 8));
  memcpy(noData + 8, "WAVE", 4);
  expect(!wavParseBuffer(noData, pos, info), "reject missing data");

  // Truncated unknown chunk payload / overflow.
  uint8_t badChunk[64];
  memcpy(badChunk, "RIFF", 4);
  writeLe32(badChunk + 4, 40);
  memcpy(badChunk + 8, "WAVE", 4);
  memcpy(badChunk + 12, "JUNK", 4);
  writeLe32(badChunk + 16, 0xFFFFFFF0u);
  expect(!wavParseBuffer(badChunk, 20, info), "reject overflowing chunk");

  expect(!wavParseBuffer(nullptr, total, info), "reject null WAV");
  expect(!wavParseBuffer(wav, 4, info), "reject short WAV");

  // 44-byte recording header builder round-trips through the parser.
  uint8_t built[44 + 10];
  wavBuildPcm16MonoHeader(built, 10, 16000);
  memset(built + 44, 0, 10);
  WavInfo builtInfo = {};
  expect(wavParseBuffer(built, sizeof(built), builtInfo),
         "parse built 44-byte header");
  expect(builtInfo.audioFormat == 1 && builtInfo.channels == 1,
         "built fmt");
  expect(builtInfo.sampleRate == 16000 && builtInfo.bitsPerSample == 16,
         "built rate/bits");
  expect(builtInfo.byteRate == 32000 && builtInfo.blockAlign == 2,
         "built byte rate/align");
  expect(builtInfo.dataOffset == 44, "built data offset");
  expect(builtInfo.dataSize == 10, "built data size");
}

static void testPcmConversion() {
  // Mono 16-bit.
  const uint8_t mono16[] = {0x34, 0x12, 0xFE, 0xFF, 0xFF, 0x7F, 0x00, 0x80};
  int16_t out[8];
  size_t count = pcmToMonoS16(mono16, sizeof(mono16), 1, 16, out, 8);
  expect(count == 4, "mono16 count");
  expect(out[0] == 0x1234, "mono16 value");
  expect(out[1] == -2, "mono16 negative");
  expect(out[2] == 32767, "mono16 max");
  expect(out[3] == -32768, "mono16 min");

  // Stereo 16-bit averaging.
  const uint8_t stereo16[] = {
      0xE8, 0x03, 0xD0, 0x07,  // 1000, 2000 -> 1500
      0x18, 0xFC, 0x00, 0x00,  // -1000, 0 -> -500
      0x01, 0x00, 0x02, 0x00,  // 1, 2 -> 1
  };
  count = pcmToMonoS16(stereo16, sizeof(stereo16), 2, 16, out, 8);
  expect(count == 3, "stereo16 count");
  expect(out[0] == 1500, "stereo16 average");
  expect(out[1] == -500, "stereo16 negative average");
  expect(out[2] == 1, "stereo16 truncating average");

  // Mono 8-bit unsigned expansion.
  const uint8_t mono8[] = {0, 128, 255};
  count = pcmToMonoS16(mono8, sizeof(mono8), 1, 8, out, 8);
  expect(count == 3, "mono8 count");
  expect(out[0] == -32768, "8-bit zero");
  expect(out[1] == 0, "8-bit midpoint");
  expect(out[2] == 32512, "8-bit max");

  // Stereo 8-bit average of converted channels.
  const uint8_t stereo8[] = {0, 255, 128, 128, 64, 192};
  count = pcmToMonoS16(stereo8, sizeof(stereo8), 2, 8, out, 8);
  expect(count == 3, "stereo8 count");
  expect(out[0] == -128, "stereo8 average extremes");
  expect(out[1] == 0, "stereo8 midpoint");
  expect(out[2] == 0, "stereo8 symmetric");

  // Output capacity limit and trailing incomplete frame.
  int16_t guarded[4] = {0, 0, 12345, 12345};
  count = pcmToMonoS16(mono16, sizeof(mono16), 1, 16, guarded, 2);
  expect(count == 2, "capacity bounds count");
  expect(guarded[1] == -2, "capacity bounds value");
  expect(guarded[2] == 12345 && guarded[3] == 12345,
         "capacity prevents overflow");

  const uint8_t partial[] = {0x34, 0x12, 0x56};
  count = pcmToMonoS16(partial, sizeof(partial), 1, 16, out, 8);
  expect(count == 1 && out[0] == 0x1234, "ignore trailing partial frame");

  // Invalid arguments.
  expect(pcmToMonoS16(nullptr, sizeof(mono16), 1, 16, out, 8) == 0,
         "reject null input");
  expect(pcmToMonoS16(mono16, sizeof(mono16), 1, 16, nullptr, 8) == 0,
         "reject null output");
  expect(pcmToMonoS16(mono16, sizeof(mono16), 1, 16, out, 0) == 0,
         "reject zero capacity");
  expect(pcmToMonoS16(mono16, sizeof(mono16), 3, 16, out, 8) == 0,
         "reject 3 channels");
  expect(pcmToMonoS16(mono16, sizeof(mono16), 1, 24, out, 8) == 0,
         "reject 24-bit input");
  expect(pcmToMonoS16(mono16, 1, 1, 16, out, 8) == 0,
         "reject short input");
}

static void testPcmGain() {
  // gain=1 leaves the sample unchanged.
  expect(pcmApplyGain(0, 1) == 0, "gain 1 zero");
  expect(pcmApplyGain(12345, 1) == 12345, "gain 1 positive");
  expect(pcmApplyGain(-12345, 1) == -12345, "gain 1 negative");
  expect(pcmApplyGain(INT16_MAX, 1) == INT16_MAX, "gain 1 max");
  expect(pcmApplyGain(INT16_MIN, 1) == INT16_MIN, "gain 1 min");

  // normal multiplication.
  expect(pcmApplyGain(1000, 16) == 16000, "gain 16 positive");
  expect(pcmApplyGain(-1000, 16) == -16000, "gain 16 negative");
  expect(pcmApplyGain(0, 16) == 0, "gain 16 zero");

  // saturation on positive and negative limits.
  expect(pcmApplyGain(30000, 2) == INT16_MAX, "gain saturates positive");
  expect(pcmApplyGain(-30000, 2) == INT16_MIN, "gain saturates negative");
  expect(pcmApplyGain(INT16_MAX, 64) == INT16_MAX, "gain max saturates");
  expect(pcmApplyGain(INT16_MIN, 64) == INT16_MIN, "gain min saturates");
  expect(pcmApplyGain(100, 64) == 6400, "gain 64 multiplication");

  // gain=0 is treated as 1 per implementation.
  expect(pcmApplyGain(1000, 0) == 1000, "gain 0 positive is 1");
  expect(pcmApplyGain(-1000, 0) == -1000, "gain 0 negative is 1");
  expect(pcmApplyGain(INT16_MIN, 0) == INT16_MIN, "gain 0 min is 1");
}

static void testPcmVolume() {
  // 0 returns silence.
  expect(pcmApplyVolume(0, 0) == 0, "volume 0 zero");
  expect(pcmApplyVolume(1000, 0) == 0, "volume 0 positive");
  expect(pcmApplyVolume(-1000, 0) == 0, "volume 0 negative");
  expect(pcmApplyVolume(INT16_MAX, 0) == 0, "volume 0 max");
  expect(pcmApplyVolume(INT16_MIN, 0) == 0, "volume 0 min");

  // 100 returns the original sample.
  expect(pcmApplyVolume(1000, 100) == 1000, "volume 100 positive");
  expect(pcmApplyVolume(-1000, 100) == -1000, "volume 100 negative");
  expect(pcmApplyVolume(INT16_MAX, 100) == INT16_MAX, "volume 100 max");
  expect(pcmApplyVolume(INT16_MIN, 100) == INT16_MIN, "volume 100 min");

  // 50 scales with rounding away from zero at .5.
  expect(pcmApplyVolume(1000, 50) == 500, "volume 50 exact positive");
  expect(pcmApplyVolume(-1000, 50) == -500, "volume 50 exact negative");
  // 32767*50 = 1638350 -> (1638350+50)/100 = 16384
  expect(pcmApplyVolume(INT16_MAX, 50) == 16384, "volume 50 max");
  // -32768*50 = -1638400 -> (-1638400-50)/100 = -16384.5 -> -16384 (trunc)
  expect(pcmApplyVolume(INT16_MIN, 50) == -16384, "volume 50 min");

  // Rounding cases.
  // 1*50 = 50 -> (50+50)/100 = 1
  expect(pcmApplyVolume(1, 50) == 1, "volume 50 rounds half up");
  // -1*50 = -50 -> (-50-50)/100 = -1
  expect(pcmApplyVolume(-1, 50) == -1, "volume 50 rounds half down");
  // 3*50 = 150 -> (150+50)/100 = 2
  expect(pcmApplyVolume(3, 50) == 2, "volume 50 rounds 1.5 to 2");
  // -3*50 = -150 -> (-150-50)/100 = -2
  expect(pcmApplyVolume(-3, 50) == -2, "volume 50 rounds -1.5 to -2");
  // 1*25 = 25 -> (25+50)/100 = 0
  expect(pcmApplyVolume(1, 25) == 0, "volume 25 rounds below half to 0");

  // percent > 100 is clamped to 100.
  expect(pcmApplyVolume(1000, 200) == 1000, "volume 200 clamps positive");
  expect(pcmApplyVolume(-1000, 200) == -1000, "volume 200 clamps negative");
  expect(pcmApplyVolume(INT16_MAX, 101) == INT16_MAX,
         "volume 101 clamps max");
  expect(pcmApplyVolume(INT16_MIN, 255) == INT16_MIN,
         "volume 255 clamps min");
}

static void testAudioRing() {
  uint8_t storage[8];
  AudioRing ring;
  audioRingInit(&ring, storage, sizeof(storage));
  expect(audioRingAvailable(&ring) == 0, "ring starts empty");
  expect(audioRingFree(&ring) == sizeof(storage),
         "ring starts with full free space");

  const uint8_t firstData[6] = {0, 1, 2, 3, 4, 5};
  expect(audioRingWrite(&ring, firstData, 6) == 6, "ring write 6");
  expect(audioRingAvailable(&ring) == 6, "ring available 6");
  expect(audioRingFree(&ring) == 2, "ring free 2");

  uint8_t out[8] = {};
  expect(audioRingRead(&ring, out, 4) == 4, "ring partial read 4");
  expect(memcmp(out, firstData, 4) == 0, "ring partial read data");
  expect(audioRingAvailable(&ring) == 2, "ring available after partial read");
  expect(audioRingFree(&ring) == 6, "ring free after partial read");
  expect(audioRingRead(&ring, out, 2) == 2 && out[0] == 4 && out[1] == 5,
         "ring read remainder");
  expect(audioRingRead(&ring, out, 1) == 0, "ring read empty buffer");

  // Write across the physical end of the caller-owned storage.
  expect(audioRingWrite(&ring, firstData, 6) == 6, "ring write before wrap");
  expect(audioRingRead(&ring, out, 4) == 4, "ring read before wrap");
  const uint8_t wrapData[4] = {6, 7, 8, 9};
  expect(audioRingWrite(&ring, wrapData, 4) == 4, "ring wrap write");
  expect(audioRingAvailable(&ring) == 6, "ring available after wrap");
  expect(audioRingRead(&ring, out, 6) == 6, "ring wrap read");
  const uint8_t expected[6] = {4, 5, 6, 7, 8, 9};
  expect(memcmp(out, expected, sizeof(expected)) == 0, "ring wrap data");

  // Overflow: only the free tail is accepted and the rest is dropped.
  expect(audioRingWrite(&ring, firstData, 6) == 6, "ring fill 6");
  expect(audioRingWrite(&ring, wrapData, 4) == 2, "ring partial write 2");
  expect(audioRingAvailable(&ring) == 8, "ring full after partial write");
  expect(audioRingFree(&ring) == 0, "ring free 0 when full");
  expect(audioRingWrite(&ring, wrapData, 1) == 0,
         "ring rejects write when full");
  expect(audioRingRead(&ring, out, 8) == 8, "ring read full buffer");
  const uint8_t fullExpected[8] = {0, 1, 2, 3, 4, 5, 6, 7};
  expect(memcmp(out, fullExpected, sizeof(fullExpected)) == 0,
         "ring data after partial write");
  expect(audioRingAvailable(&ring) == 0, "ring empty after full read");

  // Reset drops buffered data and keeps the storage binding.
  expect(audioRingWrite(&ring, firstData, 3) == 3, "ring write before reset");
  audioRingReset(&ring);
  expect(audioRingAvailable(&ring) == 0, "ring reset available 0");
  expect(audioRingFree(&ring) == sizeof(storage), "ring reset free capacity");
  expect(ring.head == 0 && ring.tail == 0 && ring.used == 0,
         "ring reset counters");
  expect(audioRingWrite(&ring, firstData, 4) == 4, "ring write after reset");
  expect(audioRingRead(&ring, out, 4) == 4, "ring read after reset");
  expect(memcmp(out, firstData, 4) == 0, "ring data after reset");

  // Single-byte capacity exercises head/tail wrap arithmetic at the limit.
  uint8_t one[1];
  AudioRing single;
  audioRingInit(&single, one, sizeof(one));
  const uint8_t value = 0x5A;
  expect(audioRingWrite(&single, &value, 1) == 1, "ring capacity 1 write");
  expect(audioRingFree(&single) == 0, "ring capacity 1 full");
  expect(audioRingWrite(&single, &value, 1) == 0,
         "ring capacity 1 rejects overflow");
  uint8_t oneOut = 0;
  expect(audioRingRead(&single, &oneOut, 1) == 1 && oneOut == value,
         "ring capacity 1 read");

  // Invalid arguments and null storage.
  audioRingInit(nullptr, storage, sizeof(storage));
  audioRingReset(nullptr);
  expect(audioRingAvailable(nullptr) == 0, "ring null available");
  expect(audioRingFree(nullptr) == 0, "ring null free");
  expect(audioRingWrite(nullptr, firstData, 1) == 0, "ring null write");
  expect(audioRingRead(nullptr, out, 1) == 0, "ring null read");
  expect(audioRingWrite(&ring, nullptr, 1) == 0, "ring write null src");
  expect(audioRingWrite(&ring, firstData, 0) == 0, "ring write zero len");
  expect(audioRingRead(&ring, nullptr, 1) == 0, "ring read null dst");
  expect(audioRingRead(&ring, out, 0) == 0, "ring read zero len");

  AudioRing nullRing;
  audioRingInit(&nullRing, nullptr, 16);
  expect(nullRing.capacity == 0, "ring null buffer capacity 0");
  expect(audioRingAvailable(&nullRing) == 0, "ring null buffer available 0");
  expect(audioRingFree(&nullRing) == 0, "ring null buffer free 0");
  expect(audioRingWrite(&nullRing, firstData, 1) == 0,
         "ring null buffer write");
  expect(audioRingRead(&nullRing, out, 1) == 0, "ring null buffer read");

  audioRingInit(&nullRing, storage, 0);
  expect(nullRing.capacity == 0, "ring zero capacity");
  expect(audioRingFree(&nullRing) == 0, "ring zero capacity free 0");
  expect(audioRingWrite(&nullRing, firstData, 1) == 0,
         "ring zero capacity write");
  expect(audioRingRead(&nullRing, out, 1) == 0, "ring zero capacity read");
}

struct MemoryReader {
  const uint8_t* data;
  size_t size;
  size_t pos;
  size_t maxChunk;
};

static size_t memoryRead(void* ctx, uint8_t* dst, size_t maxLen) {
  MemoryReader* reader = (MemoryReader*)ctx;
  if (!reader || !dst || reader->pos >= reader->size) return 0;
  const size_t remaining = reader->size - reader->pos;
  size_t n = remaining < maxLen ? remaining : maxLen;
  if (reader->maxChunk > 0 && n > reader->maxChunk) n = reader->maxChunk;
  memcpy(dst, reader->data + reader->pos, n);
  reader->pos += n;
  return n;
}

static bool readFile(const char* path, uint8_t** outData, size_t* outSize) {
  FILE* file = fopen(path, "rb");
  if (!file) return false;
  if (fseek(file, 0, SEEK_END) != 0) {
    fclose(file);
    return false;
  }
  const long size = ftell(file);
  if (size <= 0) {
    fclose(file);
    return false;
  }
  rewind(file);
  uint8_t* data = (uint8_t*)malloc((size_t)size);
  if (!data) {
    fclose(file);
    return false;
  }
  const size_t got = fread(data, 1, (size_t)size, file);
  fclose(file);
  if (got != (size_t)size) {
    free(data);
    return false;
  }
  *outData = data;
  *outSize = (size_t)size;
  return true;
}

static bool readTestAudioFile(const char* relativePath, const char* repoPath,
                              const char* rootPath, uint8_t** outData,
                              size_t* outSize) {
  if (readFile(relativePath, outData, outSize)) return true;
  return readFile(repoPath, outData, outSize) ||
         readFile(rootPath, outData, outSize);
}

static size_t mp3AudioOffset(const uint8_t* data, size_t size) {
  if (size < 10 || memcmp(data, "ID3", 3) != 0) return 0;
  const size_t tagSize = ((size_t)(data[6] & 0x7F) << 21) |
                         ((size_t)(data[7] & 0x7F) << 14) |
                         ((size_t)(data[8] & 0x7F) << 7) |
                         ((size_t)(data[9] & 0x7F));
  size_t offset = 10 + tagSize;
  if (data[5] & 0x10) offset += 10;  // ID3v2.4 footer present.
  return offset <= size ? offset : size;
}

static void testMp3SourceEdgeCases() {
  int16_t mono[1152] = {};
  uint8_t inBuf[16384] = {};
  Mp3Source src;
  mp3SourceInit(&src, inBuf, sizeof(inBuf));

  const uint8_t emptyByte = 0;
  MemoryReader empty = {&emptyByte, 0, 0, 0};
  size_t samples = 99;
  uint32_t rate = 99;
  uint32_t bitrate = 99;
  expect(mp3SourceDecode(&src, memoryRead, &empty, mono, 1152, &samples,
                         &rate, &bitrate) == -1,
         "mp3 immediate EOF returns -1");
  expect(samples == 0 && rate == 0 && bitrate == 0,
         "mp3 immediate EOF clears outputs");

  mp3SourceInit(nullptr, inBuf, sizeof(inBuf));
  mp3SourceReset(nullptr);

  Mp3Source nullBuf;
  mp3SourceInit(&nullBuf, nullptr, sizeof(inBuf));
  expect(nullBuf.inCap == 0, "mp3 null input buffer capacity 0");
  MemoryReader empty2 = {&emptyByte, 0, 0, 0};
  expect(mp3SourceDecode(&nullBuf, memoryRead, &empty2, mono, 1152, &samples,
                         &rate, &bitrate) == -1,
         "mp3 null input buffer rejected");

  Mp3Source tiny;
  uint8_t tinyBuf[3] = {};
  mp3SourceInit(&tiny, tinyBuf, sizeof(tinyBuf));
  MemoryReader empty3 = {&emptyByte, 0, 0, 0};
  expect(mp3SourceDecode(&tiny, memoryRead, &empty3, mono, 1152, &samples,
                         &rate, &bitrate) == -1,
         "mp3 tiny input buffer rejected");

  expect(mp3SourceDecode(nullptr, memoryRead, &empty3, mono, 1152, &samples,
                         &rate, &bitrate) == -1,
         "mp3 null source rejected");
  expect(mp3SourceDecode(&src, nullptr, &empty3, mono, 1152, &samples, &rate,
                         &bitrate) == -1,
         "mp3 null read callback rejected");
  expect(mp3SourceDecode(&src, memoryRead, &empty3, nullptr, 1152, &samples,
                         &rate, &bitrate) == -1,
         "mp3 null output rejected");
  expect(mp3SourceDecode(&src, memoryRead, &empty3, mono, 0, &samples, &rate,
                         &bitrate) == -1,
         "mp3 zero output capacity rejected");

  // 100 zero bytes must terminate without decoding or spinning, including
  // when the callback returns small partial chunks.
  uint8_t zeros[100] = {};
  mp3SourceReset(&src);
  MemoryReader zeroReader = {zeros, sizeof(zeros), 0, 0};
  int rc = 0;
  int attempts = 0;
  bool sawFrame = false;
  for (; attempts < 32; attempts++) {
    rc = mp3SourceDecode(&src, memoryRead, &zeroReader, mono, 1152, &samples,
                         &rate, &bitrate);
    if (rc < 0) break;
    if (rc == 1) sawFrame = true;
  }
  expect(rc == -1, "mp3 zero stream ends with -1");
  expect(!sawFrame, "mp3 zero stream produces no frames");

  mp3SourceReset(&src);
  MemoryReader chunkedReader = {zeros, sizeof(zeros), 0, 3};
  rc = 0;
  attempts = 0;
  sawFrame = false;
  for (; attempts < 32; attempts++) {
    rc = mp3SourceDecode(&src, memoryRead, &chunkedReader, mono, 1152, &samples,
                         &rate, &bitrate);
    if (rc < 0) break;
    if (rc == 1) sawFrame = true;
  }
  expect(rc == -1, "mp3 chunked zero stream ends with -1");
  expect(!sawFrame, "mp3 chunked zero stream produces no frames");

  uint8_t garbage[100];
  memset(garbage, 0xA5, sizeof(garbage));
  mp3SourceReset(&src);
  MemoryReader garbageReader = {garbage, sizeof(garbage), 0, 0};
  rc = 0;
  attempts = 0;
  sawFrame = false;
  for (; attempts < 32; attempts++) {
    rc = mp3SourceDecode(&src, memoryRead, &garbageReader, mono, 1152, &samples,
                         &rate, &bitrate);
    if (rc < 0) break;
    if (rc == 1) sawFrame = true;
  }
  expect(rc == -1, "mp3 garbage stream ends with -1");
  expect(!sawFrame, "mp3 garbage stream produces no frames");
}

static void testMp3SourceMusicFile() {
  uint8_t* data = nullptr;
  size_t size = 0;
  if (!readTestAudioFile("../../data/audio/test-music.mp3",
                         "data/audio/test-music.mp3",
                         "../../../data/audio/test-music.mp3", &data, &size)) {
    expect(false, "load data/audio/test-music.mp3");
    return;
  }

  expect(size > 10 && memcmp(data, "ID3", 3) == 0,
         "test-music.mp3 starts with ID3v2 tag");
  expect(data[3] == 4 && data[4] == 0, "test-music.mp3 is ID3v2.4");
  const size_t offset = mp3AudioOffset(data, size);
  expect(offset > 10 && offset < size, "ID3v2 tag skipped");
  expect(offset + 4 <= size && data[offset] == 0xFF &&
             (data[offset + 1] & 0xE0) == 0xE0,
         "first MPEG frame follows ID3v2 tag");

  uint8_t inBuf[16384] = {};
  Mp3Source src;
  mp3SourceInit(&src, inBuf, sizeof(inBuf));
  MemoryReader reader = {data + offset, size - offset, 0, 0};

  int16_t mono[1152] = {};
  int16_t firstFrame[1152] = {};
  size_t firstFrameSamples = 0;
  int frames = 0;
  size_t totalSamples = 0;
  size_t nonzeroFrames = 0;
  bool metadataOk = true;
  bool frameSizesOk = true;
  int rc = 0;
  int iterations = 0;
  for (;;) {
    size_t frameSamples = 0;
    uint32_t frameRate = 0;
    uint32_t frameBitrate = 0;
    rc = mp3SourceDecode(&src, memoryRead, &reader, mono, 1152,
                         &frameSamples, &frameRate, &frameBitrate);
    if (rc < 0) break;
    if (rc == 0) {
      if (++iterations > 10000) {
        expect(false, "mp3 music decode must not spin");
        break;
      }
      continue;
    }
    frames++;
    totalSamples += frameSamples;
    if (frameSamples == 0 || frameSamples > 1152) frameSizesOk = false;
    if (frameRate != 44100 || frameBitrate != 96) metadataOk = false;
    bool frameNonzero = false;
    for (size_t i = 0; i < frameSamples; i++) {
      if (mono[i] != 0) {
        frameNonzero = true;
        break;
      }
    }
    if (frameNonzero) nonzeroFrames++;
    if (frames == 1) {
      firstFrameSamples = frameSamples;
      memcpy(firstFrame, mono, frameSamples * sizeof(int16_t));
    }
  }

  expect(rc == -1, "mp3 music decode ends with -1 at EOF");
  expect(frames > 0, "mp3 music decoded frame count > 0");
  expect(frames >= 400, "mp3 music decoded ~442 frames");
  expect(frameSizesOk, "mp3 music frame sample sizes valid");
  expect(metadataOk, "mp3 music sample rate 44100 and bitrate 96");
  expect(nonzeroFrames > 0, "mp3 music has non-zero samples");
  const size_t expectedSamples = 509184;
  const size_t sampleDiff = totalSamples > expectedSamples
                                ? totalSamples - expectedSamples
                                : expectedSamples - totalSamples;
  expect(sampleDiff <= 1152, "mp3 music decoded ~509184 samples");
  expect(firstFrameSamples == 1152, "mp3 music first frame has 1152 samples");

  // Loop reset replays the first frames identically.
  mp3SourceReset(&src);
  MemoryReader loopReader = {data + offset, size - offset, 0, 0};
  int loopFrames = 0;
  int loopAttempts = 0;
  while (loopFrames < 3 && loopAttempts < 64) {
    loopAttempts++;
    size_t frameSamples = 0;
    uint32_t frameRate = 0;
    uint32_t frameBitrate = 0;
    const int loopRc =
        mp3SourceDecode(&src, memoryRead, &loopReader, mono, 1152,
                        &frameSamples, &frameRate, &frameBitrate);
    if (loopRc < 0) break;
    if (loopRc == 0) continue;
    if (loopFrames == 0) {
      expect(frameSamples == firstFrameSamples &&
                 memcmp(mono, firstFrame, frameSamples * sizeof(int16_t)) == 0,
             "mp3 reset replays first frame identically");
      expect(frameRate == 44100 && frameBitrate == 96,
             "mp3 reset first frame metadata");
    }
    loopFrames++;
  }
  expect(loopFrames == 3, "mp3 reset continues decoding frames");

  free(data);
}

static void testMp3SourceStereo() {
  uint8_t* data = nullptr;
  size_t size = 0;
  if (!readTestAudioFile("fixtures/stereo.mp3",
                         "src/tests/fixtures/stereo.mp3",
                         "../tests/fixtures/stereo.mp3", &data, &size)) {
    expect(false, "load fixtures/stereo.mp3");
    return;
  }

  const size_t offset = mp3AudioOffset(data, size);
  expect(offset + 4 <= size, "stereo fixture has audio data");

  uint8_t inBuf[16384] = {};
  Mp3Source src;
  mp3SourceInit(&src, inBuf, sizeof(inBuf));
  MemoryReader reader = {data + offset, size - offset, 0, 0};

  mp3dec_t refDec;
  mp3dec_init(&refDec);
  int16_t refPcm[MINIMP3_MAX_SAMPLES_PER_FRAME] = {};
  size_t refPos = offset;

  int16_t mono[1152] = {};
  int frames = 0;
  int rc = 0;
  int iterations = 0;
  bool sawStereo = false;
  bool nonzero = false;
  bool averageOk = true;
  bool metadataOk = true;
  for (;;) {
    size_t frameSamples = 0;
    uint32_t frameRate = 0;
    uint32_t frameBitrate = 0;
    rc = mp3SourceDecode(&src, memoryRead, &reader, mono, 1152,
                         &frameSamples, &frameRate, &frameBitrate);
    if (rc < 0) break;
    if (rc == 0) {
      if (++iterations > 1000) {
        expect(false, "mp3 stereo decode must not spin");
        break;
      }
      continue;
    }
    frames++;
    if (frameSamples == 0 || frameSamples > 1152) {
      metadataOk = false;
    }
    if (frameRate != 32000 || frameBitrate != 96) metadataOk = false;
    for (size_t i = 0; i < frameSamples; i++) {
      if (mono[i] != 0) {
        nonzero = true;
        break;
      }
    }

    mp3dec_frame_info_t info = {};
    const int refSamples = mp3dec_decode_frame(
        &refDec, data + refPos, (int)(size - refPos), refPcm, &info);
    if (refSamples != (int)frameSamples) {
      averageOk = false;
    } else {
      if (info.channels == 2) sawStereo = true;
      for (int i = 0; i < refSamples; i++) {
        const int32_t avg =
            ((int32_t)refPcm[i * 2] + (int32_t)refPcm[i * 2 + 1]) / 2;
        if (mono[i] != (int16_t)avg) {
          averageOk = false;
          break;
        }
      }
    }
    if (info.frame_bytes <= 0 ||
        refPos + (size_t)info.frame_bytes > size) {
      averageOk = false;
      break;
    }
    refPos += (size_t)info.frame_bytes;
  }

  expect(rc == -1, "mp3 stereo decode ends with -1");
  expect(frames > 0, "mp3 stereo decoded frames > 0");
  expect(sawStereo, "stereo fixture has two channels");
  expect(nonzero, "mp3 stereo output has non-zero samples");
  expect(metadataOk, "mp3 stereo metadata valid");
  expect(averageOk, "mp3 stereo downmix averages channels");

  free(data);
}

int main() {
  testRiffAndChunkHeaders();
  testFmtValidation();
  testParseBufferAndBuilder();
  testPcmConversion();
  testPcmGain();
  testPcmVolume();
  testAudioRing();
  testMp3SourceEdgeCases();
  testMp3SourceMusicFile();
  testMp3SourceStereo();

  if (failures == 0) {
    printf("All audio tests passed\n");
    return 0;
  }
  printf("%d audio test(s) failed\n", failures);
  return 1;
}
