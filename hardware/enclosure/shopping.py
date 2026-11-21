"""The shopping checklist: the wood and every fastener, counted from the model, with the names
to ask for in the shop (Montenegrin) and 1:1 previews. Writes out/shopping.html and, with
Chrome installed, out/shopping.pdf; also shopping_rest (what was left after the first trip) and
shopping_next (the third trip: finishing, clamps, bits, heat shrink; Montenegrin only).

The fasteners are the unified set (one brass screw for the box, one machine screw and one
insert for everything that comes apart, one small screw for the electronics plus a longer
one of the same family for the cleats). The wood section sizes the board the shop must have:
every part with its grain along the board, a 3 mm saw kerf between parts.
"""
import html
import itertools
import math
import os
import random
import shutil
import subprocess

import geom

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
KERF = 3
NARROW_W, SQUARE_W = 200, 400                          # the two board shapes the list offers
SKETCH_SCALE = 7                                       # the cutting sketches, 1:7


# ---------------------------------------------------------------- the wood
def parts(g):
    """(name, Montenegrin, qty, across the grain, along the grain) of every 18 mm part."""
    P = g.p
    r = lambda v: round(v, 1)
    return [
        ("Base", "dno", 1, r(P["lip"] + g.D), P["base_w"]),
        ("Side", "bočna stranica", 2, g.H, g.D),
        ("Back", "zadnja stranica", 1, r(g.inner_w), r(g.H - P["top_t"])),
        ("Face", "prednja kosa stranica", 1, r(g.inner_w), round(g.face_board_back + 0.5)),
        ("Top", "gornja stranica", 1, r(g.inner_w), r(g.D - g.top_front_under)),
        ("Chin", "brada (donja prednja)", 1, r(g.inner_w), P["chin_h"]),
        ("Bar", "prečka (polica za pojačalo)", 1, P["bar_d"], r(g.inner_w)),
        ("Ear plate", "uho, ploča", 2, P["ear_w"], P["ear_plate_h"]),
        ("Ear foot", "uho, stopa", 2, P["ear_w"], P["ear_foot_d"]),
    ]


def expand(ps):
    return [(n, a, b) for n, _, q, a, b in ps for _ in range(q)]


def nest(items, W, tries=4000):
    """The shortest board of width W (across the grain) holding the items, each with its grain
    along the board. Two cutting patterns, each first-fit over many orderings:
    rip strips (bands along the length, parts end to end) and cross strips (bands across
    the length, parts side by side). Returns (length, [(name, x, y, w, h)]) or None."""
    n = len(items)

    def rip(order):
        strips = []                                   # [width, used length, [(name, along)]]
        for i in order:
            nm, a, b = items[i]
            for s in strips:
                if a <= s[0]:
                    s[1] += b + KERF
                    s[2].append((nm, a, b))
                    break
            else:
                if sum(s[0] + KERF for s in strips) + a > W:
                    return None
                strips.append([a, b + KERF, [(nm, a, b)]])
        L = max(s[1] for s in strips) - KERF
        rects, y = [], 0
        for w, _, ps in strips:
            x = 0
            for nm, a, b in ps:
                rects.append((nm, x, y, b, a))
                x += b + KERF
            y += w + KERF
        return L, rects

    def cross(order):
        strips = []                                   # [length, used width, [(name, across, along)]]
        for i in order:
            nm, a, b = items[i]
            for s in strips:
                if s[1] + a <= W and b <= s[0]:
                    s[1] += a + KERF
                    s[2].append((nm, a, b))
                    break
            else:
                strips.append([b, a + KERF, [(nm, a, b)]])
        L = sum(s[0] + KERF for s in strips) - KERF
        rects, x = [], 0
        for l, _, ps in strips:
            y = 0
            for nm, a, b in ps:
                rects.append((nm, x, y, b, a))
                y += a + KERF
            x += l + KERF
        return L, rects

    rnd = random.Random(1)
    orders = [tuple(sorted(range(n), key=lambda i: -items[i][1])),
              tuple(sorted(range(n), key=lambda i: -items[i][2]))]
    orders += [tuple(rnd.sample(range(n), n)) for _ in range(tries)]
    best = None
    for o in orders:
        for f in (rip, cross):
            r = f(o)
            if r and (best is None or r[0] < best[0]):
                best = r
    return best


