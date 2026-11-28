# SPDX-License-Identifier: CERN-OHL-P-2.0
# Copyright (c) 2026 Dean Electronics
"""Write deanflux_df1.kicad_pro: JLCPCB 4-layer friendly rules + net classes."""
import json
import os

OUT = os.path.join(os.path.dirname(__file__), "..", "kicad", "deanflux_df1.kicad_pro")

POWER_NETS = ["+3V3", "+1V1", "GND", "VREG_LX", "VREG_AVDD", "TERM5V"]
SUPPLY_NETS = ["+5V", "+5V_IN", "VBUS"]   # Berg -> regulator / USB port: up to ~1 A

pro = {
    "meta": {"filename": "deanflux_df1.kicad_pro", "version": 3},
    "board": {
        "design_settings": {
            "defaults": {"copper_line_width": 0.2, "silk_line_width": 0.12,
                         "silk_text_size_h": 0.8, "silk_text_size_v": 0.8,
                         "silk_text_thickness": 0.12},
            "rules": {
                # JLCPCB 4-layer capabilities with margin
                "min_clearance": 0.127, "min_track_width": 0.127,
                "min_via_diameter": 0.45, "min_via_annular_width": 0.1,
                "min_through_hole_diameter": 0.2, "min_hole_clearance": 0.25,
                "min_hole_to_hole": 0.25, "min_copper_edge_clearance": 0.3,
                "min_silk_clearance": 0.0, "min_text_height": 0.6,
                "min_text_thickness": 0.1, "solder_mask_to_copper_clearance": 0.0,
            },
            "rule_severities": {"silk_over_copper": "ignore", "silk_overlap": "ignore",
                                "silk_edge_clearance": "ignore", "lib_footprint_mismatch": "ignore",
                                "lib_footprint_issues": "ignore", "text_height": "ignore",
                                "text_thickness": "ignore"},
            "track_widths": [0.0, 0.2, 0.3, 0.5, 0.8],
            "via_dimensions": [{"diameter": 0.0, "drill": 0.0}, {"diameter": 0.6, "drill": 0.3}],
        }
    },
    "net_settings": {
        "classes": [
            {"name": "Default", "clearance": 0.15, "track_width": 0.2,
             "via_diameter": 0.6, "via_drill": 0.3, "microvia_diameter": 0.3,
             "microvia_drill": 0.1, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
             "diff_pair_via_gap": 0.25, "wire_width": 6, "bus_width": 12,
             "line_style": 0, "pcb_color": "rgba(0, 0, 0, 0.000)",
             "schematic_color": "rgba(0, 0, 0, 0.000)", "priority": 2147483647},
            {"name": "Power", "clearance": 0.15, "track_width": 0.4,
             "via_diameter": 0.6, "via_drill": 0.3, "microvia_diameter": 0.3,
             "microvia_drill": 0.1, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
             "diff_pair_via_gap": 0.25, "wire_width": 6, "bus_width": 12,
             "line_style": 0, "pcb_color": "rgba(0, 0, 0, 0.000)",
             "schematic_color": "rgba(0, 0, 0, 0.000)", "priority": 1},
            {"name": "Supply", "clearance": 0.2, "track_width": 0.8,
             "via_diameter": 0.8, "via_drill": 0.4, "microvia_diameter": 0.3,
             "microvia_drill": 0.1, "diff_pair_width": 0.2, "diff_pair_gap": 0.25,
             "diff_pair_via_gap": 0.25, "wire_width": 6, "bus_width": 12,
             "line_style": 0, "pcb_color": "rgba(0, 0, 0, 0.000)",
             "schematic_color": "rgba(0, 0, 0, 0.000)", "priority": 0},
        ],
        "meta": {"version": 4},
        "netclass_patterns": [{"netclass": "Power", "pattern": n} for n in POWER_NETS] +
                             [{"netclass": "Supply", "pattern": n} for n in SUPPLY_NETS],
    },
}

# Custom DRC rules: GND pads on the outer pours may resolve with a single
# thermal spoke; every such pad also has a via to the solid In1 GND plane.
DRU = """(version 1)
(rule "gnd_pour_single_spoke"
  (condition "A.Type == 'Zone' && A.NetName == 'GND'")
  (constraint min_resolved_spokes 1))
"""

if __name__ == "__main__":
    with open(OUT, "w") as f:
        json.dump(pro, f, indent=2)
    with open(OUT.replace(".kicad_pro", ".kicad_dru"), "w") as f:
        f.write(DRU)
    print("wrote", os.path.abspath(OUT))
