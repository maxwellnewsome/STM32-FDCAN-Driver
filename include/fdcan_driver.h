#ifndef FDCAN_DRIVER
#define FDCAN_DRIVER

#include "stdint.h"
#include "stdbool.h"

#define FDCAN_INIT_TIMEOUT_MS 10000 //same as ST

typedef struct {
    uint32_t id; //ext id = 29 bit
    uint8_t len; //len = max 64 dec, 8 bits = 256 dec
    uint8_t data[64]; //one slot in array =  1 byte = 8 bits
} Fdcan_frame_t;

typedef enum {
    FDCAN_BUS_OFF = -2,
    FDCAN_TIMEOUT = -1,
    FDCAN_OK = 0
};

typedef struct {
    bool error_passive;
    bool bus_off;
    uint8_t last_error_code;
} FDCAN_Diagnostics_t;

void FDCAN_Init(); //1957 initialize fdcan

void FDCAN_Receive(Fdcan_frame_t *recieve_frame); //use pointer to not copy entire struct :1958
void FDCAN_Transmit(Fdcan_frame_t *transmit_frame); //const so that we do not edit what should be sent
//- DLC should = actual data filled in buffer every time
uint8_t FDCAN_GetRxErrorCount(); //read the FDCAN_ERC REC[6:0] and return value
uint8_t FDCAN_GetTxErrorCount(); //read the FDCAN_ERC TEC[7:0] and return value
bool FDCAN_BusOffError(); //check if bus off occured 
bool FDCAN_TimeoutError(); //will return -1 if too many cycle without setting CCCR INIT bit occurs
uint8_t FDCAN_GetLastErrorCode(); //returns error code from LEC
char* FDCAN_GetLastErrorCodeString(uint8_t error_code); //returns name of error given error code

FDCAN_Diagnostics_t FDCAN_Diagnostics(); //returns a struct with all diagnostic information bundled














#endif