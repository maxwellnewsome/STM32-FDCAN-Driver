#include "stdint.h"
#include "fdcan_driver.h"
#include "board.h"
#include "stddef.h"
#include "string.h"
#include "stm32g474xx.h"
#include "hal_adapter.h"

#define NUM_SAMPLES 64U     //sends/receives measured per test
#define FRAME_WAIT_MS 2U    //a 64 byte FD frame takes ~0.36 ms on the bus, 2 ms is plenty

static uint32_t samples[NUM_SAMPLES];
static uint32_t timer_overhead = 0U;

/* ========================================================================= */
/* UART print helpers                                                        */
/* ========================================================================= */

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

/* prints a ratio stored as (ratio * 100) with two decimals, e.g. 186 -> "1.86" */
static void Uart_Put_Ratio(uint32_t ratio_x100){
    Uart_Put_Number(ratio_x100 / 100U);
    Uart_Put_Char('.');
    uint32_t hundredths = ratio_x100 % 100U;
    if(hundredths < 10U) Uart_Put_Char('0'); //keep 2 digits: 1.05 not 1.5
    Uart_Put_Number(hundredths);
}

/* ========================================================================= */
/* Timing helpers                                                            */
/* ========================================================================= */

static void delay(uint32_t ms){
    uint32_t start = Board_GetTick();
    while(Board_GetTick() - start < ms){}
}

/* cost of two back to back CYCCNT reads, subtracted from every sample */
static uint32_t Measure_Timer_Overhead(void){
    uint32_t min = 0xFFFFFFFFU;
    for(uint32_t i = 0; i < 32U; i++){
        uint32_t start = DWT->CYCCNT;
        uint32_t cycles = DWT->CYCCNT - start;
        if(cycles < min) min = cycles;
    }
    return min;
}

/* insertion sort, then middle value. Median ignores the odd sample an interrupt or stall lands in */
static uint32_t Median(uint32_t *values, uint32_t count){
    for(uint32_t i = 1; i < count; i++){
        uint32_t key = values[i];
        uint32_t j = i;
        while(j > 0 && values[j - 1] > key){
            values[j] = values[j - 1];
            j--;
        }
        values[j] = key;
    }
    return values[count / 2U];
}

static void Mask_Tick(void){   SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; }
static void Unmask_Tick(void){ SysTick->CTRL |=  SysTick_CTRL_TICKINT_Msk; }

/* ========================================================================= */
/* My driver tests                                                           */
/* ========================================================================= */

static void My_Fill_Frame(Fdcan_Frame_t *frame, uint8_t len){
    frame->id = 0x123U;
    frame->len = len;
    for(int i = 0; i < 64; i++){
        frame->data[i] = (uint8_t)i;
    }
}

static void My_Drain_Rx(void){
    Fdcan_Frame_t rx_frame = {0};
    while(FDCAN_ReadRxMessage(&rx_frame) == FDCAN_OK){}
}

static uint32_t My_Time_Send(uint8_t len, uint32_t *errors){
    Fdcan_Frame_t tx_frame = {0};
    My_Fill_Frame(&tx_frame, len);
    *errors = 0U;

    for(uint32_t i = 0; i < NUM_SAMPLES; i++){
        delay(FRAME_WAIT_MS);   //let the previous frame finish so the TX queue is empty
        My_Drain_Rx();          //loopback put it in RX FIFO 0, clear it

        Mask_Tick();
        uint32_t start = DWT->CYCCNT;
        Fdcan_Status_t status = FDCAN_SendTxMessage(&tx_frame);
        uint32_t cycles = DWT->CYCCNT - start;
        Unmask_Tick();

        if(status != FDCAN_OK) (*errors)++;
        samples[i] = cycles - timer_overhead;
    }
    return Median(samples, NUM_SAMPLES);
}

