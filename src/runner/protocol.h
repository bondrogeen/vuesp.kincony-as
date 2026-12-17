#pragma once

// Script runner protocol structs.
//
// Included by src/generated/protocol.modules.h inside the packed region of
// src/const/protocol.h, and directly by the runner sources that serialize
// them. The structs are laid out with 1-byte alignment there, so this file
// must never be included before src/const/protocol.h: an unpacked definition
// would give different sizeof/offsetof values. Keep this file free of
// includes of ../const/protocol.h: it is included from there (include cycle).

#include <stdint.h>

// vuesp-struct matches KEY_SCRIPTCMD to the struct name case-insensitively,
// so this type must stay "ScriptCmd" (not ScriptCommand).
struct ScriptCmd {
  uint8_t key;
  uint8_t action;
  uint8_t flags;
  uint16_t requestId;
  char name[16];
};

struct ScriptStatus {
  uint8_t key;
  uint8_t result;
  uint8_t state;
  uint8_t packError;
  uint16_t requestId;
  uint8_t error;
  uint16_t errorPc;
  char name[16];
};
