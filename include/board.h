#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

static volatile uint32_t tick_ms = 0U;

void FDCAN_TickInit(void);

void SysTick_Handler(void);

uint32_t FDCAN_GetTick(void);


#endif