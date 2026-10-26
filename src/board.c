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

Board_status_t Board_ClockInit(uint8_t clock_frequency_MHz){
    RCC->CR &= ~RCC_CR_PLLON; //disable main PLL
    uint32_t timeout = 0;

    while(RCC->CR & RCC_CR_PLLRDY){ //wait until PLLRDY is cleared
        if(timeout++ > 10000){
            return BOARD_CLOCK_INIT_ERROR;
        }
    }
    RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLSRC_Msk) | (0x2U << RCC_PLLCFGR_PLLSRC_Pos); //HSI16 selected as PLL clock entry
    RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLQ_Msk & ~RCC_PLLCFGR_PLLR_Msk & ~RCC_PLLCFGR_PLLN_Msk & ~RCC_PLLCFGR_PLLM_Msk) |
                    (0x0U << RCC_PLLCFGR_PLLQ_Pos) | 
                    (0x0U << RCC_PLLCFGR_PLLR_Pos) |
                    (0xAU << RCC_PLLCFGR_PLLN_Pos) |
                    (0x0U << RCC_PLLCFGR_PLLM_Pos);
                
    RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLPEN;
    RCC->PLLCFGR |= RCC_PLLCFGR_PLLREN;
    RCC->PLLCFGR |= RCC_PLLCFGR_PLLQEN;

    RCC->CR |= RCC_CR_PLLON; //enable main PLL
    timeout = 0;

    while(!(RCC->CR & RCC_CR_PLLRDY)){ //wait until PLLRDY is set
        if(timeout++ > 10000){
            return BOARD_CLOCK_INIT_ERROR;
        }
    }

    return BOARD_OK;
}