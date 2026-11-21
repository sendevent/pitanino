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
        # the face's inner foot tip: the 2 mm of its horizontal foot behind the chin's back, left
        # as cut (inside the box, in free air) unless face_foot_planed, when it is planed off from
        # the chin's back-top corner up-back at the face angle to the face's back
        if P.get("face_foot_planed", True):
            t = (self.face_dy - P["chin_t"]) * self.cos / math.cos(2 * a)
            self.foot_trim = (P["chin_t"] + self.cos * t, P["chin_h"] + self.sin * t)
        else:
            self.foot_trim = (self.face_dy, P["chin_h"])
        # the face board itself: u of its top end on the front and on the back (a parallelogram)
        self.face_board_front = self.u_at(self.top_front_under, self.H - P["top_t"])
        self.face_board_back = self.u_at(self.face_top_back, self.H - P["top_t"])
        # the bar between the sides (the amp strip's floor), against the back panel
        self.bar_y1 = self.D - P["back_t"]
        self.bar_y0 = self.bar_y1 - P["bar_d"]
        self.bar_z0 = P["bar_z0"]
        self.bar_z1 = P["bar_z0"] + P["bar_t"]
        self.amp_z = self.bar_z1 + P["amp_spacer"]           # the strip's underside, on its spacers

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
        # both ends cut horizontal (the same 26.6 deg bevel): the foot on the chin's square top (its
        # inner tip planed off if face_foot_planed); the top end under the top panel
        foot = [(P["chin_t"], P["chin_h"]), self.foot_trim] if P.get("face_foot_planed", True) else [self.foot_trim]
        return [(0, P["chin_h"])] + foot + [(self.face_top_back, self.H - P["top_t"]), (self.top_front_under, self.H - P["top_t"])]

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
        # the back: back_screw_z[0] from its bottom (above the OTG socket's hole and the grommet,
        # clear of the bar's screw) and back_screw_z[1] from its top
        z0, z1 = P["back_screw_z"]
        s += [(self.D - P["back_t"] / 2 - o, float(z0)), (self.D - P["back_t"] / 2 - o, bh - float(z1))]
        return s

    # ---- the display window and the display (face-local: u along the slope, x across)
    def window(self):
        P = self.p
        u0 = P["window_from_foot"]
        return {"x0": -P["window_w"] / 2, "x1": P["window_w"] / 2, "u0": u0, "u1": u0 + P["window_h"]}

    def face_pocket(self):
        """(x0, x1, u0, u1) of the display's pocket in the face's inside: a stopped pocket around the
        PCB (it sits display_dx off centre), or right across when face_pocket_through."""
        P = self.p
        mid = self.window_mid_u()
        h2 = P["display_pcb_h"] / 2 + P["face_pocket_margin_u"]
        if P.get("face_pocket_through", True):
            x0, x1 = -self.xi, self.xi
        else:
            w2 = P["display_pcb_w"] / 2 + P["face_pocket_margin_x"]
            x0, x1 = P["display_dx"] - w2, P["display_dx"] + w2
        return x0, x1, mid - h2, mid + h2

    def window_mid_u(self):
        w = self.window()
        return (w["u0"] + w["u1"]) / 2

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

    # ---- the bar between the sides: the amp strip's floor
    def bar_dowels(self):
        """(y, z) of the 2 wooden dowels at each end of the bar: they sit dry in blind holes in the side's
        inside face and in the bar's end grain, bar_dowel_inset in from its front and back faces, mid-height.
        Two, so the bar cannot turn; the sides, screwed to the panels, hold it."""
        P = self.p
        z = (self.bar_z0 + self.bar_z1) / 2
        return [(self.bar_y0 + P["bar_dowel_inset"], z), (self.bar_y1 - P["bar_dowel_inset"], z)]

    def amp_screws(self):
        """(x, y) of the 2 screws down through the amp strip and its spacers into the bar."""
        P = self.p
        return [(P["amp_x0"] + P["amp_screw_dx"], P["amp_y0"] + P["amp_screw_dy"]),
                (P["amp_x0"] + P["amp_w"] - P["amp_screw_dx"], P["amp_y0"] + P["amp_screw_dy"])]

    # ---- the pot in the chin: panel mount by its nut through the wall its pocket leaves
    def pot_notch(self):
        """(x0, x1, z0, z1) of the notch chiselled out of the pot's pocket towards the pins: the board's tab
        and the pins sit in it; the same depth as the pocket."""
        P = self.p
        return (P["knob_x"], P["knob_x"] + P["pot_notch_x1"], P["knob_z"] - P["pot_notch_h"] / 2, P["knob_z"] + P["pot_notch_h"] / 2)

    def pot_pocket(self):
        """(x, z, d, depth) of the round pocket from the chin's inside, cut with the 20 hole saw on the shaft:
        the round board and the can sit in it, the notch takes the tab and the pins, and the wall it leaves
        takes the bushing and the nut."""
        P = self.p
        return (P["knob_x"] + P["pot_pocket_dx"], P["knob_z"], P["pot_pocket_d"], P["pot_pocket_depth"])

    def pot_wall(self):
        return self.p["chin_t"] - self.p["pot_pocket_depth"]

    def pot_lug(self):
        """(x, z) of the anti-rotation lug's hole in the pocket's floor."""
        P = self.p
        return (P["knob_x"] + P["pot_lug_dx"], P["knob_z"] + P["pot_lug_dz"])

    # ---- the back: the terminal plates' holes, the OTG socket's hole
    def plate_holes(self):
        """For each plate: (x, z) of its 2 screw pilots and of its 2 tab holes, in the box's frame
        (x across, z up)."""
        P = self.p
        out = []
        for xc in P["plate_x"]:
            zc = P["plate_z"]
            if P["plate_vertical"]:
                pil = [(xc, zc + s * P["plate_hole_pitch"] / 2) for s in (-1, 1)]
                tab = [(xc, zc + s * P["plate_tab_pitch"] / 2) for s in (-1, 1)]
            else:
                pil = [(xc + s * P["plate_hole_pitch"] / 2, zc) for s in (-1, 1)]
                tab = [(xc + s * P["plate_tab_pitch"] / 2, zc) for s in (-1, 1)]
            out.append((pil, tab))
        return out

    def plate_rect(self, xc):
        """(x0, x1, z0, z1) of a plate's outline on the back's outer face."""
        P = self.p
        w, h = (P["plate_h"], P["plate_w"]) if P["plate_vertical"] else (P["plate_w"], P["plate_h"])
        return (xc - w / 2, xc + w / 2, P["plate_z"] - h / 2, P["plate_z"] + h / 2)

    def otg_hole(self):
        """(x0, x1, z0, z1) of the OTG socket's hole through the back."""
        P = self.p
        return (P["otg_socket_x"] - P["otg_hole_w"] / 2, P["otg_socket_x"] + P["otg_hole_w"] / 2,
                P["otg_socket_z"] - P["otg_hole_h"] / 2, P["otg_socket_z"] + P["otg_hole_h"] / 2)

    def esp_port_x(self):
        """x of the ESP32's port end face."""
        P = self.p
        return P["esp_x0"] + P["esp_w"] if P["esp_port_end"] == "right" else P["esp_x0"]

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
             f"outer edges rounded r{re} (the top-front corner r{rt}); 2 dowel holes {P['dowel_d']} x {P['dowel_side_depth']} from inside for the bar",
             f"{len(self.side_screws())} csk screws each into the panel edges (4 x 30, 12 in); 1 M4 insert in the bottom edge (hole {P['insert_d']} x {P['insert_hole_depth']}), {P['side_insert_y']} from the front (M4 x 25 from the base)"),
            ("Chin", 1, P["chin_t"], f"{r(self.inner_w)} x {r(P['chin_h'])}", "vertical",
             f"square; the switch pocket first, from inside: the 20 hole saw {P['switch_cbore_depth']} deep (not through, its pilot goes through), the plug broken out, "
             f"then the {P['switch_hole']} hole from the front (the hole saw guided by the pilot hole, filed to {P['switch_hole']}), then the pocket chiselled out to {P['switch_cbore']} "
             f"(the floor stays {P['chin_t'] - P['switch_cbore_depth']}: clamp the chin on a backing board); "
             f"the pot's pocket from inside: the {P['pot_pocket_d']} hole saw on the shaft, {P['pot_pocket_depth']} deep, the plug broken out, a notch chiselled out towards the pins "
             f"(the wall left is {r(self.pot_wall())}, for the nut; or one Forstner {P['pot_alt_forstner_d']} hole {P['pot_alt_forstner_dx']} right of the shaft), then the {P['knob_hole']} bushing hole "
             f"from the front and the {P['pot_lug_d']} lug hole {P['pot_lug_depth']} deep in the pocket's floor",
             f"1 screw per side (4 x 30 like all the side screws, {P['chin_screw_len']} mm into its ends, short of the pockets); 2 M4 inserts in the bottom edge (holes {P['insert_d']} x {P['insert_hole_depth']}, M4 x 25 from the base); the face's foot sits on it"),
            ("Face", 1, P["face_t"], f"{r(self.inner_w)} x {r(self.face_board_back)} (the back face; {r(self.face_board_front)} on the front)", "along the slope",
             f"both ends bevelled {r(P['face_angle'])} deg the same way (a parallelogram: the foot stands on the chin, the top end tucks under the top panel), "
             f"window {P['window_w']} x {P['window_h']} (4 corner holes {P['window_corner_d']}, then the jigsaw); "
             f"a pocket in the inside, {r(self.face_pocket()[1] - self.face_pocket()[0])} x {r(self.face_pocket()[3] - self.face_pocket()[2])}, {P['face_pocket_depth']} deep, for the display: "
             "the window first, then the rim round it chiselled down",
             f"sides (2 screws each, above and below the pocket); the display from inside by 4 pan head screws 2.9 x 9.5 on {P['display_spacer']} mm spacers (2 M3 washers each) into the pocket floor"),
            ("Top", 1, P["top_t"], f"{r(self.inner_w)} x {r(self.D - self.top_front_under)} (the underside; {r(self.D - self.top_y0)} on top)", "front to back",
             f"front edge bevelled {r(P['face_angle'])} deg, continuing the face's slope; no holes; front-top edge rounded r{rt}, back edge r{re}", "sides"),
            ("Back", 1, P["back_t"], f"{r(self.inner_w)} x {r(self.H - P['top_t'])}", "vertical",
             f"square; {P['power_inlet_hole']} mm inlet for the adapter lead; the OTG socket's {P['otg_hole_w']} x {P['otg_hole_h']} hole; for each of the 2 terminal plates "
             f"2 pilots {P['plate_screw_pilot']} mm and 2 tab holes {P['plate_tab_hole']} mm through; nothing cut on the inside",
             "sides; the plates by 2 pan head screws 2.9 x 9.5 each from outside"),
            ("Bar", 1, P["bar_t"], f"{r(self.inner_w)} x {P['bar_d']}", "left to right",
             f"square; 2 pilots {P['amp_screw_pilot']} mm {P['amp_screw_pilot_depth']} deep in its top for the amp strip's screws; 2 dowel holes "
             f"{P['dowel_d']} x {P['dowel_bar_depth']} in each end (end grain)",
             f"4 wooden dowels {P['dowel_d']} x {P['dowel_len']}, dry, 2 into each side; the amp strip on it on 2 spacers {P['amp_spacer']} tall by 2 pan head screws 2.9 x 19"),
            ("Base", 1, P["base_t"], f"{r(P['base_w'])} x {r(P['lip'] + self.D)}", "left to right",
             f"square; clamp lip in front; top edges rounded r{rb} except the top-back edge (flush with the back panel), bottom edges r{re}",
             f"4 M4 x 25 pan head from below, each in a 90 deg countersink {P['base_csk_d']} wide, into the chin's and the sides' inserts; 4 inserts (holes {P['insert_d']} x {P['insert_hole_depth']}) for the ear feet; 4 pilots {P['esp_board_pilot']} x {P['esp_board_pilot_depth']} for the ESP32's perfboard (wood screws 2.9 x 9.5), the board {r(self.xi + P['esp_board_x0'])} from the left side"),
            ("Ear plate", 2, P["ear_t"], f"{P['ear_w']} x {ear_plate_h}", "vertical", f"square; free edges rounded r{re}",
             f"2 M4 x 25 pan head up through the foot into M4 inserts in its bottom edge (end grain, holes {P['insert_d']} x {P['insert_hole_depth']}, {P['ear_plate_screw_dx']} each side of the middle); speaker by its grommets"),
            ("Ear foot", 2, P["ear_t"], f"{P['ear_w']} x {P['ear_foot_d']}", "front to back", f"square; top edges rounded r{re}",
             f"2 M4 x 25 pan head into the base wing's inserts and 2 up into the plate, all 4 in 90 deg countersinks {P['base_csk_d']} wide from below"),
        ]
