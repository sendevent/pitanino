"""Drilling templates (SVG, 1:1 in mm: print at 100 %, no scaling) and the cut list.

Every panel is drawn as seen from its OUTSIDE face, with the holes, their diameters and
their positions from the panel's lower-left corner. Writes out/templates/*.svg,
out/cutlist.csv and out/cutlist.md.
"""
import csv
import os

import geom

g = geom.load()
P = g.p
OUT = os.path.join(geom.HERE, "out")
TDIR = os.path.join(OUT, "templates")
os.makedirs(TDIR, exist_ok=True)

INK = "#222"
NOTE = "#7a5a30"


class Sheet:
    """A drawing in panel coordinates (mm, y up), drawn into an SVG in mm."""

    def __init__(self, title, w, h, margin=18):
        self.title, self.w, self.h, self.m = title, w, h, margin
        self.items = []
        self.notes = []

    def X(self, x):
        return self.m + x

    def Y(self, y):
        return self.m + 10 + self.h - y

    def poly(self, pts, fill="none", stroke=INK, sw=0.3, dash=None):
        d = " ".join(f"{self.X(x):.2f},{self.Y(y):.2f}" for x, y in pts)
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.items.append(f'<polygon points="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{da}/>')

    def line(self, x0, y0, x1, y1, stroke=INK, sw=0.3, dash=None):
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.items.append(f'<line x1="{self.X(x0):.2f}" y1="{self.Y(y0):.2f}" x2="{self.X(x1):.2f}" y2="{self.Y(y1):.2f}" stroke="{stroke}" stroke-width="{sw}"{da}/>')

    def rect(self, x0, y0, x1, y1, **kw):
        self.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], **kw)

    def hole(self, x, y, d, label=None, csk=None):
        self.items.append(f'<circle cx="{self.X(x):.2f}" cy="{self.Y(y):.2f}" r="{d / 2:.2f}" fill="#fff" stroke="{INK}" stroke-width="0.3"/>')
        if csk:
            self.items.append(f'<circle cx="{self.X(x):.2f}" cy="{self.Y(y):.2f}" r="{csk / 2:.2f}" fill="none" stroke="{INK}" '
                              f'stroke-width="0.2" stroke-dasharray="0.8 0.6"/>')
        c = 1.5
        self.items.append(f'<path d="M{self.X(x) - c:.2f},{self.Y(y):.2f}h{2 * c}M{self.X(x):.2f},{self.Y(y) - c:.2f}v{2 * c}" '
                          f'stroke="{INK}" stroke-width="0.15"/>')
        if label:
            self.text(x + d / 2 + 1, y + 1, label, size=2.2)

    def text(self, x, y, t, size=2.6, color=INK, anchor="start"):
        t = t.replace("&", "&amp;").replace("<", "&lt;")
        self.items.append(f'<text x="{self.X(x):.2f}" y="{self.Y(y):.2f}" font-size="{size}" font-family="sans-serif" '
                          f'fill="{color}" text-anchor="{anchor}">{t}</text>')

    def note(self, t):
        self.notes.append(t)

    def save(self, fname):
        W = self.w + 2 * self.m + 70
        H = self.h + 2 * self.m + 20 + 4 * len(self.notes)
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{W:.1f}mm" height="{H:.1f}mm" viewBox="0 0 {W:.1f} {H:.1f}">'
                f'<rect width="100%" height="100%" fill="#fff"/>'
                f'<text x="{self.m}" y="{self.m - 6}" font-size="4" font-family="sans-serif" fill="{INK}">{self.title}</text>'
                f'<text x="{self.m}" y="{self.m - 1.5}" font-size="2.4" font-family="sans-serif" fill="{NOTE}">'
                f'1:1 in mm: print at 100 % (check the 50 mm bar). Seen from the outside face.</text>')
        bar_y = self.m + 10 + self.h + 8
        bar = (f'<path d="M{self.m},{bar_y}h50" stroke="{INK}" stroke-width="0.6"/>'
               f'<text x="{self.m + 52}" y="{bar_y + 1}" font-size="2.4" font-family="sans-serif">50 mm</text>')
        notes = "".join(f'<text x="{self.m}" y="{bar_y + 6 + 4 * i}" font-size="2.6" font-family="sans-serif" fill="{NOTE}">{n}</text>'
                        for i, n in enumerate(self.notes))
        with open(os.path.join(TDIR, fname), "w") as f:
            f.write(head + "".join(self.items) + bar + notes + "</svg>")
        print("wrote templates/" + fname)


