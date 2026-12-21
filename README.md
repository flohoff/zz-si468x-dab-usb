# zz-si468x-dab-usb

Florian Lohoff <f@zz.de> - https://github.com/flohoff/zz-si468x-dab-usb

This is a prototype of a simple DAB(+) receiver Board without Audio. Its purpose is
to demostrate a fully open solution to GPS PPP-RTK using a RTK capable GPS Chipset
and the `PPP-RTK-AdV` data subchannel in DAB. 

The DAB+ subchannel on Channel 5c in the Bundesmux contains the GPS correction
data sent out by the "Bundesamt für Kartographie und Geodäsie" in Kooperation
with "Arbeitsgemeinschaft der Vermessungsverwaltungen der Länder der
Bundesrepublik Deutschland" (AdV). See also [https://www.ssroverdab.eu](https://www.ssroverdab.eu/)
and [https://bkg.bund.de/gepos](https://bkg.bund.de/gepos).

The Format of the correction data received is vendor specific RTCM Frames in
the SSRZ Format specified in [https://www.geopp.de/pdf/gpp_ssrz_v1_1_2.pdf](https://www.geopp.de/pdf/gpp_ssrz_v1_1_2.pdf)

The Frames will be transferred transparently. The Receiver will present itself
as a Serial Device like a GPS Receiver, receive the RTCM Frames from DAB and
transparently send them to the USB Host via a Serial Port Profile connection.

No driver is needed for Linux, Android or Windows as its a simple Serial Device.

![zz-si468x-dab-usb v1.2 board](board.jpg)

## License

[CC0 1.0](LICENSE) for this repository's own hardware, firmware and docs.
Not covered: `firmware/third_party/` (STM32CubeL4, own licenses), the Si468x
firmware blobs and the vendor PDFs (not part of the repository).

Exceptions, (c) STMicroelectronics under their own terms, not CC0:

- `firmware/common/stm32l4xx_hal_conf.h`
- `firmware/common/usb/usbd_conf.c`
- `firmware/common/usb/usbd_desc.c`
- `firmware/common/usb/usbd_desc.h`

## Design

USB-C DAB data receiver: STM32L412CBU6, Si4684, SPI flash. KiCad 9, 4 layers, 55 x 32 mm.

- Power: USB 5 V -> 3V3 (AP2112K) -> 1V8 (TLV75718)
- Layers: F.Cu / In1 GND / In2 3V3+1V8 / B.Cu
- Mounting: 4x M2 (2.2 mm NPTH), 50 x 27 mm; 3 fiducials 1 mm / 2 mm mask
- SPI1 (Si4684): PA4 SSB, PA5 SCLK, PA6 MISO, PA7 MOSI, PB0 INTB, PB1 RSTB
- SPI2 (flash): PB12 CS, PB13 SCK, PB14 MISO, PB15 MOSI
- USB: PA11 D-, PA12 D+ (crystal-less)
- LEDs (active high): PB6 green, PB7 red, PB5 yellow
- J3: Cortex 10-pin SWD/JTAG
- J4 (audio): 1 LOUT, 2 ROUT, 3 GND, 4 GND, 5 DCLK, 6 DFS, 7 DOUT, 8 3V3
- LOUT/ROUT are raw DAC pins: AC-couple into a high-impedance input, no headphones
- BOOT0 pulled down; hold SW1 (BOOT) while plugging in for USB DFU (ROM bootloader)
- PA10: 10k pull-up (R12), keeps the bootloader USART1 RX quiet
- Parts: see BOM.md

### Production assumptions (simulation)
Order to match; otherwise re-run `sim/`.

| Item | Assumed | Note |
|---|---|---|
| Stackup | JLC04161H-7628, 4 layers, 1.6 mm | select when ordering; not stored in board or Gerbers |
| Material | FR-4, 7628 prepreg | Tg not modelled |
| Dielectric constant | 4.4, all layers, all frequencies | assumed, not from JLC data |
| Dielectric loss | none | real FR-4 has loss |
| Prepreg (F.Cu-In1, In2-B.Cu) | 0.2104 mm | sets RF impedance |
| Core (In1-In2) | 1.065 mm | SMA model only |
| Outer copper | 35 um (1 oz), lossless | SMA model: zero thickness |
| Inner copper | zero thickness, lossless | weight not modelled |
| RF reference | In1 GND, solid | no vias in line model |
| RF trace | 0.28 mm, 0.15 mm pour gap | about 49.3 ohm |
| SMA pad | 2.3 mm square, 1.4 mm hole, 0.15 mm gap | about 2 pF, no spokes or connector body; 0.35 mm trace |
| Solder mask, finish | none | mask usually lowers impedance slightly |
| Tolerances | none, nominal only | etch, thickness, er not swept |

Circuit model (ngspice): inductor Q 25 at 205 MHz, D1 0.8 pF, SMA pad 2 pF, 50 ohm source,
switch 5 ohm closed / 0.5 pF open, chip input 1-30 pF and 300 or 2000 ohm. Not from datasheets.
