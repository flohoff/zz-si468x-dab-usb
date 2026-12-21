/* SPDX-License-Identifier: CC0-1.0 */
#include "nmea.h"

enum { NMEA_TAIL = 6 }; /* *CS\r\n and the terminator */

uint32_t nmea_wrap(char *out, uint32_t size, const char *body) {
  static const char hex[] = "0123456789ABCDEF";
  uint32_t n = 0;
  uint8_t cs = 0;
  if (size < NMEA_TAIL + 2)
    return 0;
  out[n++] = '$';
  for (; *body; ++body) {
    if (n + NMEA_TAIL > size)
      return 0;
    out[n++] = *body;
    cs ^= (uint8_t)*body;
  }
  out[n++] = '*';
  out[n++] = hex[cs >> 4];
  out[n++] = hex[cs & 15];
  out[n++] = '\r';
  out[n++] = '\n';
  out[n] = 0;
  return n;
}
