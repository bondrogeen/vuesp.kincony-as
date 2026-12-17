#include "./audio_api.h"

#include <Arduino.h>
#include <FS.h>
#include <LittleFS.h>
#include <algorithm>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "../const/features.h"
#include "../files/storage.h"
#include "../storage/sd_manager.h"
#include "../webserver/webserver.h"
#include "./audio.h"

namespace {

constexpr uint32_t kFsMaxUpload = 4 * 1024 * 1024;
constexpr uint32_t kSdMaxUpload = 32 * 1024 * 1024;
constexpr size_t kPathBuffer = 96;
constexpr size_t kNameBuffer = 80;
constexpr uint8_t kMicGainMin = 1;
constexpr uint8_t kMicGainMax = 32;
constexpr uint8_t kVolumeMin = 0;
constexpr uint8_t kVolumeMax = 100;

enum UploadState : uint8_t {
  UPLOAD_NONE = 0,
  UPLOAD_ACTIVE,
  UPLOAD_OK,
  UPLOAD_INVALID,
  UPLOAD_BUSY,
  UPLOAD_NOT_READY,
  UPLOAD_TOO_LARGE,
  UPLOAD_FAILED
};

struct IAudioFileEntry {
  String name;
  uint32_t size;
};

void noCache(AsyncWebServerResponse* response) {
  response->addHeader("Cache-Control",
                      "no-store, no-cache, must-revalidate, max-age=0");
  response->addHeader("Pragma", "no-cache");
  response->addHeader("Expires", "0");
}

const AsyncWebParameter* findParam(AsyncWebServerRequest* request,
                                   const char* name) {
  if (!request || !name) return nullptr;
  const AsyncWebParameter* param = request->getParam(name);
  if (param) return param;
  return request->getParam(name, true);
}

bool endsWithIgnoreCase(const String& value, const char* ext) {
  if (!ext) return false;
  const size_t extLen = strlen(ext);
  if (value.length() < extLen) return false;
  const size_t offset = value.length() - extLen;
  for (size_t i = 0; i < extLen; i++) {
    char a = value[offset + i];
    char b = ext[i];
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    if (a != b) return false;
  }
  return true;
}

bool parseRangeParam(const AsyncWebParameter* param, uint8_t minValue,
                     uint8_t maxValue, uint8_t& out) {
  if (!param) return false;
  const String value = param->value();
  if (value.length() == 0) return false;
  uint32_t result = 0;
  for (size_t i = 0; i < value.length(); i++) {
    const char c = value[i];
    if (c < '0' || c > '9') return false;
    result = result * 10u + (uint32_t)(c - '0');
    if (result > maxValue) return false;
  }
  if (result < minValue) return false;
  out = (uint8_t)result;
  return true;
}

void readStorageParam(AsyncWebServerRequest* request, bool& useSd, bool& valid) {
  useSd = false;
  valid = true;
  const AsyncWebParameter* param = findParam(request, "storage");
  if (!param || param->value().length() == 0 || param->value() == "fs") return;
  if (param->value() == "sd") {
    useSd = true;
    return;
  }
  valid = false;
}

// HTTP handlers run in the AsyncTCP task: only query the already-mounted state
// here, never trigger SD mount/SD.begin from this task.
bool sdAvailable() {
#if VUESP_STORAGE_SD
  return sdReady();
#else
  return false;
#endif
}

fs::FS* volumeFor(bool useSd) {
#if VUESP_STORAGE_SD
  if (useSd) return &sdFs();
#else
  if (useSd) return nullptr;
#endif
  return &LittleFS;
}

void sendNotReady(AsyncWebServerRequest* request) {
  request->send(200, RES_TYPE_JSON, "{\"state\":false,\"ready\":false}");
}

bool resolveFileParam(AsyncWebServerRequest* request, bool useSd, bool addWav,
                      String& logical, String& full) {
  const AsyncWebParameter* param = findParam(request, "file");
  if (!param || param->value().length() == 0) return false;

  const String value = param->value();
  const size_t extra = useSd ? 3 : 0;
  if (value.length() + extra >= kPathBuffer) return false;

  char input[kPathBuffer];
  if (useSd) {
    snprintf(input, sizeof(input), "sd:%s", value.c_str());
  } else {
    snprintf(input, sizeof(input), "%s", value.c_str());
  }

  char resolved[kPathBuffer];
  bool resolvedSd = false;
  if (!audioResolvePath(input, addWav, resolved, sizeof(resolved), resolvedSd)) {
    return false;
  }
  if (resolvedSd != useSd) return false;

  logical = resolved;
  char fullBuffer[kPathBuffer];
  if (useSd) {
    snprintf(fullBuffer, sizeof(fullBuffer), "sd:%s", resolved);
  } else {
    snprintf(fullBuffer, sizeof(fullBuffer), "%s", resolved);
  }
  full = fullBuffer;
  return true;
}

void onAudioStatus(AsyncWebServerRequest* request) {
  // Storage info is cached by the main task; never touch FS/SD from async_tcp.
  const uint64_t fsFree = audioFsFreeBytes();
  const bool sdOk = audioSdReadyCached();
  const uint64_t sdFree = audioSdFreeBytes();

  const String recordFile =
      storage::jsonEscape(String(audioRecordFile()));
  const String playFile = storage::jsonEscape(String(audioPlayFile()));

  AsyncResponseStream* response =
      request->beginResponseStream(RES_TYPE_JSON);
  response->printf(
      "{\"state\":true,\"recording\":%s,\"playing\":%s,"
      "\"recordFile\":\"%s\",\"playFile\":\"%s\","
      "\"recordElapsedMs\":%lu,\"recordMaxMs\":%lu,"
      "\"playPositionMs\":%lu,\"playDurationMs\":%lu,\"playLoop\":%s,"
      "\"underruns\":%lu,\"recordOverflows\":%lu,"
      "\"micLevel\":%u,\"micGain\":%u,\"volume\":%u,"
      "\"fsFree\":%llu,\"sdReady\":%s,\"sdFree\":%llu}",
      audioIsRecording() ? "true" : "false",
      audioIsPlaying() ? "true" : "false", recordFile.c_str(),
      playFile.c_str(), (unsigned long)audioRecordElapsedMs(),
      (unsigned long)audioRecordMaxMs(),
      (unsigned long)audioPlayPositionMs(),
      (unsigned long)audioPlayDurationMs(),
      audioPlayLoop() ? "true" : "false",
      (unsigned long)audioUnderrunCount(),
      (unsigned long)audioRecordOverflowCount(), (unsigned)audioMicLevel(),
      (unsigned)audioMicGain(), (unsigned)audioSpeakerVolume(),
      (unsigned long long)fsFree, sdOk ? "true" : "false",
      (unsigned long long)sdFree);
  noCache(response);
  request->send(response);
}

void onAudioSettings(AsyncWebServerRequest* request) {
  const AsyncWebParameter* micParam = findParam(request, "micGain");
  const AsyncWebParameter* volumeParam = findParam(request, "volume");
  if (!micParam && !volumeParam) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }

