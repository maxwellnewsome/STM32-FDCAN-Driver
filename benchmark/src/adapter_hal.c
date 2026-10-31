/*
Adapter for ST's HAL, configured to match the custom driver exactly:
internal loopback, CAN FD + BRS, 500 kbit/s nominal / 2 Mbit/s data @ 80 MHz, TDC offset 31,
Tx queue mode, store Tx events, Rx FIFO 0 blocking, no filters (non matching -> FIFO 0).
Length <-> DLC conversion is done OUTSIDE the timed window (HAL makes the app do it), which slightly favours HAL.
*/
#include <stdio.h>
#include <string.h>
#include "bench.h"
#include "board.h"
#include "stm32g4xx_hal.h"

volatile uint32_t g_isr_enter, g_isr_ready, g_isr_exit;

static FDCAN_HandleTypeDef hfdcan;
static FDCAN_TxHeaderTypeDef tx_header;
static FDCAN_RxHeaderTypeDef rx_header;
static uint8_t tx_buf[64];
static uint8_t rx_buf[64];

static const uint8_t dlc_to_len[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};

static uint32_t len_to_dlc(uint8_t len){
    for(uint32_t i = 0; i < 16U; i++){
        if(dlc_to_len[i] >= len) return i;
    }
    return 15U;
}

uint32_t HAL_GetTick(void){ return Board_GetTick(); } //same 1 ms tick the custom driver uses

int adp_init(uint32_t *cycles){
    hfdcan.Instance = FDCAN1;
    hfdcan.Init.ClockDivider = FDCAN_CLOCK_DIV1;
    hfdcan.Init.FrameFormat = FDCAN_FRAME_FD_BRS;
    hfdcan.Init.Mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    hfdcan.Init.AutoRetransmission = ENABLE;
    hfdcan.Init.TransmitPause = DISABLE;
    hfdcan.Init.ProtocolException = ENABLE;
    hfdcan.Init.NominalPrescaler = 1;
    hfdcan.Init.NominalSyncJumpWidth = 32;
    hfdcan.Init.NominalTimeSeg1 = 127;
    hfdcan.Init.NominalTimeSeg2 = 32;
    hfdcan.Init.DataPrescaler = 1;
    hfdcan.Init.DataSyncJumpWidth = 8;
    hfdcan.Init.DataTimeSeg1 = 31;
    hfdcan.Init.DataTimeSeg2 = 8;
    hfdcan.Init.StdFiltersNbr = 0;
    hfdcan.Init.ExtFiltersNbr = 0;
    hfdcan.Init.TxFifoQueueMode = FDCAN_TX_QUEUE_OPERATION;

    tx_header.IdType = FDCAN_STANDARD_ID;
    tx_header.TxFrameType = FDCAN_DATA_FRAME;
    tx_header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
    tx_header.BitRateSwitch = FDCAN_BRS_ON;
    tx_header.FDFormat = FDCAN_FD_CAN;
    tx_header.TxEventFifoControl = FDCAN_STORE_TX_EVENTS;
    tx_header.MessageMarker = 0;

    uint32_t t0 = cyc();
    int ok = HAL_FDCAN_Init(&hfdcan) == HAL_OK &&
             HAL_FDCAN_ConfigTxDelayCompensation(&hfdcan, 31, 0) == HAL_OK &&
             HAL_FDCAN_EnableTxDelayCompensation(&hfdcan) == HAL_OK &&
             HAL_FDCAN_Start(&hfdcan) == HAL_OK;
    uint32_t t1 = cyc();
    *cycles = t1 - t0;
    return ok ? BENCH_OK : BENCH_ERR;
}

