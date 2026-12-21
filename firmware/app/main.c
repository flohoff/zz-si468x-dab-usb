#include "board.h"
#include "dfu_runtime.h"
#include "si468x.h"
#include "usbd_desc.h"

static USBD_HandleTypeDef usbd;

enum { PULSE_MS = 150, PAUSE_SLOTS = 4 };

/* Green solid = ok, red = n pulses for status n */
static void show(si_status_t st) {
  if (st == SI_OK) {
    led(LED_GREEN, 1);
    led(LED_RED, 0);
    return;
  }
  uint32_t slot = HAL_GetTick() / PULSE_MS % (2 * st + PAUSE_SLOTS);
  led(LED_GREEN, 0);
  led(LED_RED, slot < 2 * st && !(slot & 1));
}

int main(void) {
  HAL_Init();
  clock_init();
  led_init();

  USBD_Init(&usbd, &USB_Desc, 0);
  dfu_runtime_register(&usbd);
  USBD_Start(&usbd);

  si_status_t st = si468x_start();
  for (;;) {
    dfu_runtime_poll();
    show(st);
  }
}
