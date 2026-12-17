#include "./webserver.h"

#include "../audio/audio_api.h"
#include "../const/features.h"
#include "../files/files_web.h"
#include "../tasks/tasks.h"
#include "../utils/log.h"
#if VUESP_STORAGE_SD
#include "../storage/storage_web.h"
#endif
#if VUESP_SCRIPT
#include "../runner/bytecode/BytecodeHttp.h"
#include "../runner/bytecode/ScriptProtocol.h"
#endif

#if VUESP_MODBUS
#include "../modbus/modbus.h"
#include "../modbus/modbus_raw.h"
#endif

#if VUESP_SERIAL
#include "../serial/serial.h"
#endif

AsyncWebServer server(80);
AsyncWebSocket ws("/esp");

Ping ping = {KEY_PING};
Progress progress = {KEY_PROGRESS, 5, 0, 0, 0};

uint32_t clientID = 0;
uint32_t lastTime = 0;
uint32_t lastCleanup = 0;
uint32_t lastProgress = 0;

// Upload progress is throttled: a large file must not flood every client with
// a frame per chunk. PING stays at 1 s as the liveness heartbeat.
#define PROGRESS_MIN_INTERVAL_MS 250
#define CLEANUP_INTERVAL_MS 1000

#if VUESP_MODBUS
// Modbus profile and fragmented message buffers: about 14 KB of static RAM,
// so they only exist when the feature is enabled.
static uint8_t profileBuffer[sizeof(ModbusProfile)];
static size_t profileLen = 0;
static bool profileActive = false;
static uint8_t fragmentBuffer[1024];
static size_t fragmentLen = 0;
static uint8_t fragmentTask = 0xFF;
static bool fragmentActive = false;
#endif

static AsyncAuthenticationMiddleware basicAuth;
static AsyncCorsMiddleware cors;

const char* status(uint8_t state) {
  return (state) ? "{\"state\":true}" : "{\"state\":false}";
}

uint8_t wsClientCount() {
  return (uint8_t)ws.count();
}

void wsSend(uint8_t* message, size_t len) {
  if (message == nullptr || len == 0) return;
  if (clientID && ws.hasClient(clientID)) {
    ws.binary(clientID, message, len);
  }
}

void wsSendAll(uint8_t* message, size_t len) {
  if (message == nullptr || len == 0) return;
  ws.binaryAll(message, len);
}

void wsSendTo(uint32_t id, uint8_t* message, size_t len) {
  if (message == nullptr || len == 0 || id == 0) return;
  if (ws.hasClient(id)) ws.binary(id, message, len);
}

void sendProgress(bool force) {
  if (ws.count() == 0) return;

  const uint32_t now = millis();
  if (!force && progress.status == 2 && now - lastProgress < PROGRESS_MIN_INTERVAL_MS) return;

  ws.binaryAll((uint8_t*)&progress, sizeof(progress));
  lastProgress = now;
}

#if VUESP_MODBUS
static void handleWsMessage(const uint8_t* data, size_t len, uint32_t clientId) {
  if (!data || len == 0) return;

  const uint8_t task = data[0];
  if (task > KEY_END) return;

  AwsFrameInfo info = {};
  info.final = 1;
  info.index = 0;
  info.opcode = WS_BINARY;
  info.len = len;

  onWsEventTasks(&info, (uint8_t*)data, len, clientId, task);
  onWsEventDevice(&info, (uint8_t*)data, len, clientId, task);
  onWsEventModbus(&info, (uint8_t*)data, len, clientId, task);
  onWsEventModbusProfile(&info, (uint8_t*)data, len, clientId, task);
  onWsEventModbusRaw(&info, (uint8_t*)data, len, clientId, task);
#if VUESP_SERIAL
  onWsEventSerial(&info, (uint8_t*)data, len, clientId, task);
#endif
}

static void handleWsFragment(const AwsFrameInfo* info, const uint8_t* data, size_t len, uint32_t clientId) {
  if (!info || !data || len == 0) return;

  if (info->opcode == WS_BINARY && info->index == 0) {
    fragmentLen = 0;
    profileLen = 0;
    fragmentTask = data[0];
    profileActive = fragmentTask == KEY_MODBUSPROFILE;
    fragmentActive = !profileActive && fragmentTask <= KEY_END;
    if (!profileActive && !fragmentActive) return;
  }

  uint8_t* target = profileActive ? profileBuffer : fragmentBuffer;
  const size_t capacity = profileActive ? sizeof(ModbusProfile) : sizeof(fragmentBuffer);
  size_t& used = profileActive ? profileLen : fragmentLen;

  if (!target || used + len > capacity) {
    profileActive = false;
    fragmentActive = false;
    profileLen = 0;
    fragmentLen = 0;
    return;
  }

  memcpy(target + used, data, len);
  used += len;

  const bool frameComplete = info->final && (info->index + len >= info->len);
  if (frameComplete) {
    AwsFrameInfo local = {};
    local.final = 1;
    local.index = 0;
    local.opcode = WS_BINARY;

    if (profileActive && profileLen == sizeof(ModbusProfile)) {
      local.len = profileLen;
      onWsEventModbusProfile(&local, profileBuffer, profileLen, clientId, KEY_MODBUSPROFILE);
    } else if (fragmentActive) {
      local.len = fragmentLen;
      handleWsMessage(fragmentBuffer, fragmentLen, clientId);
    }

    profileActive = false;
    fragmentActive = false;
    profileLen = 0;
    fragmentLen = 0;
    fragmentTask = 0xFF;
  }
}
#endif

