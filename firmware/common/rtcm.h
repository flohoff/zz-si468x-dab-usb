/* SPDX-License-Identifier: CC0-1.0 */
#ifndef RTCM_H
#define RTCM_H

#include <stdint.h>

enum {
  RTCM_PREAMBLE = 0xD3,
  RTCM_HEADER = 3,
  RTCM_CRC = 3,
  RTCM_MAX_PAYLOAD = 1023,
  RTCM_MAX_FRAME = RTCM_MAX_PAYLOAD + RTCM_HEADER + RTCM_CRC,
};

typedef void (*rtcm_frame_fn)(const uint8_t *frame, uint32_t len);

typedef struct {
  uint8_t buf[2 * RTCM_MAX_FRAME];
  uint32_t len;
  uint32_t frames, skipped;
} rtcm_parser_t;

uint32_t rtcm_crc24q(const uint8_t *data, uint32_t len);
void rtcm_reset(rtcm_parser_t *p);

/* Appends bytes, calls emit for every complete frame with a valid CRC */
void rtcm_feed(rtcm_parser_t *p, const uint8_t *data, uint32_t len,
               rtcm_frame_fn emit);

#endif
