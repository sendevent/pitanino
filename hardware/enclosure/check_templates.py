"""Cross-check: every hole printed on the glue-on templates against the holes that exist in the built model.
Run with freecadcmd; ENC_DIR = the enclosure folder."""
import os, sys, math
import FreeCAD as App
HERE = os.environ.get("ENC_DIR") or os.path.dirname(os.path.abspath(sys.argv[-1]))
sys.path.insert(0, HERE)
sys.argv = ["x"]
import numpy as np
import glue_templates as gt
g, P = gt.g, gt.P
doc = App.openDocument(os.path.join(HERE, "out", "pytanyano_enclosure.FCStd"))
shape = {o.Name: o.Shape for o in doc.Objects if o.TypeId == "Part::Feature"}

def cylinders(name):
    out = []
    for f in shape[name].Faces:
        s = f.Surface
        if type(s).__name__ == "Cylinder":
            ax = np.array(s.Axis) / np.linalg.norm(np.array(s.Axis))
            c = np.array(s.Center)
            ends = [c + v * ax for v in f.ParameterRange[2:]]
            out.append((c, ax, s.Radius, ends))
    return out

def find(name, p0, n, d):
    """A cylinder in the part, radius d/2, its axis along n through p0; returns (found, depth below p0 / other radius)."""
    best = None
    for c, ax, r, ends in cylinders(name):
        if abs(abs(ax @ n) - 1) > 1e-3:
            continue
        v = p0 - c
        dist = np.linalg.norm(v - (v @ ax) * ax)
        if abs(r - d / 2) < 0.06 and dist < 0.3:
            return True, max((p0 - e) @ n for e in ends)
        if dist < 0.3:
            best = r
    return False, best

xi, s_, c_ = g.xi, g.sin, g.cos
X, Y, Z = np.eye(3)
fails, n_ok = [], 0
import re as _re
THICK = 18.0
def check(where, name, p0, n, d, skip_ok=False):
    global n_ok
    ok, info = find(name, np.array(p0, float), np.array(n, float), d)
    if ok:
        n_ok += 1
        m = _re.search(r"x (\d+(?:\.\d+)?)", where)
        if m:
            want = float(m.group(1))
            if abs(info - want) > 0.3:
                fails.append(f"{where}: printed {want} deep, the model's hole is {info:.1f}")
        elif "through" in where and info < THICK - 0.5 and not (name == "Base" and info >= THICK - P["base_csk_d"] / 2 - 0.1):
            fails.append(f"{where}: printed through, the model's hole is only {info:.1f} deep")
    else:
        fails.append(f"{where}: {d} mm hole at {np.round(p0, 1)} not in {name}" + (f" (a coaxial hole of r {info:.2f} is)" if info else ""))

# ---- series 1: each part's (a, c) on the board -> the box. The paper directions are derived from the up face: the
# viewer looks along -n; paper-right = +a, paper-up = +c must satisfy right x up = n (a proper, unmirrored view).
FRAMES = {   # name: (n, a-direction, c-direction, origin (a=0, c=0) in box coordinates)
    "Face": (np.array((0, c_, -s_)), np.array((0, s_, c_)), X, np.array((-xi, *g.fp(0, P["face_t"])))),
    "Chin": (Y, Z, X, np.array((-xi, P["chin_t"], 0))),
    "Back": (Y, Z, X, np.array((-xi, g.D, 0))),
    "Base": (Z, X, Y, np.array((-P["base_w"] / 2, -P["lip"], 0))),
    "Bar": (Z, X, Y, np.array((-xi, g.bar_y0, g.bar_z1))),
}
for nm, (n, ad, cd, o) in FRAMES.items():
    assert np.allclose(np.cross(ad, cd), n), f"{nm}: the template frame is mirrored"
