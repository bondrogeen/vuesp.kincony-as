#include "./BytecodeJson.h"

#include <stdarg.h>
#include <stdio.h>

namespace vuesp {
namespace bytecode {

namespace {

const char* valueKindName(uint8_t kind) {
  switch (kind) {
    case VALUE_INT:
      return "int";
    case VALUE_UINT:
      return "uint";
    case VALUE_FLOAT:
      return "float";
    case VALUE_STRING:
      return "string";
    case VALUE_ARRAY:
      return "array";
    case VALUE_ANY:
      return "any";
    default:
      return "none";
  }
}

// Appends fragments to a fixed buffer. Once a fragment does not fit, the writer
// latches failure and clears the output: callers get either the complete
// document or nothing, never truncated JSON.
class JsonWriter {
 public:
  JsonWriter(char* buf, size_t cap) : _buf(buf), _cap(cap), _len(0), _ok(cap > 0) {
    if (_cap > 0) _buf[0] = '\0';
  }

  void add(const char* fmt, ...) {
    if (!_ok) return;
    const size_t room = _cap - _len;
    va_list args;
    va_start(args, fmt);
    const int written = vsnprintf(_buf + _len, room, fmt, args);
    va_end(args);
    if (written < 0 || (size_t)written >= room) {
      _buf[0] = '\0';
      _ok = false;
      return;
    }
    _len += (size_t)written;
  }

  bool ok() const { return _ok; }
  size_t size() const { return _len; }

 private:
  char* _buf;
  size_t _cap;
  size_t _len;
  bool _ok;
};

}  // namespace

size_t formatCapabilities(char* buf, size_t cap, const Capabilities& caps,
                          uint8_t maxSavedScripts, uint8_t cacheSlots) {
  if (!buf) return 0;
  JsonWriter w(buf, cap);
  w.add(
      "{\"vm\":%u,\"maxScripts\":%u,\"cacheSlots\":%u,\"maxCodeBytes\":%u,"
      "\"maxStack\":%u,\"vars\":{\"u\":%u,\"i\":%u,\"f\":%u,\"s\":%u,"
      "\"a\":%u,\"p\":%u,\"e\":%u,\"c\":%u},\"maxStringLen\":%u,"
      "\"maxArrayLen\":%u,\"functions\":[",
      (unsigned)caps.vmVersion, (unsigned)maxSavedScripts, (unsigned)cacheSlots,
      (unsigned)caps.maxCodeBytes, (unsigned)caps.maxStack,
      (unsigned)caps.vars[0], (unsigned)caps.vars[1], (unsigned)caps.vars[2],
      (unsigned)caps.vars[3], (unsigned)caps.vars[4], (unsigned)caps.vars[5],
      (unsigned)caps.vars[6], (unsigned)caps.vars[7],
      (unsigned)caps.maxStringLen, (unsigned)caps.maxArrayLen);
  for (uint8_t i = 0; i < caps.functionCount; i++) {
    const FunctionSpec& fn = caps.functions[i];
    if (i) w.add(",");
    w.add("{\"id\":%u,\"name\":\"%s\",\"min\":%u,\"max\":%u,\"ret\":\"%s\"}",
          (unsigned)fn.id, fn.name, (unsigned)fn.minArgs, (unsigned)fn.maxArgs,
          valueKindName(fn.ret));
  }
  w.add("],\"events\":[");
  for (uint8_t i = 0; i < caps.eventCount; i++) {
    const EventSpec& event = caps.events[i];
    if (i) w.add(",");
    w.add("{\"id\":%u,\"name\":\"%s\",\"params\":%u}", (unsigned)event.id,
          event.name, (unsigned)event.params);
  }
  w.add(
      "],\"limits\":{\"instrPerTick\":%u,\"usPerTick\":%u,"
      "\"updateBudgetUs\":%u}}",
      (unsigned)caps.instrPerTick, (unsigned)caps.usPerTick,
      (unsigned)caps.updateBudgetUs);
  return w.ok() ? w.size() : 0;
}

size_t formatScriptList(char* buf, size_t cap, const ScriptListEntry* entries,
                        uint8_t count) {
  if (!buf) return 0;
  if (!entries) count = 0;
  JsonWriter w(buf, cap);
  w.add("[");
  for (uint8_t i = 0; i < count; i++) {
    if (i) w.add(",");
    w.add("{\"name\":\"%s\",\"state\":%u}", entries[i].name,
          (unsigned)entries[i].state);
  }
  w.add("]");
  return w.ok() ? w.size() : 0;
}

}  // namespace bytecode
}  // namespace vuesp
