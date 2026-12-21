#ifndef SI468X_H
#define SI468X_H

#include <stdint.h>

typedef enum {
  SI_OK = 0,
  SI_ERR_FLASH = 1, /* SPI flash does not answer */
  SI_ERR_IMAGE = 2, /* bad header */
  SI_ERR_CRC = 3,   /* patch or firmware crc */
  SI_ERR_CTS = 4,   /* no clear-to-send */
  SI_ERR_CMD = 5,   /* chip flagged command error */
  SI_ERR_PART = 6,  /* not an Si4684 */
  SI_ERR_STATE = 7, /* DAB image not running */
} si_status_t;

enum {
  SI_PART_NUMBER = 4684,
};

/* Reset, power up, load patch + firmware from SPI flash, boot, check part */
si_status_t si468x_start(void);

/* Part number reported by the chip, valid after si468x_start */
uint16_t si468x_part_number(void);

#endif
