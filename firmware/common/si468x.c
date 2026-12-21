/* SPDX-License-Identifier: CC0-1.0 */
#include "si468x.h"
#include "board.h"
#include "si468x_image.h"
#include "spi.h"
#include "spiflash.h"

/* SPI1: PA4 SSB, PA5 SCLK, PA6 MISO, PA7 MOSI; PB0 INTB, PB1 RSTB */
enum {
  PIN_SSB = GPIO_PIN_4,
  PIN_INTB = GPIO_PIN_0,
  PIN_RSTB = GPIO_PIN_1,
};

enum {
  CMD_POWER_UP = 0x01,
  CMD_HOST_LOAD = 0x04,
  CMD_LOAD_INIT = 0x06,
  CMD_BOOT = 0x07,
  CMD_GET_PART_INFO = 0x08,
  CMD_GET_SYS_STATE = 0x09,
  CMD_SET_PROPERTY = 0x13,
  STATUS_CTS = 0x80,
  STATUS_ERR = 0x40,
  STATUS_STC = 0x01,
  IMAGE_DAB = 2, /* GET_SYS_STATE image field */
  HOST_LOAD_HDR = 4,
  HOST_LOAD_PAYLOAD = 2044,
  RESET_LOW_MS = 10,
  RESET_HIGH_MS = 10,
  PATCH_SETTLE_MS = 4,
  CTS_TIMEOUT_MS = 100,
  BOOT_TIMEOUT_MS = 2000,
  LOAD_BLINK_MS = 50,
  PART_INFO_PN_OFF = 8, /* PN little endian */
  SYS_STATE_IMAGE_OFF = 4,
};

/* POWER_UP args: crystal, 19.2 MHz, no external load caps (CTUN max) */
enum {
  PU_ARG_CLK_MODE_XTAL = 1 << 4,
  PU_ARG_TR_SIZE = 7,
  PU_ARG_IBIAS = 0x48,
  PU_XTAL_HZ = 19200000,
  PU_ARG_CTUN = 0x1F,
  PU_ARG9 = 0x10,
  PU_ARG_IBIAS_RUN = 0x18,
};

static uint16_t part_number;

static inline void ssb(int on) {
  GPIOA->BSRR = on ? (uint32_t)PIN_SSB << 16 : PIN_SSB;
}

static void pins_init(void) {
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_SPI1_CLK_ENABLE();

  GPIO_InitTypeDef g = {0};
  g.Pin = PIN_SSB;
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Speed = GPIO_SPEED_FREQ_HIGH;
  GPIOA->BSRR = PIN_SSB;
  HAL_GPIO_Init(GPIOA, &g);

  g.Pin = GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7;
  g.Mode = GPIO_MODE_AF_PP;
  g.Alternate = GPIO_AF5_SPI1;
  HAL_GPIO_Init(GPIOA, &g);

  g.Pin = PIN_RSTB;
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Alternate = 0;
  GPIOB->BSRR = (uint32_t)PIN_RSTB << 16;
  HAL_GPIO_Init(GPIOB, &g);

  g.Pin = PIN_INTB;
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_NOPULL; /* external pull-up */
  HAL_GPIO_Init(GPIOB, &g);

  spi_master_init(SPI1);
}

static void write(const uint8_t *tx, uint32_t len) {
  ssb(1);
  for (uint32_t i = 0; i < len; ++i)
    spi_xfer(SPI1, tx[i]);
  ssb(0);
}

/* RD_REPLY: one dummy byte, then len reply bytes (rx[0] = STATUS0) */
static void reply(uint8_t *rx, uint32_t len) {
  ssb(1);
  spi_xfer(SPI1, 0);
  for (uint32_t i = 0; i < len; ++i)
    rx[i] = spi_xfer(SPI1, 0);
  ssb(0);
}

