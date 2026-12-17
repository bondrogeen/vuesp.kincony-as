// Host tests for the shared Modbus codec (src/modbus/modbus_codec.cpp).
// Pure functions only: no Arduino/LittleFS dependencies.
//
// Reference vectors for CRC-16/MODBUS come from the public standard check
// value ("123456789" -> 0x4B37) and from hand-computed Modbus RTU frames.
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../modbus/modbus.h"
#include "../modbus/modbus_codec.h"

static int failures = 0;

static void expect(bool condition, const char* message) {
  if (!condition) {
    printf("FAIL: %s\n", message);
    failures++;
  }
}

static void expectBytes(const uint8_t* actual, const uint8_t* expected, size_t len,
                        const char* message) {
  if (memcmp(actual, expected, len) == 0) return;
  printf("FAIL: %s\n  expected:", message);
  for (size_t i = 0; i < len; i++) printf(" %02X", expected[i]);
  printf("\n  actual:  ");
  for (size_t i = 0; i < len; i++) printf(" %02X", actual[i]);
  printf("\n");
  failures++;
}

static bool closeTo(double actual, double expected, double epsilon) {
  const double diff = actual - expected;
  return diff < epsilon && diff > -epsilon;
}

static uint8_t encodeBytes(uint8_t* out, size_t capacity, uint8_t type, uint8_t registers,
                           double value, const char* text, uint8_t flags) {
  memset(out, 0xAA, capacity);
  mbEncode(type, registers, value, text, flags, out);
  return (uint8_t)(mbCodecRegisters(type, registers) * 2);
}

static double roundTrip(uint8_t type, double value, uint8_t flags, uint8_t registers) {
  uint8_t bytes[MODBUS_ENCODE_MAX_REGS * 2];
  encodeBytes(bytes, sizeof(bytes), type, registers, value, nullptr, flags);
  return mbDecode(type, bytes, registers, flags, nullptr, 0);
}

// ------------------------------------------------------------------ CRC-16

