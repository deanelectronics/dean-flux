#!/bin/sh
# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
# Autoroute with Freerouting, then refill zones and run DRC.
# usage: ./route.sh /path/to/freerouting-2.6.0.jar [max_passes]
set -e
JAR=${1:?usage: route.sh /path/to/freerouting.jar [passes]}
PASSES=${2:-50}
cd "$(dirname "$0")"
python3 route.py export
java -jar "$JAR" -de ../kicad/deanflux_df1.dsn -do ../kicad/deanflux_df1.ses -mp "$PASSES" --gui.enabled=false
python3 route.py import
