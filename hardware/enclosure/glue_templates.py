"""Glue-on templates: every board at 1:1 on A4 pages, to print at 100 %, cut out and glue on the wood.

Each page shows one board on the face where its work is done (holes drilled from that face,
pockets and dados cut in it), with the far face's features dotted for reference, and a strip
for the bottom edge where it takes inserts. Solid line = cut line or through hole; dashed =
cut or drilled from this face, with its depth; dotted grey = on the other face. Writes
out/templates_1_board.* (series 1, on the whole board) and out/templates_2_parts.* (series 2, on the cut parts).
"""
import html
import math
import os
import shutil
import subprocess

import geom
import shopping

g = geom.load()
P = g.p
OUT = os.path.join(geom.HERE, "out")

INK, DIM, REF, DATUM = "#000", "#777", "#3c8d5a", "#1f5fbf"
THIS = "1.4 0.9"          # from this face
FAR = "0.4 0.7"           # on the other face


class Draw:
    """A board drawn at 1:1 in mm: x to the right, y up, origin at the board's lower-left corner."""

    def __init__(self, w, h, pad=5):
        self.w, self.h, self.pad = w, h, pad
        self.items = []

    def X(self, x):
        return self.pad + x

    def Y(self, y):
        return self.pad + self.h - y

    def poly(self, pts, stroke=INK, sw=0.35, dash=None, fill="none"):
        d = " ".join(f"{self.X(x):.2f},{self.Y(y):.2f}" for x, y in pts)
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.items.append(f'<polygon points="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}"{da}/>')

    def rect(self, x0, y0, x1, y1, **kw):
        self.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], **kw)

    def line(self, x0, y0, x1, y1, stroke=INK, sw=0.3, dash=None):
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.items.append(f'<line x1="{self.X(x0):.2f}" y1="{self.Y(y0):.2f}" x2="{self.X(x1):.2f}" y2="{self.Y(y1):.2f}" '
                          f'stroke="{stroke}" stroke-width="{sw}"{da}/>')

    def circle(self, x, y, d, stroke=INK, sw=0.3, dash=None):
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.items.append(f'<circle cx="{self.X(x):.2f}" cy="{self.Y(y):.2f}" r="{d / 2:.2f}" fill="none" stroke="{stroke}" stroke-width="{sw}"{da}/>')

    def cross(self, x, y, c=2.0, stroke=INK):
        self.items.append(f'<path d="M{self.X(x) - c:.2f},{self.Y(y):.2f}h{2 * c:.2f}M{self.X(x):.2f},{self.Y(y) - c:.2f}v{2 * c:.2f}" '
                          f'stroke="{stroke}" stroke-width="0.15"/>')

    def hole(self, x, y, d, label=None, ring=None, dash=None, stroke=INK, lx=None, ly=None):
        """A hole drilled from this face: centre cross, its circle (dashed if blind), a wider ring for a countersink."""
        self.circle(x, y, d, stroke=stroke, dash=dash)
        if ring:
            self.circle(x, y, ring, stroke=stroke, sw=0.25, dash=THIS)
        self.cross(x, y, stroke=stroke)
        if label:
            self.text(x + (ring or d) / 2 + 1 if lx is None else lx, y + 0.8 if ly is None else ly, label, color=stroke)

    def far_hole(self, x, y, d, label=None, ring=None):
        """A hole or recess worked from the other face, for reference."""
        self.circle(x, y, d, stroke=DIM, sw=0.25, dash=FAR)
        if ring:
            self.circle(x, y, ring, stroke=DIM, sw=0.25, dash=FAR)
        self.cross(x, y, stroke=DIM)
        if label:
            self.text(x + (ring or d) / 2 + 1, y + 0.8, label, color=DIM)

    def text(self, x, y, t, size=2.3, anchor="start", color=INK, rotate=0, weight="normal"):
        tr = f' transform="rotate({rotate} {self.X(x):.2f} {self.Y(y):.2f})"' if rotate else ""
        self.items.append(f'<text x="{self.X(x):.2f}" y="{self.Y(y):.2f}" font-size="{size}" font-family="DejaVu Sans, Arial, sans-serif" '
                          f'font-weight="{weight}" fill="{color}" text-anchor="{anchor}"{tr}>{html.escape(t)}</text>')

    def datum(self, x=None, y=None, label=""):
        """A reference line right across the drawing: the same physical line is drawn on every view
        and edge strip of a board, to align the sheets with a square."""
        if x is not None:
            self.line(x, -self.pad, x, self.h + self.pad, stroke=DATUM, sw=0.2)
            self.text(x + 0.8, self.h + self.pad - 2.2, label, size=2.2, color=DATUM, weight="bold")
            self.text(x + 0.8, -self.pad + 0.8, label, size=2.2, color=DATUM, weight="bold")
        if y is not None:
            self.line(-self.pad, y, self.w + self.pad, y, stroke=DATUM, sw=0.2)
            self.text(-self.pad + 0.3, y + 0.8, label, size=2.2, color=DATUM, weight="bold")
            self.text(self.w + self.pad - 0.3, y + 0.8, label, size=2.2, color=DATUM, weight="bold", anchor="end")

    def svg(self, x0=None, x1=None, cls=""):
        """The drawing as an SVG sized in mm; x0..x1 (board coordinates) for a tile of it."""
        x0 = 0 if x0 is None else x0
        x1 = self.w if x1 is None else x1
        W, H = x1 - x0 + 2 * self.pad, self.h + 2 * self.pad
        return (f'<svg xmlns="http://www.w3.org/2000/svg" class="{cls}" width="{W:.2f}mm" height="{H:.2f}mm" '
                f'viewBox="{x0:.2f} 0 {W:.2f} {H:.2f}">' + "".join(self.items) + "</svg>")


def r1(v):
    return f"{v:.1f}".rstrip("0").rstrip(".")


def edge_strip(L, t, holes, front_label=None, datums=()):
    """The bottom edge of a board, L long and t thick, with insert holes at the given positions."""
    d = Draw(L, t, pad=6.5)
    d.rect(0, 0, L, t, sw=0.35)
    for x, lab in datums:
        d.datum(x=x, label=lab)
    for x in holes:
        d.hole(x, t / 2, P["insert_d"], dash=THIS)
    txt = (f"{len(holes)} x {P['insert_d']} mm, {P['insert_hole_depth']} deep, for the M4 inserts" if L >= 70
           else f"{len(holes)} x {P['insert_d']}, {P['insert_hole_depth']} deep")
    d.text(L / 2, t + 1.5, txt, anchor="middle", size=2.0)
    if front_label:
        d.text(L / 2, -2.5, front_label if L >= 70 else front_label.replace("front edge at the left", "front at left"),
               anchor="middle", size=2.0, color=DIM)
    return d


# ---------------------------------------------------------------- the boards
SIDE_DATUM_Y = ((20, "A"), (60, "B"))      # from the front edge
SIDE_DATUM_Z = ((30, "C"), (90, "D"))      # up from the bottom edge
PANEL_DATUM_X = ((15, "A"), (round(g.inner_w) - 15, "B"))     # across the panels between the sides, from the box's LEFT


def side(left):
    """Both faces of a side. Outside: the screws (drilled and countersunk from outside). Inside: the bar's 2 blind
    dowel holes and the bar's place, for reference."""
    name = "LEFT" if left else "RIGHT"
    views = []
    for inside in (False, True):
        # seen from outside, the left side has the front on the right; from inside, on the left
        m = (lambda y: g.D - y) if left != inside else (lambda y: y)
        d = Draw(g.D, g.H)
        d.poly([(m(y), z) for y, z in g.side_profile()])
        for yy, lab in SIDE_DATUM_Y:
            d.datum(x=m(yy), label=lab)
        for zz, lab in SIDE_DATUM_Z:
            d.datum(y=zz, label=lab)
        for y, z in g.side_screws():
            if inside:
                d.hole(m(y), z, P["side_screw_d"])
            else:
                d.hole(m(y), z, P["side_screw_d"], ring=P["side_screw_d"] * 2)
        bx0, bx1 = sorted((m(g.bar_y0), m(g.bar_y1)))
        for by, bz in g.bar_dowels():
            if inside:
                d.hole(m(by), bz, P["dowel_d"], dash=THIS)
            else:
                d.far_hole(m(by), bz, P["dowel_d"])
        d.rect(bx0, g.bar_z0, bx1, g.bar_z1, dash="1.5 1" if inside else FAR, sw=0.2, stroke=DIM)
        for x, y in g.base_screws():
            if (x < -g.xi) == left and abs(x) > g.xi:
                d.line(m(y), 0, m(y), 3, sw=0.25)
                d.text(m(y), -3.5, "insert", anchor="middle", size=2.0, color=DIM)
        d.text(m(0) + (-4 if m(0) else 4), g.H / 2, "FRONT", anchor="middle", color=DIM, rotate=-90)
        d.text(g.D - m(0) + (4 if m(0) else -4), g.H / 2, "BACK", anchor="middle", color=DIM, rotate=-90)
        cap = (f"INSIDE face: the bar's 2 dowel holes {P['dowel_d']} x {P['dowel_side_depth']}"
               if inside else
               f"OUTSIDE face: {len(g.side_screws())} holes {P['side_screw_d']} mm through, countersunk {P['side_screw_d'] * 2} for the 4 x 30 heads")
        views.append((cap, d))
    y_ins = [y for x, y in g.base_screws() if (x < -g.xi) == left and abs(x) > g.xi][0]
    strip = edge_strip(g.D, P["side_t"], [y_ins], "FRONT at the left", datums=SIDE_DATUM_Y)
    return f"{name} SIDE", f"{P['side_t']} mm, {g.D} x {g.H}", [views, [("BOTTOM EDGE, front at the left", strip)]]