def nest_svg(W, L, rects, scale=6.0):
    """A sketch of the board (W across, L along) with the parts, 1:scale."""
    sw, sh = L / scale, W / scale
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{sw:.1f}mm" height="{sh:.1f}mm" '
           f'viewBox="0 0 {L} {W}" class="nest">',
           f'<rect x="0" y="0" width="{L}" height="{W}" fill="#f6efe2" stroke="#000" stroke-width="{scale * 0.3}"/>']
    for nm, x, y, w, h in rects:
        out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="#fff" stroke="#000" stroke-width="{scale * 0.15}"/>')
        fs = min(h * 0.45, 16, (w - 4) / (0.62 * len(nm)))    # fit the label in the part
        out.append(f'<text x="{x + w / 2}" y="{y + h / 2}" font-size="{fs:.1f}" text-anchor="middle" '
                   f'dominant-baseline="middle">{html.escape(nm)}</text>')
    out.append("</svg>")
    return "".join(out)


# ---------------------------------------------------------------- the previews (1:1, mm)
def _svg(w, h, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}mm" height="{h}mm" viewBox="0 0 {w} {h}" '
            f'class="pv">{body}</svg>')


def _thread(x0, x1, y, d, pitch):
    """Thread as a zigzag between x0 and x1 around the axis y, outer diameter d."""
    pts, x, up = [], x0, True
    while x <= x1:
        pts.append(f"{x:.2f},{y - d / 2 if up else y + d / 2:.2f}")
        x += pitch / 2
        up = not up
    return f'<polyline points="{" ".join(pts)}" fill="none" stroke="#000" stroke-width="0.25"/>'


def screw_csk(d, L, pitch=None, machine=False):
    """A countersunk screw lying flat: the head's cone, the shank, the thread, a point."""
    hd, hh = 2 * d, d * 0.55                           # head diameter and height
    y, w = hd / 2 + 1, L + hh + 2
    body = [f'<polygon points="1,{y - hd / 2:.2f} 1,{y + hd / 2:.2f} {1 + hh:.2f},{y + d / 2:.2f} {1 + hh:.2f},{y - d / 2:.2f}" '
            f'fill="#fff" stroke="#000" stroke-width="0.3"/>']
    x0 = 1 + hh
    if machine:
        body.append(f'<rect x="{x0:.2f}" y="{y - d / 2:.2f}" width="{L - hh:.2f}" height="{d}" fill="#fff" stroke="#000" stroke-width="0.3"/>')
        body.append(_thread(x0 + 0.5, 1 + L - 0.5, y, d - 0.2, pitch or 0.7))
        body.append(f'<line x1="1" y1="{y:.2f}" x2="{1 + hh * 0.9:.2f}" y2="{y:.2f}" stroke="#000" stroke-width="0.6"/>')
    else:
        tip = 1 + L
        core = d * 0.6
        body.append(f'<polygon points="{x0:.2f},{y - core / 2:.2f} {tip - d:.2f},{y - core / 2:.2f} {tip:.2f},{y:.2f} '
                    f'{tip - d:.2f},{y + core / 2:.2f} {x0:.2f},{y + core / 2:.2f}" fill="#fff" stroke="#000" stroke-width="0.3"/>')
        body.append(_thread(x0 + 1, tip - d, y, d, pitch or d * 0.45))
        body.append(f'<line x1="1" y1="{y - hd / 4:.2f}" x2="{1 + hh * 0.8:.2f}" y2="{y + hd / 4:.2f}" stroke="#000" stroke-width="0.4"/>')
        body.append(f'<line x1="1" y1="{y + hd / 4:.2f}" x2="{1 + hh * 0.8:.2f}" y2="{y - hd / 4:.2f}" stroke="#000" stroke-width="0.4"/>')
    return _svg(w, hd + 2, "".join(body))


