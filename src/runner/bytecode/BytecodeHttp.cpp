#include "./BytecodeHttp.h"

#include "../../const/features.h"

#if VUESP_SCRIPT

#include <LittleFS.h>
#include <stdlib.h>

#include "../../const/protocol.h"
#include "../../webserver/webserver.h"
#include "./BytecodePack.h"
#include "./BytecodeService.h"
#include "./ScriptProtocol.h"

using namespace vuesp::bytecode;

namespace {

static const char kUploadTmp[] = "/tmp/upload.vbc";
static const char kDownloadTmp[] = "/tmp/download.vbc";
static File g_uploadFile;
static bool g_uploadOpen = false;
static uint32_t g_uploadLen = 0;
static bool g_uploadFailed = false;
static bool g_uploadHandedOff = false;
static uint32_t g_uploadSeq = 0;
static bool g_downloadBusy = false;

static bool bytecodeNameFromRequest(AsyncWebServerRequest* request, String& name) {
  const AsyncWebParameter* param = request->getParam("name");
  if (!param) return false;
  const String& value = param->value();
  if (value.length() == 0 || value.length() >= kPackNameLen) return false;
  name = value;
  return true;
}

static uint16_t bytecodeRequestId(AsyncWebServerRequest* request) {
  const AsyncWebParameter* param = request->getParam("request");
  return param ? (uint16_t)param->value().toInt() : 0;
}

static bool readFull(File& file, uint8_t* buffer, uint16_t len) {
  uint16_t offset = 0;
  while (offset < len) {
    const size_t read = file.read(buffer + offset, len - offset);
    if (read == 0) return false;
    offset = (uint16_t)(offset + read);
  }
  return true;
}

static void onBytecodeBody(AsyncWebServerRequest* request, uint8_t* data,
                           size_t len, size_t index, size_t total) {
  if (index == 0) {
    uint8_t* state = (uint8_t*)request->_tempObject;
    if (!state) {
      state = (uint8_t*)malloc(sizeof(uint8_t));
      if (!state) return;
      request->_tempObject = state;
    }
    *state = 0;
    if (g_uploadOpen || scriptProtocol.isBusy()) {
      *state = 1;
      return;
    }
    const uint32_t seq = ++g_uploadSeq;
    g_uploadLen = 0;
    g_uploadFailed = false;
    g_uploadHandedOff = false;
    LittleFS.remove(kUploadTmp);
    g_uploadFile = LittleFS.open(kUploadTmp, "w");
    g_uploadOpen = (bool)g_uploadFile;
    if (!g_uploadOpen) {
      g_uploadFailed = true;
      return;
    }
    request->onDisconnect([seq]() {
      if (seq != g_uploadSeq) return;
      if (g_uploadOpen) {
        g_uploadFile.close();
        g_uploadOpen = false;
      }
      if (!g_uploadHandedOff) LittleFS.remove(kUploadTmp);
    });
  }

  if (!g_uploadOpen) {
    g_uploadFailed = true;
    return;
  }
  if ((total > 0 && total > kMaxCodeBytes) ||
      g_uploadLen + len > kMaxCodeBytes) {
    g_uploadFailed = true;
    return;
  }
  if (g_uploadFile.write(data, len) != len) {
    g_uploadFailed = true;
    return;
  }
  g_uploadLen += (uint32_t)len;
}

static void onBytecodePost(AsyncWebServerRequest* request) {
  const uint8_t* state = (const uint8_t*)request->_tempObject;
  if (state && *state == 1) {
    request->send(409, RES_TYPE_JSON, status(0));
    return;
  }

  if (g_uploadOpen) {
    g_uploadFile.close();
    g_uploadOpen = false;
  }

  String name;
  if (!bytecodeNameFromRequest(request, name)) {
    LittleFS.remove(kUploadTmp);
    request->send(400, RES_TYPE_JSON, status(0));
    return;
  }
  if (g_uploadFailed) {
    LittleFS.remove(kUploadTmp);
    request->send(413, RES_TYPE_JSON, status(0));
    return;
  }
  if (g_uploadLen == 0) {
    LittleFS.remove(kUploadTmp);
    request->send(400, RES_TYPE_JSON, status(0));
    return;
  }

  const AsyncWebParameter* run = request->getParam("run");
  const uint8_t flags = (run && run->value() == "1") ? SCRIPT_FLAG_RUN : 0;
  const uint16_t requestId = bytecodeRequestId(request);
  if (!scriptProtocol.queueSave(name.c_str(), requestId, flags)) {
    LittleFS.remove(kUploadTmp);
    request->send(409, RES_TYPE_JSON, status(0));
    return;
  }
  g_uploadHandedOff = true;

  char body[48];
  snprintf(body, sizeof(body), "{\"state\":true,\"request\":%u}",
           (unsigned)requestId);
  request->send(202, RES_TYPE_JSON, body);
}

static void onBytecodeGet(AsyncWebServerRequest* request) {
  String name;
  if (!bytecodeNameFromRequest(request, name)) {
    request->send(400, RES_TYPE_JSON, status(0));
    return;
  }
  if (g_downloadBusy) {
    request->send(409, RES_TYPE_JSON, status(0));
    return;
  }

  File pack = LittleFS.open("/www/scripts.bc", "r");
  if (!pack) {
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }

  uint8_t header[kPackHeaderSize];
  if (!readFull(pack, header, sizeof(header))) {
    pack.close();
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }
  const uint16_t tocSize = readU16(header + 8);
  if (tocSize > (uint16_t)kPackMaxEntries * kPackEntrySize) {
    pack.close();
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }
  const uint16_t tocTotal = (uint16_t)(kPackHeaderSize + tocSize);
  uint8_t toc[kPackHeaderSize + (uint16_t)kPackMaxEntries * kPackEntrySize];
  if (!pack.seek(0) || !readFull(pack, toc, tocTotal)) {
    pack.close();
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }

  PackView view;
  PackError parseError;
  if (!parsePackToc(toc, tocTotal, (uint32_t)pack.size(), view, parseError)) {
    pack.close();
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }

  uint16_t index = 0;
  if (!findPackEntry(view, name.c_str(), index)) {
    pack.close();
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }

  PackEntry entry;
  if (!getPackEntry(view, index, entry) || !pack.seek(entry.codeOff)) {
    pack.close();
    request->send(404, RES_TYPE_JSON, status(0));
    return;
  }

  LittleFS.remove(kDownloadTmp);
  File out = LittleFS.open(kDownloadTmp, "w");
  if (!out) {
    pack.close();
    request->send(500, RES_TYPE_JSON, status(0));
    return;
  }

  uint8_t buffer[64];
  uint16_t remaining = entry.codeLen;
  bool ok = true;
  while (remaining > 0) {
    const uint16_t chunk =
        remaining > sizeof(buffer) ? (uint16_t)sizeof(buffer) : remaining;
    if (!readFull(pack, buffer, chunk) || out.write(buffer, chunk) != chunk) {
      ok = false;
      break;
    }
    remaining = (uint16_t)(remaining - chunk);
  }
  pack.close();
  out.close();

  if (!ok) {
    LittleFS.remove(kDownloadTmp);
    request->send(500, RES_TYPE_JSON, status(0));
    return;
  }

  g_downloadBusy = true;
  request->onDisconnect([]() {
    g_downloadBusy = false;
    LittleFS.remove(kDownloadTmp);
  });
  request->send(LittleFS, kDownloadTmp, "application/octet-stream", true);
}

static void onBytecodeCapabilities(AsyncWebServerRequest* request) {
  const char* json = bytecodeService.capabilitiesJson();
  if (!json) return request->send(500, RES_TYPE_JSON, status(0));
  request->send(200, RES_TYPE_JSON, json);
}

static void onBytecodeList(AsyncWebServerRequest* request) {
  const char* json = bytecodeService.listJson();
  if (!json) return request->send(500, RES_TYPE_JSON, status(0));
  request->send(200, RES_TYPE_JSON, json);
}

}  // namespace

void setupBytecodeHttp(AsyncWebServer& server) {
  server.on("/api/vm/bytecode", HTTP_POST, onBytecodePost, nullptr, onBytecodeBody);
  server.on("/api/vm/bytecode", HTTP_GET, onBytecodeGet);
  server.on("/api/vm/capabilities", HTTP_GET, onBytecodeCapabilities);
  server.on("/api/vm/list", HTTP_GET, onBytecodeList);
}

#endif
