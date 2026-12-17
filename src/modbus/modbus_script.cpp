#include "./modbus_script.h"

#if VUESP_SCRIPT

#include <string.h>

#include "./map.h"
#include "./modbus.h"
#include "./modbus_bank.h"
#include "./modbus_codec.h"
#include "./modbus_master.h"

static uint16_t bankScratch[MODBUS_ENCODE_MAX_REGS];
static uint8_t bankScratchBytes[MODBUS_ENCODE_MAX_REGS * 2];
static char bankScratchText[MODBUS_ENCODE_MAX_REGS * 2 + 1];

static bool mbParamNumber(const Value& value, double& out) {
  switch (value.type) {
    case VAL_INT:
      out = (double)value.intVal;
      return true;
    case VAL_UINT:
      out = (double)value.uintVal;
      return true;
    case VAL_FLOAT:
      out = (double)value.floatVal;
      return true;
    default:
      return false;
  }
}

static bool mbParamIndex(const Value& value, uint16_t& out) {
  double number = 0;
  if (!mbParamNumber(value, number) || number < 0 || number > 65535) return false;
  out = (uint16_t)number;
  return true;
}

static uint8_t mbCodeRegisters(uint8_t code) {
  switch (code) {
    case MODBUS_CODE_U16:
    case MODBUS_CODE_S16:
    case MODBUS_CODE_BOOL:
      return 1;
    case MODBUS_CODE_U32:
    case MODBUS_CODE_S32:
    case MODBUS_CODE_F32:
      return 2;
    default:
      return 0;
  }
}

static uint8_t mbCodeType(uint8_t code) {
  switch (code) {
    case MODBUS_CODE_U16:
      return MODBUS_TYPE_U16;
    case MODBUS_CODE_S16:
      return MODBUS_TYPE_S16;
    case MODBUS_CODE_U32:
      return MODBUS_TYPE_U32;
    case MODBUS_CODE_S32:
      return MODBUS_TYPE_S32;
    case MODBUS_CODE_F32:
      return MODBUS_TYPE_FLOAT32;
    case MODBUS_CODE_BOOL:
      return MODBUS_TYPE_BOOL;
    case MODBUS_CODE_STR:
      return MODBUS_TYPE_STRING;
    default:
      return MODBUS_TYPE_U16;
  }
}

static void mbRegistersToBytes(const uint16_t* regs, uint8_t count) {
  for (uint8_t i = 0; i < count; i++) {
    bankScratchBytes[i * 2] = (uint8_t)(regs[i] >> 8);
    bankScratchBytes[i * 2 + 1] = (uint8_t)(regs[i] & 0xFF);
  }
}

static void mbBytesToRegisters(const uint8_t* bytes, uint8_t count, uint16_t* regs) {
  for (uint8_t i = 0; i < count; i++) {
    regs[i] = (uint16_t)(((uint16_t)bytes[i * 2] << 8) | bytes[i * 2 + 1]);
  }
}

bool mbReadHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  if (paramCount < 2 || paramCount > 3) return false;

  uint16_t address = 0;
  uint16_t count = 0;
  if (!mbParamIndex(params[0], address)) return false;
  double typeNumber = 0;
  if (!mbParamNumber(params[1], typeNumber) || typeNumber < 0 || typeNumber > 7) return false;
  const uint8_t code = (uint8_t)typeNumber;

  if (address < MODBUS_BANK_START) {
    uint16_t value = 0;
    if (!readSystemRegister(address, value)) return false;
    result.type = VAL_UINT;
    result.uintVal = value;
    return true;
  }

  if (code == MODBUS_CODE_STR || code == MODBUS_CODE_RAW) {
    if (paramCount < 3 || !mbParamIndex(params[2], count) || count == 0 || count > MODBUS_ENCODE_MAX_REGS) return false;
  } else {
    count = mbCodeRegisters(code);
    if (count == 0) return false;
    if (paramCount == 3) {
      uint16_t requested = 0;
      if (!mbParamIndex(params[2], requested) || requested != count) return false;
    }
  }

  if (!mbBankRead(address, count, bankScratch)) return false;

  if (code == MODBUS_CODE_RAW) {
    mbRegistersToBytes(bankScratch, (uint8_t)count);
    result.type = VAL_ARRAY;
    result.arrayVal.data = bankScratchBytes;
    result.arrayVal.len = (uint8_t)(count * 2);
    return true;
  }

  mbRegistersToBytes(bankScratch, (uint8_t)count);

  if (code == MODBUS_CODE_STR) {
    mbDecode(MODBUS_TYPE_STRING, bankScratchBytes, (uint8_t)count, 0, bankScratchText, sizeof(bankScratchText));
    result.type = VAL_STRING;
    result.stringVal.data = bankScratchText;
    result.stringVal.len = (uint8_t)strlen(bankScratchText);
    return true;
  }

  char text[8] = {0};
  const double value = mbDecode(mbCodeType(code), bankScratchBytes, (uint8_t)count, 0, text, sizeof(text));

  switch (code) {
    case MODBUS_CODE_S16:
    case MODBUS_CODE_S32:
      result.type = VAL_INT;
      result.intVal = (int32_t)value;
      break;
    case MODBUS_CODE_F32:
      result.type = VAL_FLOAT;
      result.floatVal = (float)value;
      break;
    default:
      result.type = VAL_UINT;
      result.uintVal = (uint32_t)value;
      break;
  }
  return true;
}

