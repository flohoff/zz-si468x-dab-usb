/* SPDX-License-Identifier: CC0-1.0 */
#include "usb_class.h"
#include "cdc.h"
#include "dfu_runtime.h"

enum {
  IF_CDC_COMM = 0,
  IF_CDC_DATA = 1,
  IF_DFU = 2,
  NUM_IF = 3,
  NOTIFY_MPS = 8,
  NOTIFY_INTERVAL_MS = 16,
  DFU_CLASS = 0xFE,
  DFU_SUBCLASS = 0x01,
  DFU_PROTO_RUNTIME = 0x01,
  DFU_ATTR = 0x0B, /* download, upload, will detach */
  DFU_DETACH_TIMEOUT_MS = 255,
  DFU_XFER_BYTES = 1024,
  CDC_CLASS = 0x02,
  CDC_SUBCLASS_ACM = 0x02,
  CDC_PROTO_AT = 0x01,
  CDC_DATA_CLASS = 0x0A,
  CFG_DESC_LEN = 9 + 8 + 9 + 19 + 7 + 9 + 14 + 9 + 9,
};

#define LE16(x) (x) & 0xFF, (x) >> 8

__ALIGN_BEGIN static uint8_t cfg_desc[CFG_DESC_LEN] __ALIGN_END = {
    /* configuration */
    0x09,
    USB_DESC_TYPE_CONFIGURATION,
    LE16(CFG_DESC_LEN),
    NUM_IF,
    0x01,
    0x00,
    0xC0,
    USBD_MAX_POWER,
    /* IAD: CDC function = IF0 + IF1 */
    0x08,
    0x0B,
    IF_CDC_COMM,
    2,
    CDC_CLASS,
    CDC_SUBCLASS_ACM,
    CDC_PROTO_AT,
    0x00,
    /* IF0 communication, 1 endpoint */
    0x09,
    USB_DESC_TYPE_INTERFACE,
    IF_CDC_COMM,
    0x00,
    0x01,
    CDC_CLASS,
    CDC_SUBCLASS_ACM,
    CDC_PROTO_AT,
    0x00,
    /* header, call management, ACM, union */
    0x05,
    0x24,
    0x00,
    0x10,
    0x01,
    0x05,
    0x24,
    0x01,
    0x00,
    IF_CDC_DATA,
    0x04,
    0x24,
    0x02,
    0x02,
    0x05,
    0x24,
    0x06,
    IF_CDC_COMM,
    IF_CDC_DATA,
    /* notification endpoint */
    0x07,
    USB_DESC_TYPE_ENDPOINT,
    USB_EP_CDC_NOTIFY,
    0x03,
    LE16(NOTIFY_MPS),
    NOTIFY_INTERVAL_MS,
    /* IF1 data, 2 endpoints */
    0x09,
    USB_DESC_TYPE_INTERFACE,
    IF_CDC_DATA,
    0x00,
    0x02,
    CDC_DATA_CLASS,
    0x00,
    0x00,
    0x00,
    0x07,
    USB_DESC_TYPE_ENDPOINT,
    USB_EP_CDC_OUT,
    0x02,
    LE16(USB_CDC_MPS),
    0x00,
    0x07,
    USB_DESC_TYPE_ENDPOINT,
    USB_EP_CDC_IN,
    0x02,
    LE16(USB_CDC_MPS),
    0x00,
    /* IF2 DFU runtime */
    0x09,
    USB_DESC_TYPE_INTERFACE,
    IF_DFU,
    0x00,
    0x00,
    DFU_CLASS,
    DFU_SUBCLASS,
    DFU_PROTO_RUNTIME,
    USBD_IDX_INTERFACE_STR,
    0x09,
    0x21,
    DFU_ATTR,
    LE16(DFU_DETACH_TIMEOUT_MS),
    LE16(DFU_XFER_BYTES),
    0x1A,
    0x01,
};

