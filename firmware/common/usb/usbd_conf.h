/* SPDX-License-Identifier: CC0-1.0 */
#ifndef USBD_CONF_H
#define USBD_CONF_H

#include "stm32l4xx_hal.h"
#include <stdlib.h>
#include <string.h>

#define USBD_MAX_NUM_INTERFACES 3
#define USBD_MAX_NUM_CONFIGURATION 1
#define USBD_MAX_STR_DESC_SIZ 0x100
#define USBD_SUPPORT_USER_STRING_DESC 1
#define USBD_SELF_POWERED 1
#define USBD_DEBUG_LEVEL 0

/* DFU alts 0 and 4 only, see dfu_media.c */
#define USBD_DFU_MAX_ITF_NUM 5
#define USBD_DFU_XFER_SIZE 1024
#define USBD_DFU_APP_DEFAULT_ADD 0x08006000
#define USBD_DFU_VENDOR_EXIT_ENABLED 1U

/* Class state pool, bootloader checks sizeof(USBD_DFU_HandleTypeDef) */
#define USBD_STATIC_MEM_BYTES 1100

#define USBD_malloc (void *)USBD_static_malloc
#define USBD_free USBD_static_free
#define USBD_memset memset
#define USBD_memcpy memcpy
#define USBD_Delay HAL_Delay

#define USBD_UsrLog(...)
#define USBD_ErrLog(...)
#define USBD_DbgLog(...)

void *USBD_static_malloc(uint32_t size);
void USBD_static_free(void *p);

#endif