bool mbWriteHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  result.type = VAL_INT;
  result.intVal = 0;
  if (paramCount < 3 || paramCount > 4) return true;

  uint16_t address = 0;
  if (!mbParamIndex(params[0], address)) return true;
  double typeNumber = 0;
  if (!mbParamNumber(params[1], typeNumber) || typeNumber < 0 || typeNumber > 7) return true;
  const uint8_t code = (uint8_t)typeNumber;

  if (address < MODBUS_BANK_START) {
    double number = 0;
    if (!mbParamNumber(params[2], number)) return true;
    result.intVal = writeSystemRegister(address, (uint16_t)number) ? 1 : 0;
    return true;
  }

  uint16_t count = 0;
  if (code == MODBUS_CODE_STR || code == MODBUS_CODE_RAW) {
    if (paramCount < 4 || !mbParamIndex(params[3], count) || count == 0 || count > MODBUS_ENCODE_MAX_REGS) return true;
  } else {
    count = mbCodeRegisters(code);
    if (count == 0) return true;
    if (paramCount == 4) {
      uint16_t requested = 0;
      if (!mbParamIndex(params[3], requested) || requested != count) return true;
    }
  }

  const int8_t pointIndex = modbus.role == MODBUS_ROLE_MASTER ? masterFindPointByAddress(address) : -1;

  if (code == MODBUS_CODE_RAW) {
    if (params[2].type != VAL_ARRAY || params[2].arrayVal.len < count * 2) return true;
    mbBytesToRegisters(params[2].arrayVal.data, (uint8_t)count, bankScratch);
    result.intVal = mbBankWrite(address, count, bankScratch) ? 1 : 0;
    if (result.intVal) modbusBankNotify(address, count, MODBUS_Q_OK);
    return true;
  }

  if (code == MODBUS_CODE_STR) {
    if (params[2].type != VAL_STRING) return true;
    const char* text = params[2].stringVal.data;
    const uint8_t len = params[2].stringVal.len;
    if (pointIndex >= 0) {
      char buffer[16] = {0};
      const size_t size = (size_t)len < sizeof(buffer) - 1 ? len : sizeof(buffer) - 1;
      memcpy(buffer, text, size);
      result.intVal = masterQueueWrite((uint8_t)pointIndex, 0, buffer) ? 1 : 0;
      return true;
    }
    for (uint16_t i = 0; i < count; i++) {
      const uint8_t hi = i * 2 < len ? (uint8_t)text[i * 2] : 0;
      const uint8_t lo = i * 2 + 1 < len ? (uint8_t)text[i * 2 + 1] : 0;
      bankScratch[i] = (uint16_t)((hi << 8) | lo);
    }
    result.intVal = mbBankWrite(address, count, bankScratch) ? 1 : 0;
    if (result.intVal) modbusBankNotify(address, count, MODBUS_Q_OK);
    return true;
  }

  double number = 0;
  if (!mbParamNumber(params[2], number)) return true;

  if (pointIndex >= 0) {
    result.intVal = masterQueueWrite((uint8_t)pointIndex, number, nullptr) ? 1 : 0;
    return true;
  }

  mbEncode(mbCodeType(code), (uint8_t)count, number, nullptr, 0, bankScratchBytes);
  mbBytesToRegisters(bankScratchBytes, (uint8_t)count, bankScratch);
  result.intVal = mbBankWrite(address, count, bankScratch) ? 1 : 0;
  if (result.intVal) modbusBankNotify(address, count, MODBUS_Q_OK);
  return true;
}

bool mbWritableHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  result.type = VAL_INT;
  result.intVal = 0;
  if (paramCount < 2 || paramCount > 3) return true;

  uint16_t address = 0;
  uint16_t count = 0;
  if (!mbParamIndex(params[0], address) || !mbParamIndex(params[1], count) || count == 0) return true;

  bool writable = true;
  if (paramCount == 3) {
    double enabled = 0;
    if (!mbParamNumber(params[2], enabled)) return true;
    writable = enabled != 0;
  }

  if (modbus.role == MODBUS_ROLE_MASTER) {
    result.intVal = masterSetWritable(address, count, writable) ? 1 : 0;
  } else {
    mbBankSetWritable(address, count, writable);
    result.intVal = 1;
  }
  return true;
}

bool mbQualityHandler(uint8_t paramCount, const Value* params, Value& result, void*) {
  result.type = VAL_INT;
  result.intVal = MODBUS_Q_OK;
  if (paramCount != 1) return true;

  uint16_t address = 0;
  if (!mbParamIndex(params[0], address)) return true;
  if (modbus.role == MODBUS_ROLE_MASTER) {
    result.intVal = (int)masterPointQualityAt(address);
  }
  return true;
}

#endif
