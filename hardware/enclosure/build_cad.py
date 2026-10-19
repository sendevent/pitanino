"""Builds the enclosure in FreeCAD from params.json (run by make.sh through freecadcmd).

Writes out/pytanyano_enclosure.FCStd (wood parts and reference parts in two groups),
out/pytanyano_enclosure.step, and out/mesh.json (triangles for render.py). It also checks
every pair of parts for overlaps: wood touching wood is fine, wood cutting into wood or
into a reference part (display, board, pot, speaker...) is reported.
"""
import json
import os
import sys

import FreeCAD as App
import Part
from FreeCAD import Vector as V

HERE = os.environ.get("ENC_DIR") or os.path.dirname(os.path.abspath(sys.argv[-1]))
sys.path.insert(0, HERE)
import geom  # noqa: E402

g = geom.load()
P = g.p
OUT = os.path.join(HERE, "out")
os.makedirs(OUT, exist_ok=True)

# ----------------------------------------------------------------------------- helpers


def prism(profile, x0, x1):
    """A profile in the (y, z) plane, extruded from x0 to x1."""
    pts = [V(x0, y, z) for y, z in profile]
    wire = Part.makePolygon(pts + [pts[0]])
    return Part.Face(wire).extrude(V(x1 - x0, 0, 0))


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(d, length, p, direction):
    return Part.makeCylinder(d / 2, length, V(*p), V(*direction))


def face_box(x0, x1, u0, u1, n0, n1):
    """A box in the face's frame: u along the slope, n into the box."""
    return prism([g.fp(u0, n0), g.fp(u1, n0), g.fp(u1, n1), g.fp(u0, n1)], x0, x1)


FACE_IN = (0, g.cos, -g.sin)          # into the box, normal to the face
X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)

# ----------------------------------------------------------------------------- wood

wood = {}
xi = g.xi

# Sides, with the screw holes; the left one has the USB-C slot
for name, x0, x1 in (("Side_left", -g.W / 2, -xi), ("Side_right", xi, g.W / 2)):
    s = prism(g.side_profile(), x0, x1)
    for y, z in g.side_screws():
        s = s.cut(cyl(P["side_screw_d"], P["side_t"] + 2, (x0 - 1, y, z), X))
    if name == "Side_left":
        y0, z0 = P["usb_slot_y0"], P["usb_slot_z0"]
        s = s.cut(box(x0 - 1, x1 + 1, y0, y0 + P["usb_slot_w"], z0, z0 + P["usb_slot_h"]))
    wood[name] = s

# Chin: knob (right) and switch (left), counterbored from inside; inserts underneath
chin = prism(g.chin_profile(), -xi, xi)
ct = P["chin_t"]
for x, hole, cb, cbd in ((P["knob_x"], P["knob_hole"], P["knob_cbore"], P["knob_cbore_depth"]),
                         (P["switch_x"], P["switch_hole"], P["switch_cbore"], P["switch_cbore_depth"])):
    z = P["knob_z"] if x == P["knob_x"] else P["switch_z"]
    chin = chin.cut(cyl(hole, ct + 2, (x, -1, z), Y))
    chin = chin.cut(cyl(cb, cbd + 1, (x, ct - cbd, z), Y))
chin = chin.cut(cyl(P["knob_pin_hole"], 2 + 1, (P["knob_x"] + P["knob_pin_dx"], ct - P["knob_cbore_depth"] - 2, P["knob_z"]), Y))
for x, y in g.base_screws():
    if y < g.D / 2:
        chin = chin.cut(cyl(P["insert_d"], P["insert_len"], (x, y, -0.01), Z))
wood["Chin"] = chin

# Face: the display window and the display's 4 screws
face = prism(g.face_profile(), -xi, xi)
w = g.window()
face = face.cut(face_box(w["x0"], w["x1"], w["u0"], w["u1"], -1, P["face_t"] + 1))
for x, u in g.display_screws():
    py, pz = g.fp(u, -1)
    face = face.cut(cyl(P["display_screw_d"], P["face_t"] + 2, (x, py, pz), FACE_IN))
wood["Face"] = face

wood["Top"] = prism(g.top_profile(), -xi, xi)

