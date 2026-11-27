#include "stdint.h"
#include "fdcan_driver.h"
#include "board.h"
#include "stddef.h"
#include "string.h"
#include "stm32g474xx.h"

static void Uart_Put_Char(char c){
    while (!(LPUART1->ISR & USART_ISR_TXE_TXFNF)) { }
        LPUART1->TDR = c;
}

static void Uart_Put_Message(const char *message){
    while(*message != '\0'){
        uart_putChar(*message);
    }
    Uart_Put_Char('\r');
    Uart_Put_Char('\n');
}


int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();

    uint32_t hal_cycles = 0U;
    uint32_t my_cycles = 0U;

    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;
    
    Fdcan_Status_t fdcan_status = FDCAN_Init(&config);
    if(fdcan_status != FDCAN_OK) Uart_Put_Message("Fdcan failed to initialize");

    Fdcan_Frame_t tx_frame = {0};

    for(int i = 0; i < 64; i++){
        tx_frame.data[i] = i;
    }
    tx_frame.len = 64U;
    tx_frame.id = 0x123U;

    my_cycles = DWT->CYCCNT;
    FDCAN_SendTxMessage(&tx_frame);
    my_cycles = DWT->CYCCNT - my_cycles;

    //need to find out how to print numbers 

    //////Fdcan clock speed test
    //FDCAN_PinInit();
    Debug_UartInit(115200U);
    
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

