#include "stdint.h"
#include "fdcan_driver.h"
#include "board.h"
#include "stddef.h"
#include "string.h"
#include "stm32g474xx.h"
#include "hal_adapter.h"

static void Uart_Put_Char(char c){
    while (!(LPUART1->ISR & USART_ISR_TXE_TXFNF)) {}
        
    LPUART1->TDR = c; //transmit data register
}

static void Uart_Put_Message(const char *message){
    while(*message != '\0'){
        Uart_Put_Char(*message);
        message += 1;
    }
}

static void Uart_Put_Number(uint32_t num){
    char buf[11]; //largest possible number uint32_t = 4294967295 = 10 digits + 1 '\0' = 11 index needed
    uint8_t i = 10;
    do {
        i--;
        buf[i] = (char)('0' + num % 10); //get last number
        num = num / 10; //remove last number
    }while(num != 0);

    while(i < 10){
        Uart_Put_Char(buf[i]);
        i++;
    }
}

static void Uart_Put_Newline(){
    Uart_Put_Char('\r');
    Uart_Put_Char('\n');
}

static void delay(uint32_t ms){
    uint32_t start = Board_GetTick();
    while(Board_GetTick() - start < ms){}
}
int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();
    Debug_UartInit(115200U);

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;
    
    Fdcan_Status_t fdcan_status = FDCAN_Init(&config);
    if(fdcan_status != FDCAN_OK) Uart_Put_Message("Fdcan failed to initialize");

    Fdcan_Frame_t tx_frame = {0};
    Fdcan_Frame_t rx_frame = {0};

    tx_frame.len = 64U;
    tx_frame.id = 0x123U;

    for(int i = 0; i < 64; i++){
        tx_frame.data[i] = i;
    }

    uint32_t hal_cycles = 0U;
    uint32_t my_cycles = 0U;
    uint32_t my_times[64];
    uint32_t hal_times[64];
    uint32_t my_total = 0;
    uint32_t hal_total = 0;

    for(uint8_t i = 0; i < 64U; i++){
        my_cycles = DWT->CYCCNT;
        FDCAN_SendTxMessage(&tx_frame);
        my_cycles = DWT->CYCCNT - my_cycles;

        my_times[i] = my_cycles;
        my_total += my_cycles;

        while((FDCAN_ReadRxMessage(&rx_frame) == FDCAN_OK));
        delay(2);
    }

    HALAdapter_Init();
    for(uint8_t i = 0; i < 64U; i++){
        HALAdapter_SendMessage(64U, &hal_cycles);

        hal_times[i] = hal_cycles;
        hal_total += hal_cycles;

        HALAdapter_DrainRx();
        delay(2);
    }

    uint32_t my_average = my_total / (float)64U;
    uint32_t hal_average = hal_total / (float)64U;

    Uart_Put_Message("My FDCAN driver cycle count (64 sends, len = 8): ");
    Uart_Put_Number(my_average);
    Uart_Put_Newline();

    Uart_Put_Message("HAL's FDCAN driver cycle count (64 sends, len = 8): ");
    Uart_Put_Number(hal_average);
    Uart_Put_Newline();

    

    //need to find out how to print numbers 

    //////Fdcan clock speed test
    //FDCAN_PinInit();
    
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

