#include "fdcan_driver.h"
#include "stm32g474xx.h"



void FDCAN_Init(Fdcan_Config_t config){
    FDCAN1->CCCR |= FDCAN_CCCR_INIT; 
    FDCAN1->CCCR |= FDCAN_CCCR_FDOE; //set to CAN FD operating mode

    FDCAN_Time_Init(config.fdcan_time_config);

    if(config.fdcan_mode == FDCAN_MODE_RESTRICTED){
        FDCAN1->CCCR |= FDCAN_CCCR_ASM; //clear restricted mode bit (extra caution)
    }
    else {
        FDCAN1->CCCR &= ~FDCAN_CCCR_ASM;
    }

    if(config.fdcan_mode == FDCAN_MODE_BUS_MONITORING){
        FDCAN1->CCCR |= FDCAN_CCCR_MON; //clear bus monitoring mode
    }
    else {
        FDCAN1->CCCR &= ~FDCAN_CCCR_MON;
    }

    if(config.fdcan_mode == FDCAN_MODE_EXTERNAL_LOOPBACK || FDCAN_MODE_INTERNAL_LOOPBACK){
        if(config.fdcan_mode != FDCAN_MODE_EXTERNAL_LOOPBACK){
            FDCAN1->CCCR |= FDCAN_CCCR_MON;
        }
        FDCAN1->TEST |= FDCAN_TEST_LBCK; //clear loop-back mode bit
    }
    else {
        FDCAN1->TEST &= ~FDCAN_TEST_LBCK;
    }

    if(config.fdcan_mode == FDCAN_MODE_INTERNAL_LOOPBACK){
        FDCAN1->CCCR |= FDCAN_CCCR_MON;
        FDCAN1->TEST |= FDCAN_TEST_LBCK;
    }

    FDCAN1->CCCR &= ~FDCAN_CCCR_DAR; //make sure Disable Automatic Retransmission is off
    FDCAN1->CCCR &= ~FDCAN_CCCR_CSR; //clear power down mode bit 
    FDCAN1->CCCR |= FDCAN_CCCR_CCE; //set configuration change enable bit so that I can write to timestamp gen bit
    FDCAN1->TSCC &= ~FDCAN_TSCC_TSS; //clear timestamp generation bit (for now)
    FDCAN1->TOCC &= ~FDCAN_TOCC_ETOC; //clear ETOC (time counter enable bit)
    FDCAN1->TXBC |= FDCAN_TXBC_TFQM; //setting Tx queue mode instead of TX FIFO mode. Reads ID's
    
    //other init stuff

    FDCAN1->CCCR &= ~FDCAN_CCCR_INIT; //variable before set 1 bit, so ~ makes that bit =0, all other bits = 1, & makes ccr init bit = 0
    initialized = true;
}

Fdcan_Status_t FDCAN_Time_Init(Fdcan_Time_Config_t *time_config){

    FDCAN1->CCCR |= FDCAN_CCCR_INIT;
    FDCAN1->CCCR |= FDCAN_CCCR_CCE;

    if(time_config == NULL){
        *time_config = (Fdcan_Time_Config_t)FDCAN_TIME_CONFIG_DEFAULT();
    }

    if(time_config->nominal_sjw > time_config->nominal_tseg2){
        time_config->nominal_sjw = time_config->nominal_tseg2;
    }

    if(time_config->nominal_sjw > 127) {
        time_config->nominal_sjw = 127;
    }

    if(time_config->data_sjw > time_config->data_tseg2){
        time_config->data_sjw = time_config->data_tseg2;
    }

    if(time_config->data_sjw > 15) {
        time_config->data_sjw = 15;
    }

    FDCAN1->NBTP &= ~FDCAN_NBTP_NSJW;
    FDCAN1->NBTP |= ((time_config->nominal_sjw) & 0x3FU) << 25;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NBRP; 
    FDCAN1->NBTP |= ((time_config->nominal_prescaler - 1U) & 0x1FFU) << 16;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NTSEG1;
    FDCAN1->NBTP |= ((time_config->nominal_tseg1 - 1U) & 0xFFU) << 8;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NTSEG2;
    FDCAN1->NBTP |= ((time_config->nominal_tseg2 - 1U) & 0x3F);

    FDCAN1->DBTP &= ~FDCAN_DBTP_DSJW;
    FDCAN1->DBTP |= ((time_config->data_sjw) & 0xFU);

    FDCAN1->DBTP &= ~FDCAN_DBTP_DBRP; 
    FDCAN1->DBTP |= ((time_config->data_prescaler - 1U) & 0x1FU) << 16;

    FDCAN1->DBTP &= ~FDCAN_DBTP_DTSEG1;
    FDCAN1->DBTP |= ((time_config->data_tseg1 - 1U) & 0x1FU) << 8;

    FDCAN1->DBTP &= ~FDCAN_DBTP_DTSEG2;
    FDCAN1->DBTP |= ((time_config->data_tseg2 - 1U) & 0xF) << 4;

    if(initialized){
        FDCAN1->CCCR &= ~FDCAN_CCCR_INIT;
    }
    FDCAN1->CCCR &= ~FDCAN_CCCR_CCE;

    return FDCAN_OK;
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
        default : "Error code did not match any LEC errors";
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

void FDCAN_ReadRxMessage(Fdcan_Frame_t *rx_frame){
    
    if(!(FDCAN1->IR & FDCAN_IR_RF0F)){ //rx interrupt register, checking if Rx FIFO 0 is full
        uint8_t get_index = (FDCAN1->RXF0S & FDCAN_RXF0S_F0GI) >> FDCAN_RXF0S_F0GI_Pos;  //RXF0S = Rx FIFO 0 status reg. FOGI = get index. Shift 8 bits right 
        uint32_t *rx_element = (volatile uint32_t*)(RX_FIFO_START_ADDRESS + get_index * FDCAN_ELEMENT_SIZE); 
        
        /*an rx element is made up of 8 bytes of header information and 64 bytes of actual data*/
        uint32_t word0 = *rx_element; 
        uint32_t word1 = *(rx_element + 1U);
        
        uint8_t xtd = (word0 >> 30) & 0x1U;
        uint32_t id = xtd ? word0 & 0x1FFFFFFU : (word0 >> 18) & 0x7FFU; //29 bit id : 11 bit id

        uint32_t flags0 = (word0 >> 29U) & 0x7U;

        uint32_t flags1 = (((word1 >> 20U) & 0x3U) | ((word1 >> 29U) & 0x4U));
        uint32_t flags = flags0 | (flags1 << 3U);
        
        uint8_t dlc = (word1 >> 16U) & 0xFU;
        static const uint8_t dlc_to_length[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
        rx_frame->len = dlc_to_length[dlc];

        for(int i = 0; rx_frame->len); //1 word = 4 bytes

        /*
        
        for bytes = 16
        16/4 = 4 words
        but what if bytes = 15?
        15/4 = 3.75 ->integer division = 3. now you are doing 3 words = 12 bytes and missing 3 bytes

        solution-> bytes + 3 / 4
        because -> if bytes = 1, u still get 4/4 = 1 word. but if bytes = 4 = 1 word, 4 + 3 = 7/ 4 = 1 word still!
        anyways i think its better to do byte by byte into rx_frame->data buffer
        
        */


        
        

    }

}


//error management section