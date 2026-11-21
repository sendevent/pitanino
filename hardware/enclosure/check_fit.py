"""Run by make.sh through freecadcmd after the build: measures, from the saved model, the
clearance between every reference part (display, boards, pot, switch, lead) and everything
else, and between the screws, and writes out/clearances.md. Numbers, not eyeballing."""
import math
import os
import sys

import FreeCAD as App

HERE = os.environ.get("ENC_DIR") or os.path.dirname(os.path.abspath(sys.argv[-1]))
sys.path.insert(0, HERE)
import geom  # noqa: E402

g = geom.load()
P = g.p
OUT = os.path.join(HERE, "out")
doc = App.openDocument(os.path.join(OUT, "pytanyano_enclosure.FCStd"))
shapes = {o.Name: o.Shape for o in doc.Objects if o.TypeId == "Part::Feature"}
wood = [n for n in shapes if any(o.Name == n for o in doc.getObject("Wood").Group)]
ref = [n for n in shapes if any(o.Name == n for o in doc.getObject("Reference").Group)]
IGNORE = ("Speaker_", "Ear_")
wood = [n for n in wood if not n.startswith(IGNORE)]
ref = [n for n in ref if not n.startswith(IGNORE)]
# parts that are one thing (touching or nested by design)
ASM = [{"Display_glass", "Display_pcb", "Display_back", "Display_carrier", "Display_spacer_1", "Display_spacer_2", "Display_spacer_3", "Display_spacer_4"},
       {"Amp", "Amp_block_1", "Amp_block_2", "Amp_wires", "Amp_spacer_1", "Amp_spacer_2"}, {"ESP32", "ESP32_board", "OTG_plug"},
       {"Pot", "Pot_pcb", "Pot_pins", "Pot_shaft", "Pot_bushing", "Pot_nut", "Pot_washer", "Pot_lug", "Knob"},
       {"Plate_1", "Plate_1_body", "Plate_1_tab_1", "Plate_1_tab_2"}, {"Plate_2", "Plate_2_body", "Plate_2_tab_1", "Plate_2_tab_2"},
       {"Switch_body", "Switch_pins", "Switch_bezel", "Switch_rocker", "Switch_clip_l", "Switch_clip_r"}]
# pairs that touch by design (a part sitting on or in its wood)
SEATED = {("Display_glass", "Face"), ("Display_pcb", "Face"), ("Display_carrier", "Face"), ("Display_back", "Face"),
          ("Pot_pcb", "Chin"), ("Pot", "Chin"), ("Pot_shaft", "Chin"), ("Knob", "Chin"), ("Pot_pins", "Chin"),
          ("Pot_bushing", "Chin"), ("Pot_nut", "Chin"), ("Pot_washer", "Chin"), ("Pot_lug", "Chin"),
          ("Switch_body", "Chin"), ("Switch_bezel", "Chin"), ("Switch_clip_l", "Chin"), ("Switch_clip_r", "Chin"), ("Switch_pins", "Chin"),
          ("Amp_spacer_1", "Bar"), ("Amp_spacer_2", "Bar"), ("Amp", "Bar"),
          ("Bar_dowel_1", "Bar"), ("Bar_dowel_2", "Bar"), ("Bar_dowel_3", "Bar"), ("Bar_dowel_4", "Bar"),
          ("Bar_dowel_1", "Side_left"), ("Bar_dowel_2", "Side_right"), ("Bar_dowel_3", "Side_left"), ("Bar_dowel_4", "Side_right"),
          ("ESP32", "Base"), ("ESP32_board", "Base"), ("OTG_socket", "Back"),
          ("Plate_1", "Back"), ("Plate_2", "Back"), ("Plate_1_tab_1", "Back"), ("Plate_1_tab_2", "Back"), ("Plate_2_tab_1", "Back"), ("Plate_2_tab_2", "Back"),
          ("Display_spacer_1", "Face"), ("Display_spacer_2", "Face"), ("Display_spacer_3", "Face"), ("Display_spacer_4", "Face"), ("Adapter_lead", "Back")}


def same_asm(a, b):
    return any({a, b} <= s for s in ASM)


