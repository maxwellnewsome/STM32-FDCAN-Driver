#include "board.h"
#include "stm32g474xx.h"

void FDCAN_TickInit(void){
    SysTick_Config(SystemCoreClock / 1000U); //SystemCoreClock = 16MHz 16MHz / 1000 = 16KHz (16000 cycles at 16MHz = 1 millisecond)
}

void SysTick_Handler(void){
    tick_ms++;
}

uint32_t FDCAN_GetTick(void){
    return tick_ms;
}