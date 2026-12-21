# SPDX-License-Identifier: CC0-1.0
image(bootloader 0x08000000 24K
  main.c ids.c dfu_media.c boot_commit.c
  ${USBD}/Class/DFU/Src/usbd_dfu.c)
target_include_directories(bootloader.elf PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${USBD}/Class/DFU/Inc)
