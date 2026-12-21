# STM32L412CBU6 + Si468x DAB USB firmware

## Context
STM32L412CBU6 (Cortex-M4, 128 KB flash, 40 KB RAM, crystal-less USB FS via HSI48+CRS), W25Q80DV SPI flash (1 MB), Si4684 on SPI.
Goal: DFU-updatable firmware and SPI flash image. At boot load Si468x FW from SPI flash, tune, stream DAB data as binary over USB CDC.
Hardware: `~/projects/zz-si468x-dab-usb` (KiCad).

## Framework
Bare-metal, no RTOS. STM32CubeL4 (HAL/LL) + ST USB Device middleware (CDC, DFU). CMake + arm-none-eabi-gcc. `dfu-util` on Linux.
- Cube clone: `third_party/STM32CubeL4`.
- Zephyr rejected: 128 KB flash / 40 KB RAM too tight with MCUboot, custom DFU alt for SPI flash is extra work.
- FreeRTOS unnecessary.

## Architecture
1. Bootloader (24 KB @ 0x08000000, ~17 KB used), USB DFU (VID:PID 1209:0001 test IDs), alts numbered like ST ROM DFU (0 flash, 1 option bytes, 2 OTP, 3 feature) so a command never hits another range there:
   - alt0 internal flash 0x08000000 (128 KB), same `-s addr` usage as ROM. Bootloader range (24 KB) staged in RAM, flashed at manifest by a RAM function (erase+program+verify, 3 tries), then reset; rest = app @ 0x08006000
   - alt1-3 not advertised (gap; SET_INTERFACE rejected, custom config descriptor)
   - alt4 external SPI flash (Si468x images): erase 4 KB sectors, 256 B page program + verify, read (common/spiflash.c, SPI2 register level)
   - Every boot: 3 s DFU window (yellow LED); host DFU traffic keeps it in DFU, else app. RAM magic RUN skips window, DFU stays (set by app detach).
   - Invalid app (SP/reset vector check): stay in DFU, red LED. Window makes interrupted updates recoverable by power cycle.
   - DFU only, no CDC (EP0 only).
   - BOOT0 button = ROM DFU (AN2606): recovers a bricked bootloader, no JTAG needed.
2. App: HSI48+CRS, SPI flash + Si468x drivers, USB composite: CDC ACM + DFU runtime interface (DFU 1.1, protocol 1).
   - DFU runtime: only DFU_DETACH + GET_STATUS on EP0; detach sets RAM magic, resets into bootloader. Host: `dfu-util -e`.
   - Endpoints: EP0, CDC bulk IN/OUT, CDC interrupt IN (4 of 8; PMA ~300 of 1024 B).
   - Descriptors: IAD for CDC (Windows), config = CDC comm+data + DFU runtime iface.
   - ST middleware has no runtime-mode DFU or L4 composite builder: custom composite class (CDC from ST + small DFU runtime handler).

## App flow
1. Reset Si468x, POWER_UP. Read header (magic, lengths, CRC32) from SPI flash, then load in order, each preceded by LOAD_INIT (0x06):
   - ROM patch `rom_patch_016.bin` (5796 B)
   - firmware `dab_radio_6.0.6.bin` (496940 B)
   Stream via HOST_LOAD (0x04) in <=2044 B chunks (per decode README), then BOOT (0x07). Verify CRC32 while streaming; no RAM buffering of the image.
2. Start USB CDC.
3. Fixed config, no host commands: DAB channel 5C (178.352 MHz, Bundesmux), fixed ensemble + subchannel of PPP-RTK service.
4. Read DAB data, output RTCM 3 frames raw on the CDC port.

## External SPI flash layout (W25Q80DV, 1 MB, 4 KB sectors)
Source images: `~/projects/sapos-dab/si4686-firmware-decode/vendor_images/`.
| Offset | Size | Content |
|---|---|---|
| 0x000000 | 4 KB | header: magic, patch len+CRC32, fw len+CRC32 |
| 0x001000 | up to 60 KB | `rom_patch_016.bin` |
| 0x010000 | up to 512 KB | `dab_radio_6.0.6.bin` |
- `tools/pack_img.py` builds one `si468x.img` (header + both files at their offsets); one `dfu-util -a 4 -D si468x.img` writes it.
- Bootloader alt4 erases sectors on the fly (4 KB), programs 256 B pages.
- App refuses to load on bad magic/CRC (red LED).

## Pins
- SPI1 Si4684: PA4 SSB, PA5 SCLK, PA6 MISO, PA7 MOSI, PB0 INTB, PB1 RSTB (SMODE=0, SCLK max 10 MHz)
- SPI2 flash: PB12 CS, PB13 SCK, PB14 MISO, PB15 MOSI; WP/HOLD pulled up
- USB: PA11 D-, PA12 D+
- LEDs (active high): PB6 green, PB7 red, PB5 yellow (yellow = DFU window, green = tuned, red = error)
- BOOT0 button; SWD PA13/PA14, SWO PB3
- Si468x has own 19.2 MHz crystal

## Steps
1. Skeleton: CMake, linker scripts (bootloader/app), .clang-format (llvm).
2. Clock/USB bring-up, CDC echo.
   Done (tested on HW): skeleton, clock, bootloader DFU alt0 (flash, self-update) + alt4 (SPI flash), app with DFU runtime detach, shared USB glue (common/usb), pack_img.py + SPI image, Si468x load + boot from SPI flash (green LED = Si4684 up, red pulses = si_status_t). USB composite in the app: CDC ACM (/dev/ttyACM0, echo, `v` status, `t` 256 KB link test: 542 KiB/s, byte-identical) + DFU runtime. DAB tune on HW: 5C acquires (RSSI 46, FIC 100%), ensemble 10bc "DR Deutschland", 16 services, PPP-RTK e0d210bc data, comp c020 (DSCTy 5, packet mode); `d` runs the scan. Raw RTCM 3 frames (CRC-24Q checked) stream on the port from boot, no interaction (127 valid in 60 s); `$PZZD,DAB,...` NMEA status every 5 s in the stream, `r` toggles to debug commands (`v` `t` `d`); tools/rtcm_capture.py checks. Own framing dropped.
3. SPI flash driver, image layout, `tools/pack_img.py`.
4. Bootloader with DFU alt0 (+ alt4 SPI later), test with dfu-util.
   Then app composite (CDC + DFU runtime), test detach with `dfu-util -e`.
5. Si468x driver: SPI cmd layer, power-up, load from flash, boot.
6. DAB tune + data readout, binary framing, host test script.
7. README (terse).

## Verification
- `dfu-util -l` shows alt0 and alt4 (no 1-3); `-a 0 -s 0x08006000 -D app.bin`, `-a 4 -D si468x.img` succeed, readback matches.
- Cold boot: patch + firmware load from SPI flash, BOOT succeeds, PART_INFO reply is Si4684.
- App: `dfu-util -l` shows runtime DFU iface next to CDC; `dfu-util -e` drops into bootloader (alt0, alt4 visible), CDC works again after app boot.
- `/dev/ttyACM*` enumerates; tune to 5C; captured frames parse, CRCs valid.

## Open items
- Subchannel type (packet-mode data vs stream) and ID for PPP-RTK; confirm 5C frequency / ensemble ID.
