#ifndef AUDIO_WAV_H
#define AUDIO_WAV_H

#include <stddef.h>
#include <stdint.h>

// Pure WAV PCM helpers without Arduino/FS dependencies so the same code runs
// on the device (streaming file parse) and in host unit tests.
//
// Supported PCM subset: audioFormat 1, 1 or 2 channels, 8 or 16 bits per
// sample, sample rate 8000..96000 Hz.

static const size_t kWavRiffHeaderSize = 12;
static const size_t kWavChunkHeaderSize = 8;
static const size_t kWavFmtMinSize = 16;
static const size_t kWavPcm16MonoHeaderSize = 44;

struct WavInfo {
  uint16_t audioFormat;
  uint16_t channels;
  uint32_t sampleRate;
  uint16_t bitsPerSample;
  uint32_t byteRate;
  uint16_t blockAlign;
  uint32_t dataOffset;
  uint32_t dataSize;
};

// Validates a 12-byte RIFF/WAVE header and returns its declared RIFF size.
bool wavParseRiffHeader(const uint8_t* data, size_t len, uint32_t& riffSize);

// Parses an 8-byte chunk header: 4-byte id (NUL-terminated in id[5]) and
// little-endian payload size.
bool wavParseChunkHeader(const uint8_t* data, size_t len, char id[5],
                         uint32_t& size);

// Parses and validates the first 16 bytes of a `fmt ` chunk payload.
bool wavParseFmt(const uint8_t* data, size_t len, WavInfo& info);

// Parses a complete in-memory WAV buffer, skipping unknown chunks.
bool wavParseBuffer(const uint8_t* data, size_t len, WavInfo& info);

// Padded size of a RIFF chunk payload (chunks are 2-byte aligned).
uint32_t wavChunkPaddedSize(uint32_t size);

// Builds a 44-byte PCM 16-bit mono WAV header for recording.
void wavBuildPcm16MonoHeader(uint8_t* out, uint32_t dataSize,
                             uint32_t sampleRate);

#endif