def chin():
    w, h = g.inner_w, P["chin_h"]
    kx, kz, sx, sz = P["knob_x"], P["knob_z"], P["switch_x"], P["switch_z"]
    ppx, ppz, ppd, ppdep = g.pot_pocket()
    lx, lz = g.pot_lug()
    views = []
    # from the front: the two through holes
    d = Draw(w, h)
    cx = lambda x: x + w / 2
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for zz, lab in ((10, "C"), (30, "D")):
        d.datum(y=zz, label=lab)
    d.hole(cx(kx), kz, P["knob_hole"], f"{P['knob_hole']}, bushing")
    d.hole(cx(sx), sz, P["switch_hole"], None)
    d.text(cx(sx), sz - P["switch_hole"] / 2 - 2.5, f"{P['switch_hole']}: hole saw 20, filed", anchor="middle")
    d.far_hole(cx(sx), sz, P["switch_cbore"])
    d.far_hole(cx(ppx), ppz, ppd)
    d.far_hole(cx(lx), lz, P["pot_lug_d"])
    views.append(("FRONT face: the 2 through holes (the bushing hole after the pocket behind it)", d))
    # from inside: the pockets and pilots
    d = Draw(w, h)
    ci = lambda x: w / 2 - x
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=w - xl, label=lab)
    for zz, lab in ((10, "C"), (30, "D")):
        d.datum(y=zz, label=lab)
    d.hole(ci(kx), kz, P["knob_hole"])
    d.hole(ci(ppx), ppz, ppd, dash=THIS)
    d.hole(ci(lx), lz, P["pot_lug_d"], dash=THIS)
    d.text(w / 2, h + 1.5, f"pot pocket: hole saw {ppd}, {ppdep} deep, a notch to the pins (wall {r1(g.pot_wall())}); lug hole {P['pot_lug_d']}, {P['pot_lug_depth']} deep in its floor; "
           f"then the {P['knob_hole']} bushing hole from the front",
           anchor="middle", size=2.0)
    d.hole(ci(sx), sz, P["switch_hole"])
    d.hole(ci(sx), sz, 20, dash=THIS)
    d.hole(ci(sx), sz, P["switch_cbore"], dash=THIS)
    d.text(ci(sx), sz - P["switch_cbore"] / 2 - 2.5, f"hole saw 20, {P['switch_cbore_depth']} deep, then chisel to {P['switch_cbore']}", anchor="middle", size=2.0)
    views.append(("INSIDE face: the two pockets (dashed) and the lug hole; the pockets first, then the holes from the front", d))
    ins = [x + w / 2 for x, y in g.base_screws() if abs(x) < g.xi and y < P["chin_t"]]
    views.append(("BOTTOM EDGE, seen with the front face towards you", edge_strip(w, P["chin_t"], ins, "front face on this side", datums=PANEL_DATUM_X)))
    return "CHIN", f"{P['chin_t']} mm, {w} x {h}", views


def face():
    w, L = g.inner_w, g.face_board_back
    win = g.window()
    fx0, fx1, fu0, fu1 = g.face_pocket()
    through = P.get("face_pocket_through", True)
    u_back_foot = g.face_board_back - g.face_board_front         # where the bottom bevel exits on the inside face
    u_trim = g.u_at(*g.foot_trim)
    d = Draw(w, L)
    X = lambda x: w / 2 - x                                      # seen from inside: mirrored
    d.rect(0, 0, w, L)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=w - xl, label=lab)
    for uu, lab in ((20, "C"), (60, "D")):
        d.datum(y=uu, label=lab)
    d.rect(X(win["x1"]), win["u0"], X(win["x0"]), win["u1"], sw=0.35)
    rc = P["window_corner_d"] / 2
    for cx_, cu_ in ((win["x0"] + rc, win["u0"] + rc), (win["x1"] - rc, win["u0"] + rc), (win["x0"] + rc, win["u1"] - rc), (win["x1"] - rc, win["u1"] - rc)):
        d.hole(X(cx_), cu_, P["window_corner_d"])
    d.text(w / 2, (win["u0"] + win["u1"]) / 2 + 3, f"window {P['window_w']} x {P['window_h']}, through: FIRST", anchor="middle")
    d.text(w / 2, (win["u0"] + win["u1"]) / 2, f"4 corner holes {P['window_corner_d']}, then the jigsaw from hole to hole", anchor="middle", size=2.0)
    if through:
        d.rect(0, fu0, w, fu1, dash=THIS, sw=0.3)
        d.text(1.5, fu1 + 1.2, f"dado {r1(fu1 - fu0)} wide, {P['face_pocket_depth']} deep, right across this face", size=2.0)
    else:
        d.rect(X(fx1), fu0, X(fx0), fu1, dash=THIS, sw=0.3)
        d.text(w / 2, fu1 + 1.2, f"pocket {r1(fx1 - fx0)} x {r1(fu1 - fu0)}, {P['face_pocket_depth']} deep: after the window, chisel the rim down "
               f"(sides {r1((fx1 - fx0 - P['window_w']) / 2)} wide, ledges {r1((fu1 - fu0 - P['window_h']) / 2)})", anchor="middle", size=2.0)
    for x, u in g.display_screws():
        d.hole(X(x), u, P["display_screw_pilot"], dash=THIS)
    d.text(w / 2, (win["u0"] + win["u1"]) / 2 - 4, f"4 pilots {P['display_screw_pilot']} mm, {P['display_screw_pilot_depth']} deep, in the pocket floor", anchor="middle", size=2.0)
    d.line(0, u_back_foot, w, u_back_foot, dash="2 1", sw=0.3)
    d.text(w / 2, u_back_foot - 3, f"bottom bevel exits here ({r1(u_back_foot)} up); below is cut away on this face", anchor="middle", size=2.0)
    if P.get("face_foot_planed", True):
        d.line(0, u_trim, w, u_trim, dash="0.6 0.6", sw=0.25, stroke=DIM)
        d.text(w / 2, u_trim + 1.2, f"plane the foot tip back to here ({r1(u_trim)})", anchor="middle", size=2.0, color=DIM)
    d.text(w / 2, L + 1.5, f"top bevel enters at this edge and exits on the front face {r1(L - g.face_board_front)} lower", anchor="middle", size=2.0)
    d.text(-4, L / 2, "FOOT at the bottom", anchor="middle", color=DIM, rotate=-90)
    # the edge profile, 1:1: a parallelogram, foot tip planed
    a = P["face_angle"]
    t = P["face_t"]
    uc, nc = g.u_at(P["chin_t"], P["chin_h"]), g.n_at(P["chin_t"], P["chin_h"])
    pr = Draw(L, t + 8)
    planed = P.get("face_foot_planed", True)
    pr.poly([(0, 0), (g.face_board_front, 0), (L, t), (u_trim, t)] + ([(uc, nc)] if planed else []))
    pr.text(g.face_board_front / 2, -3.5, "FRONT face (shorter)", anchor="middle", size=2.0, color=DIM)
    pr.text((u_trim + L) / 2, t + 2, "INSIDE face, the template side", anchor="middle", size=2.0, color=DIM)
    pr.text(L - 1, t / 2 + 0.8, f"{r1(a)} deg", anchor="end", size=2.0)
    if planed:
        pr.text(1, t / 2 + 0.8, f"foot: planed from {r1(uc)} to {r1(u_trim)}", size=1.8)
    return ("FACE", f"{P['face_t']} mm, blank {w} x {r1(L)} (front face {r1(g.face_board_front)} after the bevels)",
            [("INSIDE face of the square blank, foot end at the bottom", d), ("Edge profile, 1:1: the bevel runs the same way at both ends", pr)])


def top():
    w, h = g.inner_w, g.D - g.top_front_under
    bev = g.top_y0 - g.top_front_under
    d = Draw(w, h)
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for yy, lab in ((10, "C"), (40, "D")):
        d.datum(y=yy, label=lab)
    d.line(0, bev, w, bev, stroke="#c0392b", sw=0.4)
    d.text(w / 2, bev + 1.5, f"FRONT bevel: cut on this line, {r1(bev)} from the front edge, the blade tilted {r1(P['face_angle'])} deg so it comes out "
           "at the underside's front edge", anchor="middle", size=2.0, color="#c0392b")
    d.line(0, bev + SHOE_SIDE, w, bev + SHOE_SIDE, stroke=SHOE, sw=0.35, dash="2 1")
    d.text(1, bev + SHOE_SIDE + 1.0, "shoe edge (about: the shoe is tilted)", size=1.8, color=SHOE)
    d.text(w / 2, -2.8, "FRONT edge", anchor="middle", color=DIM)
    return "TOP", f"{P['top_t']} mm, blank {w} x {r1(h)}, no holes", [("TOP face (the outside), front at the bottom", d)]


def back():
    w, h = g.inner_w, g.H - P["top_t"]
    d = Draw(w, h)
    X = lambda x: x + w / 2                                      # seen from inside: the box's left on the left
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for zz, lab in ((20, "C"), (80, "D")):
        d.datum(y=zz, label=lab)
    d.hole(X(P["power_inlet_x"]), P["power_inlet_z"], P["power_inlet_hole"], f"{P['power_inlet_hole']} mm, the lead")
    ox0, ox1, oz0, oz1 = g.otg_hole()
    d.rect(X(ox0), oz0, X(ox1), oz1, sw=0.35)
    d.text(X((ox0 + ox1) / 2), oz1 + 1.5, f"OTG socket {P['otg_hole_w']} x {P['otg_hole_h']}, through", anchor="middle", size=2.0)
    for i, ((pil, tab), xc) in enumerate(zip(g.plate_holes(), P["plate_x"])):
        x0, x1, z0, z1 = g.plate_rect(xc)
        d.rect(X(x0), z0, X(x1), z1, dash=FAR, sw=0.25, stroke=DIM)
        for x, z in pil:
            d.far_hole(X(x), z, P["plate_screw_pilot"])
        for x, z in tab:
            d.hole(X(x), z, P["plate_tab_hole"])
        d.text(X(xc), z1 + 1.5, f"plate {i + 1} on the outside: 2 tab holes {P['plate_tab_hole']} through, 2 pilots {P['plate_screw_pilot']} from outside",
               anchor="middle", size=1.8, color=DIM)
    d.rect(0, g.bar_z0, w, g.bar_z1, dash="1.5 1", sw=0.2, stroke=DIM)
    d.text(1.5, g.bar_z1 + 1.5, "the bar stands against this face here", size=2.0, color=DIM)
    d.text(-4, h / 2, "box's LEFT", anchor="middle", color=DIM, rotate=-90)
    return "BACK", f"{P['back_t']} mm, {w} x {h}", [("INSIDE face (the box's left on the left), bottom edge at the bottom; the plates' pilots from the OUTSIDE", d)]