void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client, AwsEventType type, void* arg, uint8_t* data, size_t len) {
  clientID = client->id();
  if (type == WS_EVT_DISCONNECT) {
    if (clientID && !ws.hasClient(clientID)) {
      clientID = 0;
    }
  } else if (type == WS_EVT_DATA) {
    AwsFrameInfo* info = (AwsFrameInfo*)arg;
#if VUESP_SCRIPT
    if (info->opcode == WS_BINARY && info->final && info->index == 0 &&
        info->len == len && len == sizeof(ScriptCmd) &&
        data[0] == KEY_SCRIPTCMD) {
      scriptProtocol.onWsCommand(data, len, clientID);
      return;
    }
#endif
#if VUESP_MODBUS
    if (info->opcode == WS_BINARY) {
      handleWsFragment(info, data, len, clientID);
    }
#else
    // Without Modbus there are no messages larger than one WebSocket frame.
    if (info->opcode == WS_BINARY && info->final && info->index == 0 && info->len == len) {
      const uint8_t task = data[0];
      if (task > KEY_END) return;
      onWsEventTasks(arg, data, len, clientID, task);
      onWsEventDevice(arg, data, len, clientID, task);
#if VUESP_SERIAL
      onWsEventSerial(arg, data, len, clientID, task);
#endif
    }
#endif
  }
}

void onReqUpdate(AsyncWebServerRequest* request) {
  // A POST without a file body never starts Update: hasError() is false, but nothing
  // was written. Only treat the upload as successful when data actually arrived.
  const bool ok = !Update.hasError() && progress.size > 0;
#if VUESP_LOG_LEVEL >= 1
  VUESP_LOG(1, "[ota] result: %s, bytes=%u\n", ok ? "ok" : "error", (unsigned)progress.size);
#endif
  AsyncWebServerResponse* response = request->beginResponse(200, RES_TYPE_JSON, status(ok ? 1 : 0));
  response->addHeader("Connection", "close");
  request->send(response);
  if (ok) tasks[KEY_REBOOT] = true;
}

void onUpdate(AsyncWebServerRequest* request, String filename, size_t index, uint8_t* data, size_t len, bool final) {
  if (!index) {
    progress.size = 0;
    progress.length = request->contentLength();
    int cmd = (filename == "littlefs.bin") ? 100 : U_FLASH;
    size_t maxSketchSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin((cmd == 100) ? infoFS.totalBytes : maxSketchSpace, cmd)) {
      Update.printError(Serial);
      request->send(400, RES_TYPE_JSON, status(0));
      return;
    }
#if VUESP_LOG_LEVEL >= 1
    VUESP_LOG(1, "[ota] begin: %s, contentLength=%u\n", (cmd == 100) ? "littlefs" : "firmware",
              (unsigned)request->contentLength());
#endif
  }

  progress.size += len;
  progress.status = !index ? 1 : 2;

  if (!Update.hasError()) {
    size_t written = Update.write(data, len);
    if (written != len) {
      Update.printError(Serial);
    }
  }

  if (final) {
    if (Update.hasError()) {
      Update.printError(Serial);
      request->send(500, RES_TYPE_JSON, status(0));
      return;
    }
    if (!Update.end(true)) {
      Update.printError(Serial);
      request->send(500, RES_TYPE_JSON, status(0));
      return;
    }
  }

  sendProgress(final);
}

void onRecovery(AsyncWebServerRequest* request) {
  const bool hasIndex = LittleFS.exists("/www/index.html") || LittleFS.exists("/www/index.html.gz");
  if (hasIndex && !request->hasParam("force")) {
    request->redirect("/");
  } else {
    AsyncWebServerResponse* response = request->beginResponse_P(200, "text/html", recovery, sizeof(recovery));
    response->addHeader("Content-Encoding", "gzip");
    request->send(response);
  }
}

