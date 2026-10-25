"""Glue-on templates: every board at 1:1 on A4 pages, to print at 100 %, cut out and glue on the wood.

Each page shows one board on the face where its work is done (holes drilled from that face,
pockets and dados cut in it), with the far face's features dotted for reference, and a strip
for the bottom edge where it takes inserts. Solid line = cut line or through hole; dashed =
cut or drilled from this face, with its depth; dotted grey = on the other face. Writes
out/cutting_templates.html and, with Chrome installed, out/cutting_templates.pdf.
"""
import html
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
    d = Draw(L, t)
    d.rect(0, 0, L, t, sw=0.35)
    for x, lab in datums:
        d.datum(x=x, label=lab)
    for x in holes:
        d.hole(x, t / 2, P["insert_d"], dash=THIS)
    d.text(L / 2, t + 1.5, f"{len(holes)} x {P['insert_d']} mm, {P['insert_hole_depth']} deep, for the M4 inserts", anchor="middle", size=2.0)
    if front_label:
        d.text(L / 2, -3.5, front_label, anchor="middle", size=2.0, color=DIM)
    return d


# ---------------------------------------------------------------- the boards
SIDE_DATUM_Y = ((20, "A"), (60, "B"))      # from the front edge
SIDE_DATUM_Z = ((30, "C"), (90, "D"))      # up from the bottom edge
PANEL_DATUM_X = ((15, "A"), (75, "B"))     # across the 90 mm panels, from the box's LEFT


def side(left):
    """Both faces of a side. Outside: the screws (drilled and countersunk from outside). Inside: the
    cleat pilots and, on the left, the notch; the slot is through."""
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
        if left:
            ey0, ed = P["esp_y0"], P["esp_d"]
            (y0, y1), z0 = g.usb_slot(), P["usb_slot_z0"]
            d.rect(m(y1), z0, m(y0), z0 + P["usb_slot_h"], sw=0.35)
            d.text((m(y0) + m(y1)) / 2, -3.5, "slot, through", anchor="middle", size=2.0)
            nx0, nx1 = sorted((m(ey0 + ed + 1), m(ey0 - 1)))
            if inside:
                d.rect(nx0, 0, nx1, P["esp_h"] + 1, dash=THIS, sw=0.3)
                d.text((nx0 + nx1) / 2, 34, f"notch {r1(ed + 2)} x {r1(P['esp_h'] + 1)}, {P['esp_pocket_depth']} deep", anchor="middle", size=2.0)
            else:
                d.rect(nx0, 0, nx1, P["esp_h"] + 1, dash=FAR, sw=0.25, stroke=DIM)
        az0 = P["amp_board_z"] - P["amp_wire_gap"]
        cy1 = g.D - P["back_t"]
        cx0, cx1 = sorted((m(cy1), m(cy1 - P["cleat_d"])))
        if inside:
            d.rect(cx0, az0 - P["cleat_h"], cx1, az0, dash=THIS, sw=0.25)
            d.text((cx0 + cx1) / 2, az0 + 1.5, f"cleat: 2 pilots {P['cleat_screw_pilot']} mm, {P['cleat_screw_pilot_depth']} deep", anchor="middle", size=2.0)
            for y, z in g.cleat_screws():
                d.hole(m(y), z, P["cleat_screw_pilot"], dash=THIS)
        else:
            d.rect(cx0, az0 - P["cleat_h"], cx1, az0, dash=FAR, sw=0.25, stroke=DIM)
            for y, z in g.cleat_screws():
                d.far_hole(m(y), z, P["cleat_screw_pilot"])
        for x, y in g.base_screws():
            if (x < -g.xi) == left and abs(x) > g.xi:
                d.line(m(y), 0, m(y), 3, sw=0.25)
                d.text(m(y), -3.5, "insert", anchor="middle", size=2.0, color=DIM)
        d.text(m(0) + (-4 if m(0) else 4), g.H / 2, "FRONT", anchor="middle", color=DIM, rotate=-90)
        d.text(g.D - m(0) + (4 if m(0) else -4), g.H / 2, "BACK", anchor="middle", color=DIM, rotate=-90)
        cap = (f"INSIDE face: cleat {P['cleat_d']} x {P['cleat_h']} (its 2 pilots), {'the notch, ' if left else ''}the slot through"
               if inside else
               f"OUTSIDE face: {len(g.side_screws())} holes {P['side_screw_d']} mm through, countersunk {P['side_screw_d'] * 2} for the 4 x 30 heads")
        views.append((cap, d))
    y_ins = [y for x, y in g.base_screws() if (x < -g.xi) == left and abs(x) > g.xi][0]
    strip = edge_strip(g.D, P["side_t"], [y_ins], "FRONT at the left", datums=SIDE_DATUM_Y)
    return f"{name} SIDE", f"{P['side_t']} mm, {g.D} x {g.H}", [views, [("BOTTOM EDGE, front at the left", strip)]]


