#!/bin/sh
# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
# Regenerate everything from design.py.  NOTE: gen_pcb.py rebuilds the board
# from scratch and DISCARDS ROUTING - run route.sh afterwards.
set -e
cd "$(dirname "$0")"
python3 gen_pro.py
python3 gen_sch.py
python3 gen_pcb.py
kicad-cli sch erc --severity-all -o ../kicad/erc.rpt ../kicad/deanflux_df1.kicad_sch
echo "now run: ./route.sh /path/to/freerouting-2.6.0.jar   then: python3 export_jlc.py --db <parts.sqlite3>"
