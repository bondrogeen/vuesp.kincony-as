#ifndef IR_DECODE_H
#define IR_DECODE_H

#include <stddef.h>
#include <stdint.h>

// Decoded standard NEC frame. raw stores the 32-bit frame LSB-first:
// byte 0 = address, byte 1 = ~address, byte 2 = command, byte 3 = ~command.
struct NecFrame {
  uint32_t raw;
  uint8_t address;
  uint8_t command;
};

// Pure NEC decoder for tests and firmware. `durations` and `levels` describe
// consecutive signal segments (level 0 = mark, level 1 = space):
// 9 ms leader mark, 4.5 ms space, then 32 bits (562 us mark + 562/1687 us
// space). Trailing stop-bit entries are ignored.
bool necDecode(const uint32_t* durations, const uint8_t* levels, size_t count,
               NecFrame& out);

#endif
