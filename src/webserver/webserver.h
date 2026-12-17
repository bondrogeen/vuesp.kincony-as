#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#include <ArduinoOTA.h>
#include <ESPAsyncWebServer.h>

#include "../pages/recovery.h"
#include "./ws.h"
#include "./init/init.h"
#include "./device/device.h"
#include "./files/files.h"
#include "./const/protocol.h"

#define RES_TYPE_JSON "application/json"

// Small constant JSON replies are string literals: returning const char* keeps
// them off the heap (F9), the web response copies them synchronously.
const char* status(uint8_t state);
void setupServer();
void loopServer(uint32_t now);

#endif