def bar_board():
    w, dd = g.inner_w, P["bar_d"]
    d = Draw(w, dd)
    X = lambda x: x + w / 2
    Y = lambda y: y - g.bar_y0
    d.rect(0, 0, w, dd)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for x, y in g.amp_screws():
        d.hole(X(x), Y(y), P["amp_screw_pilot"], dash=THIS)
    ax, ay = P["amp_x0"], P["amp_y0"]
    d.rect(X(ax), Y(ay), X(ax + P["amp_w"]), Y(ay + P["amp_d"]), dash="1 1", sw=0.25, stroke=REF)
    d.text(X(0), Y(ay + P["amp_d"] / 2) - 0.8, f"amp strip on 2 spacers {P['amp_spacer']} tall; 2 pilots {P['amp_screw_pilot']} mm, {P['amp_screw_pilot_depth']} deep", anchor="middle", size=2.0, color=REF)
    d.text(w / 2, -3.5, "FRONT edge; the back edge stands against the back panel", anchor="middle", size=2.0, color=DIM)
    strip = bar_end_strip()
    return "BAR", f"{P['bar_t']} mm, {w} x {dd}, grain along its length", [[("TOP face (the box's left on the left), front edge at the bottom", d), ("an END", strip)]]


def base_draw():
    w, dd = P["base_w"], P["lip"] + g.D
    d = Draw(w, dd)
    X = lambda x: x + w / 2
    Y = lambda y: y + P["lip"]
    d.rect(0, 0, w, dd)
    for xl, lab in ((50, "A"), (250, "B")):
        d.datum(x=xl, label=lab)
    for yy, lab in ((20, "C"), (100, "D")):
        d.datum(y=yy, label=lab)
    d.rect(X(-g.W / 2), Y(0), X(g.W / 2), Y(g.D), dash="2 1.5", sw=0.25, stroke=DIM)
    d.text(X(0), Y(g.D) - 4, "the box stands here", anchor="middle", color=DIM)
    ex, ey = P["esp_x0"], P["esp_y0"]
    d.rect(X(ex), Y(ey), X(ex + P["esp_w"]), Y(ey + P["esp_d"]), dash="1 1", sw=0.2, stroke=REF)
    bx, by = P["esp_board_x0"], P["esp_board_y0"]
    d.rect(X(bx), Y(by), X(bx + P["esp_board_w"]), Y(by + P["esp_board_d"]), dash="1 1", sw=0.25, stroke=REF)
    d.text(X(bx + P["esp_board_w"] / 2), Y(by + P["esp_board_d"] / 2) + 6, "ESP32 perfboard", anchor="middle", size=2.0, color=REF)
    for x, y in g.esp_board_holes():
        d.hole(X(x), Y(y), P["esp_board_pilot"], dash=THIS)
    d.text(X(bx + P["esp_board_w"]), Y(by) - 3, f"4 pilots {P['esp_board_pilot']} mm, {P['esp_board_pilot_depth']} deep", size=2.0, anchor="end")
    for x, y in g.base_screws():
        d.hole(X(x), Y(y), P["base_screw_d"], f"{P['base_screw_d']} through, csk {P['base_csk_d']} from below" if x < 0 else None, lx=X(x) + 6)
        d.far_hole(X(x), Y(y), P["base_csk_d"])
    for x, y in g.ear_inserts():
        d.hole(X(x), Y(y), P["insert_d"], dash=THIS)
    for s_ in (-1, 1):
        xa, xb, y0, y1 = g.ear_box(s_)
        d.rect(X(xa), Y(y0), X(xb), Y(y1), dash="1.5 1", sw=0.2, stroke=DIM)
        d.text(X((xa + xb) / 2), Y(y1) - 4, f"ear foot: 2 inserts {P['insert_d']} mm, {P['insert_hole_depth']} deep", anchor="middle", size=2.0, color=DIM)
    d.text(X(0), 3, f"clamp lip {P['lip']}, FRONT edge", anchor="middle", color=DIM)
    return d


def base():
    d = base_draw()
    w = P["base_w"]
    cut = w / 2
    ov = 5
    tiles = []
    for i, (x0, x1) in enumerate(((0, cut + ov), (cut - ov, w))):
        t = Draw(w, d.h)
        t.items = list(d.items)
        t.line(cut, -4, cut, d.h + 4, dash="3 1 0.5 1", sw=0.3)
        for yy in (-2, d.h + 2):
            t.cross(cut, yy, c=3)
        t.text(cut + (-1.5 if i == 0 else 1.5), d.h + 3, "JOIN LINE: lay the sheets so these lines coincide", size=2.0, anchor="end" if i == 0 else "start")
        tiles.append((f"BASE, {'LEFT' if i == 0 else 'RIGHT'} half", f"{P['base_t']} mm, {w} x {P['lip'] + g.D}, on two sheets that overlap {2 * ov} mm at the join line",
                      [(f"TOP face (front edge at the bottom)", t.svg(x0, x1))]))
    return tiles


def ears():
    w, hp, df, t = P["ear_w"], P["ear_plate_h"], P["ear_foot_d"], P["ear_t"]
    ear_x = ((10, "A"), (46, "B"))
    plate = Draw(w, hp)
    plate.rect(0, 0, w, hp)
    for xl, lab in ear_x:
        plate.datum(x=xl, label=lab)
    for zz, lab in ((30, "C"), (140, "D")):
        plate.datum(y=zz, label=lab)
    zc = 1 + P["speaker_len"] / 2
    for dz in (-P["speaker_grommet_pitch"] / 2, P["speaker_grommet_pitch"] / 2):
        plate.hole(w / 2, zc + dz, P["speaker_grommet_hole"], f"{P['speaker_grommet_hole']} through")
    for sx in (-1, 1):
        plate.line(w / 2 + sx * P["ear_plate_screw_dx"], 0, w / 2 + sx * P["ear_plate_screw_dx"], 3, sw=0.25)
    plate.text(w / 2, -3.5, "bottom edge: 2 inserts", anchor="middle", size=2.0, color=DIM)
    foot = Draw(w, df)
    foot.rect(0, 0, w, df)
    for xl, lab in ear_x:
        foot.datum(x=xl, label=lab)
    for yy, lab in ((10, "C"), (40, "D")):
        foot.datum(y=yy, label=lab)
    foot.rect(0, df - t, w, df, dash="1.5 1", sw=0.2, stroke=DIM)
    foot.text(w / 2, df - t / 2 - 0.8, "the plate stands here", anchor="middle", size=2.0, color=DIM)
    for y in P["ear_insert_y"]:
        foot.hole(w / 2, y - P["ear_foot_y0"], 4.5, f"4.5 through", lx=w / 2 + 4)
        foot.far_hole(w / 2, y - P["ear_foot_y0"], P["base_csk_d"])
    for sx in (-1, 1):
        foot.hole(w / 2 + sx * P["ear_plate_screw_dx"], df - t / 2, 4.5)
        foot.far_hole(w / 2 + sx * P["ear_plate_screw_dx"], df - t / 2, P["base_csk_d"])
    foot.text(w / 2, -3.5, f"FRONT; all 4 holes countersunk {P['base_csk_d']} from BELOW", anchor="middle", size=2.0, color=DIM)
    strip = edge_strip(w, t, [w / 2 + sx * P["ear_plate_screw_dx"] for sx in (-1, 1)], datums=ear_x)
    return ("EAR PLATE and EAR FOOT (2 of each)", f"{t} mm; plate {w} x {hp}, foot {w} x {df}",
            [[("PLATE, outer face", plate), ("FOOT, top face (front at the bottom)", foot)], [("PLATE, bottom edge", strip)]])


# ---------------------------------------------------------------- the cutting plan
BOARD = (P.get("board_len", 800), P.get("board_w", 600))   # the board in hand: along the grain x across
KERF = 3
PLAN_SCALE = 5


N_ROWS = 2                         # how many strips to rip off the board


