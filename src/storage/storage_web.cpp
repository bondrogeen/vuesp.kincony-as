#include "./storage_web.h"

#include <LittleFS.h>
#include <stdlib.h>

#include "../const/features.h"
#include "../files/storage.h"
#include "../webserver/webserver.h"

#include "./sd_manager.h"

#if VUESP_STORAGE_SD

namespace {

void noCache(AsyncWebServerResponse* response) {
  response->addHeader("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
  response->addHeader("Pragma", "no-cache");
  response->addHeader("Expires", "0");
}

void sendEmptyList(AsyncWebServerRequest* request) {
  AsyncWebServerResponse* response = request->beginResponse(200, "application/json", "[]");
  noCache(response);
  request->send(response);
}

void sendNotReady(AsyncWebServerRequest* request) {
  request->send(503, RES_TYPE_JSON, "{\"state\":false,\"ready\":false}");
}

// SdFat/LittleFS disagree on exists() for directories on some cards, so probe
// the entry itself.
bool entryOpen(const String& path, bool& isDir) {
  fs::File entry = sdFs().open(path, "r");
  if (!entry) return false;
  isDir = entry.isDirectory();
  entry.close();
  return true;
}

bool sdEnsure() {
  uint64_t total = 0;
  uint64_t used = 0;
  return sdReady() || sdInfo(total, used);
}

}  // namespace

void onSdInfo(AsyncWebServerRequest* request) {
  uint64_t total = 0;
  uint64_t used = 0;
  const bool ready = sdInfo(total, used);

  AsyncResponseStream* response = request->beginResponseStream("application/json");
  response->printf(
      "{\"state\":true,\"ready\":%s,\"mounted\":%s,\"format\":%s,\"total\":%llu,\"used\":%llu}",
      ready ? "true" : "false", sdReady() ? "true" : "false",
      sdFormatSupported() ? "true" : "false", (unsigned long long)total, (unsigned long long)used);
  noCache(response);
  request->send(response);
}

void onSdList(AsyncWebServerRequest* request) {
  if (!sdEnsure()) {
    sendEmptyList(request);
    return;
  }

  const String path =
      storage::normalizePath(request->hasParam("path") ? request->getParam("path")->value() : "/");
  fs::File dir = sdFs().open(path, "r");
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    sendEmptyList(request);
    return;
  }

  AsyncResponseStream* response = request->beginResponseStream("application/json");
  response->print("[");
  bool first = true;
  fs::File entry = dir.openNextFile();
  while (entry) {
    String name = entry.name();
    const int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    if (!first) response->print(",");
    first = false;
    response->printf("{\"name\":\"%s\",\"size\":%u,\"isDir\":%s,\"isFile\":%s}",
                     storage::jsonEscape(name).c_str(), (unsigned)entry.size(),
                     entry.isDirectory() ? "true" : "false",
                     entry.isDirectory() ? "false" : "true");
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
  response->print("]");
  noCache(response);
  request->send(response);
}

void onSdRequest(AsyncWebServerRequest* request) {
  if (!sdEnsure()) return sendNotReady(request);

  const uint8_t method = request->method();
  if (request->hasParam("file")) {
    const String path = storage::normalizePath(request->getParam("file")->value());
    if (method == HTTP_GET && sdFs().exists(path)) {
      return request->send(sdFs(), path, String(), true);
    }
    if (method == HTTP_DELETE) {
      bool isDir = false;
      if (entryOpen(path, isDir)) {
        const bool recursive = request->hasParam("recursive") && request->getParam("recursive")->value() == "1";
        const bool removed = recursive && isDir ? storage::removeTree(sdFs(), path)
                                                : (isDir ? sdFs().rmdir(path) : sdFs().remove(path));
        return request->send(200, RES_TYPE_JSON, status(removed ? 1 : 0));
      }
    }
  }
  if (method == HTTP_POST) {
    const uint8_t* state = (const uint8_t*)request->_tempObject;
    if (state && *state == 2) return sendNotReady(request);
    return request->send(200, RES_TYPE_JSON, status(1));
  }
  request->send(404, RES_TYPE_JSON, status(0));
}

void onSdUpload(AsyncWebServerRequest* request, String filename, size_t index, uint8_t* data, size_t len,
                bool final) {
  uint8_t* state = (uint8_t*)request->_tempObject;
  if (state && *state == 2) return;
  if (index == 0) {
    if (!state) {
      state = (uint8_t*)malloc(sizeof(uint8_t));
      if (!state) return;
      request->_tempObject = state;
    }
    *state = 0;
  } else if (!state) {
    return;
  }

  progress.size += len;
  progress.status = !index ? 1 : 2;

  if (!index) {
    progress.size = 0;
    progress.length = request->contentLength();
    if (!sdEnsure()) {
      *state = 2;
      return;
    }

    const String path = storage::normalizePath(filename);
    storage::ensureDir(sdFs(), path.substring(0, path.lastIndexOf('/')));
    if (request->_tempFile) request->_tempFile.close();
    request->_tempFile = sdFs().open(path, "w");
    if (!request->_tempFile) {
      *state = 2;
      return;
    }
  }

  if (len && request->_tempFile) request->_tempFile.write(data, len);

  if (final) {
    if (request->_tempFile) request->_tempFile.close();
    *state = 3;
  }
  sendProgress(final);
}

void onSdMkdir(AsyncWebServerRequest* request) {
  if (!request->hasParam("path")) return request->send(400, RES_TYPE_JSON, status(0));
  if (!sdEnsure()) return sendNotReady(request);

  const String path = storage::normalizePath(request->getParam("path")->value());
  bool exists = false;
  entryOpen(path, exists);
  if (exists) return request->send(200, RES_TYPE_JSON, status(0));

  const int slash = path.lastIndexOf('/');
  if (slash > 0) storage::ensureDir(sdFs(), path.substring(0, slash));
  const bool ok = sdFs().mkdir(path);
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onSdRename(AsyncWebServerRequest* request) {
  if (!request->hasParam("from") || !request->hasParam("to"))
    return request->send(400, RES_TYPE_JSON, status(0));
  if (!sdEnsure()) return sendNotReady(request);

  const String from = storage::normalizePath(request->getParam("from")->value());
  const String to = storage::normalizePath(request->getParam("to")->value());
  const bool ok = sdFs().rename(from, to);
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onSdFormat(AsyncWebServerRequest* request) {
  if (!sdFormatSupported()) return request->send(200, RES_TYPE_JSON, status(0));
  const bool fat32 = request->hasParam("fat") && request->getParam("fat")->value() == "32";
  const bool ok = sdFormat(fat32 ? 32 : 16);
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

void onCopyFile(AsyncWebServerRequest* request) {
  if (!request->hasParam("from") || !request->hasParam("to") || !request->hasParam("file") ||
      !request->hasParam("dir"))
    return request->send(400, RES_TYPE_JSON, status(0));
  if (!sdEnsure()) return sendNotReady(request);

  const String from = request->getParam("from")->value();
  const String to = request->getParam("to")->value();
  if (from == to) return request->send(400, RES_TYPE_JSON, status(0));

  const String file = storage::normalizePath(request->getParam("file")->value());
  const String dir = storage::normalizePath(request->getParam("dir")->value());
  bool ok = false;
  if (from == "fs" && to == "sd") {
    ok = storage::copyTree(LittleFS, sdFs(), file, dir);
  } else if (from == "sd" && to == "fs") {
    ok = storage::copyTree(sdFs(), LittleFS, file, dir);
  }
  request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
}

#endif  // VUESP_STORAGE_SD
