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

# Sides, with the screw holes, and 2 blind dowel holes from inside each for the bar's ends
for name, x0, x1 in (("Side_left", -g.W / 2, -xi), ("Side_right", xi, g.W / 2)):
    s = prism(g.side_profile(), x0, x1)
    for y, z in g.side_screws():
        s = s.cut(cyl(P["side_screw_d"], P["side_t"] + 2, (x0 - 1, y, z), X))
    inner_x, into = (x1, -1) if name == "Side_left" else (x0, 1)
    for by, bz in g.bar_dowels():
        s = s.cut(cyl(P["dowel_d"], P["dowel_side_depth"] + 0.01, (inner_x - into * 0.01, by, bz), (into, 0, 0)))
    for x, y in g.base_screws():                   # the base's rear screws: inserts in the bottom edge
        if x0 < x < x1:
            s = s.cut(cyl(P["insert_d"], P["insert_hole_depth"], (x, y, -0.01), Z))
    wood[name] = s

# Chin: the switch (left) counterbored from inside for its clips; the pot (right) panel-mounted by
# its nut: a round pocket from inside swallows its pin board, can and pins and leaves a thin wall,
# which its threaded bushing passes; a small hole in the pocket's floor takes its anti-rotation
# lug; inserts underneath
chin = prism(g.chin_profile(), -xi, xi)
ct = P["chin_t"]
sx, sz = P["switch_x"], P["switch_z"]
chin = chin.cut(cyl(P["switch_hole"], ct + 2, (sx, -1, sz), Y))
chin = chin.cut(cyl(P["switch_cbore"], P["switch_cbore_depth"] + 1, (sx, ct - P["switch_cbore_depth"], sz), Y))
kx, kz = P["knob_x"], P["knob_z"]
px_, pz_, pdia, pdep = g.pot_pocket()
wall = g.pot_wall()                               # the wall the pocket leaves at the front
chin = chin.cut(cyl(P["knob_hole"], ct + 2, (kx, -1, kz), Y))
chin = chin.cut(cyl(pdia, pdep + 1, (px_, wall, pz_), Y))
nx0, nx1, nz0, nz1 = g.pot_notch()                # the tab's and the pins' notch, chiselled
chin = chin.cut(box(nx0, nx1, wall, ct + 1, nz0, nz1))
lx, lz = g.pot_lug()
chin = chin.cut(cyl(P["pot_lug_d"], P["pot_lug_depth"] + 0.01, (lx, wall - P["pot_lug_depth"], lz), Y))
for x, y in g.base_screws():
    if abs(x) < xi and y < P["chin_t"]:
        chin = chin.cut(cyl(P["insert_d"], P["insert_hole_depth"], (x, y, -0.01), Z))
wood["Chin"] = chin

# Face: the display window; the display is held from inside by 4 short wood screws through
# its corner holes into the dado's floor, so only pilots there, nothing through the front
face = prism(g.face_profile(), -xi, xi)
w = g.window()
rc = P["window_corner_d"] / 2                      # the corners are the 4 drilled holes the jigsaw starts from
win = face_box(w["x0"] + rc, w["x1"] - rc, w["u0"], w["u1"], -1, P["face_t"] + 1)
win = win.fuse(face_box(w["x0"], w["x1"], w["u0"] + rc, w["u1"] - rc, -1, P["face_t"] + 1))
for cx_, cu_ in ((w["x0"] + rc, w["u0"] + rc), (w["x1"] - rc, w["u0"] + rc), (w["x0"] + rc, w["u1"] - rc), (w["x1"] - rc, w["u1"] - rc)):
    py, pz = g.fp(cu_, -1)
    win = win.fuse(cyl(2 * rc, P["face_t"] + 2, (cx_, py, pz), FACE_IN))
face = face.cut(win)
n0 = P["face_t"] - P["face_pocket_depth"]          # where the glass front sits, measured into the face
for x, u in g.display_screws():
    py, pz = g.fp(u, n0 - P["display_screw_pilot_depth"])
    face = face.cut(cyl(P["display_screw_pilot"], P["display_screw_pilot_depth"] + 1, (x, py, pz), FACE_IN))