def layout():
    """N_ROWS strips off the board's long factory edge, stacked from the bottom, every strip starting on the
    left factory end. Each part goes to the strip where it wastes least: a part narrower than its strip is
    ripped down inside its piece, and parts that fit two or more across are stacked and split with one
    rip. Returns [(width, [cell, ...]), ...], a cell being {"along": L, "parts": [(name, across, along), ...]}
    with the parts stacked up from the strip's bottom edge."""
    from itertools import combinations
    groups = {}
    for name, me, q, across, along in shopping.parts(g):
        groups.setdefault((across, along), [name, 0])
        groups[(across, along)][1] += q
    widths = sorted({a for a, l in groups}, reverse=True)
    best = None
    for combo in combinations(widths, min(N_ROWS, len(widths))):
        if combo[0] != widths[0]:
            continue
        rows = {W: [] for W in combo}
        waste = 0
        for (across, along), (name, q) in groups.items():
            choice = None
            for W in combo:
                if W < across:
                    continue
                n = int((W + KERF) // (across + KERF))         # how many fit across the strip
                cells = -(-q // n)
                w_ = cells * along * W - q * along * across
                if choice is None or w_ < choice[0] or (w_ == choice[0] and W < choice[1]):
                    choice = (w_, W, n, cells)
            w_, W, n, cells = choice
            waste += w_
            left = q
            for _ in range(cells):
                k = min(n, left)
                rows[W].append({"along": along, "parts": [(name, across, along)] * k})
                left -= k
        if any(sum(c["along"] for c in cs) + KERF * (len(cs) - 1) > BOARD[0] for cs in rows.values()):
            continue
        if best is None or waste < best[0]:
            best = (waste, [(W, sorted(rows[W], key=lambda c: -c["along"] * len(c["parts"]))) for W in combo])
    assert best, "the parts do not fit the board in that many strips"
    return best[1]


def plan():
    """The strips stacked up from the bottom factory edge, every one starting on the left factory end, so
    the rest is one whole piece along the top edge for another job. Every cut is dimensioned from the
    factory edges, so the sheets can be glued on the whole board first and the saw then follows the paper."""
    L, Wb = BOARD
    k = 1 / PLAN_SCALE
    RED = "#c0392b"
    d = Draw(L * k, Wb * k, pad=13)
    d.rect(0, 0, L * k, Wb * k, sw=0.4)
    d.text(L * k / 2, Wb * k + 7, f"board {L} x {Wb}, grain along the {L} edge. Zero at the bottom-left corner (both factory edges), mm to the right and up.",
           anchor="middle", size=2.2)
    for v in range(0, L + 1, 10):                 # mm rulers on the two factory edges
        t = 3 if v % 100 == 0 else 2 if v % 50 == 0 else 1
        d.line(v * k, 0, v * k, -t, sw=0.2)
        if v % 100 == 0:
            d.text(v * k, -t - 2.2, str(v), anchor="middle", size=2.0)
    for v in range(0, Wb + 1, 10):
        t = 3 if v % 100 == 0 else 2 if v % 50 == 0 else 1
        d.line(0, v * k, -t, v * k, sw=0.2)
        if v % 100 == 0:
            d.text(-t - 0.8, v * k + 0.7, str(v), anchor="end", size=2.0)
    rows = layout()
    ncut = 0
    table, labels = [], []                        # the labels are drawn last, over the fills
    y0 = 0
    for W, cells in rows:
        y1 = y0 + W
        ncut += 1
        d.line(0, y1 * k, L * k, y1 * k, stroke=RED, sw=0.35, dash="2 1")
        d.text(L * k + 0.8, y1 * k + 0.8, f"{ncut}: {y1:.0f}", size=2.0, color=RED, weight="bold")
        x = 0
        for c in cells:
            along = c["along"]
            d.rect(x * k, y0 * k, (x + along) * k, y1 * k, fill="#efe3cc", sw=0.25)
            yy = y0
            inner = []
            for i, (name, across, al) in enumerate(c["parts"]):
                d.rect(x * k, yy * k, (x + al) * k, (yy + across) * k, fill="#f3e6cf", sw=0.25)
                d.text((x + al / 2) * k, (yy + across / 2) * k - 0.8, name, anchor="middle", size=2.0)
                d.text((x + al / 2) * k, (yy + across / 2) * k + 2.4, f"{across:g} x {al:g}", anchor="middle", size=1.8, color=DIM)
                table.append((name, f"{x:.0f}", f"{yy:.0f}", f"{al:g} x {across:g}"))
                yy += across
                if yy < y1 - 1e-6:                 # a rip inside the piece: the part is narrower than what is above it
                    inner.append(yy)
                yy += KERF
            x += along
            ncut += 1                              # the crosscut frees the piece, then the rips inside it
            d.line(x * k, y0 * k, x * k, y1 * k, stroke=RED, sw=0.35)
            labels.append((x * k, (y0 * k - 8.5) if y0 == 0 else (y1 * k + 1.4), f"{ncut}: {x:.0f}", "middle"))
            for yy in inner:
                ncut += 1
                d.line((x - along) * k, yy * k, x * k, yy * k, stroke=RED, sw=0.35)
                labels.append(((x - along) * k + 0.6, yy * k - 2.4, f"{ncut}: {yy:.0f}", "start"))
            x += KERF
        y0 = y1 + KERF
    for lx, ly, t, anc in labels:
        d.text(lx, ly, t, anchor=anc, size=1.8, color=RED, weight="bold")
    d.text(L * k / 2, ((y0 + Wb) / 2) * k, f"rest {L} x {Wb - y0:.0f}, whole, from {y0:.0f} up to the top factory edge", anchor="middle", color=DIM)
    rws = "".join(f"<tr><td>{html.escape(n)}</td><td class='n'>{x}</td><td class='n'>{y}</td><td class='n'>{sz}</td></tr>" for n, x, y, sz in table)
    tbl = ("<table class='plan'><thead><tr><th>Part</th><th>From the left end</th><th>From the bottom edge</th><th>Along x across</th></tr></thead>"
           f"{rws}</table>")
    nparts = sum(len(c["parts"]) for W, cs in rows for c in cs)
    notes = [
        f"Red dashed: the {len(rows)} rips, the full {L} length, each labelled with its number and its height from the bottom edge. Red solid across a strip: "
        f"the crosscuts, with their distance from the left end; red solid along a piece: a rip inside it, with its height, where two parts share a piece "
        f"or a part is narrower than its strip. Cut in number order: a strip's rip, then piece by piece from the left: the crosscut, then the rips inside. {KERF} mm kerfs are allowed for.",
        "The strips are stacked from the bottom factory edge and start on the left factory end, so the rest stays one whole piece with a factory edge. "
        "Glue the sheets at the positions below, then saw to the paper.",
        tbl,
    ]
    return ("CUTTING PLAN", f"1:{PLAN_SCALE}, {nparts} parts in {len(rows)} strips, {ncut} cuts", [("Where every part comes from", d)], notes)


CSS = """
 @page { size: A4; margin: 10mm; }
 body { font: 8.5pt/1.25 "DejaVu Sans", Arial, sans-serif; color: #000; margin: 0; }
 section { break-after: page; }
 section:last-child { break-after: auto; }
 h2 { font-size: 10.5pt; margin: 0 0 1mm; }
 h2 span { font-weight: normal; font-size: 8.5pt; color: #333; }
 p.key { font-size: 7.3pt; color: #333; margin: 0 0 1mm; }
 p.note { font-size: 8pt; margin: 0 0 1mm; }
 table.plan { border-collapse: collapse; font-size: 8pt; margin-top: 1mm; }
 table.plan th, table.plan td { border: 0.2mm solid #666; padding: 0.4mm 2mm; text-align: left; }
 table.plan td.n { text-align: center; }
 .bar { display: block; margin: 0 0 1mm; }
 figure { margin: 0 0 1.5mm; break-inside: avoid; }
 figcaption { font-size: 7.5pt; margin: 0 0 0.5mm; }
 .row { display: flex; gap: 4mm; align-items: flex-start; }
 svg { display: block; }
"""


def bar():
    """A 100 mm bar with 10 mm ticks and a 50 mm vertical, to check the print scale."""
    ticks = "".join(f'<line x1="{2 + i * 10}" y1="2" x2="{2 + i * 10}" y2="{4.5 if i % 5 else 6}" stroke="#000" stroke-width="0.25"/>' for i in range(11))
    return (f'<svg class="bar" xmlns="http://www.w3.org/2000/svg" width="170mm" height="8mm" viewBox="0 0 170 8">'
            f'<line x1="2" y1="2" x2="102" y2="2" stroke="#000" stroke-width="0.4"/>{ticks}'
            f'<text x="105" y="4" font-size="2.6" font-family="DejaVu Sans, Arial, sans-serif">100 mm: check before cutting</text></svg>')


PRINT_W = 190                      # A4 less the 10 mm margins; wider content makes Chrome shrink EVERY page


def page(title, sub, views, notes=(), land=False):
    """views: (caption, drawing) pairs, or lists of them to be laid out side by side."""
    rows = views if isinstance(views[0], list) else [[v] for v in views]
    for row in rows:
        width = sum((float(v.split('width="')[1].split("mm")[0]) if isinstance(v, str) else v.w + 2 * v.pad) for cap, v in row) + 4 * (len(row) - 1)
        limit = 277 if land else PRINT_W
        assert width <= limit, f"{title}: a row is {width:.0f} mm wide, over the {limit} printable"
    body = "".join("<div class='row'>" + "".join(f"<figure><figcaption>{html.escape(cap)}</figcaption>{v if isinstance(v, str) else v.svg()}</figure>"
                                                  for cap, v in row) + "</div>" for row in rows)
    cls = " class='land'" if land else ""
    return (f"<section{cls}><h2>{html.escape(title)} <span>{html.escape(sub)}</span></h2>"
            f"<p class='key'>1:1, print at 100 % (no fit-to-page). Solid: cut line or through hole. Dashed: from this face, depth given. "
            f"Dotted grey: on the other face, for reference. Crosses mark hole centres. Blue lines A, B (and C, D) are the same lines on every view and edge strip "
            f"of this board: carry them round the edges with a square to line the sheets up.</p>{bar()}{body}"
            + "".join(n if n.startswith("<table") else f"<p class='note'>{html.escape(n)}</p>" for n in notes) + "</section>")


def face_edges():
    """The face's two long edges at 1:1, foot down, each as seen looking at that edge with the big template
    beside it: the bevels, the planed foot tip (if face_foot_planed), the display's dado or pocket (dotted when it is
    stopped and so does not reach the edge), and the C/D guides.
    The window does not reach the edges: it is shown dotted for reference."""
    t, L = P["face_t"], g.face_board_back
    front = g.face_board_front
    u_trim = g.u_at(*g.foot_trim)
    uc, nc = g.u_at(P["chin_t"], P["chin_h"]), g.n_at(P["chin_t"], P["chin_h"])
    mid = g.window_mid_u()
    fx0, fx1, fu0, fu1 = g.face_pocket()
    ph2 = (fu1 - fu0) / 2
    dd = P["face_pocket_depth"]
    win = g.window()
    through = P.get("face_pocket_through", True)
    planed = P.get("face_foot_planed", True)
    views = []
    for inside_right, cap in ((True, "the box's RIGHT end of the face, seen from the right: inside face on the right"),
                              (False, "the box's LEFT end of the face, seen from the left: inside face on the left")):
        X = (lambda n: n) if inside_right else (lambda n: t - n)          # n: 0 front face, t inside face
        d = Draw(t, L, pad=24)
        d.poly([(X(n), u) for u, n in [(0, 0), (front, 0), (L, t), (u_trim, t)] + ([(uc, nc)] if planed else [])], sw=0.4)
        if through:
            d.rect(X(t - dd), mid - ph2, X(t), mid + ph2, dash=THIS, sw=0.35)
        else:
            d.rect(X(t - dd), mid - ph2, X(t), mid + ph2, dash=FAR, sw=0.25, stroke=DIM)
        d.rect(X(0), win["u0"], X(t - dd), win["u1"], dash=FAR, sw=0.25, stroke=DIM)
        for uu, lab in ((20, "C"), (60, "D")):
            d.datum(y=uu, label=lab)
        side_in, side_out = (t + 1.5, "start"), (-1.5, "end")
        tx_in, an_in = side_in if inside_right else side_out
        tx_out, an_out = side_out if inside_right else side_in
        d.text(tx_in, L / 2, "INSIDE", anchor=an_in, size=2.2, weight="bold")
        d.text(tx_out, L / 2, "FRONT", anchor=an_out, size=2.2, weight="bold")
        lab = "dado" if through else "pocket"
        d.text(tx_in, mid + ph2 - 2.6, f"{lab} {r1(mid + ph2)}", anchor=an_in, size=2.0)
        d.text(tx_in, mid - ph2 + 0.3, f"{lab} {r1(mid - ph2)}", anchor=an_in, size=2.0)
        if not through:
            d.text(tx_in, mid - 9, "inside, not at", anchor=an_in, size=1.8, color=DIM)
            d.text(tx_in, mid - 11.5, "the edge", anchor=an_in, size=1.8, color=DIM)
        # dimension lines across the thickness: the dado's depth and the floor left under it
        for n0, n1, lab, yy in ((t - dd, t, f"{dd} deep", mid + 6), (0, t - dd, f"floor {r1(t - dd)}", mid - 6)):
            xa, xb = sorted((X(n0), X(n1)))
            d.line(xa, yy, xb, yy, sw=0.25)
            for xx in (xa, xb):
                d.line(xx, yy - 1.2, xx, yy + 1.2, sw=0.25)
            d.text((xa + xb) / 2, yy + 1.2, lab, anchor="middle", size=2.0, weight="bold")
        # dimension lines along the length: each pointed end to the nearer end of the dado
        for n_tip, u0, u1 in (((t, mid + ph2, L), (0, 0, mid - ph2)) if through else ()):
            out = 1 if (n_tip == t) == inside_right else -1                 # +1: right of the drawing
            xe = X(n_tip)
            xd = xe + out * 4
            for uu in (u0, u1):
                d.line(xe + out * 0.5, uu, xd + out * 1.2, uu, sw=0.2)
            d.line(xd, u0, xd, u1, sw=0.25)
            for uu, s in ((u0, 1), (u1, -1)):
                d.line(xd, uu, xd - 0.6, uu + s * 1.5, sw=0.25)
                d.line(xd, uu, xd + 0.6, uu + s * 1.5, sw=0.25)
            d.text(xd + out * 1.2, (u0 + u1) / 2 - 0.7, f"{r1(u1 - u0)}", anchor="start" if out > 0 else "end",
                   size=2.0, weight="bold")
        d.text(tx_out, (win["u0"] + win["u1"]) / 2 - 3, "window inside,", anchor=an_out, size=1.8, color=DIM)
        d.text(tx_out, (win["u0"] + win["u1"]) / 2 - 5.5, "not at the edge", anchor=an_out, size=1.8, color=DIM)
        if planed:
            d.text(tx_in, u_trim, f"{r1(u_trim)} planed", anchor=an_in, size=1.8)
        d.text(tx_in, g.face_board_back - front - 2.5, f"{r1(L - front)} bevel", anchor=an_in, size=1.8, color=DIM)
        d.text(tx_out, front, f"{r1(front)} bevel", anchor=an_out, size=1.8, color=DIM)
        d.text(t / 2, -4, "FOOT", anchor="middle", size=2.2, color=DIM)
        d.text(t / 2, L + 2, "TOP", anchor="middle", size=2.2, color=DIM)
        views.append((cap, d))
    return ("FACE, both long edges", f"{t} mm thick, {r1(L)} long, foot down; heights from the foot end", [views])


# ================================================================ two series of templates
# Series 1 goes on the whole board before any cut: every separating cut numbered, with the line where the
# jigsaw shoe's side edge runs, and everything easier in a big clamped board (the face's window with its
# stop marks for the shoe's front, every hole drilled from the board's top face, the face's pocket).
# Series 2 goes on the cut parts: the two sides stacked, the other faces and the edges.

SHOE_FRONT = P.get("jigsaw_shoe_front", 36)        # blade teeth to the shoe's front edge
SHOE_SIDE = P.get("jigsaw_shoe_side", 35)          # blade to the shoe's side edge
SHOE = "#d35400"                                   # the shoe marks


def placements():
    """Every part's place on the board: the same order as plan()."""
    out, seen, y0 = [], {}, 0
    for W, cells in layout():
        x = 0
        for c in cells:
            yy = y0
            for name, across, al in c["parts"]:
                k = seen.get(name, 0)
                seen[name] = k + 1
                out.append(dict(name=name, k=k, x=x, y=yy, along=al, across=across, y0=y0, y1=y0 + W))
                yy += across + KERF
            x += c["along"] + KERF
        y0 += W + KERF
    return out


def cuts():
    """The separating cuts in plan()'s order: (number, x0, y0, x1, y1 of the kerf band, guide side) with the
    guide side +1 or -1 across the cut: where the shoe's side edge runs, on the bigger piece."""
    out, n, y0 = [], 0, 0
    for W, cells in layout():
        y1 = y0 + W
        n += 1
        out.append((n, 0, y1, BOARD[0], y1 + KERF, "rip", -1))
        x = 0
        for c in cells:
            along = c["along"]
            n += 1
            out.append((n, x + along, y0, x + along + KERF, y1, "cross", 1))
            yy = y0
            for name, across, al in c["parts"]:
                yy += across
                if yy < y1 - 1e-6:
                    n += 1
                    below, above = yy - y0, y1 - yy - KERF
                    out.append((n, x, yy, x + along, yy + KERF, "inner", 1 if above >= below else -1))
                yy += KERF
            x += along + KERF
        y0 = y1 + KERF
    return out


def part_features(p):
    """What series 1 marks on a part, in the part's own frame: a along the board (0 at its left end), c across
    (0 at its lower edge), as seen on the board's top face. Returns (up-face label, [features]); a feature is
    ("hole", a, c, d, label, blind?) / ("rect", a0, c0, a1, c1, dash, label) / ("circle", a, c, d, dash, label) /
    ("line", a0, c0, a1, c1, label)."""
    nm, xi = p["name"], g.xi
    F = []
    if nm == "Face":                                  # inside face up: a = u from the foot, c = x + xi
        w = g.window()
        rc = P["window_corner_d"] / 2
        F.append(("rect", w["u0"], w["x0"] + xi, w["u1"], w["x1"] + xi, None, f"window {P['window_w']} x {P['window_h']}, through"))
        for u in (w["u0"] + rc, w["u1"] - rc):
            for x in (w["x0"] + rc, w["x1"] - rc):
                F.append(("hole", u, x + xi, P["window_corner_d"], None, False))
        fx0, fx1, fu0, fu1 = g.face_pocket()
        F.append(("rect", fu0, fx0 + xi, fu1, fx1 + xi, THIS, f"pocket {r1(fx1 - fx0)} x {r1(fu1 - fu0)}, {P['face_pocket_depth']} deep: after the window, chisel"))
        for x, u in g.display_screws():
            F.append(("hole", u, x + xi, P["display_screw_pilot"], f"2 x {P['face_pocket_depth'] + P['display_screw_pilot_depth']}", True))
        ub = g.face_board_back - g.face_board_front
        F.append(("line", ub, 0, ub, g.inner_w, "bevel line, step 2"))
        return "INSIDE face up; FOOT at the LEFT, box's left side at the BOTTOM", F
    if nm == "Chin":                                  # inside face up: a = z, c = x + xi
        kx, kz, sx, sz = P["knob_x"], P["knob_z"], P["switch_x"], P["switch_z"]
        px_, pz_, pd_, pdep = g.pot_pocket()
        lx, lz = g.pot_lug()
        F.append(("hole", kz, kx + xi, 2, "1: 2 through, shaft", False))
        nx0, nx1, nz0, nz1 = g.pot_notch()
        F.append(("label", (nz0 + nz1) / 2, nx1 + xi + 1.5, f"3: chisel the notch, {pdep} deep"))
        F.append(("hole", lz, lx + xi, P["pot_lug_d"], f"<1: 3 x {P['pot_pocket_depth'] + P['pot_lug_depth']}, lug", True))
        F.append(("circle", pz_, px_ + xi, pd_, THIS, f"2: hole saw {pd_} x {pdep}, plug out"))
        nx0, nx1, nz0, nz1 = g.pot_notch()
        F.append(("rect", nz0, nx0 + xi, nz1, nx1 + xi, THIS, None))
        F.append(("circle", pz_, P["knob_x"] + P["pot_alt_forstner_dx"] + xi, P["pot_alt_forstner_d"], FAR, None))
        F.append(("circle", sz, sx + xi, 20, THIS, f"4: hole saw 20 x {P['switch_cbore_depth']}"))
        F.append(("circle", sz, sx + xi, P["switch_cbore"], FAR, f"chisel to {P['switch_cbore']}"))
        return "INSIDE up; BOTTOM edge LEFT", F
    if nm == "Back":                                  # outside face up: a = z, c = x + xi
        F.append(("hole", P["power_inlet_z"], P["power_inlet_x"] + xi, P["power_inlet_hole"], f"{P['power_inlet_hole']}, grommet", False))
        ox0, ox1, oz0, oz1 = g.otg_hole()
        F.append(("rect", oz0, ox0 + xi, oz1, ox1 + xi, None, f"{P['otg_hole_w']} x {P['otg_hole_h']}: two 7.5 holes, file"))
        for dx_ in (-3.75, 3.75):
            F.append(("hole", P["otg_socket_z"], P["otg_socket_x"] + dx_ + xi, 7.5, None, False))
        for (pil, tab), xc in zip(g.plate_holes(), P["plate_x"]):
            x0, x1, z0, z1 = g.plate_rect(xc)
            F.append(("rect", z0, x0 + xi, z1, x1 + xi, FAR, None))
            for x, z in pil:
                F.append(("hole", z, x + xi, P["plate_screw_pilot"], f"2 x {P['plate_screw_pilot_depth']}", True))
            for x, z in tab:
                F.append(("hole", z, x + xi, P["plate_tab_hole"], None, False))
        return "OUTSIDE face up; BOTTOM edge at the LEFT, box's left side at the BOTTOM", F
    if nm == "Base":                                  # top face up: a = x + base_w / 2, c = y + lip
        A, C = (lambda x: x + P["base_w"] / 2), (lambda y: y + P["lip"])
        F.append(("rect", A(-g.W / 2), C(0), A(g.W / 2), C(g.D), FAR, "the box stands here"))
        for x, y in g.esp_board_holes():
            F.append(("hole", A(x), C(y), P["esp_board_pilot"], f"2 x {P['esp_board_pilot_depth']}", True))
        for x, y in g.base_screws():
            F.append(("hole", A(x), C(y), P["base_screw_d"], f"{P['base_screw_d']} through", False))
        for x, y in g.ear_inserts():
            F.append(("hole", A(x), C(y), P["insert_d"], f"6 x {P['insert_hole_depth']}", True))
        return "TOP face up; FRONT edge (the clamp lip) at the BOTTOM", F
    if nm == "Bar":                                   # top face up: a = x + xi, c = y - bar_y0
        for x, y in g.amp_screws():
            F.append(("hole", x + xi, y - g.bar_y0, P["amp_screw_pilot"], f"2.5 x {P['amp_screw_pilot_depth']}", True))
        return "TOP face up; FRONT edge at the BOTTOM", F
    if nm == "Ear plate":                             # a = up from the bottom edge, c across
        zc = 1 + P["speaker_len"] / 2
        for dz in (-P["speaker_grommet_pitch"] / 2, P["speaker_grommet_pitch"] / 2):
            F.append(("hole", zc + dz, P["ear_w"] / 2, P["speaker_grommet_hole"], "6.5 (7) through", False))
        return "bottom edge at the LEFT", F
    if nm == "Ear foot":                              # top face up: a = y - y0, c = x - xa
        xa, xb, y0, y1 = g.ear_box(-1)
        for x, y in [(x, y) for x, y in g.ear_inserts() if xa < x < xb] + \
                    [((xa + xb) / 2 + sx * P["ear_plate_screw_dx"], y1 - P["ear_t"] / 2) for sx in (-1, 1)]:
            F.append(("hole", y - y0, x - xa, 4.5, "4.5", False))
        return "TOP face up, front at the LEFT", F
    return "step 2", F


def window_cuts(p):
    """The face's window, cut in the board: each of its 4 straight cuts from corner hole to corner hole, with the
    line the shoe's side edge follows and the mark the shoe's front reaches when the blade enters the far hole.
    Returns [(a0, c0, a1, c1, guide offset (signed, across the cut), stop point (a, c))] in the face's frame."""
    w, xi = g.window(), g.xi
    rc = P["window_corner_d"] / 2
    a0, a1, c0, c1 = w["u0"], w["u1"], w["x0"] + xi, w["x1"] + xi
    out = []
    for c in (c0, c1):                                # along a, left to right
        out_side = -1 if c == c0 else 1
        side = out_side if 0 <= p["y"] + c + out_side * SHOE_SIDE <= BOARD[1] else -out_side
        out.append((a0 + rc, c, a1 - rc, c, side * SHOE_SIDE, (a1 - rc + SHOE_FRONT, c)))
    for a in (a0, a1):                                # along c, upwards (into the board)
        out_side = -1 if a == a0 else 1
        out.append((a, c0 + rc, a, c1 - rc, out_side * SHOE_SIDE, (a, c1 - rc + SHOE_FRONT)))
    return out


def board_draw():
    """The whole board at 1:1 in board coordinates (x along from the left factory end, y up from the lower
    factory edge): parts, cuts, shoe lines, holes, the window's stop marks, the shared grid."""
    L, Wb = BOARD
    d = Draw(L, Wb, pad=30)
    # the shared grid: thin blue lines every 50 (labelled every 100 along), crosses where they meet
    for x in range(0, L + 1, 50):
        d.line(x, -20, x, Wb + 20, stroke=DATUM, sw=0.12 if x % 100 else 0.2)
    for y in range(0, Wb + 1, 50):
        d.line(-20, y, L + 20, y, stroke=DATUM, sw=0.12 if y % 100 else 0.2)
    for x in range(0, L + 1, 50):
        for y in range(0, Wb + 1, 50):
            d.cross(x, y, c=3, stroke=DATUM)
            if x and y:                               # on the edges the rulers already number them; below the line
                d.text(x + 1, y - 2.2, f"{x}/{y}", size=1.6, color=DATUM)
    d.rect(0, 0, L, Wb, sw=0.5)
    for v in range(0, L + 1, 10):                     # mm rulers on the factory edges: short ticks below, the numbers just inside
        t = 2.5 if v % 50 == 0 else 1.2
        d.line(v, 0, v, -t, sw=0.2)
        if v % 50 == 0:
            d.text(v + 0.6, 1.0, str(v), size=1.8)
    for v in range(0, Wb + 1, 10):
        t = 4 if v % 100 == 0 else 2.5 if v % 50 == 0 else 1.2
        d.line(0, v, -t, v, sw=0.2)
        if v % 50 == 0 and v:
            d.text(1.0, v + 0.8, str(v), size=1.8)
    # the cuts: the kerf band in red with its number, the shoe's side-edge line beside it
    for n, x0, y0, x1, y1, kind, side in cuts():
        d.rect(x0, y0, x1, y1, stroke="#c0392b", sw=0.25, fill="#f5b7b1")
        if kind == "cross":
            xm = (x0 + x1) / 2
            gx = xm + side * SHOE_SIDE
            d.line(gx, y0, gx, y1, stroke=SHOE, sw=0.35, dash="2 1")
            for yy in (y0 + 8, (y0 + y1) / 2, y1 - 8):
                d.text(xm, yy, str(n), anchor="middle", size=2.6, color="#c0392b", weight="bold")
            d.text(gx - 0.8, y0 + 14, f"shoe {n}", size=1.8, color=SHOE, anchor="end")
        else:
            ym = (y0 + y1) / 2
            gy = ym + side * SHOE_SIDE
            d.line(x0, gy, x1, gy, stroke=SHOE, sw=0.35, dash="2 1")
            for xx in range(int(x0) + 40, int(x1) - 10, 120):
                d.text(xx, y0 + 0.5, str(n), anchor="middle", size=2.4, color="#c0392b", weight="bold")
                d.text(xx + 20, gy + 0.8, f"shoe {n}", anchor="middle", size=1.8, color=SHOE)
    # the parts with what is done on them in the board
    for p in placements():
        X0, Y0 = p["x"], p["y"]
        T = lambda a, c: (X0 + a, Y0 + c)
        d.rect(X0, Y0, X0 + p["along"], Y0 + p["across"], sw=0.35)
        up, F = part_features(p)
        ty = Y0 + p["across"] - 4
        for n_, cx0, cy0, cx1, cy1, kind, side in cuts():
            if kind != "cross":
                gy_ = (cy0 + cy1) / 2 + side * SHOE_SIDE
                if cx0 <= X0 + p["along"] / 2 <= cx1 and ty - 6 <= gy_ <= ty + 3.5:
                    ty = gy_ - 4
        d.text(X0 + p["along"] / 2, ty, f"{p['name'].upper()}{' ' + str(p['k'] + 1) if p['name'] in ('Side', 'Ear plate', 'Ear foot') else ''}",
               anchor="middle", size=3.0, weight="bold")
        d.text(X0 + p["along"] / 2, ty - 3.5, up, anchor="middle", size=2.0, color=DIM)
        for f in F:
            if f[0] == "hole":
                _, a, c, dia, lab, blind = f
                x, y = T(a, c)
                d.hole(x, y, dia, dash=THIS if blind else None)
                if lab and lab.startswith("<"):
                    d.text(x - dia / 2 - 0.8, y - 2.2, lab[1:], size=1.7, anchor="end")
                elif lab:
                    d.text(x + dia / 2 + 0.8, y - 2.2, lab, size=1.7)
            elif f[0] == "rect":
                _, a0, c0, a1, c1, dash, lab = f
                (x0, y0), (x1, y1) = T(a0, c0), T(a1, c1)
                d.rect(min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1), dash=dash, sw=0.3, stroke=DIM if dash == FAR else INK)
                if lab:
                    d.text((x0 + x1) / 2, max(y0, y1) + 1.0 if dash != FAR else min(y0, y1) + 1.5, lab, anchor="middle", size=1.8,
                           color=DIM if dash == FAR else INK)
            elif f[0] == "circle":
                _, a, c, dia, dash, lab = f
                x, y = T(a, c)
                d.circle(x, y, dia, dash=dash, stroke=DIM if dash == FAR else INK)
                d.cross(x, y)
                if lab:
                    d.text(x, y + dia / 2 + 1.0, lab, anchor="middle", size=1.7)
            elif f[0] == "label":
                _, a, c, lab = f
                x, y = T(a, c)
                d.text(x, y, lab, anchor="middle", size=1.7)
            elif f[0] == "line":
                _, a0, c0, a1, c1, lab = f
                (x0, y0), (x1, y1) = T(a0, c0), T(a1, c1)
                d.line(x0, y0, x1, y1, dash="2 1", sw=0.3)
                d.text(x0 + 1, (y0 + y1) / 2, lab, size=1.7, rotate=-90)
        if p["name"] == "Face":
            wc = window_cuts(p)
            hs = [T(*w_[5]) for w_ in wc if w_[1] == w_[3]]        # the cuts along the board: their stops share an x
            vs = [T(*w_[5]) for w_ in wc if w_[0] == w_[2]]        # across: their stops share a y
            if hs:
                sx_ = hs[0][0]
                ya, yb = min(y for _, y in hs) - 40, max(y for _, y in hs) + 40
                d.line(sx_, ya, sx_, yb, stroke=SHOE, sw=0.5)
                d.text(sx_ + 0.8, yb - 2.5, "shoe front: stop (the cuts along)", size=1.7, color=SHOE)
            if vs:
                sy_ = vs[0][1]
                xa, xb = min(x for x, _ in vs) - 40, max(x for x, _ in vs) + 40
                d.line(xa, sy_, xb, sy_, stroke=SHOE, sw=0.5)
                d.text(xa, sy_ + 1.0, "shoe front: stop (the cuts across)", size=1.7, color=SHOE)
            for a0, c0, a1, c1, off, (sa, sc) in wc:
                (x0, y0), (x1, y1), (sx, sy) = T(a0, c0), T(a1, c1), T(sa, sc)
                if y0 == y1:                         # along the board: the guide above or below, the stop to the right
                    d.line(x0, y0 + off, sx, y0 + off, stroke=SHOE, sw=0.3, dash="1.5 1")
                    d.line(x1, y1, sx, sy, stroke=SHOE, sw=0.2, dash="0.5 0.6")
                    d.line((x0 + x1) / 2 - 3, y0, (x0 + x1) / 2 + 3, y0, sw=0.4)
                    d.poly([((x0 + x1) / 2 + 3, y0 + 1), ((x0 + x1) / 2 + 5, y0), ((x0 + x1) / 2 + 3, y0 - 1)], fill=INK, sw=0.1)
                else:                                # across the board: guide left or right, the stop above
                    d.line(x0 + off, y0, x0 + off, sy, stroke=SHOE, sw=0.3, dash="1.5 1")
                    d.line(x1, y1, sx, sy, stroke=SHOE, sw=0.2, dash="0.5 0.6")
                    d.poly([(x0 - 1, (y0 + y1) / 2 + 3), (x0, (y0 + y1) / 2 + 5), (x0 + 1, (y0 + y1) / 2 + 3)], fill=INK, sw=0.1)
    return d


TILE_W, TILE_OV = 280, 14                        # a tile's drawing on landscape A4 (281 x 194 printable with 8 mm margins), its overlap


def tiles():
    """The board's used area split into tiles: (column, row, x0, x1, y0, y1), lower-left first."""
    Y0, Y1 = -3, max(c[4] for c in cuts()) + 2         # the board's edge to just past the last strip's rip
    X0, X1 = -6, BOARD[0] + 6
    cols = math.ceil((X1 - X0 - TILE_OV) / (TILE_W - TILE_OV))
    out = []
    for i in range(cols):
        x0 = X0 + i * (TILE_W - TILE_OV)
        out.append((i, 0, x0, x0 + TILE_W, Y0, Y1))
    return out, cols, 1


def tile_svg(d, x0, x1, y0, y1, trim_left, trim_bottom, next_edge=None):
    """One tile of the board drawing at 1:1, with the trim line where it overlaps the sheet to its left, and the
    line where the next sheet's trimmed edge goes."""
    extra = []
    if next_edge is not None:
        extra.append(f'<line x1="{d.X(next_edge):.2f}" y1="{d.Y(y0):.2f}" x2="{d.X(next_edge):.2f}" y2="{d.Y(y1):.2f}" '
                     f'stroke="#000" stroke-width="0.5"/>')
        for yy in (y0 + 20, (y0 + y1) / 2, y1 - 30):
            extra.append(f'<text x="{d.X(next_edge) - 0.8:.2f}" y="{d.Y(yy):.2f}" font-size="2" text-anchor="end" '
                         f'font-family="DejaVu Sans, Arial, sans-serif" transform="rotate(-90 {d.X(next_edge) - 0.8:.2f} {d.Y(yy):.2f})">'
                         "next sheet's trimmed edge on this line</text>")
    for cond, (ax, ay, bx, by) in ((trim_left, (x0 + TILE_OV / 2, y0, x0 + TILE_OV / 2, y1)),
                                   (trim_bottom, (x0, y0 + TILE_OV / 2, x1, y0 + TILE_OV / 2))):
        if cond:
            extra.append(f'<line x1="{d.X(ax):.2f}" y1="{d.Y(ay):.2f}" x2="{d.X(bx):.2f}" y2="{d.Y(by):.2f}" '
                         f'stroke="#000" stroke-width="0.3" stroke-dasharray="3 1 0.5 1"/>')
    vx, vy = d.X(x0), d.Y(y1)
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{x1 - x0:.2f}mm" height="{y1 - y0:.2f}mm" style="overflow:hidden" '
            f'viewBox="{vx:.2f} {vy:.2f} {x1 - x0:.2f} {y1 - y0:.2f}">' + "".join(d.items) + "".join(extra) +
            f'<rect x="{vx:.2f}" y="{vy:.2f}" width="{x1 - x0:.2f}" height="{y1 - y0:.2f}" fill="none" stroke="#999" stroke-width="0.2"/></svg>')


