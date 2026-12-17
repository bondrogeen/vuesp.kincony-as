#include "./ir.h"

#include <Arduino.h>

#include "./ir_decode.h"
#include "../const/features.h"
#include "../device/device.h"
#include "../utils/log.h"
#if VUESP_SCRIPT
#include "../runner/bytecode/BytecodeService.h"
#endif

static const uint8_t kIrPin = 1;
static const uint16_t kRingSize = 128;
static const uint16_t kRingMask = kRingSize - 1;
static const uint32_t kFrameGapUs = 15000;

static volatile uint8_t ringLevels[kRingSize];
static volatile uint32_t ringDurations[kRingSize];
static volatile uint16_t ringHead = 0;
static volatile uint16_t ringTail = 0;
static volatile bool ringOverflow = false;

static volatile uint32_t lastEdgeUs = 0;
static volatile uint8_t lastEdgeLevel = 1;
static volatile bool hasLastEdge = false;

static uint32_t lastCode = 0;
static uint32_t frameCount = 0;

static void IRAM_ATTR irIsr() {
  const uint32_t nowUs = micros();
  const uint8_t level = (uint8_t)digitalRead(kIrPin);

  if (!hasLastEdge) {
    hasLastEdge = true;
    lastEdgeUs = nowUs;
    lastEdgeLevel = level;
    return;
  }

  const uint32_t duration = nowUs - lastEdgeUs;
  const uint8_t previous = lastEdgeLevel;
  lastEdgeUs = nowUs;
  lastEdgeLevel = level;

  // Long idle gap: drop the previous high idle segment and start from this edge.
  if (duration > kFrameGapUs) return;
  if (ringOverflow) return;

  const uint16_t next = (uint16_t)((ringHead + 1) & kRingMask);
  if (next == ringTail) {
    ringOverflow = true;
    return;
  }
  ringLevels[ringHead] = previous;
  ringDurations[ringHead] = duration;
  ringHead = next;
}

#if VUESP_SCRIPT
static bool irCodeHandler(uint8_t, const Value*, Value& result, void*) {
  result.type = VAL_UINT;
  result.uintVal = irLastCode();
  return true;
}
#endif

void irSetup() {
  lastCode = 0;
  frameCount = 0;
  device.irCode = 0;
  device.irCount = 0;

  ringHead = 0;
  ringTail = 0;
  ringOverflow = false;
  hasLastEdge = false;

  pinMode(kIrPin, INPUT);
  attachInterrupt(digitalPinToInterrupt(kIrPin), irIsr, CHANGE);

#if VUESP_SCRIPT
  bytecodeService.vm().registerFunction(5, irCodeHandler);
#endif
}

void loopIr(uint32_t now) {
  (void)now;
  if (ringHead == ringTail) return;
  if ((uint32_t)(micros() - lastEdgeUs) <= kFrameGapUs) return;

  uint8_t levels[kRingSize];
  uint32_t durations[kRingSize];
  uint16_t count = 0;
  bool hadOverflow = false;

  noInterrupts();
  const uint16_t head = ringHead;
  const uint16_t tail = ringTail;
  if (head == tail) {
    interrupts();
    return;
  }
  count = (uint16_t)((head - tail) & kRingMask);
  for (uint16_t i = 0; i < count; i++) {
    const uint16_t index = (uint16_t)((tail + i) & kRingMask);
    levels[i] = ringLevels[index];
    durations[i] = ringDurations[index];
  }
  ringTail = head;
  hadOverflow = ringOverflow;
  ringOverflow = false;
  interrupts();

  if (hadOverflow) return;

  NecFrame frame = {};
  if (!necDecode(durations, levels, count, frame)) return;

  lastCode = frame.raw;
  frameCount++;
  device.irCode = frame.raw;
  device.irCount = frameCount;
#if VUESP_SCRIPT
  // VM event parameters are signed int32_t; the raw 32-bit pattern is passed
  // bit-for-bit. Scripts that need the unsigned value can mask it.
  bytecodeService.vm().emitEvent("ir", 1, (int32_t)frame.raw);
#endif
}

uint32_t irLastCode() {
  return lastCode;
}

uint32_t irCount() {
  return frameCount;
}