def r1(v):
    return f"{v:.1f}".rstrip("0").rstrip(".")


def side(left):
    """A side seen from outside: the left side from the left (front on the right), the right side mirrored."""
    s = Sheet(f"{'LEFT' if left else 'RIGHT'} SIDE, {P['side_t']} mm, from outside", g.D, g.H)
    # Seen from outside the left side, the front (y = 0) is on the RIGHT: u = D - y
    m = (lambda y: g.D - y) if left else (lambda y: y)
    s.poly([(m(y), z) for y, z in g.side_profile()], fill="#f3e6cf", sw=0.4)
    for y, z in g.side_screws():
        s.hole(m(y), z, P["side_screw_d"], csk=P["side_screw_d"] * 2)
    if left:
        ey0, ed = P["esp_y0"], P["esp_d"]
        s.rect(m(ey0 + ed + 1), 0, m(ey0 - 1), P["esp_h"] + 1, dash="1 1", sw=0.25, stroke="#3c8d5a")
        s.note(f"Notch from the INSIDE bottom edge (green, dashed): {r1(ed + 2)} wide from {r1(m(ey0 + ed + 1))} to {r1(m(ey0 - 1))} "
               f"from the back, {r1(P['esp_h'] + 1)} tall, {P['esp_pocket_depth']} deep (leaves {P['side_t'] - P['esp_pocket_depth']} mm): "
               "the ESP32's port end sits in it.")
        (y0, y1), z0 = g.usb_slot(), P["usb_slot_z0"]
        s.rect(m(y1), z0, m(y0), z0 + P["usb_slot_h"], fill="#fff", sw=0.3)
        s.text(m(y1), z0 + P["usb_slot_h"] + 2, f"USB-C slot {r1(y1 - y0)} x {P['usb_slot_h']} (the USB port), "
               f"{r1(m(y1))} from the back, open to the bottom edge (the plug's body sits on the base)", size=2.2)
    az0 = P["amp_board_z"] - P["amp_wire_gap"]
    cy1 = g.D - P["back_t"]
    s.rect(m(cy1), az0 - P["cleat_h"], m(cy1 - P["cleat_d"]), az0, dash="1 1", sw=0.25, stroke="#7a5a30")
    for y, z in g.cleat_screws():
        s.hole(m(y), z, P["cleat_screw_pilot"])
    s.note(f"Cleat (brown, dashed, on the inside): {P['cleat_d']} x {P['cleat_h']} x {P['cleat_w']}, its top {az0} up, against the back "
           f"panel; its 2 screws from inside: the two {P['cleat_screw_pilot']} mm pilots in it are {P['cleat_screw_pilot_depth']} deep from the INSIDE, "
           "not through. The amp strip's end rests on it.")
    for x, y in g.base_screws():
        if (x < -g.xi) == left and abs(x) > g.xi:
            s.hole(m(y), 0, 1.0)
            s.text(m(y), 3, f"M4 insert {P['insert_d']} x {P['insert_len']} (bottom edge, {r1(m(y))} from the back)", size=2.0, anchor="middle")
    s.text(m(0), -5, "FRONT", anchor="middle", color=NOTE)
    s.note(f"Holes: {P['side_screw_d']} mm, countersunk; {P['side_screw_pilot']} mm pilots into the panel edges, always; all "
           f"{P['chin_screw_len']} deep (every screw a 4 x 30: in the chin the switch counterbore and the pot pocket lie just beyond). "
           f"Outer edges rounded r{P['edge_r']} (the top-front corner r{P['edge_r_top']}); the bottom edge stays square. Brass screws.")
    s.note("Screw positions (from the back-bottom corner): " +
           ", ".join(f"({r1(m(y))}, {r1(z)})" for y, z in g.side_screws()))
    s.save(f"side_{'left' if left else 'right'}.svg")


