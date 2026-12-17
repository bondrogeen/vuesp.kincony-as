#include "./audio_ring.h"

#include <string.h>

void audioRingInit(AudioRing* ring, uint8_t* buffer, size_t capacity) {
  if (!ring) return;
  ring->data = buffer;
  ring->capacity = buffer ? capacity : 0;
  ring->head = 0;
  ring->tail = 0;
  ring->used = 0;
}

void audioRingReset(AudioRing* ring) {
  if (!ring) return;
  ring->head = 0;
  ring->tail = 0;
  ring->used = 0;
}

size_t audioRingAvailable(const AudioRing* ring) {
  return ring ? ring->used : 0;
}

size_t audioRingFree(const AudioRing* ring) {
  if (!ring || !ring->data || ring->capacity == 0) return 0;
  if (ring->used >= ring->capacity) return 0;
  return ring->capacity - ring->used;
}

size_t audioRingWrite(AudioRing* ring, const uint8_t* src, size_t len) {
  if (!ring || !ring->data || !src || len == 0 || ring->capacity == 0) {
    return 0;
  }
  const size_t freeBytes = ring->capacity - ring->used;
  if (freeBytes == 0) return 0;
  if (len > freeBytes) len = freeBytes;

  const size_t first = ring->capacity - ring->head;
  const size_t chunk = first < len ? first : len;
  memcpy(ring->data + ring->head, src, chunk);
  const size_t rest = len - chunk;
  if (rest > 0) memcpy(ring->data, src + chunk, rest);

  ring->head += len;
  if (ring->head >= ring->capacity) ring->head -= ring->capacity;
  ring->used += len;
  return len;
}

size_t audioRingRead(AudioRing* ring, uint8_t* dst, size_t len) {
  if (!ring || !ring->data || !dst || len == 0 || ring->capacity == 0) {
    return 0;
  }
  if (len > ring->used) len = ring->used;
  if (len == 0) return 0;

  const size_t first = ring->capacity - ring->tail;
  const size_t chunk = first < len ? first : len;
  memcpy(dst, ring->data + ring->tail, chunk);
  const size_t rest = len - chunk;
  if (rest > 0) memcpy(dst + chunk, ring->data, rest);

  ring->tail += len;
  if (ring->tail >= ring->capacity) ring->tail -= ring->capacity;
  ring->used -= len;
  return len;
}
