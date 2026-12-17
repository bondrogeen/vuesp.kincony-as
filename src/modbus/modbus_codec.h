#ifndef MODBUS_CODEC_H
#define MODBUS_CODEC_H

#include <stddef.h>
#include <stdint.h>

// Shared register codec. Used by the slave bank, master points and script
// functions. `type` is a MODBUS_TYPE_* value from protocol.h; `registers` is
// the wire width (clamped to MODBUS_ENCODE_MAX_REGS).
uint8_t mbCodecRegisters(uint8_t type, uint8_t registers);
void mbEncode(uint8_t type, uint8_t registers, double value, const char* text, uint8_t flags, uint8_t* out);
double mbDecode(uint8_t type, const uint8_t* data, uint8_t registers, uint8_t flags, char* text, size_t textSize);

// Modbus RTU frame checksum. Pure helpers shared by the slave, master and raw
// paths; `mbCrc16` returns the CRC with low byte first on the wire.
uint16_t mbCrc16(const uint8_t* data, size_t len);
bool mbFrameCrcOk(const uint8_t* frame, size_t len);

#endif
