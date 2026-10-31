/*
Benchmark harness, identical for every driver. Results go out LPUART1 (PA2 -> ST-LINK VCP, 115200 8N1).
Send 'g' to start a run. Output ends with "#END".
*/
#include <stdio.h>
#include <string.h>
#include "bench.h"
#include "board.h"
#include "stm32g474xx.h"

#ifndef BENCH_NAME
#define BENCH_NAME "unknown"
#endif

#define N_ITER 64U
#define CPU_HZ 80000000UL

static void uart_init(void){
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR2 |= RCC_APB1ENR2_LPUART1EN;
    (void)RCC->APB1ENR2;

    /* PA2 = LPUART1_TX, PA3 = LPUART1_RX, AF12. PA5/6/7 = timing outputs */
    GPIOA->MODER = (GPIOA->MODER & ~(0xFFUL << 4) & ~(0x3FUL << 10)) | (0xAUL << 4) | (0x15UL << 10);
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(0xFFUL << 8)) | (0xCCUL << 8);
    GPIOA->OSPEEDR |= (0x3FUL << 10); //very high speed for the timing pins
    GPIOA->BSRR = (0x7UL << 21);       //5,6,7 low

    LPUART1->BRR = (256ULL * CPU_HZ + 57600U) / 115200U;
    LPUART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

static void uart_putc(char c){
    while(!(LPUART1->ISR & USART_ISR_TXE_TXFNF)) {}
    LPUART1->TDR = (uint8_t)c;
}

static void print(const char *s){
    while(*s) uart_putc(*s++);
}

static char uart_getc(void){
    while(!(LPUART1->ISR & USART_ISR_RXNE_RXFNE)) {
        if(LPUART1->ISR & USART_ISR_ORE) LPUART1->ICR = USART_ICR_ORECF;
    }
    return (char)LPUART1->RDR;
}

