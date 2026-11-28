// SPDX-License-Identifier: CERN-OHL-P-2.0
// Copyright (c) 2026 Dean Electronics
// DeanFlux DF1 enclosure: 3.5" floppy drive form factor (SFF-8301 hole positions)
// Coordinates match the PCB:  x 0..101.6 across, y 0 (front) .. 146 (rear), z up.
// KiCad draws the board with y pointing DOWN, OpenSCAD has y pointing UP, so a
// PCB coordinate x_k maps to enclosure x = W - x_k (function mx below).
// Facing the bezel: encoder left, OLED centre, USB-A right.
//
// Render:  openscad -D 'part="base"' -o stl/deanflux_base.stl enclosure.scad
//          openscad -D 'part="lid"'  -o stl/deanflux_lid.stl  enclosure.scad
//          openscad -D 'part="assembly"' ...  (preview with PCB placeholder)

part = "assembly";      // "base" | "lid" | "assembly"
$fn = 48;

// ---------------- outer envelope
W = 101.6;   L = 146.0;   H = 25.4;
wall = 2.0;  floor_t = 2.0;  lid_t = 2.0;  bezel_t = 2.5;
base_h = H - lid_t;           // walls stop here, lid sits on top

// ---------------- heat-set inserts (M3, 4.0 OD; 5.7 long, PCB standoffs 4.0 long)
ins_d = 4.0;  ins_depth = 6.0;
pcb_ins_depth = 4.6;          // M3 x 4 insert, keeps 1.4 mm of floor under the standoff
screw_clear = 3.4;

// ---------------- SFF-8301 mounting holes (measured from the rear/connector end)
A4 = 95.25; A5 = 3.18; A6 = 44.45; A7 = 41.28; A8 = 28.50; A9 = 101.60; A10 = 6.35; A13 = 76.20;
side_y   = [L - A8, L - A8 - A9];                 // 117.5, 15.9
bottom_y = [L - A7, L - A7 - A6, L - A7 - A13];   // 104.72, 60.27, 28.52
bottom_x = [A5, A5 + A4];                         // 3.18, 98.43

function mx(x) = W - x;      // KiCad x -> enclosure x

// ---------------- PCB
pcb_z = 6.0;  pcb_t = 1.6;  pcb_top = pcb_z + pcb_t;
pcb_holes = [for (p = [[14.0, 40.0], [87.6, 40.0], [14.0, 110.0], [88.0, 110.0]]) [mx(p[0]), p[1]]];
pcb_outline = [for (p = [[9.8,2.5],[91.8,2.5],[91.8,144],[9.8,144]]) [mx(p[0]), p[1]]];

// ---------------- front panel features (top-view x)
usb_x = mx(20.5);  usb_w = 15.0;  usb_h = 8.0;   usb_z0 = pcb_top - 0.2;
oled_x = mx(49.6); oled_z = 15.5;
oled_mod = [38.4, 12.4];          // 0.91" SSD1306 module PCB
oled_win = [24.0, 7.0];           // visible window (active area 22.4 x 5.6)
oled_pocket_t = 2.0;              // pocket depth behind the bezel
// Bourns PEC09-2320F-S0015 on the PCB: shaft 6.5 mm above the board at
// KiCad x = 78.6, M7 x 0.75 bushing (7 mm) through the bezel, nut outside.
// Its anti-rotation lug (2.0 x 0.8 mm, 6.0 mm from the shaft axis) drops
// into a blind pocket on the inside of the bezel (one above, one below the
// shaft so either lug orientation fits; or simply clip the lug off).
enc_x = mx(78.6);  enc_z = pcb_top + 6.5;  enc_hole = 7.4;
enc_lug = [2.8, 1.4];  enc_lug_off = 6.0;  enc_lug_depth = 1.3;

// ---------------- rear openings
idc_open = [mx(90.0), mx(37.5), pcb_z - 0.5, pcb_top + 10.5];   // x0,x1,z0,z1
pwr_open = [mx(23.8), mx(12.0), pcb_z - 0.5, pcb_top + 8.0];
// drive-select jumpers J7: right-angle 2x4 header, pins (and the jumpers on
// them) pass through this opening.  Columns at KiCad x 34.5 / 31.96 / 29.42 /
// 26.88 = D0 / D1 / M0 / M1.
jmp_cols = [34.5, 31.96, 29.42, 26.88];
jmp_names = ["D0", "D1", "M0", "M1"];
jmp_open = [mx(36.1), mx(25.3), pcb_top - 0.3, pcb_top + 6.2];

