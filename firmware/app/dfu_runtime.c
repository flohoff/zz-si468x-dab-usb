/* SPDX-License-Identifier: CC0-1.0 */
#include "dfu_runtime.h"
#include "board.h"

enum {
  DFU_REQ_DETACH = 0,
  DFU_REQ_GETSTATUS = 3,
  DFU_REQ_GETSTATE = 5,
  APP_IDLE = 0,
  APP_DETACH = 1,
  STATUS_SENT_MS = 50,
  GETSTATUS_BYTES = 6,
};

static uint8_t state = APP_IDLE;
static uint32_t detach_tick;

uint8_t dfu_runtime_request(USBD_HandleTypeDef *pdev,
                            USBD_SetupReqTypedef *req) {
  switch (req->bRequest) {
  case DFU_REQ_DETACH:
    /* core sends the status stage, reboot happens in dfu_runtime_poll */
    state = APP_DETACH;
    detach_tick = HAL_GetTick();
    return USBD_OK;
  case DFU_REQ_GETSTATUS: {
    static uint8_t st[GETSTATUS_BYTES];
    st[4] = state;
    return USBD_CtlSendData(pdev, st,
                            req->wLength < GETSTATUS_BYTES ? req->wLength
                                                           : GETSTATUS_BYTES);
  }
  case DFU_REQ_GETSTATE:
    return USBD_CtlSendData(pdev, &state, 1);
  }
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

void dfu_runtime_poll(void) {
  if (state == APP_DETACH && HAL_GetTick() - detach_tick >= STATUS_SENT_MS) {
    bootinfo_set(BOOT_MAGIC_DFU);
    NVIC_SystemReset();
  }
}
