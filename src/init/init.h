#ifndef INIT_H
#define INIT_H

#include <WiFi.h>

#include "../const/index.h"

void initWiFi();
void initEthernet();
void updateEthernetInfo(Info* info);
void loopWiFi(uint32_t now);
void reboot();
extern Settings settings;
extern Info infoFS;
extern uint8_t isConnected;

#endif