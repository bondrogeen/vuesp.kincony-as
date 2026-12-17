#ifndef VUESP_BYTECODE_VARIABLE_POOL_H
#define VUESP_BYTECODE_VARIABLE_POOL_H

#include <stdint.h>

#include "../../generated/vuespConfig.h"

namespace vuesp {
namespace bytecode {

// First-fit allocator for the contiguous variable pool. Payload offsets
// returned by alloc() stay valid until free(), so the VM can hand out direct
// pointers into data().
class VariablePool {
 public:
  static constexpr uint16_t kNone = 0xFFFF;

  void reset();
  uint16_t alloc(uint16_t payload);
  void free(uint16_t payloadOffset);

  uint8_t* data() { return _bytes; }
  const uint8_t* data() const { return _bytes; }

 private:
  alignas(8) uint8_t _bytes[VBC_VAR_POOL_BYTES];
};

}  // namespace bytecode
}  // namespace vuesp

#endif
