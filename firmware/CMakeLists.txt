# SPDX-License-Identifier: CC0-1.0
cmake_minimum_required(VERSION 3.20)
project(zz-si468x-dab-usb C ASM)

set(CUBE ${CMAKE_SOURCE_DIR}/third_party/STM32CubeL4)
set(HAL ${CUBE}/Drivers/STM32L4xx_HAL_Driver)
set(USBD ${CUBE}/Middlewares/ST/STM32_USB_Device_Library)
set(CMSIS ${CUBE}/Drivers/CMSIS)

set(MCU_FLAGS -mcpu=cortex-m4 -mthumb -mfloat-abi=soft)
add_compile_options(${MCU_FLAGS} -Os -g -Wall -ffunction-sections
                    -fdata-sections -fno-common)
add_compile_definitions(STM32L412xx USE_HAL_DRIVER)
add_link_options(${MCU_FLAGS} -nostartfiles --specs=nano.specs
                 --specs=nosys.specs -Wl,--gc-sections -Wl,--print-memory-usage)

# HAL + CMSIS startup, shared by bootloader and app
add_library(cube STATIC
  ${CMSIS}/Device/ST/STM32L4xx/Source/Templates/gcc/startup_stm32l412xx.s
  ${CMSIS}/Device/ST/STM32L4xx/Source/Templates/system_stm32l4xx.c
  ${HAL}/Src/stm32l4xx_hal.c
  ${HAL}/Src/stm32l4xx_hal_cortex.c
  ${HAL}/Src/stm32l4xx_hal_flash.c
  ${HAL}/Src/stm32l4xx_hal_flash_ex.c
  ${HAL}/Src/stm32l4xx_hal_gpio.c
  ${HAL}/Src/stm32l4xx_hal_pwr.c
  ${HAL}/Src/stm32l4xx_hal_pwr_ex.c
  ${HAL}/Src/stm32l4xx_hal_rcc.c
  ${HAL}/Src/stm32l4xx_hal_rcc_ex.c
  ${HAL}/Src/stm32l4xx_hal_pcd.c
  ${HAL}/Src/stm32l4xx_hal_pcd_ex.c
  ${HAL}/Src/stm32l4xx_ll_usb.c
  common/clock.c
  common/bootinfo.c
  common/spiflash.c
  common/si468x.c
  common/dab.c
  common/rtcm.c)
target_include_directories(cube PUBLIC
  common
  ${HAL}/Inc
  ${CMSIS}/Include
  ${CMSIS}/Device/ST/STM32L4xx/Include)

# USB device core + glue, shared by bootloader and app (objects: IRQ handlers must link)
add_library(usbcommon OBJECT
  common/usb/usbd_conf.c
  common/usb/usbd_desc.c
  common/usb/it.c
  ${USBD}/Core/Src/usbd_core.c
  ${USBD}/Core/Src/usbd_ctlreq.c
  ${USBD}/Core/Src/usbd_ioreq.c)
target_include_directories(usbcommon PUBLIC common/usb ${USBD}/Core/Inc)
target_link_libraries(usbcommon PUBLIC cube)

# image(<name> <flash origin> <flash length> <sources...>)
function(image name origin length)
  set(FLASH_ORIGIN ${origin})
  set(FLASH_LENGTH ${length})
  configure_file(${CMAKE_SOURCE_DIR}/common/link.ld.in ${CMAKE_CURRENT_BINARY_DIR}/${name}.ld @ONLY)
  add_executable(${name}.elf ${CMAKE_SOURCE_DIR}/common/stubs.c ${ARGN})
  target_link_libraries(${name}.elf PRIVATE usbcommon cube)
  target_link_options(${name}.elf PRIVATE
    -T${CMAKE_CURRENT_BINARY_DIR}/${name}.ld -Wl,-Map=${name}.map)
  add_custom_command(TARGET ${name}.elf POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary ${name}.elf ${name}.bin
    COMMAND ${CMAKE_SIZE} ${name}.elf)
endfunction()

add_subdirectory(bootloader)
add_subdirectory(app)
