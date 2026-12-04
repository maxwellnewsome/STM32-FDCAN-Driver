#ifndef FDCAN_DRIVER_H
#define FDCAN_DRIVER_H

#include "stdint.h"
#include "stdbool.h"
#include "string.h"
#include <stddef.h>

/* ========================================================================= */
/* Definitions                                                               */
/* ========================================================================= */

#define FDCAN_INIT_TIMEOUT_MS 10UL //same as ST
#define FDCAN_ELEMENT_SIZE 72UL //8 bytes header + 64 bytes data
#define RX_FIFO_START_ADDRESS (SRAMCAN_BASE + 0xB0UL) //ram base + filters = start address of rxFifo for FDCAN1
#define TX_FIFO_START_ADDRESS (SRAMCAN_BASE + 0x278UL) //message ram base + all of mram - Tx Buffers
/*
Compount literal makes new strcut with these default values each call.
This struct is for a clock rate of 80MHz
*/
/*
Interrupt-driven receive: the FDCAN1_IT0 ISR drains the 3 deep hardware Rx FIFO 0 into a RAM ring of
FDCAN_RX_RING_SIZE frames, and FDCAN_ReadRxMessage reads from that ring instead of the peripheral.
*/
#ifndef FDCAN_RX_RING_SIZE
#define FDCAN_RX_RING_SIZE 8U //must be a power of 2 (index uses & (SIZE - 1))
#endif

#define FDCAN_TIME_CONFIG_DEFAULT() {  \
    .nominal_sjw = 32U,                 \
    .nominal_prescaler = 1U,            \
    .nominal_tseg1 = 127U,              \
    .nominal_tseg2 = 32U,               \
    .data_sjw = 8U,                     \
    .data_prescaler = 1U,               \
    .data_tseg1 = 31U,                  \
    .data_tseg2 = 8U,                   \
}

/* ========================================================================= */
/* Enums                                                                     */
/* ========================================================================= */

typedef enum {
    FDCAN_OK,
    FDCAN_BUS_OFF,
    FDCAN_TIMEOUT,
    FDCAN_INVALID_PARAM,
    FDCAN_RX_FIFO_EMPTY,
    FDCAN_TX_FIFO_FULL
}Fdcan_Status_t;

typedef enum {
    FDCAN_MODE_NORMAL = 0, //normal can operation
    FDCAN_MODE_RESTRICTED, //can only listen and send ack bits
    FDCAN_MODE_BUS_MONITORING, //can only listen
    FDCAN_MODE_EXTERNAL_LOOPBACK,
    FDCAN_MODE_INTERNAL_LOOPBACK
} Fdcan_Operation_Mode_t;

typedef enum {
    FDCAN_FIFO_MODE_BLOCKING = 0,
    FDCAN_FIFO_MODE_OVERWRITE
}Fdcan_Rx_Fifo_Mode_t;

/* ========================================================================= */
/* Structs                                                                   */
/* ========================================================================= */

/*user must configure struct before initialization*/

typedef struct {
    uint32_t nominal_sjw;
    uint32_t nominal_prescaler;
    uint32_t nominal_tseg1;
    uint32_t nominal_tseg2;
    uint32_t data_sjw;
    uint32_t data_prescaler;
    uint32_t data_tseg1;
    uint32_t data_tseg2;

} Fdcan_Time_Config_t;
typedef struct {
    Fdcan_Operation_Mode_t fdcan_mode; //default normal
    Fdcan_Rx_Fifo_Mode_t fdcan_rx_fifo_mode; //default blocking
    Fdcan_Time_Config_t *fdcan_time_config;
} Fdcan_Config_t;

typedef struct {
    uint32_t id; //ext id = 29 bit
    uint32_t flags; //do not fill for transmit
    uint8_t len; //len = max 64 dec, 8 bits = 256 dec
    uint8_t data[64]; //one slot in array =  1 byte = 8 bits
} Fdcan_Frame_t;

typedef struct {
    bool error_passive;
    bool bus_off;
    uint8_t last_error_code;
} Fdcan_Diagnostics_t;

/* ========================================================================= */
/* Variables                                                          */
/* ========================================================================= */


/* ========================================================================= */
/* Function Headers                                                          */
/* ========================================================================= */

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

Fdcan_Status_t FDCAN_Init(Fdcan_Config_t *config);
Fdcan_Status_t FDCAN_Time_Init(Fdcan_Time_Config_t *time_config); //can pass NULL into this to get default values

/* ========================================================================= */
/* Bus Communication                                                         */
/* ========================================================================= */

/*
    After reading a message, I must write the index value of the get pointer to the rx fifo acknowledgement register.
    If I have read all 3 messages in a row, I will then write a 2, and the hardware will understand to clear the messages
    from index 0 to 2.
*/
Fdcan_Status_t FDCAN_ReadRxMessage(Fdcan_Frame_t *rx_frame);
uint32_t FDCAN_GetRxOverflowCount(void); //frames dropped because the RAM ring was full

/*
    Configure with BRSE, FDOE, FDF, BRS = 1, for CANFD with bit rate switching
*/

 //use pointer to not copy entire struct :1958
Fdcan_Status_t FDCAN_SendTxMessage(Fdcan_Frame_t *tx_frame); //const so that we do not edit what should be sent
//- DLC should = actual data filled in buffer every time

/* ========================================================================= */
/* Error checking                                                         */
/* ========================================================================= */

uint8_t FDCAN_GetRxErrorCount(void); //read the FDCAN_ERC REC[6:0] and return value. >127 = error passive
uint8_t FDCAN_GetTxErrorCount(void); //read the FDCAN_ERC TEC[7:0] and return value >127 = error passive > 255 = bus off
Fdcan_Status_t FDCAN_TimeoutError(bool want_set); //will return true if too many cycle without setting CCCR INIT bit occurs
char* FDCAN_GetLastDataErrorCodeString(uint8_t error_code); //returns name of error given error code
Fdcan_Diagnostics_t FDCAN_Diagnostics(void); //returns a struct with all diagnostic information bundled

/* ========================================================================= */
/* Helpers                                                         */
/* ========================================================================= */

#endif