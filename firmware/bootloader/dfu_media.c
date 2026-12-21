/* SPDX-License-Identifier: CC0-1.0 */
#include "dfu_media.h"
#include "board.h"
#include "boot_commit.h"
#include "spiflash.h"
#include "usbd_dfu.h"

enum {
  /* Same numbering as ST ROM DFU (0 flash, 1-3 OB/OTP/feature unused) */
  ALT_FLASH = 0,
  ALT_SPI = 4,
  ALT_COUNT = 5,
  ERASE_POLL_MS = 50,
  PROGRAM_POLL_MS = 30,
  SPI_ERASE_POLL_MS = 50,
  SPI_PROGRAM_POLL_MS = 5,
};

_Static_assert((FLASH_END_ADDR - BOOT_BASE) / FLASH_PAGE_BYTES == 64,
               "alt0 string");
_Static_assert(sizeof(USBD_DFU_HandleTypeDef) <= USBD_STATIC_MEM_BYTES,
               "class pool");
_Static_assert(ALT_COUNT == USBD_DFU_MAX_ITF_NUM, "alt count");

static const char *const alt_name[ALT_COUNT] = {
    [ALT_FLASH] = "@Internal Flash /0x08000000/64*2Kg",
    [ALT_SPI] = "@SPI Flash /0x00000000/256*4Kg",
};

static USBD_HandleTypeDef *dfu_dev;

static unsigned cur_alt(void) {
  USBD_DFU_HandleTypeDef *h =
      (USBD_DFU_HandleTypeDef *)dfu_dev->pClassDataCmsit[dfu_dev->classId];
  return h ? h->alt_setting : ALT_FLASH;
}

static int spi_ready(void) {
  if (!spiflash_size())
    spiflash_init();
  return spiflash_size() != 0;
}

static int in_app(uint32_t a, uint32_t len) {
  return a >= APP_BASE && len <= FLASH_END_ADDR - a;
}

static int in_boot(uint32_t a, uint32_t len) {
  return a >= BOOT_BASE && a < BOOT_BASE + BOOT_SIZE &&
         len <= BOOT_BASE + BOOT_SIZE - a;
}

static uint16_t media_init(void) {
  HAL_FLASH_Unlock();
  return USBD_OK;
}

static uint16_t media_deinit(void) {
  HAL_FLASH_Lock();
  return USBD_OK;
}

static uint16_t media_erase(uint32_t addr) {
  if (cur_alt() == ALT_SPI)
    return spi_ready() && !spiflash_erase_sector(addr) ? USBD_OK : USBD_FAIL;
  if (in_boot(addr, 1)) {
    /* bootloader is staged in RAM, committed at leave */
    if (addr == BOOT_BASE) {
      memset(boot_stage, 0xFF, BOOT_SIZE);
      boot_stage_len = 0;
    }
    return USBD_OK;
  }
  if (!in_app(addr, 1))
    return USBD_FAIL;

  boot_stage_len = 0;
  FLASH_EraseInitTypeDef er = {0};
  uint32_t err;
  er.TypeErase = FLASH_TYPEERASE_PAGES;
  er.Banks = FLASH_BANK_1;
  er.Page = (addr - FLASH_BASE) / FLASH_PAGE_BYTES;
  er.NbPages = 1;
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_OPTVERR);
  return HAL_FLASHEx_Erase(&er, &err) == HAL_OK ? USBD_OK : USBD_FAIL;
}

static uint16_t media_write(uint8_t *src, uint8_t *dest, uint32_t len) {
  uint32_t addr = (uint32_t)dest;

  if (cur_alt() == ALT_SPI)
    return spi_ready() && !spiflash_write(addr, src, len) ? USBD_OK : USBD_FAIL;

  if (in_boot(addr, len)) {
    memcpy(&boot_stage[addr - BOOT_BASE], src, len);
    if (addr - BOOT_BASE + len > boot_stage_len)
      boot_stage_len = addr - BOOT_BASE + len;
    return USBD_OK;
  }
  if (!in_app(addr, len) || (addr & 7))
    return USBD_FAIL;

  boot_stage_len = 0;
  __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_OPTVERR);
  for (uint32_t i = 0; i < len; i += 8) {
    uint64_t dw = ~0ULL;
    memcpy(&dw, src + i, len - i < 8 ? len - i : 8);
    if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + i, dw) != HAL_OK)
      return USBD_FAIL;
    if (*(volatile uint64_t *)(addr + i) != dw)
      return USBD_FAIL;
  }
  return USBD_OK;
}

