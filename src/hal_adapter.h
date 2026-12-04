#pragma once

#include <stdint.h>

uint8_t HALAdapter_Init();
uint8_t HALAdapter_SendMessage(uint8_t len, uint32_t *cycles);
uint8_t HALAdapter_ReceiveMessage(uint8_t expected_len, uint32_t *cycles);
void HALAdapter_DrainRx();
