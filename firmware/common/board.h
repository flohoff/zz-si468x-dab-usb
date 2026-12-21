/* SPDX-License-Identifier: CC0-1.0 */
#ifndef BOARD_H
#define BOARD_H

#include "stm32l4xx_hal.h"

/* Internal flash map (STM32L412CB, 128 KB, 2 KB pages) */
enum {
  FLASH_PAGE_BYTES = 0x800,
  BOOT_BASE = 0x08000000,
  BOOT_SIZE = 0x6000,
  APP_BASE = BOOT_BASE + BOOT_SIZE,
  FLASH_END_ADDR = 0x08020000,
  APP_SIZE = FLASH_END_ADDR - APP_BASE,
  RAM_BASE = 0x20000000,
  RAM_END_ADDR = 0x2000A000,
};

/* Boot handshake words in .bootinfo (survive reset, not POR) */
enum {
  BOOT_MAGIC_RUN = 0x52554E21, /* "RUN!" skip DFU window, start app */
  BOOT_MAGIC_DFU = 0x44465521, /* "DFU!" stay in DFU (set by app) */
  BOOT_WINDOW_MS = 3000,
};

typedef struct {
  uint32_t magic;
  uint32_t magic_inv;
} bootinfo_t;

extern volatile bootinfo_t bootinfo;

static inline void bootinfo_set(uint32_t magic) {
  bootinfo.magic = magic;
  bootinfo.magic_inv = ~magic;
}

static inline uint32_t bootinfo_take(void) {
  uint32_t m = 0;
  if (bootinfo.magic == ~bootinfo.magic_inv)
    m = bootinfo.magic;
  bootinfo.magic = 0;
  bootinfo.magic_inv = 0;
  return m;
}

/* USB IDs: pid.codes test VID/PID, replace before release */
enum {
  USB_VID = 0x1209,
  USB_PID_DFU = 0x0001,
};

/* LEDs, active high */
#define LED_PORT GPIOB
#define LED_YELLOW GPIO_PIN_5
#define LED_GREEN GPIO_PIN_6
#define LED_RED GPIO_PIN_7

void clock_init(void);
void led_init(void);
static inline void led(uint16_t pin, int on) {
  HAL_GPIO_WritePin(LED_PORT, pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

#endif