def series1():
    d = board_draw()
    ts, cols, rows = tiles()
    pages = []
    # the overview: the plan at 1:5 and the order of work
    title, sub, views, notes = plan()
    notes = [
        f"Board {BOARD[0]} x {BOARD[1]}, grain along the {BOARD[0]}. Zero at the bottom-left corner: the lower long edge must be a straight factory edge, "
        f"the left end square. The {len(ts)} landscape sheets after this one tile the used part of the board at 1:1, side by side, each from the board's "
        "lower edge to just past the second strip. Trim each sheet's paper along the board's lower edge line. Glue them from the left: sheet 1 with "
        "its y 0 line on the board's lower edge and its x 0 line on the left end; each later sheet trimmed along the dash-dot line at its left and "
        "that edge laid exactly on the solid line printed on the sheet before, its y 0 line on the board's edge: the blue lines (every 50 mm, the "
        "crosses labelled x/y) then run on across the joint. Check the 100 mm bar on this page before gluing (all pages print at the same scale). "
        "Each part's label says which face is up and where its bottom or front edge is: pencil that on the wood's edge too, before cutting.",
        "Order of work, all before the first saw cut: (1) every hole drawn on the parts, from this face (solid: through; dashed: blind, the depth "
        f"in its label, depth stops or tape); on the chin in its numbered order; (2) the face's window: the 4 corner holes {P['window_corner_d']}, then the "
        "4 straight cuts in the arrows' direction (see below); (3) the face's pocket round the window, with the chisel. The chin's pot pocket: "
        f"the 20 hole saw on the shaft {P['pot_pocket_depth']} deep (a hole saw takes no depth stop: mark the depth on the saw with tape), the plug out, then the notch for its pin tab chiselled (dotted grey: one Forstner "
        f"{P['pot_alt_forstner_d']} does the same, if you have one). Then the cuts in their "
        "numbers' order: the strips' rips first, then piece by piece from the left: the crosscut, then any rip inside it.",
        f"The jigsaw's shoe: orange dashed line = where the shoe's SIDE edge runs ({SHOE_SIDE} mm from the blade) for each cut, so the line under the "
        f"shoe needs no watching: clamp a straight batten on it as a fence, or follow it by eye. The window's 4 cuts end inside the wood: the solid "
        f"orange bar beyond each is where the shoe's FRONT is when the blade reaches the far corner hole ({SHOE_FRONT} mm, your measure 35 to 37: "
        f"stop as the front reaches the bar's near side). The corner holes are {P['window_corner_d']} mm: big enough for a standard "
        "blade (about 7 mm deep): put it in, teeth towards the cut, and start along the line. "
        "Saw down the middle of each red band: a jigsaw's kerf is narrower than the 3 mm band, so the parts come out up to 1 mm oversize, never "
        "undersize. Cuts 3, 6 and 8 trim only a few mm off: keep the blade on the part's side of the band, the sliver falls away.",
        "Not done here (series 2, on the cut parts): the two sides stacked (their slope and holes), the chin's front holes, the bevels of the face "
        "and the top, the inserts in the bottom edges, the dowel holes in the sides' inside faces and the bar's ends, the countersinks from below "
        "in the base and the ear feet.",
    ]
    pages.append(page(f"SERIES 1, overview: the board {BOARD[0]} x {BOARD[1]}", sub, views, notes))
    for n, (i, j, x0, x1, y0, y1) in enumerate(ts, 1):
        cap = (f"Sheet {n} of {len(ts)} (x {x0:.0f} to {x1:.0f}). Trim the paper on the y 0 line"
               + (f" and on the dash-dot line; lay this edge on the solid line of sheet {n - 1}, the y 0 lines in one."
                  if i else "; glue first: y 0 on the board's lower factory edge, x 0 on its left end."))
        nxt = ts[n][2] + TILE_OV / 2 if n < len(ts) else None
        pages.append(f"<section class='land1'><p class='cap'>{html.escape(cap)}</p>{tile_svg(d, x0, x1, y0, y1, i > 0, False, nxt)}</section>")
    return pages


