"""Builds the enclosure in FreeCAD from params.json (run by make.sh through freecadcmd).

Writes out/pytanyano_enclosure.FCStd (wood parts and reference parts in two groups),
out/pytanyano_enclosure.step, and out/mesh.json (triangles for render.py). It also checks
every pair of parts for overlaps: wood touching wood is fine, wood cutting into wood or
into a reference part (display, board, pot, speaker...) is reported.
"""
import json
import math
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


def csk(d, p, direction):
    """A 90 degree countersink d wide at its mouth p, opening along direction (the pan head M4s sit in it)."""
    return Part.makeCone(d / 2 + 0.01, 0, d / 2 + 0.01, V(*p), V(*direction))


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
        # A notch from the inside bottom edge for the ESP32's port end, so the plug has only
        # the remaining wall to pass; then the slot for the USB port
        ey0, ed = P["esp_y0"], P["esp_d"]
        s = s.cut(box(x1 - P["esp_pocket_depth"], x1 + 1, ey0 - 1, ey0 + ed + 1, -1, P["esp_h"] + 1))
        (y0, y1), z0 = g.usb_slot(), P["usb_slot_z0"]
        s = s.cut(box(x0 - 1, x1 + 1, y0, y1, z0, z0 + P["usb_slot_h"]))
    # pilots from the inside face for the cleat's 2 screws (blind: nothing shows outside)
    inner = x1 if name == "Side_left" else x0
    for y, z in g.cleat_screws():
        px = inner - P["cleat_screw_pilot_depth"] if name == "Side_left" else inner
        s = s.cut(cyl(P["cleat_screw_pilot"], P["cleat_screw_pilot_depth"], (px, y, z), X))
    for x, y in g.base_screws():                   # the base's rear screws: inserts in the bottom edge
        if x0 < x < x1:
            s = s.cut(cyl(P["insert_d"], P["insert_hole_depth"], (x, y, -0.01), Z))
    wood[name] = s

# Chin: the switch (left) counterbored from inside for its clips; the pot module (right) in a pocket
# from inside, its body in a deeper pocket, the shaft through a plain hole; inserts underneath
chin = prism(g.chin_profile(), -xi, xi)
ct = P["chin_t"]
sx, sz = P["switch_x"], P["switch_z"]
chin = chin.cut(cyl(P["switch_hole"], ct + 2, (sx, -1, sz), Y))
chin = chin.cut(cyl(P["switch_cbore"], P["switch_cbore_depth"] + 1, (sx, ct - P["switch_cbore_depth"], sz), Y))
kx, kz = P["knob_x"], P["knob_z"]
pot_z = kz + P["pot_pcb_dz"]                      # the module's PCB centre
pd = P["pot_pcb_pocket_depth"]
bd = pd + P["pot_body_h"]                      # the pot body's pocket, measured from the inside
chin = chin.cut(cyl(P["knob_hole"], ct + 2, (kx, -1, kz), Y))
bpw, bph = P["pot_body_pocket_w"], P["pot_body_pocket_h"]
chin = chin.cut(box(kx - bpw / 2, kx + bpw / 2, ct - bd, ct + 1, kz - bph / 2, kz + bph / 2))
pw, ph = P["pot_pcb_pocket_w"], P["pot_pcb_pocket_h"]
chin = chin.cut(box(kx - pw / 2, kx + pw / 2, ct - pd, ct + 1, pot_z - ph / 2, pot_z + ph / 2))
for s_ in (-1, 1):
    chin = chin.cut(cyl(P["pot_screw_pilot"], 6, (kx + s_ * P["pot_hole_dx"], ct - pd - 5, pot_z + P["pot_hole_dz"]), Y))
for x, y in g.base_screws():
    if abs(x) < xi and y < P["chin_t"]:
        chin = chin.cut(cyl(P["insert_d"], P["insert_hole_depth"], (x, y, -0.01), Z))
wood["Chin"] = chin

# Face: the display window; the display is held from inside by 4 short wood screws through
# its corner holes into the dado's floor, so only pilots there, nothing through the front
face = prism(g.face_profile(), -xi, xi)
w = g.window()
face = face.cut(face_box(w["x0"], w["x1"], w["u0"], w["u1"], -1, P["face_t"] + 1))
n0 = P["face_t"] - P["face_pocket_depth"]          # where the glass front sits, measured into the face
for x, u in g.display_screws():
    py, pz = g.fp(u, n0 - P["display_screw_pilot_depth"])
    face = face.cut(cyl(P["display_screw_pilot"], P["display_screw_pilot_depth"] + 1, (x, py, pz), FACE_IN))