int adp_send(uint32_t id, const uint8_t *data, uint8_t len, uint32_t *cycles){
    tx_header.Identifier = id;
    tx_header.DataLength = len_to_dlc(len);
    memset(tx_buf, 0, sizeof tx_buf); //HAL reads up to the DLC length from the buffer, so pad with zeros like the custom driver
    memcpy(tx_buf, data, len);

    GPIO_HI(5);
    uint32_t t0 = cyc();
    HAL_StatusTypeDef s = HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan, &tx_header, tx_buf);
    uint32_t t1 = cyc();
    GPIO_LO(5);
    *cycles = t1 - t0;
    return s == HAL_OK ? BENCH_OK : BENCH_ERR;
}

int adp_read(uint32_t *id, uint8_t *data, uint8_t *len, uint32_t *cycles){
    GPIO_HI(6);
    uint32_t t0 = cyc();
    HAL_StatusTypeDef s = HAL_FDCAN_GetRxMessage(&hfdcan, FDCAN_RX_FIFO0, &rx_header, rx_buf);
    uint32_t t1 = cyc();
    GPIO_LO(6);
    *cycles = t1 - t0;
    if(s != HAL_OK){
        if(hfdcan.ErrorCode & HAL_FDCAN_ERROR_FIFO_EMPTY){
            hfdcan.ErrorCode = 0;
            return BENCH_EMPTY;
        }
        return BENCH_ERR;
    }
    *id = rx_header.Identifier;
    *len = dlc_to_len[rx_header.DataLength];
    memcpy(data, rx_buf, *len);
    return BENCH_OK;
}

void adp_diag(void (*print)(const char *)){
    char buf[96];
    FDCAN_ErrorCountersTypeDef ec;
    FDCAN_ProtocolStatusTypeDef ps;
    HAL_FDCAN_GetErrorCounters(&hfdcan, &ec);
    HAL_FDCAN_GetProtocolStatus(&hfdcan, &ps);
    snprintf(buf, sizeof buf, "diag: tec=%lu rec=%lu ep=%lu bo=%lu lec=%lu\r\n",
             ec.TxErrorCnt, ec.RxErrorCnt, ps.ErrorPassive, ps.BusOff, ps.DataLastErrorCode);
    print(buf);
}

#ifdef BENCH_ISR
static volatile int isr_status;
static uint32_t isr_id;
static uint8_t isr_len;
static uint8_t isr_buf[64];

/* What CubeMX generates in stm32g4xx_it.c, plus timestamps */
void FDCAN1_IT0_IRQHandler(void){
    g_isr_enter = cyc();
    GPIO_HI(7);
    HAL_FDCAN_IRQHandler(&hfdcan);
    g_isr_exit = cyc();
    GPIO_LO(7);
}

/* User callback: the usual pattern is to pull the frame out right here */
void HAL_FDCAN_RxFifo0Callback(FDCAN_HandleTypeDef *h, uint32_t RxFifo0ITs){
    if(RxFifo0ITs & FDCAN_IT_RX_FIFO0_NEW_MESSAGE){
        FDCAN_RxHeaderTypeDef hdr;
        isr_status = HAL_FDCAN_GetRxMessage(h, FDCAN_RX_FIFO0, &hdr, isr_buf);
        g_isr_ready = cyc();
        isr_id = hdr.Identifier;
        isr_len = dlc_to_len[hdr.DataLength];
    }
}

void adp_isr_arm(void){
    NVIC_DisableIRQ(FDCAN1_IT0_IRQn);
    HAL_FDCAN_ActivateNotification(&hfdcan, FDCAN_IT_RX_FIFO0_NEW_MESSAGE, 0);
}

int adp_isr_fetch(uint32_t *id, uint8_t *data, uint8_t *len){
    if(isr_status != HAL_OK) return BENCH_ERR;
    *id = isr_id;
    *len = isr_len;
    memcpy(data, isr_buf, isr_len);
    return BENCH_OK;
}
#else
void adp_isr_arm(void){}
int adp_isr_fetch(uint32_t *id, uint8_t *data, uint8_t *len){ (void)id; (void)data; (void)len; return BENCH_ERR; }
#endif
