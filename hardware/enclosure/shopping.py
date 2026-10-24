"""The shopping checklist: the wood and every fastener, counted from the model, with the names
to ask for in the shop (Montenegrin) and 1:1 previews. Writes out/shopping.html and, with
Chrome installed, out/shopping.pdf.

The fasteners are the unified set (one brass screw for the box, one machine screw and one
insert for everything that comes apart, one small screw for the electronics plus a longer
one of the same family for the cleats). The wood section sizes the board the shop must have:
every part with its grain along the board, a 3 mm saw kerf between parts.
"""
import html
import itertools
import os
import random
import shutil
import subprocess

import geom

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
KERF = 3
WIDTHS = (120, 150, 200, 250, 300, 400, 600)          # the usual glued-panel widths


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
    pot = 2
    cleat = 2 * len(g.cleat_screws())
    return [
        ("Brass wood screws, countersunk", "mesingani vijci (šrafovi) za drvo, upuštena glava",
         "4 × 30", side, 0, screw_csk(4, 30),
         "the showing side screws: 10 into the face, top and back edges, 2 into the chin's ends"),
        ("Steel wood screw, countersunk", "čelični vijak za drvo, upuštena glava",
         "4 × 30", 1, 0, screw_csk(4, 30),
         "driven first into every side hole to cut the thread: brass twists off in hardwood"),
        ("Machine screws M4, countersunk", "mašinski vijci M4, upuštena glava (DIN 7991 imbus ili DIN 965 krstasti)",
         "M4 × 25", base, ear_feet + ear_plates, screw_csk(4, 25, machine=True),
         f"{base} hold the base; the ears take {ear_feet} into the base wings and {ear_plates} up through the feet into the plates"),
        ("Threaded inserts M4 for wood", "navojni umeci (uvrtne matice) za drvo M4, spoljni prečnik 6 mm",
         f"M4, {P['insert_d']} mm hole, {P['insert_len']} long", base, ear_feet + ear_plates, insert(P["insert_d"], P["insert_len"], 4),
         "2 in the chin's bottom edge, 1 in each side's; the ears: 4 in the base wings, 2 in each plate's bottom edge"),
        ("Self-tapping screws, pan head", "samourezni vijci s poluokruglom glavom (vijci za lim), DIN 7981",
         "2.9 × 9.5", disp + esp + pot, 0, screw_pan(2.9, 9.5),
         f"{disp} display, {esp} ESP32 perfboard, {pot} pot module; 2 mm pilots"),
        ("Self-tapping screws, pan head", "samourezni vijci s poluokruglom glavom, DIN 7981",
         "2.9 × 19", cleat, 0, screw_pan(2.9, 19),
         f"the cleats under the amp strip, 2 each; 2.5 mm pilots {P['cleat_screw_pilot_depth']} deep"),
        ("Washers M3, 1 mm", "podloške M3 (DIN 125), debljine 1 mm",
         "M3", 2 * disp, 0, ring(7, 3.2, 1),
         "two under each display screw as its 2 mm spacer"),
        ("Rubber grommet", "gumena provodnica (gumeni prsten) za kabl",
         f"{P['power_inlet_hole']} mm hole, about 4 mm cable", 1, 0, ring(9, 4, 2),
         "the adapter's lead through the back"),
        ("Foam pads, self-adhesive", "samoljepljivi sunđerasti jastučići",
         "about 15 × 10, 2 to 3 mm", 2, 0, pad(15, 10, 2.5),
         "on the cleats, under the amp strip's ends"),
    ]


def bits(g):
    P = g.p
    return [
        ("Wood drill bits", "burgije za drvo", "2, 2.5, 4.5 and 6 mm",
         "pilots (2 for the 2.9 screws, 2.5 for the 4 and the 2.9 × 19), 4.5 clearance for M4, 6 for the inserts", bit(6)),
        ("Countersink", "upuštač", "9 mm", "the M4 and the side screws' heads", bit(9, 30)),
        ("Forstner bits", "Forstner burgije", "18 and 26 mm",
         "the pot body's pocket; the switch counterbore from inside", forstner(18) + forstner(26)),
        ("Hole saw or Forstner", "kruna za drvo ili Forstner", f"{P['switch_hole']} mm (a 20 bit and a file)",
         "the rocker switch's hole", forstner(20.5)),
    ]