for p in gt.placements():
    up, F = gt.part_features(p)
    nm = p["name"]
    if nm in FRAMES:
        n, ad, cd, o = FRAMES[nm]
        solid = nm
    elif nm == "Ear plate":
        side = -1 if p["k"] == 0 else 1
        xa, xb, y0, y1 = g.ear_box(side)
        n, ad, cd, o = Y, Z, X, np.array((min(xa, xb), y1, P["ear_t"]))
        solid = f"Ear_plate_{'left' if side < 0 else 'right'}"
    elif nm == "Ear foot":
        side = -1 if p["k"] == 0 else 1
        xa, xb, y0, y1 = g.ear_box(side)
        n, ad, cd, o = Z, Y, X, np.array((min(xa, xb), y0, P["ear_t"]))   # (a mirror: its holes are symmetric)
        solid = f"Ear_foot_{'left' if side < 0 else 'right'}"
    else:
        continue
    for f in F:
        if f[0] not in ("hole", "circle"):
            continue
        a, cc, d = f[1], f[2], f[3]
        lab = f[4] if f[0] == "hole" else f[5]
        if nm == "Back" and d == 7.5:                     # the OTG hole's two drill centres: a recipe for a rectangle
            continue
        if f[0] == "circle" and d == P.get("pot_alt_forstner_d"):
            continue
        p0 = o + a * ad + cc * cd
        if nm == "Chin" and d == 2:                       # the shaft pilot: coaxial with the bushing hole
            d = P["knob_hole"]
        if nm == "Chin" and d == 20 and f[0] == "circle" and "4:" in str(lab):
            continue                                      # the switch: the 20 hole saw ring, chiselled out to the 26 pocket below

        check(f"series 1 {nm} {p['k'] + 1} '{lab}'", solid, p0, n, d)

# ---- series 2, each from its own drawing's circles, read back through the view's own frame
def circles(dr):
    import re
    out = []
    for it in dr.items:
        m = re.match(r'<circle cx="([-\d.]+)" cy="([-\d.]+)" r="([-\d.]+)"', it)
        if m:
            cx, cy, r = map(float, m.groups())
            out.append((cx - dr.pad, dr.h - (cy - dr.pad), 2 * r))
    return out

def view_check(where, dr, solid, n, right, up, origin, skip=()):
    assert np.allclose(np.cross(right, up), n), f"{where}: mirrored"
    seen = set()
    for x, y, d in circles(dr):
        if round(d, 2) in skip or (round(x, 2), round(y, 2), round(d, 2)) in seen:
            continue
        seen.add((round(x, 2), round(y, 2), round(d, 2)))
        check(where, solid, origin + x * right + y * up, n, d)

# the side stack: the LEFT side's outside face (normal -x); its holes go through both, so the right side too
t, sub, views, notes = gt.side_stack()
dr = views[0][0][1]
for solid in ("Side_left", "Side_right"):
    x0 = -g.W / 2 if solid == "Side_left" else g.xi
    view_check(f"series 2 side stack -> {solid}", dr, solid, -X, -Y, Z, np.array((x0, g.D, 0)), skip=(P["side_screw_d"] * 2, P["dowel_d"]))
# the stack's bottom edges: left above (its inside at the joint), right below
st = views[0][1][1]
for x, y, d in circles(st):
    solid, xx = ("Side_left", -g.W / 2 + P["side_t"] / 2) if y > P["side_t"] else ("Side_right", g.W / 2 - P["side_t"] / 2)
    check("series 2 sides' bottom edge", solid, np.array((xx, g.D - x, 0)), Z, d)
# each side's inside face
t, sub, views, notes = gt.side_insides()
(capL, dL), (capR, dR) = views[0]
view_check("series 2 LEFT inside", dL, "Side_left", X, Y, Z, np.array((-xi, 0, 0)))
view_check("series 2 RIGHT inside", dR, "Side_right", -X, -Y, Z, np.array((xi, g.D, 0)))
# the chin's front (normal -y, the player's view) and its bottom edge (normal -z, front face towards you)
t, sub, views, notes = gt.chin2()
view_check("series 2 chin front", views[0][0][1], "Chin", -Y, X, Z, np.array((-xi, 0, 0)))
for x, y, d in circles(views[0][1][1]):
    check("series 2 chin bottom edge", "Chin", np.array((x - xi, y, 0)), Z, d)
