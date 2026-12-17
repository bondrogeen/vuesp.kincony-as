#ifndef VUESP_BYTECODE_OPMATH_H
#define VUESP_BYTECODE_OPMATH_H

#include "../runnerTypes.h"

namespace vuesp {
namespace bytecode {

namespace opmath {

// Lexicographic byte comparison used by the string comparison opcodes.
int compareStringsFull(const Value& left, const Value& right);

}  // namespace opmath

}  // namespace bytecode
}  // namespace vuesp

#endif