# A dado right across the face's inside (its ends hide under the sides), so the display's
# glass sits n0 behind the front
if P["face_pocket_depth"] > 0:
    mid_u = g.window_mid_u()
    ph2 = P["display_pcb_h"] / 2 + P["face_pocket_margin_u"]
    face = face.cut(face_box(-xi - 1, xi + 1, mid_u - ph2, mid_u + ph2, n0, P["face_t"] + 1))
wood["Face"] = face

wood["Top"] = prism(g.top_profile(), -xi, xi)

# Back: the adapter lead's inlet (a grommet)
back = prism(g.back_profile(), -xi, xi)
back = back.cut(cyl(P["power_inlet_hole"], P["back_t"] + 2, (P["power_inlet_x"], g.D - P["back_t"] - 1, P["power_inlet_z"]), Y))
# A dado across the back's inside for the amp strip's edge (its ends hide under the sides),
# then one window through the remaining wood, just wide enough for the two screw terminals
# and tall enough above them for a screwdriver to reach their screws from behind
abz = P["amp_board_z"]
az0 = abz - P["amp_wire_gap"]                                    # the dado's floor: the wire bridges under the strip hang free
az1 = abz + 1.6 + P["amp_block_h"] + P["amp_screw_access"]       # the window's top
back = back.cut(box(-xi - 1, xi + 1, g.D - P["back_t"] - 1, g.D - P["back_t"] + P["amp_pocket_depth"], az0, az1))
wx0 = min(P["amp_block_x"]) - P["amp_block_w"] / 2 - P["amp_window_margin"]
wx1 = max(P["amp_block_x"]) + P["amp_block_w"] / 2 + P["amp_window_margin"]
back = back.cut(box(wx0, wx1, g.D - P["back_t"] - 1, g.D + 1, abz + 1, az1))
# A pocket from the inside bottom edge, like the left side's notch, for the ESP32's back end,
# its perfboard's rear edge and the heads of the two rear screws; the two meet in the corner
bx, bw = P["esp_board_x0"], P["esp_board_w"]
back = back.cut(box(-xi - 1, max(bx + bw, P["esp_x0"] + P["esp_w"]) + 1, g.D - P["back_t"] - 1,
                    g.D - P["back_t"] + P["esp_back_pocket_depth"], -1, P["esp_h"] + 1))
wood["Back"] = back

# Two cleats on the sides, under the amp strip's ends, on which it rests (its wires hang
# below it); the top amp_wire_gap below the strip, the strip on foam pads
cz1 = az0
for side, nm in ((-1, "left"), (1, "right")):
    cx0, cx1 = sorted((side * xi, side * (xi - P["cleat_w"])))
    cy1 = g.D - P["back_t"]
    cleat = box(cx0, cx1, cy1 - P["cleat_d"], cy1, cz1 - P["cleat_h"], cz1)
    for y, z in g.cleat_screws():                 # its 2 screws go through it into the side
        cleat = cleat.cut(cyl(P["cleat_screw_d"], P["cleat_w"] + 2, (cx0 - 1, y, z), X))
    wood[f"Cleat_{nm}"] = cleat

# Base with the clamp lip in front; screws up into the shell, inserts for the ear feet
base = box(-P["base_w"] / 2, P["base_w"] / 2, -P["lip"], g.D, -P["base_t"], 0)
for x, y in g.esp_board_holes():               # pilots for the ESP32's perfboard
    base = base.cut(cyl(P["esp_board_pilot"], P["esp_board_pilot_depth"] + 0.01, (x, y, -P["esp_board_pilot_depth"]), Z))
for x, y in g.base_screws():
    base = base.cut(cyl(P["base_screw_d"], P["base_t"] + 2, (x, y, -P["base_t"] - 1), Z))
    base = base.cut(csk(P["base_csk_d"], (x, y, -P["base_t"] - 0.01), Z))
for x, y in g.ear_inserts():
    base = base.cut(cyl(P["insert_d"], P["insert_hole_depth"], (x, y, -P["insert_hole_depth"]), Z))
