"""The face as two glued layers instead of one board with a chiselled pocket: a FRONT layer with the glass's
window and a BACK layer with the display board's opening. Each is cut while the layer is still oversize (the
jigsaw marks lie beyond the blank), the two are glued on two registration pins, and the blank is cut out of
the glued pair; its bevels then follow series 2. Writes out/face_layers.html and .pdf (2 landscape A4 pages).

    python3 face_layers.py
"""
import os
import shutil
import sys

sys.argv = sys.argv[:1]
import glue_templates as gt

g, P = gt.g, gt.P
Draw, THIS, FAR, DIM, SHOE, INK = gt.Draw, gt.THIS, gt.FAR, gt.DIM, gt.SHOE, gt.INK
SF, SS = gt.SHOE_FRONT, gt.SHOE_SIDE
r1 = gt.r1

M = 30                                   # the margin left and right of the blank: the stop marks and the pins lie in it
MB, MT = 15, 24                          # below and above it
W, L = g.inner_w, g.face_board_back      # the blank, cut out of the glued pair
T_FRONT = P["face_t"] - P["face_pocket_depth"]
T_BACK = P["face_pocket_depth"]
PIN_X, PIN_U, PIN_D = W / 2 + 14, L / 2, 3


def opening_cuts(d, X, x0, x1, u0, u1, hole_d, centred):
    """The 4 straight cuts of a rectangular opening from corner hole to corner hole, with the shoe's side line
    inside the opening and one stop bar per direction where the shoe's front is when the blade meets the far
    hole. X maps the box's x to the drawing (mirrored for an inside view); u is the drawing's y (+M)."""
    rc = hole_d / 2
    inset = 0 if centred else rc                       # hole centres on the corners, or inside them
    cs = [(x, u) for x in (x0 + inset, x1 - inset) for u in (u0 + inset, u1 - inset)]
    for x, u in cs:
        d.hole(X(x), u + MB, hole_d)
    xs = sorted((X(x0), X(x1)))
    # along: left to right on the drawing, the bottom and top edges; across: upwards, the left and right edges
    # the blade meets the far hole where the cut line touches it: the hole's centre line, rc before the corner either way
    stops_x = xs[1] - rc + SF
    for u, side in ((u0, 1), (u1, -1)):
        d.line(xs[0], u + MB + side * SS, stops_x, u + MB + side * SS, stroke=SHOE, sw=0.3, dash="1.5 1")
        d.line(xs[1] - rc, u + MB, stops_x, u + MB, stroke=SHOE, sw=0.2, dash="0.5 0.6")
        xm = (xs[0] + xs[1]) / 2
        d.poly([(xm + 1, u + MB + 1), (xm + 3, u + MB), (xm + 1, u + MB - 1)], fill=INK, sw=0.1)
    d.line(stops_x, u0 + MB - 26, stops_x, u1 + MB + 26, stroke=SHOE, sw=0.5)
    d.text(stops_x + 0.8, u1 + MB + 22, "shoe front: stop", size=1.7, color=SHOE)
    d.text(stops_x + 0.8, u1 + MB + 19.6, "(the cuts along)", size=1.7, color=SHOE)
    stops_u = u1 - rc + SF
    for xv, side in ((xs[0], 1), (xs[1], -1)):
        d.line(xv + side * SS, u0 + MB, xv + side * SS, stops_u + MB, stroke=SHOE, sw=0.3, dash="1.5 1")
        d.line(xv, u1 + MB - rc, xv, stops_u + MB, stroke=SHOE, sw=0.2, dash="0.5 0.6")
        um = (u0 + u1) / 2 + MB
        d.poly([(xv - 1, um + 1), (xv, um + 3), (xv + 1, um + 1)], fill=INK, sw=0.1)
    d.line(xs[0] - 26, stops_u + MB, xs[1] + 26, stops_u + MB, stroke=SHOE, sw=0.5)
    d.text(xs[0] - 26, stops_u + MB + 1.0, "shoe front: stop (the cuts across)", size=1.7, color=SHOE)


