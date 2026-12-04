#include "fdcan_driver.h"
#include "stm32g474xx.h"
#include "board.h"

static bool initialized = false;

/*
Interrupt-driven receive state. The ISR (producer) copies raw Rx FIFO 0 elements into this ring,
FDCAN_ReadRxMessage (consumer) decodes them out. Single producer / single consumer, so no locking:
only the ISR writes rx_head, only FDCAN_ReadRxMessage writes rx_tail.
*/
static uint32_t rx_ring[FDCAN_RX_RING_SIZE][FDCAN_ELEMENT_SIZE / 4U]; //raw 72 byte elements, word aligned
static volatile uint32_t rx_head = 0U;      //free-running, written by the ISR only
static volatile uint32_t rx_tail = 0U;      //free-running, written by FDCAN_ReadRxMessage only
static volatile uint32_t rx_overflow = 0U;  //frames dropped because the ring was full
static const uint8_t rx_dlc_to_length[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};

/* ========================================================================= */
/* Helpers                                                                   */
/* ========================================================================= */

static bool FDCAN_BusOffError(uint32_t psr){
    return ((psr & FDCAN_PSR_BO) >> FDCAN_PSR_BO_Pos) & 0x1U;
}

static bool FDCAN_ErrorPassive(uint32_t psr){
    return ((psr & FDCAN_PSR_EP) >> FDCAN_PSR_EP_Pos) & 0x1U;
}

static uint8_t FDCAN_GetLastDataErrorCode(uint32_t psr){
    return (psr & FDCAN_PSR_DLEC) >> FDCAN_PSR_DLEC_Pos;
}

static bool in_range(uint32_t value, uint32_t max, uint32_t min){
    return value <= max && value >= min;
}

Fdcan_Status_t FDCAN_Init(Fdcan_Config_t *config){
    FDCAN1->CCCR |= FDCAN_CCCR_INIT; 

    initialized = false;
    Fdcan_Status_t fdcan_status = FDCAN_TimeoutError(true);
    if(fdcan_status != FDCAN_OK){
        return fdcan_status;
    }

    FDCAN1->CCCR |= FDCAN_CCCR_CCE; //set configuration change enable bit
    FDCAN1->CCCR |= FDCAN_CCCR_FDOE; //set to CAN FD operating mode

    fdcan_status = FDCAN_Time_Init(config->fdcan_time_config);

    if(fdcan_status != FDCAN_OK){
        return fdcan_status;
    }

    FDCAN1->CCCR &= ~FDCAN_CCCR_ASM;
    FDCAN1->CCCR &= ~FDCAN_CCCR_MON;
    FDCAN1->CCCR &= ~FDCAN_CCCR_TEST; //explicitly clear test bit to remove stored values or internal/external bits (only one should be set at a time)

    switch(config->fdcan_mode){
        case FDCAN_MODE_RESTRICTED : FDCAN1->CCCR |= FDCAN_CCCR_ASM;
            break;
        case FDCAN_MODE_BUS_MONITORING : FDCAN1->CCCR |= FDCAN_CCCR_MON;
            break;
        case FDCAN_MODE_EXTERNAL_LOOPBACK : {
            FDCAN1->CCCR |= FDCAN_CCCR_TEST;
            FDCAN1->TEST |= FDCAN_TEST_LBCK;
        }
            break;
        case FDCAN_MODE_INTERNAL_LOOPBACK : {
            FDCAN1->CCCR |= FDCAN_CCCR_MON;
            FDCAN1->CCCR |= FDCAN_CCCR_TEST;
            FDCAN1->TEST |= FDCAN_TEST_LBCK;
        }
            break;
        default :
            break;
    }

    if(config->fdcan_rx_fifo_mode == FDCAN_FIFO_MODE_BLOCKING){
        FDCAN1->RXGFC &= ~FDCAN_RXGFC_F0OM;
    }
    else{
        FDCAN1->RXGFC |= FDCAN_RXGFC_F0OM;
    }

    FDCAN1->CCCR |= FDCAN_CCCR_BRSE; //set bit rate switch mode
    FDCAN1->CCCR &= ~FDCAN_CCCR_DAR; //make sure Disable Automatic Retransmission is off
    FDCAN1->CCCR &= ~FDCAN_CCCR_CSR; //clear power down mode bit 
    FDCAN1->TSCC &= ~FDCAN_TSCC_TSS; //clear timestamp generation bit (for now)
    FDCAN1->TOCC &= ~FDCAN_TOCC_ETOC; //clear ETOC (time counter enable bit)
    FDCAN1->TXBC |= FDCAN_TXBC_TFQM; //setting Tx queue mode instead of TX FIFO mode. Reads ID's

    rx_head = 0U;
    rx_tail = 0U;
    rx_overflow = 0U;
    FDCAN1->IR = FDCAN_IR_RF0N;          //clear any stale "new message" flag
    FDCAN1->IE |= FDCAN_IE_RF0NE;        //interrupt on new message in Rx FIFO 0
    FDCAN1->ILE |= FDCAN_ILE_EINT0;      //enable interrupt line 0 (Rx FIFO 0 group is on line 0 after reset, ILS = 0)
    NVIC_EnableIRQ(FDCAN1_IT0_IRQn);

    FDCAN1->CCCR &= ~FDCAN_CCCR_INIT; 
    fdcan_status = FDCAN_TimeoutError(false);
    if(fdcan_status == FDCAN_OK){
        initialized = true;
    }

    return fdcan_status;
}

