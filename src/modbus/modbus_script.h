#ifndef MODBUS_SCRIPT_H
#define MODBUS_SCRIPT_H

#include <stdint.h>

#include "../const/features.h"

#if VUESP_SCRIPT
#include "../runner/runnerTypes.h"

// Script functions 9-12 registered by setupModbus().
bool mbReadHandler(uint8_t paramCount, const Value* params, Value& result, void* userData);
bool mbWriteHandler(uint8_t paramCount, const Value* params, Value& result, void* userData);
bool mbWritableHandler(uint8_t paramCount, const Value* params, Value& result, void* userData);
bool mbQualityHandler(uint8_t paramCount, const Value* params, Value& result, void* userData);
#endif

#endif
