#include "fdcan_driver.h"
#include "stm32g474xx.h"



void FDCAN_Init(){
    FDCAN1->CCCR |= FDCAN_CCCR_INIT; //or will set bit (0 or 1 = 1)

    FDCAN1->CCCR |= FDCAN_CCCR_FDOE; //set to CAN FD operating mode
    FDCAN1->CCCR &= ~FDCAN_CCCR_ASM; //clear restricted mode bit (extra caution)
    FDCAN1->CCCR &= ~FDCAN_CCCR_MON; //clear bus monitoring mode
    FDCAN1->CCCR &= ~FDCAN_CCCR_DAR; //make sure Disable Automatic Retransmission is off
    FDCAN1->CCCR &= ~FDCAN_CCCR_CSR; //clear power down mode bit 
    FDCAN1->CCCR &= ~FDCAN_CCCR_TEST; //clear test mode bit
    FDCAN1->TEST &= ~FDCAN_TEST_LBCK; //clear loop-back mode bit
    FDCAN1->CCCR |= FDCAN_CCCR_CCE; //set configuration change enable bit so that I can write to timestamp gen bit
    FDCAN1->TSCC &= ~FDCAN_TSCC_TSS; //clear timestamp generation bit (for now)
    FDCAN1->TOCC &= ~FDCAN_TOCC_ETOC; //clear ETOC (time counter enable bit)
    
    //other init stuff


    FDCAN1->CCCR &= ~FDCAN_CCCR_INIT; //variable before set 1 bit, so ~ makes that bit =0, all other bits = 1, & makes ccr init bit = 0
}

uint8_t FDCAN_GetRxErrorCount(){
    return FDCAN1->ECR & FDCAN_ECR_REC;
}

uint8_t FDCAN_GetTxErrorCount(){
    return FDCAN1->ECR & FDCAN_ECR_TEC;
}

bool FDCAN_BusOffError(){
    return FDCAN1->PSR & FDCAN_PSR_BO;
}

bool FDCAN_ErrorPassive(){
    return FDCAN1->PSR & FDCAN_PSR_EP;
}

bool FDCAN_TimeoutError(){
    uint32_t start_time = get_tick();

    while(FDCAN1->CCCR & FDCAN_CCCR_INIT == 0){
        if(get_tick() - start_time >= FDCAN_INIT_TIMEOUT_MS)
            return true;
        
            return false;
    }
}

char* FDCAN_GetLastErrorCodeString(uint8_t error_code){
    switch(error_code) {
        case 0b001 : return "No error";
        case 0b010 : return "Stuff error";
        case 0b011 : return "Ack error";
        case 0b100 : return "Bit1 error";
        case 0b101 : return "Bit0 error";
        case 0b110 : return "CRC error";
        case 0b111 : return "No change";
        default : "Error code did not match any FDCAN_PSR[2:0] register values";
    }
}

uint8_t FDCAN_GetLastErrorCode(){
    return FDCAN1->PSR & FDCAN_PSR_LEC;
}

Fdcan_Diagnostics_t FDCAN_Diagnostics(){
    Fdcan_Diagnostics_t fdcan_diagnostics  = {
        FDCAN_ErrorPassive(),
        FDCAN_BusOffError(),
        FDCAN_GetLastErrorCode()
    };

    return fdcan_diagnostics;
}


//error management section