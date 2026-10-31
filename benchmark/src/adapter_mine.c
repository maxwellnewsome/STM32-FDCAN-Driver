/* Adapter for the original driver (lib/fdcan_driver) and the optimized copy (lib/fdcan_driver_opt, -DBENCH_OPT). */
#include <stdio.h>
#include <string.h>
#include "bench.h"
#ifdef BENCH_OPT
#include "fdcan_driver_opt.h"
#else
#include "fdcan_driver.h"
#endif
#include "stm32g474xx.h"

volatile uint32_t g_isr_enter, g_isr_ready, g_isr_exit;

static Fdcan_Frame_t tx_frame;
static Fdcan_Frame_t rx_frame;

static int map(Fdcan_Status_t s){
    if(s == FDCAN_OK) return BENCH_OK;
    if(s == FDCAN_RX_FIFO_EMPTY) return BENCH_EMPTY;
    return BENCH_ERR;
}

int adp_init(uint32_t *cycles){
    Fdcan_Config_t config = {0};
    config.fdcan_mode = FDCAN_MODE_INTERNAL_LOOPBACK;
    config.fdcan_rx_fifo_mode = FDCAN_FIFO_MODE_BLOCKING;
    config.fdcan_time_config = NULL;

    uint32_t t0 = cyc();
    Fdcan_Status_t s = FDCAN_Init(&config);
    uint32_t t1 = cyc();
    *cycles = t1 - t0;
    return map(s);
}

int adp_send(uint32_t id, const uint8_t *data, uint8_t len, uint32_t *cycles){
    tx_frame.id = id;
    tx_frame.len = len;
    memcpy(tx_frame.data, data, len);

    GPIO_HI(5);
    uint32_t t0 = cyc();
    Fdcan_Status_t s = FDCAN_SendTxMessage(&tx_frame);
    uint32_t t1 = cyc();
    GPIO_LO(5);
    *cycles = t1 - t0;
    return map(s);
}

int adp_read(uint32_t *id, uint8_t *data, uint8_t *len, uint32_t *cycles){
    GPIO_HI(6);
    uint32_t t0 = cyc();
    Fdcan_Status_t s = FDCAN_ReadRxMessage(&rx_frame);
    uint32_t t1 = cyc();
    GPIO_LO(6);
    *cycles = t1 - t0;
    if(s == FDCAN_OK){
        *id = rx_frame.id;
        *len = rx_frame.len;
        memcpy(data, rx_frame.data, rx_frame.len);
    }
    return map(s);
}

void adp_diag(void (*print)(const char *)){
    char buf[96];
    Fdcan_Diagnostics_t d = FDCAN_Diagnostics();
    snprintf(buf, sizeof buf, "diag: tec=%u rec=%u ep=%u bo=%u lec=%u (%s)\r\n",
             FDCAN_GetTxErrorCount(), FDCAN_GetRxErrorCount(), d.error_passive, d.bus_off,
             d.last_error_code, FDCAN_GetLastDataErrorCodeString(d.last_error_code));
    print(buf);
}

#ifdef FDCAN_ISR_TRACE
/* Called by the optimized driver's ISR. For this driver "frame ready" == ISR exit (ring slot filled). */
void FDCAN_IsrTraceEnter(void){ g_isr_enter = cyc(); GPIO_HI(7); }
void FDCAN_IsrTraceExit(void){ g_isr_ready = g_isr_exit = cyc(); GPIO_LO(7); }

void adp_isr_arm(void){ NVIC_DisableIRQ(FDCAN1_IT0_IRQn); } //driver already enabled IE/ILE in FDCAN_Init

int adp_isr_fetch(uint32_t *id, uint8_t *data, uint8_t *len){
    uint32_t c;
    return adp_read(id, data, len, &c);
}
#else
void adp_isr_arm(void){}
int adp_isr_fetch(uint32_t *id, uint8_t *data, uint8_t *len){ (void)id; (void)data; (void)len; return BENCH_ERR; }
#endif
