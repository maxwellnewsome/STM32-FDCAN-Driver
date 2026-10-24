#include "board.h"
#include "stm32g474xx.h"

static uint32_t tick_ms = 0U;

void Board_TickInit(void){
    SysTick_Config(SystemCoreClock / 1000U); //SystemCoreClock = 16MHz 16MHz / 1000 = 16KHz (16000 cycles at 16MHz = 1 millisecond)
}

void SysTick_Handler(void){
    tick_ms++;
}

uint32_t Board_GetTick(void){
    return tick_ms;
}