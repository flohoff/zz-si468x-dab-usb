/* SPDX-License-Identifier: CC0-1.0 */
#ifndef NMEA_H
#define NMEA_H

#include <stdint.h>

/* Wraps body ("PZZD,...") into "$body*CS\r\n"; returns the length, 0 if
   out is too small */
uint32_t nmea_wrap(char *out, uint32_t size, const char *body);

#endif
