#ifndef WS_H
#define WS_H

#include <stddef.h>
#include <stdint.h>

#include "../const/protocol.h"

extern Progress progress;
uint8_t wsClientCount();
void sendProgress(bool force = false);
void wsSend(uint8_t* message, size_t len);
void wsSendAll(uint8_t* message, size_t len);
void wsSendTo(uint32_t id, uint8_t* message, size_t len);

#endif