def chin():
    w, h = g.inner_w, P["chin_h"]
    kx, kz, sx, sz = P["knob_x"], P["knob_z"], P["switch_x"], P["switch_z"]
    pz = kz + P["pot_pcb_dz"]
    pw, ph = P["pot_pcb_pocket_w"], P["pot_pcb_pocket_h"]
    body_d = P["pot_pcb_pocket_depth"] + P["pot_body_h"]
    views = []
    # from the front: the two through holes
    d = Draw(w, h)
    cx = lambda x: x + w / 2
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=xl, label=lab)
    for zz, lab in ((10, "C"), (30, "D")):
        d.datum(y=zz, label=lab)
    d.hole(cx(kx), kz, P["knob_hole"], f"{P['knob_hole']}, shaft")
    d.hole(cx(sx), sz, P["switch_hole"], None)
    d.text(cx(sx), sz - P["switch_hole"] / 2 - 2.5, f"{P['switch_hole']}: hole saw 20, filed", anchor="middle")
    d.far_hole(cx(sx), sz, P["switch_cbore"])
    d.rect(cx(kx) - pw / 2, pz - ph / 2, cx(kx) + pw / 2, pz + ph / 2, dash=FAR, sw=0.25, stroke=DIM)
    views.append(("FRONT face: the 2 through holes (the shaft hole after the pocket behind it)", d))
    # from inside: the pockets and pilots
    d = Draw(w, h)
    ci = lambda x: w / 2 - x
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=w - xl, label=lab)
    for zz, lab in ((10, "C"), (30, "D")):
        d.datum(y=zz, label=lab)
    d.hole(ci(kx), kz, P["knob_hole"])
    d.hole(ci(kx), kz, 18, dash=THIS)
    d.rect(ci(kx) - pw / 2, pz - ph / 2, ci(kx) + pw / 2, pz + ph / 2, dash=THIS, sw=0.3)
    for s_ in (-1, 1):
        d.hole(ci(kx + s_ * P["pot_hole_dx"]), pz + P["pot_hole_dz"], P["pot_screw_pilot"], dash=THIS)
    d.text(w / 2, h + 1.5, f"pocket {pw} x {ph}, {P['pot_pcb_pocket_depth']} deep; in it the 18 flat bit {body_d} deep; 2 pilots {P['pot_screw_pilot']} mm",
           anchor="middle", size=2.0)
    d.hole(ci(sx), sz, P["switch_hole"])
    d.hole(ci(sx), sz, 20, dash=THIS)
    d.hole(ci(sx), sz, P["switch_cbore"], dash=THIS)
    d.text(ci(sx), sz - P["switch_cbore"] / 2 - 2.5, f"hole saw 20, {P['switch_cbore_depth']} deep, then chisel to {P['switch_cbore']}", anchor="middle", size=2.0)
    views.append(("INSIDE face: pockets (dashed), 2 pilots; the switch pocket first, then the holes from the front", d))
    ins = [x + w / 2 for x, y in g.base_screws() if abs(x) < g.xi and y < P["chin_t"]]
    views.append(("BOTTOM EDGE, seen with the front face towards you", edge_strip(w, P["chin_t"], ins, "front face on this side", datums=PANEL_DATUM_X)))
    return "CHIN", f"{P['chin_t']} mm, {w} x {h}", views


