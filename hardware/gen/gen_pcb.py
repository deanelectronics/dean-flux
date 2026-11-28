# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
"""Build the (unrouted) PCB from design.py with placement, outline and zones.

Board coordinates == enclosure coordinates (mm):
  x: 0..101.6 across the drive, y: 0 (front bezel) .. 146 (rear, connectors).
Top view with the front at the top of the screen; therefore the *front view*
left/right is mirrored: USB (x small) appears on the right of the bezel.
"""
import math
import os
import sys

import pcbnew

import design
import kilib

HERE = os.path.dirname(os.path.abspath(__file__))
KDIR = os.path.join(HERE, "..", "kicad")
OUT = os.path.join(KDIR, "deanflux_df1.kicad_pcb")
FPDIR = "/usr/share/kicad/footprints"

mm = pcbnew.FromMM

# ----------------------------------------------------------------- outline
X0, X1 = 9.8, 91.8          # clear of the SFF-8301 side/bottom screw bosses
Y0, Y1 = 2.5, 144.0         # front panel inner face .. rear
OUTLINE = [(X0, Y0), (X1, Y0), (X1, Y1), (X0, Y1)]
HOLES = [(14.0, 40.0), (87.6, 40.0), (14.0, 110.0), (88.0, 110.0)]  # M3 PCB mounting

# ----------------------------------------------------------------- placement
# ref: (x, y, rotation_deg)   (rotation CCW, KiCad convention)
P = {}
J6_PIN1 = (84.0, 132.2)