def screw_pan(d, L):
    """A pan head self-tapping screw lying flat."""
    hd, hh = 2 * d, d * 0.6
    y, w = hd / 2 + 1, L + hh + 2
    tip, core = 1 + hh + L, d * 0.6
    body = [f'<rect x="1" y="{y - hd / 2:.2f}" width="{hh:.2f}" height="{hd}" rx="{hh * 0.5:.2f}" fill="#fff" stroke="#000" stroke-width="0.3"/>',
            f'<polygon points="{1 + hh:.2f},{y - core / 2:.2f} {tip - d:.2f},{y - core / 2:.2f} {tip:.2f},{y:.2f} '
            f'{tip - d:.2f},{y + core / 2:.2f} {1 + hh:.2f},{y + core / 2:.2f}" fill="#fff" stroke="#000" stroke-width="0.3"/>',
            _thread(1 + hh + 0.5, tip - d, y, d, d * 0.4),
            f'<line x1="{1 + hh * 0.3:.2f}" y1="{y - hd / 4:.2f}" x2="{1 + hh * 0.3:.2f}" y2="{y + hd / 4:.2f}" stroke="#000" stroke-width="0.4"/>']
    return _svg(w, hd + 2, "".join(body))


def insert(d_out, L, bore):
    """A threaded insert for wood: a sleeve with a coarse outer thread and a bore."""
    y, w = d_out / 2 + 1, L + 2
    body = [f'<rect x="1" y="{y - d_out / 2 + 0.6:.2f}" width="{L}" height="{d_out - 1.2:.2f}" fill="#fff" stroke="#000" stroke-width="0.3"/>',
            _thread(1.5, 1 + L - 0.5, y, d_out, 1.6),
            f'<line x1="1" y1="{y - bore / 2:.2f}" x2="{1 + L}" y2="{y - bore / 2:.2f}" stroke="#000" stroke-width="0.25" stroke-dasharray="0.8 0.5"/>',
            f'<line x1="1" y1="{y + bore / 2:.2f}" x2="{1 + L}" y2="{y + bore / 2:.2f}" stroke="#000" stroke-width="0.25" stroke-dasharray="0.8 0.5"/>']
    return _svg(w, d_out + 2, "".join(body))


def ring(d_out, d_in, t=None):
    """A washer or grommet, face on (and its edge beside it when t is given)."""
    w = d_out + 2 + (t + 3 if t else 0)
    c = d_out / 2 + 1
    body = [f'<circle cx="{c}" cy="{c}" r="{d_out / 2}" fill="#fff" stroke="#000" stroke-width="0.3"/>',
            f'<circle cx="{c}" cy="{c}" r="{d_in / 2}" fill="none" stroke="#000" stroke-width="0.3"/>']
    if t:
        x = d_out + 3
        body.append(f'<rect x="{x}" y="{c - d_out / 2:.2f}" width="{t}" height="{d_out}" rx="{t / 2}" fill="#fff" stroke="#000" stroke-width="0.3"/>')
    return _svg(w, d_out + 2, "".join(body))


def pad(w_, h_, t):
    body = [f'<rect x="1" y="1" width="{w_}" height="{h_}" fill="#fff" stroke="#000" stroke-width="0.3" stroke-dasharray="1 0.6"/>',
            f'<rect x="{w_ + 3}" y="{1 + h_ - t:.2f}" width="{w_}" height="{t}" fill="#ddd" stroke="#000" stroke-width="0.3"/>']
    return _svg(2 * w_ + 4, h_ + 2, "".join(body))


def bit(d, L=40):
    """A twist drill lying flat: the shank, the fluted body with its helix, a 118° point."""
    y = max(d, 8) / 2 + 1
    tip = 1 + L
    body = [f'<rect x="1" y="{y - d / 2:.2f}" width="{L * 0.35:.2f}" height="{d}" fill="#fff" stroke="#000" stroke-width="0.3"/>',
            f'<polygon points="{1 + L * 0.35:.2f},{y - d / 2:.2f} {tip - d * 0.3:.2f},{y - d / 2:.2f} {tip:.2f},{y:.2f} '
            f'{tip - d * 0.3:.2f},{y + d / 2:.2f} {1 + L * 0.35:.2f},{y + d / 2:.2f}" fill="#fff" stroke="#000" stroke-width="0.3"/>']
    x = 1 + L * 0.35 + 1
    while x + d * 1.2 < tip - d * 0.3:
        body.append(f'<line x1="{x:.2f}" y1="{y + d / 2:.2f}" x2="{x + d * 1.2:.2f}" y2="{y - d / 2:.2f}" stroke="#000" stroke-width="0.25"/>')
        x += d * 1.2
    return _svg(L + 2, max(d, 8) + 2, "".join(body))