static uint8_t *media_read(uint8_t *src, uint8_t *dest, uint32_t len) {
  if (cur_alt() == ALT_SPI) {
    if (!spi_ready() || spiflash_read((uint32_t)src, dest, len))
      memset(dest, 0xFF, len);
    return dest;
  }
  if (in_boot((uint32_t)src, len) || in_app((uint32_t)src, len))
    memcpy(dest, src, len);
  else
    memset(dest, 0xFF, len);
  return dest;
}

static uint16_t media_status(uint32_t addr, uint8_t cmd, uint8_t *buf) {
  int prog = cmd == DFU_MEDIA_PROGRAM;
  uint32_t ms = cur_alt() == ALT_SPI
                    ? (prog ? SPI_PROGRAM_POLL_MS : SPI_ERASE_POLL_MS)
                    : (prog ? PROGRAM_POLL_MS : ERASE_POLL_MS);
  buf[1] = ms & 0xFF;
  buf[2] = ms >> 8;
  buf[3] = 0;
  return USBD_OK;
}

/* Manifest: commit staged bootloader if any, else start app */
static uint16_t media_leave(uint32_t addr) {
  if (boot_stage_len)
    boot_commit();
  bootinfo_set(BOOT_MAGIC_RUN);
  NVIC_SystemReset();
  return USBD_OK;
}

static USBD_DFU_MediaTypeDef media = {
    (uint8_t *)"", media_init, media_deinit, media_erase,
    media_write,   media_read, media_status, media_leave,
};

/* ST class returns one string for all alts, give each its own */
static uint8_t *usr_str(USBD_HandleTypeDef *pdev, uint8_t index,
                        uint16_t *length) {
  static uint8_t buf[64];
  unsigned alt = index - (USBD_IDX_INTERFACE_STR + 1U);
  if (alt >= ALT_COUNT || !alt_name[alt]) {
    *length = 0;
    return NULL;
  }
  USBD_GetString((uint8_t *)alt_name[alt], buf, length);
  return buf;
}

/* Config descriptor with alts 0 and 4 only (ST class assumes 0..N-1) */
enum { CFG_DESC_LEN = 9 + 9 + 9 + 9 };

__ALIGN_BEGIN static uint8_t cfg_desc[CFG_DESC_LEN] __ALIGN_END = {
    0x09,
    USB_DESC_TYPE_CONFIGURATION,
    CFG_DESC_LEN,
    0x00,
    0x01,
    0x01,
    0x02,
    0xC0,
    USBD_MAX_POWER,
    USBD_DFU_IF_DESC(ALT_FLASH),
    USBD_DFU_IF_DESC(ALT_SPI),
    0x09,
    DFU_DESCRIPTOR_TYPE,
    0x0B, /* download, upload, will detach */
    0xFF,
    0x00,
    TRANSFER_SIZE_BYTES(USBD_DFU_XFER_SIZE),
    0x1A,
    0x01,
};

static uint8_t *get_cfg_desc(uint16_t *length) {
  *length = sizeof(cfg_desc);
  return cfg_desc;
}

/* Reject SET_INTERFACE for alts not advertised */
static uint8_t dfu_setup(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req) {
  if ((req->bmRequest & USB_REQ_TYPE_MASK) == USB_REQ_TYPE_STANDARD &&
      req->bRequest == USB_REQ_SET_INTERFACE &&
      (req->wValue >= ALT_COUNT || !alt_name[req->wValue])) {
    USBD_CtlError(pdev, req);
    return USBD_FAIL;
  }
  return USBD_DFU.Setup(pdev, req);
}

static USBD_ClassTypeDef dfu_class;

void dfu_media_register(USBD_HandleTypeDef *pdev) {
  dfu_dev = pdev;
  dfu_class = USBD_DFU;
  dfu_class.Setup = dfu_setup;
  dfu_class.GetFSConfigDescriptor = get_cfg_desc;
  dfu_class.GetHSConfigDescriptor = get_cfg_desc;
  dfu_class.GetOtherSpeedConfigDescriptor = get_cfg_desc;
  dfu_class.GetUsrStrDescriptor = usr_str;
  USBD_RegisterClass(pdev, &dfu_class);
  USBD_DFU_RegisterMedia(pdev, &media);
}

int dfu_host_active(USBD_HandleTypeDef *pdev) {
  USBD_DFU_HandleTypeDef *h =
      (USBD_DFU_HandleTypeDef *)pdev->pClassDataCmsit[pdev->classId];
  return h && (h->dev_state != DFU_STATE_IDLE || h->alt_setting != 0);
}
