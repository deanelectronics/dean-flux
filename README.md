<p align="center">
  <img src="docs/images/deanflux-logo.png" alt="DeanFlux - open source floppy emulator" width="480">
</p>

<p align="center"><b>Open-source RP2354B-based floppy drive emulator for vintage computers and legacy equipment.</b><br>
Open hardware. Open firmware. Open documentation.</p>

---

DeanFlux is a floppy drive emulator in the 3.5" drive form factor, built around the
Raspberry Pi **RP2354B** (dual-core RP2350 with 2 MB of in-package flash). Disk images live
on a USB stick; the 34-pin floppy bus is driven in real time by PIO and DMA on a dedicated
core. The project contains everything needed to build one: KiCad sources and the Python
generators they come from, firmware, a 3D-printable enclosure and JLCPCB manufacturing files.

> [!WARNING]
> **Development status: not yet verified on hardware.** The DF1 Rev A board has not been
> manufactured yet, and the firmware has only been tested on the host (MFM encoder/decoder,
> PLL and the WDATA capture arithmetic). Nothing has been tried against a real computer.
> Use copies of your disk images and start with write protection enabled.
> See [docs/compatibility.md](docs/compatibility.md) and [docs/bring-up.md](docs/bring-up.md).

<p align="center"><img src="docs/images/pcb_3d.png" alt="DeanFlux DF1 Rev A PCB" width="640"></p>

## Features

* RP2354B: core 1 runs the floppy bus (RDATA from PIO + DMA, write capture with a ~14 ns
  PIO timer and a digital PLL), core 0 runs USB, the image cache and the front panel
* Disk images on a USB stick (FAT/exFAT, TinyUSB mass-storage host + FatFs)
* Image sources: USB stick, or the internal **microSD card** (hinged, latching socket) as a
  permanent image library; copy from USB to SD from the menu
* 0.91" SSD1306 OLED and a **PCB-mounted rotary encoder with push button** in the front panel;
  simple menu: turn = move, push = OK, hold = menu/back
* **Drive-select jumpers** at the rear: machine (config file / PC / Shugart / Amiga) and
  drive DS0–DS3; Amiga drive ID for DF0–DF3 and HD detection
* Bus inputs through SN74LVC14A Schmitt triggers (5 V tolerant), open-drain outputs with
  BSS138K MOSFETs (2.5 &Omega; guaranteed at 1.8 V gate), 2.2 k&Omega; termination that can be
  disconnected with a solder jumper
* Powered from the standard floppy power connector (5 V only), polyfuse + TVS input protection
* Formats: Amiga ADF (DD 880K, HD 1760K at 150 rpm), raw IBM-layout sector images
  `IMG/IMA/ST/DSK` (720K, 800K, 1.44M); reading, sector writes and track formatting
* Interface profiles: IBM PC, Shugart, Amiga (select line, pin 2 and pin 34 configurable)
* Optional 8 MB QSPI PSRAM (U9, not fitted by default): detected and memory-tested at boot;
  advanced (flux/bitstream) image formats are only enabled when it is present
* 3D-printable enclosure with SFF-8301 3.5" mounting holes and an engraved lid

## Repository layout

```text
dean-flux/
├── README.md, CHANGELOG.md, CONTRIBUTING.md, LICENSE.md, THIRD_PARTY.md
├── LICENSES/                 full licence texts
├── firmware/                 C firmware (Pico SDK 2.2)
│   ├── src/                  bus engine, MFM, image cache, USB, UI
│   ├── boards/               board header for the DF1
│   ├── lib/fatfs/            FatFs R0.15 (third party)
│   ├── test/                 host unit tests
│   └── tools/                font converter
├── hardware/
│   ├── gen/                  Python generators - THE SOURCE of schematic and PCB
│   ├── kicad/                generated KiCad 10 project (deanflux_df1.*)
│   └── production/           Gerbers, BOM, CPL, stock check for JLCPCB
├── enclosure/                OpenSCAD model + STL files
└── docs/                     schematic PDF, compatibility, bring-up, review status, images
```

## Hardware (DF1 Rev A)