def to_choose():
    return [
        ("USB-A female to USB-C male OTG cable, 90°, 15 cm", "OTG kabl USB-A ženski na USB-C muški, ugaoni 90°, 15 cm", 1,
         "measure the USB-A housing (L × W × T) and the plug head's offset before the back gets its hole"),
        ("Round spring speaker terminal cups, 2 poles", "okrugle terminalne šolje za zvučnike s oprugama, 2 pola", 2,
         "measure the flange and cup diameters, the cup's depth and the screw circle"),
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
 @page { size: A4; margin: 12mm; }
 body { font: 9.5pt/1.3 "DejaVu Sans", Arial, sans-serif; color: #000; margin: 0; }
 h1 { font-size: 15pt; margin: 0 0 1mm; }
 h2 { font-size: 11.5pt; margin: 5mm 0 1.5mm; border-bottom: 0.3mm solid #000; }
 p { margin: 1mm 0; }
 table { border-collapse: collapse; width: 100%; }
 th, td { border: 0.2mm solid #666; padding: 1mm 1.5mm; vertical-align: middle; text-align: left; }
 th { background: #eee; font-size: 8.5pt; }
 td.n { text-align: center; white-space: nowrap; font-weight: bold; }
 td.pv { width: 42mm; }
 td.cb { width: 4mm; text-align: center; }
 .box { display: inline-block; width: 3.2mm; height: 3.2mm; border: 0.25mm solid #000; vertical-align: -0.6mm; }
 .me { color: #333; font-style: italic; display: block; font-size: 8.5pt; }
 .note { color: #333; font-size: 8pt; }
 svg.pv { display: inline-block; vertical-align: middle; margin-right: 2mm; }
 svg.nest { display: block; margin: 0.5mm 0; }
 svg.nest text { font-family: "DejaVu Sans", Arial, sans-serif; }
 .small { font-size: 8pt; color: #333; }
 .nests { display: flex; flex-wrap: wrap; gap: 3mm 6mm; align-items: flex-start; }
 .nests figure { margin: 0; break-inside: avoid; }
 .nests figcaption { font-size: 8pt; }
 section.keep { break-inside: avoid; }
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

    lengths, layouts = [], {}
    for W in WIDTHS:
        if W < widest:
            continue
        r1, r2 = nest(box, W), nest(box_ears, W)
        lengths.append(f"<tr><td class='n'>{W}</td><td class='n'>{r1[0] + 10:.0f}</td><td class='n'>{r2[0] + 10:.0f}</td></tr>")
        layouts[W] = r2
    length_rows = "".join(lengths)
    sketches = "".join(f"<figure>{nest_svg(W, layouts[W][0], layouts[W][1])}<figcaption>{W} wide, {layouts[W][0]:.0f} long (box and ears)</figcaption></figure>"
                       for W in (200, 250, 300) if W in layouts)
    base_only = nest(expand([p for p in box_parts if p[0] == "Base"]), 120)
    rest = nest(expand([p for p in box_parts if p[0] != "Base"]), 120)
    rest200 = nest(expand([p for p in box_parts if p[0] != "Base"]), 200)
    ears150 = nest(expand([p for p in ps if p[0].startswith("Ear")]), 120)

    def frow(what, me, size, n_box, n_ears, pv, note):
        tot = f"{n_box}" + (f" + {n_ears}" if n_ears else "")
        return (f"<tr><td class='cb'><span class='box'></span></td><td>{what}<span class='me'>{me}</span>"
                f"<div class='note'>{note}</div></td><td class='n'>{size}</td><td class='n'>{tot}</td><td class='pv'>{pv}</td></tr>")
    f_rows = "".join(frow(*r) for r in fasteners(g))
    b_rows = "".join(f"<tr><td class='cb'><span class='box'></span></td><td>{w}<span class='me'>{me}</span><div class='note'>{note}</div></td>"
                     f"<td class='n'>{size}</td><td class='pv'>{pv}</td></tr>" for w, me, size, note, pv in bits(g))
    c_rows = "".join(f"<tr><td class='cb'><span class='box'></span></td><td>{w}<span class='me'>{me}</span><div class='note'>{note}</div></td>"
                     f"<td class='n'>{n}</td></tr>" for w, me, n, note in to_choose())
    o_rows = "".join(f"<tr><td class='cb'><span class='box'></span></td><td>Solid-wood panel {w} × {d}{' ?' if opt else ''}"
                     f"<span class='me'>lijepljena ploča od punog drveta {w} × {d} mm{', opciono (?)' if opt else ''}</span><div class='note'>{note}</div></td>"
                     f"<td class='n'>{w} × {d}</td><td class='n'>{t}</td><td class='n'>{'?' if opt else 1}</td></tr>"
                     for w, d, t, opt, note in OTHER_BOARDS)

    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano enclosure: shopping list</title>
<style>{CSS}</style></head><body>
<h1>Pytanyano enclosure: shopping list</h1>
<p class='small'>Counted from the model (params.json). Italic lines are what to ask for in the shop. Screw and bit previews are 1:1, the board sketches 1:6.</p>

<h2>1. Wood <span class='me' style='display:inline'>drvo: lijepljena ploča od punog drveta (bukva ili hrast), debljine 18 mm</span></h2>
<p>Every part is cut from one 18 mm solid-wood panel with its grain along the panel. Sizes below are across the grain × along it, in mm.
The cleats (2 × 17 × 13, 10 mm thick) come from any offcut planed down.</p>
<table><tr><th></th><th>Part</th><th>Qty</th><th>Across × along</th></tr>{wood_rows}</table>
<p>Net area {area(box):.3f} m² for the box, {area(box_ears):.3f} m² with the ears. <b>The board must be at least {widest:g} mm wide</b>
(the sides are {g.H:g} tall across their grain, the base {P['lip'] + g.D:g}); 150 is the practical floor. Length needed at the usual widths, with 3 mm kerfs and 10 mm for squaring the ends:</p>
<table style='width:auto'><tr><th>Width</th><th>Box only</th><th>Box and ears</th></tr>{length_rows}</table>
<div class='nests'>{sketches}</div>
<p><b>If only small pieces are on offer:</b> the base alone needs {base_only[0] + 10:.0f} × 120; the rest of the box {rest[0] + 10:.0f} × 120 or {rest200[0] + 10:.0f} × 200;
the ears {ears150[0] + 10:.0f} × 120. Keep everything 18 mm thick: the drawings assume it.</p>

<h2>2. Fasteners <span class='me' style='display:inline'>vijci (šrafovi) i okovi</span></h2>
<p>Counts are for the box; "+ n" is what the ears add. Buy a couple spare of each small screw.</p>
<table><tr><th></th><th>What</th><th>Size</th><th>Count</th><th>1:1</th></tr>{f_rows}</table>

<h2>3. Drill bits <span class='me' style='display:inline'>burgije</span></h2>
<table><tr><th></th><th>What</th><th>Size</th><th>1:1</th></tr>{b_rows}</table>

<h2>4. Still to choose <span class='me' style='display:inline'>još za izabrati</span></h2>
<table><tr><th></th><th>What</th><th>Qty</th></tr>{c_rows}</table>

<section class='keep'>
<h2>5. Other boards, not for the box <span class='me' style='display:inline'>ostale ploče (zamjena za radne ploče namještaja), nije za kutiju</span></h2>
<p>Replacements for 27 mm MDF desktops. Sizes are width × depth in mm; the grain may run either way. A "?" marks an optional one.
Ask for 27 or 28 mm; solid wood moves across the grain with the seasons (3 to 5 mm over 600), so fix the top with slotted holes or through one row of screws only.</p>
<table><tr><th></th><th>What</th><th>Size</th><th>Thickness</th><th>Qty</th></tr>{o_rows}</table>
</section>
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


def main():
    g = geom.load()
    os.makedirs(OUT, exist_ok=True)
    html_path = os.path.join(OUT, "shopping.html")
    with open(html_path, "w") as f:
        f.write(page(g))
    print(f"wrote {html_path}")
    to_pdf(html_path, os.path.join(OUT, "shopping.pdf"))


if __name__ == "__main__":
    main()