wood["Base"] = base

# Ears: foot on the base wing, plate standing at its back edge, speaker hanging on it by its grommets
for side, nm in ((-1, "left"), (1, "right")):
    xa, xb, y0, y1 = g.ear_box(side)
    foot = box(xa, xb, y0, y1, 0, P["ear_t"])
    plate_screws = [((xa + xb) / 2 + sx * P["ear_plate_screw_dx"], y1 - P["ear_t"] / 2) for sx in (-1, 1)]
    for x, y in [(x, y) for x, y in g.ear_inserts() if xa < x < xb] + plate_screws:
        foot = foot.cut(cyl(4.5, P["ear_t"] + 2, (x, y, -1), Z))
        foot = foot.cut(csk(P["base_csk_d"], (x, y, -0.01), Z))
    wood[f"Ear_foot_{nm}"] = foot
    plate = box(xa, xb, y1 - P["ear_t"], y1, P["ear_t"], P["ear_t"] + P["ear_plate_h"])
    for x, y in plate_screws:                      # inserts in the plate's bottom edge, for the screws up through the foot
        plate = plate.cut(cyl(P["insert_d"], P["insert_hole_depth"], (x, y, P["ear_t"] - 0.01), Z))
    zc = P["ear_t"] + 1 + P["speaker_len"] / 2
    for dz in (-P["speaker_grommet_pitch"] / 2, P["speaker_grommet_pitch"] / 2):
        plate = plate.cut(cyl(P["speaker_grommet_hole"], P["ear_t"] + 2, ((xa + xb) / 2, y1 - P["ear_t"] - 1, zc + dz), Y))
    wood[f"Ear_plate_{nm}"] = plate

# ----------------------------------------------------------------------------- roundovers
# A roundover of radius r along an edge: the sliver between the corner and the arc, cut from
# every wood part it touches (so an edge shared by the top and the sides rounds as one).


def roundover(p, e, na, nb, length, r, margin=5.0):
    """p: a point on the edge; e: the edge's direction; na, nb: the outward normals of the two
    faces meeting there; the sliver runs from p for length along e."""
    p, e, na, nb = V(*p), V(*e), V(*na), V(*nb)
    e.normalize()
    c = na.dot(nb)
    a2 = (-na + nb * c).normalize()        # along face b, away from the edge
    b2 = (-nb + na * c).normalize()        # along face a, away from the edge
    theta = math.pi - math.acos(max(-1.0, min(1.0, c)))   # the faces' interior angle
    t = r / math.tan(theta / 2)
    centre = p + (a2 + b2).normalize() * (r / math.sin(theta / 2))
    p0 = p - e * margin
    tri = Part.Face(Part.makePolygon([p0, p0 + a2 * t, p0 + b2 * t, p0])).extrude(e * (length + 2 * margin))
    return tri.cut(Part.makeCylinder(r, length + 2 * margin, centre - e * margin, e))


R, RT, RB = P["edge_r"], P["edge_r_top"], P["edge_r_base"]
W2, D, H = g.W / 2, g.D, g.H
FACE_OUT = (0, -g.cos, g.sin)
SLOPE = (0, g.sin, g.cos)
SHELL = {"Side_left", "Side_right", "Chin", "Face", "Top", "Back"}
slivers = []                                                       # (sliver, the parts it may cut)
for sx_ in (-1, 1):
    nx = (sx_, 0, 0)
    x = sx_ * W2
    slivers += [(roundover((x, 0, 0), Z, nx, (0, -1, 0), P["chin_h"], R), SHELL),            # the chin's front corner
                (roundover((x, 0, P["chin_h"]), SLOPE, nx, FACE_OUT, g.face_len, R), SHELL), # along the face
                (roundover((x, g.run, H), Y, nx, Z, D - g.run, R), SHELL),                   # along the top
                (roundover((x, D, 0), Z, nx, Y, H, R), SHELL)]                               # the back corner
slivers += [(roundover((-W2, D, H), X, Y, Z, g.W, R), SHELL),                                # the top-back edge
            (roundover((-W2, g.run, H), X, FACE_OUT, Z, g.W, RT), SHELL)]                    # the face-top edge
