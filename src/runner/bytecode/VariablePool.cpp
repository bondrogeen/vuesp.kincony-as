#include "./VariablePool.h"

#include <string.h>

namespace vuesp {
namespace bytecode {

namespace {

struct VarBlock {
  uint16_t size;
  uint16_t prev;
  uint8_t free;
  uint8_t pad[3];
};
static_assert(sizeof(VarBlock) == 8, "variable block header must stay 8 bytes");

}  // namespace

constexpr uint16_t VariablePool::kNone;

void VariablePool::reset() {
  VarBlock* block = reinterpret_cast<VarBlock*>(_bytes);
  block->size = VBC_VAR_POOL_BYTES;
  block->prev = kNone;
  block->free = 1;
  memset(block->pad, 0, sizeof(block->pad));
}

uint16_t VariablePool::alloc(uint16_t payload) {
  if (payload == 0) return kNone;
  const uint16_t aligned = (uint16_t)((payload + 7u) & ~7u);
  const uint32_t need = (uint32_t)sizeof(VarBlock) + aligned;

  uint16_t offset = 0;
  while ((uint32_t)offset + sizeof(VarBlock) <= VBC_VAR_POOL_BYTES) {
    VarBlock* block = reinterpret_cast<VarBlock*>(_bytes + offset);
    if (block->size < sizeof(VarBlock) ||
        (uint32_t)offset + block->size > VBC_VAR_POOL_BYTES) {
      break;
    }
    if (block->free && block->size >= need) {
      const uint16_t remaining = (uint16_t)(block->size - need);
      if (remaining >= sizeof(VarBlock) + 8u) {
        const uint16_t nextOffset = (uint16_t)(offset + need);
        VarBlock* next = reinterpret_cast<VarBlock*>(_bytes + nextOffset);
        next->size = remaining;
        next->prev = offset;
        next->free = 1;
        memset(next->pad, 0, sizeof(next->pad));
        block->size = (uint16_t)need;

        const uint16_t afterOffset = (uint16_t)(nextOffset + remaining);
        if (afterOffset < VBC_VAR_POOL_BYTES) {
          VarBlock* after = reinterpret_cast<VarBlock*>(_bytes + afterOffset);
          after->prev = nextOffset;
        }
      }
      block->free = 0;
      return (uint16_t)(offset + sizeof(VarBlock));
    }
    offset = (uint16_t)(offset + block->size);
  }
  return kNone;
}

void VariablePool::free(uint16_t payloadOffset) {
  if (payloadOffset == kNone ||
      payloadOffset < sizeof(VarBlock) ||
      payloadOffset >= VBC_VAR_POOL_BYTES) {
    return;
  }
  const uint16_t blockOffset = (uint16_t)(payloadOffset - sizeof(VarBlock));
  VarBlock* block = reinterpret_cast<VarBlock*>(_bytes + blockOffset);
  if (block->free) return;
  block->free = 1;

  const uint16_t nextOffset = (uint16_t)(blockOffset + block->size);
  if (nextOffset < VBC_VAR_POOL_BYTES) {
    VarBlock* next = reinterpret_cast<VarBlock*>(_bytes + nextOffset);
    if (next->free) {
      const uint16_t afterOffset = (uint16_t)(nextOffset + next->size);
      block->size = (uint16_t)(block->size + next->size);
      if (afterOffset < VBC_VAR_POOL_BYTES) {
        VarBlock* after = reinterpret_cast<VarBlock*>(_bytes + afterOffset);
        after->prev = blockOffset;
      }
    }
  }

  if (block->prev != kNone && block->prev < VBC_VAR_POOL_BYTES) {
    VarBlock* prev = reinterpret_cast<VarBlock*>(_bytes + block->prev);
    if (prev->free) {
      const uint16_t afterOffset = (uint16_t)(blockOffset + block->size);
      prev->size = (uint16_t)(prev->size + block->size);
      if (afterOffset < VBC_VAR_POOL_BYTES) {
        VarBlock* after = reinterpret_cast<VarBlock*>(_bytes + afterOffset);
        after->prev = block->prev;
      }
    }
  }
}

}  // namespace bytecode
}  // namespace vuesp
