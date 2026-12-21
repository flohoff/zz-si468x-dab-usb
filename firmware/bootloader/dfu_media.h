/* SPDX-License-Identifier: CC0-1.0 */
#ifndef DFU_MEDIA_H
#define DFU_MEDIA_H

#include "usbd_core.h"

void dfu_media_register(USBD_HandleTypeDef *pdev);
int dfu_host_active(USBD_HandleTypeDef *pdev);

#endif