def face():
    w, L = g.inner_w, g.face_board_back
    win = g.window()
    mid = g.window_mid_u()
    ph2 = P["display_pcb_h"] / 2 + P["face_pocket_margin_u"]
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
    d.text(w / 2, (win["u0"] + win["u1"]) / 2, f"window {P['window_w']} x {P['window_h']}, through", anchor="middle")
    d.rect(0, mid - ph2, w, mid + ph2, dash=THIS, sw=0.3)
    d.text(1.5, mid + ph2 + 1.2, f"dado {r1(2 * ph2)} wide, {P['face_pocket_depth']} deep, right across this face", size=2.0)
    for x, u in g.display_screws():
        d.hole(X(x), u, P["display_screw_pilot"], dash=THIS)
    d.text(w / 2, (win["u0"] + win["u1"]) / 2 - 4, f"4 pilots {P['display_screw_pilot']} mm, {P['display_screw_pilot_depth']} deep, in the dado floor", anchor="middle", size=2.0)
    d.line(0, u_back_foot, w, u_back_foot, dash="2 1", sw=0.3)
    d.text(w / 2, u_back_foot - 3, f"bottom bevel exits here ({r1(u_back_foot)} up); below is cut away on this face", anchor="middle", size=2.0)
    d.line(0, u_trim, w, u_trim, dash="0.6 0.6", sw=0.25, stroke=DIM)
    d.text(w / 2, u_trim + 1.2, f"plane the foot tip back to here ({r1(u_trim)})", anchor="middle", size=2.0, color=DIM)
    d.text(w / 2, L + 1.5, f"top bevel enters at this edge and exits on the front face {r1(L - g.face_board_front)} lower", anchor="middle", size=2.0)
    d.text(-4, L / 2, "FOOT at the bottom", anchor="middle", color=DIM, rotate=-90)
    # the edge profile, 1:1: a parallelogram, foot tip planed
    a = P["face_angle"]
    t = P["face_t"]
    uc, nc = g.u_at(P["chin_t"], P["chin_h"]), g.n_at(P["chin_t"], P["chin_h"])
    pr = Draw(L, t + 8)
    pr.poly([(0, 0), (g.face_board_front, 0), (L, t), (u_trim, t), (uc, nc)])
    pr.text(g.face_board_front / 2, -3.5, "FRONT face (shorter)", anchor="middle", size=2.0, color=DIM)
    pr.text((u_trim + L) / 2, t + 2, "INSIDE face, the template side", anchor="middle", size=2.0, color=DIM)
    pr.text(L - 1, t / 2 + 0.8, f"{r1(a)} deg", anchor="end", size=2.0)
    pr.text(1, t / 2 + 0.8, f"foot: planed from {r1(uc)} to {r1(u_trim)}", size=1.8)
    return ("FACE", f"{P['face_t']} mm, blank {w} x {r1(L)} (front face {r1(g.face_board_front)} after the bevels)",
            [("INSIDE face of the square blank, foot end at the bottom", d), ("Edge profile, 1:1: the bevel runs the same way at both ends", pr)])


