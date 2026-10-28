/* test/unity_config.c
 *
 * Unity output over LPUART1 using ST's HAL. Test infrastructure only:
 * the FDCAN driver itself stays HAL-free.
 *
 * Do NOT include fdcan_driver.h here: the HAL headers define macros
 * (e.g. FDCAN_MODE_NORMAL) that collide with the driver's names.
 *
 * Assumes Board_ClockInit() has already run (PCLK1 = 80 MHz), since HAL
 * computes the baud rate divider from the current clock settings.
 */
#include "stm32g4xx_hal.h"
#include "board.h"
#include "unity_config.h"

#define UNITY_UART_BAUD 115200U   /* must match test_speed in platformio.ini */

static UART_HandleTypeDef unity_uart;
static int unity_uart_ready = 0;

/* HAL's UART functions use HAL_GetTick() for their timeouts. HAL_Init() is
 * never called in this project, so point HAL at the board's own 1 ms tick
 * (HAL_GetTick is a weak function, so this definition replaces it). */
uint32_t HAL_GetTick(void)
{
    return Board_GetTick();
}

void unity_output_start(void)
{
    if (unity_uart_ready) {
        return;   /* already set up */
    }

    /* Clocks for the TX pin's port and for LPUART1 (LPUART1 runs from PCLK1 by default) */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_LPUART1_CLK_ENABLE();

    /* PA2 = LPUART1_TX, the pin wired to the ST-LINK virtual COM port.
     * Confirm the pin in UM2505 and the AF number in the datasheet. */
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin       = GPIO_PIN_2;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF12_LPUART1;
    HAL_GPIO_Init(GPIOA, &gpio);

    unity_uart.Instance            = LPUART1;
    unity_uart.Init.BaudRate       = UNITY_UART_BAUD;
    unity_uart.Init.WordLength     = UART_WORDLENGTH_8B;
    unity_uart.Init.StopBits       = UART_STOPBITS_1;
    unity_uart.Init.Parity         = UART_PARITY_NONE;
    unity_uart.Init.Mode           = UART_MODE_TX;
    unity_uart.Init.HwFlowCtl      = UART_HWCONTROL_NONE;
    unity_uart.Init.OverSampling   = UART_OVERSAMPLING_16;
    unity_uart.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
    unity_uart.Init.ClockPrescaler = UART_PRESCALER_DIV1;
    unity_uart.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;

    if (HAL_UART_Init(&unity_uart) == HAL_OK) {
        unity_uart_ready = 1;
    }
}

void unity_output_char(int c)
{
    if (!unity_uart_ready) {
        unity_output_start();
    }
    uint8_t byte = (uint8_t)c;
    HAL_UART_Transmit(&unity_uart, &byte, 1U, HAL_MAX_DELAY);
}

void unity_output_flush(void)
{
    /* Wait until the last byte has fully left the shift register */
    while (__HAL_UART_GET_FLAG(&unity_uart, UART_FLAG_TC) == RESET) { }
}

void unity_output_complete(void)
{
    unity_output_flush();
}