static si_status_t wait_cts(uint32_t timeout_ms) {
  uint8_t st[4];
  uint32_t t0 = HAL_GetTick();
  for (;;) {
    reply(st, sizeof st);
    if (st[0] & STATUS_CTS)
      return st[0] & STATUS_ERR ? SI_ERR_CMD : SI_OK;
    if (HAL_GetTick() - t0 > timeout_ms)
      return SI_ERR_CTS;
    HAL_Delay(1);
  }
}

static si_status_t command(const uint8_t *tx, uint32_t len,
                           uint32_t timeout_ms) {
  write(tx, len);
  return wait_cts(timeout_ms);
}

static si_status_t simple(uint8_t cmd, uint32_t timeout_ms) {
  uint8_t tx[2] = {cmd, 0};
  return command(tx, sizeof tx, timeout_ms);
}

static si_status_t power_up(void) {
  uint8_t tx[16] = {CMD_POWER_UP,
                    0,
                    PU_ARG_CLK_MODE_XTAL | PU_ARG_TR_SIZE,
                    PU_ARG_IBIAS,
                    PU_XTAL_HZ & 0xFF,
                    PU_XTAL_HZ >> 8 & 0xFF,
                    PU_XTAL_HZ >> 16 & 0xFF,
                    PU_XTAL_HZ >> 24,
                    PU_ARG_CTUN,
                    PU_ARG9,
                    0,
                    0,
                    0,
                    PU_ARG_IBIAS_RUN,
                    0,
                    0};
  return command(tx, sizeof tx, CTS_TIMEOUT_MS);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t len) {
  static const uint32_t nib[16] = {
      0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4,
      0x4DB26158, 0x5005713C, 0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C,
      0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C};
  while (len--) {
    crc ^= *p++;
    crc = (crc >> 4) ^ nib[crc & 15];
    crc = (crc >> 4) ^ nib[crc & 15];
  }
  return crc;
}

/* Reads flash [off, off+len), optionally HOST_LOADs it, returns zlib crc32 */
static si_status_t stream(uint32_t off, uint32_t len, int send,
                          uint32_t *crc_out) {
  static uint8_t buf[HOST_LOAD_HDR + HOST_LOAD_PAYLOAD];
  uint32_t crc = 0xFFFFFFFF;
  while (len) {
    led(LED_GREEN, HAL_GetTick() / LOAD_BLINK_MS & 1); /* progress */
    uint32_t n = len < HOST_LOAD_PAYLOAD ? len : HOST_LOAD_PAYLOAD;
    if (spiflash_read(off, buf + HOST_LOAD_HDR, n))
      return SI_ERR_FLASH;
    crc = crc32_update(crc, buf + HOST_LOAD_HDR, n);
    if (send) {
      buf[0] = CMD_HOST_LOAD;
      buf[1] = buf[2] = buf[3] = 0;
      si_status_t s = command(buf, HOST_LOAD_HDR + n, CTS_TIMEOUT_MS);
      if (s != SI_OK)
        return s;
    }
    off += n;
    len -= n;
  }
  *crc_out = ~crc;
  return SI_OK;
}

static si_status_t check_blob(uint32_t off, uint32_t len, uint32_t want) {
  uint32_t crc;
  si_status_t s = stream(off, len, 0, &crc);
  if (s != SI_OK)
    return s;
  return crc == want ? SI_OK : SI_ERR_CRC;
}

static si_status_t load_blob(uint32_t off, uint32_t len) {
  si_status_t s = simple(CMD_LOAD_INIT, CTS_TIMEOUT_MS);
  uint32_t crc;
  if (s != SI_OK)
    return s;
  return stream(off, len, 1, &crc);
}