| Block | Part | LCSC |
|---|---|---|
| MCU | RP2354B, QFN-80 (RP2350B die + 2 MB flash), 12 MHz ABM8-272-T3 crystal | C39843328 |
| Core regulator | internal RP2350 switcher, Abracon AOTA-B201610S 3.3 µH (as specified by Raspberry Pi) | C42411119 |
| 3.3 V | AMS1117-3.3 with 100 µF tantalum output capacitor | C6186 |
| Power input | TE 171826-4 (Berg), 1.1 A polyfuse, SMAJ5.0A TVS | C590635, C269134 |
| Bus inputs | 2 × SN74LVC14A, 2.2 k&Omega; termination to 5 V via JP1 | C7663 |
| Bus outputs | 6 × BSS138K open drain, 4.7 k&Omega; gate pull-downs | C255592 |
| USB host | Molex 67643 USB-A, AP2171 1 A switch, USBLC6-2SC6 ESD, 144 µF bulk | C2798029 |
| Front panel | Bourns PEC09-2320F-S0015 encoder with switch (on the PCB), 1×4 OLED header | C22402590 |
| microSD | Molex 47219-2001 hinged socket, AO3401A card power switch | C164170, C15127 |
| Drive select | 2×4 right-angle header at the rear edge (J7) | C492432 |
| Floppy bus | 2×17 right-angle box header | C79866 |
| Optional | APS6404L-3SQN-SN 8 MB PSRAM (SOP-8), **not fitted**; QMI CS1 = GPIO47; detected automatically | C3028887 |

4-layer board, 82 × 141.5 mm, all parts on the top side. In1 is a solid GND plane, In2 a
solid 3V3 plane; signals use the outer layers only. The core regulator, crystal and the USB
pair are hand-routed and locked in the generator; everything else is autorouted with
Freerouting. Full ERC/DRC (`--severity-all`, schematic parity) report **0 violations**.

### Pin map (GPIO)

| GPIO | Signal | Bus pin | | GPIO | Signal |
|---|---|---|---|---|---|
| 4 | PIN2 in (DENSEL) | 2 | | 0 / 1 | USB VBUS enable / overcurrent flag |
| 5 | PIN2 out (DSKCHG) | 2 | | 2 / 3 / 20 / 21 | jumpers D0 / D1 / M0 / M1 (J7) |
| 22 | SEL3 (DS3) | 6 | | 24 / 25 | debug UART1 TX / RX (test pads) |
| | | | | 26 / 27 / 28 | SD CLK / CMD / DAT0 (SPI1) |
| | | | | 29 / 30 / 31 | SD DAT1 / DAT2 / DAT3 (CS) |
| | | | | 32 | SD card power (active low) |
| 6 | INDEX | 8 | | 34 / 35 | OLED SDA / SCL (I2C1) |
| 7 / 8 / 9 | SEL0 / SEL1 / SEL2 | 10 / 12 / 14 | | 36 / 37 / 38 | encoder A / B / push |
| 10 | MOTOR | 16 | | 39 | activity LED |
| 11 | DIR | 18 | | 40 | +5 V sense (ADC0) |
| 12 | STEP | 20 | | 47 | PSRAM CS (QMI CS1, optional) |
| 13 / 14 | WDATA / WGATE | 22 / 24 | | | |
| 15 / 16 | TRK00 / WPT | 26 / 28 | | | |
| 17 / 18 | RDATA / SIDE1 | 30 / 32 | | | |
| 19 | PIN34 (DSKCHG/RDY) | 34 | | | |

Polarity: inputs are inverted by the LVC14 (MCU reads 1 = line asserted/low); outputs drive
the MOSFETs (MCU writes 1 = pull the line low).

Test pads (labelled on the silkscreen): +5V, +3V3, +1V1, GND (2), VBUS, RDATA, WDATA,
WGATE, STEP, INDEX, TX, RX.

## Using it

### Image sources

* **USB stick first**: when a USB stick is plugged in, its images are used.
* **SD card otherwise**: without a USB stick DeanFlux runs from the internal microSD card
  (hinged socket inside the enclosure) - a permanent image library that works without any stick.
* With both present, the menu can switch to the other one (**Browse SD card** /
  **Browse USB stick**) and copy images from the stick to the card (**Copy to SD card**).
* Both FAT32 and exFAT work; images must be in the root directory.

### Front panel - one rule everywhere: TURN = move, PUSH = OK, HOLD (1 s) = menu / back

| Screen | Turn | Push | Hold |
|---|---|---|---|
| Home | open the image list | open the image list | menu |
| Image list | select image | insert it | menu |
| Menu | select item | run it | back to home |