Fdcan_Status_t FDCAN_Time_Init(Fdcan_Time_Config_t *time_config){ 
    if(time_config == NULL){
        static Fdcan_Time_Config_t default_time_config = (Fdcan_Time_Config_t)FDCAN_TIME_CONFIG_DEFAULT();
        time_config = &default_time_config;
    }

    if(time_config->nominal_sjw > time_config->nominal_tseg2 || time_config->data_sjw > time_config->data_tseg2){
        return FDCAN_INVALID_PARAM;
    }
    
    uint32_t tdco = time_config->data_prescaler * time_config->data_tseg1;
    if(tdco > 127){
        return FDCAN_INVALID_PARAM;
    }

    if(!(in_range(time_config->nominal_prescaler, 512U, 1U) &&
        in_range(time_config->nominal_sjw, 128U, 1U) &&
        in_range(time_config->nominal_tseg1, 256U, 1U) &&
        in_range(time_config->nominal_tseg2, 128U, 1U) &&
        in_range(time_config->data_prescaler, 32U, 1U) &&
        in_range(time_config->data_sjw, 16U, 1U) &&
        in_range(time_config->data_tseg1, 32U, 1U) &&
        in_range(time_config->data_tseg2, 16U, 1U))) {
        return FDCAN_INVALID_PARAM;
    }

    FDCAN1->CCCR |= FDCAN_CCCR_INIT;

    Fdcan_Status_t fdcan_status = FDCAN_OK;
    fdcan_status = FDCAN_TimeoutError(true);
    if(fdcan_status != FDCAN_OK){
        return fdcan_status;
    }

    FDCAN1->CCCR |= FDCAN_CCCR_CCE;

    FDCAN1->TDCR = tdco << 0x8U;
    FDCAN1->DBTP |= FDCAN_DBTP_TDC;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NSJW;
    FDCAN1->NBTP |= ((time_config->nominal_sjw - 1U) & 0x7FU) << 25;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NBRP; 
    FDCAN1->NBTP |= ((time_config->nominal_prescaler - 1U) & 0x1FFU) << 16;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NTSEG1;
    FDCAN1->NBTP |= ((time_config->nominal_tseg1 - 1U) & 0xFFU) << 8;

    FDCAN1->NBTP &= ~FDCAN_NBTP_NTSEG2;
    FDCAN1->NBTP |= ((time_config->nominal_tseg2 - 1U) & 0x7FU);

    FDCAN1->DBTP &= ~FDCAN_DBTP_DBRP; 
    FDCAN1->DBTP |= ((time_config->data_prescaler - 1U) & 0x1FU) << 16;

    FDCAN1->DBTP &= ~FDCAN_DBTP_DTSEG1;
    FDCAN1->DBTP |= ((time_config->data_tseg1 - 1U) & 0x1FU) << 8;

    FDCAN1->DBTP &= ~FDCAN_DBTP_DTSEG2;
    FDCAN1->DBTP |= ((time_config->data_tseg2 - 1U) & 0xFU) << 4;

    FDCAN1->DBTP &= ~FDCAN_DBTP_DSJW;
    FDCAN1->DBTP |= ((time_config->data_sjw - 1U) & 0xFU);

    if(initialized){
        FDCAN1->CCCR &= ~FDCAN_CCCR_INIT;
        fdcan_status = FDCAN_TimeoutError(false);
    }

    return fdcan_status;
}

uint8_t FDCAN_GetRxErrorCount(){
    return (FDCAN1->ECR & FDCAN_ECR_REC) >> FDCAN_ECR_REC_Pos;
}

uint8_t FDCAN_GetTxErrorCount(){
    return (FDCAN1->ECR & FDCAN_ECR_TEC) >> FDCAN_ECR_TEC_Pos;
}

Fdcan_Diagnostics_t FDCAN_Diagnostics(){
    uint32_t current_psr = FDCAN1->PSR;
    Fdcan_Diagnostics_t fdcan_diagnostics  = {
        FDCAN_ErrorPassive(current_psr),
        FDCAN_BusOffError(current_psr),
        FDCAN_GetLastDataErrorCode(current_psr)
    };

    return fdcan_diagnostics;
}

