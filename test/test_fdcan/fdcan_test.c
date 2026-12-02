#include "stdio.h"
#include "unity.h"
#include "board.h"
#include "fdcan_driver.h"

void setUp(void) {}
void tearDown(void) {}

static uint8_t expected_length(uint8_t len){
    uint8_t expected_length[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
    for(uint8_t i = 0; i < 16U; i++){
        if(expected_length[i] >= len){
            return expected_length[i];
        }
    }
    return 65U; //if length > 64, invalid param
}

static void fdcan_init_timeout(void){
    uint32_t start = Board_GetTick();
    while(Board_GetTick() - start < 2000U) {}
}

static void fdcan_send_and_recieve_timeout(void){
    uint32_t start = Board_GetTick();
    while(Board_GetTick() - start < 10U) {}
}

/* ========================================================================= */
/* TESTS                                                                     */
/* ========================================================================= */

void test_init_succeeds(void){

    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_EXTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;
    
    TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_Init(&config));
}

void test_fdcan_frame_success_path(void){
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


void test_send_rejects_len_over_64(void){
    Fdcan_Frame_t tx_frame = {0};
    tx_frame.len = 65U;
    TEST_ASSERT_EQUAL(FDCAN_INVALID_PARAM, FDCAN_SendTxMessage(&tx_frame));
}

void test_send_rejects_ID_over_0x7FF(void){
    Fdcan_Frame_t tx_frame = {0};
    tx_frame.id = 0x8FF;
    TEST_ASSERT_EQUAL(FDCAN_INVALID_PARAM, FDCAN_SendTxMessage(&tx_frame));
}

void test_returns_rx_fifo_empty(void){
    Fdcan_Frame_t rx_frame = {0};
    TEST_ASSERT_EQUAL(FDCAN_RX_FIFO_EMPTY, FDCAN_ReadRxMessage(&rx_frame));
}

void test_all_acceptable_dlc(void){
    Fdcan_Frame_t tx_frame = {0};
    for(int i = 0; i < 64; i++) tx_frame.data[i] = i;

    for(uint8_t i = 0; i < 65U; i++){
        tx_frame.len = i;
        uint8_t expected_len = expected_length(tx_frame.len);
        TEST_ASSERT_LESS_THAN_UINT8(65U, expected_len);

        TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_SendTxMessage(&tx_frame));

        fdcan_send_and_recieve_timeout();
        
        Fdcan_Frame_t rx_frame = {0};
        TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_ReadRxMessage(&rx_frame));
        for(int n = i; n < expected_len; n++){
            TEST_ASSERT_EQUAL(0U, rx_frame.data[n]);
        }

        char msg[16];
        snprintf(msg, sizeof(msg), "len = %u", (unsigned)i);
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(expected_len, rx_frame.len, msg);
    }
}

/*
Must be called before successful message is sent to read a 7 (no change) DLEC
*/

void test_diagnostics_struct_general(void){ 
    Fdcan_Diagnostics_t diagnostics = FDCAN_Diagnostics();

    TEST_ASSERT_EQUAL(0U, diagnostics.error_passive);
    TEST_ASSERT_EQUAL(0U, diagnostics.bus_off);
    TEST_ASSERT_EQUAL(7U, diagnostics.last_error_code);
}

/*
Must be called after successfull message is sent for a 0 (no error) DLEC
*/

void test_diagnostics_struct_error_code_for_0(void){
    Fdcan_Diagnostics_t diagnostics = FDCAN_Diagnostics();

    TEST_ASSERT_EQUAL(0U, diagnostics.last_error_code);
}

void test_valid_id_edges(void){
    uint32_t ids[2] = {0x000U, 0x7FFU};

    for(uint8_t i = 0; i < 2U; i++){
        Fdcan_Frame_t tx_frame = {0};
        tx_frame.id = ids[i];
        TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_SendTxMessage(&tx_frame));

        fdcan_send_and_recieve_timeout();

        Fdcan_Frame_t rx_frame = {0};
        TEST_ASSERT_EQUAL(FDCAN_OK, FDCAN_ReadRxMessage(&rx_frame));
        TEST_ASSERT_EQUAL_HEX32(tx_frame.id, rx_frame.id);
    }
}

int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();

    fdcan_init_timeout();   //give PlatformIO time to open the serial port 

    UNITY_BEGIN();
    RUN_TEST(test_init_succeeds);
    RUN_TEST(test_diagnostics_struct_general);
    RUN_TEST(test_fdcan_frame_success_path);
    RUN_TEST(test_all_acceptable_dlc);
    RUN_TEST(test_send_rejects_len_over_64);
    RUN_TEST(test_send_rejects_ID_over_0x7FF);
    RUN_TEST(test_diagnostics_struct_error_code_for_0);
    RUN_TEST(test_returns_rx_fifo_empty);
    RUN_TEST(test_valid_id_edges);
    UNITY_END();

    while(1) {}
}