# the base: top edges edge_r_base, except the top-back one (the back panel stands flush on
# it); bottom and vertical edges edge_r
bx, by0, by1, bz = P["base_w"] / 2, -P["lip"], D, -P["base_t"]
BASE = {"Base"}
slivers += [(roundover((-bx, by0, 0), X, (0, -1, 0), Z, 2 * bx, RB), BASE),
            (roundover((-bx, by0, bz), X, (0, -1, 0), (0, 0, -1), 2 * bx, R), BASE),
            (roundover((-bx, by1, bz), X, Y, (0, 0, -1), 2 * bx, R), BASE)]
for sx_ in (-1, 1):
    nx = (sx_, 0, 0)
    slivers += [(roundover((sx_ * bx, by0, 0), Y, nx, Z, by1 - by0, RB), BASE),
                (roundover((sx_ * bx, by0, bz), Y, nx, (0, 0, -1), by1 - by0, R), BASE),
                (roundover((sx_ * bx, by0, bz), Z, nx, (0, -1, 0), P["base_t"], R), BASE),
                (roundover((sx_ * bx, by1, bz), Z, nx, Y, P["base_t"], R), BASE)]
# the ears: the plate's top and vertical edges, the foot's top edges
for side in (-1, 1):
    nm = "left" if side < 0 else "right"
    EAR = {f"Ear_plate_{nm}", f"Ear_foot_{nm}"}
    xa, xb, y0, y1 = g.ear_box(side)
    zt = P["ear_t"] + P["ear_plate_h"]
    ya = y1 - P["ear_t"]
    slivers += [(sl, EAR) for sl in (
        roundover((xa, ya, zt), X, (0, -1, 0), Z, xb - xa, R), roundover((xa, y1, zt), X, Y, Z, xb - xa, R),
        roundover((xa, ya, P["ear_t"]), Z, (-1, 0, 0), (0, -1, 0), zt - P["ear_t"], R),
        roundover((xb, ya, P["ear_t"]), Z, (1, 0, 0), (0, -1, 0), zt - P["ear_t"], R),
        roundover((xa, y1, P["ear_t"]), Z, (-1, 0, 0), Y, zt - P["ear_t"], R),
        roundover((xb, y1, P["ear_t"]), Z, (1, 0, 0), Y, zt - P["ear_t"], R),
        roundover((xa, y0, P["ear_t"]), X, (0, -1, 0), Z, xb - xa, R),
        roundover((xa, y0, P["ear_t"]), Y, (-1, 0, 0), Z, ya - y0, R),
        roundover((xb, y0, P["ear_t"]), Y, (1, 0, 0), Z, ya - y0, R))]
for name in list(wood):
    shp = wood[name]
    for sl, parts in slivers:
        if name in parts and shp.BoundBox.intersect(sl.BoundBox):
            shp = shp.cut(sl)
    wood[name] = shp

# ----------------------------------------------------------------------------- reference parts

ref = {}
mid = g.window_mid_u()
gt, pt = P["display_glass_t"], P["display_pcb_t"]
gdx = 0.0                                 # the glass, and so the window, centred on the face
ref["Display_glass"] = face_box(gdx - P["display_glass_w"] / 2, gdx + P["display_glass_w"] / 2, mid - P["display_glass_h"] / 2,
                                mid + P["display_glass_h"] / 2, n0, n0 + gt)
dx = P["display_dx"]                      # the PCB sits off centre (its glass is off its centre), and so do its 4 screws
pcb = face_box(dx - P["display_pcb_w"] / 2, dx + P["display_pcb_w"] / 2, mid - P["display_pcb_h"] / 2,
               mid + P["display_pcb_h"] / 2, n0 + gt, n0 + gt + pt)
for x, u in g.display_screws():                  # its 4 corner holes, over the pilots
    py, pz = g.fp(u, n0 + gt - 1)
    pcb = pcb.cut(cyl(P["display_hole_d"], pt + 2, (x, py, pz), FACE_IN))
ref["Display_pcb"] = pcb
# 2 mm spacers under the PCB's corners (the glass stands that much proud of it)
for i, (x, u) in enumerate(g.display_screws()):
    py, pz = g.fp(u, n0)
    ref[f"Display_spacer_{i + 1}"] = cyl(6, P["display_spacer"], (x, py, pz), FACE_IN)
