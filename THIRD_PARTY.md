# Third-party material

| Component | Where | Licence | Notes |
|---|---|---|---|
| FatFs R0.15 w/patch1, (C) ChaN | `firmware/lib/fatfs/` | FatFs licence (BSD-style, 1 clause) | [LICENSES/LicenseRef-FatFs.txt](LICENSES/LicenseRef-FatFs.txt); `ffconf.h` is configured for this project |
| `pico_sdk_import.cmake`, (C) Raspberry Pi Ltd | `firmware/` | BSD-3-Clause | [LICENSES/BSD-3-Clause.txt](LICENSES/BSD-3-Clause.txt); copied unchanged from the Pico SDK |
| X11 "misc-fixed" 5x7 font | `firmware/src/font5x7.h` | public domain | converted by `firmware/tools/pcf2font.py` |
| Raspberry Pi Pico SDK 2.2.0, TinyUSB | fetched at build time, not in this repository | BSD-3-Clause / MIT | linked into the firmware binary; their notices apply to released UF2 files |
| KiCad standard symbols, footprints and 3D models | embedded in `hardware/kicad/*` | CC-BY-SA-4.0 with the KiCad libraries exception | the exception allows their use in designs under any licence |
| `TE_171826-4_1x04_P2.50mm_Horizontal` footprint | `hardware/kicad/deanflux.pretty/` | CERN-OHL-P-2.0 | drawn for this project from TE drawing C-171826 |
| Freerouting 2.6.0 | build tool only | GPL-3.0 | not distributed; used to autoroute the PCB |
| JLCPCB parts database (cdfer) | build-time data only | see its project page | used for the stock check, not distributed |
