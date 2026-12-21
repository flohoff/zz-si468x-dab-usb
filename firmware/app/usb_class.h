/* SPDX-License-Identifier: CC0-1.0 */
#ifndef USB_CLASS_H
#define USB_CLASS_H

#include "usbd_core.h"

enum {
  USB_EP_CDC_OUT = 0x01,
  USB_EP_CDC_IN = 0x81,
  USB_EP_CDC_NOTIFY = 0x82,
  USB_CDC_MPS = 64,
};

/* Composite: CDC ACM (IF0 comm, IF1 data) + DFU runtime (IF2) */
void usb_class_register(USBD_HandleTypeDef *pdev);

#endif