static uint32_t My_Time_Receive(uint8_t len, uint32_t *errors){
    Fdcan_Frame_t tx_frame = {0};
    My_Fill_Frame(&tx_frame, len);
    *errors = 0U;

    for(uint32_t i = 0; i < NUM_SAMPLES; i++){
        My_Drain_Rx();                                              //exactly one frame in the FIFO when we time the read
        if(FDCAN_SendTxMessage(&tx_frame) != FDCAN_OK) (*errors)++; //not timed
        delay(FRAME_WAIT_MS);                                       //wait for it to loop back into RX FIFO 0

        Fdcan_Frame_t rx_frame = {0};
        Mask_Tick();
        uint32_t start = DWT->CYCCNT;
        Fdcan_Status_t status = FDCAN_ReadRxMessage(&rx_frame);
        uint32_t cycles = DWT->CYCCNT - start;
        Unmask_Tick();

        if(status != FDCAN_OK || rx_frame.len != len) (*errors)++;
        samples[i] = cycles - timer_overhead;
    }
    return Median(samples, NUM_SAMPLES);
}

/* ========================================================================= */
/* HAL tests (all HAL calls live in hal_adapter.c)                           */
/* ========================================================================= */

static uint32_t Hal_Time_Send(uint8_t len, uint32_t *errors){
    *errors = 0U;

    for(uint32_t i = 0; i < NUM_SAMPLES; i++){
        delay(FRAME_WAIT_MS);
        HALAdapter_DrainRx();

        uint32_t cycles = 0U;
        Mask_Tick();
        uint8_t error = HALAdapter_SendMessage(len, &cycles); //times only HAL_FDCAN_AddMessageToTxFifoQ
        Unmask_Tick();

        if(error) (*errors)++;
        samples[i] = cycles - timer_overhead;
    }
    return Median(samples, NUM_SAMPLES);
}

static uint32_t Hal_Time_Receive(uint8_t len, uint32_t *errors){
    *errors = 0U;

    for(uint32_t i = 0; i < NUM_SAMPLES; i++){
        HALAdapter_DrainRx();
        uint32_t send_cycles = 0U;                                  //not used, send is not what we are timing
        if(HALAdapter_SendMessage(len, &send_cycles)) (*errors)++;
        delay(FRAME_WAIT_MS);

        uint32_t cycles = 0U;
        Mask_Tick();
        uint8_t error = HALAdapter_ReceiveMessage(len, &cycles);    //times only HAL_FDCAN_GetRxMessage
        Unmask_Tick();

        if(error) (*errors)++;
        samples[i] = cycles - timer_overhead;
    }
    return Median(samples, NUM_SAMPLES);
}

/* ========================================================================= */
/* Output                                                                    */
/* ========================================================================= */

static void Print_Result(const char *label, uint32_t cycles, uint32_t errors){
    Uart_Put_Message(label);
    Uart_Put_Number(cycles);
    Uart_Put_Message(" cycles (errors: ");
    Uart_Put_Number(errors);
    Uart_Put_Message(")");
    Uart_Put_Newline();
}

static void Print_Compare(const char *label, uint32_t mine, uint32_t hal, uint32_t errors){
    Uart_Put_Message(label);
    Uart_Put_Number(mine);
    Uart_Put_Message(" cycles, ");

    if(mine == 0U || hal == 0U){
        Uart_Put_Message("no ratio");
    }
    else if(mine <= hal){
        Uart_Put_Ratio((hal * 100U + mine / 2U) / mine);    //rounded to 2 decimals
        Uart_Put_Message("x faster than HAL");
    }
    else{
        Uart_Put_Ratio((mine * 100U + hal / 2U) / hal);
        Uart_Put_Message("x slower than HAL");
    }

    Uart_Put_Message(" (errors: ");
    Uart_Put_Number(errors);
    Uart_Put_Message(")");
    Uart_Put_Newline();
}

/* ========================================================================= */
/* Main                                                                      */
/* ========================================================================= */

