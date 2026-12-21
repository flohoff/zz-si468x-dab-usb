# SPDX-License-Identifier: CC0-1.0
image(app 0x08006000 104K main.c ids.c dfu_runtime.c usb_class.c cdc.c nmea.c)
target_include_directories(app.elf PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(app.elf PRIVATE USER_VECT_TAB_ADDRESS
                           VECT_TAB_OFFSET=0x6000)