static void dwt_init(void){
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static int timed_out(uint32_t start, uint32_t ms){
    return (cyc() - start) > ms * (CPU_HZ / 1000U);
}

/* ---------------- stats ---------------- */
typedef struct { uint32_t v[N_ITER]; uint32_t n; } samples_t;

static void s_add(samples_t *s, uint32_t x){ if(s->n < N_ITER) s->v[s->n++] = x; }

static void s_sort(samples_t *s){
    for(uint32_t i = 1; i < s->n; i++){
        uint32_t k = s->v[i]; int32_t j = (int32_t)i - 1;
        while(j >= 0 && s->v[j] > k){ s->v[j + 1] = s->v[j]; j--; }
        s->v[j + 1] = k;
    }
}

static void s_fmt(samples_t *s, uint32_t overhead, char *out, size_t sz){
    if(s->n == 0){ snprintf(out, sz, "-,-,-"); return; }
    s_sort(s);
    uint32_t mn = s->v[0], md = s->v[s->n / 2], mx = s->v[s->n - 1];
    mn = mn > overhead ? mn - overhead : 0;
    md = md > overhead ? md - overhead : 0;
    mx = mx > overhead ? mx - overhead : 0;
    snprintf(out, sz, "%lu,%lu,%lu", mn, md, mx);
}

static const uint8_t dlc_to_len[16] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
static uint8_t expect_len(uint8_t len){
    for(uint32_t i = 0; i < 16U; i++) if(dlc_to_len[i] >= len) return dlc_to_len[i];
    return 0;
}

static void make_frame(uint32_t iter, uint8_t len, uint32_t *id, uint8_t *data){
    *id = (iter * 37U + len * 11U) & 0x7FFU;
    for(uint32_t i = 0; i < 64U; i++) data[i] = (uint8_t)(iter * 7U + i * 13U + len + 1U);
}

static int check_frame(uint32_t id, const uint8_t *data, uint8_t len,
                       uint32_t rid, const uint8_t *rdata, uint8_t rlen){
    if(rid != id) return 0;
    if(rlen != expect_len(len)) return 0;
    if(memcmp(rdata, data, len) != 0) return 0;
    for(uint32_t i = len; i < rlen; i++) if(rdata[i] != 0) return 0; //padding must be zero
    return 1;
}

static uint32_t measure_overhead(void){
    uint32_t best = 0xFFFFFFFFU;
    for(int i = 0; i < 32; i++){
        uint32_t t0 = cyc();
        uint32_t t1 = cyc();
        if(t1 - t0 < best) best = t1 - t0;
    }
    return best;
}

/* ---------------- tests ---------------- */
static const uint8_t lens[] = {0, 1, 8, 12, 13, 32, 63, 64};

static void test_send_read(uint32_t ovh){
    char line[160], a[40], b[40], c[40];
    print("#SENDREAD len,send_min,send_med,send_max,read_min,read_med,read_max,readempty_min,readempty_med,readempty_max,errors\r\n");

    for(uint32_t li = 0; li < sizeof lens; li++){
        static samples_t ss, sr, se;
        memset(&ss, 0, sizeof ss); memset(&sr, 0, sizeof sr); memset(&se, 0, sizeof se);
        uint32_t errors = 0;
        uint8_t len = lens[li];

        for(uint32_t it = 0; it < N_ITER; it++){
            uint32_t id, cy, rid; uint8_t data[64], rdata[64], rlen;
            make_frame(it, len, &id, data);
            memset(rdata, 0xEE, sizeof rdata);

            if(adp_send(id, data, len, &cy) != BENCH_OK){ errors++; continue; }
            s_add(&ss, cy);

            int first = 1, st;
            uint32_t t = cyc();
            while((st = adp_read(&rid, rdata, &rlen, &cy)) == BENCH_EMPTY){
                if(first){ s_add(&se, cy); first = 0; }
                if(timed_out(t, 20)) break;
            }
            if(st != BENCH_OK){ errors++; continue; }
            s_add(&sr, cy);
            if(!check_frame(id, data, len, rid, rdata, rlen)) errors++;
        }
        s_fmt(&ss, ovh, a, sizeof a); s_fmt(&sr, ovh, b, sizeof b); s_fmt(&se, ovh, c, sizeof c);
        snprintf(line, sizeof line, "%u,%s,%s,%s,%lu\r\n", len, a, b, c, errors);
        print(line);
    }
}

/*
Burst: 6 frames go out while the main loop is "busy" for 5 ms, then the app drains Rx.
Hardware Rx FIFO 0 is 3 deep, so a polling driver can only ever see 3 of them.
*/
static void test_burst(void){
    char line[96];
    const uint32_t n_burst = 6U;
    uint32_t sent = 0, got = 0, bad = 0;

    for(uint32_t k = 0; k < n_burst; k++){
        uint32_t id, cy; uint8_t data[64];
        make_frame(100U + k, 8, &id, data);
        uint32_t t = cyc();
        while(adp_send(id, data, 8, &cy) != BENCH_OK){
            if(timed_out(t, 10)) break;
        }
        if(!timed_out(t, 10)) sent++;
    }
    uint32_t t = cyc();
    while(!timed_out(t, 5)) {} //application busy elsewhere

    for(;;){
        uint32_t rid, cy; uint8_t rdata[64], rlen;
        int st = adp_read(&rid, rdata, &rlen, &cy);
        if(st != BENCH_OK) break;
        got++;
        if(rlen != 8) bad++;
    }
    snprintf(line, sizeof line, "#BURST sent=%lu received=%lu bad=%lu\r\n", sent, got, bad);
    print(line);
}

#ifdef BENCH_ISR
static void test_isr(uint32_t ovh){
    char line[200], a[40], b[40], c[40], d[40];
    print("#ISR len,enter_min,enter_med,enter_max,ready_min,ready_med,ready_max,isrbody_min,isrbody_med,isrbody_max,total_min,total_med,total_max,errors\r\n");
    adp_isr_arm();

    static const uint8_t ilens[] = {8, 64};
    for(uint32_t li = 0; li < sizeof ilens; li++){
        static samples_t s_enter, s_ready, s_body, s_total;
        memset(&s_enter, 0, sizeof s_enter); memset(&s_ready, 0, sizeof s_ready);
        memset(&s_body, 0, sizeof s_body); memset(&s_total, 0, sizeof s_total);
        uint32_t errors = 0;
        uint8_t len = ilens[li];

        for(uint32_t it = 0; it < N_ITER; it++){
            uint32_t id, cy, rid; uint8_t data[64], rdata[64], rlen;
            make_frame(it, len, &id, data);

            NVIC_DisableIRQ(FDCAN1_IT0_IRQn);
            NVIC_ClearPendingIRQ(FDCAN1_IT0_IRQn);
            g_isr_enter = g_isr_ready = g_isr_exit = 0;

            if(adp_send(id, data, len, &cy) != BENCH_OK){ errors++; continue; }

            uint32_t t = cyc();
            while(!(FDCAN1->IR & FDCAN_IR_RF0N)){
                if(timed_out(t, 20)) break;
            }
            /* flag is set, interrupt is pending in the NVIC: let it in and time everything from here */
            uint32_t t_flag = cyc();
            NVIC_EnableIRQ(FDCAN1_IT0_IRQn);
            __DSB(); __ISB();
            uint32_t t_after = cyc();
            NVIC_DisableIRQ(FDCAN1_IT0_IRQn);

            if(g_isr_enter == 0 || g_isr_ready == 0){ errors++; continue; }
            s_add(&s_enter, g_isr_enter - t_flag - ovh);
            s_add(&s_ready, g_isr_ready - t_flag - ovh);
            s_add(&s_body, g_isr_exit - g_isr_enter - ovh);
            s_add(&s_total, t_after - t_flag - ovh);

            if(adp_isr_fetch(&rid, rdata, &rlen) != BENCH_OK || !check_frame(id, data, len, rid, rdata, rlen)) errors++;
        }
        s_fmt(&s_enter, 0, a, sizeof a); s_fmt(&s_ready, 0, b, sizeof b);
        s_fmt(&s_body, 0, c, sizeof c); s_fmt(&s_total, 0, d, sizeof d);
        snprintf(line, sizeof line, "%u,%s,%s,%s,%s,%lu\r\n", len, a, b, c, d, errors);
        print(line);
    }
    NVIC_EnableIRQ(FDCAN1_IT0_IRQn);
}
#endif

int main(void){
    Board_ClockInit();
    Board_TickInit();
    dwt_init();
#ifdef BENCH_PREFETCH
    FLASH->ACR |= FLASH_ACR_PRFTEN;
#endif
    uart_init();

    for(;;){
        while(uart_getc() != 'g') {}

        char line[128];
        snprintf(line, sizeof line, "#BEGIN %s SystemCoreClock=%lu\r\n", BENCH_NAME, SystemCoreClock);
        print(line);

        uint32_t ovh = measure_overhead();
        uint32_t init_cy;
        int st = adp_init(&init_cy);
        snprintf(line, sizeof line, "#INIT status=%d cycles=%lu overhead=%lu\r\n", st, init_cy, ovh);
        print(line);
        adp_diag(print);

        SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; //no 1 ms tick landing inside a measurement

#if defined(BENCH_ISR) && !defined(FDCAN_RX_USE_ISR)
        /* HAL ISR build: polling numbers come from the hal_* env; only run the ISR test here */
#else
        test_send_read(ovh);
        test_burst();
#endif
#ifdef BENCH_ISR
        test_isr(ovh);
#endif
        adp_diag(print);
        SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk;
        print("#END\r\n");
    }
}
