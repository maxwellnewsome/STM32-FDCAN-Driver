#include "unity.h"
#include "board.h"
#include "fdcan_driver.h"

void setUp(void) {}
void tearDown(void) {}

void test_example(void){
    TEST_ASSERT_EQUAL(1,1);
}

void test_fdcan_frame(void){
    Fdcan_Frame_t tx_frame = {0};
    Fdcan_Frame_t rx_frame = {0};

    const char *msg = "Hello, World";
    size_t len = strlen(msg);
    memcpy(tx_frame.data, msg, len);

    tx_frame.id = 0x1U;
    tx_frame.len = (uint8_t)len;

    TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_SendTxMessage(&tx_frame));

    uint32_t start = Board_GetTick();
    Fdcan_Status_t rx_status;
    do {
        rx_status = FDCAN_ReadRxMessage(&rx_frame);
    } while ((rx_status == FDCAN_RX_FIFO_EMPTY) && (Board_GetTick() - start < 10U));
    
    TEST_ASSERT_EQUAL(FDCAN_OK, rx_status);

    TEST_ASSERT_EQUAL_HEX32(tx_frame.id, rx_frame.id);
    TEST_ASSERT_EQUAL_UINT8(tx_frame.len, rx_frame.len);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(tx_frame.data, rx_frame.data, tx_frame.len);
}

void test_init_succeeds(void){

    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;
    
    TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_Init(&config));
}

int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();

    UNITY_BEGIN();
    RUN_TEST(test_init_succeeds);
    RUN_TEST(test_fdcan_frame);
    UNITY_END();

    while(1) {}
}