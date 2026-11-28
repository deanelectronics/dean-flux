# Design review status

Two static reviews of the Gotek-clone prototype (2026-11-28) preceded DF1 Rev A / firmware
0.2: an external technical review (IDs HW, ME, FW, QA below) and an internal code and design
review (marked "int."). This page records what was done for every point.
Nothing here has been verified on hardware yet; see [bring-up.md](bring-up.md).

Status: **fixed** = changed in this revision, **partly** = mitigated with a remaining
limitation, **open** = deliberately left for later, **no change** = reviewed and kept.

## Hardware

| ID | Topic | Status | What was done |
|---|---|---|---|
| HW01 | USB not routed as a pair | fixed | R5/R6 moved next to U1; the complete D+/D− path is hand-routed and locked: F.Cu only, no vias, parallel, 73.7 / 76.1 mm (was 78 / 85 mm on two layers). 22 &Omega; kept (JLC Basic; 27 &Omega; exists only as Extended, irrelevant at 12 Mbit/s) |
| HW02 | core regulator layout | fixed | AOTA-B201610S (the inductor Raspberry Pi specifies) placed at VREG_LX; LX is 1.45 mm on F.Cu without vias (was 9.8 mm, 2 vias, 0.15 mm on B.Cu); FB taken at the output capacitor; AVDD RC routed away from LX; VIN via under the package; PGND tied to the exposed pad. All locked in `gen_pcb.py` |
| HW03 | AMS1117 with ceramic output capacitor | fixed | the AMS datasheet requires 22 µF solid tantalum: 100 µF tantalum C40 added, C4 now 22 µF 0805 |
| HW04 | BSS138 at 3.3 V gate | fixed | BSS138K: 2.5 &Omega; guaranteed at V<sub>GS</sub> = 1.8 V, 58 pF (fast enough for HD RDATA); gate pull-downs 4.7 k&Omega; for RP2350 erratum E9 (int.) |
| HW05 | permanent termination | fixed | 2.2 k&Omega; (half the load of 1 k&Omega;) fed through solder jumper JP1, which can be cut |
| HW06 | USB A-to-A for BOOTSEL | fixed (docs) | instruction removed; SWD is the documented method. (AP2171 blocks reverse current, but firmware would enable VBUS) |
| HW07 | 5 V paths / VBUS capacitance | fixed | +5V, +5V_IN, VBUS in a 0.8 mm "Supply" net class; 100 µF added on VBUS (144 µF nominal) |
| HW08 | Berg connector / protection | partly | 1.1 A polyfuse ahead of the SMAJ5.0A (12 V on the 5 V pin trips F1 instead of feeding the board); pins labelled `5V G G NC` on the silkscreen. Footprint vs. a physical connector and cable still to be checked at bring-up |
| HW09 | optional PSRAM footprint | fixed | kept DNP by design decision; part number corrected to the SOP-8 APS6404L-3SQN-SN (the LCSC number pointed to a USON-8 variant). Firmware 0.3 detects the chip at boot (ID + QPI setup + memory test) and gates advanced formats on it |
| HW10 | DRC only on errors | fixed | `route.py` and `build_all.sh` run ERC/DRC with `--severity-all` and schematic parity: 0 violations. A custom rule allows single-spoke thermals on GND pour pads (every such pad also has a via to the GND plane) |
| HW11 | QFN, footprints, production data | partly | README documents the JLC preview checks; J3 documented as a pin header; `74HC14` library symbol kept (pin-compatible, value/MPN say SN74LVC14APW). Physical assembly preview remains a manual step |
| HW12 | test points, UART | fixed | 13 labelled test pads (supplies, VBUS, RDATA, WDATA, WGATE, STEP, INDEX, debug UART on GPIO20/21); +5 V shown on the OLED via VSENSE. The LED stays internal (the OLED shows activity) |
| int. | rotary encoder | fixed | Bourns PEC09-2320F-S0015 mounted on the PCB (shaft 6.5 mm above the board, M7 bushing through the bezel) with 10 k / 10 k / 10 nF filters; front notch removed |
| int. | encoder module vs. lid | fixed | obsolete (module replaced by the PCB-mounted encoder) |

## Mechanics

| ID | Topic | Status | What was done |
|---|---|---|---|
| ME01 | connector openings | partly | openings checked against footprint dimensions; still to be test-fitted with real connectors and cables |
| ME02 | OLED / encoder | fixed | encoder hole at the exact shaft height with anti-rotation lug pockets; OLED frame clipped above the PCB (it overlapped by 0.3 mm, int.) and the lid lip notched where it collided with the frame (int.) |
| ME03 | through holes in PCB standoffs | fixed | blind holes for 4 mm inserts, 1.4 mm floor left |
| ME04 | final test fit | open | print and fit before production |
| int. | lid posts | fixed | 7.2 mm posts: 0.7 mm clear of the now full-width PCB, fused into the walls (a tangent 7.0 mm post produced a non-manifold STL) |