  uint8_t micGain = audioMicGain();
  uint8_t volume = audioSpeakerVolume();
  if (micParam &&
      !parseRangeParam(micParam, kMicGainMin, kMicGainMax, micGain)) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }
  if (volumeParam &&
      !parseRangeParam(volumeParam, kVolumeMin, kVolumeMax, volume)) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }

  audioRequestSettings(micGain, volume);
  char body[64];
  const int written =
      snprintf(body, sizeof(body),
               "{\"state\":true,\"micGain\":%u,\"volume\":%u}",
               (unsigned)micGain, (unsigned)volume);
  if (written <= 0 || (size_t)written >= sizeof(body)) {
    return request->send(500, RES_TYPE_JSON, status(0));
  }
  request->send(200, RES_TYPE_JSON, body);
}

void onAudioFiles(AsyncWebServerRequest* request) {
  bool useSd = false;
  bool valid = false;
  readStorageParam(request, useSd, valid);
  if (!valid) return request->send(400, RES_TYPE_JSON, status(0));
  if (useSd && !sdAvailable()) return sendNotReady(request);

  fs::FS* volume = volumeFor(useSd);
  if (!volume) return request->send(400, RES_TYPE_JSON, status(0));

  std::vector<IAudioFileEntry> files;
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
          if (*base) {
            IAudioFileEntry item;
            item.name = base;
            item.size = (uint32_t)entry.size();
            files.push_back(item);
          }
        }
      }
      entry.close();
      entry = dir.openNextFile();
    }
  }
  if (dir) dir.close();

  std::sort(files.begin(), files.end(),
            [](const IAudioFileEntry& a, const IAudioFileEntry& b) {
              return strcmp(a.name.c_str(), b.name.c_str()) < 0;
            });

  AsyncResponseStream* response =
      request->beginResponseStream(RES_TYPE_JSON);
  response->print("{\"state\":true,\"storage\":\"");
  response->print(useSd ? "sd" : "fs");
  response->print("\",\"files\":[");
  bool first = true;
  for (const IAudioFileEntry& item : files) {
    if (!first) response->print(',');
    first = false;
    const String escaped = storage::jsonEscape(item.name);
    response->printf(
        "{\"name\":\"%s\",\"file\":\"/audio/%s\",\"size\":%lu}",
        escaped.c_str(), escaped.c_str(), (unsigned long)item.size);
  }
  response->print("]}");
  noCache(response);
  request->send(response);
}