static void testCrcReferenceValues() {
  const uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  expect(mbCrc16(check, sizeof(check)) == 0x4B37,
         "CRC-16/MODBUS check value for \"123456789\" is 0x4B37");

  const uint8_t request[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
  expect(mbCrc16(request, sizeof(request)) == 0x0A84,
         "CRC of read request 01 03 00 00 00 01 is 0x0A84");

  expect(mbCrc16(nullptr, 0) == 0xFFFF, "CRC of empty input is the 0xFFFF seed");
  expect(mbCrc16(check, 0) == 0xFFFF, "CRC over len 0 ignores bytes");
}

static void testCrcByteOrderAndLengths() {
  const uint8_t check[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};

  // Partial lengths must be prefix CRCs, not values of a generic hash.
  expect(mbCrc16(check, 1) == 0x947E, "CRC of single byte '1'");
  expect(mbCrc16(check, 2) == 0xF595, "CRC of \"12\"");
  expect(mbCrc16(check, 8) == 0x37DD, "CRC of \"12345678\"");

  // Byte order matters: swapping two input bytes changes the checksum.
  const uint8_t ab[] = {0x01, 0x02};
  const uint8_t ba[] = {0x02, 0x01};
  expect(mbCrc16(ab, 2) == 0xE181, "CRC of 01 02");
  expect(mbCrc16(ba, 2) == 0x10C1, "CRC of 02 01");
  expect(mbCrc16(ab, 2) != mbCrc16(ba, 2), "CRC depends on input byte order");

  // Wire order: low byte first, high byte second (CRC-16/MODBUS on RTU).
  const uint16_t crc = mbCrc16(check, sizeof(check));
  expect((uint8_t)(crc & 0xFF) == 0x37, "CRC low byte is sent first");
  expect((uint8_t)(crc >> 8) == 0x4B, "CRC high byte is sent second");

  const uint8_t request[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
  const uint16_t requestCrc = mbCrc16(request, sizeof(request));
  const uint8_t frame[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01,
                           (uint8_t)(requestCrc & 0xFF), (uint8_t)(requestCrc >> 8)};
  expect(frame[6] == 0x84 && frame[7] == 0x0A,
         "standard request frame carries CRC as 84 0A on the wire");
  expect(mbCrc16(frame, sizeof(frame)) == 0,
         "CRC over a complete valid frame (data + CRC) is zero");
}

// --------------------------------------------------------------- frame CRC

static void testFrameCrcOk() {
  uint8_t frame[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0A};
  expect(mbFrameCrcOk(frame, sizeof(frame)), "valid 8-byte frame accepted");

  uint8_t bad[sizeof(frame)];

  memcpy(bad, frame, sizeof(bad));
  bad[6] ^= 0x01;
  expect(!mbFrameCrcOk(bad, sizeof(bad)), "flipped CRC low bit rejected");

  memcpy(bad, frame, sizeof(bad));
  bad[7] ^= 0x80;
  expect(!mbFrameCrcOk(bad, sizeof(bad)), "flipped CRC high bit rejected");

  memcpy(bad, frame, sizeof(bad));
  bad[3] ^= 0x01;
  expect(!mbFrameCrcOk(bad, sizeof(bad)), "corrupted payload rejected");

  // Same bytes in the opposite order must not be accepted.
  const uint8_t swapped[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x0A, 0x84};
  expect(!mbFrameCrcOk(swapped, sizeof(swapped)), "swapped CRC bytes rejected");

  // Frame shorter than addr+fc+crc cannot be validated.
  expect(!mbFrameCrcOk(nullptr, 0), "empty frame rejected");
  expect(!mbFrameCrcOk(frame, 1), "1-byte frame rejected");
  expect(!mbFrameCrcOk(frame, 3), "3-byte frame rejected");

  // The shortest valid RTU frame is 4 bytes: two data bytes + CRC.
  const uint8_t minimal[] = {0x01, 0x02, 0x81, 0xE1};
  expect(mbFrameCrcOk(minimal, sizeof(minimal)), "minimal 4-byte frame accepted");

  // A trailing byte shifts the CRC window and must fail. (0x00 would
  // accidentally form another valid frame: CRC(01 02 81) = 0x00E1.)
  const uint8_t trailing[] = {0x01, 0x02, 0x81, 0xE1, 0xFF};
  expect(!mbFrameCrcOk(trailing, sizeof(trailing)), "extra trailing byte rejected");
}

// ----------------------------------------------------------------- registers

static void testCodecRegisters() {
  expect(mbCodecRegisters(MODBUS_TYPE_U16, 0) == 1, "U16 default width is 1 register");
  expect(mbCodecRegisters(MODBUS_TYPE_U16, 5) == 5, "U16 honours explicit width 5");
  expect(mbCodecRegisters(MODBUS_TYPE_S16, 0) == 1, "S16 default width is 1 register");
  expect(mbCodecRegisters(MODBUS_TYPE_BOOL, 0) == 1, "BOOL default width is 1 register");
  expect(mbCodecRegisters(MODBUS_TYPE_STRING, 0) == 1, "STRING default width is 1 register");
  expect(mbCodecRegisters(MODBUS_TYPE_STRING, 4) == 4, "STRING honours explicit width");

  expect(mbCodecRegisters(MODBUS_TYPE_U32, 0) == 2, "U32 default width is 2 registers");
  expect(mbCodecRegisters(MODBUS_TYPE_S32, 1) == 2, "S32 clamps width 1 up to 2");
  expect(mbCodecRegisters(MODBUS_TYPE_FLOAT32, 0) == 2, "FLOAT32 default width is 2");
  expect(mbCodecRegisters(MODBUS_TYPE_FLOAT32, 3) == 3, "FLOAT32 keeps explicit width 3");

  expect(mbCodecRegisters(MODBUS_TYPE_U64, 0) == 4, "U64 default width is 4 registers");
  expect(mbCodecRegisters(MODBUS_TYPE_S64, 2) == 4, "S64 clamps width 2 up to 4");
  expect(mbCodecRegisters(MODBUS_TYPE_FLOAT64, 0) == 4, "FLOAT64 default width is 4");

  expect(mbCodecRegisters(MODBUS_TYPE_U16, 20) == MODBUS_ENCODE_MAX_REGS,
         "width above maximum is clamped");
  expect(mbCodecRegisters(MODBUS_TYPE_U32, 255) == MODBUS_ENCODE_MAX_REGS,
         "255 registers clamp to MODBUS_ENCODE_MAX_REGS");
  expect(mbCodecRegisters(MODBUS_TYPE_U64, MODBUS_ENCODE_MAX_REGS) == MODBUS_ENCODE_MAX_REGS,
         "maximum width is kept");

  expect(mbCodecRegisters(99, 0) == 1, "unknown type uses the 1-register default");
  expect(mbCodecRegisters(MODBUS_TYPE_BCD, 0) == 1, "BCD default width is 1 register");
}

// ------------------------------------------------------------- 16-bit encode

static void testEncode16() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];

  uint8_t len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 0, 0x1234, nullptr, 0);
  const uint8_t u16[] = {0x12, 0x34};
  expect(len == 2, "U16 encodes to 2 bytes");
  expectBytes(out, u16, sizeof(u16), "U16 0x1234 is big-endian on the wire");
  expect(mbDecode(MODBUS_TYPE_U16, out, 0, 0, nullptr, 0) == 0x1234, "U16 round-trip");

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 0, 0, nullptr, 0);
  const uint8_t zero[] = {0x00, 0x00};
  expect(len == 2, "U16 zero encodes to 2 bytes");
  expectBytes(out, zero, sizeof(zero), "U16 zero is 00 00");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 0, 65535, nullptr, 0);
  const uint8_t u16max[] = {0xFF, 0xFF};
  expectBytes(out, u16max, sizeof(u16max), "U16 max is FF FF");
  expect(mbDecode(MODBUS_TYPE_U16, out, 0, 0, nullptr, 0) == 65535, "U16 max decodes");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 0, 70000, nullptr, 0);
  const uint8_t u16wrap[] = {0x11, 0x70};
  expectBytes(out, u16wrap, sizeof(u16wrap), "U16 truncates 70000 to its low 16 bits");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_S16, 0, -1, nullptr, 0);
  const uint8_t sminus1[] = {0xFF, 0xFF};
  expectBytes(out, sminus1, sizeof(sminus1), "S16 -1 is FF FF");
  expect(mbDecode(MODBUS_TYPE_S16, out, 0, 0, nullptr, 0) == -1, "S16 -1 round-trip");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_S16, 0, -32768, nullptr, 0);
  const uint8_t smin[] = {0x80, 0x00};
  expectBytes(out, smin, sizeof(smin), "S16 min is 80 00");
  expect(mbDecode(MODBUS_TYPE_S16, out, 0, 0, nullptr, 0) == -32768, "S16 min decodes");

  // BOOL/BIT/ENUM are the 1-register default path; no value normalisation.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_BOOL, 0, 1, nullptr, 0);
  const uint8_t boolOne[] = {0x00, 0x01};
  expectBytes(out, boolOne, sizeof(boolOne), "BOOL 1 is 00 01");
  expect(mbDecode(MODBUS_TYPE_BOOL, out, 0, 0, nullptr, 0) == 1, "BOOL decodes");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_BOOL, 0, 2, nullptr, 0);
  const uint8_t boolTwo[] = {0x00, 0x02};
  expectBytes(out, boolTwo, sizeof(boolTwo), "BOOL does not normalise 2 to 1");
  expect(mbDecode(MODBUS_TYPE_BOOL, out, 0, 0, nullptr, 0) == 2,
         "BOOL decode returns the raw register value");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_ENUM, 0, 5, nullptr, 0);
  const uint8_t enumFive[] = {0x00, 0x05};
  expectBytes(out, enumFive, sizeof(enumFive), "ENUM 5 is 00 05");
  expect(mbDecode(MODBUS_TYPE_ENUM, out, 0, 0, nullptr, 0) == 5, "ENUM round-trip");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_BIT, 0, 1, nullptr, 0);
  expectBytes(out, boolOne, sizeof(boolOne), "BIT 1 is 00 01");
  expect(mbDecode(MODBUS_TYPE_BIT, out, 0, 0, nullptr, 0) == 1, "BIT decodes");
}