# the bar's end (front at the left: the left end seen from the left, normal -x) and the ear plates' bottom edges
for x, y, d in circles(gt.bar_end_strip()):
    check("series 2 bar's left end", "Bar", np.array((-xi, g.bar_y0 + x, g.bar_z0 + y)), X, d)
t, sub, views, notes = gt.small_edges()
ear = views[0][1][1]
xa, xb, y0, y1 = g.ear_box(-1)
for x, y, d in circles(ear):
    check("series 2 ear plate bottom edge", "Ear_plate_left", np.array((min(xa, xb) + x, y1 - P["ear_t"] + y, P["ear_t"])), Z, d)

print(f"{n_ok} template holes found in the model, {len(fails)} not")
for f in fails:
    print("  " + f)

# ---- the cut-outs: just inside each printed outline is empty, just outside (in the part) is wood, at the given depth
def solid_at(name, p):
    return shape[name].isInside(App.Vector(*map(float, p)), 0.01, True)
rect_fail, rect_ok = [], 0
for p in gt.placements():
    up, F = gt.part_features(p)
    nm = p["name"]
    if nm not in FRAMES:
        continue
    n, ad, cd, o = FRAMES[nm]
    for f in F:
        if f[0] != "rect" or f[5] == gt.FAR:
            continue
        a0, c0, a1, c1, dash, lab = f[1:]
        depth = (P["face_pocket_depth"] if nm == "Face" else P["pot_pocket_depth"]) if dash == gt.THIS else 9.0
        if nm == "Back":
            depth = 9.0
        if nm == "Face" and dash is None:                 # the window: probe in the floor in front of the pocket
            depth = 2 * (P["face_pocket_depth"] + 4)
        am, cm = (a0 + a1) / 2, (c0 + c1) / 2
        q = lambda a, c, dd: o + a * ad + c * cd - dd * n
        tests = [("centre", q(am, cm, depth / 2), False)]
        for (a, c) in ((a0 - 1.2, cm), (a1 + 1.2, cm), (am, c0 - 1.2), (am, c1 + 1.2)):
            tests.append((f"1.2 outside at ({a:.1f}, {c:.1f})", q(a, c, depth / 2), True))
        for (a, c) in ((a0 + 1.2, cm), (a1 - 1.2, cm), (am, c0 + 1.2), (am, c1 - 1.2)):
            tests.append((f"1.2 inside at ({a:.1f}, {c:.1f})", q(a, c, depth / 2), False))
        for what, pt, want in tests:
            # a notch or a window shares part of its outline with the round pocket / corner holes: only test real edges
            got = solid_at(nm, pt)
            if got == want:
                rect_ok += 1
            elif not (nm == "Chin" and not want) and not (nm in ("Chin", "Face") and want and abs(pt @ X) < 100 and lab is None and nm == "Chin"):
                rect_fail.append(f"{nm} '{lab}': {what}: model has {'wood' if got else 'nothing'}")
print(f"cut-outs: {rect_ok} probes as printed, {len(rect_fail)} not")
for r in rect_fail:
    print("  " + r)

# ---- each part's printed size against the model's solid, measured along the template's own directions
size_fail = []
for p in gt.placements():
    nm = p["name"]
    if nm not in FRAMES:
        continue
    n, ad, cd, o = FRAMES[nm]
    vs = np.array([[v.X, v.Y, v.Z] for v in shape[nm].Vertexes])
    ea, ec = np.ptp(vs @ ad), np.ptp(vs @ cd)
    if ea - p["along"] > 0.05 or ec - p["across"] > 0.05 or p["along"] - ea > 1.0 or p["across"] - ec > 1.0:
        size_fail.append(f"{nm}: printed {p['along']} x {p['across']}, the model needs {ea:.1f} x {ec:.1f}")
print(f"part sizes: {len(size_fail)} off")
for s_ in size_fail:
    print("  " + s_)
