#ifndef IR_H
#define IR_H

#include <stdint.h>

void irSetup();
void loopIr(uint32_t now);
uint32_t irLastCode();
uint32_t irCount();

#endif
