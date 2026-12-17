#include "./pcm.h"

namespace {

int32_t readS16(const uint8_t* p) {
  const uint16_t raw = (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
  return raw < 0x8000u ? (int32_t)raw : (int32_t)raw - 0x10000;
}

int32_t readU8AsS16(const uint8_t* p) {
  return ((int32_t)(*p) - 128) * 256;
}

}  // namespace

size_t pcmToMonoS16(const uint8_t* input, size_t inputBytes, uint8_t channels,
                    uint8_t bitsPerSample, int16_t* output,
                    size_t outputCapacity) {
  if (!input || !output || outputCapacity == 0) return 0;
  if (channels != 1 && channels != 2) return 0;
  if (bitsPerSample != 8 && bitsPerSample != 16) return 0;

  const size_t bytesPerSample = (size_t)(bitsPerSample / 8);
  const size_t frameBytes = (size_t)channels * bytesPerSample;
  if (inputBytes < frameBytes) return 0;

  size_t frames = inputBytes / frameBytes;
  if (frames > outputCapacity) frames = outputCapacity;

  for (size_t i = 0; i < frames; i++) {
    const uint8_t* frame = input + i * frameBytes;
    int32_t left;
    int32_t right;
    if (bitsPerSample == 16) {
      left = readS16(frame);
      right = channels == 2 ? readS16(frame + 2) : left;
    } else {
      left = readU8AsS16(frame);
      right = channels == 2 ? readU8AsS16(frame + 1) : left;
    }
    output[i] = (int16_t)(channels == 2 ? (left + right) / 2 : left);
  }
  return frames;
}

int16_t pcmApplyGain(int16_t sample, uint8_t gain) {
  if (gain < 1) gain = 1;
  if (gain > 64) gain = 64;
  int32_t value = (int32_t)sample * (int32_t)gain;
  if (value > 32767) value = 32767;
  if (value < -32768) value = -32768;
  return (int16_t)value;
}

int16_t pcmApplyVolume(int16_t sample, uint8_t percent) {
  if (percent > 100) percent = 100;
  if (percent == 100) return sample;
  if (percent == 0) return 0;
  const int32_t product = (int32_t)sample * (int32_t)percent;
  const int32_t rounded = product >= 0 ? product + 50 : product - 50;
  int32_t value = rounded / 100;
  if (value > 32767) value = 32767;
  if (value < -32768) value = -32768;
  return (int16_t)value;
}
