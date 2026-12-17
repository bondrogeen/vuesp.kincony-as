#pragma once

// Modbus protocol structs.
//
// Included by src/generated/protocol.modules.h inside the packed region of
// src/const/protocol.h, and directly by src/modbus/modbus.h so host tests see
// the module structs regardless of the global build. Keep this file free of
// includes of ../const/protocol.h: it is included from there (include cycle).
// The array bounds MODBUS_DEVICES_MAX / MODBUS_POINTS_MAX come from the
// modbusLimits enum in src/const/protocol.h.

#include <stdint.h>

struct ModbusDevice {
  char id[12];
  char name[20];
  uint8_t address;
  uint8_t enabled;
  uint16_t interval;
  uint16_t timeout;
  uint8_t retries;
};

struct ModbusPoint {
  uint8_t device;
  char id[12];
  char name[20];
  uint8_t fc;
  uint16_t address;
  uint16_t local;
  uint8_t type;
  uint8_t flags;
  uint8_t registers;
  uint8_t decimals;
  float scale;
  float offset;
  char unit[8];
};

struct ModbusProfile {
  uint8_t key;
  uint8_t command;
  uint16_t version;
  uint8_t deviceCount;
  uint8_t pointCount;
  uint8_t reserved[2];
  ModbusDevice devices[MODBUS_DEVICES_MAX];
  ModbusPoint points[MODBUS_POINTS_MAX];
};

struct ModbusBank {
  uint8_t key;
  uint8_t command;
  uint16_t start;
  uint8_t count;
  uint8_t quality;
  uint16_t cells[16];
};

struct ModbusRaw {
  uint8_t key;
  uint8_t command;
  uint8_t slave;
  uint8_t function;
  uint16_t address;
  uint8_t length;
  uint8_t autoCrc;
  uint8_t request[64];
  uint8_t requestLen;
  uint8_t response[64];
  uint8_t responseLen;
  uint8_t status;
  uint8_t reserved;
  uint32_t elapsed;
};

struct Modbus {
  uint8_t key;
  uint8_t command;
  uint8_t role;  // 0 off, 1 slave, 2 master
  uint8_t address;
  uint32_t baud;
  uint8_t dataBits;
  uint8_t parity;
  uint8_t stopBits;
  uint8_t txPin;
  uint8_t rxPin;
  int8_t dePin;
  uint8_t status;  // 0 off, 1 listening/polling, 2 error
  uint8_t lastFunction;
  uint8_t lastAddress;
  uint8_t lastError;
  uint32_t requests;
  uint32_t errors;
  uint8_t point;
  uint8_t ok;
  uint8_t pad[2];
  double value;
  char text[16];
};
