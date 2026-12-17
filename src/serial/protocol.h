#pragma once

// Serial console protocol struct.
//
// Included by src/generated/protocol.modules.h inside the packed region of
// src/const/protocol.h, and directly by src/serial/serial.h so the module
// sources see the struct with the shared packed layout. Keep this file free
// of includes of ../const/protocol.h: it is included from there (include
// cycle).

#include <stdint.h>

struct SerialPort {
  uint8_t key;
  uint8_t command;
  uint8_t status;
  uint8_t enabled;
  uint32_t baud;
  uint8_t dataBits;
  uint8_t parity;
  uint8_t stopBits;
  uint8_t flags;
  uint32_t rxCount;
  uint32_t txCount;
  uint16_t rxLen;
  uint16_t txLen;
  uint8_t rx[128];
  uint8_t tx[128];
};
