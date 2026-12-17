#include "./ir_decode.h"

static bool inRange(uint32_t value, uint32_t min, uint32_t max) {
  return value >= min && value <= max;
}

bool necDecode(const uint32_t* durations, const uint8_t* levels, size_t count,
               NecFrame& out) {
  if (!durations || !levels) return false;
  if (count < 2 + 32 * 2) return false;

  if (levels[0] != 0 || levels[1] != 1) return false;
  if (!inRange(durations[0], 8000, 10000)) return false;
  if (!inRange(durations[1], 3800, 5200)) return false;

  uint32_t raw = 0;
  for (uint8_t bit = 0; bit < 32; bit++) {
    const size_t markIndex = 2 + (size_t)bit * 2;
    const size_t spaceIndex = markIndex + 1;
    if (levels[markIndex] != 0 || levels[spaceIndex] != 1) return false;
    if (!inRange(durations[markIndex], 350, 800)) return false;

    const uint32_t space = durations[spaceIndex];
    if (inRange(space, 350, 800)) {
      // bit 0: 562 us space, nothing to set
    } else if (inRange(space, 1300, 2000)) {
      raw |= (uint32_t)1 << bit;
    } else {
      return false;
    }
  }

  const uint8_t address = (uint8_t)(raw & 0xFF);
  const uint8_t addressInv = (uint8_t)((raw >> 8) & 0xFF);
  const uint8_t command = (uint8_t)((raw >> 16) & 0xFF);
  const uint8_t commandInv = (uint8_t)((raw >> 24) & 0xFF);
  if ((uint8_t)(address ^ addressInv) != 0xFF) return false;
  if ((uint8_t)(command ^ commandInv) != 0xFF) return false;

  out.raw = raw;
  out.address = address;
  out.command = command;
  return true;
}
