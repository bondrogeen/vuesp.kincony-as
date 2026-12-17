#ifndef LEDS_COLOR_H
#define LEDS_COLOR_H

#include <stddef.h>
#include <stdint.h>

// Pure RGB hex helpers shared by the firmware and host tests.
// parse accepts "#RRGGBB", "RRGGBB", "off" and an empty string (off).
// format writes "" for black and "#RRGGBB" (uppercase) otherwise.
bool rgbParseHex(const char* text, uint8_t& r, uint8_t& g, uint8_t& b);
bool rgbFormatHex(uint8_t r, uint8_t g, uint8_t b, char* out, size_t size);

#endif