def forstner(d):
    """A Forstner bit seen from its cutting face: the rim, the two cutters, the centre spur."""
    c = d / 2 + 1
    body = [f'<circle cx="{c}" cy="{c}" r="{d / 2}" fill="#fff" stroke="#000" stroke-width="0.4"/>',
            f'<circle cx="{c}" cy="{c}" r="{d / 2 - 1.2}" fill="none" stroke="#000" stroke-width="0.25"/>',
            f'<line x1="{c - d / 2 + 1.2:.2f}" y1="{c}" x2="{c + d / 2 - 1.2:.2f}" y2="{c}" stroke="#000" stroke-width="0.4"/>',
            f'<circle cx="{c}" cy="{c}" r="0.8" fill="#000"/>',
            f'<rect x="{c - 4}" y="{c - d / 2 - 0.5:.2f}" width="8" height="0" fill="none"/>']
    return _svg(d + 2, d + 2, "".join(body))


# ---------------------------------------------------------------- the rows
def fasteners(g):
    """(what, Montenegrin, size, count for the box, extra for the ears, preview, note)."""
    P = g.p
    side = len(g.side_screws()) * 2
    base = len(g.base_screws())
    ear_feet = len(g.ear_inserts())                   # inserts in the base wings, one screw each
    ear_plates = ear_feet                             # the plates: 2 inserts and 2 screws each
    disp = len(g.display_screws())
    esp = len(g.esp_board_holes())
    plates = 2 * len(P["plate_x"])
    amp = len(g.amp_screws())
    dowels = 2 * len(g.bar_dowels())
    return [
        ("Brass wood screws, countersunk", "mesingani vijci (šrafovi) za drvo, upuštena glava",
         "4 × 30", side, 0, screw_csk(4, 30),
         "the showing side screws: 10 into the face, top and back edges, 2 into the chin's ends"),
        ("Steel wood screw, countersunk", "čelični vijak za drvo, upuštena glava",
         "4 × 30", 1, 0, screw_csk(4, 30),
         "driven first into every side hole to cut the thread: brass twists off in hardwood"),
        ("Machine screws M4, pan head", "mašinski vijci M4 s poluokruglom glavom (DIN 7985)",
         "M4 × 25", base, ear_feet + ear_plates, screw_pan(4, 25),
         f"{base} hold the base; the ears take {ear_feet} into the base wings and {ear_plates} up through the feet into the plates"),
        ("Threaded inserts M4 for wood, nylon or brass", "navojni umeci (uvrtne matice) za drvo M4, spoljni prečnik 6 mm",
         f"M4 × {P['insert_len']}, {P['insert_d']} mm hole", base, ear_feet + ear_plates, insert(P["insert_d"], P["insert_len"], 4),
         "2 in the chin's bottom edge, 1 in each side's; the ears: 4 in the base wings, 2 in each plate's bottom edge"),
        ("Wooden dowels, fluted", "drveni tiplovi, rebrasti",
         f"{P['dowel_d']} × {P['dowel_len']}", dowels, 0, "",
         "the bar between the sides, 2 at each end, dry"),
        ("Self-tapping screws, pan head", "samourezni vijci s poluokruglom glavom (vijci za lim), DIN 7981",
         "2.9 × 9.5", disp + esp + plates, 0, screw_pan(2.9, 9.5),
         f"{disp} display, {esp} ESP32 perfboard, {plates} the two terminal plates on the back; 2 mm pilots"),
        ("Self-tapping screws, pan head", "samourezni vijci s poluokruglom glavom, DIN 7981",
         "2.9 × 19", amp, 0, screw_pan(2.9, 19),
         f"the amp strip onto the bar, through its spacers; 2.5 mm pilots {P['amp_screw_pilot_depth']} deep"),
        ("Spacers, nylon, 3 mm bore", "distanceri (odstojnici) najlonski, rupa 3 mm",
         f"{P['amp_spacer_d']} × {P['amp_spacer']}", amp, 0, ring(P["amp_spacer_d"], 3.2, P["amp_spacer"]),
         f"under the amp strip's 2 screws: its wire loops hang in the gap (or stacked M3 washers / nuts to {P['amp_spacer']} mm)"),
        ("Washers M3, 1 mm", "podloške M3 (DIN 125), debljine 1 mm",
         "M3", 2 * disp, 0, ring(7, 3.2, 1),
         "two under each display screw as its 2 mm spacer"),
        ("Rubber grommet", "gumena provodnica (gumeni prsten) za kabl",
         f"{P['power_inlet_hole']} mm hole, 4 mm cable", 1, 0, ring(9, 4, 2),
         "the adapter's lead through the back"),
    ]


