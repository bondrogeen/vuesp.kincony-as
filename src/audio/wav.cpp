#include "./wav.h"

#include <string.h>

namespace {

uint16_t readLe16(const uint8_t* p) {
  return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

uint32_t readLe32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

void writeLe16(uint8_t* p, uint16_t value) {
  p[0] = (uint8_t)(value & 0xFF);
  p[1] = (uint8_t)((value >> 8) & 0xFF);
}

void writeLe32(uint8_t* p, uint32_t value) {
  p[0] = (uint8_t)(value & 0xFF);
  p[1] = (uint8_t)((value >> 8) & 0xFF);
  p[2] = (uint8_t)((value >> 16) & 0xFF);
  p[3] = (uint8_t)((value >> 24) & 0xFF);
}

bool isSupportedSampleRate(uint32_t rate) {
  return rate >= 8000 && rate <= 96000;
}

}  // namespace

bool wavParseRiffHeader(const uint8_t* data, size_t len, uint32_t& riffSize) {
  if (!data || len < kWavRiffHeaderSize) return false;
  if (memcmp(data, "RIFF", 4) != 0 || memcmp(data + 8, "WAVE", 4) != 0) {
    return false;
  }
  riffSize = readLe32(data + 4);
  return true;
}

bool wavParseChunkHeader(const uint8_t* data, size_t len, char id[5],
                         uint32_t& size) {
  if (!data || !id || len < kWavChunkHeaderSize) return false;
  memcpy(id, data, 4);
  id[4] = '\0';
  size = readLe32(data + 4);
  return true;
}

bool wavParseFmt(const uint8_t* data, size_t len, WavInfo& info) {
  if (!data || len < kWavFmtMinSize) return false;

  WavInfo result = {};
  result.audioFormat = readLe16(data + 0);
  result.channels = readLe16(data + 2);
  result.sampleRate = readLe32(data + 4);
  result.byteRate = readLe32(data + 8);
  result.blockAlign = readLe16(data + 12);
  result.bitsPerSample = readLe16(data + 14);

  if (result.audioFormat != 1) return false;
  if (result.channels != 1 && result.channels != 2) return false;
  if (result.bitsPerSample != 8 && result.bitsPerSample != 16) return false;
  if (!isSupportedSampleRate(result.sampleRate)) return false;
  const uint16_t bytesPerSample = (uint16_t)(result.bitsPerSample / 8);
  if (result.blockAlign != (uint16_t)(result.channels * bytesPerSample)) {
    return false;
  }

  info = result;
  return true;
}

uint32_t wavChunkPaddedSize(uint32_t size) {
  return size + (size & 1u);
}

bool wavParseBuffer(const uint8_t* data, size_t len, WavInfo& info) {
  if (!data || len < kWavRiffHeaderSize) return false;

  uint32_t riffSize = 0;
  if (!wavParseRiffHeader(data, len, riffSize)) return false;
  (void)riffSize;

  WavInfo result = {};
  bool haveFmt = false;
  bool haveData = false;
  size_t pos = kWavRiffHeaderSize;

  while (pos + kWavChunkHeaderSize <= len) {
    char id[5];
    uint32_t chunkSize = 0;
    if (!wavParseChunkHeader(data + pos, len - pos, id, chunkSize)) {
      return false;
    }
    const size_t payload = pos + kWavChunkHeaderSize;
    if ((uint64_t)payload > 0xFFFFFFFFULL) return false;
    if ((uint64_t)payload + chunkSize > len) return false;

    if (strcmp(id, "fmt ") == 0) {
      if (chunkSize < kWavFmtMinSize) return false;
      WavInfo fmt = {};
      if (!wavParseFmt(data + payload, chunkSize, fmt)) return false;
      result = fmt;
      haveFmt = true;
    } else if (strcmp(id, "data") == 0) {
      if (!haveFmt) return false;
      result.dataOffset = (uint32_t)payload;
      result.dataSize = chunkSize;
      haveData = true;
      break;
    }

    const uint64_t next =
        (uint64_t)payload + wavChunkPaddedSize(chunkSize);
    if (next > len) return false;
    pos = (size_t)next;
  }

  if (!haveFmt || !haveData) return false;
  info = result;
  return true;
}

void wavBuildPcm16MonoHeader(uint8_t* out, uint32_t dataSize,
                             uint32_t sampleRate) {
  if (!out) return;
  const uint16_t channels = 1;
  const uint16_t bitsPerSample = 16;
  const uint16_t blockAlign = 2;
  const uint32_t byteRate = sampleRate * blockAlign;

  memcpy(out + 0, "RIFF", 4);
  writeLe32(out + 4, 36u + dataSize);
  memcpy(out + 8, "WAVE", 4);
  memcpy(out + 12, "fmt ", 4);
  writeLe32(out + 16, 16);
  writeLe16(out + 20, 1);
  writeLe16(out + 22, channels);
  writeLe32(out + 24, sampleRate);
  writeLe32(out + 28, byteRate);
  writeLe16(out + 32, blockAlign);
  writeLe16(out + 34, bitsPerSample);
  memcpy(out + 36, "data", 4);
  writeLe32(out + 40, dataSize);
}
