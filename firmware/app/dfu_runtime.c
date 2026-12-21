#include "dfu_runtime.h"
#include "board.h"

enum {
  DFU_CLASS = 0xFE,
  DFU_SUBCLASS = 0x01,
  DFU_PROTO_RUNTIME = 0x01,
  DFU_REQ_DETACH = 0,
  DFU_REQ_GETSTATUS = 3,
  DFU_REQ_GETSTATE = 5,
  DFU_ATTR = 0x0B, /* download, upload, will detach */
  DFU_DETACH_TIMEOUT_MS = 255,
  DFU_XFER_BYTES = 1024,
  APP_IDLE = 0,
  APP_DETACH = 1,
  CFG_DESC_LEN = 9 + 9 + 9,
  STATUS_SENT_MS = 50,
};

static uint8_t state = APP_IDLE;
static uint32_t detach_tick;

__ALIGN_BEGIN static uint8_t cfg_desc[CFG_DESC_LEN] __ALIGN_END = {
    0x09,
    USB_DESC_TYPE_CONFIGURATION,
    CFG_DESC_LEN,
    0x00,
    0x01,
    0x01,
    0x00,
    0xC0,
    USBD_MAX_POWER,
    /* interface 0, alt 0 */
    0x09,
    USB_DESC_TYPE_INTERFACE,
    0x00,
    0x00,
    0x00,
    DFU_CLASS,
    DFU_SUBCLASS,
    DFU_PROTO_RUNTIME,
    USBD_IDX_INTERFACE_STR,
    /* DFU functional descriptor */
    0x09,
    0x21,
    DFU_ATTR,
    DFU_DETACH_TIMEOUT_MS & 0xFF,
    DFU_DETACH_TIMEOUT_MS >> 8,
    DFU_XFER_BYTES & 0xFF,
    DFU_XFER_BYTES >> 8,
    0x1A,
    0x01,
};

__ALIGN_BEGIN static uint8_t
    qualifier_desc[USB_LEN_DEV_QUALIFIER_DESC] __ALIGN_END = {
        USB_LEN_DEV_QUALIFIER_DESC,
        USB_DESC_TYPE_DEVICE_QUALIFIER,
        0x00,
        0x02,
        0x00,
        0x00,
        0x00,
        0x40,
        0x01,
        0x00};

static uint8_t *get_cfg_desc(uint16_t *length) {
  *length = sizeof(cfg_desc);
  return cfg_desc;
}

static uint8_t *get_qualifier_desc(uint16_t *length) {
  *length = sizeof(qualifier_desc);
  return qualifier_desc;
}

static uint8_t cls_init(USBD_HandleTypeDef *pdev, uint8_t cfgidx) {
  return USBD_OK;
}

static uint8_t cls_deinit(USBD_HandleTypeDef *pdev, uint8_t cfgidx) {
  return USBD_OK;
}

static uint8_t cls_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req) {
  static uint8_t zero;

  if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD) {
    switch (req->bRequest) {
    case USB_REQ_GET_INTERFACE:
      return USBD_CtlSendData(pdev, &zero, 1);
    case USB_REQ_SET_INTERFACE:
      if (req->wValue == 0)
        return USBD_OK;
      break;
    case USB_REQ_GET_STATUS:
    case USB_REQ_CLEAR_FEATURE:
    case USB_REQ_SET_FEATURE:
      return USBD_OK;
    }
    USBD_CtlError(pdev, req);
    return USBD_FAIL;
  }

  switch (req->bRequest) {
  case DFU_REQ_DETACH:
    /* core sends the status stage, reboot happens in dfu_runtime_poll */
    state = APP_DETACH;
    detach_tick = HAL_GetTick();
    return USBD_OK;
  case DFU_REQ_GETSTATUS: {
    static uint8_t st[6];
    st[4] = state;
    return USBD_CtlSendData(pdev, st, req->wLength < 6 ? req->wLength : 6);
  }
  case DFU_REQ_GETSTATE:
    return USBD_CtlSendData(pdev, &state, 1);
  }
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

static USBD_ClassTypeDef dfu_rt_class = {
    .Init = cls_init,
    .DeInit = cls_deinit,
    .Setup = cls_setup,
    .GetHSConfigDescriptor = get_cfg_desc,
    .GetFSConfigDescriptor = get_cfg_desc,
    .GetOtherSpeedConfigDescriptor = get_cfg_desc,
    .GetDeviceQualifierDescriptor = get_qualifier_desc,
};

void dfu_runtime_register(USBD_HandleTypeDef *pdev) {
  USBD_RegisterClass(pdev, &dfu_rt_class);
}

void dfu_runtime_poll(void) {
  if (state == APP_DETACH && HAL_GetTick() - detach_tick >= STATUS_SENT_MS) {
    bootinfo_set(BOOT_MAGIC_DFU);
    NVIC_SystemReset();
  }
}