rows = []
for i, a in enumerate(ref):
    for b in ref[i + 1:] + wood:
        if same_asm(a, b):
            continue
        d = shapes[a].distToShape(shapes[b])[0]
        rows.append((d, a, b))
rows.sort()
lines = ["# Clearances (computed from the model by check_fit.py)", "",
         "Minimum distance between each internal part and every other part or panel. 0.0 = touching.",
         "Pairs marked *seated* touch by design (a part lying on or in its wood).", "",
         "| mm | part | and |", "|---|---|---|"]
for d, a, b in rows:
    if d < 8.0:
        tag = " *seated*" if (a, b) in SEATED or (b, a) in SEATED else ""
        lines.append(f"| {d:.1f} | {a} | {b}{tag} |")
tight = [(d, a, b) for d, a, b in rows if d < 1.0 - 1e-6 and (a, b) not in SEATED and (b, a) not in SEATED]

# screws: spacing on a side, distance from the outline
scr = g.side_screws()
pairs = [(math.dist(p, q), p, q) for i, p in enumerate(scr) for q in scr[i + 1:]]
pairs.sort()
lines += ["", "## Side screws", "", f"{len(scr)} per side at (y, z): " + ", ".join(f"({y:.1f}, {z:.1f})" for y, z in scr),
          f"closest pair: {pairs[0][0]:.1f} mm between ({pairs[0][1][0]:.1f}, {pairs[0][1][1]:.1f}) and ({pairs[0][2][0]:.1f}, {pairs[0][2][1]:.1f})"]
# distance of each screw from the side's outline (the nearest of the 5 outline edges)
prof = g.side_profile()
def seg_dist(p, a, b):
    ax, ay = a; bx, by = b; px, py = p
    t = max(0, min(1, ((px - ax) * (bx - ax) + (py - ay) * (by - ay)) / ((bx - ax) ** 2 + (by - ay) ** 2)))
    return math.dist(p, (ax + t * (bx - ax), ay + t * (by - ay)))
edges = list(zip(prof, prof[1:] + prof[:1]))
outl = [min(seg_dist(p, a, b) for a, b in edges if not (a[1] == 0 and b[1] == 0)) for p in scr]   # not the bottom edge (on the base)
lines.append("distance from the outline: " + ", ".join(f"{d:.1f}" for d in outl))
# each screw's threaded part (4 mm, 27 mm into the panel edge from the side's inner face, the
# 12, one size) must
# lie entirely in one panel's wood: not in a dado, a pocket, a mitre face or the air
import Part  # noqa: E402
inwood = []
for y, z in scr:
    L = g.side_screw_len(y, z)
    full = math.pi * 2 * 2 * L
    for x0, dx in ((-g.xi, 1), (g.xi, -1)):
        c = Part.makeCylinder(2, L, App.Vector(x0, y, z), App.Vector(dx, 0, 0))
        best = max(((c.common(shapes[n]).Volume / full, n) for n in ("Chin", "Face", "Top", "Back")), key=lambda t: t[0])
        inwood.append((best[0], best[1], y, z))
lines.append("in the wood: " + ", ".join(f"({y:.1f}, {z:.1f}) {n} {v * 100:.0f}%" for v, n, y, z in inwood[::2]))
loose = [t for t in inwood if t[0] < 0.999]
bs = g.base_screws()
lines += ["", "## Base screws", "", "at (x, y): " + ", ".join(f"({x}, {y})" for x, y in bs)]
lines += ["", f"**Result:** {'no clearance under 1 mm except seated pairs' if not tight else 'TIGHT: ' + ', '.join(f'{a}-{b} {d:.1f}' for d, a, b in tight)}; "
          f"screws no closer than {pairs[0][0]:.1f} mm, {min(outl):.1f}-{max(outl):.1f} mm from the outline, "
          + ("every side screw entirely in its panel." if not loose else "LOOSE: " + ", ".join(f"({y:.1f}, {z:.1f}) only {v * 100:.0f}% in {n}" for v, n, y, z in loose))]
with open(os.path.join(OUT, "clearances.md"), "w") as f:
    f.write("\n".join(lines) + "\n")
print(lines[-1])
