#ifndef AUDIO_RING_H
#define AUDIO_RING_H

#include <stddef.h>
#include <stdint.h>

// Pure single-producer/single-consumer byte ring over caller-owned storage.
// No dynamic allocations and no Arduino/FS dependencies so it can be built and
// tested on the host as well as used from the device audio task.
//
// Invariants: tail/head are always in [0, capacity), used <= capacity.
// head is the next write position, tail is the next read position.
struct AudioRing {
  uint8_t* data;
  size_t capacity;
  size_t head;
  size_t tail;
  size_t used;
};

void audioRingInit(AudioRing* ring, uint8_t* buffer, size_t capacity);
void audioRingReset(AudioRing* ring);
size_t audioRingAvailable(const AudioRing* ring);
size_t audioRingFree(const AudioRing* ring);
// Writes as much as fits and returns the number of bytes written.
size_t audioRingWrite(AudioRing* ring, const uint8_t* src, size_t len);
// Reads as much as available and returns the number of bytes read.
size_t audioRingRead(AudioRing* ring, uint8_t* dst, size_t len);

#endif
