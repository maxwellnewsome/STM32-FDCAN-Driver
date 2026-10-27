#include "stdint.h"
#include "fdcan_driver.h"
#include "board.h"


int main(void){
    Board_Status_t board_tick_init_status = Board_TickInit();
    Board_Status_t board_clock_init_status = Board_ClockInit();

    Fdcan_Config_t *config = 0;
    config->fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config->fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config->fdcan_time_config = NULL;
    
    Fdcan_Status_t fdcan_status = FDCAN_Init(config);

    while(1);
}