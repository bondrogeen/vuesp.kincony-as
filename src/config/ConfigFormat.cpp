#include "./ConfigFormat.h"

#include <string.h>

static const char CONFIG_MAGIC[4] = {'V', 'U', 'C', 'F'};

static void put16(uint8_t* out, uint16_t value) {
  out[0] = (uint8_t)(value & 0xFF);
  out[1] = (uint8_t)((value >> 8) & 0xFF);
}

static uint16_t get16(const uint8_t* in) {
  return (uint16_t)in[0] | ((uint16_t)in[1] << 8);
}

static void put32(uint8_t* out, uint32_t value) {
  out[0] = (uint8_t)(value & 0xFF);
  out[1] = (uint8_t)((value >> 8) & 0xFF);
  out[2] = (uint8_t)((value >> 16) & 0xFF);
  out[3] = (uint8_t)((value >> 24) & 0xFF);
}

static uint32_t get32(const uint8_t* in) {
  return (uint32_t)in[0] | ((uint32_t)in[1] << 8) | ((uint32_t)in[2] << 16) |
         ((uint32_t)in[3] << 24);
}

uint32_t storeCrc32Begin() {
  return 0xFFFFFFFFUL;
}

uint32_t storeCrc32Update(uint32_t crc, const uint8_t* data, size_t length) {
  while (length--) {
    crc ^= *data++;
    for (uint8_t bit = 0; bit < 8; bit++) {
      crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1UL)));
    }
  }
  return crc;
}

uint32_t storeCrc32End(uint32_t crc) {
  return ~crc;
}

uint32_t storeCrc32(const uint8_t* data, size_t length) {
  return storeCrc32End(storeCrc32Update(storeCrc32Begin(), data, length));
}

IStoreHeader parseStoreHeader(const uint8_t* buffer) {
  IStoreHeader header;
  header.format = buffer[kStoreFormatOffset];
  header.recordCount = get16(buffer + kStoreRecordCountOffset);
  header.payloadSize = get32(buffer + kStorePayloadSizeOffset);
  header.crc = get32(buffer + kStoreHeaderCrcOffset);
  header.magicOk = memcmp(buffer, CONFIG_MAGIC, sizeof(CONFIG_MAGIC)) == 0;
  header.crcOk = header.crc == storeCrc32(buffer, kStoreHeaderCrcOffset);
  return header;
}

IStoreRecordHeader parseRecordHeader(const uint8_t* buffer) {
  IStoreRecordHeader header;
  header.key = (const char*)buffer;
  header.version = get16(buffer + kStoreRecordVersionOffset);
  header.size = get16(buffer + kStoreRecordSizeOffset);
  header.crc = get32(buffer + kStoreRecordCrcOffset);
  return header;
}

void buildStoreHeader(uint8_t* buffer, uint8_t format, uint16_t recordCount,
                      uint32_t payloadSize) {
  memset(buffer, 0, kStoreHeaderSize);
  memcpy(buffer, CONFIG_MAGIC, sizeof(CONFIG_MAGIC));
  buffer[kStoreFormatOffset] = format;
  buffer[kStoreReservedOffset] = 0;
  put16(buffer + kStoreRecordCountOffset, recordCount);
  put32(buffer + kStorePayloadSizeOffset, payloadSize);
  put32(buffer + kStoreHeaderCrcOffset, storeCrc32(buffer, kStoreHeaderCrcOffset));
}

void buildRecordHeader(uint8_t* buffer, const char* key, uint16_t version,
                       uint16_t size, uint32_t crc) {
  memset(buffer, 0, kStoreRecordHeaderSize);
  strncpy((char*)buffer, key, kStoreRecordKeyLen - 1);
  put16(buffer + kStoreRecordVersionOffset, version);
  put16(buffer + kStoreRecordSizeOffset, size);
  put32(buffer + kStoreRecordCrcOffset, crc);
}