# The display's pocket in the face's inside, so its glass sits n0 behind the front: stopped round
# the PCB (the window is cut first, so only the rim round it is chiselled down), or right across
if P["face_pocket_depth"] > 0:
    fx0, fx1, fu0, fu1 = g.face_pocket()
    if P.get("face_pocket_through", True):
        fx0, fx1 = -xi - 1, xi + 1
    face = face.cut(face_box(fx0, fx1, fu0, fu1, n0, P["face_t"] + 1))
wood["Face"] = face

wood["Top"] = prism(g.top_profile(), -xi, xi)

# Back: the adapter lead's inlet (a grommet), the OTG socket's hole, and for each terminal
# plate 2 pilots from outside and 2 through holes for its solder tabs; nothing cut on the inside
back = prism(g.back_profile(), -xi, xi)
yb0, yb1 = g.D - P["back_t"], g.D
back = back.cut(cyl(P["power_inlet_hole"], P["back_t"] + 2, (P["power_inlet_x"], yb0 - 1, P["power_inlet_z"]), Y))
ox0, ox1, oz0, oz1 = g.otg_hole()
back = back.cut(box(ox0, ox1, yb0 - 1, yb1 + 1, oz0, oz1))
for pil, tab in g.plate_holes():
    for x, z in pil:
        back = back.cut(cyl(P["plate_screw_pilot"], P["plate_screw_pilot_depth"] + 0.01, (x, yb1 - P["plate_screw_pilot_depth"], z), Y))
    for x, z in tab:
        back = back.cut(cyl(P["plate_tab_hole"], P["back_t"] + 2, (x, yb0 - 1, z), Y))
wood["Back"] = back

# The bar between the sides, against the back: the amp strip's floor, on 2 dry dowels at each end
# into the sides; 2 pilots in its top for the strip's screws
bar = box(-xi, xi, g.bar_y0, g.bar_y1, g.bar_z0, g.bar_z1)
for by, bz in g.bar_dowels():
    for x0_, dx in ((-xi, 1), (xi, -1)):
        bar = bar.cut(cyl(P["dowel_d"], P["dowel_bar_depth"] + 0.01, (x0_ - dx * 0.01, by, bz), (dx, 0, 0)))
for x, y in g.amp_screws():
    bar = bar.cut(cyl(P["amp_screw_pilot"], P["amp_screw_pilot_depth"] + 0.01, (x, y, g.bar_z1 - P["amp_screw_pilot_depth"]), Z))
wood["Bar"] = bar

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
# through its perfboard, which is screwed to the base), both USB-C ports at its port end
# (past the perfboard's end, so a plug can mate); it lies along the back panel on the base,
# its port end towards the right so the OTG cable loops in the channel along the right side
ex, ey, ez = P["esp_x0"], P["esp_y0"], P["esp_z0"]
bx, by, bw, bd = P["esp_board_x0"], P["esp_board_y0"], P["esp_board_w"], P["esp_board_d"]
board = box(bx, bx + bw, by, by + bd, ez, ez + 1.6)
for x, y in g.esp_board_holes():
    board = board.cut(cyl(P["esp_board_hole_d"], 4, (x, y, ez - 1), Z))
ref["ESP32_board"] = board
esp = box(ex, ex + P["esp_w"], ey, ey + P["esp_d"], ez + P["esp_pins_h"], ez + P["esp_h"])
esp = esp.fuse(box(ex + 2, ex + P["esp_w"] - 2, ey, ey + P["esp_d"], ez + 1.6, ez + P["esp_pins_h"]))
px_end = g.esp_port_x()
pdir = 1 if P["esp_port_end"] == "right" else -1          # +x: the ports' shells stick out that way
for dy in (P["usb_port_dy"][0], P["uart_port_dy"]):
    xa, xb = sorted((px_end + pdir * 1.5, px_end - pdir * 7))
    esp = esp.fuse(box(xa, xb, ey + dy - 4.5, ey + dy + 4.5, ez + P["esp_pins_h"] + 1.6, ez + P["esp_pins_h"] + 1.6 + 3.3))