# Back: the jacks; inserts underneath
back = prism(g.back_profile(), -xi, xi)
for j in P["jacks"]:
    back = back.cut(cyl(j["hole"], P["back_t"] + 2, (j["x"], g.D - P["back_t"] - 1, P["jacks_z"]), Y))
for x, y in g.base_screws():
    if y > g.D / 2:
        back = back.cut(cyl(P["insert_d"], P["insert_len"], (x, y, -0.01), Z))
wood["Back"] = back

# Base with the clamp lip in front; screws up into the shell, inserts for the ear feet
base = box(-P["base_w"] / 2, P["base_w"] / 2, -P["lip"], g.D, -P["base_t"], 0)
for x, y in g.base_screws():
    base = base.cut(cyl(P["base_screw_d"], P["base_t"] + 2, (x, y, -P["base_t"] - 1), Z))
for x, y in g.ear_inserts():
    base = base.cut(cyl(P["insert_d"], P["insert_len"], (x, y, -P["insert_len"]), Z))
wood["Base"] = base

# Ears: foot on the base wing, plate standing at its back edge, speaker in front of it
for side, nm in ((-1, "left"), (1, "right")):
    xa, xb, y0, y1 = g.ear_box(side)
    foot = box(xa, xb, y0, y1, 0, P["ear_t"])
    for x, y in g.ear_inserts():
        if xa < x < xb:
            foot = foot.cut(cyl(4.5, P["ear_t"] + 2, (x, y, -1), Z))
    wood[f"Ear_foot_{nm}"] = foot
    plate = box(xa, xb, y1 - P["ear_t"], y1, P["ear_t"], P["ear_t"] + P["ear_plate_h"])
    zc = P["ear_t"] + 1 + P["speaker_len"] / 2
    for dz in (-P["speaker_grommet_pitch"] / 2, P["speaker_grommet_pitch"] / 2):
        plate = plate.cut(cyl(2, P["ear_t"] + 2, ((xa + xb) / 2, y1 - P["ear_t"] - 1, zc + dz), Y))
    wood[f"Ear_plate_{nm}"] = plate

# ----------------------------------------------------------------------------- reference parts

ref = {}
mid = g.window_mid_u()
gt, pt = P["display_glass_t"], P["display_pcb_t"]
ref["Display_glass"] = face_box(-P["display_glass_w"] / 2, P["display_glass_w"] / 2, mid - P["display_glass_h"] / 2,
                                mid + P["display_glass_h"] / 2, P["face_t"], P["face_t"] + gt)
ref["Display_pcb"] = face_box(-P["display_pcb_w"] / 2, P["display_pcb_w"] / 2, mid - P["display_pcb_h"] / 2,
                              mid + P["display_pcb_h"] / 2, P["face_t"] + gt, P["face_t"] + gt + pt)
# What sticks out behind the PCB (pins, the SD socket): the stated depth, a bit inside the PCB outline
ref["Display_back"] = face_box(-P["display_pcb_w"] / 2 + 4, P["display_pcb_w"] / 2 - 4, mid - P["display_pcb_h"] / 2 + 3,
                               mid + P["display_pcb_h"] / 2 - 3, P["face_t"] + gt + pt,
                               P["face_t"] + gt + pt + P["display_depth_behind"] - gt - pt)

pb_x0, pb_y0, pb_z0 = P["perfboard_x0"], P["chin_t"], P["standoff_h"]
ref["Perfboard"] = box(pb_x0, pb_x0 + P["perfboard_w"], pb_y0, pb_y0 + P["perfboard_d"], pb_z0, pb_z0 + 1.6)
ref["ESP32"] = box(pb_x0, pb_x0 + P["esp_w"], pb_y0 + 2, pb_y0 + 2 + P["esp_d"], pb_z0 + 1.6, pb_z0 + 1.6 + P["esp_h"])
for i in range(2):
    ax = pb_x0 + 8 + i * (P["amp_w"] + 6)
    ref[f"Amp_{i + 1}"] = box(ax, ax + P["amp_w"], pb_y0 + P["perfboard_d"] - P["amp_d"] - 1, pb_y0 + P["perfboard_d"] - 1,
                              pb_z0 + 1.6, pb_z0 + 1.6 + P["amp_h"])

