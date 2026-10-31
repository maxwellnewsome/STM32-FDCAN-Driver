/*
Optimized copy of fdcan_driver.c. Same functions, same API, same behaviour.
Every change from the original is marked with an OPT: comment.
*/
#include "fdcan_driver_opt.h"
#include "stm32g474xx.h"
#include "board.h"

static bool initialized = false;

static const uint8_t dlc_to_length[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64}; //OPT: one shared table instead of a copy in send and read

#ifdef FDCAN_RX_USE_ISR
static uint32_t rx_ring[FDCAN_RX_RING_SIZE][FDCAN_ELEMENT_SIZE / 4U]; //raw message RAM elements (word aligned), decoded on read
static volatile uint32_t rx_head = 0U; //written by ISR only
static volatile uint32_t rx_tail = 0U; //written by FDCAN_ReadRxMessage only
static volatile uint32_t rx_overflow = 0U;
#endif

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

/*
OPT: header decode + payload copy pulled out so the polling read and the ISR share it.
Payload is copied one 32 bit word at a time (message RAM sits on APB, so every access costs bus cycles)
instead of one byte at a time. rx_frame->data is at offset 9 in the struct, so the store is unaligned;
Cortex-M4 handles unaligned STR in hardware.
*/
static inline void FDCAN_CopyRxElement(const volatile uint32_t *rx_element, Fdcan_Frame_t *rx_frame){
    const uint32_t word0 = rx_element[0];
    const uint32_t word1 = rx_element[1];
    const volatile uint32_t *data_words = rx_element + 2U;

    uint8_t xtd = (word0 >> 30) & 0x1U;
    rx_frame->id = xtd ? word0 & 0x1FFFFFFFU : (word0 >> 18) & 0x7FFU; //29 bit id : 11 bit id

    uint32_t flags0 = (word0 >> 29U) & 0x7U;
    uint32_t flags1 = (((word1 >> 20U) & 0x3U) | ((word1 >> 29U) & 0x4U));
    rx_frame->flags = flags0 | (flags1 << 3U);

    uint32_t len = dlc_to_length[(word1 >> 16U) & 0xFU];
    rx_frame->len = (uint8_t)len;

    uint8_t *dst = rx_frame->data;
    uint32_t full_words = len >> 2U;
    for(uint32_t i = 0; i < full_words; i++){
        __UNALIGNED_UINT32_WRITE(dst, data_words[i]);
        dst += 4U;
    }

    uint32_t remaining = len & 0x3U; //only lengths 1-3 and 5-7 end mid word. Write exactly len bytes like the original
    if(remaining){
        uint32_t last_word = data_words[full_words];
        do{
            *dst++ = (uint8_t)last_word;
            last_word >>= 8U;
        } while(--remaining);
    }
}

Fdcan_Status_t FDCAN_Init(Fdcan_Config_t *config){
    FDCAN1->CCCR |= FDCAN_CCCR_INIT;

    initialized = false;
    Fdcan_Status_t fdcan_status = FDCAN_TimeoutError(true);
    if(fdcan_status != FDCAN_OK){
        return fdcan_status;
    }

    FDCAN1->CCCR |= FDCAN_CCCR_CCE; //set configuration change enable bit
    FDCAN1->CCCR |= FDCAN_CCCR_FDOE; //set to CAN FD operating mode. Must stay a separate write: FDOE is only writable once CCE is already 1

    fdcan_status = FDCAN_Time_Init(config->fdcan_time_config);

    if(fdcan_status != FDCAN_OK){
        return fdcan_status;
    }

    /*
    OPT: build CCCR in a local and write it once. The original did 8 separate read-modify-writes
    (ASM, MON, TEST clear, mode bits, BRSE, DAR, CSR). TEST is set in CCCR before TEST->LBCK is written, as required.
    */
    uint32_t cccr = FDCAN1->CCCR & ~(FDCAN_CCCR_ASM | FDCAN_CCCR_MON | FDCAN_CCCR_TEST | FDCAN_CCCR_DAR | FDCAN_CCCR_CSR);
    cccr |= FDCAN_CCCR_BRSE; //set bit rate switch mode

    switch(config->fdcan_mode){
        case FDCAN_MODE_RESTRICTED : cccr |= FDCAN_CCCR_ASM;
            break;
        case FDCAN_MODE_BUS_MONITORING : cccr |= FDCAN_CCCR_MON;
            break;
        case FDCAN_MODE_EXTERNAL_LOOPBACK : cccr |= FDCAN_CCCR_TEST;
            break;
        case FDCAN_MODE_INTERNAL_LOOPBACK : cccr |= FDCAN_CCCR_MON | FDCAN_CCCR_TEST;
            break;
        default :
            break;
    }
    FDCAN1->CCCR = cccr;

    if(config->fdcan_mode == FDCAN_MODE_EXTERNAL_LOOPBACK || config->fdcan_mode == FDCAN_MODE_INTERNAL_LOOPBACK){
        FDCAN1->TEST |= FDCAN_TEST_LBCK;
    }

    if(config->fdcan_rx_fifo_mode == FDCAN_FIFO_MODE_BLOCKING){
        FDCAN1->RXGFC &= ~FDCAN_RXGFC_F0OM;
    }
    else{
        FDCAN1->RXGFC |= FDCAN_RXGFC_F0OM;
    }

    FDCAN1->TSCC &= ~FDCAN_TSCC_TSS; //clear timestamp generation bit (for now)
    FDCAN1->TOCC &= ~FDCAN_TOCC_ETOC; //clear ETOC (time counter enable bit)
    FDCAN1->TXBC |= FDCAN_TXBC_TFQM; //setting Tx queue mode instead of TX FIFO mode. Reads ID's

#ifdef FDCAN_RX_USE_ISR
    /*
    OPT: interrupt on "new message in Rx FIFO 0", routed to interrupt line 0 (ILS RXFIFO0 bit = 0 after reset)
    */
    rx_head = 0U;
    rx_tail = 0U;
    rx_overflow = 0U;
    FDCAN1->IE |= FDCAN_IE_RF0NE;
    FDCAN1->ILE |= FDCAN_ILE_EINT0;
    NVIC_EnableIRQ(FDCAN1_IT0_IRQn);
#endif

    FDCAN1->CCCR &= ~FDCAN_CCCR_INIT;
    fdcan_status = FDCAN_TimeoutError(false);
    if(fdcan_status == FDCAN_OK){
        initialized = true;
    }

    return fdcan_status;
}