ref["ESP32"] = esp.removeSplitter()
# The OTG cable: its USB-C plug in the port (tip in the shell, body outside it) and its socket
# housing through the back's hole, flush with the outside; the cable between them loops in the
# channel along the side, above the plug and up to the socket (not modelled)
A = P["otg_plug"]; pyc = ey + P["usb_port_dy"][0]; pzc = ez + P["esp_pins_h"] + 1.6 + 1.65
xa, xb = sorted((px_end + pdir * 1, px_end + pdir * (1 - A["tip"])))
pl = box(xa, xb, pyc - 4.1, pyc + 4.1, pzc - 1.2, pzc + 1.2)
xa, xb = sorted((px_end + pdir * 1, px_end + pdir * (1 + A["body"])))
pl = pl.fuse(box(xa, xb, pyc - A["w"] / 2, pyc + A["w"] / 2, pzc - A["h"] / 2, pzc + A["h"] / 2))
ref["OTG_plug"] = pl.removeSplitter()
S = P["otg_socket"]; sxc, szc = P["otg_socket_x"], P["otg_socket_z"]
ref["OTG_socket"] = box(sxc - S["w"] / 2, sxc + S["w"] / 2, g.D - S["len"], g.D, szc - S["h"] / 2, szc + S["h"] / 2)
# The amp strip on the bar, on 2 spacers for the wire loops under it, held by 2 screws through
# them; its screw terminals hang past its FRONT edge on their amp boards (setback from the
# edge, then amp_block_d deep), their screws on top, so the strip sits against the back
ax, ay, az = P["amp_x0"], P["amp_y0"], g.amp_z
ref["Amp"] = box(ax, ax + P["amp_w"], ay, ay + P["amp_d"], az, az + 1.6)
bw, bh = P["amp_block_w"], P["amp_block_h"]
by1 = ay - P["amp_block_setback"]
for i, bx in enumerate(P["amp_block_x"]):
    ref[f"Amp_block_{i + 1}"] = box(bx - bw / 2, bx + bw / 2, by1 - P["amp_block_d"], by1, az + 1.6, az + 1.6 + bh)
for i, (x, y) in enumerate(g.amp_screws()):
    ref[f"Amp_spacer_{i + 1}"] = cyl(P["amp_spacer_d"], P["amp_spacer"], (x, y, g.bar_z1), Z)
# the bar's dowels: each from the bottom of its hole in the side into the bar's end, 1 mm short of the hole's bottom there
k = 0
for by, bz in g.bar_dowels():
    for x0_, dx in ((-xi, 1), (xi, -1)):
        k += 1
        ref[f"Bar_dowel_{k}"] = cyl(P["dowel_d"] - 0.2, P["dowel_len"], (x0_ - dx * P["dowel_side_depth"], by, bz), (dx, 0, 0))

# The pot: its pin board's face against the pocket's floor (the wall), the can behind it, the
# pins out of the board's right edge; the threaded bushing through the wall with the washer
# and nut on the front, the knurled shaft in the knob; the lug in its hole
y_pcb = wall                                     # the pin board's front face
pph, ppt = P["pot_pcb_h"], P["pot_pcb_t"]
# the pot's board: round under the can, with a tab towards the pins (+x), pot_pcb_h tall, its edge
# pot_axis_from_pin_edge from the shaft
tab_x1 = kx + P["pot_axis_from_pin_edge"]
pcb_ = cyl(P["pot_pcb_d"], ppt, (kx, y_pcb, kz), Y)
pcb_ = pcb_.fuse(box(kx, tab_x1, y_pcb, y_pcb + ppt, kz - pph / 2, kz + pph / 2))
ref["Pot_pcb"] = pcb_.removeSplitter()
ref["Pot"] = cyl(P["pot_body_d"], P["pot_body_h"], (kx, y_pcb + ppt, kz), Y)
ref["Pot_pins"] = box(tab_x1, tab_x1 + P["pot_pins"], y_pcb + 0.3, y_pcb + ppt + 2.5, kz - 5.5, kz + 5.5)
ref["Pot_bushing"] = cyl(P["pot_bushing_d"], P["pot_bushing_len"], (kx, y_pcb - P["pot_bushing_len"], kz), Y)
nut = Part.makePolygon([V(kx + P["pot_nut_af"] / math.sqrt(3) * math.cos(math.radians(60 * i)), 0,
                          kz + P["pot_nut_af"] / math.sqrt(3) * math.sin(math.radians(60 * i))) for i in range(6)] +
                       [V(kx + P["pot_nut_af"] / math.sqrt(3), 0, kz)])
