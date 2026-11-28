# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
"""Autoroute the board with Freerouting and finish it (zones, DRC).

    python3 route.py export            # writes ../kicad/deanflux_df1.dsn
    java -jar freerouting-2.6.0.jar -de ../kicad/deanflux_df1.dsn -do ../kicad/deanflux_df1.ses -mp 50
    python3 route.py import            # imports the .ses, fills zones, saves, runs DRC

or simply:  ./route.sh /path/to/freerouting-2.6.0.jar
Freerouting: https://github.com/freerouting/freerouting/releases (v2.6.0,
sha256 a2929fe37767a71d119f52ac99a1615a9aa2b0538742fa514ddafd72a7785729)
"""
import os
import subprocess
import sys

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
KDIR = os.path.normpath(os.path.join(HERE, "..", "kicad"))
PCB = os.path.join(KDIR, "deanflux_df1.kicad_pcb")
DSN = os.path.join(KDIR, "deanflux_df1.dsn")
SES = os.path.join(KDIR, "deanflux_df1.ses")


def export():
    b = pcbnew.LoadBoard(PCB)
    # Only the inner planes (In1 GND, In2 3V3) go to Freerouting; the outer GND
    # pours would make it treat F.Cu/B.Cu as plane layers.  They are kept in the
    # .kicad_pcb and refilled after import.
    for z in list(b.Zones()):
        if z.GetLayer() in (pcbnew.F_Cu, pcbnew.B_Cu):
            b.Remove(z)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    if not pcbnew.ExportSpecctraDSN(b, DSN):
        sys.exit("DSN export failed")
    # KiCad writes the absolute path into the header; keep the file portable
    with open(DSN) as f:
        txt = f.read()
    with open(DSN, "w") as f:
        f.write(txt.replace('(pcb "%s"' % DSN, '(pcb "%s"' % os.path.basename(DSN), 1))
    print("wrote", DSN)


def _clear(b, pos, r, net, items, margin):
    """True if a via of radius r at pos keeps `margin` to all foreign copper."""
    circ = pcbnew.SHAPE_CIRCLE(pos, r)
    for it, layer in items:
        if it.GetNetCode() == net:
            continue
        if it.GetEffectiveShape(layer).Collide(circ, margin):
            return False
    return True


def stitch_gnd_vias(b, maxdist=1.0, via=(0.6, 0.3), margin=0.2):
    """Give every capacitor GND pad its own via to the In1 GND plane when
    the autorouter did not put one within `maxdist` mm."""
    mm = pcbnew.FromMM
    gnd = b.FindNet("GND")
    vias = [t.GetPosition() for t in b.GetTracks()
            if t.GetClass() == "PCB_VIA" and t.GetNetCode() == gnd.GetNetCode()]
    items = []
    for layer in (pcbnew.F_Cu, pcbnew.B_Cu):
        items += [(t, layer) for t in b.GetTracks() if t.IsOnLayer(layer)]
        items += [(p, layer) for f in b.Footprints() for p in f.Pads() if p.IsOnLayer(layer)]
    added = []
    for f in b.Footprints():
        if not f.GetReference().startswith("C"):
            continue
        for pad in f.Pads():
            if pad.GetNetCode() != gnd.GetNetCode():
                continue
            pp = pad.GetPosition()
            if any((v - pp).EuclideanNorm() < mm(maxdist) for v in vias):
                continue
            # candidates: away from the other pad first, then sideways
            other = [p for p in f.Pads() if p is not pad and p.GetNumber() != pad.GetNumber()][0]
            d = pp - other.GetPosition()
            n = d.EuclideanNorm() or 1
            ux, uy = d.x / n, d.y / n
            cands = []
            for dist in (0.75, 0.9, 1.1, 1.4, 1.7):
                for sx, sy in ((ux, uy), (-uy, ux), (uy, -ux),
                               (ux - uy, uy + ux), (ux + uy, uy - ux)):
                    k = (sx * sx + sy * sy) ** 0.5
                    cands.append(pcbnew.VECTOR2I(int(pp.x + mm(dist) * sx / k),
                                                 int(pp.y + mm(dist) * sy / k)))
            all_vias = [t.GetPosition() for t in b.GetTracks() if t.GetClass() == "PCB_VIA"]
            for c in cands:
                if not _clear(b, c, mm(via[0] / 2), gnd.GetNetCode(), items, mm(margin)):
                    continue
                # hole-to-hole: keep clear of every via, whatever its net
                if any((v - c).EuclideanNorm() < mm(via[0] + 0.3) for v in all_vias):
                    continue
                # the stub track must also clear foreign copper
                seg = pcbnew.SHAPE_SEGMENT(pp, c, mm(0.3))
                if any(it.GetNetCode() != gnd.GetNetCode() and layer == pcbnew.F_Cu
                       and it.GetEffectiveShape(layer).Collide(seg, mm(margin))
                       for it, layer in items):
                    continue
                v = pcbnew.PCB_VIA(b)
                v.SetPosition(c)
                v.SetWidth(mm(via[0]))
                v.SetDrill(mm(via[1]))
                v.SetNet(gnd)
                b.Add(v)
                t = pcbnew.PCB_TRACK(b)
                t.SetStart(pp)
                t.SetEnd(c)
                t.SetWidth(mm(0.3))
                t.SetLayer(pcbnew.F_Cu)
                t.SetNet(gnd)
                b.Add(t)
                items += [(v, pcbnew.F_Cu), (v, pcbnew.B_Cu), (t, pcbnew.F_Cu)]
                vias.append(c)
                added.append(f.GetReference())
                break
            else:
                print("WARN no room for GND via at", f.GetReference())
    print("GND stitching vias added:", added)


def solid_gnd_header(b):
    """The box header's GND pins sit between signal pins, so the outer pours
    can only reach them as slivers; connect them solid instead of thermal."""
    for p in b.FindFootprintByReference("J6").Pads():
        if p.GetNetname() == "GND":
            p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)


def widen_necks(b, minw=0.127):
    """Freerouting necks tracks down to 0.1 mm at fine-pitch pads; bring them
    up to the board minimum (DRC checks the resulting clearance)."""
    n = 0
    for t in b.GetTracks():
        if t.GetClass() == "PCB_TRACK" and t.GetWidth() < pcbnew.FromMM(minw):
            t.SetWidth(pcbnew.FromMM(minw))
            n += 1
    print("necked-down tracks widened:", n)


def import_():
    b = pcbnew.LoadBoard(PCB)
    if not pcbnew.ImportSpecctraSES(b, SES):
        sys.exit("SES import failed")
    # the crystal nets and the regulator switch node are hand-routed and
    # locked in gen_pcb.py; drop any extra stubs/loops Freerouting adds
    for t in list(b.GetTracks()):
        if t.GetNetname() in ("XIN", "XOUT", "XO_X", "VREG_LX", "USB_DM", "USB_DP",
                              "USB_DN_C", "USB_DP_C") and not t.IsLocked():
            b.Delete(t)          # (Remove() leaves KiCad 10's SWIG track list broken)
    stitch_gnd_vias(b)
    solid_gnd_header(b)
    widen_necks(b)
    pcbnew.ZONE_FILLER(b).Fill(b.Zones())
    b.Save(PCB)
    print("routed board saved:", PCB)
    rpt = os.path.join(KDIR, "drc.rpt")
    subprocess.run(["kicad-cli", "pcb", "drc", "--schematic-parity", "--severity-all",
                    "-o", rpt, PCB])
    print(open(rpt).read()[-1500:])


if __name__ == "__main__":
    {"export": export, "import": import_}[sys.argv[1]]()