# The SD card socket on the PCB's back, at the SD end
ref["Display_back"] = face_box(dx - P["display_pcb_w"] / 2 + 1, dx - P["display_pcb_w"] / 2 + 13, mid - 13, mid + 13,
                               n0 + gt + pt, n0 + gt + pt + P["display_depth_behind"])

# The display's carrier perfboard, soldered to its header behind the PCB
car_x1 = dx + P["display_pcb_w"] / 2 - 1  # the header end, where the carrier starts
ref["Display_carrier"] = face_box(car_x1 - P["display_carrier_w"], car_x1, mid - P["display_carrier_d"] / 2,
                                  mid + P["display_carrier_d"] / 2, n0 + gt + pt + P["display_carrier_gap"],
                                  n0 + gt + pt + P["display_carrier_gap"] + 1.6)

# The ESP32 as one body: the PCB with the module on it, the pin headers below (soldered
# through its perfboard, which is screwed to the base), both USB-C ports at its end (the
# port end sits in the left side's notch, past the perfboard's end); it lies against the
# back panel so the USB slot sits behind the speaker
ex, ey, ez = P["esp_x0"], P["esp_y0"], P["esp_z0"]
bx, by, bw, bd = P["esp_board_x0"], P["esp_board_y0"], P["esp_board_w"], P["esp_board_d"]
board = box(bx, bx + bw, by, by + bd, ez, ez + 1.6)
for x, y in g.esp_board_holes():
    board = board.cut(cyl(P["esp_board_hole_d"], 4, (x, y, ez - 1), Z))
ref["ESP32_board"] = board
esp = box(ex, ex + P["esp_w"], ey, ey + P["esp_d"], ez + P["esp_pins_h"], ez + P["esp_h"])
esp = esp.fuse(box(ex + 2, ex + P["esp_w"] - 2, ey, ey + P["esp_d"], ez + 1.6, ez + P["esp_pins_h"]))
for dy in (7, 18.5):
    esp = esp.fuse(box(ex - 1.5, ex + 7, ey + dy - 4.5, ey + dy + 4.5, ez + P["esp_pins_h"] + 1.6, ez + P["esp_pins_h"] + 1.6 + 3.3))
ref["ESP32"] = esp.removeSplitter()
# The USB-C to USB-A adapter in the USB port (measured 2026-10-21): tip in the port's shell,
# a collar against it, the body through the slot and standing proud of the side
A = P["usb_adapter"]; pyc = ey + P["usb_port_dy"][0]; pzc = ez + P["esp_pins_h"] + 1.6 + 1.65
ad = box(ex - 1, ex + A["tip"] - 1, pyc - 4.1, pyc + 4.1, pzc - 1.2, pzc + 1.2)
ad = ad.fuse(box(ex - 1 - A["collar"], ex - 1, pyc - 5, pyc + 5, pzc - 3, pzc + 3))
ad = ad.fuse(box(ex - 1 - A["collar"] - A["body"], ex - 1 - A["collar"], pyc - A["w"] / 2, pyc + A["w"] / 2, pzc - A["h"] / 2, pzc + A["h"] / 2))
ref["USB_adapter"] = ad.removeSplitter()
ax, ay, az = P["amp_x0"], P["amp_y0"], P["amp_board_z"]
ref["Amp"] = box(ax, ax + P["amp_w"], ay, ay + P["amp_d"], az, az + 1.6)
# the screw terminals hang past the strip's back edge on their amp boards (setback from the
# edge, then amp_block_d deep), so they stand proud of the back's outer face
bw, bh = P["amp_block_w"], P["amp_block_h"]
by0 = ay + P["amp_d"] + P["amp_block_setback"]
for i, bx in enumerate(P["amp_block_x"]):
    ref[f"Amp_block_{i + 1}"] = box(bx - bw / 2, bx + bw / 2, by0, by0 + P["amp_block_d"], az + 1.6, az + 1.6 + bh)

# The pot module: PCB against its pocket's floor, the pot body in the deeper pocket, the shaft out the front
y_pcb = ct - pd
pot_pcb = box(kx - P["pot_pcb_w"] / 2, kx + P["pot_pcb_w"] / 2, y_pcb, y_pcb + 1.6, pot_z - P["pot_pcb_h"] / 2, pot_z + P["pot_pcb_h"] / 2)
for s_ in (-1, 1):                               # its 2 holes at the bottom corners, over the pilots
    pot_pcb = pot_pcb.cut(cyl(P["pot_hole_d"], 1.6 + 2, (kx + s_ * P["pot_hole_dx"], y_pcb - 1, pot_z + P["pot_hole_dz"]), Y))
