#ifndef AUDIO_API_H
#define AUDIO_API_H

#include <ESPAsyncWebServer.h>

// Audio HTTP API: status, file list/download/delete/upload, record and play.
void setupAudioApi(AsyncWebServer& server);

#endif