// ------------------------------------------------------------- 32-bit encode

static void testEncode32() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];
  uint8_t len = 0;

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U32, 0, 0x12345678, nullptr, 0);
  const uint8_t u32[] = {0x12, 0x34, 0x56, 0x78};
  expect(len == 4, "U32 encodes to 4 bytes");
  expectBytes(out, u32, sizeof(u32), "U32 0x12345678 on the wire");
  expect(mbDecode(MODBUS_TYPE_U32, out, 0, 0, nullptr, 0) == 0x12345678, "U32 round-trip");

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U32, 0, 4294967295.0, nullptr, 0);
  const uint8_t u32max[] = {0xFF, 0xFF, 0xFF, 0xFF};
  expect(len == 4, "U32 max encodes to 4 bytes");
  expectBytes(out, u32max, sizeof(u32max), "U32 max is FF FF FF FF");
  expect(mbDecode(MODBUS_TYPE_U32, out, 0, 0, nullptr, 0) == 4294967295.0,
         "U32 max decodes");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_U32, 0, 0, nullptr, 0);
  const uint8_t zero4[] = {0x00, 0x00, 0x00, 0x00};
  expectBytes(out, zero4, sizeof(zero4), "U32 zero is four zero bytes");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_S32, 0, 2147483647.0, nullptr, 0);
  const uint8_t s32max[] = {0x7F, 0xFF, 0xFF, 0xFF};
  expectBytes(out, s32max, sizeof(s32max), "S32 max is 7F FF FF FF");
  expect(mbDecode(MODBUS_TYPE_S32, out, 0, 0, nullptr, 0) == 2147483647.0,
         "S32 max decodes");

  // Negative doubles pass through a float -> uint32_t conversion; g++ and
  // clang++ (the CI compilers) wrap modulo 2^32, matching the S32 wire format.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_S32, 0, -2, nullptr, 0);
  const uint8_t s32minus2[] = {0xFF, 0xFF, 0xFF, 0xFE};
  expectBytes(out, s32minus2, sizeof(s32minus2), "S32 -2 is FF FF FF FE");
  expect(mbDecode(MODBUS_TYPE_S32, out, 0, 0, nullptr, 0) == -2, "S32 -2 round-trip");

  const uint8_t s32minWire[] = {0x80, 0x00, 0x00, 0x00};
  expect(mbDecode(MODBUS_TYPE_S32, s32minWire, 0, 0, nullptr, 0) == -2147483648.0,
         "S32 min decodes from 80 00 00 00");
}