def chin():
    w, h = g.inner_w, P["chin_h"]
    s = Sheet(f"CHIN, {P['chin_t']} mm, from the front", w, h)
    s.rect(0, 0, w, h, fill="#f3e6cf", sw=0.4)
    cx = lambda x: x + w / 2
    kx, kz = cx(P["knob_x"]), P["knob_z"]
    s.hole(kx, kz, P["knob_hole"], label=f"KNOB {P['knob_hole']}")
    bpw, bph = P["pot_body_pocket_w"], P["pot_body_pocket_h"]
    s.rect(kx - bpw / 2, kz - bph / 2, kx + bpw / 2, kz + bph / 2, dash="1 1", sw=0.25, stroke="#3c8d5a")
    pw, ph, pz = P["pot_pcb_pocket_w"], P["pot_pcb_pocket_h"], kz + P["pot_pcb_dz"]
    s.rect(kx - pw / 2, pz - ph / 2, kx + pw / 2, pz + ph / 2, dash="1 1", sw=0.25, stroke="#3c8d5a")
    for s_ in (-1, 1):
        s.hole(kx + s_ * P["pot_hole_dx"], pz + P["pot_hole_dz"], P["pot_screw_pilot"])
    s.hole(cx(P["switch_x"]), P["switch_z"], P["switch_hole"], label=f"ON/OFF {P['switch_hole']}", csk=P["switch_cbore"])
    for x, y in g.base_screws():
        if abs(x) < g.xi and y < P["chin_t"]:
            s.hole(cx(x), 0, 1.0)
            s.text(cx(x), 3, f"M4 insert {P['insert_d']} x {P['insert_len']} (bottom edge, hole {P['insert_hole_depth']} deep)", size=2.0, anchor="middle")
    s.note(f"Pot module (green, dashed, seen through the wood): {P['knob_hole']} mm through for the shaft; from INSIDE a "
           f"{pw} x {ph} pocket {P['pot_pcb_pocket_depth']} deep for the PCB, and inside it a {bpw} x {bph} pocket "
           f"{P['pot_pcb_pocket_depth'] + P['pot_body_h']} deep for the pot body (leaves "
           f"{P['chin_t'] - P['pot_pcb_pocket_depth'] - P['pot_body_h']} mm); 2 pilots {P['pot_screw_pilot']} mm for its screws.")
    s.note(f"Switch (round rocker, {P['switch_bezel']} mm bezel): {P['switch_hole']} mm through; from INSIDE a {P['switch_cbore']} mm "
           f"counterbore {P['switch_cbore_depth']} deep (leaves {P['chin_t'] - P['switch_cbore_depth']} mm for its snap-in clips).")
    s.note(f"Shaft centre {r1(cx(P['knob_x']))} from the left edge, {P['knob_z']} up; switch {r1(cx(P['switch_x']))}, {P['switch_z']} up.")
    s.note(f"Switch, in this order, the chin clamped flat on a backing board: from INSIDE the 20 mm hole saw {P['switch_cbore_depth']} deep, not through "
           f"(its pilot drill goes through); break the plug out; from the FRONT the hole saw, guided by the pilot hole, cuts the 20 hole: file it to "
           f"{P['switch_hole']}; then chisel the pocket out to {P['switch_cbore']} (the floor stays {P['chin_t'] - P['switch_cbore_depth']} mm).")
    s.note(f"The PCB pocket must be the rectangle (router, or drill out and chisel): any Forstner circle big enough for the 21 x 24 PCB "
           f"(32 or more) centred {pz} up would break through the chin's bottom edge. The body pocket: the 18 mm flat bit, "
           f"{P['pot_pcb_pocket_depth'] + P['pot_body_h']} deep, centred on the shaft hole; its spur breaks through where the shaft hole goes, so cut the pocket first and the shaft hole after, from the front.")
    s.save("chin.svg")


