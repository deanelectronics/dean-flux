# Bring-up checklist (DF1 Rev A)

Work through the steps in order and note the results (and any rework) in an issue or in
`docs/compatibility.md`. Test pads are labelled on the silkscreen.

## 1. Before power

* Visual check, especially U1 (QFN-80) and the polarity of D1, C40 (tantalum) and the LED.
* Ohmmeter: +5V, +3V3, +1V1 and VBUS against GND - no shorts.
* **Berg power connector J1**: compare the board labels `5V G G NC` with your cable. Pin 4
  (+12 V) is not connected. A cable plugged in the wrong way can put 12 V on the 5 V rail;
  D1 + F1 are meant to clamp and trip, not to run in that state.
* Solder jumper JP1 (TERM) is closed by default (2.2 k&Omega; bus termination on).

## 2. First power, current-limited 5 V supply (no host, no USB stick)

| Test pad | Expected |
|---|---|
| +5V | 4.75–5.25 V |
| +3V3 | 3.25–3.35 V |
| +1V1 | about 1.1 V (the RP2350 core regulator starts at power-up) |

* Note the idle current without firmware (a few tens of mA are expected) as a reference
  for later boards.
* Look at +1V1 with a short ground spring: ripple well below 50 mV.

## 3. Debug and firmware

* SWD on J5 (SWCLK, GND, SWDIO). Check that `openocd -f interface/cmsis-dap.cfg -f target/rp2350.cfg`
  sees the chip, then flash `deanflux.elf`.
* The OLED shows `DEANFLUX DF1 v0.4`, `Insert USB stick` and the +5 V reading.
* Debug UART: TX/RX test pads (GPIO20/21, UART1, 3.3 V). It is not enabled in v0.2.
* Jumpers: with none fitted the idle screen shows `PC DS1 cfg`. Fit M1 + M0 and it must change
  to `Amiga DF0 jmp` within half a second; add D0 for `Amiga DF1 jmp`. Check that the jumpers
  can be set through the rear opening with the lid on.
* The display shows `No PSRAM: basic fmt` (U9 not fitted) or `PSRAM 8MB: adv. fmt` (U9
  fitted and tested). `PSRAM TEST FAILED` means U9 answered but failed the memory test.
* Turn the encoder: the image list must move one entry per click. If it moves the wrong way,
  set `ENC_REVERSE 1` in `firmware/src/board.h`.

## 4. USB

* Insert a FAT32 stick with a few images: the list appears; hold -> menu -> Eject disk ejects.
* Pull the stick while an image is inserted (no writes): the display shows "Insert USB stick".
* Short VBUS through a current-limited load: `USB OVERCURRENT!`, port switched off, retried
  after 5 s.

## 4b. microSD

* Without a card: probing every 3 s must not disturb anything (SD_VDD stays off between tries).
* Insert a FAT32 or exFAT card with images, no USB stick: `Source: SD card`, the list shows the
  card's images. Info shows the card size.
* Plug in a USB stick: `Source: USB stick`; an image inserted from the card is saved and ejected.
  Menu -> Browse SD card switches back.
* Menu -> Copy to SD card: copy one image, then `[All images]`; existing files are skipped.
  Compare a copied file with the original on a PC.

## 5. Bus electrical checks (signal generator / scope, no host)

* Inputs (pins 10–24, 32 on J6): pulled to 5 V through 2.2 k&Omega;; the MCU side (LVC14
  outputs) must follow with inversion.
* Outputs: with the drive selected (`select = any` in `DEANFLUX.CFG`), INDEX pulses 2 ms every
  200 ms; TRK00 low at cylinder 0. With a 150 &Omega; pull-up to 5 V the low level must be
  below 0.4 V.
* RDATA with an image inserted: 875 ns low pulses (DD) on a 2/3/4 µs grid; 437 ns pulses on
  a 1/1.5/2 µs grid for 1.44M images. Index-to-index 200.0 ms (400 ms for Amiga HD).

## 6. Hosts (read only first)

1. Set `write-protect = yes`.
2. Start with Amiga DD (`interface = amiga`, `select = s0`) or PC 720K (`pc`, `s1`).
3. Read whole disks repeatedly, seek back and forth, change images while the host is running
   (DSKCHG).
4. Amiga: set DF1 with the jumpers and check that `info` lists DF1:; insert an HD ADF and
   check that it is detected as HD (requires an HD-capable Kickstart).
4. Then PC 1.44M and other profiles.

## 7. Writing (on copies of images)

1. `write-protect = no`; write single files, then format a disk.
2. Compare the image on the stick before and after: only the intended sectors may change.
3. Eject, pull the stick and re-read on a PC.
4. Pull the stick during a write: the display must report `SOURCE LOST: DATA LOST`.

## 8. Endurance

Several hours of continuous reads and writes, warm and cold, at 4.75 V and 5.25 V.
