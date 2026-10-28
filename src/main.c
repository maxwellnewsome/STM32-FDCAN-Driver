#include "stdint.h"
#include "fdcan_driver.h"
#include "board.h"
#include "stddef.h"
#include "string.h"


int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();

    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;
    
    Fdcan_Status_t fdcan_status = FDCAN_Init(&config);

    Fdcan_Frame_t tx_frame = {0};

    const char *msg = "Hello, World";
    size_t len = strlen(msg);
    memcpy(tx_frame.data, msg, len);

    tx_frame.id = 0x1U;
    tx_frame.len = (uint8_t)len;

    Fdcan_Status_t tx_status = FDCAN_SendTxMessage(&tx_frame);
    
    Fdcan_Frame_t rx_frame = {0};
    Fdcan_Status_t rx_status = FDCAN_ReadRxMessage(&rx_frame);

    while(1);
}