__ALIGN_BEGIN static uint8_t
    qualifier_desc[USB_LEN_DEV_QUALIFIER_DESC] __ALIGN_END = {
        USB_LEN_DEV_QUALIFIER_DESC,
        USB_DESC_TYPE_DEVICE_QUALIFIER,
        0x00,
        0x02,
        0xEF,
        0x02,
        0x01,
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
  USBD_LL_OpenEP(pdev, USB_EP_CDC_IN, USBD_EP_TYPE_BULK, USB_CDC_MPS);
  pdev->ep_in[USB_EP_CDC_IN & 0xF].is_used = 1;
  USBD_LL_OpenEP(pdev, USB_EP_CDC_OUT, USBD_EP_TYPE_BULK, USB_CDC_MPS);
  pdev->ep_out[USB_EP_CDC_OUT & 0xF].is_used = 1;
  USBD_LL_OpenEP(pdev, USB_EP_CDC_NOTIFY, USBD_EP_TYPE_INTR, NOTIFY_MPS);
  pdev->ep_in[USB_EP_CDC_NOTIFY & 0xF].is_used = 1;
  cdc_configured(pdev, 1);
  return USBD_OK;
}

static uint8_t cls_deinit(USBD_HandleTypeDef *pdev, uint8_t cfgidx) {
  cdc_configured(pdev, 0);
  USBD_LL_CloseEP(pdev, USB_EP_CDC_IN);
  pdev->ep_in[USB_EP_CDC_IN & 0xF].is_used = 0;
  USBD_LL_CloseEP(pdev, USB_EP_CDC_OUT);
  pdev->ep_out[USB_EP_CDC_OUT & 0xF].is_used = 0;
  USBD_LL_CloseEP(pdev, USB_EP_CDC_NOTIFY);
  pdev->ep_in[USB_EP_CDC_NOTIFY & 0xF].is_used = 0;
  return USBD_OK;
}

static uint8_t cls_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req) {
  static uint8_t zero[2];
  uint8_t itf = req->wIndex & 0xFF;

  if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD) {
    switch (req->bRequest) {
    case USB_REQ_GET_INTERFACE:
      return USBD_CtlSendData(pdev, zero, 1);
    case USB_REQ_SET_INTERFACE:
      if (req->wValue == 0)
        return USBD_OK;
      break;
    case USB_REQ_GET_STATUS:
      return USBD_CtlSendData(pdev, zero, 2);
    case USB_REQ_CLEAR_FEATURE:
    case USB_REQ_SET_FEATURE:
      return USBD_OK;
    }
  } else if (itf == IF_CDC_COMM) {
    return cdc_request(pdev, req);
  } else if (itf == IF_DFU) {
    return dfu_runtime_request(pdev, req);
  }
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

static uint8_t cls_ep0_rx_ready(USBD_HandleTypeDef *pdev) {
  return cdc_ep0_rx_ready(pdev);
}

static uint8_t cls_data_in(USBD_HandleTypeDef *pdev, uint8_t epnum) {
  return epnum == (USB_EP_CDC_IN & 0xF) ? cdc_data_in(pdev) : USBD_OK;
}

static uint8_t cls_data_out(USBD_HandleTypeDef *pdev, uint8_t epnum) {
  return epnum == USB_EP_CDC_OUT ? cdc_data_out(pdev) : USBD_OK;
}

static USBD_ClassTypeDef usb_class = {
    .Init = cls_init,
    .DeInit = cls_deinit,
    .Setup = cls_setup,
    .EP0_RxReady = cls_ep0_rx_ready,
    .DataIn = cls_data_in,
    .DataOut = cls_data_out,
    .GetHSConfigDescriptor = get_cfg_desc,
    .GetFSConfigDescriptor = get_cfg_desc,
    .GetOtherSpeedConfigDescriptor = get_cfg_desc,
    .GetDeviceQualifierDescriptor = get_qualifier_desc,
};

void usb_class_register(USBD_HandleTypeDef *pdev) {
  USBD_RegisterClass(pdev, &usb_class);
}
