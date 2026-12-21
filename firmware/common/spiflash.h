/* SPDX-License-Identifier: CC0-1.0 */
#ifndef SPIFLASH_H
#define SPIFLASH_H

#include <stdint.h>

enum {
  SPIFLASH_SECTOR_BYTES = 4096,
  SPIFLASH_PAGE_BYTES = 256,
};

/* Returns JEDEC id (mfr<<16|type<<8|capacity), 0 if no chip answers */
uint32_t spiflash_init(void);

/* Bytes, from JEDEC capacity code */
uint32_t spiflash_size(void);

/* All return 0 on success */
int spiflash_read(uint32_t addr, uint8_t *buf, uint32_t len);
int spiflash_erase_sector(uint32_t addr);
int spiflash_write(uint32_t addr, const uint8_t *buf, uint32_t len);

#endif
