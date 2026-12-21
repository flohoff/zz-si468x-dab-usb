/* SPDX-License-Identifier: CC0-1.0 */
#include "board.h"
#include "dfu_media.h"
#include "usbd_desc.h"

static USBD_HandleTypeDef usbd;

static int app_valid(void) {
  uint32_t sp = *(volatile uint32_t *)APP_BASE;
  uint32_t rv = *(volatile uint32_t *)(APP_BASE + 4);
  return sp >= RAM_BASE && sp <= RAM_END_ADDR && !(sp & 3) && (rv & 1) &&
         rv >= APP_BASE && rv < FLASH_END_ADDR;
}

/* Only called right after reset, peripherals untouched */
static void jump_to_app(void) {
  uint32_t sp = *(volatile uint32_t *)APP_BASE;
  uint32_t rv = *(volatile uint32_t *)(APP_BASE + 4);
  SCB->VTOR = APP_BASE;
  __set_MSP(sp);
  ((void (*)(void))rv)();
}

int main(void) {
  uint32_t magic = bootinfo_take();
  if (magic == BOOT_MAGIC_RUN && app_valid())
    jump_to_app();

  HAL_Init();
  clock_init();
  led_init();
  led(LED_YELLOW, 1);

  USBD_Init(&usbd, &USB_Desc, 0);
  dfu_media_register(&usbd);
  USBD_Start(&usbd);

  /* Stay in DFU when requested or host talks DFU in the window */
  int stay = magic == BOOT_MAGIC_DFU;
  uint32_t t0 = HAL_GetTick();
  for (;;) {
    if (dfu_host_active(&usbd))
      stay = 1;
    int valid = app_valid();
    led(LED_RED, !valid);
    if (!stay && valid && HAL_GetTick() - t0 >= BOOT_WINDOW_MS) {
      USBD_Stop(&usbd);
      bootinfo_set(BOOT_MAGIC_RUN);
      NVIC_SystemReset();
    }
  }
}
