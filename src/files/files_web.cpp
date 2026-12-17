#include "./files_web.h"

#include <LittleFS.h>

#include "../webserver/webserver.h"

#include "./storage.h"

namespace {

constexpr uint32_t kFsMaxFileSize = 5 * 1024 * 1024;

}  // namespace

void onFsRequest(AsyncWebServerRequest* request) {
  const uint8_t method = request->method();
  if (request->hasParam("file")) {
    const AsyncWebParameter* p = request->getParam("file");
    if (method == HTTP_GET) {
      File file = LittleFS.open(p->value(), "r");
      if (file && !file.isDirectory()) {
        file.close();
        return request->send(LittleFS, p->value(), String(), true);
      }
      if (file) file.close();
    }
    if (method == HTTP_DELETE) {
      const String target = p->value();
      if (LittleFS.exists(target)) {
        const bool recursive = request->hasParam("recursive") && request->getParam("recursive")->value() == "1";
        const bool ok = recursive ? storage::removeTree(LittleFS, target)
                                  : (LittleFS.remove(target) || LittleFS.rmdir(target));
        if (ok) return request->send(200, RES_TYPE_JSON, status(1));
      }
    }
  }
  if (method == HTTP_POST && request->hasParam("format"))
    if (LittleFS.format()) return request->send(200, RES_TYPE_JSON, status(1));

  if (method == HTTP_POST && request->hasParam("mkdir")) {
    const String dir = request->getParam("mkdir")->value();
    const bool ok = dir.length() && !LittleFS.exists(dir) && LittleFS.mkdir(dir);
    return request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
  }

  if (method == HTTP_POST && request->hasParam("rename") && request->hasParam("to")) {
    const String from = request->getParam("rename")->value();
    const String to = request->getParam("to")->value();
    const bool ok = from.length() && to.length() && LittleFS.rename(from, to);
    return request->send(200, RES_TYPE_JSON, status(ok ? 1 : 0));
  }

  if (method == HTTP_POST) {
    progress.size = 0;
    progress.status = 0;
    return request->send(200, RES_TYPE_JSON, status(1));
  }
  request->send(404, RES_TYPE_JSON, status(0));
}

void onFsUpload(AsyncWebServerRequest* request, String filename, size_t index, uint8_t* data, size_t len,
                bool final) {
  progress.size += len;
  progress.status = !index ? 1 : 2;

  if (progress.size > kFsMaxFileSize) {
    if (request->_tempFile) {
      request->_tempFile.close();
      LittleFS.remove(filename);
    }
    progress.status = 0;
    request->send(413, RES_TYPE_JSON, status(0));
    return;
  }

  if (!index) {
    progress.size = 0;
    progress.length = request->contentLength();
    if (request->contentLength() > kFsMaxFileSize) {
      request->send(413, RES_TYPE_JSON, status(0));
      return;
    }

    if (request->_tempFile) request->_tempFile.close();
    request->_tempFile = LittleFS.open(filename, "w");
    if (!request->_tempFile) {
      request->send(500, RES_TYPE_JSON, status(0));
      return;
    }
  }
  if (len && request->_tempFile) {
    if (progress.size <= kFsMaxFileSize) request->_tempFile.write(data, len);
  }
  if (final) {
    if (request->_tempFile) request->_tempFile.close();
  }
  sendProgress(final);
}
