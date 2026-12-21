/* SPDX-License-Identifier: CC0-1.0 */
#ifndef SPI_H
#define SPI_H

#include "board.h"

/* Polled 8 bit master, mode 0, fPCLK/2, software NSS */
static inline void spi_master_init(SPI_TypeDef *spi) {
  spi->CR1 = 0;
  spi->CR2 = (7U << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;
  spi->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_SPE;
}

static inline uint8_t spi_xfer(SPI_TypeDef *spi, uint8_t out) {
  while (!(spi->SR & SPI_SR_TXE))
    ;
  *(__IO uint8_t *)&spi->DR = out;
  while (!(spi->SR & SPI_SR_RXNE))
    ;
  return *(__IO uint8_t *)&spi->DR;
}

#endif