char* FDCAN_GetLastDataErrorCodeString(uint8_t error_code){
    switch(error_code) {
        case 0b000 : return "No error";
        case 0b001 : return "Stuff error";
        case 0b010 : return "Form error";
        case 0b011 : return "Ack error";
        case 0b100 : return "Bit1 error";
        case 0b101 : return "Bit0 error";
        case 0b110 : return "CRC error";
        case 0b111 : return "No change";
        default : return "Error code did not match any LEC errors";
    }
}

Fdcan_Status_t FDCAN_TimeoutError(bool want_set){
    uint32_t start_time = Board_GetTick();

    while((FDCAN1->CCCR & FDCAN_CCCR_INIT) == !want_set){
        if(Board_GetTick() - start_time >= FDCAN_INIT_TIMEOUT_MS){
            return FDCAN_TIMEOUT;
        }
    }
    return FDCAN_OK;
}

/*
Decodes one raw Rx element (8 byte header + payload, copied into the RAM ring by the ISR) into rx_frame.
*/
static void FDCAN_CopyRxElement(const volatile uint32_t *rx_element, Fdcan_Frame_t *rx_frame){
    /*an rx element is made up of 8 bytes of header information and 64 bytes of actual data*/
    const uint32_t word0 = *rx_element; 
    const uint32_t word1 = *(rx_element + 1U);
    volatile const uint8_t *data_bytes = (const volatile uint8_t*)(rx_element + 2U);
    
    uint8_t xtd = (word0 >> 30) & 0x1U;
    rx_frame->id = xtd ? word0 & 0x1FFFFFFFU : (word0 >> 18) & 0x7FFU; //29 bit id : 11 bit id

    uint32_t flags0 = (word0 >> 29U) & 0x7U;

    uint32_t flags1 = (((word1 >> 20U) & 0x3U) | ((word1 >> 29U) & 0x4U));
    rx_frame->flags = flags0 | (flags1 << 3U);
    
    uint8_t dlc = (word1 >> 16U) & 0xFU;
    static const uint8_t dlc_to_length[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
    rx_frame->len = dlc_to_length[dlc];

    uint32_t complete_words = (uint32_t)(rx_frame->len / 4);
    uint32_t remaining_bytes = rx_frame->len % 4U;

    for(uint32_t i = 0; i < complete_words; i++){ //transfer data in bytes into data buffer one word at a time
        __UNALIGNED_UINT32_WRITE(&rx_frame->data[i * 4U], *(uint32_t*)data_bytes);
        data_bytes += 4;
    }

    if(remaining_bytes > 0){
        uint8_t *b = &rx_frame->data[complete_words * 4U];
        for(uint32_t i = 0; i < remaining_bytes; i++){
            b[i] = *data_bytes;
            data_bytes++;
        }
        complete_words++;
    }
}

/*
Rx FIFO 0 "new message" ISR. Drains every element in the 3 deep hardware FIFO into the RAM ring, so a
slow main loop no longer loses frames once 3 are waiting. Must be named exactly this to replace the weak
handler in the startup file's vector table.
*/
void FDCAN1_IT0_IRQHandler(void){
    FDCAN1->IR = FDCAN_IR_RF0N; //clear first: a frame landing during the drain sets it again and re-triggers the ISR

    uint32_t rxf0s;
    while(((rxf0s = FDCAN1->RXF0S) & FDCAN_RXF0S_F0FL) != 0U){
        uint32_t get_index = (rxf0s & FDCAN_RXF0S_F0GI) >> FDCAN_RXF0S_F0GI_Pos;
        uint32_t head = rx_head;

        if(head - rx_tail < FDCAN_RX_RING_SIZE){ //free-running indexes: difference = frames currently stored
            const volatile uint32_t *rx_element = (const volatile uint32_t*)(RX_FIFO_START_ADDRESS + get_index * FDCAN_ELEMENT_SIZE);
            uint32_t *slot = rx_ring[head & (FDCAN_RX_RING_SIZE - 1U)]; //power of 2 size: & is a fast modulo
            uint32_t word1 = rx_element[1];
            uint32_t n_words = 2U + (((uint32_t)rx_dlc_to_length[(word1 >> 16U) & 0xFU] + 3U) / 4U); //header + payload only

            slot[0] = rx_element[0];
            slot[1] = word1;
            for(uint32_t i = 2U; i < n_words; i++){
                slot[i] = rx_element[i];
            }
            rx_head = head + 1U; //publish the slot only after it is fully written
        }
        else{
            rx_overflow++;
        }

        FDCAN1->RXF0A = get_index; //acknowledge: frees the hardware FIFO slot
    }
}

Fdcan_Status_t FDCAN_ReadRxMessage(Fdcan_Frame_t *rx_frame){
    uint32_t tail = rx_tail;
    if(tail == rx_head){
        return FDCAN_RX_FIFO_EMPTY;
    }

    FDCAN_CopyRxElement(rx_ring[tail & (FDCAN_RX_RING_SIZE - 1U)], rx_frame); //same decode as polling, from RAM instead of the peripheral bus

    rx_tail = tail + 1U; //release the slot only after it was copied out
    return FDCAN_OK;
}

uint32_t FDCAN_GetRxOverflowCount(void){
    return rx_overflow;
}

Fdcan_Status_t FDCAN_SendTxMessage(Fdcan_Frame_t *tx_frame){
    if(!(FDCAN1->TXFQS & FDCAN_TXFQS_TFQF)){ //make sure TX FIFO is not full
        uint8_t put_index = (uint8_t)((FDCAN1->TXFQS & FDCAN_TXFQS_TFQPI) >> FDCAN_TXFQS_TFQPI_Pos);
        volatile uint32_t *put_address = (uint32_t*)(TX_FIFO_START_ADDRESS + put_index * FDCAN_ELEMENT_SIZE);  
        volatile uint32_t *word0_address = put_address;
        volatile uint32_t *word1_address = put_address + 1U;
        volatile uint32_t *word_data_address = put_address + 2U;

        uint8_t rtr = 0x0U;
        uint8_t xtd = 0x0U; //dont need more for now
        uint32_t esi = 0x0U; //hardware writes to this based on error passive flag
        uint32_t brs = 0x1U;
        uint32_t fdf = 0x1U;
        uint32_t efc = 0x1U; 

        if(tx_frame->len > 64U){
            return FDCAN_INVALID_PARAM;
        }
        static const uint8_t length_to_dlc[65] = {
            0, 1, 2, 3, 4, 5, 6, 7, 8,                          /* len 0..8   */
            9, 9, 9, 9,                                         /* len 9..12  -> 12 B */
            10, 10, 10, 10,                                     /* len 13..16 -> 16 B */
            11, 11, 11, 11,                                     /* len 17..20 -> 20 B */
            12, 12, 12, 12,                                     /* len 21..24 -> 24 B */
            13, 13, 13, 13, 13, 13, 13, 13,                     /* len 25..32 -> 32 B */
            14, 14, 14, 14, 14, 14, 14, 14,
            14, 14, 14, 14, 14, 14, 14, 14,                     /* len 33..48 -> 48 B */
            15, 15, 15, 15, 15, 15, 15, 15,
            15, 15, 15, 15, 15, 15, 15, 15                      /* len 49..64 -> 64 B */
        };

        uint8_t dlc = length_to_dlc[tx_frame->len];
        static const uint8_t dlc_to_length[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
        uint8_t dlc_length = dlc_to_length[dlc];

        if(!xtd && (tx_frame->id > 0x7FFU)){
            return FDCAN_INVALID_PARAM;
        }

        uint32_t word0 = (xtd ? (tx_frame->id & 0x1FFFFFFFU) : (tx_frame->id & 0x7FFU) << 18U) | //bit shift an id of 11 bits
                            (rtr << 29U) | 
                            (xtd << 30U) | 
                            (esi << 31U);

        uint32_t word1 =  ((uint32_t)dlc << 16U) | 
                            (brs << 20U) | 
                            (fdf << 21U) | 
                            (efc << 23U); 

        *word0_address = word0;
        *word1_address = word1;
        uint32_t word_data_offset = 0U;

        uint8_t complete_words = (uint8_t)tx_frame->len / 4;
        uint8_t bytes_in_incomplete_word = tx_frame->len % 4;

        for(int i = 0; i < complete_words; i++){
            *word_data_address = __UNALIGNED_UINT32_READ(&tx_frame->data[i * 4U]);
            word_data_address++;
        }
       
        if(bytes_in_incomplete_word > 0){
            uint8_t *b = &tx_frame->data[complete_words*4];
            uint32_t word = 0U;
            for(int i = 0; i < bytes_in_incomplete_word; i++){
                word |= (uint32_t)(b[i]) << i*8U;
            }
            *word_data_address = word;
            word_data_address++;
        }

        uint8_t remaining_words = ((dlc_length + 3U) / 4) - complete_words - ((bytes_in_incomplete_word > 0) ? 1 : 0);

        for(int i = 0; i < remaining_words; i++){
            *word_data_address = 0U;
            word_data_address++;
        }


        FDCAN1->TXBAR = 0x1U << put_index; //setting the txbar bar bit where the index of bit set = put_index

        return FDCAN_OK;;
    }

    return FDCAN_TX_FIFO_FULL;
}