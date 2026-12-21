#include "board.h"
#include "dfu_runtime.h"
#include "usbd_desc.h"

static USBD_HandleTypeDef usbd;

/* Placeholder app: blink green. TODO: CDC next to DFU runtime */
int main(void) {
  HAL_Init();
  clock_init();
  led_init();

  USBD_Init(&usbd, &USB_Desc, 0);
  dfu_runtime_register(&usbd);
  USBD_Start(&usbd);

  uint32_t t0 = HAL_GetTick();
  for (;;) {
    dfu_runtime_poll();
    led(LED_GREEN, (HAL_GetTick() - t0) / 250 % 2);
  }
}