def side_stack():
    """Series 2: the two sides stacked, inside faces together, the LEFT side on top with its outside face up; the
    back panel clamped flat across their back edges as a fence, its bottom edge flush with theirs."""
    m = lambda y: g.D - y                              # the left side seen from outside: the front on the right
    d = Draw(g.D, g.H)
    for yy, lab in SIDE_DATUM_Y:
        d.datum(x=m(yy), label=lab)
    for zz, lab in SIDE_DATUM_Z:
        d.datum(y=zz, label=lab)
    d.rect(0, 0, g.D, g.H, sw=0.25, stroke=DIM)
    d.poly([(m(y), z) for y, z in g.side_profile()], sw=0.45)
    # the slope: from the front edge at chin_h to the top edge at the run; the shoe on the part
    (ya, za), (yb, zb) = (0, P["chin_h"]), (g.run, g.H)
    xa_, xb_ = m(ya), m(yb)
    dx, dz = xb_ - xa_, zb - za
    Ln = math.hypot(dx, dz)
    nx, nz = -dz / Ln, dx / Ln                          # normal; pick the side towards the part (the back, x smaller)
    if nx > 0:
        nx, nz = -nx, -nz
    d.line(xa_ + nx * SHOE_SIDE, za + nz * SHOE_SIDE, xb_ + nx * SHOE_SIDE, zb + nz * SHOE_SIDE, stroke=SHOE, sw=0.35, dash="2 1")
    d.text((xa_ + xb_) / 2 + nx * SHOE_SIDE - 2, (za + zb) / 2 + nz * SHOE_SIDE, "shoe edge", anchor="end", size=1.8, color=SHOE)
    d.text((xa_ + xb_) / 2 + 2, (za + zb) / 2, "SLOPE: cut through both", size=2.0, color="#c0392b", weight="bold", rotate=-63)
    for y, z in g.side_screws():
        d.hole(m(y), z, P["side_screw_d"], ring=P["side_screw_d"] * 2)
    for by, bz in g.bar_dowels():
        d.far_hole(m(by), bz, P["dowel_d"])
    d.rect(m(g.bar_y1), g.bar_z0, m(g.bar_y0), g.bar_z1, dash=FAR, sw=0.2, stroke=DIM)
    d.text(m(g.bar_y1), g.bar_z1 + 1.5, "bar's dowels: from inside, next sheet", size=1.8, color=DIM)
    d.text(g.D - 3, g.H / 2, "FRONT", anchor="middle", color=DIM, rotate=-90)
    d.text(-1.5, g.H / 2, "BACK: the back panel clamped across here", anchor="middle", color=DIM, rotate=-90)
    y_ins = [y for x, y in g.base_screws() if x < -g.xi][0]
    st = Draw(g.D, 2 * P["side_t"], pad=6.5)
    st.rect(0, 0, g.D, 2 * P["side_t"], sw=0.35)
    st.line(0, P["side_t"], g.D, P["side_t"], sw=0.2, dash="1 1")
    for yy, lab in SIDE_DATUM_Y:
        st.datum(x=m(yy), label=lab)
    for k in range(2):
        st.hole(m(y_ins), P["side_t"] * (k + 0.5), P["insert_d"], dash=THIS)
    st.text(g.D / 2, 2 * P["side_t"] + 1.5, f"2 x {P['insert_d']} mm, {P['insert_hole_depth']} deep, one in each side, for the M4 inserts", anchor="middle", size=2.0)
    st.text(g.D - 1, -2.5, "FRONT at the right", anchor="end", size=2.0, color=DIM)
    notes = [
        "Stack the two side blanks inside face to inside face, the LEFT side on top with its outside face up and this sheet glued on it, all edges "
        "flush. Lay the back panel's inside face flat against the stack's back edges, its bottom edge flush with theirs, and clamp across: it holds "
        "the two sides square to each other. Clamp the stack to the table.",
        f"Drill the {len(g.side_screws())} holes ({P['side_screw_d']} mm) straight through both. Cut the slope through both "
        f"(a blade longer than {2 * P['side_t']} mm plus the stroke), the shoe's side edge on the orange line. Then unstack: countersink each side's holes "
        f"from its OUTSIDE ({P['side_screw_d'] * 2} for the 4 x 30 heads): the top one as it lies, the lower one after turning it over. The bar's dowel "
        "holes are blind, from each side's inside: the next sheet.",
        "The bottom edges, side by side in the stack: the edge strip beside shows both insert holes; drill them after unstacking, each on its own, "
        "with the 6 mm depth stop.",
    ]
    return ("SERIES 2: the SIDES, stacked", f"{P['side_t']} mm each, {g.D} x {g.H}; the left side on top",
            [[(f"LEFT side's OUTSIDE face (the right side is under it); the blanks {g.D} x {g.H}", d), ("The stack's BOTTOM edges: left side above, right side below", st)]], notes)