void onRoot(AsyncWebServerRequest* request) {
  if (!LittleFS.exists("/www/index.html") && !LittleFS.exists("/www/index.html.gz")) {
    request->redirect("/recovery");
    return;
  }

  AsyncWebServerResponse* response = request->beginResponse(LittleFS, "/www/index.html", "text/html");
  response->addHeader("Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
  response->addHeader("Pragma", "no-cache");
  response->addHeader("Expires", "0");
  request->send(response);
}

void onRedirectHome(AsyncWebServerRequest* request) {
  request->redirect("/");
}

// Hashed Vite build files (<name><hash>.js|css) are content-addressed: they can be cached
// forever. LittleFS keeps them gzip-compressed, so the handler serves the .gz variant with
// Content-Encoding. No directory split and no regex matcher (std::regex is too large for
// ESP8266). Everything else falls through to the no-store static handler.
class CachedAssetHandler : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest* request) const override {
    if (request->method() != HTTP_GET) return false;
    const String url = request->url();
    return url.endsWith(".js") || url.endsWith(".css");
  }

  void handleRequest(AsyncWebServerRequest* request) override {
    const String url = request->url();
    const char* type = url.endsWith(".js") ? "application/javascript" : "text/css";
    const String plain = String("/www") + url;
    const String packed = plain + ".gz";

    if (LittleFS.exists(packed)) {
      AsyncWebServerResponse* response = request->beginResponse(LittleFS, packed, type);
      response->addHeader("Content-Encoding", "gzip");
      response->addHeader("Cache-Control", "public, max-age=31536000, immutable");
      request->send(response);
      return;
    }
    if (LittleFS.exists(plain)) {
      AsyncWebServerResponse* response = request->beginResponse(LittleFS, plain, type);
      response->addHeader("Cache-Control", "public, max-age=31536000, immutable");
      request->send(response);
      return;
    }
    request->send(404);
  }
};

// Unknown /api/* paths are a client error, not SPA navigation.
class ApiNotFoundHandler : public AsyncWebHandler {
 public:
  bool canHandle(AsyncWebServerRequest* request) const override {
    const String url = request->url();
    return url == "/api" || url.startsWith("/api/");
  }
  void handleRequest(AsyncWebServerRequest* request) override {
    request->send(404, RES_TYPE_JSON, status(0));
  }
};

void setupServer() {

  ws.onEvent(onWsEvent);
  server.addHandler(&ws);

  server.on("/", HTTP_GET, onRoot);

  server.on("/api/fs", HTTP_ANY, onFsRequest, onFsUpload);
#if VUESP_STORAGE_SD
  server.on("/api/sd/info", HTTP_GET, onSdInfo);
  server.on("/api/sd/list", HTTP_GET, onSdList);
  server.on("/api/sd/mkdir", HTTP_POST, onSdMkdir);
  server.on("/api/sd/rename", HTTP_POST, onSdRename);
  server.on("/api/sd/format", HTTP_POST, onSdFormat);
  server.on("/api/sd", HTTP_ANY, onSdRequest, onSdUpload);
  server.on("/api/copy", HTTP_ANY, onCopyFile);
#endif
  setupAudioApi(server);
  server.on("/api/update", HTTP_POST, onReqUpdate, onUpdate);
  server.on("/recovery", HTTP_GET, onRecovery);

#if VUESP_SCRIPT
  setupBytecodeHttp(server);
#endif

  // Unknown /api/* paths are a client error, not SPA navigation: this handler sits
  // after every API route and before the wildcard SPA fallback.
  static ApiNotFoundHandler apiNotFound;
  server.addHandler(&apiNotFound);

  // Content-addressed build files get an immutable cache; index.html and default.json keep
  // no-store through the static handler below. Register static handlers after API routes
  // so /api/* requests never probe LittleFS as static files.
  static CachedAssetHandler cachedAssets;
  server.addHandler(&cachedAssets);
  server.serveStatic("/", LittleFS, "/www/").setCacheControl("no-store");

  server.on("*", HTTP_ANY, onRoot);

  if (settings.authMode) {
    basicAuth.setUsername(settings.authLogin);
    basicAuth.setPassword(settings.authPass);
    basicAuth.setRealm("vuesp");
    basicAuth.setAuthFailureMessage("Authentication failed");
    basicAuth.setAuthType(AsyncAuthType::AUTH_BASIC);
    basicAuth.generateHash();
    server.addMiddleware(&basicAuth);
  }

  server.begin();
}

void loopServer(uint32_t now) {
  // Scanning clients every millisecond is wasteful; once per second is enough
  // to release disconnected sockets.
  if (now - lastCleanup >= CLEANUP_INTERVAL_MS) {
    lastCleanup = now;
    ws.cleanupClients();
  }

  if (!ws.count()) return;

  if (now - lastTime > 1000) {
    lastTime = now;
    if (progress.status == 0) {
      sendProgress();
      progress.status = 5;
    } else {
      ws.binaryAll((uint8_t*)&ping, sizeof(ping));
    }
  }
}