corner_posts = [[5.5,5.5],[W-5.5,5.5],[5.5,L-5.5],[W-5.5,L-5.5]];
post_d = 7.2;                     // fused into the walls, 0.7 mm clear of the full-width PCB

module shell() {
    difference() {
        cube([W, L, base_h]);
        translate([wall, bezel_t, floor_t]) cube([W - 2*wall, L - bezel_t - wall, base_h]);
    }
}

module side_bosses() {
    for (y = side_y) {
        translate([0, y, A10]) rotate([0, 90, 0]) cylinder(d = 9, h = 7.5);
        translate([W - 7.5, y, A10]) rotate([0, 90, 0]) cylinder(d = 9, h = 7.5);
    }
    // fill under the bosses down to the floor
    for (y = side_y) {
        translate([0, y - 4.5, 0]) cube([7.5, 9, A10]);
        translate([W - 7.5, y - 4.5, 0]) cube([7.5, 9, A10]);
    }
}

module side_holes() {
    for (y = side_y) {
        translate([-1, y, A10]) rotate([0, 90, 0]) cylinder(d = ins_d, h = ins_depth + 1);
        translate([W - ins_depth, y, A10]) rotate([0, 90, 0]) cylinder(d = ins_d, h = ins_depth + 1);
    }
}

module bottom_bosses() {
    for (x = bottom_x, y = bottom_y) translate([x, y, 0]) cylinder(d = 8.5, h = 8);
}

module bottom_holes() {
    for (x = bottom_x, y = bottom_y) translate([x, y, -1]) cylinder(d = ins_d, h = ins_depth + 1);
}

module pcb_standoffs() {
    for (p = pcb_holes) translate([p[0], p[1], 0]) cylinder(d = 7, h = pcb_z);
}

module pcb_standoff_holes() {     // blind: the floor stays closed
    for (p = pcb_holes) translate([p[0], p[1], pcb_z - pcb_ins_depth]) cylinder(d = ins_d, h = pcb_ins_depth + 1);
}

module lid_posts() {
    for (p = corner_posts) translate([p[0], p[1], 0]) cylinder(d = post_d, h = base_h);
}

module lid_post_holes() {
    for (p = corner_posts) translate([p[0], p[1], base_h - ins_depth]) cylinder(d = ins_d, h = ins_depth + 1);
}

// thickened bezel area holding the OLED module in a pocket; it must stay
// above the PCB (which reaches the bezel) and below the lid
oled_frame_box = [oled_x - oled_mod[0]/2 - 2, oled_mod[0] + 4,
                  max(pcb_top + 0.5, oled_z - oled_mod[1]/2 - 2), oled_z + oled_mod[1]/2 + 2];
module oled_frame() {
    translate([oled_frame_box[0], bezel_t - 0.01, oled_frame_box[2]])
        cube([oled_frame_box[1], oled_pocket_t + 1.0, oled_frame_box[3] - oled_frame_box[2]]);
}

module front_cutouts() {
    // USB-A
    translate([usb_x - usb_w/2, -1, usb_z0]) cube([usb_w, bezel_t + 2, usb_h]);
    // OLED window + module pocket (module slides in from behind, secure with a dab of hot glue)
    translate([oled_x - oled_win[0]/2, -1, oled_z - oled_win[1]/2]) cube([oled_win[0], bezel_t + 2, oled_win[1]]);
    translate([oled_x - oled_mod[0]/2, bezel_t, oled_z - oled_mod[1]/2]) cube([oled_mod[0], oled_pocket_t + 5, oled_mod[1]]);
    // encoder bushing + anti-rotation lug pockets (blind, from the inside)
    translate([enc_x, -1, enc_z]) rotate([-90, 0, 0]) cylinder(d = enc_hole, h = bezel_t + 2);
    for (s = [-1, 1])
        translate([enc_x - enc_lug[0]/2, bezel_t - enc_lug_depth, enc_z + s * enc_lug_off - enc_lug[1]/2])
            cube([enc_lug[0], enc_lug_depth + 0.01, enc_lug[1]]);
}

