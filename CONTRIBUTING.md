# Contributing to DeanFlux

Thanks for helping! Bug reports, test results and pull requests are all welcome.

## Test reports are the most valuable contribution

DeanFlux has not been verified on many hosts yet. If you build one, please open an issue
with: host computer and controller, cable (twisted/straight, drive position), your
`DEANFLUX.CFG`, image file(s) and what worked (read / write / format). Confirmed results go
into [docs/compatibility.md](docs/compatibility.md).

## Ground rules

* **Hardware**: edit `hardware/gen/design.py` / `gen_pcb.py`, never the generated KiCad
  files. Run `build_all.sh` and `route.sh`, and include the ERC/DRC results (all severities,
  0 violations) in the pull request. Do not commit hand edits to `hardware/kicad/*`.
* **Firmware**: keep `-Wall -Wextra` clean and run the host tests
  (`firmware/test/test_mfm.c`). Real-time code lives on core 1; DMA/PIO are reconfigured only
  from its main loop.
* Never claim compatibility that has not been tested on real hardware.
* New files carry an `SPDX-License-Identifier` matching [LICENSE.md](LICENSE.md). By
  contributing you agree that your contribution is licensed under those terms.
* Keep third-party code in its own directory with its licence (see
  [THIRD_PARTY.md](THIRD_PARTY.md)).

## Commit messages

Short summary line (imperative), blank line, then what and why. Mention the review/issue
ID if there is one.
