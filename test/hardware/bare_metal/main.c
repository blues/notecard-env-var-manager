/*!
 * @file main.c
 *
 * Written by the Blues Inc. team.
 *
 * Copyright (c) 2026 Blues Inc. MIT License. Use of this source code is
 * governed by licenses granted by the copyright holder including that found in
 * the
 * <a href="https://github.com/blues/note-c/blob/master/LICENSE">LICENSE</a>
 * file.
 *
 */

#include <stdlib.h>
#include <string.h>

#include "stm32l4xx_hal.h"
#include "note-c/note.h"
#include "nevm_hw_test.h"

// The I2C protocol carries the segment length in one byte.
#define I2C_SEGMENT_MAX 255

static I2C_HandleTypeDef hi2c1;
static UART_HandleTypeDef hlpuart1;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

// newlib's stdio links these in, but nothing here uses files.
int _close(int fd)
{
    (void)fd;
    return -1;
}

int _lseek(int fd, int offset, int whence)
{
    (void)fd;
    (void)offset;
    (void)whence;
    return -1;
}

int _read(int fd, char *buf, int len)
{
    (void)fd;
    (void)buf;
    (void)len;
    return -1;
}

int _write(int fd, char *buf, int len)
{
    (void)fd;
    (void)buf;
    (void)len;
    return -1;
}

static void clocksInit(void)
{
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    osc.HSIState = RCC_HSI_ON;
    osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    osc.PLL.PLLState = RCC_PLL_NONE;
    HAL_RCC_OscConfig(&osc);

    RCC_PeriphCLKInitTypeDef periph = {0};
    periph.PeriphClockSelection = RCC_PERIPHCLK_I2C1 | RCC_PERIPHCLK_LPUART1;
    periph.I2c1ClockSelection = RCC_I2C1CLKSOURCE_HSI;
    periph.Lpuart1ClockSelection = RCC_LPUART1CLKSOURCE_HSI;
    HAL_RCCEx_PeriphCLKConfig(&periph);
}

static void lpuartInit(void)
{
    // PG7/PG8 are powered from VDDIO2.
    __HAL_RCC_PWR_CLK_ENABLE();
    HAL_PWREx_EnableVddIO2();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    __HAL_RCC_LPUART1_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_7 | GPIO_PIN_8;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF8_LPUART1;
    HAL_GPIO_Init(GPIOG, &gpio);

    hlpuart1.Instance = LPUART1;
    hlpuart1.Init.BaudRate = 115200;
    hlpuart1.Init.WordLength = UART_WORDLENGTH_8B;
    hlpuart1.Init.StopBits = UART_STOPBITS_1;
    hlpuart1.Init.Parity = UART_PARITY_NONE;
    hlpuart1.Init.Mode = UART_MODE_TX_RX;
    hlpuart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    HAL_UART_Init(&hlpuart1);
}

static bool i2cInit(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C1_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_6 | GPIO_PIN_7;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;
    HAL_GPIO_Init(GPIOB, &gpio);

    hi2c1.Instance = I2C1;
    // 100 kHz from the 16 MHz HSI.
    hi2c1.Init.Timing = 0x00503D58;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    return HAL_I2C_Init(&hi2c1) == HAL_OK;
}

static bool noteI2cReset(uint16_t address)
{
    (void)address;
    HAL_I2C_DeInit(&hi2c1);
    return i2cInit();
}

static const char *noteI2cTransmit(uint16_t address, uint8_t *buf, uint16_t size)
{
    uint8_t tx[I2C_SEGMENT_MAX + 1];
    if (size > I2C_SEGMENT_MAX) {
        return "i2c: transmit too large";
    }
    tx[0] = (uint8_t)size;
    memcpy(&tx[1], buf, size);
    if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(address << 1), tx,
                                (uint16_t)(size + 1), 250) != HAL_OK) {
        return "i2c: transmit failed";
    }
    return NULL;
}

static const char *noteI2cReceive(uint16_t address, uint8_t *buf, uint16_t size,
                                  uint32_t *available)
{
    uint8_t hdr[2] = {0, (uint8_t)size};
    uint8_t rx[I2C_SEGMENT_MAX + 2];
    if (size > I2C_SEGMENT_MAX) {
        return "i2c: receive too large";
    }
    if (HAL_I2C_Master_Transmit(&hi2c1, (uint16_t)(address << 1), hdr,
                                sizeof(hdr), 250) != HAL_OK) {
        return "i2c: read request failed";
    }
    if (HAL_I2C_Master_Receive(&hi2c1, (uint16_t)(address << 1), rx,
                               (uint16_t)(size + 2), 250) != HAL_OK) {
        return "i2c: receive failed";
    }
    if (rx[1] > size) {
        return "i2c: unexpected byte count";
    }
    *available = rx[0];
    memcpy(buf, &rx[2], rx[1]);
    return NULL;
}

static void logLine(const char *line)
{
    HAL_UART_Transmit(&hlpuart1, (uint8_t *)line, (uint16_t)strlen(line), 1000);
    HAL_UART_Transmit(&hlpuart1, (uint8_t *)"\r\n", 2, 100);
}

int main(void)
{
    HAL_Init();
    clocksInit();
    lpuartInit();
    i2cInit();
    HAL_Delay(2000);

    NoteSetFnDefault(malloc, free, HAL_Delay, HAL_GetTick);
    NoteSetFnI2C(NOTE_I2C_ADDR_DEFAULT, NOTE_I2C_MAX_DEFAULT, noteI2cReset,
                 noteI2cTransmit, noteI2cReceive);
    nevm_hw_test_run("bare-metal STM32 HAL (note-c " NOTE_C_VERSION ")", logLine);

    for (;;) {
        HAL_Delay(1000);
    }
}
