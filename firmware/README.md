# Firmware

STM32L412CB, bare-metal, STM32CubeL4 (HAL + USB device middleware).

## Build
    cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
    cmake --build build

Outputs: `build/bootloader/bootloader.bin`, `build/app/app.bin`.

## Flash map
| Range | Size | Content |
|---|---|---|
| 0x08000000 | 24 KB | bootloader |
| 0x08006000 | 104 KB | app |

## DFU
Bootloader enumerates 1209:0001, window 3 s after reset.
Alt numbers follow ST ROM DFU (alt1-3 = option bytes/OTP/feature there), so
the same command never hits a different range on the ROM device:

| alt | Content |
|---|---|
| 0 | internal flash 0x08000000 (bootloader + app) |
| 1-3 | not present |
| 4 | SPI flash W25Q80DV (1 MB, 4 KB sectors) |

    dfu-util -l
    dfu-util -a 0 -s 0x08006000 -D app.bin
    dfu-util -a 0 -s 0x08000000 -D bootloader.bin   # staged in RAM, flashed at leave
    dfu-util -a 4 -s 0 -D si468x.img                # SPI flash (sectors erased on the fly)

Host DFU traffic in the window keeps the bootloader in DFU, else app starts.
Invalid app: stays in DFU (red LED).

## SPI image
Si468x patch + firmware go to SPI flash as one image (header, CRC32s):

    tools/pack_img.py --patch rom_patch_016.bin --fw dab_radio_6.0.6.bin -o si468x.img
    dfu-util -a 4 -s 0 -D si468x.img     # ~30 s
    dfu-util -a 4 -s 0:562476 -U rb.img; tools/pack_img.py --check rb.img

The vendor blobs are not in git.

## Si468x
App loads patch + firmware from SPI flash at start (CRC32 checked before the chip is touched).
Green solid = booted Si4684, red pulses = `si_status_t` code (`common/si468x.h`).

## Serial
App is a composite device: CDC ACM + DFU runtime (IAD, class EF/02/01).
Port: `/dev/saposdab0` (-> ttyACM0, udev rule).

Raw mode (default from boot, no interaction): tunes 5C, starts the
PPP-RTK-AdV service, outputs RTCM 3 frames (CRC-24Q checked) with an NMEA
status line mixed in. Check with `tools/rtcm_capture.py`.

Debug mode: `r` toggles it, prints the counters on entry.

    v   banner/status       t   256 KB test pattern
    d   tune 5C, list ensemble services
    r   back to raw mode (retunes)    other bytes are echoed

### NMEA status

Every 5 s, between RTCM frames, only while a program has the port open:

    $PZZD,DAB,lock,rssi,snr,cnr,fic,fibErr,frames,skipped,gaps*CS

    $PZZD,DAB,1,43,5,10,100,1,58,32,1*6C

| Field     | Unit | Meaning                                              |
|-----------|------|------------------------------------------------------|
| `lock`    | 0/1  | ensemble acquired                                    |
| `rssi`    | dBuV | signal level                                         |
| `snr`     | dB   | signal-to-noise ratio                                |
| `cnr`     | dB   | carrier-to-noise ratio                               |
| `fic`     | %    | FIC quality                                          |
| `fibErr`  | -    | FIB CRC errors (chip counter, FIC FEC state)         |
| `frames`  | -    | valid RTCM frames                                    |
| `skipped` | B    | bytes dropped (bad CRC, garbage, partial frames)     |
| `gaps`    | -    | lost data groups (counter jump)                      |

`frames`, `skipped`, `gaps` count since the stream (re)started. `fibErr` is
the chip's counter. Checksum: XOR of the characters between `$` and `*`.

## LEDs

App:

| LED    | State             | Meaning                                       |
|--------|-------------------|-----------------------------------------------|
| green  | fast blink        | loading Si468x firmware (CRC check + upload)  |
| green  | solid             | Si4684 booted                                 |
| red    | n pulses, pause   | boot failed, n = `si_status_t` (green off)    |
| red    | solid             | not locked on the ensemble (tuning, retry)    |
| red    | short pulse       | FIC error or lost data while locked           |
| yellow | toggles           | one valid RTCM frame                          |

Boot failure codes: 1 flash, 2 image, 3 CRC, 4 CTS timeout, 5 command,
6 part number, 7 chip state.

Bootloader: yellow on, red = no valid app. In debug mode red is off.

## Runtime
App exposes the DFU runtime interface (protocol 1, same VID:PID and serial).
Any `dfu-util -D` or `-e` detaches: app sets RAM magic, resets, bootloader
stays in DFU until the download is done, then starts the app.

    dfu-util -e

## Host access
    sudo cp udev/70-zz-si468x.rules /etc/udev/rules.d/
    sudo udevadm control --reload; sudo udevadm trigger

## Layout
- `common/` clock, LEDs, boot magic; `common/usb/` USB core glue + descriptors (both images)
- `bootloader/` DFU mode class (alt0, alt4), RAM-staged self-update
- `app/` composite class (`usb_class.c`), CDC (`cdc.c`), DFU runtime (`dfu_runtime.c`)

## Recovery
BOOT0 button -> ST ROM DFU (0483:df11):

    dfu-util -a 0 -s 0x08000000:leave -D bootloader.bin