def layer(front):
    d = Draw(W + 2 * M, L + MB + MT)
    # the front layer seen from the front (the box's left on the left); the back layer from inside (mirrored)
    X = (lambda x: x + W / 2 + M) if front else (lambda x: W / 2 - x + M)
    d.rect(M, MB, M + W, MB + L, sw=0.45)
    d.text(M + W / 2, MB + L + 1.2, f"the blank {W} x {r1(L)}: cut out of the glued pair, along this line", anchor="middle", size=2.0)
    d.text(M + W / 2, MB - 3.2, "FOOT", anchor="middle", size=2.2, color=DIM)
    for sx in (-1, 1):
        d.hole(X(sx * PIN_X), PIN_U + MB, PIN_D, "pin" if sx > 0 else None)
    w = g.window()
    fx0, fx1, fu0, fu1 = g.face_pocket()
    if front:
        d.rect(X(w["x0"]), w["u0"] + MB, X(w["x1"]), w["u1"] + MB, sw=0.45)
        d.text(X(0), (w["u0"] + w["u1"]) / 2 + MB + 1, f"window {P['window_w']} x {P['window_h']}, through", anchor="middle", size=2.2)
        opening_cuts(d, X, w["x0"], w["x1"], w["u0"], w["u1"], P["window_corner_d"], centred=False)
        d.rect(X(fx0), fu0 + MB, X(fx1), fu1 + MB, dash=FAR, sw=0.25, stroke=DIM)
        for x, u in g.display_screws():
            d.far_hole(X(x), u + MB, P["display_screw_pilot"])
        d.text(X(0), fu0 + MB - 3.2, "dotted: the back layer's opening, the display's 4 pilots", anchor="middle", size=1.8, color=DIM)
        d.text(M - 3, MB + L / 2, "box's LEFT", anchor="middle", size=2.0, color=DIM, rotate=-90)
    else:
        d.rect(X(fx1), fu0 + MB, X(fx0), fu1 + MB, sw=0.45)
        d.text(X((fx0 + fx1) / 2), (fu0 + fu1) / 2 + MB + 1, f"display board's opening {r1(fx1 - fx0)} x {r1(fu1 - fu0)}, through", anchor="middle", size=2.2)
        opening_cuts(d, X, fx0, fx1, fu0, fu1, P["window_corner_d"], centred=True)
        d.rect(X(w["x1"]), w["u0"] + MB, X(w["x0"]), w["u1"] + MB, dash=FAR, sw=0.25, stroke=DIM)
        d.text(X(fx1) + 6, (fu0 + fu1) / 2 + MB - 6, "header end", size=1.8, color=DIM)
        d.text(X(fx0) - 6, (fu0 + fu1) / 2 + MB - 6, "SD end", size=1.8, color=DIM, anchor="end")
        d.text(M - 3, MB + L / 2, "box's RIGHT", anchor="middle", size=2.0, color=DIM, rotate=-90)
    return d


def main():
    front_notes = [
        f"FRONT layer, {T_FRONT} mm, this sheet on its FRONT face. Cut the window while the layer is still at least {M} mm oversize all round, "
        f"so the jigsaw marks lie on wood: the {P['window_corner_d']} mm holes in the corners, then the 4 cuts in the arrows' direction, the shoe's "
        "side on the orange dashed line, stopping as its front reaches the orange bar. Drill the 2 pin holes "
        f"({PIN_D} mm) through. The display's 4 pilots come later, marked through its own corner holes once it lies in the glued pocket.",
    ]
    back_notes = [
        f"BACK layer, {T_BACK} mm, this sheet on its BACK face (the box's inside), so the box's right is on the left. The display board's opening: "
        f"its 4 holes ({P['window_corner_d']}) CENTRED on the corners, so the board's square corners sit in full corners (the overcut is hidden "
        "between the layers); then the 4 cuts as on the front layer; the 2 pin holes through.",
        f"Glue: the layers' grain the same way, 2 pins ({PIN_D} mm drill bits or nails) through both pairs of pin holes, clamp, wood glue thin "
        f"and kept 3 mm back from the openings. When dry, cut the blank out along its line ({W} x {r1(L)}), then the bevels (series 2, the face). "
        f"The layers' thicknesses are the model's: {T_FRONT} + {T_BACK} = {P['face_t']}; with other thicknesses, the window's floor is the front one.",
    ]
    pages = [gt.page("FACE, FRONT layer: the glass's window", f"{T_FRONT} mm; 1:1", [[("FRONT face, foot at the bottom", layer(True))]], front_notes, land=True),
             gt.page("FACE, BACK layer: the display board's opening", f"{T_BACK} mm; 1:1", [[("BACK face (the box's inside), foot at the bottom", layer(False))]], back_notes, land=True)]
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    gt.write("face_layers", "Pytanyano enclosure: the face in two layers", pages, chrome)


if __name__ == "__main__":
    main()
