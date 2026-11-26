#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

#define BOARD_TIMEOUT_LOOPS 10000U

typedef enum{
    BOARD_OK,
    BOARD_TICK_INIT_ERROR,
    BOARD_CLOCK_INIT_ERROR
}Board_Status_t;

Board_Status_t Board_TickInit(void);
void SysTick_Handler(void);
uint32_t Board_GetTick(void);
Board_Status_t Board_ClockInit(void);
void FDCAN_PinInit(void);
void Debug_UartInit(uint32_t baud);


#endif