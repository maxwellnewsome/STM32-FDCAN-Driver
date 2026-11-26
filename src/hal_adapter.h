#pragma once

#include <stdint.h>

uint8_t HALAdapter_Init();
uint8_t HALAdapter_SendMessage(uint8_t len, uint32_t *cycles);
void HALAdapter_DrainRx();