Fdcan_Status_t FDCAN_Time_Init(Fdcan_Time_Config_t *time_config){
    if(time_config == NULL){
        static const Fdcan_Time_Config_t default_time_config = (Fdcan_Time_Config_t)FDCAN_TIME_CONFIG_DEFAULT(); //OPT: const, lives in flash only instead of flash + RAM
        time_config = (Fdcan_Time_Config_t *)&default_time_config;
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

    /*
    OPT: every field of NBTP and DBTP is set here, so write each register once
    instead of 8 and 9 read-modify-writes. Same values as the original.
    */
    FDCAN1->NBTP = (((time_config->nominal_sjw - 1U) & 0x7FU) << 25) |
                   (((time_config->nominal_prescaler - 1U) & 0x1FFU) << 16) |
                   (((time_config->nominal_tseg1 - 1U) & 0xFFU) << 8) |
                   ((time_config->nominal_tseg2 - 1U) & 0x7FU);

    FDCAN1->DBTP = FDCAN_DBTP_TDC |
                   (((time_config->data_prescaler - 1U) & 0x1FU) << 16) |
                   (((time_config->data_tseg1 - 1U) & 0x1FU) << 8) |
                   (((time_config->data_tseg2 - 1U) & 0xFU) << 4) |
                   ((time_config->data_sjw - 1U) & 0xFU);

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

uint32_t FDCAN_GetRxOverflowCount(void){
#ifdef FDCAN_RX_USE_ISR
    return rx_overflow;
#else
    return 0U;
#endif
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

#ifdef FDCAN_RX_USE_ISR
/*
OPT: Rx FIFO 0 new message ISR. Drains every element in the hardware FIFO into the ring so a
slow main loop cannot lose frames to the 3 deep hardware FIFO.
*/
void FDCAN1_IT0_IRQHandler(void){
    FDCAN_ISR_TRACE_ENTER();
    FDCAN1->IR = FDCAN_IR_RF0N; //clear first, so a frame landing during the drain re-triggers the ISR

    uint32_t rxf0s;
    while(((rxf0s = FDCAN1->RXF0S) & FDCAN_RXF0S_F0FL) != 0U){
        uint32_t get_index = (rxf0s & FDCAN_RXF0S_F0GI) >> FDCAN_RXF0S_F0GI_Pos;
        uint32_t head = rx_head;

        if(head - rx_tail < FDCAN_RX_RING_SIZE){
            const volatile uint32_t *rx_element = (const volatile uint32_t*)(RX_FIFO_START_ADDRESS + get_index * FDCAN_ELEMENT_SIZE);
            uint32_t *slot = rx_ring[head & (FDCAN_RX_RING_SIZE - 1U)];
            uint32_t word1 = rx_element[1];
            uint32_t n_words = 2U + (((uint32_t)dlc_to_length[(word1 >> 16U) & 0xFU] + 3U) >> 2U); //header + payload only
            slot[0] = rx_element[0];
            slot[1] = word1;
            for(uint32_t i = 2U; i < n_words; i++){
                slot[i] = rx_element[i];
            }
            rx_head = head + 1U;
        }
        else{
            rx_overflow++;
        }

        FDCAN1->RXF0A = get_index; //acknowledge that a value was read from RX FIFO 0
    }
    FDCAN_ISR_TRACE_EXIT();
}

Fdcan_Status_t FDCAN_ReadRxMessage(Fdcan_Frame_t *rx_frame){
    uint32_t tail = rx_tail;
    if(tail == rx_head){
        return FDCAN_RX_FIFO_EMPTY;
    }

    FDCAN_CopyRxElement(rx_ring[tail & (FDCAN_RX_RING_SIZE - 1U)], rx_frame); //same decode as polling, but from SRAM instead of APB

    rx_tail = tail + 1U; //release the slot only after it was copied out
    return FDCAN_OK;
}
#else
Fdcan_Status_t FDCAN_ReadRxMessage(Fdcan_Frame_t *rx_frame){
    uint32_t rxf0s = FDCAN1->RXF0S; //OPT: read the status register once instead of twice
    if((rxf0s & FDCAN_RXF0S_F0FL) != 0U){ //rx fifo 0 status register, making sure Rx FIFO 0 is not empty
        uint32_t get_index = (rxf0s & FDCAN_RXF0S_F0GI) >> FDCAN_RXF0S_F0GI_Pos;
        const volatile uint32_t *rx_element = (const volatile uint32_t*)(RX_FIFO_START_ADDRESS + get_index * FDCAN_ELEMENT_SIZE);

        FDCAN_CopyRxElement(rx_element, rx_frame);

        FDCAN1->RXF0A = get_index; //acknowledge that a value was read from RX FIFO 0
        return FDCAN_OK;
    }
    else{
        return FDCAN_RX_FIFO_EMPTY;
    }
}
#endif

Fdcan_Status_t FDCAN_SendTxMessage(Fdcan_Frame_t *tx_frame){
    uint32_t txfqs = FDCAN1->TXFQS; //OPT: read the status register once instead of twice
    if(!(txfqs & FDCAN_TXFQS_TFQF)){ //make sure TX FIFO is not full
        uint32_t len = tx_frame->len;

        if(len > 64U){
            return FDCAN_INVALID_PARAM;
        }

        uint8_t xtd = 0x0U; //dont need more for now

        if(!xtd && (tx_frame->id > 0x7FFU)){
            return FDCAN_INVALID_PARAM;
        }

        uint32_t put_index = (txfqs & FDCAN_TXFQS_TFQPI) >> FDCAN_TXFQS_TFQPI_Pos;
        volatile uint32_t *put_address = (volatile uint32_t*)(TX_FIFO_START_ADDRESS + put_index * FDCAN_ELEMENT_SIZE);
        volatile uint32_t *word_data_address = put_address + 2U;

        uint8_t rtr = 0x0U;
        uint32_t esi = 0x0U; //hardware writes to this based on error passive flag
        uint32_t brs = 0x1U;
        uint32_t fdf = 0x1U;
        uint32_t efc = 0x1U;

        /*
        OPT: one table load for length -> DLC instead of scanning dlc_to_length with a loop (up to 16 iterations).
        65 bytes of flash, no branches.
        */
        static const uint8_t length_to_dlc[65] = {
            0,1,2,3,4,5,6,7,8,                  //0-8
            9,9,9,9, 10,10,10,10, 11,11,11,11,  //9-20
            12,12,12,12,                        //21-24
            13,13,13,13,13,13,13,13,            //25-32
            14,14,14,14,14,14,14,14,14,14,14,14,14,14,14,14, //33-48
            15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15  //49-64
        };
        uint32_t dlc = length_to_dlc[len];
        uint32_t dlc_words = ((uint32_t)dlc_to_length[dlc] + 3U) >> 2U;

        uint32_t word0 = (xtd ? (tx_frame->id & 0x1FFFFFFFU) : (tx_frame->id & 0x7FFU) << 18U) | //bit shift an id of 11 bits
                            ((uint32_t)rtr << 29U) |
                            ((uint32_t)xtd << 30U) |
                            (esi << 31U);

        uint32_t word1 =  (dlc << 16U) |
                            (brs << 20U) |
                            (fdf << 21U) |
                            (efc << 23U);

        put_address[0] = word0;
        put_address[1] = word1;

        /*
        OPT: whole words straight from the frame (unaligned load, data[] is at offset 9), the last partial
        word masked, then zero padding up to the DLC length. Replaces the nested byte loop + need_padding flag.
        Same bytes land in message RAM as the original.
        */
        const uint8_t *src = tx_frame->data;
        uint32_t full_words = len >> 2U;
        uint32_t w = 0U;
        for(; w < full_words; w++){
            word_data_address[w] = __UNALIGNED_UINT32_READ(src + (w << 2U));
        }

        uint32_t remaining = len & 0x3U;
        if(remaining){ //len <= 63 here so the 4 byte load stays inside data[64]
            word_data_address[w] = __UNALIGNED_UINT32_READ(src + (w << 2U)) & (0xFFFFFFFFU >> ((4U - remaining) << 3U));
            w++;
        }

        for(; w < dlc_words; w++){
            word_data_address[w] = 0U;
        }

        FDCAN1->TXBAR = 0x1U << put_index; //setting the txbar bar bit where the index of bit set = put_index

        return FDCAN_OK;
    }

    return FDCAN_TX_FIFO_FULL;
}
