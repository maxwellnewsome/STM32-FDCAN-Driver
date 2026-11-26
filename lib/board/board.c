#include "board.h"
#include "stm32g474xx.h"

static volatile uint32_t tick_ms = 0U;

Board_Status_t Board_TickInit(void){
    if(SysTick_Config(SystemCoreClock / 1000U) != 0){ //SystemCoreClock = 80MHz, 80MHz = 80 million cyc/sec. 80MHz/(1000 interupt/s) = 80000 cycles/interrupt
        return BOARD_CLOCK_INIT_ERROR;
    }
    return BOARD_OK;
}

void SysTick_Handler(void){ //ISR, thus compiler see's it as uncalled, thinking tick_ms won't change. Must be volatile
    tick_ms++;
}

uint32_t Board_GetTick(void){
    return tick_ms;
}

static Board_Status_t Timeout(volatile uint32_t *reg_val, uint32_t reg_msk, uint32_t reg_pos, uint32_t ready_val){
    uint32_t timeout = 0;
    while(((*reg_val & reg_msk) >> reg_pos) != ready_val){ //wait until PLLRDY is cleared
        if(timeout++ >= BOARD_TIMEOUT_LOOPS) {
            return BOARD_CLOCK_INIT_ERROR;
        }
    }
    return BOARD_OK;
}

Board_Status_t Board_ClockInit(){
    RCC->CR |= RCC_CR_HSEON; //turn HSE clock on
    RCC->APB1ENR1 |= RCC_APB1ENR1_FDCANEN; //set FDCAN clock to ON //2 delay cycles will occur before anyone accesses an FDCAN reg
    RCC->CCIPR = (RCC->CCIPR & ~RCC_CCIPR_FDCANSEL) | (0x1U << RCC_CCIPR_FDCANSEL_Pos); //set FDCAN's clock to be "Q" clock of the PLL.

    if(Timeout(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY_Pos, 0x1U) != BOARD_OK) { //wait until HSE is ready
        return BOARD_CLOCK_INIT_ERROR;
    }

    RCC->CR &= ~RCC_CR_PLLON; //disable main PLL

    if(Timeout(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY_Pos, 0x0U) != BOARD_OK) { //wait until PLLRDY is cleared
        return BOARD_CLOCK_INIT_ERROR;
    }

    RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLSRC_Msk) | (0x3U << RCC_PLLCFGR_PLLSRC_Pos); //HSE ext crystal selected as PLL clock entry
    RCC->PLLCFGR = (RCC->PLLCFGR & ~RCC_PLLCFGR_PLLQ_Msk & ~RCC_PLLCFGR_PLLR_Msk & ~RCC_PLLCFGR_PLLN_Msk & ~RCC_PLLCFGR_PLLM_Msk) |
                    (0x0U << RCC_PLLCFGR_PLLQ_Pos) | 
                    (0x0U << RCC_PLLCFGR_PLLR_Pos) |
                    (0x14U << RCC_PLLCFGR_PLLN_Pos) |
                    (0x2U << RCC_PLLCFGR_PLLM_Pos);
                
    RCC->PLLCFGR &= ~RCC_PLLCFGR_PLLPEN;
    RCC->PLLCFGR |= RCC_PLLCFGR_PLLREN;
    RCC->PLLCFGR |= RCC_PLLCFGR_PLLQEN;

    RCC->CR |= RCC_CR_PLLON; //enable main PLL

    if(Timeout(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY_Pos, 0x1U) != BOARD_OK) { //wait until PLLRDY is cleared
        return BOARD_CLOCK_INIT_ERROR;
    }

    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | (0x2U << FLASH_ACR_LATENCY_Pos); //set flash latency to 2 wait states as per manual for 80MHz sysclock
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | (0x3U << RCC_CFGR_SW_Pos); //set clock as PLL

    if(Timeout(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_Pos, 0x3U) != BOARD_OK) { //wait until confirmed PLL was set as clock
        return BOARD_CLOCK_INIT_ERROR;
    }

    SystemCoreClockUpdate();
    return BOARD_OK;
}

void FDCAN_PinInit(void){
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;                              // turn on port B's clock
    (void)RCC->AHB2ENR;                                               // wait for right back (small delay)

    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~(0xFFU)) | (0x9U << 0) | (0x9U << 4);   // choose AF9 (FDCAN1) for PB8 and PB9
    GPIOB->OSPEEDR |= (0x3U << 16) | (0x3U << 18);                    //choose speed "very high"
    GPIOB->MODER = (GPIOB->MODER & ~(0xFU << 16)) | (0xAU << 16);     // turn on alternating mode (must choose mode = FDCAN1 before setting alternating mode)
}

void Debug_UartInit(uint32_t baud){
    RCC->AHB2ENR  |= RCC_AHB2ENR_GPIOAEN;        // GPIOA clock (PA2)
    RCC->APB1ENR2 |= RCC_APB1ENR2_LPUART1EN;     // LPUART1 clock (source = PCLK1 by default)
    (void)RCC->APB1ENR2;                         // read back: small delay after clock enable

    // PA2 -> AF12 (LPUART1_TX)
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFU << 8)) | (12U << 8);
    GPIOA->MODER  = (GPIOA->MODER  & ~(0x3U << 4)) | (0x2U << 4);

    // BRR from the clock the firmware BELIEVES it has, same as HAL would do
    LPUART1->BRR = (uint32_t)((256ULL * SystemCoreClock + baud / 2U) / baud);
    LPUART1->CR1 = USART_CR1_TE | USART_CR1_UE;  // transmitter on, UART on
}