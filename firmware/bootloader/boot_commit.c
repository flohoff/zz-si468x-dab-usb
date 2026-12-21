/* SPDX-License-Identifier: CC0-1.0 */
#include "boot_commit.h"
#include "board.h"

enum {
  FL_KEY1 = 0x45670123,
  FL_KEY2 = 0xCDEF89AB,
  FLASH_SR_CLEAR = 0x0000C3FB, /* EOP + all error flags */
  COMMIT_TRIES = 3,
  MIN_IMAGE_BYTES = 0x100,
};

uint8_t boot_stage[BOOT_SIZE] __attribute__((aligned(8)));
uint32_t boot_stage_len;

#define RAMFUNC                                                                \
  __attribute__((section(".ramfunc"), noinline, noclone, optimize("O1")))
#define RAMINLINE static inline __attribute__((always_inline))

RAMINLINE void fl_wait(void) {
  while (FLASH->SR & FLASH_SR_BSY)
    ;
}

RAMINLINE void fl_caches_reset(void) {
  FLASH->ACR &= ~(FLASH_ACR_ICEN | FLASH_ACR_DCEN);
  FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
  FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
}

/* Runs from SRAM: no calls into flash, IRQs off */
RAMFUNC static void commit_ram(const uint32_t *src, uint32_t words) {
  volatile uint32_t *dst = (volatile uint32_t *)BOOT_BASE;

  fl_wait();
  if (FLASH->CR & FLASH_CR_LOCK) {
    FLASH->KEYR = FL_KEY1;
    FLASH->KEYR = FL_KEY2;
  }

  for (int try = 0; try < COMMIT_TRIES; ++try) {
    int ok = 1;
    fl_wait();
    FLASH->SR = FLASH_SR_CLEAR;

    for (uint32_t page = 0; page < BOOT_SIZE / FLASH_PAGE_BYTES; ++page) {
      FLASH->CR = FLASH_CR_PER | (page << FLASH_CR_PNB_Pos);
      FLASH->CR |= FLASH_CR_STRT;
      fl_wait();
      FLASH->CR = 0;
    }

    FLASH->CR = FLASH_CR_PG;
    for (uint32_t i = 0; i < words; i += 2) {
      dst[i] = src[i];
      dst[i + 1] = src[i + 1];
      fl_wait();
    }
    FLASH->CR = 0;

    fl_caches_reset();
    for (uint32_t i = 0; i < words; ++i)
      if (dst[i] != src[i])
        ok = 0;
    if (ok)
      break;
  }

  FLASH->CR = FLASH_CR_LOCK;
  SCB->AIRCR = (0x5FAU << SCB_AIRCR_VECTKEY_Pos) | SCB_AIRCR_SYSRESETREQ_Msk;
  for (;;)
    ;
}

static int image_valid(void) {
  if (boot_stage_len < MIN_IMAGE_BYTES || boot_stage_len > BOOT_SIZE)
    return 0;
  const uint32_t *vt = (const uint32_t *)boot_stage;
  uint32_t sp = vt[0], rv = vt[1];
  if (sp < RAM_BASE || sp > RAM_END_ADDR || (sp & 3))
    return 0;
  if (!(rv & 1) || rv < BOOT_BASE || rv >= BOOT_BASE + BOOT_SIZE)
    return 0;
  return 1;
}

void boot_commit(void) {
  if (!image_valid())
    return;
  uint32_t words = (boot_stage_len + 7) / 8 * 2;
  bootinfo_set(BOOT_MAGIC_RUN);
  __disable_irq();
  commit_ram((const uint32_t *)boot_stage, words);
}
