/* SPDX-License-Identifier: CC0-1.0 */
#ifndef BOOT_COMMIT_H
#define BOOT_COMMIT_H

#include <stdint.h>

/* RAM image of the new bootloader, filled by DFU alt1 */
extern uint8_t boot_stage[];
extern uint32_t boot_stage_len;

/* Validate staged image and flash it from RAM; resets, returns only if invalid
 */
void boot_commit(void);

#endif
