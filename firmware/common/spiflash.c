#include "spiflash.h"
#include "board.h"

/* W25Q80DV on SPI2: PB12 CS, PB13 SCK, PB14 MISO, PB15 MOSI */
enum {
  CMD_WRITE_ENABLE = 0x06,
  CMD_READ_STATUS = 0x05,
  CMD_READ = 0x03,
  CMD_PAGE_PROGRAM = 0x02,
  CMD_SECTOR_ERASE = 0x20,
  CMD_RELEASE_PD = 0xAB,
  CMD_JEDEC_ID = 0x9F,
  SR_BUSY = 0x01,
  SR_WEL = 0x02,
  ERASE_TIMEOUT_MS = 500,
  PROGRAM_TIMEOUT_MS = 10,
  VERIFY_CHUNK = 32,
  PIN_CS = GPIO_PIN_12,
};

static uint32_t flash_bytes;

static inline void cs(int on) {
  GPIOB->BSRR = on ? (uint32_t)PIN_CS << 16 : PIN_CS;
}

static uint8_t xfer(uint8_t out) {
  while (!(SPI2->SR & SPI_SR_TXE))
    ;
  *(__IO uint8_t *)&SPI2->DR = out;
  while (!(SPI2->SR & SPI_SR_RXNE))
    ;
  return *(__IO uint8_t *)&SPI2->DR;
}

static void send_addr(uint8_t cmd, uint32_t addr) {
  xfer(cmd);
  xfer(addr >> 16);
  xfer(addr >> 8);
  xfer(addr);
}

static uint8_t status(void) {
  cs(1);
  xfer(CMD_READ_STATUS);
  uint8_t sr = xfer(0);
  cs(0);
  return sr;
}

static int wait_ready(uint32_t timeout_ms) {
  uint32_t t0 = HAL_GetTick();
  while (status() & SR_BUSY)
    if (HAL_GetTick() - t0 > timeout_ms)
      return -1;
  return 0;
}

static int write_enable(void) {
  cs(1);
  xfer(CMD_WRITE_ENABLE);
  cs(0);
  return status() & SR_WEL ? 0 : -1;
}

static int in_range(uint32_t addr, uint32_t len) {
  return addr <= flash_bytes && len <= flash_bytes - addr;
}

uint32_t spiflash_init(void) {
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_SPI2_CLK_ENABLE();

  GPIO_InitTypeDef gpio = {0};
  gpio.Pin = PIN_CS;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Speed = GPIO_SPEED_FREQ_HIGH;
  GPIOB->BSRR = PIN_CS;
  HAL_GPIO_Init(GPIOB, &gpio);

  gpio.Pin = GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Alternate = GPIO_AF5_SPI2;
  HAL_GPIO_Init(GPIOB, &gpio);

  /* master, mode 0, software NSS, fPCLK/2, 8 bit */
  SPI2->CR1 = 0;
  SPI2->CR2 = (7U << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
  SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_SPE;

  cs(1);
  xfer(CMD_RELEASE_PD);
  cs(0);
  HAL_Delay(1);

  cs(1);
  xfer(CMD_JEDEC_ID);
  uint32_t id = (uint32_t)xfer(0) << 16;
  id |= (uint32_t)xfer(0) << 8;
  id |= xfer(0);
  cs(0);

  uint32_t mfr = id >> 16, cap = id & 0xFF;
  if (mfr == 0x00 || mfr == 0xFF || cap < 16 || cap > 28) {
    flash_bytes = 0;
    return 0;
  }
  flash_bytes = 1U << cap;
  return id;
}

uint32_t spiflash_size(void) { return flash_bytes; }

int spiflash_read(uint32_t addr, uint8_t *buf, uint32_t len) {
  if (!in_range(addr, len))
    return -1;
  cs(1);
  send_addr(CMD_READ, addr);
  for (uint32_t i = 0; i < len; ++i)
    buf[i] = xfer(0);
  cs(0);
  return 0;
}

int spiflash_erase_sector(uint32_t addr) {
  if (!in_range(addr, 1))
    return -1;
  if (write_enable())
    return -1;
  cs(1);
  send_addr(CMD_SECTOR_ERASE, addr);
  cs(0);
  return wait_ready(ERASE_TIMEOUT_MS);
}

static int verify(uint32_t addr, const uint8_t *buf, uint32_t len) {
  uint8_t tmp[VERIFY_CHUNK];
  while (len) {
    uint32_t n = len < VERIFY_CHUNK ? len : VERIFY_CHUNK;
    if (spiflash_read(addr, tmp, n))
      return -1;
    for (uint32_t i = 0; i < n; ++i)
      if (tmp[i] != buf[i])
        return -1;
    addr += n;
    buf += n;
    len -= n;
  }
  return 0;
}

int spiflash_write(uint32_t addr, const uint8_t *buf, uint32_t len) {
  if (!in_range(addr, len))
    return -1;
  uint32_t a = addr, left = len;
  const uint8_t *p = buf;
  while (left) {
    uint32_t n = SPIFLASH_PAGE_BYTES - (a % SPIFLASH_PAGE_BYTES);
    if (n > left)
      n = left;
    if (write_enable())
      return -1;
    cs(1);
    send_addr(CMD_PAGE_PROGRAM, a);
    for (uint32_t i = 0; i < n; ++i)
      xfer(p[i]);
    cs(0);
    if (wait_ready(PROGRAM_TIMEOUT_MS))
      return -1;
    a += n;
    p += n;
    left -= n;
  }
  return verify(addr, buf, len);
}