static si_status_t read_header(si_img_header_t *h) {
  if (!spiflash_init())
    return SI_ERR_FLASH;
  if (spiflash_read(SI_IMG_HEADER_OFF, (uint8_t *)h, sizeof *h))
    return SI_ERR_FLASH;
  uint32_t crc = ~crc32_update(0xFFFFFFFF, (const uint8_t *)h,
                               sizeof *h - sizeof(uint32_t));
  if (h->magic != SI_IMG_MAGIC || h->version != SI_IMG_VERSION ||
      h->header_size != sizeof *h || crc != h->header_crc32 ||
      h->patch_off != SI_IMG_PATCH_OFF || h->patch_len == 0 ||
      h->patch_len > SI_IMG_PATCH_MAX || h->fw_off != SI_IMG_FW_OFF ||
      h->fw_len == 0 || h->fw_len > SI_IMG_FW_MAX)
    return SI_ERR_IMAGE;
  return SI_OK;
}

static void chip_reset(void) {
  GPIOB->BSRR = (uint32_t)PIN_RSTB << 16;
  HAL_Delay(RESET_LOW_MS);
  GPIOB->BSRR = PIN_RSTB;
  HAL_Delay(RESET_HIGH_MS);
}

static si_status_t check_chip(void) {
  uint8_t tx[2] = {CMD_GET_SYS_STATE, 0}, rx[8];
  si_status_t s = command(tx, sizeof tx, CTS_TIMEOUT_MS);
  if (s != SI_OK)
    return s;
  reply(rx, sizeof rx);
  if (rx[SYS_STATE_IMAGE_OFF] != IMAGE_DAB)
    return SI_ERR_STATE;

  uint8_t pi[2] = {CMD_GET_PART_INFO, 0}, info[24];
  s = command(pi, sizeof pi, CTS_TIMEOUT_MS);
  if (s != SI_OK)
    return s;
  reply(info, sizeof info);
  part_number = info[PART_INFO_PN_OFF] | info[PART_INFO_PN_OFF + 1] << 8;
  return part_number == SI_PART_NUMBER ? SI_OK : SI_ERR_PART;
}

si_status_t si468x_start(void) {
  si_img_header_t h;
  si_status_t s = read_header(&h);
  if (s != SI_OK)
    return s;

  /* never feed a corrupt image to the chip */
  if ((s = check_blob(h.patch_off, h.patch_len, h.patch_crc32)) != SI_OK ||
      (s = check_blob(h.fw_off, h.fw_len, h.fw_crc32)) != SI_OK)
    return s;

  pins_init();
  chip_reset();
  if ((s = power_up()) != SI_OK)
    return s;
  if ((s = load_blob(h.patch_off, h.patch_len)) != SI_OK)
    return s;
  HAL_Delay(PATCH_SETTLE_MS);
  if ((s = load_blob(h.fw_off, h.fw_len)) != SI_OK)
    return s;
  if ((s = simple(CMD_BOOT, BOOT_TIMEOUT_MS)) != SI_OK)
    return s;
  return check_chip();
}

uint16_t si468x_part_number(void) { return part_number; }

si_status_t si468x_command(const uint8_t *tx, uint32_t len, uint8_t *rx,
                           uint32_t rx_len) {
  si_status_t s = command(tx, len, CTS_TIMEOUT_MS);
  if (s == SI_OK && rx_len)
    reply(rx, rx_len);
  return s;
}

si_status_t si468x_set_property(uint16_t prop, uint16_t value) {
  uint8_t tx[6] = {CMD_SET_PROPERTY, 0, prop & 0xFF, prop >> 8,
                   value & 0xFF,     value >> 8};
  return command(tx, sizeof tx, CTS_TIMEOUT_MS);
}

si_status_t si468x_wait_stc(uint32_t timeout_ms) {
  uint8_t st[4];
  uint32_t t0 = HAL_GetTick();
  for (;;) {
    reply(st, sizeof st);
    if (st[0] & STATUS_ERR)
      return SI_ERR_CMD;
    if ((st[0] & STATUS_CTS) && (st[0] & STATUS_STC))
      return SI_OK;
    if (HAL_GetTick() - t0 > timeout_ms)
      return SI_ERR_CTS;
    HAL_Delay(1);
  }
}

void si468x_read_reply(uint8_t *rx, uint32_t rx_len) { reply(rx, rx_len); }
