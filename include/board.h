#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

#define BOARD_TIMEOUT_LOOPS 10000U

typedef enum{
    BOARD_OK,
    BOARD_CLOCK_INIT_ERROR
}Board_status_t;

void FDCAN_TickInit(void);
void SysTick_Handler(void);
uint32_t FDCAN_GetTick(void);
Board_status_t Board_ClockInit(void);


#endif