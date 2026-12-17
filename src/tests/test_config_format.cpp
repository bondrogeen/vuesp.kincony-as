#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../config/ConfigFormat.h"

// Host-side tests for the pure config store format layer. The layout is a
// binary contract shared with src/config/ConfigStore.cpp and the on-device
// files, so the byte level is pinned here, not just the round trip.

static int failures = 0;

static void expect(bool condition, const char* message) {
  if (!condition) {
    printf("FAIL: %s\n", message);
    failures++;
  }
}

static void expectCrc(uint32_t actual, uint32_t expected, const char* message) {
  if (actual != expected) {
    printf("FAIL: %s (got 0x%08lX, want 0x%08lX)\n", message,
           (unsigned long)actual, (unsigned long)expected);
    failures++;
  }
}

static void expectU32(uint32_t actual, uint32_t expected, const char* message) {
  if (actual != expected) {
    printf("FAIL: %s (got %lu, want %lu)\n", message, (unsigned long)actual,
           (unsigned long)expected);
    failures++;
  }
}

// The test cannot call the file-local put16/put32, so it writes the CRC field
// of a hand-made buffer the same little-endian way the format defines.
static void writeLe32(uint8_t* out, uint32_t value) {
  out[0] = (uint8_t)(value & 0xFF);
  out[1] = (uint8_t)((value >> 8) & 0xFF);
  out[2] = (uint8_t)((value >> 16) & 0xFF);
  out[3] = (uint8_t)((value >> 24) & 0xFF);
}

// --------------------------------------------------------------- store header

static void testStoreHeaderExactBytes() {
  uint8_t buffer[kStoreHeaderSize];
  buildStoreHeader(buffer, 1, 2, 100);

  // magic "VUCF" | format 1 | reserved 0 | records 2 | payload 100 | crc
  // 0x4C594F0A little-endian. Pinned independently with zlib.crc32.
  static const uint8_t expected[kStoreHeaderSize] = {
      0x56, 0x55, 0x43, 0x46, 0x01, 0x00, 0x02, 0x00,
      0x64, 0x00, 0x00, 0x00, 0x0A, 0x4F, 0x59, 0x4C,
  };
  expect(memcmp(buffer, expected, sizeof(expected)) == 0,
         "store header is the documented byte layout");

  const IStoreHeader header = parseStoreHeader(buffer);
  expect(header.format == 1, "store header format");
  expect(header.recordCount == 2, "store header record count");
  expect(header.payloadSize == 100, "store header payload size");
  expect(header.magicOk, "store header magic accepted");
  expect(header.crcOk, "store header CRC accepted");
  expectCrc(header.crc, 0x4C594F0AUL, "store header stored CRC");
  expectCrc(header.crc, storeCrc32(buffer, kStoreHeaderCrcOffset),
            "store header CRC covers the first 12 bytes");
}

static void testStoreHeaderClearsBuffer() {
  uint8_t dirty[kStoreHeaderSize];
  uint8_t clean[kStoreHeaderSize];
  memset(dirty, 0xAA, sizeof(dirty));
  memset(clean, 0x5C, sizeof(clean));

  buildStoreHeader(dirty, 0, 0, 0);
  buildStoreHeader(clean, 0, 0, 0);

  expect(memcmp(dirty, clean, sizeof(dirty)) == 0,
         "buildStoreHeader defines every byte of the buffer");
  expect(dirty[kStoreReservedOffset] == 0, "reserved byte is zero");
}