int main(void){
    Board_Status_t board_clock_init_status = Board_ClockInit();
    Board_Status_t board_tick_init_status = Board_TickInit();
    Debug_UartInit(115200U);

    Uart_Put_Newline();
    Uart_Put_Message("Benchmark starting");
    Uart_Put_Newline();

    if(board_clock_init_status != BOARD_OK || board_tick_init_status != BOARD_OK){
        Uart_Put_Message("Board init failed");
        Uart_Put_Newline();
        for(;;){}
    }

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    timer_overhead = Measure_Timer_Overhead();

    /* ---------- my driver ---------- */
    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;

    Fdcan_Status_t fdcan_status = FDCAN_Init(&config);
    if(fdcan_status != FDCAN_OK){
        Uart_Put_Message("Fdcan failed to initialize");
        Uart_Put_Newline();
        for(;;){}
    }

    uint32_t my_send_errors_8, my_send_errors_64, my_recv_errors_8, my_recv_errors_64;
    Uart_Put_Message("Timing my send..."); Uart_Put_Newline();
    uint32_t my_send_8  = My_Time_Send(8U,  &my_send_errors_8);
    uint32_t my_send_64 = My_Time_Send(64U, &my_send_errors_64);
    Uart_Put_Message("Timing my receive..."); Uart_Put_Newline();
    uint32_t my_recv_8  = My_Time_Receive(8U,  &my_recv_errors_8);
    uint32_t my_recv_64 = My_Time_Receive(64U, &my_recv_errors_64);

    /* ---------- HAL (re-initializes FDCAN1, so it runs after my tests) ---------- */
    Uart_Put_Message("Initializing HAL..."); Uart_Put_Newline();
    uint8_t hal_init_status = HALAdapter_Init();
    if(hal_init_status != 0U){
        Uart_Put_Message("HAL init failed: ");
        Uart_Put_Number(hal_init_status);
        Uart_Put_Newline();
        for(;;){}
    }

    uint32_t hal_send_errors_8, hal_send_errors_64, hal_recv_errors_8, hal_recv_errors_64;
    Uart_Put_Message("Timing HAL send..."); Uart_Put_Newline();
    uint32_t hal_send_8  = Hal_Time_Send(8U,  &hal_send_errors_8);
    uint32_t hal_send_64 = Hal_Time_Send(64U, &hal_send_errors_64);
    Uart_Put_Message("Timing HAL receive..."); Uart_Put_Newline();
    uint32_t hal_recv_8  = Hal_Time_Receive(8U,  &hal_recv_errors_8);
    uint32_t hal_recv_64 = Hal_Time_Receive(64U, &hal_recv_errors_64);

    /* ---------- results (median of 64, timer overhead subtracted) ---------- */
    Uart_Put_Newline();
    Uart_Put_Message("Timer overhead: ");
    Uart_Put_Number(timer_overhead);
    Uart_Put_Message(" cycles (subtracted)");
    Uart_Put_Newline();

    Print_Result("HAL send    8 B: ", hal_send_8,  hal_send_errors_8);
    Print_Result("HAL send   64 B: ", hal_send_64, hal_send_errors_64);
    Print_Result("HAL receive 8 B: ", hal_recv_8,  hal_recv_errors_8);
    Print_Result("HAL receive 64 B: ", hal_recv_64, hal_recv_errors_64);

    Print_Compare("My send     8 B: ", my_send_8,  hal_send_8,  my_send_errors_8);
    Print_Compare("My send    64 B: ", my_send_64, hal_send_64, my_send_errors_64);
    Print_Compare("My receive  8 B: ", my_recv_8,  hal_recv_8,  my_recv_errors_8);
    Print_Compare("My receive 64 B: ", my_recv_64, hal_recv_64, my_recv_errors_64);

    for(;;){}

    //////Fdcan clock speed test
    //FDCAN_PinInit();

    //Sending messages for unity tests
    /*while(1){
        Fdcan_Frame_t rx_frame = {0};
        Fdcan_Status_t rx_status = FDCAN_ReadRxMessage(&rx_frame);
        if(rx_status != FDCAN_OK) continue;
        else {
            Fdcan_Frame_t tx_frame = rx_frame;
            Fdcan_Status_t tx_status = FDCAN_SendTxMessage(&tx_frame);
        }
    }*/
}