Menu items (only shown when they apply): **Eject disk**, **Browse SD card** / **Browse USB
stick**, **Copy to SD card** (one image or `[All images]`; files already on the card are
never overwritten), **Info** (firmware, drive mode, SD card size, PSRAM), **Back**.
Unsaved writes are flushed before an eject; if that fails the image stays inserted and the
display shows `SAVE FAILED`. Other states: `READ ERROR`, `SOURCE LOST: DATA LOST`,
`USB OVERCURRENT!`. The list returns to the home screen after 10 s without input.

### Drive select jumpers (J7, rear)

The 2x4 jumper block next to the power connector reaches through the rear of the
enclosure, so it can be set with the drive installed - like on a real floppy drive.
A fitted jumper is a **1**.

| M1 M0 | Machine | | D1 D0 | Drive (select line) |
|---|---|---|---|---|
| – – | use `DEANFLUX.CFG` (default PC, DS1) | | – – | 0: DS0 / DF0 (pin 10) |
| – ● | PC | | – ● | 1: DS1 / DF1 (pin 12) |
| ● – | Shugart (Atari ST, CPC, synths, ...) | | ● – | 2: DS2 / DF2 (pin 14) |
| ● ● | Amiga (motor latch, /RDY, drive ID) | | ● ● | 3: DS3 / DF3 (pin 6) |

Typical settings: **PC** = M0 + D0 (DS1, for both cable positions of a twisted cable);
**Amiga DF0** = M1 + M0, no drive jumpers; **Amiga DF1** = M1 + M0 + D0; **Atari ST
drive A** = M1. When the machine is set by jumpers, `interface`, `select`, `pin2` and
`pin34` in `DEANFLUX.CFG` are ignored (`write-protect` and `index-needs-motor` still
apply). The display shows where the setting comes from, e.g. `Amiga DF0 jmp` or
`PC DS1 cfg`. In Amiga mode DeanFlux answers the Amiga drive-ID query (DD, or HD while an
HD ADF is inserted), so DF1–DF3 are recognised and HD disks are detected as HD.

### Configuration file

Copy [`firmware/DEANFLUX.CFG.example`](firmware/DEANFLUX.CFG.example) to the root of the
source as `DEANFLUX.CFG` (a `GOTEK.CFG` with the same syntax is read if it is missing). It is
read from the active source (USB stick or SD card).

| Host | `interface` | `select` |
|---|---|---|
| IBM PC, twisted cable (drive A) or drive B on a straight connector | `pc` | `s1` |
| Atari ST and other Shugart hosts | `shugart` | `s0` |
| Amiga DF0 / DF1 | `amiga` | `s0` / `s1` |

Supported images and known limitations are listed in
[docs/compatibility.md](docs/compatibility.md).

## Building the firmware

Requirements: Pico SDK **2.2.0**, `arm-none-eabi-gcc`, CMake.

```sh
cmake -S firmware -B build -DPICO_SDK_PATH=/path/to/pico-sdk
make -C build -j
# -> build/deanflux.uf2, build/deanflux.elf
```

Host tests (MFM layer, in-place sector patching, ID validation, PIO write timer model, and
the PSRAM format gate):

```sh
cc -O2 -Wall -Wextra -Ifirmware/src firmware/test/test_mfm.c firmware/src/mfm.c -o test_mfm && ./test_mfm
cc -Wall -Ifirmware/src firmware/test/test_formats.c firmware/src/formats.c -o test_formats && ./test_formats
cc -Wall -Wextra -Ifirmware/src firmware/test/test_logic.c -o test_logic && ./test_logic
```

### Optional PSRAM (U9)

U9 is an SOP-8 footprint for an 8 MB QSPI PSRAM (APS6404L-3SQN-SN, or pin-compatible
APS6404L-3SQR-SN / ESP-PSRAM64H), easy to solder by hand. At every boot the firmware reads
the chip ID on QMI chip select 1, switches it to QPI mode, maps it at `0x11000000` and runs
a walking-address and data-bit test. The result is shown on the display for 3 s and on the
idle screen:

| Display | Meaning |
|---|---|
| `PSRAM 8MB: adv. fmt` | chip found and tested; advanced formats enabled |
| `No PSRAM: basic fmt` | nothing fitted (normal); sector-image formats only |
| `PSRAM TEST FAILED` | a chip answered but failed the test (check soldering); treated as absent |