def face():
    w, h = g.inner_w, g.face_len
    s = Sheet(f"FACE, {P['face_t']} mm, from the front (bottom = the bevelled foot)", w, h)
    s.rect(0, 0, w, h, fill="#f3e6cf", sw=0.4)
    win = g.window()
    s.rect(win["x0"] + w / 2, win["u0"], win["x1"] + w / 2, win["u1"], fill="#fff", sw=0.4)
    s.text(w / 2, (win["u0"] + win["u1"]) / 2, f"window {P['window_w']} x {P['window_h']}", anchor="middle")
    for x, u in g.display_screws():
        s.hole(x + w / 2, u, P["display_screw_pilot"])
    mid = g.window_mid_u()
    ph2 = P["display_pcb_h"] / 2 + P["face_pocket_margin_u"]
    s.rect(0, mid - ph2, w, mid + ph2, dash="1 1", sw=0.25, stroke="#3c8d5a")
    s.note(f"Window {P['window_w']} x {P['window_h']}: {r1(win['x0'] + w / 2)} from the left, {r1(win['u0'])} up from the foot. "
           f"It is cut to the glass ({P['display_glass_w']} x {P['display_glass_h']}), overlapping it 2 mm at the sides and 1 mm top "
           "and bottom, so whatever is lit inside the glass shows; the glass's own dark border frames the picture.")
    s.note(f"The 4 small holes are {P['display_screw_pilot']} mm pilots {P['display_screw_pilot_depth']} deep drilled from INSIDE "
           f"into the dado's floor (NOT through: use a depth stop, the floor is {P['face_t'] - P['face_pocket_depth']} mm). 4 wood screws 2.9 x 9.5 on "
           f"{P['display_spacer']} mm spacers hold the display from inside through its corner holes (the glass stands {P['display_glass_t']} mm proud of the "
           "PCB, the spacers fill that under the corners); the header-side pair passes the carrier's corner holes as well. Nothing shows on the front.")
    s.note(f"Dado right across the INSIDE (green, dashed, seen through the wood): {r1(2 * ph2)} wide from {r1(mid - ph2)} to "
           f"{r1(mid + ph2)} up from the foot, {P['face_pocket_depth']} deep, leaving {P['face_t'] - P['face_pocket_depth']} mm at the "
           "window; the display lies in it, glass towards the window. Its open ends hide under the sides.")
    s.note(f"Both ends: {r1(P['face_angle'])} deg bevel the same way, so the board is a parallelogram ({r1(g.face_board_back)} on the back face, "
           f"{r1(g.face_board_front)} on the front): the foot stands flat on the chin, the top end flat under the top panel. "
           "Plane the inner foot tip off flush with the chin's back.")
    s.save("face.svg")


def top():
    w, h = g.inner_w, g.D - g.top_front_under
    s = Sheet(f"TOP, {P['top_t']} mm, from below", w, h)
    s.rect(0, 0, w, h, fill="#f3e6cf", sw=0.4)
    s.line(0, h - (g.top_y0 - g.top_front_under), w, h - (g.top_y0 - g.top_front_under), dash="1 1", sw=0.25, stroke="#7a5a30")
    s.note(f"No holes. Front edge (top of the sheet) bevelled {r1(P['face_angle'])} deg continuing the face's slope: "
           f"{r1(h)} long underneath, {r1(g.D - g.top_y0)} on top (the dashed line). The face's top end tucks under its front.")
    s.save("top.svg")


