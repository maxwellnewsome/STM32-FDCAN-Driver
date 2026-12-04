#include "hal_adapter.h"
#include "stm32g4xx.h"
#include "board.h"

static FDCAN_HandleTypeDef hal_handle;

/* HAL_Init() is never called, so HAL's own tick never advances and its timeouts can't fire.
   Point HAL at the board's 1 ms tick so a stuck HAL call returns an error instead of hanging. */
uint32_t HAL_GetTick(void){
    return Board_GetTick();
}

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

    /* My driver's Rx FIFO 0 interrupt is still enabled from FDCAN_Init and would steal HAL's
       received frames. HAL is polled here, so turn that interrupt line off first. */
    NVIC_DisableIRQ(FDCAN1_IT0_IRQn);
    FDCAN1->IE &= ~FDCAN_IE_RF0NE;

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

uint8_t HALAdapter_ReceiveMessage(uint8_t expected_len, uint32_t *cycles){
    FDCAN_RxHeaderTypeDef hal_rxHeader;
    static uint8_t rx_data[64];

    uint32_t t0 = DWT->CYCCNT;
    HAL_StatusTypeDef receive_status = HAL_FDCAN_GetRxMessage(&hal_handle, FDCAN_RX_FIFO0, &hal_rxHeader, rx_data);
    *cycles = DWT->CYCCNT - t0;

    if(receive_status != HAL_OK) return 1U;

    uint32_t expected_dlc = (expected_len == 64U) ? FDCAN_DLC_BYTES_64 : FDCAN_DLC_BYTES_8;
    return (hal_rxHeader.DataLength == expected_dlc) ? 0U : 2U;
}
