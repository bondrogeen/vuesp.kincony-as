#include "./color.h"

#include <string.h>

static int8_t hexNibble(char value) {
  if (value >= '0' && value <= '9') return (int8_t)(value - '0');
  if (value >= 'a' && value <= 'f') return (int8_t)(value - 'a' + 10);
  if (value >= 'A' && value <= 'F') return (int8_t)(value - 'A' + 10);
  return -1;
}

static bool isOffText(const char* text) {
  return strcmp(text, "off") == 0 || strcmp(text, "OFF") == 0 ||
         strcmp(text, "Off") == 0;
}

bool rgbParseHex(const char* text, uint8_t& r, uint8_t& g, uint8_t& b) {
  if (!text) return false;
  if (!text[0] || isOffText(text)) {
    r = 0;
    g = 0;
    b = 0;
    return true;
  }

  const char* hex = text[0] == '#' ? text + 1 : text;
  if (strlen(hex) != 6) return false;

  int8_t digits[6];
  for (uint8_t i = 0; i < 6; i++) {
    digits[i] = hexNibble(hex[i]);
    if (digits[i] < 0) return false;
  }

  r = (uint8_t)((digits[0] << 4) | digits[1]);
  g = (uint8_t)((digits[2] << 4) | digits[3]);
  b = (uint8_t)((digits[4] << 4) | digits[5]);
  return true;
}

bool rgbFormatHex(uint8_t r, uint8_t g, uint8_t b, char* out, size_t size) {
  if (!out || size == 0) return false;

  if (r == 0 && g == 0 && b == 0) {
    out[0] = '\0';
    return true;
  }

  if (size < 8) return false;
  static const char kHex[] = "0123456789ABCDEF";
  out[0] = '#';
  out[1] = kHex[(r >> 4) & 0x0F];
  out[2] = kHex[r & 0x0F];
  out[3] = kHex[(g >> 4) & 0x0F];
  out[4] = kHex[g & 0x0F];
  out[5] = kHex[(b >> 4) & 0x0F];
  out[6] = kHex[b & 0x0F];
  out[7] = '\0';
  return true;
}
