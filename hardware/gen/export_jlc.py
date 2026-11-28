# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
"""Produce JLCPCB order files in hardware/production/:

  gerbers.zip   - Gerbers + Excellon drill (kicad-cli)
  bom.csv       - Comment, Designator, Footprint, LCSC Part #   (DNP excluded)
  cpl.csv       - Designator, Mid X, Mid Y, Layer, Rotation      (DNP excluded)
  stock.txt     - stock / Basic-Extended check (if a parts DB is given)

Usage: python3 export_jlc.py [--db path/to/jlcpcb-components.sqlite3]
The DB is the daily dump from https://cdfer.github.io/jlcpcb-parts-database/.
"""
import argparse
import csv
import os
import re
import shutil
import sqlite3
import subprocess
import tempfile
import zipfile

import design

HERE = os.path.dirname(os.path.abspath(__file__))
KDIR = os.path.normpath(os.path.join(HERE, "..", "kicad"))
PCB = os.path.join(KDIR, "deanflux_df1.kicad_pcb")
OUTDIR = os.path.normpath(os.path.join(HERE, "..", "production"))

# JLC's footprint orientation differs from KiCad's for some packages.
# Values follow the widely used kicad-jlcpcb-tools rotation table.
# ALWAYS check the placement preview on the JLC order page.
ROT_FIX = [
    (r"^SOT-223", 180), (r"^SOT-23", 180), (r"^QFN-", 270), (r"^TSSOP-", 270),
    (r"^SOIC-", 270), (r"^D_SMA", 180),
]


def rot_fix(fp_name):
    for pat, deg in ROT_FIX:
        if re.search(pat, fp_name):
            return deg
    return 0


def run(cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, check=True)


def gerbers():
    tmp = tempfile.mkdtemp()
    run(["kicad-cli", "pcb", "export", "gerbers", "--no-protel-ext", "-o", tmp + "/",
         "--layers", "F.Cu,In1.Cu,In2.Cu,B.Cu,F.Paste,B.Paste,F.SilkS,B.SilkS,F.Mask,B.Mask,Edge.Cuts",
         PCB])
    run(["kicad-cli", "pcb", "export", "drill", "--format", "excellon", "--excellon-separate-th",
         "--generate-map", "--map-format", "gerberx2", "-o", tmp + "/", PCB])
    zpath = os.path.join(OUTDIR, "gerbers.zip")
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(os.listdir(tmp)):
            z.write(os.path.join(tmp, f), f)
    shutil.rmtree(tmp)
    print("wrote", zpath)


def bom():
    groups = {}
    for p in design.PARTS:
        if p["dnp"] or not p["lcsc"]:
            continue
        key = (p["lcsc"], p["value"], p["fp"].split(":")[1])
        groups.setdefault(key, []).append(p["ref"])
    path = os.path.join(OUTDIR, "bom.csv")
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["Comment", "Designator", "Footprint", "LCSC Part #"])
        for (lcsc, val, fp), refs in sorted(groups.items(), key=lambda kv: kv[1][0]):
            w.writerow([val, ",".join(sorted(refs, key=natkey)), fp, lcsc])
    print("wrote", path, "(%d lines)" % len(groups))
    return groups


def natkey(s):
    return [int(t) if t.isdigit() else t for t in re.split(r"(\d+)", s)]


def cpl():
    tmp = tempfile.mktemp(suffix=".csv")
    run(["kicad-cli", "pcb", "export", "pos", "--format", "csv", "--units", "mm",
         "--side", "both", "--exclude-dnp", "-o", tmp, PCB])
    fps = {p["ref"]: p for p in design.PARTS}
    path = os.path.join(OUTDIR, "cpl.csv")
    with open(tmp) as fin, open(path, "w", newline="") as fout:
        r = csv.DictReader(fin)
        w = csv.writer(fout)
        w.writerow(["Designator", "Mid X", "Mid Y", "Layer", "Rotation"])
        for row in r:
            ref = row["Ref"]
            if ref not in fps or fps[ref]["dnp"] or not fps[ref]["lcsc"]:
                continue
            fpname = fps[ref]["fp"].split(":")[1]
            rot = (float(row["Rot"]) + rot_fix(fpname)) % 360
            w.writerow([ref, "%.4fmm" % float(row["PosX"]), "%.4fmm" % float(row["PosY"]),
                        "Top" if row["Side"].lower().startswith("top") else "Bottom", "%g" % rot])
    os.remove(tmp)
    print("wrote", path)


def stock(groups, db, qty):
    c = sqlite3.connect("file:%s?mode=ro" % db, uri=True)
    path = os.path.join(OUTDIR, "stock.txt")
    lines, problems = [], 0
    n_ext = 0
    for (lcsc, val, fp), refs in sorted(groups.items(), key=lambda kv: kv[1][0]):
        r = c.execute("select library_type, preferred, stock, mfr from jlc_components where lcsc=?",
                      (int(lcsc[1:]),)).fetchone()
        need = len(refs) * qty
        if not r:
            lines.append("%-10s %-24s NOT FOUND IN DB" % (lcsc, val))
            problems += 1
            continue
        kind = "BASIC" if r[0] == "base" else ("PREFERRED" if r[1] else "EXTENDED")
        n_ext += kind == "EXTENDED"
        flag = "" if r[2] >= max(need, 1000) else "  <-- LOW STOCK"
        problems += bool(flag)
        lines.append("%-10s %-9s stock=%-9d need=%-5d %-22s %s%s" % (lcsc, kind, r[2], need, r[3][:22], ",".join(refs)[:40], flag))
    meta = ""
    lines.append("")
    lines.append("Extended part types (JLC loading fee each): %d" % n_ext)
    lines.append("Problems: %d" % problems)
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))
    print("wrote", path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--db", help="jlcpcb-components.sqlite3 for stock check")
    ap.add_argument("--qty", type=int, default=5, help="boards to assemble (for stock check)")
    ap.add_argument("--no-gerbers", action="store_true")
    a = ap.parse_args()
    os.makedirs(OUTDIR, exist_ok=True)
    if not a.no_gerbers:
        gerbers()
    groups = bom()
    cpl()
    if a.db:
        stock(groups, a.db, a.qty)


if __name__ == "__main__":
    main()