static void testStoreHeaderBoundaries() {
  uint8_t buffer[kStoreHeaderSize];

  struct Case {
    uint8_t format;
    uint16_t records;
    uint32_t payload;
  };
  static const Case cases[] = {
      {0, 0, 0},
      {255, 0xFFFF, 0xFFFFFFFFUL},
      {1, 0x00FF, 0x000000FFUL},
      {1, 0xFF00, 0xFF000000UL},
      {7, 0x1234, 0x12345678UL},
  };

  for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
    buildStoreHeader(buffer, cases[i].format, cases[i].records, cases[i].payload);
    const IStoreHeader header = parseStoreHeader(buffer);
    expect(header.format == cases[i].format, "boundary case format round trips");
    expect(header.recordCount == cases[i].records,
           "boundary case record count round trips");
    expectU32(header.payloadSize, cases[i].payload,
              "boundary case payload size round trips");
    expect(header.magicOk && header.crcOk,
           "boundary case header passes both checks");
  }

  // Little-endian is part of the contract, not an accident of the host.
  buildStoreHeader(buffer, 1, 0x1234, 0x12345678UL);
  expect(buffer[kStoreRecordCountOffset] == 0x34 &&
             buffer[kStoreRecordCountOffset + 1] == 0x12,
         "record count is little-endian");
  expect(buffer[kStorePayloadSizeOffset] == 0x78 &&
             buffer[kStorePayloadSizeOffset + 1] == 0x56 &&
             buffer[kStorePayloadSizeOffset + 2] == 0x34 &&
             buffer[kStorePayloadSizeOffset + 3] == 0x12,
         "payload size is little-endian");
}

// -------------------------------------------------------------- record header

static void testRecordHeaderRoundTrip() {
  uint8_t buffer[kStoreRecordHeaderSize];
  memset(buffer, 0xAA, sizeof(buffer));

  buildRecordHeader(buffer, "wifi", 3, 0x1234, 0xDEADBEEFUL);

  const IStoreRecordHeader record = parseRecordHeader(buffer);
  expect(record.key == (const char*)buffer, "record key points into the buffer");
  expect(memcmp(record.key, "wifi", 4) == 0, "record key bytes");
  // memset zeroes the whole header first, so the rest of the key is padding.
  static const char zeros[kStoreRecordKeyLen - 4] = {0};
  expect(memcmp(record.key + 4, zeros, sizeof(zeros)) == 0,
         "record key is zero-padded to 12 bytes");
  expect(record.version == 3, "record version");
  expect(record.size == 0x1234, "record size");
  expectCrc(record.crc, 0xDEADBEEFUL, "record payload CRC");

  // version u16 at 12, size u16 at 14, crc u32 at 16, all little-endian.
  expect(buffer[kStoreRecordVersionOffset] == 0x03 &&
             buffer[kStoreRecordVersionOffset + 1] == 0x00,
         "record version is little-endian");
  expect(buffer[kStoreRecordSizeOffset] == 0x34 &&
             buffer[kStoreRecordSizeOffset + 1] == 0x12,
         "record size is little-endian");
  expect(buffer[kStoreRecordCrcOffset] == 0xEF &&
             buffer[kStoreRecordCrcOffset + 1] == 0xBE &&
             buffer[kStoreRecordCrcOffset + 2] == 0xAD &&
             buffer[kStoreRecordCrcOffset + 3] == 0xDE,
         "record CRC is little-endian");
}

static void testRecordHeaderKeyLengths() {
  uint8_t buffer[kStoreRecordHeaderSize];

  // 11 characters: fits with the trailing NUL inside the 12-byte key field.
  buildRecordHeader(buffer, "abcdefghijk", 0, 0, 0);
  expect(memcmp(buffer, "abcdefghijk", 11) == 0 && buffer[11] == 0,
         "an 11-char key keeps a NUL terminator");

  // 12 characters: strncpy keeps 11 and relies on the zeroed header.
  buildRecordHeader(buffer, "abcdefghijkl", 0, 0, 0);
  expect(memcmp(buffer, "abcdefghijk", 11) == 0 && buffer[11] == 0,
         "a 12-char key is truncated to 11 bytes");

  // Long key: truncated at the field width, never overruns the header.
  buildRecordHeader(buffer, "0123456789abcdefghijklmnopqrstuv", 0, 0, 0);
  expect(memcmp(buffer, "0123456789a", 11) == 0 && buffer[11] == 0,
         "a long key is truncated to the key field");

  // Empty key: all zero padding.
  buildRecordHeader(buffer, "", 0x0102, 0x0304, 0);
  expect(buffer[0] == 0 && buffer[kStoreRecordKeyLen - 1] == 0,
         "an empty key is all zero padding");
  expect(buffer[kStoreRecordVersionOffset] == 0x02 &&
             buffer[kStoreRecordSizeOffset] == 0x04,
         "accessors still work after an empty key");
}