def chin2():
    w, h = g.inner_w, P["chin_h"]
    kx, kz, sx, sz = P["knob_x"], P["knob_z"], P["switch_x"], P["switch_z"]
    d = Draw(w, h)
    cx = lambda x: x + w / 2
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for zz, lab in ((10, "C"), (30, "D")):
        d.datum(y=zz, label=lab)
    d.hole(cx(kx), kz, P["knob_hole"], f"{P['knob_hole']} at the pilot hole")
    d.hole(cx(sx), sz, P["switch_hole"], None)
    d.text(cx(sx), sz - P["switch_hole"] / 2 - 2.5, f"hole saw 20 at its pilot, file to {P['switch_hole']}", anchor="middle")
    ins = [x + w / 2 for x, y in g.base_screws() if abs(x) < g.xi and y < P["chin_t"]]
    notes = [f"The pockets were cut from inside in the board. From the front now: the {P['knob_hole']} hole for the pot's bushing, centred on the "
             f"pilot hole that came through (the hole saw's, or the 2 mm one); the 20 hole saw, its pilot in the hole the inside cut left, through the {P['chin_t'] - P['switch_cbore_depth']} mm floor, "
             f"then file to {P['switch_hole']}. Clamp the chin on a backing board."]
    return ("SERIES 2: the CHIN", f"{P['chin_t']} mm, {w} x {h}",
            [[("FRONT face", d), ("BOTTOM EDGE, the front face towards you", edge_strip(w, P["chin_t"], ins, "front face on this side", datums=PANEL_DATUM_X))]], notes)


