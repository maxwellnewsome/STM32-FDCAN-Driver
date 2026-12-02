#include "hal_adapter.h"
#include "stm32g4xx.h"

static FDCAN_HandleTypeDef hal_handle;

uint8_t HALAdapter_Init(){
    FDCAN_InitTypeDef hal_Init = {
        .AutoRetransmission = ENABLE,
        .ClockDivider = FDCAN_CLOCK_DIV1,
        .DataPrescaler = 1U,
        .DataSyncJumpWidth = 8U,
        .DataTimeSeg1 = 31U,
        .DataTimeSeg2 = 8U,
        .NominalPrescaler = 1U,
        .NominalSyncJumpWidth = 32U,
        .NominalTimeSeg1 = 127U,
        .NominalTimeSeg2 = 32U,
        .ExtFiltersNbr = 0U,
        .FrameFormat = FDCAN_FRAME_FD_BRS,
        .Mode = FDCAN_MODE_INTERNAL_LOOPBACK,
        .ProtocolException = DISABLE,
        .StdFiltersNbr = 0U,
        .TransmitPause = DISABLE,
        .TxFifoQueueMode = FDCAN_TX_QUEUE_OPERATION
    };

    hal_handle.Instance = FDCAN1;
    hal_handle.Init = hal_Init;

    if (HAL_FDCAN_Init(&hal_handle) != HAL_OK) return 1;
    if (HAL_FDCAN_ConfigGlobalFilter(&hal_handle, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_ACCEPT_IN_RX_FIFO0,
                                    FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK) return 2;
    if (HAL_FDCAN_ConfigTxDelayCompensation(&hal_handle, 31U, 0U) != HAL_OK) return 3;
    if (HAL_FDCAN_EnableTxDelayCompensation(&hal_handle) != HAL_OK) return 4;
    if (HAL_FDCAN_Start(&hal_handle) != HAL_OK) return 5;
    return 0;
}

uint8_t HALAdapter_SendMessage(uint8_t len, uint32_t *cycles){
    static uint8_t data[64];
    for(int i = 0; i < len; i++) data[i] = i;

    FDCAN_TxHeaderTypeDef hal_txHeader  = {
        .BitRateSwitch = FDCAN_BRS_ON,
        .DataLength = (len == 64U) ? FDCAN_DLC_BYTES_64 : FDCAN_DLC_BYTES_8,
        .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
        .FDFormat = FDCAN_FD_CAN,
        .Identifier = 0x123U,
        .IdType = FDCAN_STANDARD_ID,
        .MessageMarker = 0U,
        .TxEventFifoControl = FDCAN_NO_TX_EVENTS,
        .TxFrameType = FDCAN_DATA_FRAME
    };

    uint32_t t0 = DWT->CYCCNT;
    HAL_StatusTypeDef send_status = HAL_FDCAN_AddMessageToTxFifoQ(&hal_handle, &hal_txHeader, data);
    *cycles = DWT->CYCCNT - t0;

    return (send_status == HAL_OK) ? 0u : 1U;
}

void HALAdapter_DrainRx(void){
    FDCAN_RxHeaderTypeDef rx_header;
    uint8_t rx_data[64];

    while (HAL_FDCAN_GetRxFifoFillLevel(&hal_handle, FDCAN_RX_FIFO0) > 0U){
        HAL_FDCAN_GetRxMessage(&hal_handle, FDCAN_RX_FIFO0, &rx_header, rx_data);
    }
}
