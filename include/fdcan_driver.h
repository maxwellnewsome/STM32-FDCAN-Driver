#ifndef FDCAN_DRIVER
#define FDCAN_DRIVER

#include "stdint.h"
#include "stdbool.h"

/* ========================================================================= */
/* Definitions                                                               */
/* ========================================================================= */

#define FDCAN_INIT_TIMEOUT_MS 10000 //same as ST

/* ========================================================================= */
/* Enums                                                                     */
/* ========================================================================= */

typedef enum {
    FDCAN_BUS_OFF = -2,
    FDCAN_TIMEOUT = -1,
    FDCAN_OK = 0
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
    Fdcan_Operation_Mode_t fdcan_mode; //defualt normal
    Fdcan_Rx_Fifo_Mode_t fdcan_rx_fifo_mode; //default blocking
    bool fdcan_Bit_Rate_Switching_Enabled; //default disabled
    uint32_t fdcan_arbitration_phase_kbps;
    uint32_t fdcan_data_phase_kbps; //fill only if BRS enabled
} Fdcan_Config_t;

typedef struct {
    uint32_t id; //ext id = 29 bit
    uint8_t len; //len = max 64 dec, 8 bits = 256 dec
    uint8_t data[64]; //one slot in array =  1 byte = 8 bits
} Fdcan_Frame_t;

typedef struct {
    bool error_passive;
    bool bus_off;
    uint8_t last_error_code;
} Fdcan_Diagnostics_t;

/* ========================================================================= */
/* Function Headers                                                           */
/* ========================================================================= */

/* ========================================================================= */
/* Initialization                                                            */
/* ========================================================================= */

void FDCAN_Init();
void FDCAN_NominalBitTime();
void FDCAN_DataBitTime();

/* ========================================================================= */
/* Bus Communication                                                         */
/* ========================================================================= */

/*
    After reading a message, I must write the index value of the get pointer to the rx fifo acknowledgement register.
    If I have read all 3 messages in a row, I will then write a 2, and the hardware will understand to clear the messages
    from index 0 to 2.
*/
void FDCAN_ReadRxMessage(Fdcan_Frame_t *recieve_frame){



} //use pointer to not copy entire struct :1958
void FDCAN_SendTxMessage(Fdcan_Frame_t *transmit_frame); //const so that we do not edit what should be sent
//- DLC should = actual data filled in buffer every time

/* ========================================================================= */
/* Error checking                                                         */
/* ========================================================================= */

uint8_t FDCAN_GetRxErrorCount(); //read the FDCAN_ERC REC[6:0] and return value. >127 = error passive
uint8_t FDCAN_GetTxErrorCount(); //read the FDCAN_ERC TEC[7:0] and return value >127 = error passive > 255 = bus off
bool FDCAN_ErrorPassive(); //returns true if error passive mode 
bool FDCAN_BusOffError(); //check if bus off occured 
bool FDCAN_TimeoutError(); //will return -1 if too many cycle without setting CCCR INIT bit occurs
uint8_t FDCAN_GetLastErrorCode(); //returns error code from LEC
char* FDCAN_GetLastErrorCodeString(uint8_t error_code); //returns name of error given error code

Fdcan_Diagnostics_t FDCAN_Diagnostics(); //returns a struct with all diagnostic information bundled






#endif