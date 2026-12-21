/* SPDX-License-Identifier: CC0-1.0 */
#include "rtcm.h"
#include <string.h>

enum { CRC24Q_POLY = 0x1864CFB, CRC24_MASK = 0xFFFFFF, LEN_HI_MASK = 0x03 };

uint32_t rtcm_crc24q(const uint8_t *data, uint32_t len) {
  uint32_t crc = 0;
  for (uint32_t i = 0; i < len; ++i) {
    crc ^= (uint32_t)data[i] << 16;
    for (int b = 0; b < 8; ++b) {
      crc <<= 1;
      if (crc & 0x1000000)
        crc ^= CRC24Q_POLY;
    }
  }
  return crc & CRC24_MASK;
}

void rtcm_reset(rtcm_parser_t *p) { p->len = 0; }

static uint32_t frame_len(const uint8_t *h) {
  return ((uint32_t)(h[1] & LEN_HI_MASK) << 8 | h[2]) + RTCM_HEADER + RTCM_CRC;
}

static void drop(rtcm_parser_t *p, uint32_t n) {
  p->len -= n;
  memmove(p->buf, p->buf + n, p->len);
}

void rtcm_feed(rtcm_parser_t *p, const uint8_t *data, uint32_t len,
               rtcm_frame_fn emit) {
  if (p->len + len > sizeof p->buf) {
    p->skipped += p->len;
    p->len = 0;
    if (len > sizeof p->buf)
      return;
  }
  memcpy(p->buf + p->len, data, len);
  p->len += len;

  uint32_t at = 0, keep = p->len;
  while (at < p->len) {
    if (p->buf[at] != RTCM_PREAMBLE ||
        (at + 1 < p->len && (p->buf[at + 1] & 0xFC))) {
      ++at;
      continue;
    }
    uint32_t avail = p->len - at;
    if (avail < RTCM_HEADER || avail < frame_len(&p->buf[at])) {
      if (at < keep)
        keep = at;
      ++at;
      continue;
    }
    uint32_t n = frame_len(&p->buf[at]);
    if (rtcm_crc24q(&p->buf[at], n) == 0) {
      emit(&p->buf[at], n);
      ++p->frames;
      p->skipped += at;
      drop(p, at + n);
      at = 0;
      keep = p->len;
      continue;
    }
    ++at;
  }
  p->skipped += keep;
  drop(p, keep);
  if (p->len > RTCM_MAX_FRAME)
    p->len = 0;
}
