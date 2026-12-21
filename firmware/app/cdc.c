/* SPDX-License-Identifier: CC0-1.0 */
#include "cdc.h"
#include "board.h"
#include "usb_class.h"
#include <stdarg.h>
#include <string.h>

enum {
  REQ_SET_LINE_CODING = 0x20,
  REQ_GET_LINE_CODING = 0x21,
  REQ_SET_CONTROL_LINE_STATE = 0x22,
  REQ_SEND_BREAK = 0x23,
  LINE_CODING_BYTES = 7,
  TX_RING = 4096, /* power of two */
  RX_RING = 256,
  TX_CHUNK = 512,
  PRINTF_MAX = 160,
};

typedef struct {
  uint32_t baud;
  uint8_t stop, parity, bits;
} __attribute__((packed)) line_coding_t;

static USBD_HandleTypeDef *dev;
static line_coding_t coding = {115200, 0, 0, 8}, pending;
static uint8_t tx_ring[TX_RING], rx_ring[RX_RING], rx_pkt[USB_CDC_MPS];
static volatile uint32_t tx_head, tx_tail, rx_head, rx_tail, tx_len;
static volatile uint8_t tx_busy, rx_armed, configured, dtr;

static void rx_arm(void) {
  rx_armed = 1;
  USBD_LL_PrepareReceive(dev, USB_EP_CDC_OUT, rx_pkt, sizeof rx_pkt);
}

/* IRQ context or USB IRQ masked */
static void tx_kick(void) {
  if (tx_busy || !configured)
    return;
  uint32_t used = tx_head - tx_tail;
  if (!used)
    return;
  uint32_t contig = TX_RING - (tx_tail & (TX_RING - 1));
  uint32_t n = used < contig ? used : contig;
  if (n > TX_CHUNK)
    n = TX_CHUNK;
  tx_len = n;
  tx_busy = 1;
  USBD_LL_Transmit(dev, USB_EP_CDC_IN, &tx_ring[tx_tail & (TX_RING - 1)], n);
}

void cdc_configured(USBD_HandleTypeDef *pdev, int on) {
  dev = pdev;
  configured = on;
  tx_busy = 0;
  if (on) {
    rx_head = rx_tail = 0;
    rx_arm();
  } else {
    dtr = 0;
  }
}

uint8_t cdc_data_in(USBD_HandleTypeDef *pdev) {
  /* a transfer ending on a packet boundary needs a zero length packet */
  uint32_t sent = tx_len;
  tx_tail += sent;
  tx_len = 0;
  tx_busy = 0;
  if (tx_head != tx_tail)
    tx_kick();
  else if (sent && sent % USB_CDC_MPS == 0) {
    tx_busy = 1;
    USBD_LL_Transmit(pdev, USB_EP_CDC_IN, tx_ring, 0);
  }
  return USBD_OK;
}

uint8_t cdc_data_out(USBD_HandleTypeDef *pdev) {
  uint32_t n = USBD_LL_GetRxDataSize(pdev, USB_EP_CDC_OUT);
  for (uint32_t i = 0; i < n; ++i)
    if (rx_head - rx_tail < RX_RING)
      rx_ring[rx_head++ & (RX_RING - 1)] = rx_pkt[i];
  rx_armed = 0;
  if (RX_RING - (rx_head - rx_tail) >= USB_CDC_MPS)
    rx_arm();
  return USBD_OK;
}

uint8_t cdc_request(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req) {
  switch (req->bRequest) {
  case REQ_SET_LINE_CODING:
    if (req->wLength != LINE_CODING_BYTES)
      break;
    return USBD_CtlPrepareRx(pdev, (uint8_t *)&pending, LINE_CODING_BYTES);
  case REQ_GET_LINE_CODING:
    return USBD_CtlSendData(pdev, (uint8_t *)&coding, LINE_CODING_BYTES);
  case REQ_SET_CONTROL_LINE_STATE:
    dtr = req->wValue & 1;
    return USBD_OK;
  case REQ_SEND_BREAK:
    return USBD_OK;
  }
  USBD_CtlError(pdev, req);
  return USBD_FAIL;
}

uint8_t cdc_ep0_rx_ready(USBD_HandleTypeDef *pdev) {
  coding = pending;
  return USBD_OK;
}

int cdc_dtr(void) { return configured && dtr; }

uint32_t cdc_write(const void *data, uint32_t len) {
  if (!cdc_dtr())
    return 0;
  uint32_t free_bytes = TX_RING - (tx_head - tx_tail);
  uint32_t n = len < free_bytes ? len : free_bytes;
  const uint8_t *p = data;
  for (uint32_t i = 0; i < n; ++i)
    tx_ring[(tx_head + i) & (TX_RING - 1)] = p[i];
  __DMB();
  tx_head += n;
  NVIC_DisableIRQ(USB_IRQn);
  tx_kick();
  NVIC_EnableIRQ(USB_IRQn);
  return n;
}

uint32_t cdc_read(uint8_t *buf, uint32_t len) {
  uint32_t n = 0;
  while (n < len && rx_tail != rx_head)
    buf[n++] = rx_ring[rx_tail++ & (RX_RING - 1)];
  if (configured && !rx_armed && RX_RING - (rx_head - rx_tail) >= USB_CDC_MPS) {
    NVIC_DisableIRQ(USB_IRQn);
    if (!rx_armed)
      rx_arm();
    NVIC_EnableIRQ(USB_IRQn);
  }
  return n;
}

static char *put_num(char *p, uint32_t v, unsigned base, int width, int zero) {
  char tmp[11];
  int n = 0;
  do {
    tmp[n++] = "0123456789abcdef"[v % base];
    v /= base;
  } while (v);
  for (int i = n; i < width; ++i)
    *p++ = zero ? '0' : ' ';
  while (n)
    *p++ = tmp[--n];
  return p;
}

/* Minimal: %d %u %x %c %s %%, optional 0 flag and width. No heap, no libc */
static int vformat(char *buf, uint32_t size, const char *fmt, va_list ap) {
  char *p = buf, *end = buf + size - 12;
  for (; *fmt && p < end; ++fmt) {
    if (*fmt != '%') {
      *p++ = *fmt;
      continue;
    }
    int zero = 0, width = 0;
    if (*++fmt == '0') {
      zero = 1;
      ++fmt;
    }
    while (*fmt >= '0' && *fmt <= '9')
      width = width * 10 + *fmt++ - '0';
    switch (*fmt) {
    case 'd': {
      int v = va_arg(ap, int);
      if (v < 0) {
        *p++ = '-';
        v = -v;
      }
      p = put_num(p, v, 10, width, zero);
      break;
    }
    case 'u':
      p = put_num(p, va_arg(ap, unsigned), 10, width, zero);
      break;
    case 'x':
      p = put_num(p, va_arg(ap, unsigned), 16, width, zero);
      break;
    case 'c':
      *p++ = (char)va_arg(ap, int);
      break;
    case 's':
      for (const char *s = va_arg(ap, const char *); *s && p < end;)
        *p++ = *s++;
      break;
    default:
      *p++ = *fmt;
    }
  }
  *p = 0;
  return p - buf;
}

int cdc_format(char *buf, uint32_t size, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int n = vformat(buf, size, fmt, ap);
  va_end(ap);
  return n;
}

int cdc_printf(const char *fmt, ...) {
  char buf[PRINTF_MAX];
  va_list ap;
  va_start(ap, fmt);
  int n = vformat(buf, sizeof buf, fmt, ap);
  va_end(ap);
  cdc_write(buf, n);
  return n;
}

uint32_t cdc_free(void) { return TX_RING - (tx_head - tx_tail); }
