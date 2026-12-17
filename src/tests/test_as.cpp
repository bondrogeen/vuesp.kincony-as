#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../ir/ir_decode.h"
#include "../leds/color.h"

static int failures = 0;

static void expect(bool condition, const char* message) {
  if (!condition) {
    printf("FAIL: %s\n", message);
    failures++;
  }
}

static void testRgbParse() {
  uint8_t r = 1, g = 2, b = 3;

  expect(rgbParseHex("#112233", r, g, b), "parse #RRGGBB");
  expect(r == 0x11 && g == 0x22 && b == 0x33, "parse #RRGGBB value");

  expect(rgbParseHex("aabbcc", r, g, b), "parse RRGGBB without #");
  expect(r == 0xAA && g == 0xBB && b == 0xCC, "parse lowercase value");

  r = g = b = 9;
  expect(rgbParseHex("", r, g, b), "parse empty as off");
  expect(r == 0 && g == 0 && b == 0, "empty is black");

  r = g = b = 9;
  expect(rgbParseHex("off", r, g, b), "parse off");
  expect(r == 0 && g == 0 && b == 0, "off is black");

  r = g = b = 9;
  expect(rgbParseHex("OFF", r, g, b), "parse OFF");
  expect(r == 0 && g == 0 && b == 0, "OFF is black");

  expect(!rgbParseHex(nullptr, r, g, b), "reject null");
  expect(!rgbParseHex("#123", r, g, b), "reject short hex");
  expect(!rgbParseHex("1234567", r, g, b), "reject long hex");
  expect(!rgbParseHex("#GGGGGG", r, g, b), "reject non-hex");
  expect(!rgbParseHex(" #112233", r, g, b), "reject leading space");
  expect(!rgbParseHex("off!", r, g, b), "reject bad off text");
}

static void testRgbFormat() {
  char out[8];

  expect(rgbFormatHex(0x11, 0x22, 0xAB, out, sizeof(out)), "format color");
  expect(strcmp(out, "#1122AB") == 0, "format uppercase value");

  expect(rgbFormatHex(0, 0, 0, out, sizeof(out)), "format black");
  expect(strcmp(out, "") == 0, "black formats as empty/off");

  expect(!rgbFormatHex(1, 2, 3, out, 7), "reject too small buffer");
  expect(!rgbFormatHex(1, 2, 3, nullptr, 8), "reject null buffer");
  expect(!rgbFormatHex(0, 0, 0, out, 0), "reject zero buffer");
}

static const uint32_t kNecLeaderMark = 9000;
static const uint32_t kNecLeaderSpace = 4500;
static const uint32_t kNecBitMark = 562;
static const uint32_t kNecZeroSpace = 562;
static const uint32_t kNecOneSpace = 1687;

static size_t buildFrame(uint32_t raw, uint32_t* durations, uint8_t* levels,
                         size_t capacity, bool stopBit) {
  if (capacity < (stopBit ? 67 : 66)) return 0;
  durations[0] = kNecLeaderMark;
  levels[0] = 0;
  durations[1] = kNecLeaderSpace;
  levels[1] = 1;
  size_t pos = 2;
  for (uint8_t bit = 0; bit < 32; bit++) {
    durations[pos] = kNecBitMark;
    levels[pos] = 0;
    pos++;
    const bool one = (raw >> bit) & 1;
    durations[pos] = one ? kNecOneSpace : kNecZeroSpace;
    levels[pos] = 1;
    pos++;
  }
  if (stopBit) {
    durations[pos] = kNecBitMark;
    levels[pos] = 0;
    pos++;
  }
  return pos;
}

static void testNecDecode() {
  uint32_t durations[67];
  uint8_t levels[67];
  NecFrame frame = {};

  // address 0x00, ~0x00 = 0xFF, command 0x16, ~0x16 = 0xE9.
  const uint32_t raw = 0xE916FF00u;
  size_t count = buildFrame(raw, durations, levels, 67, true);
  expect(necDecode(durations, levels, count, frame), "decode valid NEC frame");
  expect(frame.raw == raw, "raw 32-bit code");
  expect(frame.address == 0x00, "NEC address");
  expect(frame.command == 0x16, "NEC command");

  const uint32_t raw2 = 0xFB04FB04u;  // address 0x04, ~0x04 = 0xFB, cmd 0x04, ~cmd 0xFB
  count = buildFrame(raw2, durations, levels, 67, false);
  expect(necDecode(durations, levels, count, frame), "decode frame without stop");
  expect(frame.raw == raw2, "second raw value");
  expect(frame.address == 0x04, "second address");
  expect(frame.command == 0x04, "second command");

  // Broken address complement.
  const uint32_t badAddress = 0xE916FE00u;
  count = buildFrame(badAddress, durations, levels, 67, false);
  expect(!necDecode(durations, levels, count, frame), "reject address complement");

  // Broken command complement.
  const uint32_t badCommand = 0xE916FF00u ^ (1u << 24);
  count = buildFrame(badCommand, durations, levels, 67, false);
  expect(!necDecode(durations, levels, count, frame), "reject command complement");

  // Wrong leader mark / space.
  count = buildFrame(raw, durations, levels, 67, false);
  durations[0] = 7000;
  expect(!necDecode(durations, levels, count, frame), "reject short leader mark");
  durations[0] = kNecLeaderMark;
  durations[1] = 3000;
  expect(!necDecode(durations, levels, count, frame), "reject short leader space");

  // Wrong bit mark and invalid bit space.
  count = buildFrame(raw, durations, levels, 67, false);
  durations[2] = 200;
  expect(!necDecode(durations, levels, count, frame), "reject short bit mark");
  count = buildFrame(raw, durations, levels, 67, false);
  durations[3] = 1000;
  expect(!necDecode(durations, levels, count, frame), "reject invalid bit space");

  // Wrong levels, truncated data, null pointers.
  count = buildFrame(raw, durations, levels, 67, false);
  levels[0] = 1;
  expect(!necDecode(durations, levels, count, frame), "reject wrong leader level");
  count = buildFrame(raw, durations, levels, 67, false);
  expect(!necDecode(durations, levels, count - 1, frame), "reject truncated frame");
  expect(!necDecode(nullptr, levels, count, frame), "reject null durations");
  expect(!necDecode(durations, nullptr, count, frame), "reject null levels");
}

int main() {
  testRgbParse();
  testRgbFormat();
  testNecDecode();

  if (failures) {
    printf("%d AS test(s) failed\n", failures);
    return 1;
  }
  printf("AS tests passed\n");
  return 0;
}