def face2():
    w, L = g.inner_w, g.face_board_back
    win = g.window()
    d = Draw(w, L)
    X = lambda x: x + w / 2                            # the front face: the box's left on the left
    d.rect(0, 0, w, L)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for uu, lab in ((20, "C"), (60, "D")):
        d.datum(y=uu, label=lab)
    d.rect(X(win["x0"]), win["u0"], X(win["x1"]), win["u1"], sw=0.35)
    d.text(w / 2, (win["u0"] + win["u1"]) / 2, "the window (already cut): lay the sheet's window on it", anchor="middle", size=2.0)
    ft = g.face_board_front
    d.line(0, ft, w, ft, stroke="#c0392b", sw=0.4)
    d.text(w / 2, ft + 1.2, f"TOP bevel: cut on this line, the blade tilted {r1(P['face_angle'])} deg so it leaves the inside face at the blank's end", anchor="middle", size=2.0, color="#c0392b")
    d.line(0, ft - SHOE_SIDE, w, ft - SHOE_SIDE, stroke=SHOE, sw=0.35, dash="2 1")
    d.text(1, ft - SHOE_SIDE + 1.0, "shoe edge (about: the shoe is tilted)", size=1.8, color=SHOE)
    d.text(w / 2, -3.5, "FOOT: its bevel is cut from the inside face, on the line the series 1 sheet left there", anchor="middle", size=2.0, color=DIM)
    title, sub, views = face_edges()
    return ("SERIES 2: the FACE", f"{P['face_t']} mm, blank {w} x {r1(L)}",
            [[("FRONT face, foot at the bottom", d)] + views[0]],
            [f"Both bevels with the jigsaw's shoe tilted to {r1(P['face_angle'])} deg, the same setting for the top's front edge. The foot: from the inside "
             f"face, on its bevel line (series 1), the blade leaning so it comes out at the blank's end on the front. The top: from the front, on the red "
             f"line, the blade leaning so it comes out at the blank's end on the inside. The two edge views beside show both, to check the angle against."])


def small_edges():
    """The bar's ends (its dowel holes) and the ear plates' bottom edges (inserts)."""
    strip = bar_end_strip()
    ear = edge_strip(P["ear_w"], P["ear_t"], [P["ear_w"] / 2 + sx * P["ear_plate_screw_dx"] for sx in (-1, 1)])
    notes = ["The base and the ear feet: their countersinks (9.5, from below) at the through holes drilled in the board; nothing to glue."]
    return ("SERIES 2: the BAR's ends, the EAR plates' bottom edges", f"{P['bar_t']} mm",
            [[("BAR: each END alike (dowels)", strip), ("EAR PLATE: bottom edge (x2)", ear)]], notes)


def bar_end_strip():
    """One end of the bar, front edge at the left: its 2 dowel holes in the end grain."""
    dd, t = P["bar_d"], P["bar_t"]
    d = Draw(dd, t, pad=6.5)
    d.rect(0, 0, dd, t, sw=0.35)
    for y, z in g.bar_dowels():
        d.hole(y - g.bar_y0, z - g.bar_z0, P["dowel_d"], dash=THIS)
    d.text(dd / 2, t + 1.5, f"2 x {P['dowel_d']}, {P['dowel_bar_depth']} deep", anchor="middle", size=2.0)
    d.text(dd / 2, -2.5, "front at left", anchor="middle", size=2.0, color=DIM)
    return d


def side_insides():
    """Series 2: each side's inside face, after unstacking, with the bar's 2 blind dowel holes. The side's own
    screw holes, already drilled, show on the sheet: lay its circles on them to place it."""
    views = []
    for left in (True, False):
        # the left side's inside is seen from +x: its front on the LEFT; the right side's from -x: front on the RIGHT
        m = (lambda y: y) if left else (lambda y: g.D - y)
        d = Draw(g.D, g.H)
        d.poly([(m(y), z) for y, z in g.side_profile()], sw=0.45)
        for y, z in g.side_screws():
            d.hole(m(y), z, P["side_screw_d"])
        bx0, bx1 = sorted((m(g.bar_y0), m(g.bar_y1)))
        d.rect(bx0, g.bar_z0, bx1, g.bar_z1, dash="1.5 1", sw=0.2, stroke=DIM)
        d.text((bx0 + bx1) / 2, g.bar_z1 + 1.5, "the bar", anchor="middle", size=2.0, color=DIM)
        for by, bz in g.bar_dowels():
            d.hole(m(by), bz, P["dowel_d"], dash=THIS)
        d.text((bx0 + bx1) / 2, g.bar_z0 - 3.5, f"2 x {P['dowel_d']}, {P['dowel_side_depth']} deep", anchor="middle", size=2.0)
        d.text(m(0) + (-2 if m(0) else 2), g.H / 2 + 20, "FRONT", anchor="middle", color=DIM, rotate=-90)
        d.text(m(g.D) + (-2 if m(g.D) else 2), g.H / 2, "BACK", anchor="middle", color=DIM, rotate=-90)
        views.append((f"{'LEFT' if left else 'RIGHT'} side, INSIDE face", d))
    notes = [f"After unstacking: glue each sheet on its side's INSIDE face, its circles over the {len(g.side_screws())} screw holes already drilled. "
             f"Drill the bar's 2 dowel holes, {P['dowel_d']} mm, {P['dowel_side_depth']} deep (the 6 mm depth stop: {P['side_t'] - P['dowel_side_depth']} mm "
             f"of wood stays), square to the face. The bar's ends: {P['dowel_bar_depth']} deep (series 2, the last sheet). The 4 dowels "
             f"{P['dowel_d']} x {P['dowel_len']} go in dry: the bar is held between the sides, not glued."]
    return ("SERIES 2: the SIDES' INSIDE faces, the bar's dowel holes", f"{P['side_t']} mm, {g.D} x {g.H}", [views], notes)


def series2():
    t_title, t_sub, t_views = top()
    c_title, c_sub, c_views, c_notes = chin2()
    e_title, e_sub, e_views, e_notes = small_edges()
    mixed = [[("CHIN: " + cap, v) for cap, v in c_views[0]], [("TOP: " + t_views[0][0], t_views[0][1])] + e_views[0]]
    return [page(*side_stack(), land=True), page(*side_insides(), land=True), page(*face2(), land=True),
            page("SERIES 2: the CHIN, the TOP, the BAR's ends, the EAR plates' edges", f"{c_sub}; top {t_sub}", mixed, c_notes + e_notes, land=True)]


CSS2 = CSS + """
 @page land { size: A4 landscape; margin: 10mm; }
 section.land { page: land; }
 @page land1 { size: A4 landscape; margin: 8mm; }
 section.land1 { page: land1; }
 section.land1 p.cap { font-size: 7pt; margin: 0 0 0.5mm; line-height: 1; }
 p.cap { font-size: 7.5pt; margin: 0 0 1mm; }
 svg { overflow: hidden; }
"""


def write(name, title, pages, chrome):
    doc = (f'<!doctype html><html><head><meta charset="utf-8"><title>{html.escape(title)}</title>'
           f"<style>{CSS2}</style></head><body>" + "".join(pages) + "</body></html>")
    path = os.path.join(OUT, name + ".html")
    with open(path, "w") as f:
        f.write(doc)
    print(f"wrote {path}")
    if chrome:
        pdf = os.path.join(OUT, name + ".pdf")
        subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", f"--print-to-pdf={pdf}",
                        "file://" + os.path.abspath(path)], check=True, capture_output=True)
        import re
        n_pages = len(re.findall(rb"/Type\s*/Page[^s]", open(pdf, "rb").read()))
        assert n_pages == len(pages), f"{name}: {len(pages)} sections printed on {n_pages} pages: something overflows a page"
        print(f"wrote {pdf} ({n_pages} pages)")


def main():
    os.makedirs(OUT, exist_ok=True)
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    write("templates_1_board", "Pytanyano enclosure: series 1, on the board", series1(), chrome)
    write("templates_2_parts", "Pytanyano enclosure: series 2, on the parts", series2(), chrome)
    for old in ("cutting_templates.html", "cutting_templates.pdf", "face_edges.html", "face_edges.pdf"):
        p_ = os.path.join(OUT, old)
        if os.path.exists(p_):
            os.remove(p_)
    if not chrome:
        print("no Chrome: the PDFs not written")


if __name__ == "__main__":
    main()