## Firmware

| ID | Topic | Status | What was done |
|---|---|---|---|
| FW01 | DMA control channel walks off its register pair | fixed | control channel read/write addresses rewound in the DMA IRQ and at every stream start; chaining disabled before aborts |
| FW02 | index from DMA completion | fixed | index delayed by the PIO FIFO lead; idle index (seek, loading, beyond the image) keeps the same phase; rotation time from the geometry |
| FW03 | stale FIFO on side change | fixed | side changes handled in the main loop: stop, clear FIFO, restart at the real output position |
| FW04 | IRQ races | fixed | DMA/PIO only reconfigured in the core-1 main loop with interrupts disabled; ISRs only publish state. The stream now also restarts when the head returns to an already encoded cylinder (int.: it stayed silent before) |
| FW05 | finite WDATA DMA | fixed | endless transfer mode (RP2350). Ring overrun is not detected; the ring holds 16–32 ms and the main loop never blocks during a write |
| FW06 | WDATA tick formula | fixed | the formula was wrong (`2*x+3` instead of `2*~x+3`): every write failed (int.). Verified with a cycle-accurate model of the PIO program in `test_mfm.c`; drain with timeout; re-entrant WGATE refused and counted |
| FW07 | cache ownership | fixed | slot being encoded/streamed is pinned (`busy_cyl`); `valid`/`dirty` published under the lock; write identity (cylinder/side) captured per session |
| FW08 | dirty flag cleared before the write | fixed | cleared only after seek + full write + sync succeeded and no newer host write happened (`wver`); failures are retried and shown |
| FW09 | failed read published as valid | fixed | slot valid only after a complete read; failures free the slot and back off 2 s |
| FW10 | USB loss / eject | fixed | eject is a core 0/1 handshake (stop streaming, abort write, ack) before flushing; failed flush keeps the image; USB removal reports lost data |
| FW11 | TinyUSB status ignored | fixed | CSW status and residue checked, 3 s timeout, `busy` reset on every error path |
| FW12 | CTRL_SYNC | no change | every WRITE(10) already completed with a good CSW; documented. Safe removal = eject first |
| FW13 | write protect sticks | fixed | per-file read-only flag separate from the global setting |
| FW14 | sector prediction | fixed | position now taken at the PIO output (FIFO lead removed - it was ~288 cells, enough to pick the wrong sector) |
| FW15 | ID validation | fixed | IBM: ID CRC + C/H/N must match; Amiga: format byte, track, sector range, header and data checksums; deleted marks rejected. Negative tests added |
| FW16 | RDY/RDATA/INDEX gating | partly | RDATA gated by selected + inserted; no spin-up delay (not needed by known hosts) |
| FW17 | select lines / pin 2 | partly | PC/Shugart/Amiga mapping reviewed (S1 + motor on pin 16 is correct for both cable positions); config changes now re-evaluate select/motor at once. Pin 6 (DS3) is now wired (GPIO22) and the drive can also be set with the J7 jumpers |
| FW18 | Amiga HD timing | fixed | 150 rpm with 2 µs cells (400 ms/rev); drive ID still missing (documented) |
| FW19 | formatting claims | fixed (docs) | README/compatibility describe exactly what formatting supports |
| FW20 | geometry detection | partly | 64-bit size check, files > 4 MiB rejected, formats documented; no BPB check |
| FW21 | test timing | fixed | timing derived from each format's cell length; patch, negative and PIO tests added |
| FW22 | encoder/button/I2C | fixed | atomic encoder read, initial state from the pins, stable-time debounce, I2C with timeouts and re-init; internal pulls off (external 10 k + 10 k would form a divider, int.) |
| FW23 | init and config between cores | fixed | spinlock and cache initialised before core 1 starts; config published with a generation counter and copied by core 1 |
| FW24 | overcurrent, watchdog | fixed | VBUS switched off after 500 ms of overcurrent, retried after 5 s; watchdog fed only while core 1 makes progress |
| FW25 | storage limits | partly | non-512-byte sticks refused with a message; skipped files indicated (`+`); limits documented |

## Process

| ID | Topic | Status | What was done |
|---|---|---|---|
| QA01 | independent format tests | open | fixtures from real hosts/media needed |
| QA02 | fault-injection tests | partly | negative decoder tests added; USB/FatFs fault injection still to do |
| QA03 | reproducible build | partly | SDK version pinned in docs, release with SHA-256; CI still to do |
| QA04 | generators and release | fixed | all fixes made in the generators; full ERC/DRC; production files regenerated from the same revision; temporary files ignored |
