#include "./OpMath.h"

#include <math.h>
#include <string.h>

#include "./BytecodeVM.h"

namespace vuesp {
namespace bytecode {

namespace opmath {

int compareStringsFull(const Value& left, const Value& right) {
  const uint16_t leftLen = left.stringVal.len;
  const uint16_t rightLen = right.stringVal.len;
  const uint16_t minLen = leftLen < rightLen ? leftLen : rightLen;
  const int cmp = memcmp(left.stringVal.data, right.stringVal.data, minLen);
  if (cmp != 0) return cmp;
  if (leftLen == rightLen) return 0;
  return leftLen < rightLen ? -1 : 1;
}

}  // namespace opmath

bool BytecodeVM::binaryOp(Context& ctx, Opcode op) {
  Value right;
  Value left;
  if (!popValue(ctx, right) || !popValue(ctx, left)) return false;
  const uint8_t scriptId = _scripts[ctx.scriptIndex].id;

  if (op == Opcode::AND) {
    return pushValue(ctx, makeInt(valueToBool(left) && valueToBool(right) ? 1 : 0));
  }
  if (op == Opcode::OR) {
    return pushValue(ctx, makeInt(valueToBool(left) || valueToBool(right) ? 1 : 0));
  }

  if (op == Opcode::ADD && (left.type == VAL_STRING || right.type == VAL_STRING)) {
    const char* leftData = nullptr;
    const char* rightData = nullptr;
    uint16_t leftLen = 0;
    uint16_t rightLen = 0;
    if (!valueToString(left, leftData, leftLen) || !valueToString(right, rightData, rightLen)) {
      setError(VmError::RUNTIME, scriptId, ctx.pc);
      return false;
    }
    char* buffer = allocScratch((uint16_t)(leftLen + rightLen + 1));
    if (!buffer) {
      setError(VmError::RUNTIME, scriptId, ctx.pc);
      return false;
    }
    memcpy(buffer, leftData, leftLen);
    memcpy(buffer + leftLen, rightData, rightLen);
    buffer[leftLen + rightLen] = '\0';
    return pushValue(ctx, makeString(buffer, (uint16_t)(leftLen + rightLen)));
  }

  const bool comparison =
      op == Opcode::EQ || op == Opcode::NE || op == Opcode::LT || op == Opcode::LE ||
      op == Opcode::GT || op == Opcode::GE;
  if (comparison && (left.type == VAL_STRING || right.type == VAL_STRING)) {
    const char* leftData = nullptr;
    const char* rightData = nullptr;
    uint16_t leftLen = 0;
    uint16_t rightLen = 0;
    if (!valueToString(left, leftData, leftLen) || !valueToString(right, rightData, rightLen)) {
      setError(VmError::RUNTIME, scriptId, ctx.pc);
      return false;
    }
    const Value leftString = makeString(leftData, leftLen);
    const Value rightString = makeString(rightData, rightLen);
    const int cmp = opmath::compareStringsFull(leftString, rightString);
    bool result = false;
    if (op == Opcode::EQ) result = cmp == 0;
    else if (op == Opcode::NE) result = cmp != 0;
    else if (op == Opcode::LT) result = cmp < 0;
    else if (op == Opcode::LE) result = cmp <= 0;
    else if (op == Opcode::GT) result = cmp > 0;
    else result = cmp >= 0;
    return pushValue(ctx, makeInt(result ? 1 : 0));
  }

  if (left.type == VAL_FLOAT || right.type == VAL_FLOAT) {
    const float l = valueToFloat(left);
    const float r = valueToFloat(right);
    switch (op) {
      case Opcode::ADD:
        return pushValue(ctx, makeFloat(l + r));
      case Opcode::SUB:
        return pushValue(ctx, makeFloat(l - r));
      case Opcode::MUL:
        return pushValue(ctx, makeFloat(l * r));
      case Opcode::DIV:
        if (r == 0.0f) {
          setError(VmError::RUNTIME, scriptId, ctx.pc);
          return false;
        }
        return pushValue(ctx, makeFloat(l / r));
      case Opcode::MOD:
        if (r == 0.0f) {
          setError(VmError::RUNTIME, scriptId, ctx.pc);
          return false;
        }
        return pushValue(ctx, makeFloat(fmodf(l, r)));
      case Opcode::EQ:
        return pushValue(ctx, makeInt(l == r ? 1 : 0));
      case Opcode::NE:
        return pushValue(ctx, makeInt(l != r ? 1 : 0));
      case Opcode::LT:
        return pushValue(ctx, makeInt(l < r ? 1 : 0));
      case Opcode::LE:
        return pushValue(ctx, makeInt(l <= r ? 1 : 0));
      case Opcode::GT:
        return pushValue(ctx, makeInt(l > r ? 1 : 0));
      case Opcode::GE:
        return pushValue(ctx, makeInt(l >= r ? 1 : 0));
      default:
        break;
    }
  }

  const bool useUint = left.type == VAL_UINT && right.type == VAL_UINT;
  if (useUint) {
    const uint32_t l = left.uintVal;
    const uint32_t r = right.uintVal;
    switch (op) {
      case Opcode::ADD:
        return pushValue(ctx, makeUint(l + r));
      case Opcode::SUB:
        return pushValue(ctx, makeUint(l - r));
      case Opcode::MUL:
        return pushValue(ctx, makeUint(l * r));
      case Opcode::DIV:
        if (r == 0) {
          setError(VmError::RUNTIME, scriptId, ctx.pc);
          return false;
        }
        return pushValue(ctx, makeUint(l / r));
      case Opcode::MOD:
        if (r == 0) {
          setError(VmError::RUNTIME, scriptId, ctx.pc);
          return false;
        }
        return pushValue(ctx, makeUint(l % r));
      case Opcode::BIT_AND:
        return pushValue(ctx, makeUint(l & r));
      case Opcode::BIT_OR:
        return pushValue(ctx, makeUint(l | r));
      case Opcode::BIT_XOR:
        return pushValue(ctx, makeUint(l ^ r));
      case Opcode::SHL:
        return pushValue(ctx, makeUint(l << (r & 31u)));
      case Opcode::SHR:
        return pushValue(ctx, makeUint(l >> (r & 31u)));
      case Opcode::EQ:
        return pushValue(ctx, makeInt(l == r ? 1 : 0));
      case Opcode::NE:
        return pushValue(ctx, makeInt(l != r ? 1 : 0));
      case Opcode::LT:
        return pushValue(ctx, makeInt(l < r ? 1 : 0));
      case Opcode::LE:
        return pushValue(ctx, makeInt(l <= r ? 1 : 0));
      case Opcode::GT:
        return pushValue(ctx, makeInt(l > r ? 1 : 0));
      case Opcode::GE:
        return pushValue(ctx, makeInt(l >= r ? 1 : 0));
      default:
        setError(VmError::TYPE, scriptId, ctx.pc);
        return false;
    }
  } else {
    const int32_t l = valueToInt(left);
    const int32_t r = valueToInt(right);
    switch (op) {
      case Opcode::ADD:
        return pushValue(ctx, makeInt(l + r));
      case Opcode::SUB:
        return pushValue(ctx, makeInt(l - r));
      case Opcode::MUL:
        return pushValue(ctx, makeInt(l * r));
      case Opcode::DIV:
        if (r == 0) {
          setError(VmError::RUNTIME, scriptId, ctx.pc);
          return false;
        }
        return pushValue(ctx, makeInt(l / r));
      case Opcode::MOD:
        if (r == 0) {
          setError(VmError::RUNTIME, scriptId, ctx.pc);
          return false;
        }
        return pushValue(ctx, makeInt(l % r));
      case Opcode::BIT_AND:
        return pushValue(ctx, makeInt(l & r));
      case Opcode::BIT_OR:
        return pushValue(ctx, makeInt(l | r));
      case Opcode::BIT_XOR:
        return pushValue(ctx, makeInt(l ^ r));
      case Opcode::SHL:
        return pushValue(ctx, makeInt(l << (r & 31)));
      case Opcode::SHR:
        return pushValue(ctx, makeInt(l >> (r & 31)));
      case Opcode::EQ:
        return pushValue(ctx, makeInt(l == r ? 1 : 0));
      case Opcode::NE:
        return pushValue(ctx, makeInt(l != r ? 1 : 0));
      case Opcode::LT:
        return pushValue(ctx, makeInt(l < r ? 1 : 0));
      case Opcode::LE:
        return pushValue(ctx, makeInt(l <= r ? 1 : 0));
      case Opcode::GT:
        return pushValue(ctx, makeInt(l > r ? 1 : 0));
      case Opcode::GE:
        return pushValue(ctx, makeInt(l >= r ? 1 : 0));
      default:
        setError(VmError::TYPE, scriptId, ctx.pc);
        return false;
    }
  }
}

bool BytecodeVM::unaryOp(Context& ctx, Opcode op) {
  Value value;
  if (!popValue(ctx, value)) return false;
  const uint8_t scriptId = _scripts[ctx.scriptIndex].id;
  switch (op) {
    case Opcode::NEG:
      if (value.type == VAL_FLOAT) return pushValue(ctx, makeFloat(-value.floatVal));
      return pushValue(ctx, makeInt(-valueToInt(value)));
    case Opcode::NOT:
      return pushValue(ctx, makeInt(valueToBool(value) ? 0 : 1));
    case Opcode::BIT_NOT:
      if (value.type == VAL_UINT) return pushValue(ctx, makeUint(~value.uintVal));
      return pushValue(ctx, makeInt(~valueToInt(value)));
    default:
      setError(VmError::TYPE, scriptId, ctx.pc);
      return false;
  }
}

}  // namespace bytecode
}  // namespace vuesp