def bits(g):
    P = g.p
    return [
        ("Wood drill bits", "burgije za drvo", "2, 2.5, 3, 4.5, 6, 7 and 7.5 mm",
         "pilots (2 for the 2.9 screws, 2.5 for the 4 and the 2.9 × 19), 3 the pot's lug, 4.5 clearance for M4, 6 the inserts and the grommet, 7 the plates' tab holes, 7.5 the pot's bushing", bit(6)),
        ("Countersink", "upuštač", "9 mm", "the M4 and the side screws' heads", bit(9, 30)),
        ("Forstner bits", "Forstner burgije", f"{P['pot_pocket_d']} and 26 mm",
         "the pot's pocket from inside; the switch counterbore from inside", forstner(P["pot_pocket_d"]) + forstner(26)),
        ("Hole saw or Forstner", "kruna za drvo ili Forstner", f"{P['switch_hole']} mm (a 20 bit and a file)",
         "the rocker switch's hole", forstner(20.5)),
    ]


def to_choose():
    return [
        ("Woodworking clamp", "stolarska stega", 1, "holds the keyboard on the base's lip"),
    ]


# Boards for other jobs, bought on the same trip (not part of the enclosure): (width x depth mm,
# thickness to ask for, optional?, note). They replace 27 mm MDF desktops.
OTHER_BOARDS = [
    (400, 600, "27 / 28", False, "18 passes if the top rests on a frame along both long edges, but sits 9 mm lower than the old top"),
    (470, 600, "27 / 28", False, "same as above"),
    (800, 600, "27 / 28", False, "not thinner: at this span 18 mm spruce sags and cups"),
    (850, 600, "27 / 28", True, "optional, decide in the shop"),
]


# ---------------------------------------------------------------- the page
CSS = """
 @page { size: A4; margin: 10mm; }
 body { font: 8.8pt/1.25 "DejaVu Sans", Arial, sans-serif; color: #000; margin: 0; }
 h1 { font-size: 13pt; margin: 0 0 0.5mm; }
 h2 { font-size: 10.5pt; margin: 3mm 0 1mm; border-bottom: 0.3mm solid #000; }
 p { margin: 0.8mm 0; }
 table { border-collapse: collapse; width: 100%; }
 th, td { border: 0.2mm solid #666; padding: 0.5mm 1.2mm; vertical-align: middle; text-align: left; }
 th { background: #eee; font-size: 8pt; }
 td.n { text-align: center; white-space: nowrap; font-weight: bold; }
 td.pv { width: 56mm; }
 table.f td.pv { width: 38mm; }
 h1 .me { font-size: 10pt; }
 table.r td.pv { width: 24mm; }
 table.r td.opt { width: 64mm; font-size: 7.8pt; color: #222; }
 table.r td.sz { width: 26mm; font-weight: normal !important; }
 table.r td.sz .me { font-weight: normal; }
 table.r th .me { font-weight: normal; }
 table.f td.sz { width: 22mm; text-align: center; font-weight: bold; }
 table.f td.ct { width: 8mm; text-align: center; white-space: nowrap; }
 .cols { display: flex; gap: 4mm; align-items: flex-start; }
 .cols > * { flex: 1 1 0; }
 figure { margin: 0; }
 figcaption { font-size: 7.3pt; color: #333; }
 td.cb { width: 4mm; text-align: center; }
 .box { display: inline-block; width: 3.2mm; height: 3.2mm; border: 0.25mm solid #000; vertical-align: -0.6mm; }
 .me { color: #333; font-style: italic; display: block; font-size: 7.8pt; }
 .note { color: #333; font-size: 7.3pt; }
 svg.pv { display: inline-block; vertical-align: middle; margin-right: 1mm; }
 svg.nest { display: block; margin: 0.5mm 0; }
 svg.nest text { font-family: "DejaVu Sans", Arial, sans-serif; }
 .small { font-size: 7.5pt; color: #333; }
 section.keep { break-inside: avoid; }
 tr { break-inside: avoid; }
 h2 { break-after: avoid; }
"""


