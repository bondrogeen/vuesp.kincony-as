#ifndef CONFIG_FORMAT_H
#define CONFIG_FORMAT_H

#include <stddef.h>
#include <stdint.h>

// Store file layout, fixed by CONFIG_STORE_FORMAT_VERSION. The file is a
// binary contract: the numbers must not change, only the names.
//   header: magic[4] | format u8 | reserved u8 | records u16 | payload u32 | crc32 u32
//   record: key[12]  | version u16 | size u16    | crc32 u32
// All multi-byte fields are little-endian; both CRCs are CRC-32 (IEEE).
//
// This layer works on plain byte buffers only: no Arduino, filesystem or heap
// types, so the format can be exercised by host tests.
constexpr size_t kStoreHeaderSize = 16;
constexpr size_t kStoreFormatOffset = 4;
constexpr size_t kStoreReservedOffset = 5;
constexpr size_t kStoreRecordCountOffset = 6;
constexpr size_t kStorePayloadSizeOffset = 8;
constexpr size_t kStoreHeaderCrcOffset = 12;

constexpr size_t kStoreRecordHeaderSize = 20;
constexpr size_t kStoreRecordKeyLen = 12;
constexpr size_t kStoreRecordVersionOffset = 12;
constexpr size_t kStoreRecordSizeOffset = 14;
constexpr size_t kStoreRecordCrcOffset = 16;

// Decoded store header. `format` is the format byte, `crc` is the stored
// header CRC; magicOk/crcOk say whether the buffer passes those checks.
struct IStoreHeader {
  uint8_t format;
  uint16_t recordCount;
  uint32_t payloadSize;
  uint32_t crc;
  bool magicOk;
  bool crcOk;
};

// Decoded record header. `key` points into the parsed buffer and is exactly
// kStoreRecordKeyLen bytes, not necessarily NUL-terminated. `crc` is the
// stored CRC of the record payload.
struct IStoreRecordHeader {
  const char* key;
  uint16_t version;
  uint16_t size;
  uint32_t crc;
};

// Reads a kStoreHeaderSize-byte buffer.
IStoreHeader parseStoreHeader(const uint8_t* buffer);

// Reads a kStoreRecordHeaderSize-byte buffer.
IStoreRecordHeader parseRecordHeader(const uint8_t* buffer);

// Writes a complete kStoreHeaderSize buffer: magic, format, zero reserved,
// counts and the header CRC.
void buildStoreHeader(uint8_t* buffer, uint8_t format, uint16_t recordCount,
                      uint32_t payloadSize);

// Writes a complete kStoreRecordHeaderSize buffer with a zero-padded key and
// the caller-computed payload CRC.
void buildRecordHeader(uint8_t* buffer, const char* key, uint16_t version,
                       uint16_t size, uint32_t crc);

// CRC-32 (IEEE). The incremental form is for streamed payloads that never sit
// in one buffer; storeCrc32() is the one-shot form.
uint32_t storeCrc32Begin();
uint32_t storeCrc32Update(uint32_t crc, const uint8_t* data, size_t length);
uint32_t storeCrc32End(uint32_t crc);
uint32_t storeCrc32(const uint8_t* data, size_t length);

#endif
