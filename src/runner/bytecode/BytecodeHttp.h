#ifndef VUESP_BYTECODE_HTTP_H
#define VUESP_BYTECODE_HTTP_H

#include <ESPAsyncWebServer.h>

// Bytecode HTTP API: /api/vm/bytecode (POST/GET), /api/vm/capabilities and
// /api/vm/list.
// Kept out of webserver.cpp so that file stays plain web infrastructure.
void setupBytecodeHttp(AsyncWebServer& server);

#endif
