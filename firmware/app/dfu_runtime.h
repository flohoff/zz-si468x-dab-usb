/* SPDX-License-Identifier: CC0-1.0 */
#ifndef DFU_RUNTIME_H
#define DFU_RUNTIME_H

#include "usbd_core.h"

/* DFU 1.1 runtime interface: DFU_DETACH reboots into the bootloader */

/* Class request addressed to the DFU interface */
uint8_t dfu_runtime_request(USBD_HandleTypeDef *pdev,
                            USBD_SetupReqTypedef *req);

/* Call from the main loop, performs the reboot after the status stage */
void dfu_runtime_poll(void);

#endif
