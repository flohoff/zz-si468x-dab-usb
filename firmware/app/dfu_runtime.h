#ifndef DFU_RUNTIME_H
#define DFU_RUNTIME_H

#include "usbd_core.h"

/* DFU 1.1 runtime interface: DFU_DETACH reboots into the bootloader */
void dfu_runtime_register(USBD_HandleTypeDef *pdev);

/* Call from the main loop, performs the reboot after the status stage */
void dfu_runtime_poll(void);

#endif