def page(g):
    P = g.p
    ps = parts(g)
    box_parts = [p for p in ps if not p[0].startswith("Ear")]
    box, box_ears = expand(box_parts), expand(ps)
    area = lambda items: sum(a * b for _, a, b in items) / 1e6
    widest = max(a for _, a, _ in box)

    rows = []
    for n, me, q, a, b in ps:
        rows.append(f"<tr><td class='cb'><span class='box'></span></td><td>{n}<span class='me'>{me}</span></td>"
                    f"<td class='n'>{q}</td><td class='n'>{a:g} × {b:g}</td></tr>")
    wood_rows = "".join(rows)

    def option(W):
        """Board of width W: its nesting (box and ears), the lengths rounded up to 10 with 10 mm for squaring the ends."""
        r = nest(box_ears, W)
        up = lambda L: math.ceil((L + 10) / 10) * 10
        return r, up(r[0]), up(nest(box, W)[0])
    options = [("A. Narrow strip", "uska daska", NARROW_W), ("B. Near square", "skoro kvadrat", SQUARE_W)]
    board_rows, sketches = "", []
    for n, me, W in options:
        r, L, Lb = option(W)
        board_rows += (f"<tr><td class='cb'><span class='box'></span></td><td>{n}<span class='me'>{me}</span></td>"
                       f"<td class='n'>{W} × {L}</td><td class='n'>{W} × {Lb}</td></tr>")
        sketches.append(f"<figure>{nest_svg(W, r[0], r[1], scale=SKETCH_SCALE)}<figcaption>{n[:1]}: {W} × {r[0]:.0f}, 1:{SKETCH_SCALE:g}</figcaption></figure>")

    def frow(what, me, size, n_box, n_ears, pv, note):
        return (f"<tr><td class='cb'><span class='box'></span></td><td>{what}<span class='me'>{me}</span></td>"
                f"<td class='sz'>{size}</td><td class='ct'>{n_box}</td><td class='ct'>{n_ears or ''}</td>"
                f"<td class='ct'><b>{n_box + n_ears}</b></td><td class='pv'>{pv}</td></tr>")
    f_rows = "".join(frow(*r) for r in fasteners(g))
    b_rows = "".join(f"<tr><td class='cb'><span class='box'></span></td><td>{w}<span class='me'>{me}</span></td>"
                     f"<td class='n'>{size}</td><td class='pv'>{pv}</td></tr>" for w, me, size, note, pv in bits(g))
    c_rows = "".join(f"<tr><td class='cb'><span class='box'></span></td><td>{w}<span class='me'>{me}</span></td>"
                     f"<td class='n'>{n}</td></tr>" for w, me, n, note in to_choose())
    x_rows = "".join(f"<tr><td class='cb'><span class='box'></span></td><td>Solid-wood panel{' ?' if opt else ''}"
                     f"<span class='me'>lijepljena ploča od punog drveta{', opciono (?)' if opt else ''}</span></td>"
                     f"<td class='n'>{w} × {d}</td><td class='n'>{t}</td><td class='n'>{'?' if opt else 1}</td></tr>"
                     for w, d, t, opt, note in OTHER_BOARDS)

    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: shopping list</title>
<style>{CSS}</style></head><body>
<h1>Pytanyano enclosure: shopping list</h1>

<h2>1. Wood <span class='me' style='display:inline'>drvo: lijepljena ploča od punog drveta, debljine 18 mm</span></h2>
<div class='cols'>
<div style='flex: 0 0 auto'>{sketches[1]}</div>
<div>
{sketches[0]}
<table><thead><tr><th></th><th>Board, 18 mm</th><th>Box and ears</th><th>Box only</th></tr></thead>{board_rows}</table>
</div>
</div>

<section class='keep'>
<h2>2. Other boards, not for the box <span class='me' style='display:inline'>ostale ploče (zamjena za radne ploče namještaja), nije za kutiju</span></h2>
<table><thead><tr><th></th><th>What</th><th>Size</th><th>Thickness</th><th>Qty</th></tr></thead>{x_rows}</table>
</section>

<h2>3. Fasteners <span class='me' style='display:inline'>vijci (šrafovi) i okovi</span></h2>
<table class='f'><thead><tr><th></th><th>What</th><th>Size</th><th>Box</th><th>Ears</th><th>Total</th><th>1:1</th></tr></thead>{f_rows}</table>

