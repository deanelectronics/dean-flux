# Changelog

All notable changes to DeanFlux. Hardware revisions and firmware versions are tracked
separately. Nothing listed here has been verified on physical hardware yet.

## Unreleased - DF1 Rev A (updated), firmware 0.4

### Hardware
- Drive-select jumpers J7 (2x4 right angle) at the rear edge, reachable through the rear
  wall: machine (config file / PC / Shugart / Amiga) and drive DS0–DS3.
- Bus pin 6 (DS3) wired through the spare LVC14 gate.
- Internal microSD card: Molex 47219-2001 hinged socket, switched card power (AO3401A),
  all six lines routed (SPI now, 4-bit SDIO possible later).
- Debug UART test pads moved to GPIO24/25.

### Firmware 0.4
- Image sources: USB stick first, otherwise the SD card; both mounted as FatFs volumes.
- SD card driver (SPI mode, SDSC/SDHC/SDXC, power-cycling, retry without card detect).
- Menu: Eject disk, Browse SD card / USB stick, Copy to SD card (single image or all,
  never overwriting), Info. Hold now opens the menu (eject is the first menu item).
- Jumpers read at boot and every 0.5 s; select line DS3; Amiga drive ID (DD / HD).

## Firmware 0.3

- Optional PSRAM on U9 detected at boot: ID check, QPI setup (72 MHz at 144 MHz system
  clock), walking-address/data memory test. The result is shown on the display.
- Image format registry with a feature gate: advanced formats (HFE, SCP; not implemented
  yet) are only listed and accepted when the PSRAM passed its test.
- U9 part number corrected to APS6404L-3SQN-SN (SOP-8, C3028887).

## DF1 Rev A, firmware 0.2 (2026-11-28)

First DeanFlux revision. It succeeds the internal "Gotek-clone" prototype, whose board was
never manufactured. Details per review item: [docs/review-status.md](docs/review-status.md).

### Project
- Renamed to **DeanFlux**; hardware designation DF1, PCB marking `DEANFLUX DF1 REV A`.
- Licences: MIT (firmware), CERN-OHL-P-2.0 (hardware, enclosure), CC-BY-4.0 (docs).
- Configuration file `DEANFLUX.CFG` (`GOTEK.CFG` still read as a fallback).

### Hardware
- Rotary encoder with push switch (Bourns PEC09) mounted on the PCB, RC-filtered.
- Core regulator re-laid out per the RP2350 design guide with the specified inductor.
- USB pair hand-routed next to the MCU; 3V3 tantalum for AMS1117 stability; 100 µF on VBUS.
- BSS138K outputs with 4.7 k gate pull-downs; 2.2 k termination behind solder jumper JP1.
- Polyfuse + TVS on the 5 V input; labelled power pins; 0.8 mm supply tracks.
- Test pads and a debug UART (GPIO20/21); DeanFlux logo on the silkscreen.
- ERC/DRC with all severities and schematic parity: 0 violations.

### Firmware 0.2
- Fixed: RDATA stopped after two revolutions (DMA reload channel), writes never decoded
  (WDATA timer formula), write DMA stopped after a few minutes of writing, silent drive after
  seeking past the image end, wrong sector chosen for IBM writes, Amiga HD rotation.
- Data integrity: verified write-back, failed reads never published, safe eject handshake,
  USB status/timeouts, per-file write protection, data-loss reporting.
- ID/checksum validation of written sectors; written sectors patched into the live track.
- Watchdog, USB overcurrent handling, +5 V monitor, debounced UI, I2C timeouts.

### Enclosure
- Encoder hole and anti-rotation pockets for the PCB-mounted encoder; OLED frame and lid
  lip collisions removed; blind PCB standoff holes; engraved logo on the lid.

## Gotek-clone prototype (2026-11-27)
- RP2354B design generated from Python, routed with Freerouting; firmware 0.1 (built,
  host-tested MFM layer only). Not manufactured.