void onAudioRecord(AsyncWebServerRequest* request) {
  bool useSd = false;
  bool valid = false;
  readStorageParam(request, useSd, valid);
  if (!valid) return request->send(400, RES_TYPE_JSON, status(0));

  const AsyncWebParameter* action = findParam(request, "action");
  if (!action) return request->send(400, RES_TYPE_JSON, status(0));
  const String act = action->value();
  if (act == "stop") {
    const bool ok = audioRequestRecordStop();
    return request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
  }
  if (act != "start") return request->send(400, RES_TYPE_JSON, status(0));
  if (useSd && !sdAvailable()) return sendNotReady(request);

  uint16_t seconds = 60;
  const AsyncWebParameter* secondsParam = findParam(request, "seconds");
  if (secondsParam && secondsParam->value().length() > 0) {
    int value = secondsParam->value().toInt();
    if (value <= 0) value = 60;
    if (value > 600) value = 600;
    seconds = (uint16_t)value;
  }

  char pathBuffer[kPathBuffer];
  const AsyncWebParameter* nameParam = findParam(request, "name");
  if (nameParam && nameParam->value().length() > 0) {
    char nameBuffer[kNameBuffer];
    if (!audioSanitizeFileName(nameParam->value().c_str(), true, nameBuffer,
                               sizeof(nameBuffer))) {
      return request->send(400, RES_TYPE_JSON, status(0));
    }
    const int written =
        snprintf(pathBuffer, sizeof(pathBuffer),
                 useSd ? "sd:/audio/%s" : "/audio/%s", nameBuffer);
    if (written <= 0 || (size_t)written >= sizeof(pathBuffer)) {
      return request->send(400, RES_TYPE_JSON, status(0));
    }
  } else {
    const int written =
        snprintf(pathBuffer, sizeof(pathBuffer),
                 useSd ? "sd:/audio/rec-%08lu.wav" : "/audio/rec-%08lu.wav",
                 (unsigned long)millis());
    if (written <= 0 || (size_t)written >= sizeof(pathBuffer)) {
      return request->send(400, RES_TYPE_JSON, status(0));
    }
  }

  char logical[kPathBuffer];
  bool resolvedSd = false;
  if (!audioResolvePath(pathBuffer, true, logical, sizeof(logical),
                        resolvedSd) ||
      resolvedSd != useSd) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }

  const bool ok = audioRequestRecordStart(pathBuffer, seconds);
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onAudioPlay(AsyncWebServerRequest* request) {
  bool useSd = false;
  bool valid = false;
  readStorageParam(request, useSd, valid);
  if (!valid) return request->send(400, RES_TYPE_JSON, status(0));
  if (useSd && !sdAvailable()) return sendNotReady(request);

  String logical;
  String full;
  if (!resolveFileParam(request, useSd, true, logical, full)) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }

  bool loop = false;
  const AsyncWebParameter* loopParam = findParam(request, "loop");
  if (loopParam && loopParam->value().length() > 0) {
    loop = loopParam->value() == "1" || loopParam->value() == "true";
  }

  const bool ok = audioRequestPlay(full.c_str(), loop);
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onAudioStop(AsyncWebServerRequest* request) {
  const bool ok = audioRequestPlayStop();
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onAudioFileGet(AsyncWebServerRequest* request) {
  bool useSd = false;
  bool valid = false;
  readStorageParam(request, useSd, valid);
  if (!valid) return request->send(400, RES_TYPE_JSON, status(0));
  if (useSd && !sdAvailable()) return sendNotReady(request);

  String logical;
  String full;
  if (!resolveFileParam(request, useSd, false, logical, full)) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }
  fs::FS* volume = volumeFor(useSd);
  if (!volume) return request->send(400, RES_TYPE_JSON, status(0));
  if (!volume->exists(logical)) {
    return request->send(404, RES_TYPE_JSON, status(0));
  }
  fs::File file = volume->open(logical, "r");
  if (!file || file.isDirectory()) {
    if (file) file.close();
    return request->send(404, RES_TYPE_JSON, status(0));
  }
  file.close();
  const char* contentType =
      endsWithIgnoreCase(logical, ".mp3") ? "audio/mpeg" : "audio/wav";
  request->send(*volume, logical, contentType, true);
}

