#ifndef VUESP_BYTECODE_JSON_H
#define VUESP_BYTECODE_JSON_H

#include <stddef.h>
#include <stdint.h>

#include "../../generated/scriptManifest.h"
#include "./BytecodeCapabilities.h"
#include "./BytecodePack.h"

namespace vuesp {
namespace bytecode {

// /api/vm/capabilities and /api/vm/list are formatted into caller-owned
// buffers. Both documents are small and bounded, so String concatenation only
// bought heap reallocations and fragmentation on ESP8266 (F9).
//
// Worst case for /api/vm/capabilities: 292 bytes of fixed text (3-5 digit
// limits), a function entry takes 55 bytes plus its name, an event entry 33
// bytes plus its name. The generated manifest keeps names short; the 72/48
// bytes per entry leave room for names up to 17/15 chars. Current manifest
// (14 functions, 9 events): 1328 of 1760 bytes, 1753 bytes if every number
// and name hits that bound.
static constexpr size_t kCapabilitiesJsonBytes =
    320 + (size_t)kScriptFunctionCount * 72 + (size_t)kScriptEventCount * 48;

// [{"name":"<16>","state":<3>},...]: the longest entry with its separator is
// 40 bytes, so the 16-entry limit would produce 601 bytes. Current device with
// the three factory scripts: 92 of 608 bytes.
static constexpr size_t kListJsonBytes =
    8 + (size_t)kPackMaxEntries * (kPackNameLen + 24);

// One script as listed by /api/vm/list; the name is already decoded to text.
struct ScriptListEntry {
  char name[kPackNameLen + 1];
  uint8_t state;
};

// Writes a NUL-terminated document into buf and returns its length, or 0 when
// the document does not fit. A partial document is never reported as valid: on
// overflow the buffer is left as an empty string. Both helpers are pure C++
// (no Arduino headers) so the exact bytes can be checked by host tests.
size_t formatCapabilities(char* buf, size_t cap, const Capabilities& caps,
                          uint8_t maxSavedScripts, uint8_t cacheSlots);
size_t formatScriptList(char* buf, size_t cap, const ScriptListEntry* entries,
                        uint8_t count);

}  // namespace bytecode
}  // namespace vuesp

#endif