ref["Pot_pcb"] = pot_pcb
pbw, pbh = P["pot_body_w"], P["pot_body_hgt"]
ref["Pot"] = box(kx - pbw / 2, kx + pbw / 2, y_pcb - P["pot_body_h"], y_pcb, kz - pbh / 2, kz + pbh / 2)
ref["Pot_shaft"] = cyl(6, P["pot_shaft"] - P["pot_body_h"], (kx, y_pcb - P["pot_shaft"], kz), Y)
ref["Pot_pins"] = box(kx - 4, kx + 4, y_pcb + 1.6, y_pcb + 1.6 + P["pot_pins"], pot_z + P["pot_pcb_h"] / 2 - 4, pot_z + P["pot_pcb_h"] / 2 - 1)
ref["Knob"] = cyl(P["knob_d"], P["knob_h"], (kx, -P["knob_h"] - 0.5, kz), Y)
sx, sz = P["switch_x"], P["switch_z"]
sw_y = ct - P["switch_cbore_depth"]
ref["Switch_body"] = cyl(P["switch_body_d"], P["switch_depth"], (sx, sw_y, sz), Y)
ref["Switch_pins"] = box(sx - 5, sx + 5, sw_y + P["switch_depth"], sw_y + P["switch_depth"] + P["switch_pins"], sz - 4, sz + 4)
ref["Switch_bezel"] = cyl(P["switch_bezel"], 2, (sx, -2, sz), Y)
# the rocker: a shallow cylinder tilted 10 deg, standing out of the bezel
rocker = cyl(P["switch_rocker_d"], 3, (0, 0, 0), Y)
rocker.rotate(V(0, 0, 0), V(1, 0, 0), 10)
rocker.translate(V(sx, -4, sz))
ref["Switch_rocker"] = rocker
# the two snap-in clips, left and right of the body
for s_ in (-1, 1):
    cx0, cx1 = sorted((sx + s_ * 10, sx + s_ * 12))
    ref[f"Switch_clip_{'l' if s_ < 0 else 'r'}"] = box(cx0, cx1, sw_y, sw_y + 10, sz - 3, sz + 3)
# What hangs under the strip: the wires' loops, amp_wire_hang deep, in front of the back panel,
# and the wire bridges along the back rail, inside the dado's wire gap
ref["Amp_wires"] = box(ax + 6, ax + P["amp_w"] - 6, ay + 1, g.D - P["back_t"] - 1, az - P["amp_wire_hang"], az)
ref["Amp_bridges"] = box(ax + 6, ax + P["amp_w"] - 6, g.D - P["back_t"], ay + P["amp_d"] - 1, az - 2.5, az)
# The adapter lead coming through the inlet
ref["Adapter_lead"] = cyl(3.5, 30, (P["power_inlet_x"], g.D - P["back_t"] - 15, P["power_inlet_z"]), Y)
for side, nm in ((-1, "left"), (1, "right")):
    xa, xb, y0, y1 = g.ear_box(side)
    cx = (xa + xb) / 2
    ref[f"Speaker_{nm}"] = box(cx - P["speaker_w"] / 2, cx + P["speaker_w"] / 2, y1 - P["ear_t"] - P["speaker_t"], y1 - P["ear_t"],
                               P["ear_t"] + 1, P["ear_t"] + 1 + P["speaker_len"])

# ----------------------------------------------------------------------------- checks

problems = []
names = list(wood) + list(ref)
shapes = {**wood, **ref}
# Parts of one assembly may touch or nest; anything else must not overlap
ASSEMBLIES = [{"Display_glass", "Display_pcb", "Display_back", "Display_carrier", "Display_spacer_1", "Display_spacer_2", "Display_spacer_3", "Display_spacer_4"},
              {"Amp", "Amp_block_1", "Amp_block_2", "Amp_wires", "Amp_bridges"}, {"ESP32", "ESP32_board", "USB_adapter"},
              {"Pot", "Pot_pcb", "Pot_pins", "Pot_shaft", "Knob"},
              {"Switch_body", "Switch_pins", "Switch_bezel", "Switch_rocker", "Switch_clip_l", "Switch_clip_r"},
              ]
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