def back():
    w, h = g.inner_w, g.H - P["top_t"]
    s = Sheet(f"BACK, {P['back_t']} mm, from behind", w, h)
    s.rect(0, 0, w, h, fill="#f3e6cf", sw=0.4)
    px = w / 2 - P["power_inlet_x"]              # seen from behind, left and right swap
    s.hole(px, P["power_inlet_z"], P["power_inlet_hole"], label=f"5 V lead {P['power_inlet_hole']}")
    abz = P["amp_board_z"]
    az0 = abz - P["amp_wire_gap"]
    az1 = abz + 1.6 + P["amp_block_h"] + P["amp_screw_access"]
    wx0 = min(P["amp_block_x"]) - P["amp_block_w"] / 2 - P["amp_window_margin"]
    wx1 = max(P["amp_block_x"]) + P["amp_block_w"] / 2 + P["amp_window_margin"]
    s.rect(w / 2 - wx1, abz + 1, w / 2 - wx0, az1, fill="#fff", sw=0.4)
    s.text(w / 2 - (wx0 + wx1) / 2, az1 + 3, f"SPK terminals {r1(wx1 - wx0)} x {r1(az1 - abz - 1)}", anchor="middle", size=2.2)
    s.note(f"Speaker window {r1(wx1 - wx0)} x {r1(az1 - abz - 1)}, from {abz + 1} to {r1(az1)} up, from {r1(w / 2 - wx1)} to "
           f"{r1(w / 2 - wx0)} from the left: the strip's two green terminals show in its lower part, the space above them is "
           "for a screwdriver to reach their screws. Check against YOUR strip before cutting.")
    s.rect(0, az0, w, az1, dash="1 1", sw=0.25, stroke="#3c8d5a")
    s.note(f"Dado right across the INSIDE (green, dashed): from {az0} to {r1(az1)} up, {P['amp_pocket_depth']} deep, for the amp "
           f"strip's edge (leaves {P['back_t'] - P['amp_pocket_depth']} mm). Its open ends hide under the sides.")
    px1 = max(P["esp_board_x0"] + P["esp_board_w"], P["esp_x0"] + P["esp_w"]) + 1
    pd, ph = P["esp_back_pocket_depth"], P["esp_h"] + 1
    s.rect(w / 2 - px1, 0, w, ph, dash="1 1", sw=0.25, stroke="#3c8d5a")
    s.note(f"Pocket from the INSIDE bottom edge (green, dashed): {r1(ph)} tall, {pd} deep (leaves {P['back_t'] - pd} mm), from "
           f"{r1(w / 2 - px1)} from the left to the right edge (seen from behind): the ESP32's back end, its perfboard's rear edge and "
           "the heads of its two rear screws sit in it. It meets the left side's notch in the corner (the box's left is on the right here).")
    s.note(f"5 V inlet: {P['power_inlet_hole']} mm hole for the adapter's lead (bare wires, to the switch and the amp strip's GND "
           f"rail), {r1(px)} from the left, {P['power_inlet_z']} up (seen from behind); a rubber grommet, and a knot or a cable "
           "tie inside as strain relief.")
    s.save("back.svg")


def base():
    w, d = P["base_w"], P["lip"] + g.D
    s = Sheet(f"BASE, {P['base_t']} mm, from above (front = bottom edge)", w, d)
    s.rect(0, 0, w, d, fill="#f3e6cf", sw=0.4)
    X = lambda x: x + w / 2
    Yb = lambda y: y + P["lip"]
    s.rect(X(-g.W / 2), Yb(0), X(g.W / 2), Yb(g.D), dash="2 1.5", sw=0.3)
    s.text(X(0), Yb(g.D / 2), "the box", anchor="middle", color=NOTE)
    ex, ey = P["esp_x0"], P["esp_y0"]
    s.rect(X(ex), Yb(ey), X(ex + P["esp_w"]), Yb(ey + P["esp_d"]), dash="1 1", sw=0.2, stroke="#3c8d5a")
    s.text(X(ex + P["esp_w"] / 2), Yb(ey + P["esp_d"] / 2), "ESP32 (USB-C at the left wall)", anchor="middle", size=2.0, color="#3c8d5a")
    bx, by = P["esp_board_x0"], P["esp_board_y0"]
    s.rect(X(bx), Yb(by), X(bx + P["esp_board_w"]), Yb(by + P["esp_board_d"]), dash="1 1", sw=0.25, stroke="#3c8d5a")
    for x, y in g.esp_board_holes():
        s.hole(X(x), Yb(y), P["esp_board_pilot"])
    for x, y in g.base_screws():
        s.hole(X(x), Yb(y), P["base_screw_d"], csk=P["base_csk_d"])
    for x, y in g.ear_inserts():
        s.hole(X(x), Yb(y), P["insert_d"])
    for side in (-1, 1):
        xa, xb, y0, y1 = g.ear_box(side)
        s.rect(X(xa), Yb(y0), X(xb), Yb(y1), dash="1.5 1", sw=0.2, stroke=NOTE)
    s.text(X(0), 4, f"clamp lip {P['lip']}", anchor="middle", color=NOTE)
    s.note(f"Box screws: {P['base_screw_d']} mm through; from BELOW a 90 deg countersink {P['base_csk_d']} wide ({P['base_csk_d'] / 2 - 0.75:.0f} deep, the DeWalt "
           "countersink) for the pan head M4 x 25, into the chin's and the sides' inserts.")
    s.note(f"Ear feet: M4 inserts {P['insert_d']} x {P['insert_len']} from above (holes {P['insert_hole_depth']} deep). Green dashed: the ESP32 and, under it, its perfboard "
           f"({P['esp_board_w']} x {P['esp_board_d']}, cut down to the ESP32's outline plus one row of holes along each pin row, {g.xi + P['esp_board_x0']:.0f} mm "
           f"clear of the left side so it stays out of the notch, its rear edge in the back panel's pocket); the 4 small holes are "
           f"{P['esp_board_pilot']} mm pilots {P['esp_board_pilot_depth']} deep for its 2.9 x 9.5 screws, one at each corner in the row outside the pins. "
           "The shell comes down over the board: the back panel's pocket takes its rear edge and the two rear screw heads.")
    s.save("base.svg")


