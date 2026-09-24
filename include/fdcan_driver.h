#ifndef FDCAN_DRIVER
#define FDCAN_DRIVER

#include "stdint.h"

typedef struct {
    uint32_t id; //ext id = 29 bit
    uint8_t len; //len = max 64 dec, 8 bits = 256 dec
    uint8_t data[64]; //one slot in array =  1 byte = 8 bits
} Fdcan_frame_t;

void fdcan_init(); //1957 initialize fdcan

void fdcan_receive(Fdcan_frame_t *recieve_frame); //use pointer to not copy entire struct :1958
void fdcan_transmit(Fdcan_frame_t *transmit_frame); //const so that we do not edit what should be sent
//- DLC should = actual data filled in buffer every time











#endif