def top():
    w, h = g.inner_w, g.D - g.top_front_under
    bev = g.top_y0 - g.top_front_under
    d = Draw(w, h)
    d.rect(0, 0, w, h)
    for xl, lab in PANEL_DATUM_X:
        d.datum(x=w - xl, label=lab)
    for yy, lab in ((10, "C"), (40, "D")):
        d.datum(y=yy, label=lab)
    d.line(0, bev, w, bev, dash="2 1", sw=0.3)
    d.text(w / 2, bev + 1.5, f"front bevel exits on the top face here, {r1(bev)} from the front edge", anchor="middle", size=2.0)
    d.text(w / 2, -3.5, "FRONT edge", anchor="middle", color=DIM)
    return "TOP", f"{P['top_t']} mm, {w} x {r1(h)} underneath ({r1(g.D - g.top_y0)} on top), no holes", [("UNDERSIDE, front at the bottom (the box's left on the right)", d)]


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
    abz = P["amp_board_z"]
    az0 = abz - P["amp_wire_gap"]
    az1 = abz + 1.6 + P["amp_block_h"] + P["amp_screw_access"]
    wx0 = min(P["amp_block_x"]) - P["amp_block_w"] / 2 - P["amp_window_margin"]
    wx1 = max(P["amp_block_x"]) + P["amp_block_w"] / 2 + P["amp_window_margin"]
    d.rect(X(wx0), abz + 1, X(wx1), az1, sw=0.35)
    d.text(X((wx0 + wx1) / 2), (abz + 1 + az1) / 2, f"window {r1(wx1 - wx0)} x {r1(az1 - abz - 1)}", anchor="middle", size=2.0)
    d.rect(0, az0, w, az1, dash=THIS, sw=0.3)
    d.text(1.5, az1 + 1.5, f"dado {r1(az1 - az0)} wide, {P['amp_pocket_depth']} deep, right across", size=2.0)
    px1 = max(P["esp_board_x0"] + P["esp_board_w"], P["esp_x0"] + P["esp_w"]) + 1
    pd, ph = P["esp_back_pocket_depth"], P["esp_h"] + 1
    d.rect(0, 0, X(px1), ph, dash=THIS, sw=0.3)
    d.text(X(px1) / 2, ph + 1.5, f"pocket {r1(ph)} tall, {pd} deep, from the bottom edge", anchor="middle", size=2.0)
    d.text(-4, h / 2, "box's LEFT", anchor="middle", color=DIM, rotate=-90)
    return "BACK", f"{P['back_t']} mm, {w} x {h}", [("INSIDE face (the box's left on the left), bottom edge at the bottom", d)]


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
BOARD = (800, 600)                 # the board bought: along the grain x across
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
                labels.append((x * k + 0.6, yy * k + 0.8, f"{ncut}: {yy:.0f}", "start"))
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
    return (f'<svg class="bar" xmlns="http://www.w3.org/2000/svg" width="140mm" height="8mm" viewBox="0 0 140 8">'
            f'<line x1="2" y1="2" x2="102" y2="2" stroke="#000" stroke-width="0.4"/>{ticks}'
            f'<text x="105" y="4" font-size="2.6" font-family="DejaVu Sans, Arial, sans-serif">100 mm: check before cutting</text></svg>')


PRINT_W = 190                      # A4 less the 10 mm margins; wider content makes Chrome shrink EVERY page


def page(title, sub, views, notes=()):
    """views: (caption, drawing) pairs, or lists of them to be laid out side by side."""
    rows = views if isinstance(views[0], list) else [[v] for v in views]
    for row in rows:
        width = sum((float(v.split('width="')[1].split("mm")[0]) if isinstance(v, str) else v.w + 2 * v.pad) for cap, v in row) + 4 * (len(row) - 1)
        assert width <= PRINT_W, f"{title}: a row is {width:.0f} mm wide, over the {PRINT_W} printable"
    body = "".join("<div class='row'>" + "".join(f"<figure><figcaption>{html.escape(cap)}</figcaption>{v if isinstance(v, str) else v.svg()}</figure>"
                                                  for cap, v in row) + "</div>" for row in rows)
    return (f"<section><h2>{html.escape(title)} <span>{html.escape(sub)}</span></h2>"
            f"<p class='key'>1:1, print at 100 % (no fit-to-page). Solid: cut line or through hole. Dashed: from this face, depth given. "
            f"Dotted grey: on the other face, for reference. Crosses mark hole centres. Blue lines A, B (and C, D) are the same lines on every view and edge strip "
            f"of this board: carry them round the edges with a square to line the sheets up.</p>{bar()}{body}"
            + "".join(n if n.startswith("<table") else f"<p class='note'>{html.escape(n)}</p>" for n in notes) + "</section>")