static void testRecordHeaderClearsBuffer() {
  uint8_t dirty[kStoreRecordHeaderSize];
  uint8_t clean[kStoreRecordHeaderSize];
  memset(dirty, 0xAA, sizeof(dirty));
  memset(clean, 0x5C, sizeof(clean));

  buildRecordHeader(dirty, "ab", 0, 0, 0);
  buildRecordHeader(clean, "ab", 0, 0, 0);

  expect(memcmp(dirty, clean, sizeof(dirty)) == 0,
         "buildRecordHeader defines every byte of the buffer");
}

static void testRecordHeaderParsesWithoutTerminator() {
  // A real file can hold a full 12-byte key with no NUL. The parser must hand
  // back exactly kStoreRecordKeyLen bytes and keep decoding the fields.
  uint8_t buffer[kStoreRecordHeaderSize];
  memset(buffer, 'X', kStoreRecordKeyLen);
  buffer[kStoreRecordVersionOffset] = 0x05;
  buffer[kStoreRecordVersionOffset + 1] = 0x00;
  buffer[kStoreRecordSizeOffset] = 0x40;
  buffer[kStoreRecordSizeOffset + 1] = 0x00;
  writeLe32(buffer + kStoreRecordCrcOffset, 0x11223344UL);

  const IStoreRecordHeader record = parseRecordHeader(buffer);
  expect(memcmp(record.key, "XXXXXXXXXXXX", kStoreRecordKeyLen) == 0,
         "a non-terminated key is returned as-is");
  expect(record.version == 5, "version after a non-terminated key");
  expect(record.size == 0x40, "size after a non-terminated key");
  expectCrc(record.crc, 0x11223344UL, "crc after a non-terminated key");
}

// ------------------------------------------------------------------------ CRC

static void testCrcReferenceVectors() {
  const uint8_t digits[] = "123456789";
  expectCrc(storeCrc32(digits, 9), 0xCBF43926UL,
            "CRC-32 IEEE check value for 123456789");
  const char* fox = "The quick brown fox jumps over the lazy dog";
  expectCrc(storeCrc32((const uint8_t*)fox, strlen(fox)), 0x414FA339UL,
            "CRC-32 IEEE check value for the pangram");
  expectCrc(storeCrc32(nullptr, 0), 0,
            "an empty stream has a zero CRC");
  expectCrc(storeCrc32Begin(), 0xFFFFFFFFUL, "CRC begin value");
  expectCrc(storeCrc32End(storeCrc32Begin()), 0,
            "begin/end with no data yields zero");
}

static void testCrcIncrementalMatchesOneShot() {
  uint8_t payload[257];
  for (size_t i = 0; i < sizeof(payload); i++) {
    payload[i] = (uint8_t)(i * 37 + 11);
  }
  const uint32_t oneShot = storeCrc32(payload, sizeof(payload));

  for (size_t split = 0; split <= sizeof(payload); split++) {
    uint32_t crc = storeCrc32Begin();
    crc = storeCrc32Update(crc, payload, split);
    crc = storeCrc32Update(crc, payload + split, sizeof(payload) - split);
    if (storeCrc32End(crc) != oneShot) {
      printf("FAIL: two-chunk CRC differs at split %u\n", (unsigned)split);
      failures++;
      return;
    }
  }

  // Three chunks with a zero-length update in between must not change state.
  uint32_t crc = storeCrc32Begin();
  crc = storeCrc32Update(crc, payload, 1);
  crc = storeCrc32Update(crc, payload + 1, 0);
  crc = storeCrc32Update(crc, payload + 1, 100);
  crc = storeCrc32Update(crc, payload + 101, sizeof(payload) - 101);
  expectCrc(storeCrc32End(crc), oneShot, "multi-chunk CRC matches one-shot");
}

static void testCrcDetectsCorruption() {
  uint8_t payload[8] = {0x00, 0xFF, 0x10, 0x7F, 0x80, 0x01, 0xAB, 0xCD};
  const uint32_t crc = storeCrc32(payload, sizeof(payload));

  for (size_t i = 0; i < sizeof(payload); i++) {
    for (uint8_t bit = 0; bit < 8; bit++) {
      payload[i] = (uint8_t)(payload[i] ^ (1u << bit));
      if (storeCrc32(payload, sizeof(payload)) == crc) {
        printf("FAIL: a flipped bit at byte %u bit %u keeps the CRC\n",
               (unsigned)i, (unsigned)bit);
        failures++;
        return;
      }
      payload[i] = (uint8_t)(payload[i] ^ (1u << bit));
    }
  }

  expect(storeCrc32(payload, sizeof(payload) - 1) != crc,
         "a shorter payload has a different CRC");
}

