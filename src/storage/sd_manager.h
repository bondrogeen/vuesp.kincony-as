#ifndef STORAGE_SD_H
#define STORAGE_SD_H

#include <Arduino.h>
#include <FS.h>

// Optional SD card on the hardware SPI bus. Mounted once at boot and kept
// mounted; the module is excluded from the build when features.storage is off.
void setupStorage();

bool sdReady();
fs::FS& sdFs();

// Capacity and directory usage. Mounts the card on demand.
bool sdInfo(uint64_t& total, uint64_t& used);

// There is no portable formatter here, so the UI hides the action.
bool sdFormatSupported();
bool sdFormat(uint8_t fatType);

#endif