// ------------------------------------------------------------- 64-bit encode

static void testEncode64() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];
  uint8_t len = 0;

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U64, 0, 4294967296.0, nullptr, 0);
  const uint8_t u64[] = {0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00};
  expect(len == 8, "U64 encodes to 8 bytes");
  expectBytes(out, u64, sizeof(u64), "U64 2^32 on the wire");
  expect(mbDecode(MODBUS_TYPE_U64, out, 0, 0, nullptr, 0) == 4294967296.0,
         "U64 2^32 round-trip");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_U64, 0, 0, nullptr, 0);
  const uint8_t zero8[] = {0, 0, 0, 0, 0, 0, 0, 0};
  expectBytes(out, zero8, sizeof(zero8), "U64 zero is eight zero bytes");

  // 2^64-1 is not representable as a double; the cast rounds up to 2^64.
  const uint8_t u64maxWire[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  expect(mbDecode(MODBUS_TYPE_U64, u64maxWire, 0, 0, nullptr, 0) == 18446744073709551616.0,
         "U64 max saturates to 2^64 as a double");

  const uint8_t s64minus1[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  expect(mbDecode(MODBUS_TYPE_S64, s64minus1, 0, 0, nullptr, 0) == -1, "S64 -1 decodes");

  const uint8_t s64min[] = {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  expect(mbDecode(MODBUS_TYPE_S64, s64min, 0, 0, nullptr, 0) == -9223372036854775808.0,
         "S64 min decodes to -2^63");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_S64, 0, -1, nullptr, 0);
  const uint8_t s64minus1Wire[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  expectBytes(out, s64minus1Wire, sizeof(s64minus1Wire), "S64 -1 is eight FF bytes");
  expect(mbDecode(MODBUS_TYPE_S64, out, 0, 0, nullptr, 0) == -1, "S64 -1 round-trip");
}

// ---------------------------------------------------------------- float32/64

static void testFloat32() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT32, 0, 1.0, nullptr, 0);
  const uint8_t one[] = {0x3F, 0x80, 0x00, 0x00};
  expectBytes(out, one, sizeof(one), "FLOAT32 1.0 is 3F 80 00 00");
  expect(mbDecode(MODBUS_TYPE_FLOAT32, out, 0, 0, nullptr, 0) == 1.0, "FLOAT32 1.0 round-trip");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT32, 0, -2.5, nullptr, 0);
  const uint8_t minus2_5[] = {0xC0, 0x20, 0x00, 0x00};
  expectBytes(out, minus2_5, sizeof(minus2_5), "FLOAT32 -2.5 is C0 20 00 00");
  expect(mbDecode(MODBUS_TYPE_FLOAT32, out, 0, 0, nullptr, 0) == -2.5,
         "FLOAT32 -2.5 round-trip");

  // +0 and -0 are distinct on the wire and keep their sign when decoded.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT32, 0, 0.0, nullptr, 0);
  const uint8_t plusZero[] = {0x00, 0x00, 0x00, 0x00};
  expectBytes(out, plusZero, sizeof(plusZero), "FLOAT32 +0 is 00 00 00 00");
  const double decodedPlusZero = mbDecode(MODBUS_TYPE_FLOAT32, out, 0, 0, nullptr, 0);
  expect(decodedPlusZero == 0.0 && !signbit(decodedPlusZero), "FLOAT32 +0 keeps positive sign");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT32, 0, -0.0, nullptr, 0);
  const uint8_t minusZero[] = {0x80, 0x00, 0x00, 0x00};
  expectBytes(out, minusZero, sizeof(minusZero), "FLOAT32 -0 is 80 00 00 00");
  const double decodedMinusZero = mbDecode(MODBUS_TYPE_FLOAT32, out, 0, 0, nullptr, 0);
  expect(decodedMinusZero == 0.0 && signbit(decodedMinusZero),
         "FLOAT32 -0 keeps negative sign");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT32, 0, NAN, nullptr, 0);
  expect(isnan(mbDecode(MODBUS_TYPE_FLOAT32, out, 0, 0, nullptr, 0)),
         "FLOAT32 NaN survives the round-trip");

  // 0.1 is not exact in binary32; compare against the single-precision value.
  const double tenth = roundTrip(MODBUS_TYPE_FLOAT32, 0.1, 0, 0);
  expect(closeTo(tenth, 0.10000000149011612, 1e-12), "FLOAT32 0.1 keeps single precision");
}

