#ifndef FDCAN_DRIVER
#define FDCAN_DRIVER

#include "stdint.h"
#include "stdbool.h"

typedef struct {
    uint32_t id; //ext id = 29 bit
    uint8_t len; //len = max 64 dec, 8 bits = 256 dec
    uint8_t data[64]; //one slot in array =  1 byte = 8 bits
} Fdcan_frame_t;

typedef enum {
    FDCAN_BUS_OFF = -1,
    FDCAN_OK = 0,
    FDCAN_TIMEOUT

};

void fdcan_init(); //1957 initialize fdcan

void fdcan_receive(Fdcan_frame_t *recieve_frame); //use pointer to not copy entire struct :1958
void fdcan_transmit(Fdcan_frame_t *transmit_frame); //const so that we do not edit what should be sent
//- DLC should = actual data filled in buffer every time
uint8_t fdcan_get_rx_error_count(); //read the FDCAN_ERC REC[6:0] and return value
uint8_t fdcan_get_tx_error_count(); //read the FDCAN_ERC TEC[7:0] and return value
bool fdcan_bus_off_error(); //check if bus off occured 
bool fdcan_timeout_error(); //will return -1 if too many cycle without setting CCCR INIT bit occurs












#endif