void onAudioFileDelete(AsyncWebServerRequest* request) {
  bool useSd = false;
  bool valid = false;
  readStorageParam(request, useSd, valid);
  if (!valid) return request->send(400, RES_TYPE_JSON, status(0));
  if (useSd && !sdAvailable()) return sendNotReady(request);

  String logical;
  String full;
  if (!resolveFileParam(request, useSd, false, logical, full)) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }
  if (audioIsRecording() && String(audioRecordFile()) == full) {
    return request->send(200, RES_TYPE_JSON, status(0));
  }
  if (audioIsPlaying() && String(audioPlayFile()) == full) {
    return request->send(200, RES_TYPE_JSON, status(0));
  }

  fs::FS* volume = volumeFor(useSd);
  if (!volume) return request->send(400, RES_TYPE_JSON, status(0));

  bool ok = false;
  if (volume->exists(logical)) {
    fs::File file = volume->open(logical, "r");
    const bool isDir = file && file.isDirectory();
    if (file) file.close();
    if (!isDir) ok = volume->remove(logical);
  }
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

// ---------------------------------------------------------------------------
// Multipart WAV upload
// ---------------------------------------------------------------------------

fs::File uploadFile;
bool uploadOpen = false;
String uploadLogicalPath;
bool uploadUseSd = false;
uint32_t uploadBytes = 0;
uint32_t uploadLimit = 0;
uint32_t uploadSeq = 0;

void abortUpload(AsyncWebServerRequest* request, UploadState state) {
  if (uploadOpen) {
    uploadFile.close();
    uploadOpen = false;
  }
  if (uploadLogicalPath.length() > 0) {
    fs::FS* volume = volumeFor(uploadUseSd);
    if (volume) volume->remove(uploadLogicalPath);
  }
  UploadState* current = (UploadState*)request->_tempObject;
  if (current) *current = state;
  progress.status = 0;
  sendProgress(true);
}

void onAudioUpload(AsyncWebServerRequest* request, String filename,
                   size_t index, uint8_t* data, size_t len, bool final) {
  UploadState* state = (UploadState*)request->_tempObject;
  if (index == 0) {
    if (!state) {
      state = (UploadState*)malloc(sizeof(UploadState));
      if (!state) return;
      request->_tempObject = state;
    }
    *state = UPLOAD_NONE;
    if (uploadOpen) {
      *state = UPLOAD_BUSY;
      return;
    }

    const uint32_t seq = ++uploadSeq;
    uploadOpen = false;
    uploadBytes = 0;
    uploadLimit = 0;
    uploadLogicalPath = "";
    uploadUseSd = false;

    bool storageValid = false;
    readStorageParam(request, uploadUseSd, storageValid);
    if (!storageValid) {
      *state = UPLOAD_INVALID;
      return;
    }
    if (uploadUseSd && !sdAvailable()) {
      *state = UPLOAD_NOT_READY;
      return;
    }
    fs::FS* volume = volumeFor(uploadUseSd);
    if (!volume) {
      *state = UPLOAD_INVALID;
      return;
    }

    String candidate;
    const AsyncWebParameter* nameParam = findParam(request, "name");
    if (nameParam && nameParam->value().length() > 0) {
      candidate = nameParam->value();
      if (candidate.indexOf('.') < 0 && filename.length() > 0) {
        const int dot = filename.lastIndexOf('.');
        if (dot > 0 && dot < (int)filename.length() - 1) {
          candidate += filename.substring(dot);
        }
      }
    } else {
      candidate = filename;
    }

    char nameBuffer[kNameBuffer];
    if (!audioSanitizeFileName(candidate.c_str(), true, nameBuffer,
                               sizeof(nameBuffer))) {
      *state = UPLOAD_INVALID;
      return;
    }

    char logicalBuffer[kPathBuffer];
    const int written = snprintf(logicalBuffer, sizeof(logicalBuffer),
                                 "/audio/%s", nameBuffer);
    if (written <= 0 || (size_t)written >= sizeof(logicalBuffer)) {
      *state = UPLOAD_INVALID;
      return;
    }

    uint32_t limit = uploadUseSd ? kSdMaxUpload : kFsMaxUpload;
    if (!uploadUseSd) {
      const size_t total = LittleFS.totalBytes();
      if (total > 0 && total < limit) limit = (uint32_t)total;
    }
    uploadLimit = limit;
    const size_t contentLength = request->contentLength();
    if (contentLength > limit) {
      *state = UPLOAD_TOO_LARGE;
      return;
    }

    storage::ensureDir(*volume, "/audio");
    uploadFile = volume->open(logicalBuffer, "w");
    if (!uploadFile) {
      *state = UPLOAD_FAILED;
      return;
    }
    uploadLogicalPath = logicalBuffer;
    uploadOpen = true;
    *state = UPLOAD_ACTIVE;

    progress.size = 0;
    progress.length = contentLength;
    progress.status = 1;

    request->onDisconnect([seq]() {
      if (seq != uploadSeq) return;
      if (!uploadOpen) return;
      uploadFile.close();
      uploadOpen = false;
      fs::FS* volumeForCleanup = volumeFor(uploadUseSd);
      if (volumeForCleanup && uploadLogicalPath.length() > 0) {
        volumeForCleanup->remove(uploadLogicalPath);
      }
      uploadLogicalPath = "";
    });
  }

  if (!state || *state != UPLOAD_ACTIVE || !uploadOpen) {
    return;
  }

  if (len > 0) {
    if ((size_t)uploadBytes + len > (size_t)uploadLimit) {
      abortUpload(request, UPLOAD_TOO_LARGE);
      return;
    }
    if (uploadFile.write(data, len) != len) {
      abortUpload(request, UPLOAD_FAILED);
      return;
    }
    uploadBytes += (uint32_t)len;
    progress.size = uploadBytes;
    progress.status = 2;
  }

  if (final) {
    if (uploadOpen) {
      uploadFile.close();
      uploadOpen = false;
    }
    if (uploadBytes == 0) {
      fs::FS* volume = volumeFor(uploadUseSd);
      if (volume && uploadLogicalPath.length() > 0) {
        volume->remove(uploadLogicalPath);
      }
      uploadLogicalPath = "";
      *state = UPLOAD_INVALID;
      progress.status = 0;
      sendProgress(true);
      return;
    }
    *state = UPLOAD_OK;
    progress.status = 3;
    sendProgress(true);
    return;
  }
  sendProgress(false);
}

