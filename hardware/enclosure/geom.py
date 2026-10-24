"""The enclosure's geometry, derived from params.json: one place for every size and hole.

Used by build_cad.py (inside FreeCAD), templates.py and render.py (plain Python), so it
must stay pure Python with no imports beyond the standard library.

Coordinates in mm: x across (0 = the middle, + = right as the player sees it),
y front to back (0 = the front of the chin, + = away from the player),
z up (0 = the top of the base, so the base is below 0).
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))


def load(path=None):
    with open(path or os.path.join(HERE, "params.json")) as f:
        return Geom(json.load(f))


class Geom:
    def __init__(self, p):
        self.p = p
        P = p
        a = math.radians(P["face_angle"])
        self.sin, self.cos = math.sin(a), math.cos(a)
        self.tan = math.tan(a)
        self.W, self.D, self.H = P["body_w"], P["body_d"], P["body_h"]
        self.inner_w = self.W - 2 * P["side_t"]
        self.xi = self.inner_w / 2                      # inner faces of the sides at +-xi
        self.run = (self.H - P["chin_h"]) * math.tan(a)  # how far back the face's top edge is
        self.face_len = (self.H - P["chin_h"]) / self.cos  # along the slope, outside
        self.face_dy = P["face_t"] / self.cos           # face thickness measured horizontally
        # the top is one board over everything: its front edge bevelled to continue the face's
        # slope, the back standing under it. top_y0 is its front edge on the top surface,
        # top_front_under the slope at its underside, where the face's top end (cut horizontal)
        # tucks under it; face_top_back is where that end reaches the face's back
        self.top_y0 = self.run
        self.top_front_under = (self.H - P["top_t"] - P["chin_h"]) * self.tan
        self.face_top_back = self.top_front_under + self.face_dy
        # the face's inner foot tip (the 2 mm of its horizontal foot behind the chin's back) planed
        # off, from the chin's back-top corner up-back at the face angle to the face's back
        t = (self.face_dy - P["chin_t"]) * self.cos / math.cos(2 * a)
        self.foot_trim = (P["chin_t"] + self.cos * t, P["chin_h"] + self.sin * t)
        # the face board itself: u of its top end on the front and on the back (a parallelogram)
        self.face_board_front = self.u_at(self.top_front_under, self.H - P["top_t"])
        self.face_board_back = self.u_at(self.face_top_back, self.H - P["top_t"])

    # (u, n) of a point (y, z): the inverse of fp
    def u_at(self, y, z):
        return self.sin * y + self.cos * (z - self.p["chin_h"])

    def n_at(self, y, z):
        return self.cos * y - self.sin * (z - self.p["chin_h"])

    # A point on the face: u along the slope from the outer foot, n into the box
    def fp(self, u, n=0.0):
        return (self.sin * u + self.cos * n, self.p["chin_h"] + self.cos * u - self.sin * n)

    # ---- the wooden parts' side profiles (y, z), extruded across x
    def side_profile(self):
        P = self.p
        return [(0, 0), (self.D, 0), (self.D, self.H), (self.run, self.H), (0, P["chin_h"])]

    def chin_profile(self):
        P = self.p
        return [(0, 0), (P["chin_t"], 0), (P["chin_t"], P["chin_h"]), (0, P["chin_h"])]

    def face_profile(self):
        P = self.p
        # both ends cut horizontal (the same 26.6 deg bevel): the foot on the chin's square top, its
        # inner tip planed off; the top end under the top panel
        return [(0, P["chin_h"]), (P["chin_t"], P["chin_h"]), self.foot_trim,
                (self.face_top_back, self.H - P["top_t"]), (self.top_front_under, self.H - P["top_t"])]

    def top_profile(self):
        P = self.p
        # one board over everything, its front edge bevelled to continue the slope
        return [(self.top_front_under, self.H - P["top_t"]), (self.D, self.H - P["top_t"]), (self.D, self.H), (self.top_y0, self.H)]

    def back_profile(self):
        P = self.p
        return [(self.D - P["back_t"], 0), (self.D, 0), (self.D, self.H - P["top_t"]), (self.D - P["back_t"], self.H - P["top_t"])]

    # ---- screws through the sides (y, z): into the chin, face, top and back edges
    def side_screws(self):
        """(y, z) of the screws through each side into the panel edges. Every one sits 1 mm past
        the middle of its panel's thickness (10 mm in from the side's outline). None into the
        chin: its pockets leave no room for one, and the base's inserts hold it."""
        P = self.p
        o = 1.0
        # the face: in the full-thickness bands above the foot and below the top, outside the
        # display dado
        # the lower one 10 up: 4.5 mm above the foot's bevel and clear of the dado above it; the
        # upper one 4.5 mm below the face's top end (which is under the top panel)
        n = P["face_t"] / 2 + o
        u_top = (self.H - P["top_t"] - 4.5 - P["chin_h"] + n * self.sin) / self.cos
        # the chin: one, mid-height, 10 from the front; it goes only chin_screw_len into the
        # chin's ends, short of the switch counterbore and the pot pocket
        s = [(n, P["chin_screw_z"])]
        s += [self.fp(u, n) for u in (10.0, u_top)]
        top_len = self.D - self.top_y0
        s += [(self.top_y0 + top_len * 0.5, self.H - P["top_t"] / 2 - o)]      # the top: one, in the middle
        bh = self.H - P["top_t"]
        # the back: 21 from its bottom (its 4 mm hole and the countersink clear the USB slot and
        # the ESP32's pocket below, the pilot stays under the amp strip's dado) and 18 from its top
        s += [(self.D - P["back_t"] / 2 - o, 21.0), (self.D - P["back_t"] / 2 - o, bh - 18.0)]
        return s

    # ---- the display window and the display (face-local: u along the slope, x across)
    def window(self):
        P = self.p
        u0 = P["window_from_foot"]
        return {"x0": -P["window_w"] / 2, "x1": P["window_w"] / 2, "u0": u0, "u1": u0 + P["window_h"]}

    def window_mid_u(self):
        w = self.window()
        return (w["u0"] + w["u1"]) / 2

    def usb_slot(self):
        """(y0, y1) of the slot in the left side for the ESP32's USB-C ports. Where its back end
        would leave only a sliver of the notch's lip (under 3 mm) it runs to the notch's end."""
        P = self.p
        ys = [P["esp_y0"] + d for d in P["usb_port_dy"]]
        y0, y1 = min(ys) - P["usb_slot_margin"], max(ys) + P["usb_slot_margin"]
        notch_end = P["esp_y0"] + P["esp_d"] + 1
        if 0 < notch_end - y1 < 3:
            y1 = notch_end
        return y0, y1

    def display_screws(self):
        """(x, u) of the 4 screws through the face into the display PCB's corner holes. The PCB
        sits display_dx off the face's centre so that its glass, which is off the PCB's centre,
        lands centred in the window."""
        P = self.p
        mid = self.window_mid_u()
        hx, hy = P["display_hole_pitch_x"] / 2, P["display_hole_pitch_y"] / 2
        return [(P["display_dx"] + sx * hx, mid + sy * hy) for sx in (-1, 1) for sy in (-1, 1)]

    def side_screw_len(self, y, z):
        """How far a side screw's thread goes into its panel's edge: 12, every one a 4 x 30
        through an 18 side (one size; the chin's pockets allow no more, and 12 mm in hardwood
        long grain holds a box that carries nothing)."""
        return self.p["chin_screw_len"]

    # ---- the ESP32's perfboard on the base: its 4 screw holes (x, y)
    def esp_board_holes(self):
        return [tuple(h) for h in self.p["esp_board_holes"]]

    # ---- the cleats under the amp strip's ends
    def cleat_screws(self):
        """(y, z) of the 2 screws through each cleat into its side, from inside: centred in the
        cleat's depth, 4 and 9 below its top (the cleat is only cleat_h tall: the ESP32 lies
        under it)."""
        P = self.p
        y = self.D - P["back_t"] - P["cleat_d"] / 2
        z1 = P["amp_board_z"] - P["amp_wire_gap"]
        return [(y, z1 - 4), (y, z1 - 9)]

    # ---- the base
    def base_screws(self):
        P = self.p
        """(x, y) of the 4 M4 screws up through the base: 2 into the chin (between the knob and
        switch counterbores), 2 into the sides' bottom edges just in front of the ESP32's notch
        (the back's bottom edge is taken by the ESP32's pocket)."""
        return ([(sx * P["chin_insert_x"], P["chin_t"] / 2) for sx in (-1, 1)] +
                [(sx * (self.W / 2 - P["side_t"] / 2), P["side_insert_y"]) for sx in (-1, 1)])

    def ear_x0(self, side):
        """The ear's inner edge (side = -1 left, +1 right)."""
        P = self.p
        return side * (self.W / 2 + P["ear_gap"])

    def ear_box(self, side):
        P = self.p
        x0 = self.ear_x0(side)
        x1 = x0 + side * P["ear_w"]
        xa, xb = min(x0, x1), max(x0, x1)
        y0 = P["ear_foot_y0"]
        y1 = y0 + P["ear_foot_d"]
        return xa, xb, y0, y1

    def ear_inserts(self):
        out = []
        for side in (-1, 1):
            xa, xb, _, _ = self.ear_box(side)
            for y in self.p["ear_insert_y"]:
                out.append(((xa + xb) / 2, y))
        return out

    # ---- the cut list
    def cut_list(self):
        P = self.p
        r = lambda v: round(v, 1)
        ear_plate_h = P["ear_plate_h"]
        re, rt, rb = P["edge_r"], P["edge_r_top"], P["edge_r_base"]
        return [
            ("Side", 2, P["side_t"], f"{r(self.D)} x {r(self.H)} profile", "front to back",
             f"chin {r(P['chin_h'])} vertical, face to the top at y {r(self.run)}, flat top {r(self.D - self.run)}; square cuts; "
             f"outer edges rounded r{re} (the top-front corner r{rt}); the left one: a notch inside its bottom edge for the ESP32's port end and the USB-C slot",
             f"{len(self.side_screws())} csk screws each into the panel edges (4 x 30, 12 in); 1 M4 insert in the bottom edge (hole {P['insert_d']} x {P['insert_hole_depth']}), {P['side_insert_y']} from the front (M4 x 25 from the base)"),
            ("Chin", 1, P["chin_t"], f"{r(self.inner_w)} x {r(P['chin_h'])}", "vertical",
             f"square; the switch pocket first, from inside: the 20 hole saw {P['switch_cbore_depth']} deep (not through, its pilot goes through), the plug broken out, "
             f"then the {P['switch_hole']} hole from the front (the hole saw guided by the pilot hole, filed to {P['switch_hole']}), then the pocket chiselled out to {P['switch_cbore']} "
             f"(the floor stays {P['chin_t'] - P['switch_cbore_depth']}: clamp the chin on a backing board); "
             "pot pockets inside (the PCB's as the 24 x 27 rectangle, router or chisel; the body's with the 18 flat bit, whose spur breaks into the shaft hole: pocket first, the shaft hole after, from the front)",
             f"1 screw per side (4 x 30 like all the side screws, {P['chin_screw_len']} mm into its ends, 2 mm short of the pockets); 2 M4 inserts in the bottom edge (holes {P['insert_d']} x {P['insert_hole_depth']}, M4 x 25 from the base); the face's foot sits on it"),
            ("Face", 1, P["face_t"], f"{r(self.inner_w)} x {r(self.face_board_back)} (the back face; {r(self.face_board_front)} on the front)", "along the slope",
             f"both ends bevelled {r(P['face_angle'])} deg the same way (a parallelogram: the foot stands on the chin, the top end tucks under the top panel), "
             f"the inner foot tip planed off flush with the chin's back; window {P['window_w']} x {P['window_h']}; "
             f"a dado across the inside, {r(P['display_pcb_h'] + 2 * P['face_pocket_margin_u'])} wide, {P['face_pocket_depth']} deep, for the display",
             f"sides (2 screws each, above and below the dado); the display from inside by 4 pan head screws 2.9 x 9.5 on {P['display_spacer']} mm spacers (2 M3 washers each) into the dado floor"),
            ("Top", 1, P["top_t"], f"{r(self.inner_w)} x {r(self.D - self.top_front_under)} (the underside; {r(self.D - self.top_y0)} on top)", "front to back",
             f"front edge bevelled {r(P['face_angle'])} deg, continuing the face's slope; no holes; front-top edge rounded r{rt}, back edge r{re}", "sides"),
            ("Back", 1, P["back_t"], f"{r(self.inner_w)} x {r(self.H - P['top_t'])}", "vertical",
             f"square; 6 mm inlet for the adapter lead; a dado across the inside, {P['amp_pocket_depth']} deep, for the amp strip; the speaker terminals' window; "
             f"a pocket from the inside bottom edge, {r(P['esp_h'] + 1)} tall and {P['esp_back_pocket_depth']} deep, for the ESP32's back end",
             "sides"),
            ("Cleat", 2, P["cleat_w"], f"{P['cleat_d']} x {P['cleat_h']} (offcuts)", "any",
             f"square; {P['cleat_screw_d']} mm holes for its 2 screws; the amp strip's ends rest on them on foam pads",
             f"2 pan head screws 2.9 x 19 from inside into the side ({P['cleat_screw_pilot']} mm pilots {P['cleat_screw_pilot_depth']} deep, from inside)"),
            ("Base", 1, P["base_t"], f"{r(P['base_w'])} x {r(P['lip'] + self.D)}", "left to right",
             f"square; clamp lip in front; top edges rounded r{rb} except the top-back edge (flush with the back panel), bottom edges r{re}",
             f"4 M4 x 25 pan head from below, each in a 90 deg countersink {P['base_csk_d']} wide, into the chin's and the sides' inserts; 4 inserts (holes {P['insert_d']} x {P['insert_hole_depth']}) for the ear feet; 4 pilots {P['esp_board_pilot']} x {P['esp_board_pilot_depth']} for the ESP32's perfboard (wood screws 2.9 x 9.5)"),
            ("Ear plate", 2, P["ear_t"], f"{P['ear_w']} x {ear_plate_h}", "vertical", f"square; free edges rounded r{re}",
             f"2 M4 x 25 pan head up through the foot into M4 inserts in its bottom edge (end grain, holes {P['insert_d']} x {P['insert_hole_depth']}, {P['ear_plate_screw_dx']} each side of the middle); speaker by its grommets"),
            ("Ear foot", 2, P["ear_t"], f"{P['ear_w']} x {P['ear_foot_d']}", "front to back", f"square; top edges rounded r{re}",
             f"2 M4 x 25 pan head into the base wing's inserts and 2 up into the plate, all 4 in 90 deg countersinks {P['base_csk_d']} wide from below"),
        ]