module rear_cutouts() {
    translate([idc_open[0], L - wall - 1, idc_open[2]]) cube([idc_open[1] - idc_open[0], wall + 2, idc_open[3] - idc_open[2]]);
    translate([pwr_open[0], L - wall - 1, pwr_open[2]]) cube([pwr_open[1] - pwr_open[0], wall + 2, pwr_open[3] - pwr_open[2]]);
    translate([jmp_open[0], L - wall - 1, jmp_open[2]]) cube([jmp_open[1] - jmp_open[0], wall + 2, jmp_open[3] - jmp_open[2]]);
    // column labels above the jumper opening, engraved in the outer rear face
    // (readable from behind the drive)
    for (i = [0 : 3])
        translate([mx(jmp_cols[i]), L - 0.6, jmp_open[3] + 0.8])   // 0.6 mm deep
            rotate([90, 0, 180]) linear_extrude(0.61)
                rotate(90)                                      // vertical: fits the 2.54 mm pitch
                    text(jmp_names[i], size = 1.7, font = "DejaVu Sans:style=Bold",
                         halign = "left", valign = "center");
}

module base() {
    difference() {
        intersection() {
            union() {
                shell();
                side_bosses();
                bottom_bosses();
                pcb_standoffs();
                lid_posts();
                oled_frame();
            }
            cube([W, L, base_h]);   // clip everything to the envelope
        }
        side_holes();
        bottom_holes();
        pcb_standoff_holes();
        lid_post_holes();
        front_cutouts();
        rear_cutouts();
    }
}

module lid() {
    difference() {
        union() {
            cube([W, L, lid_t]);
            // locating lip that drops inside the walls
            difference() {
                translate([wall + 0.3, bezel_t + 0.3, -1.5]) cube([W - 2*wall - 0.6, L - bezel_t - wall - 0.6, 1.5]);
                translate([wall + 1.8, bezel_t + 1.8, -2]) cube([W - 2*wall - 3.6, L - bezel_t - wall - 3.6, 3]);
                for (p = corner_posts) translate([p[0], p[1], -2]) cylinder(d = post_d + 1, h = 2.1);
                // clear the OLED frame on the bezel
                translate([oled_frame_box[0] - 0.5, 0, -2]) cube([oled_frame_box[1] + 1, bezel_t + oled_pocket_t + 1.6, 2.1]);
            }
        }
        for (p = corner_posts) {
            translate([p[0], p[1], -3]) cylinder(d = screw_clear, h = 10);
            translate([p[0], p[1], lid_t - 1.7]) cylinder(d1 = screw_clear, d2 = 6.4, h = 1.71);  // M3 countersink
        }
        // engraved identity on the top face (logo pulse train + name)
        translate([0, 0, lid_t - logo_depth]) linear_extrude(logo_depth + 0.01) logo2d();
    }
}

logo_depth = 0.6;
module logo2d() {
    // reads correctly from above with the front (y = 0) towards the viewer
    translate([W/2, L/2, 0]) {
        pts = [[12,23],[32,23],[32,7],[47,7],[47,23],[72,23],[72,7],[87,7],
               [87,23],[112,23],[112,7],[127,7],[127,23],[150,23]];
        s = 0.28;
        translate([-36, 10]) for (i = [0 : len(pts) - 2])
            hull() {
                translate([(pts[i][0] - 12) * s, (30 - pts[i][1]) * s]) circle(d = 1.0, $fn = 12);
                translate([(pts[i+1][0] - 12) * s, (30 - pts[i+1][1]) * s]) circle(d = 1.0, $fn = 12);
            }
        text("DEANFLUX", size = 10, font = "DejaVu Sans:style=Bold", halign = "center", valign = "center");
        translate([0, -11]) text("OPEN SOURCE FLOPPY EMULATOR", size = 3.2,
                                 font = "DejaVu Sans", halign = "center", valign = "center");
    }
}

module pcb_placeholder() {
    color("darkgreen") translate([0, 0, pcb_z]) linear_extrude(pcb_t) difference() {
        polygon(pcb_outline);
        for (p = pcb_holes) translate(p) circle(d = 3.2);
    }
}

if (part == "base") base();
else if (part == "assembly_open") { base(); pcb_placeholder(); }
else if (part == "lid_top") lid();
else if (part == "lid") translate([0, 0, lid_t]) rotate([180, 0, 0]) translate([0, -L, 0]) lid();
else {
    base();
    pcb_placeholder();
    %translate([0, 0, base_h]) lid();
}