The advanced formats themselves (HFE, SCP) are registered but not implemented yet, so today
the gate only changes what the firmware reports.

### Flashing

Use the 3-pin SWD header **J5** (SWCLK, GND, SWDIO) with a Raspberry Pi Debug Probe or any
CMSIS-DAP adapter:

```sh
openocd -f interface/cmsis-dap.cfg -f target/rp2350.cfg -c "adapter speed 5000" \
        -c "program build/deanflux.elf verify reset exit"
```

The USB-A port is a **host** port. Do not use a USB A-to-A cable for BOOTSEL: it connects two
5 V supplies and is outside the USB specification. Released UF2/ELF files are attached to the
GitHub releases.

## Regenerating the hardware

`hardware/gen/design.py` is the single source of truth (parts, nets, LCSC numbers). Do not edit
the KiCad files by hand; they are overwritten.

```sh
cd hardware/gen
./build_all.sh                               # project, schematic, unrouted PCB, ERC
./route.sh /path/to/freerouting-2.6.0.jar    # autoroute, GND stitching, zone fill, DRC
python3 export_jlc.py --db jlcpcb-components.sqlite3   # Gerbers, BOM, CPL, stock check
```

Tools: KiCad 10 (`kicad-cli` and its Python module), Freerouting 2.6.0 (Java), and the daily
JLCPCB parts database from <https://cdfer.github.io/jlcpcb-parts-database/> for the stock check.

## Ordering the PCB (JLCPCB)

1. Upload `hardware/production/gerbers.zip`: 4 layers, 1.6 mm.
2. Choose PCBA on the top side and upload `bom.csv` and `cpl.csv`.
3. **Check the placement preview**, in particular pin 1 / polarity of U1, U2, U4–U7, D1, C40
   (tantalum), Q1–Q6 and SW3. `export_jlc.py` applies the usual rotation corrections, but
   JLC's preview is the final word.
4. `stock.txt` lists library type and stock at export time. L1 (AOTA-B201610S) and the
   encoder SW3 had low but sufficient stock for a 5-board run - check before ordering.
5. Through-hole parts (J1, J2, J3, J5, J6, J7, SW3) can be assembled by JLC or soldered by hand
   (Bourns does not recommend hand soldering the PEC09; keep it short and cool).

## Enclosure

Print `enclosure/stl/deanflux_base.stl` and `deanflux_lid.stl` (lid upside down; the logo is
engraved in the face that lies on the bed). M3 heat-set inserts, 4.0 mm OD:

* side and bottom drive-bay holes and the four lid posts: 5.7 mm long inserts
* the four PCB standoffs: 4 mm long inserts (the holes are blind)

The drive-select jumpers are reached through the opening next to the power connector
(column labels D0 D1 M0 M1 are engraved above it). The microSD socket is inside: remove the
lid to change the card. The encoder bushing goes through the bezel and is held by its nut; its small anti-rotation
lug fits a pocket inside the bezel (or clip it off). The OLED module slides into a pocket
behind its window - secure it with a drop of hot glue. Hole positions follow SFF-8301 with
M3 threads; some chassis use 6-32 UNC, so measure your bay.

<p align="center"><img src="docs/images/enclosure_open.png" alt="Enclosure with PCB" width="420">
<img src="docs/images/enclosure_lid.png" alt="Engraved lid" width="200"></p>

## Licences

| Part | Licence |
|---|---|
| Firmware (`firmware/`, except `lib/fatfs`) and tools | [MIT](LICENSES/MIT.txt) |
| Hardware: schematic, PCB, generators (`hardware/`) | [CERN-OHL-P-2.0](LICENSES/CERN-OHL-P-2.0.txt) |
| Mechanical design (`enclosure/`) | [CERN-OHL-P-2.0](LICENSES/CERN-OHL-P-2.0.txt) |
| Documentation and images (`docs/`, `*.md`) | [CC-BY-4.0](LICENSES/CC-BY-4.0.txt) |

Third-party components keep their own licences; see [THIRD_PARTY.md](THIRD_PARTY.md).
DeanFlux is an independent project and is not affiliated with Gotek, FlashFloppy or
Raspberry Pi Ltd.

---

<p align="center"><b>DeanFlux</b> – open hardware for vintage computers. A Dean Electronics project.</p>
