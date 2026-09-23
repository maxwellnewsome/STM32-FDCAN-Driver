#include "fdcan_driver.h"
#include "stm32g474xx.h"



void fdcan_init(){
    FDCAN1->CCCR |= FDCAN_CCCR_INIT; //or will set bit (0 or 1 = 1)
    
    //other init stuff


    FDCAN1->CCCR &= ~FDCAN_CCCR_INIT; //variable before set 1 bit, so ~ makes that bit =0, all other bits = 1, & makes ccr init bit = 0
}