static void testFloat64() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];
  uint8_t len = 0;

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT64, 0, 1.5, nullptr, 0);
  const uint8_t oneAndHalf[] = {0x3F, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  expect(len == 8, "FLOAT64 encodes to 8 bytes");
  expectBytes(out, oneAndHalf, sizeof(oneAndHalf), "FLOAT64 1.5 on the wire");
  expect(mbDecode(MODBUS_TYPE_FLOAT64, out, 0, 0, nullptr, 0) == 1.5,
         "FLOAT64 1.5 round-trip");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT64, 0, -2.0, nullptr, 0);
  const uint8_t minusTwo[] = {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  expectBytes(out, minusTwo, sizeof(minusTwo), "FLOAT64 -2 on the wire");
  expect(mbDecode(MODBUS_TYPE_FLOAT64, out, 0, 0, nullptr, 0) == -2.0,
         "FLOAT64 -2 round-trip");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT64, 0, -0.0, nullptr, 0);
  const double minusZero = mbDecode(MODBUS_TYPE_FLOAT64, out, 0, 0, nullptr, 0);
  expect(minusZero == 0.0 && signbit(minusZero), "FLOAT64 -0 keeps negative sign");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT64, 0, NAN, nullptr, 0);
  expect(isnan(mbDecode(MODBUS_TYPE_FLOAT64, out, 0, 0, nullptr, 0)),
         "FLOAT64 NaN survives the round-trip");

  const uint8_t negInf[] = {0xFF, 0xF0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  const double inf = mbDecode(MODBUS_TYPE_FLOAT64, negInf, 0, 0, nullptr, 0);
  expect(isinf(inf) && signbit(inf), "FLOAT64 -inf decodes");

  const uint8_t nan[] = {0x7F, 0xF8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  expect(isnan(mbDecode(MODBUS_TYPE_FLOAT64, nan, 0, 0, nullptr, 0)),
         "FLOAT64 NaN decodes");

  expect(closeTo(roundTrip(MODBUS_TYPE_FLOAT64, 0.1, 0, 0), 0.1, 1e-15),
         "FLOAT64 0.1 round-trip");
}

// ------------------------------------------------------------------- strings

static void testStrings() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];
  char text[32];
  uint8_t len = 0;

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_STRING, 2, 0, "ABCD", 0);
  const uint8_t abcd[] = {0x41, 0x42, 0x43, 0x44};
  expect(len == 4, "STRING 2 registers encode to 4 bytes");
  expectBytes(out, abcd, sizeof(abcd), "STRING packs two chars per register");

  memset(text, 0x7F, sizeof(text));
  double value = mbDecode(MODBUS_TYPE_STRING, out, 2, 0, text, sizeof(text));
  expect(strcmp(text, "ABCD") == 0, "STRING decodes ABCD");
  expect(value == 0.0, "STRING decode returns numeric zero");

  // The register width truncates the string on encode.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_STRING, 1, 0, "ABCD", 0);
  const uint8_t ab[] = {0x41, 0x42};
  expectBytes(out, ab, sizeof(ab), "STRING 1 register keeps only AB");

  // A null text pointer encodes zero-filled registers.
  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_STRING, 2, 0, nullptr, 0);
  const uint8_t blanks[] = {0x00, 0x00, 0x00, 0x00};
  expect(len == 4, "null STRING encodes to 4 bytes");
  expectBytes(out, blanks, sizeof(blanks), "null STRING is zero-filled");

  // Zero bytes are skipped while decoding, so "A\0BC" reads back as "ABC".
  const uint8_t embeddedNul[] = {0x41, 0x00, 0x42, 0x43};
  memset(text, 0x7F, sizeof(text));
  mbDecode(MODBUS_TYPE_STRING, embeddedNul, 2, 0, text, sizeof(text));
  expect(strcmp(text, "ABC") == 0, "STRING decode skips zero bytes");

  // Buffer limits: textSize - 1 characters plus the NUL terminator.
  memset(text, 0x7F, sizeof(text));
  mbDecode(MODBUS_TYPE_STRING, abcd, 2, 0, text, 3);
  expect(strcmp(text, "AB") == 0, "STRING decode truncates to textSize - 1");
  expect(text[2] == '\0', "STRING decode always terminates the buffer");

  memset(text, 0x7F, sizeof(text));
  mbDecode(MODBUS_TYPE_STRING, abcd, 2, 0, text, 5);
  expect(strcmp(text, "ABCD") == 0, "STRING fits exactly with the terminator");

  memset(text, 0x7F, sizeof(text));
  mbDecode(MODBUS_TYPE_STRING, abcd, 2, 0, text, 1);
  expect(text[0] == '\0', "textSize 1 yields an empty string");

  // No text buffer is a safe no-op for decode.
  expect(mbDecode(MODBUS_TYPE_STRING, abcd, 2, 0, nullptr, 0) == 0.0,
         "STRING decode without a text buffer is safe");
}