def ear():
    s = Sheet(f"EAR PLATE (x2) and EAR FOOT (x2), {P['ear_t']} mm", P["ear_w"] * 2 + 15, P["ear_plate_h"])
    s.rect(0, 0, P["ear_w"], P["ear_plate_h"], fill="#f3e6cf", sw=0.4)
    zc = 1 + P["speaker_len"] / 2
    for dz in (-P["speaker_grommet_pitch"] / 2, P["speaker_grommet_pitch"] / 2):
        s.hole(P["ear_w"] / 2, zc + dz, P["speaker_grommet_hole"])
    s.text(P["ear_w"] / 2, -5, "plate", anchor="middle", color=NOTE)
    fx = P["ear_w"] + 15
    s.rect(fx, 0, fx + P["ear_w"], P["ear_foot_d"], fill="#f3e6cf", sw=0.4)
    for y in P["ear_insert_y"]:
        s.hole(fx + P["ear_w"] / 2, y - P["ear_foot_y0"], 4.5, csk=P["base_csk_d"])
    for sx in (-1, 1):                              # up into the plate's bottom edge
        s.hole(fx + P["ear_w"] / 2 + sx * P["ear_plate_screw_dx"], P["ear_foot_d"] - P["ear_t"] / 2, 4.5, csk=P["base_csk_d"])
        s.hole(P["ear_w"] / 2 + sx * P["ear_plate_screw_dx"], 0, 1.0)
    s.text(P["ear_w"] / 2, 3, f"2 M4 inserts in the bottom edge, {P['ear_plate_screw_dx']} each side of the middle", size=2.0, anchor="middle")
    s.text(fx + P["ear_w"] / 2, -5, "foot", anchor="middle", color=NOTE)
    s.note(f"Plate: {P['speaker_grommet_hole']} mm holes {P['speaker_grommet_pitch']} mm apart for the speaker's rubber grommet pins "
           "(push-fit; or 2 mm pilots and screws through the grommets).")
    s.note(f"Foot: 4.5 mm holes, from below a 90 deg countersink {P['base_csk_d']} wide for the pan head M4 x 25: the front pair into the base wing's inserts, "
           "the back pair up into the plate's bottom edge (its 2 inserts), which stands on the foot's back edge.")
    s.save("ear.svg")


def cut_list():
    rows = g.cut_list()
    with open(os.path.join(OUT, "cutlist.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["part", "qty", "thickness", "size", "grain", "cuts", "fixed by"])
        w.writerows(rows)
    with open(os.path.join(OUT, "cutlist.md"), "w") as f:
        f.write("| Part | Qty | Thickness | Size | Grain | Cuts | Fixed by |\n|---|---|---|---|---|---|---|\n")
        for r in rows:
            f.write("| " + " | ".join(str(c) for c in r) + " |\n")
    print("wrote cutlist.csv, cutlist.md")


if __name__ == "__main__":
    side(True)
    side(False)
    chin()
    face()
    top()
    back()
    base()
    ear()
    cut_list()