nut = Part.Face(nut).extrude(V(0, -P["pot_nut_t"], 0))
nut.translate(V(0, -P["pot_washer_t"], 0))
ref["Pot_nut"] = nut.cut(cyl(P["pot_bushing_d"] - 0.5, 10, (kx, 1, kz), (0, -1, 0)))
ref["Pot_washer"] = cyl(P["pot_nut_af"] + 2, P["pot_washer_t"], (kx, 0, kz), (0, -1, 0)).cut(cyl(P["pot_bushing_d"] + 0.2, 2, (kx, 1, kz), (0, -1, 0)))
ref["Pot_shaft"] = cyl(6, P["pot_shaft"] - P["pot_bushing_len"], (kx, y_pcb - P["pot_shaft"], kz), Y)
lx, lz = g.pot_lug()
ref["Pot_lug"] = cyl(P["pot_lug_d"] - 0.5, P["pot_lug_depth"] - 0.5, (lx, y_pcb - P["pot_lug_depth"] + 0.5, lz), Y)
ref["Knob"] = cyl(P["knob_d"], P["knob_h"], (kx, y_pcb - P["knob_tip"], kz), Y)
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
# What hangs under the strip, in the spacers' gap: the wires' loops, tied up to amp_wire_hang
ref["Amp_wires"] = box(ax + 8, ax + P["amp_w"] - 8, ay + 1, ay + P["amp_d"] - 1, az - P["amp_wire_hang"], az)
# The adapter lead coming through the inlet
ref["Adapter_lead"] = cyl(3.5, 30, (P["power_inlet_x"], g.D - P["back_t"] - 15, P["power_inlet_z"]), Y)
# The two spring terminal plates on the back's outer face: the plate, its clip body standing
# proud with the two clips, and its solder tabs in their holes
for i, xc in enumerate(P["plate_x"]):
    x0_, x1_, z0_, z1_ = g.plate_rect(xc)
    ref[f"Plate_{i + 1}"] = box(x0_, x1_, g.D, g.D + P["plate_t"], z0_, z1_)
    bl, bwd = (P["plate_body_w"], P["plate_body_l"]) if P["plate_vertical"] else (P["plate_body_l"], P["plate_body_w"])
    body_ = box(xc - bl / 2, xc + bl / 2, g.D + P["plate_t"], g.D + P["plate_t"] + P["plate_body_h"], P["plate_z"] - bwd / 2, P["plate_z"] + bwd / 2)
    ref[f"Plate_{i + 1}_body"] = body_
    _, tabs = g.plate_holes()[i]
    for j, (x, z) in enumerate(tabs):
        ref[f"Plate_{i + 1}_tab_{j + 1}"] = box(x - 2.5, x + 2.5, g.D - 7.5, g.D, z - 0.4, z + 0.4)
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
              {"Amp", "Amp_block_1", "Amp_block_2", "Amp_wires", "Amp_spacer_1", "Amp_spacer_2"}, {"ESP32", "ESP32_board", "OTG_plug"},
              {"Pot", "Pot_pcb", "Pot_pins", "Pot_shaft", "Pot_bushing", "Pot_nut", "Pot_washer", "Pot_lug", "Knob"},
              {"Plate_1", "Plate_1_body", "Plate_1_tab_1", "Plate_1_tab_2"}, {"Plate_2", "Plate_2_body", "Plate_2_tab_1", "Plate_2_tab_2"},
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