void onAudioUploadDone(AsyncWebServerRequest* request) {
  const UploadState state =
      request->_tempObject ? *(UploadState*)request->_tempObject : UPLOAD_NONE;

  if (state == UPLOAD_OK) {
    char fullPath[kPathBuffer];
    const int written =
        uploadUseSd
            ? snprintf(fullPath, sizeof(fullPath), "sd:%s",
                       uploadLogicalPath.c_str())
            : snprintf(fullPath, sizeof(fullPath), "%s",
                       uploadLogicalPath.c_str());
    if (written <= 0 || (size_t)written >= sizeof(fullPath)) {
      return request->send(400, RES_TYPE_JSON, status(0));
    }
    char body[kPathBuffer + 48];
    snprintf(body, sizeof(body), "{\"state\":true,\"file\":\"%s\"}", fullPath);
    return request->send(200, RES_TYPE_JSON, body);
  }
  if (state == UPLOAD_NOT_READY) {
    return request->send(200, RES_TYPE_JSON,
                         "{\"state\":false,\"ready\":false}");
  }
  if (state == UPLOAD_TOO_LARGE) {
    return request->send(413, RES_TYPE_JSON, status(0));
  }
  if (state == UPLOAD_BUSY) {
    return request->send(409, RES_TYPE_JSON, status(0));
  }
  if (state == UPLOAD_INVALID) {
    return request->send(400, RES_TYPE_JSON, status(0));
  }
  if (state == UPLOAD_FAILED) {
    return request->send(500, RES_TYPE_JSON, status(0));
  }
  request->send(400, RES_TYPE_JSON, status(0));
}

}  // namespace

void setupAudioApi(AsyncWebServer& server) {
  server.on(AsyncURIMatcher::exact("/api/audio"), HTTP_GET, onAudioStatus);
  server.on(AsyncURIMatcher::exact("/api/audio/settings"), HTTP_POST,
            onAudioSettings);
  server.on(AsyncURIMatcher::exact("/api/audio/files"), HTTP_GET,
            onAudioFiles);
  server.on(AsyncURIMatcher::exact("/api/audio/record"), HTTP_POST,
            onAudioRecord);
  server.on(AsyncURIMatcher::exact("/api/audio/play"), HTTP_POST,
            onAudioPlay);
  server.on(AsyncURIMatcher::exact("/api/audio/stop"), HTTP_POST,
            onAudioStop);
  server.on(AsyncURIMatcher::exact("/api/audio/file"), HTTP_GET,
            onAudioFileGet);
  server.on(AsyncURIMatcher::exact("/api/audio/file"), HTTP_DELETE,
            onAudioFileDelete);
  server.on(AsyncURIMatcher::exact("/api/audio/upload"), HTTP_POST,
            onAudioUploadDone, onAudioUpload);
}
