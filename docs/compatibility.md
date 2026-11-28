# Compatibility

**Status (firmware 0.2, DF1 Rev A): nothing has been verified on real hardware yet.**
This page lists what the firmware is designed to do. Each entry moves to the
"verified" table only after a test on a physical host, with the host, cable,
configuration and image recorded.

## Verified

| Host | Interface / select | Images | Read | Write | Format | Tested by / date |
|---|---|---|---|---|---|---|
| – | – | – | – | – | – | – |

## Image formats

| Extension | Size | Geometry | Rotation | Notes |
|---|---|---|---|---|
| `.adf` | 901 120 | Amiga DD, 80 × 2 × 11 | 300 rpm, 2 µs cells | |
| `.adf` | 1 802 240 | Amiga HD, 80 × 2 × 22 | **150 rpm**, 2 µs cells | as a real Amiga HD drive; in Amiga mode the drive reports the HD drive ID while an HD image is inserted |
| `.img .ima .st .dsk` | 737 280 | IBM 720K, 9 sectors | 300 rpm, 250 kbit/s | 78–84 cylinders accepted |
| `.img .ima .st .dsk` | 819 200 | 800K (Atari), 10 sectors | 300 rpm, 250 kbit/s | |
| `.img .ima .st .dsk` | 1 474 560 | IBM 1.44M, 18 sectors | 300 rpm, 500 kbit/s | |

`.dsk` is only accepted as a raw sector image of one of the sizes above (container formats
such as Amstrad/CPC DSK are not supported). Files larger than 4 MiB are rejected.

## Writing

* IBM: single-sector writes (data field only, sector predicted from the rotational position
  and confirmed by the ID field when the host writes one), multi-sector writes and standard
  track formatting with the existing geometry (512-byte sectors, same sector count).
* Amiga: whole-track writes; every sector's format byte, track number, header checksum and
  data checksum must be valid or the sector is rejected.
* Rejected (counted as write errors, image unchanged): bad CRC/checksum, an ID field for a
  different cylinder/head or sector size, deleted-data marks, sectors outside the geometry.
* Written sectors are kept in RAM and saved to the stick about 300 ms after the host stops
  writing. Always eject (hold -> Eject disk) before removing the stick.

## Not supported (yet)

* Flux formats (HFE, SCP, IPF), copy-protected disks, non-512-byte sectors, single-sided
  or 40-track images, 360K / 1.2M 5.25" formats
* Sub-directories on the USB stick or SD card (images must be in the root; max. 200 files,
  names up to 63 bytes)
* USB sticks with a logical sector size other than 512 bytes
* SD cards are driven in SPI mode (about 2–3 MB/s, plenty for disk images); the board is
  wired for a later 4-bit SDIO driver
* Firmware update from the USB stick (use SWD)
* Advanced formats (HFE, SCP): gated on the optional PSRAM (U9) at boot, decoders not written

## Bus signals per interface

| Pin | PC | Shugart | Amiga |
|---|---|---|---|
| 2 | density in (ignored) | DSKCHG out | /CHNG out |
| 8 | INDEX | INDEX | INDEX |
| 6/10/12/14 | DS3/DS0/DS1/DS2: `select` line or J7 jumpers | select | DF3/DF0/DF1/DF2 (motor latched on select) |
| 16 | MOTOR | MOTOR | MOTOR |
| 26 | TRK00 | TRK00 | TRK00 |
| 28 | WPT | WPT | WPT |
| 30 | RDATA | RDATA | RDATA |
| 34 | DSKCHG | READY | /RDY; drive ID while the motor is off |

DSKCHG is set on every insert/eject and cleared by a step pulse while a disk is inserted.
Outputs are only driven while the drive is selected.