def face_edges():
    """The face's two long edges at 1:1, foot down, each as seen looking at that edge with the big template
    beside it: the bevels, the planed foot tip, the display dado cut from the inside face, and the C/D guides.
    The window does not reach the edges: it is shown dotted for reference."""
    t, L = P["face_t"], g.face_board_back
    front = g.face_board_front
    u_trim = g.u_at(*g.foot_trim)
    uc, nc = g.u_at(P["chin_t"], P["chin_h"]), g.n_at(P["chin_t"], P["chin_h"])
    mid = g.window_mid_u()
    ph2 = P["display_pcb_h"] / 2 + P["face_pocket_margin_u"]
    dd = P["face_pocket_depth"]
    win = g.window()
    views = []
    for inside_right, cap in ((True, "edge on the LEFT of the big sheet: inside face on the right"),
                              (False, "edge on the RIGHT of the big sheet: inside face on the left")):
        X = (lambda n: n) if inside_right else (lambda n: t - n)          # n: 0 front face, t inside face
        d = Draw(t, L, pad=24)
        d.poly([(X(n), u) for u, n in ((0, 0), (front, 0), (L, t), (u_trim, t), (uc, nc))], sw=0.4)
        d.rect(X(t - dd), mid - ph2, X(t), mid + ph2, dash=THIS, sw=0.35)
        d.rect(X(0), win["u0"], X(t - dd), win["u1"], dash=FAR, sw=0.25, stroke=DIM)
        for uu, lab in ((20, "C"), (60, "D")):
            d.datum(y=uu, label=lab)
        side_in, side_out = (t + 1.5, "start"), (-1.5, "end")
        tx_in, an_in = side_in if inside_right else side_out
        tx_out, an_out = side_out if inside_right else side_in
        d.text(tx_in, L / 2, "INSIDE", anchor=an_in, size=2.2, weight="bold")
        d.text(tx_out, L / 2, "FRONT", anchor=an_out, size=2.2, weight="bold")
        d.text(tx_in, mid + ph2 - 2.6, f"dado {r1(mid + ph2)}", anchor=an_in, size=2.0)
        d.text(tx_in, mid - ph2 + 0.3, f"dado {r1(mid - ph2)}", anchor=an_in, size=2.0)
        # dimension lines across the thickness: the dado's depth and the floor left under it
        for n0, n1, lab, yy in ((t - dd, t, f"{dd} deep", mid + 6), (0, t - dd, f"floor {r1(t - dd)}", mid - 6)):
            xa, xb = sorted((X(n0), X(n1)))
            d.line(xa, yy, xb, yy, sw=0.25)
            for xx in (xa, xb):
                d.line(xx, yy - 1.2, xx, yy + 1.2, sw=0.25)
            d.text((xa + xb) / 2, yy + 1.2, lab, anchor="middle", size=2.0, weight="bold")
        # dimension lines along the length: each pointed end to the nearer end of the dado
        for n_tip, u0, u1 in ((t, mid + ph2, L), (0, 0, mid - ph2)):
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
        d.text(tx_in, u_trim, f"{r1(u_trim)} planed", anchor=an_in, size=1.8)
        d.text(tx_in, g.face_board_back - front - 2.5, f"{r1(L - front)} bevel", anchor=an_in, size=1.8, color=DIM)
        d.text(tx_out, front, f"{r1(front)} bevel", anchor=an_out, size=1.8, color=DIM)
        d.text(t / 2, -4, "FOOT", anchor="middle", size=2.2, color=DIM)
        d.text(t / 2, L + 2, "TOP", anchor="middle", size=2.2, color=DIM)
        views.append((cap, d))
    return ("FACE, both long edges", f"{t} mm thick, {r1(L)} long, foot down; heights from the foot end", [views])


def main():
    os.makedirs(OUT, exist_ok=True)
    pages = [page(*plan()), page(*side(True)), page(*side(False)), page(*chin()), page(*face()), page(*top()), page(*back()),
             *[page(*t) for t in base()], page(*ears())]
    doc = ('<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: cutting templates</title>'
           f"<style>{CSS}</style></head><body>" + "".join(pages) + "</body></html>")
    html_path = os.path.join(OUT, "cutting_templates.html")
    with open(html_path, "w") as f:
        f.write(doc)
    print(f"wrote {html_path}")
    edges = ('<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: face edges</title>'
             f"<style>{CSS}</style></head><body>" + page(*face_edges()) + "</body></html>")
    with open(os.path.join(OUT, "face_edges.html"), "w") as f:
        f.write(edges)
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    if not chrome:
        print("no Chrome: cutting_templates.pdf not written")
        return
    pdf = os.path.join(OUT, "cutting_templates.pdf")
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", f"--print-to-pdf={pdf}",
                    "file://" + os.path.abspath(html_path)], check=True, capture_output=True)
    print(f"wrote {pdf}")
    pdf2 = os.path.join(OUT, "face_edges.pdf")
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-pdf-header-footer", f"--print-to-pdf={pdf2}",
                    "file://" + os.path.abspath(os.path.join(OUT, "face_edges.html"))], check=True, capture_output=True)
    print(f"wrote {pdf2}")


if __name__ == "__main__":
    main()