// ----------------------------------------------------------------- BCD/default

static void testBcdAndDefaults() {
  // BCD has a decoder only; encode takes the 1-register default path.
  const uint8_t bcd[] = {0x12, 0x34};
  expect(mbDecode(MODBUS_TYPE_BCD, bcd, 0, 0, nullptr, 0) == 1234, "BCD 12 34 decodes to 1234");

  const uint8_t bcdZero[] = {0x00, 0x00};
  expect(mbDecode(MODBUS_TYPE_BCD, bcdZero, 0, 0, nullptr, 0) == 0, "BCD 00 00 decodes to 0");

  // Nibbles above 9 are not validated; they contribute their raw value.
  const uint8_t bcdOdd[] = {0x1A, 0x2B};
  const double odd = mbDecode(MODBUS_TYPE_BCD, bcdOdd, 0, 0, nullptr, 0);
  expect(odd == 1 * 1000 + 10 * 100 + 2 * 10 + 11, "BCD does not reject nibbles A-F");

  const uint8_t raw[] = {0x12, 0x34};
  expect(mbDecode(99, raw, 0, 0, nullptr, 0) == 0x1234,
         "unknown type decodes as a raw 16-bit register");
}

// ------------------------------------------------------- endianness flags

static void testWordLittle() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];

  // 1-register types are unaffected by WORD_LITTLE.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 0, 0x1234, nullptr, MODBUS_FLAG_WORD_LITTLE);
  const uint8_t u16[] = {0x12, 0x34};
  expectBytes(out, u16, sizeof(u16), "WORD_LITTLE is ignored for 1 register");

  // 2-register types reverse the register order on the wire...
  encodeBytes(out, sizeof(out), MODBUS_TYPE_U32, 0, 0x00010002, nullptr, MODBUS_FLAG_WORD_LITTLE);
  const uint8_t u32[] = {0x00, 0x02, 0x00, 0x01};
  expectBytes(out, u32, sizeof(u32), "WORD_LITTLE reverses 2 registers on encode");
  expect(roundTrip(MODBUS_TYPE_U32, 0x00010002, MODBUS_FLAG_WORD_LITTLE, 0) == 0x00010002,
         "U32 WORD_LITTLE round-trip");

  expect(roundTrip(MODBUS_TYPE_FLOAT32, 1.0, MODBUS_FLAG_WORD_LITTLE, 0) == 1.0,
         "FLOAT32 WORD_LITTLE round-trip");

  // Decode-side reversal for 4 registers matches the Vue reference, and encode
  // must produce exactly the same wire image.
  const uint8_t u64WordLittle[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00};
  expect(mbDecode(MODBUS_TYPE_U64, u64WordLittle, 0, MODBUS_FLAG_WORD_LITTLE, nullptr, 0) ==
             4294967296.0,
         "U64 WORD_LITTLE reverses 4 registers on decode");
  encodeBytes(out, sizeof(out), MODBUS_TYPE_U64, 0, 4294967296.0, nullptr,
              MODBUS_FLAG_WORD_LITTLE);
  expectBytes(out, u64WordLittle, sizeof(u64WordLittle),
              "U64 WORD_LITTLE reverses 4 registers on encode");
  expect(roundTrip(MODBUS_TYPE_U64, 4294967296.0, MODBUS_FLAG_WORD_LITTLE, 0) == 4294967296.0,
         "U64 WORD_LITTLE round-trip");
  expect(roundTrip(MODBUS_TYPE_FLOAT64, 1.5, MODBUS_FLAG_WORD_LITTLE, 0) == 1.5,
         "FLOAT64 WORD_LITTLE round-trip");

  // The reversal follows the register count, not the type: a 1-register type
  // widened to 4 registers is reversed exactly like U64 on both sides.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 4, 0x1234, nullptr, MODBUS_FLAG_WORD_LITTLE);
  const uint8_t wide[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x34};
  expectBytes(out, wide, sizeof(wide), "WORD_LITTLE follows the register count, not the type");
  expect(roundTrip(MODBUS_TYPE_U16, 0x1234, MODBUS_FLAG_WORD_LITTLE, 4) == 0x1234,
         "U16 over 4 registers with WORD_LITTLE round-trips");

  // 3-register strings are not reordered either.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_STRING, 3, 0, "ABCDEF",
              MODBUS_FLAG_WORD_LITTLE);
  const uint8_t abcdef[] = {0x41, 0x42, 0x43, 0x44, 0x45, 0x46};
  expectBytes(out, abcdef, sizeof(abcdef), "WORD_LITTLE is ignored for 3 registers");
}