def busx(pin):
    """x coordinate of an even (signal) pin of J6."""
    return J6_PIN1[0] - 2.54 * (pin // 2 - 1)


P["J6"] = (J6_PIN1[0], J6_PIN1[1], -90)
for _i, (_x, _y) in enumerate(HOLES):
    P["H%d" % (_i + 1)] = (_x, _y, 0)
P["J1"] = (14.0, 134.2, 0)                 # Berg, mating face toward rear
P["J2"] = (24.0, 13.5, 180)                # USB-A, mating face toward front
P["J3"] = (36.0, 30.0, 90)                 # OLED header, plug from front
# Encoder: pad A at the origin, shaft along footprint +x.  Rotated 90 deg the
# shaft points to the front (-y); its mounting surface is 5.0 mm in front of
# the A/B/C row and must sit on the bezel's inner face (y = Y0).  Shaft axis
# x = 78.6 (enclosure.scad enc_x), 6.5 mm above the board.
ENC_SHAFT_X = 78.6
P["SW3"] = (ENC_SHAFT_X + 2.5, Y0 + 5.0, 90)
# RC filters (10k pull-up, 10k series, 10nF) behind the encoder
for _k, _x in enumerate((84.0, 73.5, 88.5)):          # A, B, SW
    P["R%d" % (40 + 2 * _k)] = (_x, 18.6, 90)
    P["R%d" % (41 + 2 * _k)] = (_x, 21.2, 90)
    P["C%d" % (37 + _k)] = (_x, 23.8, 90)
P["J5"] = (80.0, 58.0, 0)                  # SWD, plug from right side
P["U1"] = (50.0, 76.0, 90)                 # floppy GPIO side faces rear

# power (rear left)
P.update({"D1": (17.5, 127.0, 180), "C1": (13.0, 120.0, 90), "C2": (16.0, 120.0, 90),
          "U2": (27.0, 121.0, 0), "C3": (20.5, 120.0, 90), "C4": (33.5, 121.0, 90),
          "C5": (36.0, 121.0, 90), "C40": (39.6, 121.0, 90), "F1": (24.5, 128.4, 90),
          "D2": (84.0, 72.0, 0), "R11": (84.0, 74.5, 0),
          "R12": (58.0, 66.0, 90), "R13": (60.0, 66.0, 90), "C33": (62.0, 66.0, 90)})
# USB (front left tongue)
P.update({"U5": (21.0, 21.0, 90),
          "U4": (14.5, 22.0, 90), "C30": (13.0, 27.5, 90), "R7": (16.0, 27.5, 90),
          "R8": (14.5, 31.0, 0), "C31": (30.5, 21.0, 0), "C32": (30.5, 24.0, 0),
          "C41": (30.5, 27.2, 0)})
# UI pull-ups
P.update({"R9": (38.0, 35.5, 0), "R10": (41.0, 35.5, 0)})
# USB series resistors next to the MCU (pins 66/67 on U1's left side)
P.update({"R5": (38.8, 74.0, 180), "R6": (38.8, 75.1, 180),
          # OTP/QSPI_IOVDD decoupling moved off the USB escape (pins 68/69 get
          # a shared via to the In2 3V3 plane instead, see USB_ROUTES)
          "C25": (38.8, 76.5, 0), "C26": (38.8, 77.6, 0)})
# Core regulator, hand-placed per the RP2350 hardware design guide: L1 right
# at VREG_LX (pin 63) on F.Cu, output cap at L1, FB taken at the output cap,
# AVDD RC filter away from the switch node, VIN via under the package.
P.update({"L1": (43.1, 72.25, 90), "C23": (40.9, 71.5, 180), "C22": (40.6, 70.4, 180),
          "R1": (41.08, 68.85, 270), "C21": (43.2, 69.6, 0),
          # crystal right at pins 30/31: XIN escapes straight to Y1 pad 1,
          # XOUT jogs up through R2 to pad 3.  C13/C19 are placed by hand so
          # the escape path is free.
          "Y1": (61.0, 76.4, 0), "C28": (59.9, 79.3, 270), "C29": (64.5, 75.55, 0),
          "R2": (60.5, 73.6, 0), "C13": (57.2, 77.05, 0), "C19": (56.55, 73.2, 90),
          "R3": (70.0, 86.0, 90), "SW2": (74.0, 91.0, 0),
          "R4": (68.0, 72.5, 90), "SW1": (74.0, 82.0, 0),
          "C27": (44.0, 88.0, 0),
          "U9": (33.0, 77.0, 0), "R14": (33.0, 82.5, 0), "C34": (33.0, 71.5, 0)})
# test pads (no BOM): supplies, key bus signals (MCU side), debug UART
P.update({"TP1": (31.0, 113.0, 0), "TP2": (34.0, 113.0, 0), "TP4": (37.0, 113.0, 0),
          "TP3": (35.4, 70.6, 0), "TP5": (12.5, 34.0, 0),
          "TP6": (58.0, 96.0, 0), "TP7": (60.8, 96.0, 0), "TP8": (63.6, 96.0, 0),
          "TP9": (66.4, 96.0, 0), "TP10": (69.2, 96.0, 0),
          "TP11": (58.0, 86.0, 0), "TP12": (60.8, 86.0, 0), "TP13": (63.6, 86.0, 0),
          "JP1": (88.5, 125.0, 90)})

# Drive-select jumpers J7: right-angle 2x4 at the rear edge between the power
# connector and the bus header.  Rotated 270 deg the pins point to the rear;
# the plastic body ends at the board edge and the pins pass through an
# opening in the rear wall (enclosure.scad jmp_open).  Columns from x = J7_X
# leftwards: D0, D1, M0, M1 (pin pairs 1-2, 3-4, 5-6, 7-8).
J7_X, J7_Y = 34.5, 137.3
JUMPER_LEGEND = ["M1M0  00 CFG", "01 PC  10 SHUGART", "11 AMIGA", "D1D0  DRIVE 0-3", "JUMPER = 1"]
P["J7"] = (J7_X, J7_Y, 270)

# microSD socket (hinged) in the free area right of the MCU, with its power
# switch and pull-ups below it (towards the MCU pins GPIO26..32)
P.update({"J8": (71.0, 44.0, 0),
          "Q7": (81.5, 47.5, 0), "R50": (81.5, 50.6, 0), "R51": (81.5, 52.2, 0),
          "C42": (85.0, 47.5, 90), "C43": (86.8, 47.5, 90),
          "R52": (66.0, 53.5, 90), "R53": (67.4, 53.5, 90), "R54": (68.8, 53.5, 90),
          "R55": (70.2, 53.5, 90), "R56": (71.6, 53.5, 90), "R57": (74.0, 53.5, 90)})
# floppy bus: termination resistors right in front of J6 signal pins
for i, (b, m) in enumerate(design.INPUTS):
    pin = {"PIN2": 2, "SEL0": 10, "SEL1": 12, "SEL2": 14, "MOTOR": 16, "DIR": 18,
           "STEP": 20, "WDATA": 22, "WGATE": 24, "SIDE": 32, "SEL3": 6}[b]
    P[design.term_ref(i)] = (busx(pin), 127.0 if pin != 2 else 125.0, 90)
for i, (m, b) in enumerate(design.OUTPUTS):
    pin = {"PIN2": 2, "INDEX": 8, "TRK00": 26, "WPT": 28, "RDATA": 30, "PIN34": 34}[b]
    yy = 121.5 if i % 2 else 117.5
    P["Q%d" % (i + 1)] = (busx(pin), yy, 0)
    P["R%d" % (30 + i)] = (busx(pin), 113.0, 90)
P.update({"U6": (72.0, 106.0, 90), "C35": (72.0, 100.5, 0),
          "U7": (56.0, 106.0, 90), "C36": (56.0, 100.5, 0)})

# decoupling caps that hug a specific MCU pin: ref -> pin number
HUG = {"C10": 5, "C11": 15, "C12": 24, "C14": 41, "C15": 50, "C16": 60,
       "C17": 76, "C18": 10, "C20": 51, "C24": 59}


# ----------------------------------------------------------------- helpers
def load_fp(fpid):
    lib, name = fpid.split(":")
    path = os.path.join(KDIR, lib + ".pretty") if lib == "deanflux" else os.path.join(FPDIR, lib + ".pretty")
    fp = pcbnew.FootprintLoad(path, name)
    if fp is None:
        sys.exit("footprint not found: " + fpid)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    return fp


def courtyard(fp):
    fp.BuildCourtyardCaches()
    c = fp.GetCourtyard(pcbnew.F_CrtYd)
    return c.BBox() if c.OutlineCount() else fp.GetBoundingBox(False)


def overlaps(board, fp, margin=0.15):
    a = courtyard(fp)
    a.Inflate(mm(margin))
    for o in board.GetFootprints():
        if o.GetReference() == fp.GetReference() or o.GetReference().startswith("H"):
            continue
        if a.Intersects(courtyard(o)):
            return True
    return False


def add_line(board, pts, layer, width=0.1):
    for (x1, y1), (x2, y2) in zip(pts, pts[1:] + pts[:1]):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(pcbnew.VECTOR2I(mm(x1), mm(y1)))
        s.SetEnd(pcbnew.VECTOR2I(mm(x2), mm(y2)))
        s.SetLayer(layer)
        s.SetWidth(mm(width))
        board.Add(s)


def add_zone(board, layer, netname, prio, inset=0.0):
    z = pcbnew.ZONE(board)
    z.SetLayer(layer)
    z.SetNet(board.FindNet(netname))
    z.SetAssignedPriority(prio)
    z.SetLocalClearance(mm(0.25))
    z.SetMinThickness(mm(0.2))
    z.SetThermalReliefGap(mm(0.3))
    z.SetThermalReliefSpokeWidth(mm(0.4))
    z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
    ol = z.Outline()
    ol.NewOutline()
    for x, y in OUTLINE:
        ol.Append(mm(x), mm(y))
    board.Add(z)
    return z


# Hand-routed, locked crystal nets (F.Cu, ~5 mm each) so the autorouter
# cannot detour them through the planes.  Coordinates follow the placement
# of U1 pins 30/31, R2, Y1, C28, C29 above.
XTAL_ROUTES = {
    "XIN":  [(54.95, 76.2), (58.6, 76.2), (59.9, 77.5), (59.9, 78.82)],
    "XOUT": [(54.95, 75.8), (57.6, 75.8), (59.8, 73.6), (59.99, 73.6)],
    "XO_X": [(61.01, 73.6), (62.1, 74.69), (62.1, 75.55), (64.02, 75.55)],
}


# Core regulator (U1 pins 61..65 at x = 45.05, y = 72.2 .. 73.8, 0.4 mm pitch)
VREG_ROUTES = [
    ("VREG_LX",   [(45.05, 73.0), (43.6, 73.0)], 0.25),                 # pin 63 -> L1.1
    ("GND",       [(45.05, 72.6), (48.6, 72.6), (48.6, 74.6)], 0.25),   # PGND -> EP
    ("+3V3",      [(45.05, 73.4), (46.4, 73.4)], 0.25),                 # VIN -> via (In2)
    ("+1V1",      [(43.1, 71.5), (41.38, 71.5)], 0.4),                  # L1.2 -> C23
    ("+1V1",      [(45.05, 73.8), (41.38, 73.8), (41.38, 71.5)], 0.25), # FB -> C23
    ("VREG_AVDD", [(45.05, 72.2), (44.45, 72.2), (44.45, 70.4), (41.08, 70.4)], 0.25),
    ("VREG_AVDD", [(41.08, 70.4), (41.08, 69.36)], 0.25),               # C22 -> R1
    # pad -> plane via stubs
    ("+3V3", [(42.72, 69.6), (42.72, 68.9)], 0.4),                      # C21 (VIN cap)
    ("GND",  [(43.68, 69.6), (43.68, 68.9)], 0.4),
    ("+3V3", [(41.08, 68.34), (41.08, 67.6)], 0.4),                     # R1
    ("GND",  [(40.42, 71.5), (40.2, 71.5)], 0.4),                       # C23
    ("GND",  [(40.12, 70.4), (39.5, 70.4)], 0.4),                       # C22
]
VREG_VIAS = [("+3V3", 46.4, 73.4), ("GND", 40.2, 71.5), ("GND", 39.5, 70.4),
             ("+3V3", 42.72, 68.9), ("GND", 43.68, 68.9), ("+3V3", 41.08, 67.6)]


# USB full-speed pair, hand-routed and locked: U1 pins 66/67 -> R5/R6 right
# at the MCU -> parallel pair (0.25 mm, ~0.3 mm gap, equal length within a
# few mm) over the solid In1 GND plane -> USBLC6 (U5) -> USB-A (J2).
USB_W = 0.2
USB_ROUTES = [
    ("USB_DM",   [(45.05, 74.2), (39.28, 74.2)], USB_W),
    ("USB_DP",   [(45.05, 74.6), (39.9, 74.6), (39.4, 75.1), (39.28, 75.1)], USB_W),
    ("+3V3",     [(45.05, 75.0), (44.2, 75.0), (43.6, 75.2)], USB_W),   # pin 68 -> via
    ("+3V3",     [(45.05, 75.4), (44.2, 75.4), (43.6, 75.2)], USB_W),   # pin 69 -> via
    ("USB_DN_C", [(38.32, 74.0), (37.6, 74.0), (37.6, 67.7), (21.95, 52.05),
                  (21.95, 18.6), (21.5, 18.15), (21.5, 13.5)], 0.25),
    ("USB_DP_C", [(38.32, 75.1), (37.1, 75.1), (37.1, 68.0), (20.05, 50.95),
                  (20.05, 18.6), (19.5, 18.05), (19.5, 13.5)], 0.25),
]
USB_VIAS = [("+3V3", 43.4, 75.2)]


def add_locked_via(board, netname, x, y, d=0.6, drill=0.3):
    v = pcbnew.PCB_VIA(board)
    v.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
    v.SetWidth(mm(d))
    v.SetDrill(mm(drill))
    v.SetNet(board.FindNet(netname))
    v.SetLocked(True)
    board.Add(v)


def add_locked_route(board, netname, pts, width=0.2):
    net = board.FindNet(netname)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        t = pcbnew.PCB_TRACK(board)
        t.SetStart(pcbnew.VECTOR2I(mm(x0), mm(y0)))
        t.SetEnd(pcbnew.VECTOR2I(mm(x1), mm(y1)))
        t.SetWidth(mm(width))
        t.SetLayer(pcbnew.F_Cu)
        t.SetNet(net)
        t.SetLocked(True)
        board.Add(t)


def add_silk(board, text, x, y, size, angle=0, left=False):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetTextAngleDegrees(angle)
    if left:
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
    t.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
    t.SetLayer(pcbnew.F_SilkS)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
    t.SetTextThickness(mm(max(0.1, size * 0.15)))
    board.Add(t)


def main():
    board = pcbnew.CreateEmptyBoard() if hasattr(pcbnew, "CreateEmptyBoard") else pcbnew.BOARD()
    board.SetCopperLayerCount(4)
    # inner layers are solid planes (In1 GND, In2 3V3): the autorouter may
    # only use F.Cu/B.Cu for signals.
    board.SetLayerType(pcbnew.In1_Cu, pcbnew.LT_POWER)
    board.SetLayerType(pcbnew.In2_Cu, pcbnew.LT_POWER)
    board.SetFileName(OUT)

    # nets (+ KiCad-style names for unconnected pins so schematic parity holds)
    names = set(design.nets())
    nc_names = {}
    for p in design.PARTS:
        sym = kilib.load_symbol(p["sym"])
        for pin in kilib.pins(sym):
            if p["pins"].get(pin["number"]) is None and p["sym"] != "Mechanical:MountingHole":
                if pin["name"] and pin["name"] != "~":
                    n = "unconnected-(%s-%s-Pad%s)" % (p["ref"], pin["name"].replace("/", "{slash}"), pin["number"])
                else:
                    n = "unconnected-(%s-Pad%s)" % (p["ref"], pin["number"])
                nc_names[(p["ref"], pin["number"])] = n
                names.add(n)
    netmap = {}
    for name in sorted(names):
        ni = pcbnew.NETINFO_ITEM(board, name)
        board.Add(ni)
        netmap[name] = ni

    # footprints
    for p in design.PARTS:
        fp = load_fp(p["fp"])
        fp.SetReference(p["ref"])
        fp.SetValue(p["value"])
        fp.SetField("LCSC", p["lcsc"])
        fp.GetField("LCSC").SetVisible(False)
        if not p["lcsc"]:
            fp.SetExcludedFromBOM(True)
            fp.SetExcludedFromPosFiles(True)
        if p["dnp"]:
            fp.SetDNP(True)
            fp.SetExcludedFromBOM(True)
            fp.SetExcludedFromPosFiles(True)
        for pad in fp.Pads():
            num = pad.GetNumber()
            net = p["pins"].get(num)
            if p["ref"] == "U1" and num in ("", "81"):
                net = "GND"
                pad.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)   # exposed pad: solid
            if not net:
                net = nc_names.get((p["ref"], num))
            if net:
                pad.SetNet(netmap[net])
        board.Add(fp)
        if p["ref"] in P:
            x, y, r = P[p["ref"]]
            fp.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
            fp.SetOrientationDegrees(r)

    # hug-caps around U1
    u1 = board.FindFootprintByReference("U1")
    c = u1.GetPosition()
    for ref, pin in HUG.items():
        fp = board.FindFootprintByReference(ref)
        pad = [pd for pd in u1.Pads() if pd.GetNumber() == str(pin)][0]
        pp = pad.GetPosition()
        dx, dy = pp.x - c.x, pp.y - c.y
        if abs(dx) > abs(dy):
            ux, uy, rot = (1 if dx > 0 else -1), 0, 90
        else:
            ux, uy, rot = 0, (1 if dy > 0 else -1), 0
        placed = False
        for dist in (1.6, 2.7, 3.8, 4.9, 6.0):
            for lat in (0, 1.1, -1.1, 2.2, -2.2):
                x = pcbnew.ToMM(pp.x) + ux * dist + (uy != 0) * lat
                y = pcbnew.ToMM(pp.y) + uy * dist + (ux != 0) * lat
                fp.SetPosition(pcbnew.VECTOR2I(mm(x), mm(y)))
                fp.SetOrientationDegrees(rot)
                if not overlaps(board, fp):
                    placed = True
                    break
            if placed:
                break
        if not placed:
            print("WARN could not place", ref)

    unplaced = [f.GetReference() for f in board.GetFootprints()
                if f.GetPosition().x == 0 and f.GetPosition().y == 0]
    if unplaced:
        print("WARN unplaced:", unplaced)

    for p in board.FindFootprintByReference("J6").Pads():
        if p.GetNetname() == "GND":      # see route.solid_gnd_header
            p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)

    for n, pts in XTAL_ROUTES.items():
        add_locked_route(board, n, pts)
    for n, pts, w in VREG_ROUTES:
        add_locked_route(board, n, pts, w)
    for n, x, y in VREG_VIAS:
        add_locked_via(board, n, x, y)
    for n, pts, w in USB_ROUTES:
        add_locked_route(board, n, pts, w)
    for n, x, y in USB_VIAS:
        add_locked_via(board, n, x, y)

    add_line(board, OUTLINE, pcbnew.Edge_Cuts, 0.1)

    # zones: inner GND + 3V3 planes, outer GND pours
    add_zone(board, pcbnew.In1_Cu, "GND", 0)
    add_zone(board, pcbnew.In2_Cu, "+3V3", 0)
    add_zone(board, pcbnew.F_Cu, "GND", 0)
    add_zone(board, pcbnew.B_Cu, "GND", 0)

    # silkscreen identity (single colour): flux pulse train from the logo,
    # name, board/revision, tagline - in the empty area left of the MCU
    lx, ly = 18.0, 47.0
    pulse = [(12, 23), (32, 23), (32, 7), (47, 7), (47, 23), (72, 23), (72, 7), (87, 7),
             (87, 23), (112, 23), (112, 7), (127, 7), (127, 23), (150, 23)]
    for (x0, y0), (x1, y1) in zip(pulse, pulse[1:]):
        seg = pcbnew.PCB_SHAPE(board)
        seg.SetShape(pcbnew.SHAPE_T_SEGMENT)
        seg.SetStart(pcbnew.VECTOR2I(mm(lx + (x0 - 12) * 0.1), mm(ly + y0 * 0.1)))
        seg.SetEnd(pcbnew.VECTOR2I(mm(lx + (x1 - 12) * 0.1), mm(ly + y1 * 0.1)))
        seg.SetLayer(pcbnew.F_SilkS)
        seg.SetWidth(mm(0.25))
        board.Add(seg)
    for text, size, dy, bold in (("DEANFLUX", 2.2, 6.5, True), ("DF1  REV A", 1.2, 9.6, False),
                                 ("OPEN SOURCE FLOPPY EMULATOR", 0.8, 11.8, False)):
        t = pcbnew.PCB_TEXT(board)
        t.SetText(text)
        t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
        t.SetPosition(pcbnew.VECTOR2I(mm(lx), mm(ly + dy)))
        t.SetLayer(pcbnew.F_SilkS)
        t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size)))
        t.SetTextThickness(mm(size * (0.2 if bold else 0.15)))
        board.Add(t)

    # power connector pin labels (12 V pin is not connected)
    for x, lab in ((14.0, "5V"), (16.5, "G"), (19.0, "G"), (21.5, "NC")):
        add_silk(board, lab, x, 131.4, 0.8)
    add_silk(board, "TERM", 88.5, 121.9, 0.8)
    for k, lab in enumerate(("D0", "D1", "M0", "M1")):          # jumper columns
        add_silk(board, lab, J7_X - 2.54 * k, J7_Y - 2.4, 0.7)
    add_silk(board, "DRIVE SELECT", J7_X - 3.81, J7_Y - 3.6, 0.7)
    add_silk(board, "microSD", 61.8, 44.0, 0.8, angle=90)
    for k, line in enumerate(JUMPER_LEGEND):                   # jumper = 1
        add_silk(board, line, 27.6, 125.2 + 1.15 * k, 0.65, left=True)
    # test pads: show the signal name (vertical, above the pad) instead of TPn
    for ref, net in design.TESTPOINTS:
        fp = board.FindFootprintByReference(ref)
        fp.Reference().SetVisible(False)
        pos = fp.GetPosition()
        add_silk(board, net.replace("M_", "").replace("DBG_", ""), pcbnew.ToMM(pos.x),
                 pcbnew.ToMM(pos.y) - 1.1, 0.6, angle=90, left=True)
    # encoder filter: references beside each part (the default ones collide)
    for k in range(3):
        for ref in ("R%d" % (40 + 2 * k), "R%d" % (41 + 2 * k), "C%d" % (37 + k)):
            fp = board.FindFootprintByReference(ref)
            r = fp.Reference()
            r.SetTextAngleDegrees(0)
            r.SetTextSize(pcbnew.VECTOR2I(mm(0.6), mm(0.6)))
            r.SetTextThickness(mm(0.1))
            r.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
            pos = fp.GetPosition()
            r.SetPosition(pcbnew.VECTOR2I(pos.x + mm(0.75), pos.y))
    d1 = board.FindFootprintByReference("D1").Reference()
    d1.SetTextAngleDegrees(0)
    d1.SetPosition(pcbnew.VECTOR2I(mm(12.6), mm(127.0)))

    # overlap report
    fps = [f for f in board.GetFootprints() if not f.GetReference().startswith("H")]
    bad = set()
    for i, a in enumerate(fps):
        for b in fps[i + 1:]:
            if courtyard(a).Intersects(courtyard(b)):
                bad.add((a.GetReference(), b.GetReference()))
    if bad:
        print("courtyard overlaps:", sorted(bad))

    board.Save(OUT)
    print("wrote", os.path.abspath(OUT), "footprints:", len(fps))


if __name__ == "__main__":
    main()