<section class='keep'>
<h2>4. Drill bits <span class='me' style='display:inline'>burgije</span></h2>
<table><thead><tr><th></th><th>What</th><th>Size</th><th>1:1</th></tr></thead>{b_rows}</table>
</section>

<h2>5. Still to choose <span class='me' style='display:inline'>još za izabrati</span></h2>
<table><thead><tr><th></th><th>What</th><th>Qty</th></tr></thead>{c_rows}</table>

</body></html>
"""


def to_pdf(html_path, pdf_path):
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    if not chrome:
        print(f"no Chrome: {pdf_path} not written")
        return
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-pdf-header-footer",
                    f"--print-to-pdf={pdf_path}", "file://" + os.path.abspath(html_path)],
                   check=True, capture_output=True)
    print(f"wrote {pdf_path}")


# ---------------------------------------------------------------- what is still to buy (after the first trip, 2026-10-24)
def remaining(g):
    """(what, size, qty, preview, options if the shop has no exact size), each text as (English, Montenegrin).
    The pan head M4 screws stay (sunk with the DeWalt countersink), the switch pocket is cut with the 20 hole saw and a chisel."""
    P = g.p
    return [
        (("Rubber cable grommet", "gumena provodnica za kabl (gumeni prsten)"),
         (f"{P['power_inlet_hole']} mm hole, 3 to 4 mm bore", f"rupa {P['power_inlet_hole']} mm, otvor 3 do 4 mm"), 1, ring(9, 4, 2),
         ("7 or 8 mm grommet, the hole drilled to match; or none: round the hole's edges with the countersink, a cable tie on the lead inside",
          "provodnica 7 ili 8 mm, rupa se buši po njoj; ili bez nje: ivice rupe zaobliti upuštačem, vezica za kablove na kablu iznutra")),
        (("Nylon spacers, 3 mm bore", "najlonski distanceri (odstojnici), rupa 3 mm"),
         (f"{P['amp_spacer_d']} × {P['amp_spacer']}", f"{P['amp_spacer_d']} × {P['amp_spacer']}"), 2, ring(P["amp_spacer_d"], 3.2, P["amp_spacer"]),
         (f"any spacer {P['amp_spacer'] - 1} to {P['amp_spacer'] + 2} tall, or M3 nuts and washers stacked to that; under the amp strip's 2 screws",
          f"bilo koji distancer visine {P['amp_spacer'] - 1} do {P['amp_spacer'] + 2}, ili M3 matice i podloške naslagane na tu visinu; ispod 2 vijka trake pojačala")),
        (("Spring terminal plates: have them (2); OTG cable: have it", "terminalne pločice s oprugama: imamo (2); OTG kabl: imamo"),
         ("", ""), 0, "", ("", "")),
        (("Cordless drill driver, keyless 10 mm chuck, 2 speeds, torque clutch", "akumulatorska bušilica-odvijač, brzostezna glava 10 mm, 2 brzine, momentna spojnica"),
         ("12 V or more, 2 batteries", "12 V ili više, 2 baterije"), 1, "",
         ("18 V if the price is close; a mains drill plus a hand screwdriver does the job too; a 13 mm chuck is fine (the hole saw and the 18 flat bit fit either)",
          "18 V ako je cijena bliska; može i bušilica na struju plus ručni odvijač; glava 13 mm takođe odgovara (kruna i pljosnata burgija 18 staju u obje)")),
        (("Sandpaper sheets, 230 × 280", "brusni papir u tabacima, 230 × 280"),
         ("grit 120, 180, 240: 3 sheets each; 320: 2", "granulacija 120, 180, 240: po 3 tabaka; 320: 2"), 11, "",
         ("a sanding sponge or roll of the same grits; 100 instead of 120, 220 instead of 240; the 320 is for between the varnish coats, 280 or 400 do",
          "brusni sunđer ili rolna istih granulacija; 100 umjesto 120, 220 umjesto 240; 320 je za brušenje između slojeva laka, može 280 ili 400")),
        (("Water-based acrylic varnish, clear, matte, for the box and the desktops", "akrilni lak na vodenoj bazi, bezbojni, mat, za kutiju i radne ploče"),
         ("1 l (3 coats, both sides)", "1 l (3 sloja, obje strane)"), 1, "",
         ("satin if there is no matte; or a hardwax oil in a natural or raw shade (Osmo 3041 Natural, Saicos Natural), 0.75 l; not a solvent polyurethane: it yellows",
          "polumat ako nema mat; ili tvrdo-voštano ulje u nijansi natural ili raw (Osmo 3041 Natural, Saicos Natural), 0,75 l; ne poliuretanski lak na razrjeđivaču: žuti")),
    ]


def rest_page(g):
    both = lambda t: f"{t[0]}<span class='me'>{t[1]}</span>"
    rows = "".join(f"<tr><td>{both(w)}</td><td class='sz'>{both(size)}</td><td class='ct'><b>{n}</b></td>"
                   f"<td class='pv'>{pv}</td><td class='opt'>{both(opt)}</td><td class='cb'><span class='box'></span></td></tr>"
                   for w, size, n, pv, opt in remaining(g))
    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: still to buy</title>
<style>{CSS}</style></head><body>
<table class='f r'>{rows}</table>
</body></html>
"""


