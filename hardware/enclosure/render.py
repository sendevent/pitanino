"""Preview pictures of the enclosure from out/mesh.json (written by build_cad.py).

A small painter's-algorithm renderer (numpy + Pillow): flat-shaded triangles, back to
front. Good enough to check proportions and that every part sits where it should.
Writes out/view_*.png.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")

COLORS = {
    "Side": (191, 143, 89), "Chin": (201, 157, 105), "Face": (201, 157, 105), "Top": (211, 170, 119),
    "Back": (201, 157, 105), "Riser": (180, 135, 85), "Base": (156, 112, 67), "Ear": (185, 136, 83),
    "Display_glass": (40, 60, 90), "Display_pcb": (184, 58, 58), "Display_back": (60, 60, 70),
    "Perfboard": (60, 141, 90), "ESP32": (38, 48, 79), "Amp": (126, 95, 160), "Pot": (185, 188, 200),
    "Knob": (43, 43, 47), "Switch": (185, 188, 200), "ESP32_usb": (200, 200, 205), "Jack": (58, 61, 76), "Speaker": (43, 45, 56),
    "Cork": (120, 90, 60), "Cap": (30, 30, 35), "Adapter_lead": (20, 20, 20),
}


def color_of(name):
    for k, c in COLORS.items():
        if name.startswith(k):
            return np.array(c, float)
    return np.array((200, 200, 200), float)


def view(parts, az, el, size=(1200, 900), hide=(), explode=0.0, title=None, fname="view.png"):
    a, e = math.radians(az), math.radians(el)
    # Camera: looking along -V; R right, U up on screen
    Vd = np.array([math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)])
    R = np.array([math.cos(a), math.sin(a), 0.0])
    U = np.cross(Vd, R)
    light = np.array([-0.4, -0.7, 0.8])
    light /= np.linalg.norm(light)
    polys = []
    for p in parts:
        if any(p["name"].startswith(h) for h in hide):
            continue
        v = np.array(p["v"], float)
        if explode:
            off = explode_offset(p["name"]) * explode
            v = v + off
        t = np.array(p["t"], int)
        tri = v[t]                                    # (n, 3, 3)
        n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        ln = np.linalg.norm(n, axis=1)
        ok = ln > 1e-9
        tri, n = tri[ok], n[ok] / ln[ok, None]
        facing = n @ Vd > 0
        tri, n = tri[facing], n[facing]
        shade = 0.55 + 0.45 * np.clip(n @ light, 0, 1)
        base = color_of(p["name"])
        depth = (tri.mean(axis=1) @ Vd)
        sx = tri @ R
        sy = -(tri @ U)
        dz = tri @ Vd
        for i in range(len(tri)):
            polys.append((depth[i], sx[i], sy[i], tuple(int(c) for c in np.clip(base * shade[i], 0, 255)), dz[i]))
    if not polys:
        return
    allx = np.concatenate([p[1] for p in polys])
    ally = np.concatenate([p[2] for p in polys])
    W, H = size
    pad = 40
    k = min((W - 2 * pad) / (allx.max() - allx.min()), (H - 2 * pad - 40) / (ally.max() - ally.min()))
    ox = pad - allx.min() * k + ((W - 2 * pad) - (allx.max() - allx.min()) * k) / 2
    oy = pad + 40 - ally.min() * k
    # Z-buffer: per triangle, the pixels inside it (barycentric test) nearer than what is there
    img = np.full((H, W, 3), (243, 238, 228), np.uint8)
    zbuf = np.full((H, W), -np.inf)
    for depth, xs, ys, col, dz in polys:
        px = ox + xs * k
        py = oy + ys * k
        x0, x1 = int(max(0, np.floor(px.min()))), int(min(W - 1, np.ceil(px.max())))
        y0, y1 = int(max(0, np.floor(py.min()))), int(min(H - 1, np.ceil(py.max())))
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        (ax, bx, cx), (ay, by, cy) = px, py
        den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(den) < 1e-12:
            continue
        l1 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / den
        l2 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / den
        l3 = 1 - l1 - l2
        inside = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
        z = l1 * dz[0] + l2 * dz[1] + l3 * dz[2]
        sub = zbuf[y0:y1 + 1, x0:x1 + 1]
        upd = inside & (z > sub)
        sub[upd] = z[upd]
        img[y0:y1 + 1, x0:x1 + 1][upd] = col
    im = Image.fromarray(img)
    if title:
        ImageDraw.Draw(im).text((pad, 14), title, fill=(42, 30, 20))
    im.save(os.path.join(OUT, fname))
    print("wrote", fname)


def explode_offset(name):
    o = {"Side_left": (-40, 0, 0), "Side_right": (40, 0, 0), "Chin": (0, -30, 0), "Face": (0, -25, 25), "Top": (0, 0, 35),
         "Back": (0, 35, 0), "Base": (0, 0, -45), "Cork": (0, 0, -45), "Ear_foot_left": (-70, 0, -45),
         "Ear_plate_left": (-70, 0, -45), "Speaker_left": (-70, 0, -45), "Ear_foot_right": (70, 0, -45),
         "Ear_plate_right": (70, 0, -45), "Speaker_right": (70, 0, -45), "ESP32": (0, 0, -30),
         "Amp": (0, 0, -30), "Riser": (0, 0, -30), "Display": (0, -25, 25), "Knob": (0, -30, 0), "Pot": (0, -30, 0),
         "Switch": (0, -30, 0), "Jack": (0, 35, 0), "Adapter_lead": (0, 35, 0), "Cap_C1": (0, 0, -30), "Cap_C2": (0, 0, -30)}
    for k, v in o.items():
        if name.startswith(k):
            return np.array(v, float)
    return np.zeros(3)


def main():
    with open(os.path.join(OUT, "mesh.json")) as f:
        parts = json.load(f)
    view(parts, 32, 22, title="Front 3/4, with ears", fname="view_front.png")
    view(parts, 32, 22, hide=("Ear", "Speaker"), title="Front 3/4, without ears", fname="view_front_bare.png")
    view(parts, 214, 24, title="Back 3/4", fname="view_back.png")
    view(parts, 300, 18, hide=("Ear", "Speaker"), title="Left 3/4: the USB-C slot", fname="view_left.png")
    view(parts, 30, -40, hide=("Base", "Cork", "Ear", "Speaker", "Perfboard", "ESP32", "Amp"), title="From below, base removed (the board lifts out with it)", fname="view_below.png")
    view(parts, 36, 26, explode=1.0, title="Exploded", fname="view_exploded.png")
    view(parts, 90, 0, hide=("Side_right", "Ear_", "Speaker_right"), title="Right side off: the section", fname="view_section.png")


if __name__ == "__main__":
    sys.exit(main())
