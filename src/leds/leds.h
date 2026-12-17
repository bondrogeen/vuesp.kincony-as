#ifndef LEDS_H
#define LEDS_H

#include <stdint.h>

#define LEDS_STRIP_BOTTOM 0
#define LEDS_STRIP_TOP 1
#define LEDS_STRIP_ALL 255

void ledsSetup();
void ledsApplyColor(uint8_t strip, const char* hex);
void ledsOff(uint8_t mask);
void ledsApplyAll(const char* bottomHex, const char* topHex);
const char* ledsBottomHex();
const char* ledsTopHex();

#endif