static void testByteLittle() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];

  // Decode swaps the two bytes inside every register.
  const uint8_t wire[] = {0x34, 0x12};
  expect(mbDecode(MODBUS_TYPE_U16, wire, 0, MODBUS_FLAG_BYTE_LITTLE, nullptr, 0) == 0x1234,
         "BYTE_LITTLE swaps bytes inside a register on decode");
  expect(mbDecode(MODBUS_TYPE_S16, wire, 0, MODBUS_FLAG_BYTE_LITTLE, nullptr, 0) == 0x1234,
         "S16 BYTE_LITTLE decode reads 0x3412 as 0x1234");

  const uint8_t floatWire[] = {0x80, 0x3F, 0x00, 0x00};
  expect(mbDecode(MODBUS_TYPE_FLOAT32, floatWire, 0, MODBUS_FLAG_BYTE_LITTLE, nullptr, 0) == 1.0,
         "FLOAT32 BYTE_LITTLE decode");

  // Both flags combine: bytes swap inside cells, then cells reverse.
  const uint8_t bothWire[] = {0x00, 0x00, 0x20, 0xC0};
  expect(mbDecode(MODBUS_TYPE_FLOAT32, bothWire, 0,
                  MODBUS_FLAG_WORD_LITTLE | MODBUS_FLAG_BYTE_LITTLE, nullptr, 0) == -2.5,
         "FLOAT32 WORD_LITTLE|BYTE_LITTLE decode");

  // Encode mirrors decode: bytes swap inside every register it emits.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 0, 0x1234, nullptr, MODBUS_FLAG_BYTE_LITTLE);
  expectBytes(out, wire, sizeof(wire), "BYTE_LITTLE swaps bytes inside a register on encode");
  expect(roundTrip(MODBUS_TYPE_U16, 0x1234, MODBUS_FLAG_BYTE_LITTLE, 0) == 0x1234,
         "U16 BYTE_LITTLE round-trip keeps byte order");
  expect(roundTrip(MODBUS_TYPE_U32, 0x12345678, MODBUS_FLAG_BYTE_LITTLE, 0) == 0x12345678,
         "U32 BYTE_LITTLE round-trip keeps byte order");

  // Both flags together reproduce exactly the vector decoded above.
  encodeBytes(out, sizeof(out), MODBUS_TYPE_FLOAT32, 0, -2.5, nullptr,
              MODBUS_FLAG_WORD_LITTLE | MODBUS_FLAG_BYTE_LITTLE);
  expectBytes(out, bothWire, sizeof(bothWire),
              "FLOAT32 WORD_LITTLE|BYTE_LITTLE encode matches the decode vector");
  expect(roundTrip(MODBUS_TYPE_FLOAT32, 1.0,
                   MODBUS_FLAG_WORD_LITTLE | MODBUS_FLAG_BYTE_LITTLE, 0) == 1.0,
         "FLOAT32 WORD_LITTLE|BYTE_LITTLE round-trip");
}

// ------------------------------------------ every type x every flag set

static const char* flagLabel(uint8_t flags) {
  switch (flags) {
    case 0:
      return "no flags";
    case MODBUS_FLAG_BYTE_LITTLE:
      return "BYTE_LITTLE";
    case MODBUS_FLAG_WORD_LITTLE:
      return "WORD_LITTLE";
    case MODBUS_FLAG_WORD_LITTLE | MODBUS_FLAG_BYTE_LITTLE:
      return "WORD_LITTLE|BYTE_LITTLE";
    default:
      return "unknown flags";
  }
}

static void expectRoundTrip(uint8_t type, double value, const char* name, uint8_t flags) {
  char message[128];
  snprintf(message, sizeof(message), "%s with %s round-trips", name, flagLabel(flags));
  expect(closeTo(roundTrip(type, value, flags, 0), value, 1e-9), message);
}

