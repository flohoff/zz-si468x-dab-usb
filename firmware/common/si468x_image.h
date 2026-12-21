/* SPDX-License-Identifier: CC0-1.0 */
#ifndef SI468X_IMAGE_H
#define SI468X_IMAGE_H

#include <stdint.h>

/* SPI flash image layout, built by tools/pack_img.py. Little endian. */
enum {
  SI_IMG_MAGIC = 0x38363453, /* "S468" */
  SI_IMG_VERSION = 1,
  SI_IMG_HEADER_OFF = 0x000000,
  SI_IMG_PATCH_OFF = 0x001000,
  SI_IMG_PATCH_MAX = 0x00F000,
  SI_IMG_FW_OFF = 0x010000,
  SI_IMG_FW_MAX = 0x080000,
};

typedef struct {
  uint32_t magic;
  uint16_t version;
  uint16_t header_size;
  uint32_t patch_off;
  uint32_t patch_len;
  uint32_t patch_crc32;
  uint32_t fw_off;
  uint32_t fw_len;
  uint32_t fw_crc32;
  uint32_t header_crc32; /* over all preceding bytes */
} si_img_header_t;

_Static_assert(sizeof(si_img_header_t) == 36, "header layout");

#endif
