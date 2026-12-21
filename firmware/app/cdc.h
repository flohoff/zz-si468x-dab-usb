/* SPDX-License-Identifier: CC0-1.0 */
#ifndef CDC_H
#define CDC_H

#include "usbd_core.h"
#include <stdint.h>

/* CDC ACM data path, buffers decouple the main loop from USB IRQs */

/* Returns bytes accepted, drops when no terminal (DTR) or buffer full */
uint32_t cdc_write(const void *data, uint32_t len);
uint32_t cdc_read(uint8_t *buf, uint32_t len);
int cdc_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
int cdc_dtr(void);

/* Same formats as cdc_printf, into buf (always terminated), returns length */
int cdc_format(char *buf, uint32_t size, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

/* Free bytes in the TX ring */
uint32_t cdc_free(void);

/* Used by the composite class */
void cdc_configured(USBD_HandleTypeDef *pdev, int on);
uint8_t cdc_request(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
uint8_t cdc_ep0_rx_ready(USBD_HandleTypeDef *pdev);
uint8_t cdc_data_in(USBD_HandleTypeDef *pdev);
uint8_t cdc_data_out(USBD_HandleTypeDef *pdev);

#endif
