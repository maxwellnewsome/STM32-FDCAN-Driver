#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

/*
Adapter interface. Each adapter wraps exactly one driver call between two DWT->CYCCNT reads,
so frame/header preparation is never counted.
GPIO (Arduino header, for a logic analyzer):
    PA5 (D13) high while the send call runs
    PA6 (D12) high while the read call runs
    PA7 (D11) high from ISR entry to ISR exit
*/

#define BENCH_OK    0
#define BENCH_EMPTY 1
#define BENCH_ERR   2

static inline uint32_t cyc(void){ return *(volatile uint32_t *)0xE0001004UL; } //DWT->CYCCNT

#define GPIO_HI(pin) (*(volatile uint32_t *)(0x48000018UL) = (1UL << (pin)))        //GPIOA->BSRR set
#define GPIO_LO(pin) (*(volatile uint32_t *)(0x48000018UL) = (1UL << ((pin) + 16U))) //GPIOA->BSRR reset

int adp_init(uint32_t *cycles);
int adp_send(uint32_t id, const uint8_t *data, uint8_t len, uint32_t *cycles);
int adp_read(uint32_t *id, uint8_t *data, uint8_t *len, uint32_t *cycles);
void adp_diag(void (*print)(const char *));

/* ISR mode */
extern volatile uint32_t g_isr_enter;  //first instruction of the IRQ handler
extern volatile uint32_t g_isr_ready;  //frame is sitting in application memory
extern volatile uint32_t g_isr_exit;   //last instruction of the IRQ handler
void adp_isr_arm(void);                //enable the peripheral side interrupt, NVIC left to the harness
int adp_isr_fetch(uint32_t *id, uint8_t *data, uint8_t *len); //get the frame the ISR captured

#endif