// -------------------------------------------------------- corrupt store files

static void testStoreHeaderRejectsCorruptBuffers() {
  uint8_t buffer[kStoreHeaderSize];
  buildStoreHeader(buffer, 1, 4, 64);
  const IStoreHeader baseline = parseStoreHeader(buffer);

  // A flipped payload-size bit breaks the header CRC, magic stays valid.
  uint8_t corrupt[kStoreHeaderSize];
  memcpy(corrupt, buffer, sizeof(corrupt));
  corrupt[kStorePayloadSizeOffset] ^= 0x01;
  IStoreHeader header = parseStoreHeader(corrupt);
  expect(header.magicOk, "payload corruption keeps the magic valid");
  expect(!header.crcOk, "payload corruption is caught by the header CRC");
  expectU32(header.payloadSize, baseline.payloadSize ^ 0x01,
            "the corrupted payload size is what the parser reports");

  // A flipped format byte is caught the same way.
  memcpy(corrupt, buffer, sizeof(corrupt));
  corrupt[kStoreFormatOffset] ^= 0x02;
  header = parseStoreHeader(corrupt);
  expect(!header.crcOk, "format corruption is caught by the header CRC");

  // A damaged stored CRC fails without touching the magic.
  memcpy(corrupt, buffer, sizeof(corrupt));
  corrupt[kStoreHeaderCrcOffset] ^= 0xFF;
  header = parseStoreHeader(corrupt);
  expect(header.magicOk, "CRC corruption keeps the magic valid");
  expect(!header.crcOk, "CRC corruption is detected");

  // Wrong magic, correct CRC: the two checks are independent.
  memcpy(corrupt, buffer, sizeof(corrupt));
  corrupt[0] = 'X';
  writeLe32(corrupt + kStoreHeaderCrcOffset,
            storeCrc32(corrupt, kStoreHeaderCrcOffset));
  header = parseStoreHeader(corrupt);
  expect(!header.magicOk, "wrong magic is rejected");
  expect(header.crcOk, "a recomputed CRC can still pass with a wrong magic");

  // All-zero buffer: what a truncated or never-written file looks like once
  // padded to kStoreHeaderSize (ConfigStore::readHeader rejects a short read
  // before it ever calls the parser, so the format layer only sees full bytes).
  uint8_t zeros[kStoreHeaderSize];
  memset(zeros, 0, sizeof(zeros));
  header = parseStoreHeader(zeros);
  expect(!header.magicOk, "a zero-filled store header has no magic");
  expect(!header.crcOk, "a zero-filled store header has no valid CRC");
  expectU32(header.recordCount, 0, "a zero-filled store header has no records");
  expectU32(header.payloadSize, 0, "a zero-filled store header has no payload");

  // Truncated immediately after the covered CRC area: the CRC field reads as
  // zero, which never matches the CRC of the first 12 bytes.
  memcpy(corrupt, buffer, sizeof(corrupt));
  memset(corrupt + kStoreHeaderCrcOffset, 0, kStoreHeaderSize - kStoreHeaderCrcOffset);
  header = parseStoreHeader(corrupt);
  expect(header.magicOk && !header.crcOk,
         "a store file truncated before the CRC field is rejected");
}

int main() {
  testStoreHeaderExactBytes();
  testStoreHeaderClearsBuffer();
  testStoreHeaderBoundaries();
  testRecordHeaderRoundTrip();
  testRecordHeaderKeyLengths();
  testRecordHeaderClearsBuffer();
  testRecordHeaderParsesWithoutTerminator();
  testCrcReferenceVectors();
  testCrcIncrementalMatchesOneShot();
  testCrcDetectsCorruption();
  testStoreHeaderRejectsCorruptBuffers();

  if (failures == 0) {
    printf("All config format tests passed\n");
    return 0;
  }
  printf("%d config format test(s) failed\n", failures);
  return 1;
}
