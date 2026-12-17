#ifndef FILES_WEB_H
#define FILES_WEB_H

#include <ESPAsyncWebServer.h>

// LittleFS browser used by the file manager, dashboard uploads and GPIO
// backup files: /fs
void onFsRequest(AsyncWebServerRequest* request);
void onFsUpload(AsyncWebServerRequest* request, String filename, size_t index, uint8_t* data, size_t len,
                bool final);

#endif