cb_y = ct - P["knob_cbore_depth"]
ref["Pot"] = cyl(P["pot_body"], P["pot_depth"], (P["knob_x"], cb_y, P["knob_z"]), Y)
ref["Knob"] = cyl(P["knob_d"], P["knob_h"], (P["knob_x"], -P["knob_h"], P["knob_z"]), Y)
ref["Switch_body"] = box(P["switch_x"] - 6.5, P["switch_x"] + 6.5, ct - P["switch_cbore_depth"], ct - P["switch_cbore_depth"] + 13,
                         P["switch_z"] - 4, P["switch_z"] + 4)
ref["Switch_lever"] = cyl(3, 10, (P["switch_x"], -10, P["switch_z"]), Y)
for j in P["jacks"]:
    ref[f"Jack_{j['label'].replace(' ', '')}"] = cyl(j["hole"] + 3, 12, (j["x"], g.D - P["back_t"] - 12, P["jacks_z"]), Y)
for side, nm in ((-1, "left"), (1, "right")):
    xa, xb, y0, y1 = g.ear_box(side)
    cx = (xa + xb) / 2
    ref[f"Speaker_{nm}"] = box(cx - P["speaker_w"] / 2, cx + P["speaker_w"] / 2, y1 - P["ear_t"] - P["speaker_t"], y1 - P["ear_t"],
                               P["ear_t"] + 1, P["ear_t"] + 1 + P["speaker_len"])
ref["Cork"] = box(-P["base_w"] / 2, P["base_w"] / 2, -P["lip"], 0, -P["base_t"] - P["cork_t"], -P["base_t"])

# ----------------------------------------------------------------------------- checks

problems = []
names = list(wood) + list(ref)
shapes = {**wood, **ref}
# Parts of one assembly may touch or nest; anything else must not overlap
ASSEMBLIES = [{"Display_glass", "Display_pcb", "Display_back"}, {"Perfboard", "ESP32", "Amp_1", "Amp_2"},
              {"Pot", "Knob"}, {"Switch_body", "Switch_lever"}]
for i, a in enumerate(names):
    for b in names[i + 1:]:
        if any({a, b} <= asm for asm in ASSEMBLIES):
            continue
        if not shapes[a].BoundBox.intersect(shapes[b].BoundBox):
            continue
        v = shapes[a].common(shapes[b]).Volume
        if v > 0.5:
            problems.append(f"{a} and {b} overlap by {v:.1f} mm3")
for name, s in wood.items():
    if not s.isValid():
        problems.append(f"{name}: invalid solid")

# ----------------------------------------------------------------------------- output

doc = App.newDocument("pytanyano_enclosure")
grp_w = doc.addObject("App::DocumentObjectGroup", "Wood")
grp_r = doc.addObject("App::DocumentObjectGroup", "Reference")
objs = []
for grp, parts in ((grp_w, wood), (grp_r, ref)):
    for name, s in parts.items():
        o = doc.addObject("Part::Feature", name)
        o.Shape = s
        grp.addObject(o)
        objs.append(o)
doc.recompute()
fcstd = os.path.join(OUT, "pytanyano_enclosure.FCStd")
doc.saveAs(fcstd)

import Import  # noqa: E402

Import.export(objs, os.path.join(OUT, "pytanyano_enclosure.step"))

mesh = []
for kind, parts in (("wood", wood), ("ref", ref)):
    for name, s in parts.items():
        verts, tris = s.tessellate(0.15)
        mesh.append({"name": name, "kind": kind, "v": [[round(p.x, 3), round(p.y, 3), round(p.z, 3)] for p in verts],
                     "t": [list(t) for t in tris]})
with open(os.path.join(OUT, "mesh.json"), "w") as f:
    json.dump(mesh, f)

vol = sum(s.Volume for s in wood.values()) / 1000
print(f"parts: {len(wood)} wood, {len(ref)} reference; wood volume {vol:.0f} cm3")
print("wrote", fcstd)
if problems:
    print("PROBLEMS:")
    for p in problems:
        print("  " + p)
else:
    print("no overlaps")
