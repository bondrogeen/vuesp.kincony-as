#ifndef AUDIO_PCM_H
#define AUDIO_PCM_H

#include <stddef.h>
#include <stdint.h>

// Converts interleaved PCM frames to mono signed 16-bit samples.
// Supported input: 8-bit unsigned or 16-bit signed little-endian, 1 or 2
// channels. Stereo frames are averaged as (left + right) / 2, 8-bit samples
// are expanded as ((u - 128) << 8). Trailing incomplete frames are ignored.
// Returns the number of mono samples written (one per frame), bounded by
// outputCapacity.
size_t pcmToMonoS16(const uint8_t* input, size_t inputBytes, uint8_t channels,
                    uint8_t bitsPerSample, int16_t* output,
                    size_t outputCapacity);

// Multiplies a signed 16-bit sample by gain with saturation to int16.
// Gain is clamped to 1..64 (0 is treated as 1).
int16_t pcmApplyGain(int16_t sample, uint8_t gain);

// Scales a signed 16-bit sample by percent (0..100, clamped).
// 0 returns 0, 100 returns the original sample.
int16_t pcmApplyVolume(int16_t sample, uint8_t percent);

#endif
