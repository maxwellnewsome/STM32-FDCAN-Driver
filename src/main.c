#include "stdint.h"
#include "fdcan_driver.h"
#include "board.h"
#include "stddef.h"
#include "string.h"
#include "stm32g474xx.h"


int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();

    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;
    
    Fdcan_Status_t fdcan_status = FDCAN_Init(&config);

    //////Fdcan clock speed test

    /*FDCAN_PinInit();
    Debug_UartInit(115200U);

    for (;;) {
        while (!(LPUART1->ISR & USART_ISR_TXE_TXFNF)) { }
        LPUART1->TDR = 'U';
    }*/
    
    //Sending messages for unity tests
    /*while(1){
        /*Fdcan_Frame_t rx_frame = {0};
        Fdcan_Status_t rx_status = FDCAN_ReadRxMessage(&rx_frame);
        if(rx_status != FDCAN_OK) continue;
        else {
            Fdcan_Frame_t tx_frame = rx_frame;
            Fdcan_Status_t tx_status = FDCAN_SendTxMessage(&tx_frame);
        }
    }*/
}