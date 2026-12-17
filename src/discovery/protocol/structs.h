#pragma once

// Discovery protocol struct.
//
// Included by src/generated/protocol.modules.h inside the packed region of
// src/const/protocol.h, and directly by src/discovery/discovery.h so the
// module sources see the struct with the shared packed layout. Keep this file
// free of includes of ../../const/protocol.h: it is included from there
// (include cycle).

#include <stdint.h>

struct Discovery {
  uint8_t key;
  uint8_t command;
  uint8_t status;
  uint8_t empty;
  uint32_t id;
  uint32_t ip;
  uint32_t lastSeen;
};