# ---------------------------------------------------------------- the next trip (2026-10-30): finishing, clamps, bits, heat shrink
def next_trip(g):
    """(what ME, what EN, size ME, size EN, qty): a plain list for one shop visit, Montenegrin first."""
    return [
        ("Četke za nanošenje voska / ulja, ravne, prirodna dlaka", "Brushes for wax / oil, flat, natural bristle",
         "40 do 50 mm", "40 to 50 mm", "2"),
        ("Stolarske stege, F-tip ili brzostezne", "Woodworking clamps, F-type or quick-release",
         "otvor 100 mm, dubina 50 mm", "opening 100 mm, reach 50 mm", "4 do 5"),
        ("Burgije za drvo (ili HSS za metal)", "Wood drill bits (or HSS for metal)",
         "1, 3, 4, 5, 7 i 7,5 mm (umjesto 7,5 može 8)", "1, 3, 4, 5, 7 and 7.5 mm (7.5 or 8)", "po 1"),
        ("Forstner burgija (nije obavezno)", "Forstner bit (optional)", "32 do 35 mm", "32 to 35 mm", "1"),
        ("Termoskupljajući bužir 2:1", "Heat shrink tubing 2:1",
         "1, 2, 3, 4, 5 i 6 mm, po 1 m", "1, 2, 3, 4, 5 and 6 mm, 1 m each", "6"),
        ("Graničnici dubine za burgije (prstenovi s vijkom)", "Drill depth stops (collars with a grub screw)",
         "3 i 6 mm (i 8 ili 10 prema dršci Forstnera, ako se kupi)", "3 and 6 mm (and 8 or 10 for the Forstner's shank, if bought)", "po 1"),
        ("Dlijeto, ravno, s kosim ivicama, i drveni čekić", "Bevel-edge chisel and a wooden mallet",
         "20 do 25 mm (i 10 mm ako ima)", "20 to 25 mm (and 10 mm if available)", "1 + 1"),
        ("Drveni tiplovi, rebrasti", "Wooden dowels, fluted", "6 x 30 mm", "6 x 30 mm", "4"),
        ("Samorezni vijci, poluokrugla glava", "Self-tapping screws, pan head", "2,9 x 9,5", "2.9 x 9.5", "2"),
    ]


def next_page(g):
    rows = "".join(f"<tr><td>{wm}<span class='me'>{we}</span></td><td class='sz'>{sm}</td>"
                   f"<td class='ct'><b>{n}</b></td></tr>"
                   for wm, we, sm, se, n in next_trip(g))
    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: next trip</title>
<style>{CSS} table.r td {{ padding: 0.8mm 1.2mm; font-size: 8.4pt; }} table.r td.sz {{ font-weight: normal; width: auto; }} table.r td {{ white-space: nowrap; }} table.r td.ct {{ width: auto; padding: 0.8mm 3mm; }}</style></head><body>
<table class='f r' style='width: auto'>{rows}</table>
</body></html>
"""


def main():
    g = geom.load()
    os.makedirs(OUT, exist_ok=True)
    for name, body in (("shopping", page(g)), ("shopping_rest", rest_page(g)), ("shopping_next", next_page(g))):
        html_path = os.path.join(OUT, name + ".html")
        with open(html_path, "w") as f:
            f.write(body)
        print(f"wrote {html_path}")
        to_pdf(html_path, os.path.join(OUT, name + ".pdf"))


if __name__ == "__main__":
    main()