static void testFlagCombinations() {
  static const uint8_t flagSets[] = {0, MODBUS_FLAG_BYTE_LITTLE, MODBUS_FLAG_WORD_LITTLE,
                                     MODBUS_FLAG_WORD_LITTLE | MODBUS_FLAG_BYTE_LITTLE};

  // BCD is decode-only: encode treats it as a raw 1-register value, which the
  // decoder then reads as BCD digits, so it has no numeric round-trip.
  const struct ITypeCase {
    uint8_t type;
    double value;
    const char* name;
  } cases[] = {
      {MODBUS_TYPE_U16, 0x1234, "U16 0x1234"},
      {MODBUS_TYPE_S16, -1234, "S16 -1234"},
      {MODBUS_TYPE_U32, 0x12345678, "U32 0x12345678"},
      {MODBUS_TYPE_S32, -123456, "S32 -123456"},
      {MODBUS_TYPE_FLOAT32, -2.5, "FLOAT32 -2.5"},
      {MODBUS_TYPE_U64, 4294967296.0, "U64 2^32"},
      {MODBUS_TYPE_S64, -4294967296.0, "S64 -2^32"},
      {MODBUS_TYPE_FLOAT64, -1.5, "FLOAT64 -1.5"},
      {MODBUS_TYPE_BOOL, 1, "BOOL 1"},
      {MODBUS_TYPE_BIT, 1, "BIT 1"},
      {MODBUS_TYPE_ENUM, 5, "ENUM 5"},
  };

  for (size_t f = 0; f < sizeof(flagSets); f++) {
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
      expectRoundTrip(cases[c].type, cases[c].value, cases[c].name, flagSets[f]);
    }
  }

  // STRING round-trips as text rather than as a number.
  for (size_t f = 0; f < sizeof(flagSets); f++) {
    uint8_t bytes[MODBUS_ENCODE_MAX_REGS * 2];
    char text[16];
    char message[128];
    encodeBytes(bytes, sizeof(bytes), MODBUS_TYPE_STRING, 2, 0, "ABCD", flagSets[f]);
    memset(text, 0x7F, sizeof(text));
    mbDecode(MODBUS_TYPE_STRING, bytes, 2, flagSets[f], text, sizeof(text));
    snprintf(message, sizeof(message), "STRING \"ABCD\" with %s round-trips",
             flagLabel(flagSets[f]));
    expect(strcmp(text, "ABCD") == 0, message);
  }
}

// --------------------------------------------------- error/no-error surface

static void testErrorSurface() {
  uint8_t out[MODBUS_ENCODE_MAX_REGS * 2];
  uint8_t len = 0;

  // The codec has no error codes: unknown types fall back to a raw register
  // and invalid widths are clamped. These tests pin that contract.
  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U32, 1, 1.0, nullptr, 0);
  const uint8_t clamped[] = {0x00, 0x00, 0x00, 0x01};
  expect(len == 4, "U32 width 1 is clamped up to 2 registers");
  expectBytes(out, clamped, sizeof(clamped), "U32 width 1 encodes 4 bytes");
  expect(mbDecode(MODBUS_TYPE_U32, out, 1, 0, nullptr, 0) == 1.0,
         "U32 decode applies the same width clamp");

  len = encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 255, 1, nullptr, 0);
  expect(len == MODBUS_ENCODE_MAX_REGS * 2, "U16 width 255 is clamped to the maximum");
  const uint8_t first[] = {0x00, 0x01};
  expectBytes(out, first, sizeof(first), "clamped wide U16 starts with the value");

  encodeBytes(out, sizeof(out), MODBUS_TYPE_U16, 4, 0x1234, nullptr, 0);
  const uint8_t padded[] = {0x12, 0x34, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  expectBytes(out, padded, sizeof(padded), "extra U16 registers are zero-filled");
  expect(mbDecode(MODBUS_TYPE_U16, out, 4, 0, nullptr, 0) == 0x1234,
         "U16 decode ignores the extra registers");

  // Zero registers means "use the type minimum", not an error. The buffer
  // still holds 12 34 00 00 ... from the U16 encode above.
  expect(mbDecode(MODBUS_TYPE_U32, out, 0, 0, nullptr, 0) == 0x12340000,
         "U32 with registers 0 reads two registers");

  // A zero-sized text buffer must stay untouched.
  char untouched[2] = {'x', 'y'};
  mbDecode(MODBUS_TYPE_STRING, out, 2, 0, untouched, 0);
  expect(untouched[0] == 'x' && untouched[1] == 'y',
         "STRING decode with textSize 0 leaves the buffer untouched");
}

int main() {
  testCrcReferenceValues();
  testCrcByteOrderAndLengths();
  testFrameCrcOk();
  testCodecRegisters();
  testEncode16();
  testEncode32();
  testEncode64();
  testFloat32();
  testFloat64();
  testStrings();
  testBcdAndDefaults();
  testWordLittle();
  testByteLittle();
  testFlagCombinations();
  testErrorSurface();

  if (failures) {
    printf("%d modbus codec test(s) failed\n", failures);
    return 1;
  }
  printf("All modbus codec tests passed\n");
  return 0;
}
