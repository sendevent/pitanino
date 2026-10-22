#!/usr/bin/env python3
"""Wire harness for the v2 build: the wire list (what to cut, label and solder) and a
3D view of how it lies, both from one model.

Layout: everything flat on the base board for development, later the same parts go
into a box; the ESP32's USB-C ports face the back edge so they can poke out of it.
All ESP32 connections are soldered on its top face (the side without the OTG pads).
Wires are loose Cat6 cores, twisted / taped into bundles. A "joined" wire is one
wire that leaves its pin and splits (a splice, or a daisy chain through a client pin).

    python3 tools/harness/gen.py
writes hardware/harness/harness.html (3D + checkable list) and checklist.html (print)."""
import argparse
import json
import re, math, os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "hardware", "harness")
P = 2.54

# --------------------------------------------------------------------------- parts
# Plan coordinates in mm: x to the right, y towards the front (the player), z up.
# The base board's back edge is y = 30 (later: the box's back wall).

ESP_C = (200.0, 76.0)                  # centre between the two header rows
ESP_PIN1_Y = ESP_C[1] + 26.67          # pin 1 (3V3) at the front: the antenna points forward
ESP_X_SIG = ESP_C[0] + 12.7            # the header with all the used GPIOs ("3V3 ... 5V GND")
ESP_X_OTH = ESP_C[0] - 12.7            # the other one ("GND TX RX ... GND")
ESP_TOP = 16.5                         # pin stubs on the ESP32's top face

ESP_SIG = ["3V3", "3V3", "RST", "IO4", "IO5", "IO6", "IO7", "IO15", "IO16", "IO17", "IO18",
           "IO8", "IO3", "IO46", "IO9", "IO10", "IO11", "IO12", "IO13", "IO14", "5V", "GND"]
ESP_OTH = ["GND", "TX", "RX", "IO1", "IO2", "IO42", "IO41", "IO40", "IO39", "IO38", "IO37",
           "IO36", "IO35", "IO0", "IO45", "IO48", "IO47", "IO21", "IO20", "IO19", "GND", "GND"]

DISP_C = (205.0, 200.0)                # display module, face up, header at its right end
DISP_PINS = ["VCC", "GND", "CS", "RESET", "DC", "SDI", "SCK", "LED", "SDO", "T_CLK", "T_CS",
             "T_DIN", "T_DO", "T_IRQ"]
DISP_HDR_X = DISP_C[0] + 41.0
AMP_L, AMP_R = (305.0, 72.0), (343.0, 72.0)   # amp centres on their strip
AMP_PINS = ["LRC", "BCLK", "DIN", "GAIN", "SD", "GND", "VIN"]
KNOB_C = (318.0, 207.0)


def esp_pin(name, nth=0):
    hits = [(ESP_X_SIG, k) for k, n in enumerate(ESP_SIG) if n == name] + \
           [(ESP_X_OTH, k) for k, n in enumerate(ESP_OTH) if n == name]
    x, k = hits[nth]
    return (x, ESP_PIN1_Y - k * P, ESP_TOP)


def disp_pin(name):
    k = DISP_PINS.index(name)
    return (DISP_HDR_X, DISP_C[1] + 16.5 - k * P, 6.0)     # pins point down under the module


def amp_pin(amp, name):
    c = AMP_L if amp == "L" else AMP_R
    k = AMP_PINS.index(name)
    return (c[0] - 7.62 + k * P, c[1] + 8.0, 16.5)        # header along the amp's front edge


def knob_pin(name):
    k = ["VCC", "OUT", "GND"].index(name)
    return (KNOB_C[0] - P + k * P, KNOB_C[1] - 14.0, 12.0)


POINTS = {
    "S5V": (229.0, 60.0, 22.0),          # splices (heat-shrunk joints) next to the ESP32's 5V / GND pins
    "SGND": (233.0, 56.0, 22.0),
    "RAIL5V": (366.0, 64.0, 14.0),       # the amp strip's 5V and GND rails (at C1)
    "RAILGND": (366.0, 80.0, 14.0),
    "SW1": (392.0, 37.0, 14.0), "SW2": (398.0, 37.0, 14.0),
    "ADP+": (414.0, 10.0, 5.0), "ADP-": (418.0, 10.0, 5.0),
    "SPKL+": (47.0, 196.0, 30.0), "SPKL-": (57.0, 196.0, 30.0),       # terminals on the speakers' back
    "SPKR+": (397.0, 196.0, 30.0), "SPKR-": (407.0, 196.0, 30.0),
    "AMPL+": (301.0, 60.0, 22.0), "AMPL-": (309.0, 60.0, 22.0),
    "AMPR+": (339.0, 60.0, 22.0), "AMPR-": (347.0, 60.0, 22.0),
}


def pt(name):
    """Endpoint name -> (x, y, z)."""
    if name in POINTS:
        return POINTS[name]
    part, pin = name.split(":")
    if part == "ESP":
        n, _, k = pin.partition("#")
        return esp_pin(n, int(k) if k else 0)
    if part == "DISP":
        return disp_pin(pin)
    if part in ("AMPL", "AMPR"):
        return amp_pin(part[-1], pin)
    if part == "KNOB":
        return knob_pin(pin)
    raise KeyError(name)


# Silkscreen names, for the tape flags
ESP_SILK = {"3V3": "3V3", "5V": "5Vin", "GND": "GND"}
DISP_SILK = {"SDI": "SDI(MOSI)", "SDO": "SDO(MISO)"}


def silk(name):
    """Endpoint -> board_PIN as printed on the boards (the tape flag text)."""
    fixed = {"S5V": "SPLICE_5V", "SGND": "SPLICE_GND", "RAIL5V": "STRIP_5V", "RAILGND": "STRIP_GND",
             "SW1": "SWITCH_IN", "SW2": "SWITCH_5V", "ADP+": "ADAPTER_+", "ADP-": "ADAPTER_-",
             "AMPL+": "AMPL_+", "AMPL-": "AMPL_-", "AMPR+": "AMPR_+", "AMPR-": "AMPR_-",
             "SPKL+": "SPKL_+", "SPKL-": "SPKL_-", "SPKR+": "SPKR_+", "SPKR-": "SPKR_-"}
    if name in fixed:
        return fixed[name]
    part, pin = name.split(":")
    if part == "ESP":
        n = pin.partition("#")[0]
        return "ESP_" + ESP_SILK.get(n, n.replace("IO", ""))
    if part == "DISP":
        return "DISP_" + DISP_SILK.get(pin, pin)
    if part in ("AMPL", "AMPR"):
        return part + "_" + ("Vin" if pin == "VIN" else pin)
    return part + "_" + pin


def pretty(name):
    if name in ("S5V", "SGND"):
        return "splice by the ESP32"
    if name in ("RAIL5V", "RAILGND"):
        return "amp strip " + ("5V" if name == "RAIL5V" else "GND") + " rail (C1)"
    if name.startswith("SW"):
        return "switch"
    if name.startswith("ADP"):
        return "adapter " + name[-1]
    if name.startswith("SPK"):
        return f"speaker {name[3]} {name[4]}"
    if name.startswith("AMPL+") or name.startswith("AMPL-") or name.startswith("AMPR+") or name.startswith("AMPR-"):
        return f"amp {name[3]} OUT{name[4]}"
    part, pin = name.split(":")
    if part == "ESP":
        n = pin.partition("#")[0]
        side = "" if n not in ("GND", "3V3") else (" (pin by TX)" if pt(name)[0] == ESP_X_OTH else "")
        return f"ESP {n}{side}"
    return {"DISP": "display", "AMPL": "amp L", "AMPR": "amp R", "KNOB": "knob"}[part] + " " + pin


# --------------------------------------------------------------------------- bundles
# Each bundle is a trunk path; its wires lie twisted around it.

def sample(points, step=6.0):
    out = [points[0]]
    for a, b in zip(points, points[1:]):
        d = math.dist(a, b)
        n = max(1, int(d / step))
        for k in range(1, n + 1):
            t = k / n
            out.append(tuple(a[i] + (b[i] - a[i]) * t for i in range(3)))
    return out


BUNDLES = {
    # ESP32 -> display: runs forward along the ESP32's signal header, then to the
    # display's header (from below)
    "display": sample([(224.0, 52.0, 22.0), (224.0, 112.0, 22.0), (238.0, 150.0, 18.0),
                       (257.0, 176.0, 9.0), (259.0, 216.0, 5.0)]),
    # ESP32 <-> amp strip: I2S out, 5V / GND back from the strip
    "amps": sample([(226.0, 92.0, 22.0), (260.0, 92.0, 22.0), (300.0, 92.0, 22.0), (360.0, 92.0, 22.0),
                    (366.0, 72.0, 18.0)]),
    # ESP32 -> knob: beside the display bundle, then off to the knob
    "knob": sample([(230.0, 64.0, 24.0), (230.0, 112.0, 24.0), (262.0, 150.0, 20.0), (300.0, 178.0, 15.0),
                    (318.0, 188.0, 13.0)]),
}

# --------------------------------------------------------------------------- wires
# id, label (the text for its tape flag), colour (Cat6 core), legs [(from, to, bundle)]
# The first leg starts at the pin the wire belongs to; further legs branch off it.

C = {"or": "#f07c12", "wor": "#f4f1ea", "gr": "#1f9d3a", "wgr": "#f4f1ea", "bl": "#2463d6",
     "wbl": "#f4f1ea", "br": "#7a4a22", "wbr": "#f4f1ea", "spk": "#c62828"}

WIRES = [
    # --- power
    ("P1", "5V IN  adapter + > switch", "or", [("ADP+", "SW1", None)]),
    ("P2", "5V  switch > amp strip", "or", [("SW2", "RAIL5V", None)]),
    ("P3", "GND IN  adapter - > amp strip", "br", [("ADP-", "RAILGND", None)]),
    ("P4", "5V  strip > ESP 5V + display VCC", "or",
     [("RAIL5V", "S5V", "amps"), ("S5V", "ESP:5V", None), ("S5V", "DISP:VCC", "display")]),
    ("P5", "GND  strip > ESP GND + display + knob", "br",
     [("RAILGND", "SGND", "amps"), ("SGND", "ESP:GND", None), ("SGND", "DISP:GND", "display"),
      ("SGND", "KNOB:GND", "knob")]),
    # --- audio (ESP32 -> amp L -> amp R)
    ("A1", "BCLK  IO16 > amps", "bl", [("ESP:IO16", "AMPL:BCLK", "amps"), ("AMPL:BCLK", "AMPR:BCLK", None)]),
    ("A2", "LRCLK  IO17 > amps", "wbl", [("ESP:IO17", "AMPL:LRC", "amps"), ("AMPL:LRC", "AMPR:LRC", None)]),
    ("A3", "DIN  IO18 > amps", "gr", [("ESP:IO18", "AMPL:DIN", "amps"), ("AMPL:DIN", "AMPR:DIN", None)]),
    # --- display (11 wires from the ESP32; MOSI, SCK and MISO also feed the touch chip)
    ("D1", "LED  3V3 > display LED", "wgr", [("ESP:3V3#1", "DISP:LED", "display")]),
    ("D2", "T_IRQ  IO7 > display", "wbr", [("ESP:IO7", "DISP:T_IRQ", "display")]),
    ("D3", "T_CS  IO8 > display", "wor", [("ESP:IO8", "DISP:T_CS", "display")]),
    ("D4", "DC  IO9 > display", "bl", [("ESP:IO9", "DISP:DC", "display")]),
    ("D5", "CS  IO10 > display", "wbl", [("ESP:IO10", "DISP:CS", "display")]),
    ("D6", "MOSI  IO11 > SDI + T_DIN", "gr", [("ESP:IO11", "DISP:SDI", "display"), ("DISP:SDI", "DISP:T_DIN", None)]),
    ("D7", "SCK  IO12 > SCK + T_CLK", "wgr", [("ESP:IO12", "DISP:SCK", "display"), ("DISP:SCK", "DISP:T_CLK", None)]),
    ("D8", "MISO  IO13 > SDO + T_DO", "wbr", [("ESP:IO13", "DISP:SDO", "display"), ("DISP:SDO", "DISP:T_DO", None)]),
    ("D9", "RST  IO14 > display RESET", "wor", [("ESP:IO14", "DISP:RESET", "display")]),
    # --- knob
    ("K1", "3V3  > knob VCC", "gr", [("ESP:3V3", "KNOB:VCC", "knob")]),
    ("K2", "VOL  IO4 > knob OUT", "bl", [("ESP:IO4", "KNOB:OUT", "knob")]),
    # --- on the amp strip (short wires on top)
    ("G1", "GAIN L > GND L", "br", [("AMPL:GAIN", "AMPL:GND", None)]),
    ("G2", "GAIN R > GND R", "br", [("AMPR:GAIN", "AMPR:GND", None)]),
    ("G3", "5V  rail > amp L + amp R VIN", "or", [("RAIL5V", "AMPR:VIN", None), ("AMPR:VIN", "AMPL:VIN", None)]),
    ("G4", "GND  rail > amp L + amp R GND", "br", [("RAILGND", "AMPR:GND", None), ("AMPR:GND", "AMPL:GND", None)]),
    # --- speakers (existing speaker wire, twisted pair)
    ("S1", "SPK L  amp L > speaker L", "spk", [("AMPL+", "SPKL+", "spkL"), ("AMPL-", "SPKL-", "spkL")]),
    ("S2", "SPK R  amp R > speaker R", "spk", [("AMPR+", "SPKR+", "spkR"), ("AMPR-", "SPKR-", "spkR")]),
]

SPK_PATHS = {
    "spkL": [(305.0, 52.0, 18.0), (290.0, 40.0, 12.0), (60.0, 40.0, 12.0), (52.0, 120.0, 20.0), (52.0, 180.0, 30.0)],
    "spkR": [(343.0, 52.0, 18.0), (360.0, 44.0, 12.0), (420.0, 60.0, 12.0), (410.0, 140.0, 20.0), (402.0, 180.0, 30.0)],
}

# Power legs that carry the amps' current: two cores twisted together (second colour)
DOUBLED = {("P2", 0): "wor", ("P3", 0): "wbr", ("P4", 0): "wor", ("P5", 0): "wbr",
           ("G3", 0): "wor", ("G3", 1): "wor", ("G4", 0): "wbr", ("G4", 1): "wbr"}

# The other parts' notes for the list
EXTRA = [
    ("B1", "Spare board BEFORE anything else: short the middle of the three diodes next to the \"USB\" port "
           "(= USB-OTG, gives the keyboard its 5 V), as on the main board; leave IN-OUT open. "
           "From then on never plug a computer into \"USB\" with the adapter on."),
    ("B2", "Adapter lead: find + with the multimeter (adapter in the wall, DC volts) before P1 / P3."),
    ("B3", "Display module: its own jumper J1 stays OPEN (VCC is 5 V here)."),
    ("B4", "Amps: SD pins stay unconnected. Splices (P4, P5): heat-shrink or tape each joint."),
    ("C1", "If you have one: ~1000 uF 10 V on the amp strip, across the 5V / GND rails (stripe = GND)"),
    ("C2", "If you have one: ~220 uF 10 V straight onto the ESP32's 5V and GND pins (neighbours), top face, stripe = GND"),
]

# --------------------------------------------------------------------------- geometry

def nearest(trunk, p):
    return min(range(len(trunk)), key=lambda k: math.dist(trunk[k][:2], p[:2]) + abs(trunk[k][2] - p[2]) * 0.2)


def bundle_slot(bundle):
    """Each wire of a bundle gets its own place around the trunk (twisted)."""
    members = []
    for wid, _, _, legs in WIRES:
        for k, (a, b, bn) in enumerate(legs):
            if bn == bundle:
                members.append((wid, k))
    return members


SLOTS = {bn: bundle_slot(bn) for bn in BUNDLES}


def offset_path(trunk, i0, i1, slot, n):
    """The trunk between two indices, offset to this wire's slot and twisted."""
    step = 1 if i1 >= i0 else -1
    idx = list(range(i0, i1 + step, step))
    r = 0.9 * math.sqrt(n)
    out = []
    dist = 0.0
    for m, k in enumerate(idx):
        p = trunk[k]
        q = trunk[min(k + 1, len(trunk) - 1)] if k + 1 < len(trunk) else trunk[k - 1]
        d = [q[i] - p[i] for i in range(3)]
        if k + 1 >= len(trunk):
            d = [-x for x in d]
        L = math.hypot(*d) or 1.0
        t = [x / L for x in d]
        # Two normals of the trunk direction
        up = (0.0, 0.0, 1.0)
        n1 = (t[1] * up[2] - t[2] * up[1], t[2] * up[0] - t[0] * up[2], t[0] * up[1] - t[1] * up[0])
        l1 = math.hypot(*n1) or 1.0
        n1 = [x / l1 for x in n1]
        n2 = (t[1] * n1[2] - t[2] * n1[1], t[2] * n1[0] - t[0] * n1[2], t[0] * n1[1] - t[1] * n1[0])
        if m:
            dist += math.dist(trunk[idx[m - 1]], p)
        ang = 2 * math.pi * slot / n + dist / 40.0 * 2 * math.pi       # one twist per 40 mm
        out.append(tuple(p[i] + r * (math.cos(ang) * n1[i] + math.sin(ang) * n2[i]) for i in range(3)))
    return out


def lift(p, h=5.0):
    return (p[0], p[1], p[2] + h)


def leg_path(wid, k, a, b, bundle):
    pa, pb = pt(a), pt(b)
    if bundle in BUNDLES:
        trunk = BUNDLES[bundle]
        slots = SLOTS[bundle]
        slot = slots.index((wid, k))
        i0, i1 = nearest(trunk, pa), nearest(trunk, pb)
        mid = offset_path(trunk, i0, i1, slot, len(slots))
        ends_a = [pa, lift(pa)] if pa[2] > 10 else [pa, (pa[0] + 3, pa[1], pa[2])]
        ends_b = [lift(pb), pb] if pb[2] > 10 else [(pb[0] + 4, pb[1], pb[2]), pb]
        return ends_a + mid + ends_b
    if bundle in SPK_PATHS:
        s = 1.0 if a.endswith("+") else -1.0
        mid = [(x + s, y, z) for x, y, z in SPK_PATHS[bundle]]
        return [pa] + mid + [pb]
    # Short wire on its own: a small arch
    m = tuple((pa[i] + pb[i]) / 2 for i in range(3))
    h = 3.0 + 0.08 * math.dist(pa, pb)
    return [pa, lift(pa, 2.5), (m[0], m[1], max(pa[2], pb[2]) + h), lift(pb, 2.5), pb]


def length(path):
    return sum(math.dist(a, b) for a, b in zip(path, path[1:]))


def cut_length(path):
    """Wire to cut: the path, 15% slack for bends and the box, 8 mm per end to strip."""
    return int(math.ceil((length(path) * 1.15 + 16) / 5.0) * 5)


# --------------------------------------------------------------------------- output

def model():
    wires = []
    for wid, label, col, legs in WIRES:
        out_legs = []
        for k, (a, b, bn) in enumerate(legs):
            path = leg_path(wid, k, a, b, bn)
            out_legs.append({"from": pretty(a), "to": pretty(b), "bundle": bn or "", "flag": f"{silk(a)} - {silk(b)}",
                             "cut": cut_length(path), "path": [[round(v, 2) for v in p] for p in path],
                             "double": CORE_NAMES[DOUBLED[(wid, k)]] if (wid, k) in DOUBLED else ""})
        wires.append({"id": wid, "label": label, "color": C[col], "core": col, "legs": out_legs})
    parts = {
        "esp": {"c": ESP_C, "pin1y": ESP_PIN1_Y, "xs": ESP_X_SIG, "xo": ESP_X_OTH, "sig": ESP_SIG, "oth": ESP_OTH},
        "disp": {"c": DISP_C, "hx": DISP_HDR_X, "pins": DISP_PINS},
        "amps": {"L": AMP_L, "R": AMP_R, "pins": AMP_PINS},
        "knob": {"c": KNOB_C},
        "points": POINTS,
    }
    return {"wires": wires, "parts": parts, "extra": EXTRA}


# The cable's white cores are all plain white: any white for a single wire; a doubled
# power wire is a whole pair (its solid core + the white twisted with it)
CORE_NAMES = {"or": "orange", "wor": "white", "gr": "green", "wgr": "white", "bl": "blue",
              "wbl": "white", "br": "brown", "wbr": "white", "spk": "speaker wire"}


def checklist_html(m):
    rows = []
    for w in m["wires"]:
        n = len(w["legs"])
        for k, leg in enumerate(w["legs"]):
            first = k == 0
            rows.append(
                "<tr class='%s'>" % ("first" if first else "branch") +
                (f"<td rowspan='{n}' class='id'>{w['id']}</td><td rowspan='{n}' class='lab'>{w['label']}"
                 f"<div class='core'><span class='sw' style='background:{w['color']}'></span>"
                 f"{CORE_NAMES[w['core']]}</div></td>" if first else "") +
                f"<td>{'' if first else '&#x2514; '}{leg['from']}</td><td>{leg['to']}<div class='core'><code>{leg['flag']}</code></div></td>" +
                (f"<td class='num'>2&times;{leg['cut']}<div class='core'>+ {leg['double']}</div></td>" if leg["double"]
                 else f"<td class='num'>{leg['cut']}</td>")
                + "".join("<td class='box'>&#9744;</td>" for _ in range(4)) + "<td class='note'></td></tr>")
    extra = "".join(f"<tr><td class='id'>{a}</td><td>{b}</td><td class='box'>&#9744;</td></tr>"
                    for a, b in m["extra"])
    need = {}
    for w in m["wires"]:
        if w["core"] == "spk":
            continue
        for leg in w["legs"]:
            need[CORE_NAMES[w["core"]]] = need.get(CORE_NAMES[w["core"]], 0) + leg["cut"]
            if leg["double"]:
                need["white"] = need.get("white", 0) + leg["cut"]
    # Four white cores share the white pieces; a pair's own white only goes with it
    worst = max(max(v for k, v in need.items() if k != "white"), need.get("white", 0) / 4)
    totals = (f"<p><b>Cat6 to strip:</b> {sum(need.values()) / 1000:.1f} m of cores; the most-used colour "
              f"needs {worst / 1000:.2f} m, so a <b>{math.ceil(worst / 100 + 3) / 10:.1f} m</b> piece of cable "
              f"covers it with room for mistakes. Per colour: "
              + ", ".join(f"{k} {v / 1000:.2f} m" for k, v in sorted(need.items(), key=lambda x: -x[1]))
              + " (white: any of the four white cores). Speaker wire: the speakers' own leads "
              "(S1 needs ~50 cm, S2 ~30 cm).</p>")
    labels = "".join(
        f"<div class='flag'><b>{w['id']}{'' if k == 0 else '&#x2514;'}</b> {leg['flag']}</div>" * (4 if leg["double"] else 2)
        for w in m["wires"] for k, leg in enumerate(w["legs"]) if w["core"] != "spk")
    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano wiring checklist</title>
<style>
 @page {{ size: A4; margin: 10mm; }}
 body {{ font: 10.5pt/1.25 system-ui, sans-serif; margin: 0; }}
 h1 {{ font-size: 15pt; margin: 0 0 2mm; }} h2 {{ font-size: 12pt; margin: 5mm 0 2mm; }}
 p {{ margin: 1mm 0; }}
 table {{ border-collapse: collapse; width: 100%; table-layout: fixed; }}
 th, td {{ border: 0.3mm solid #444; padding: 1.2mm 1.5mm; vertical-align: middle; }}
 th {{ background: #eee; font-size: 9pt; }}
 tr.first td {{ border-top: 0.7mm solid #000; }}
 td.id {{ font-weight: 700; font-size: 12pt; text-align: center; }}
 td.lab {{ font-family: ui-monospace, monospace; font-size: 9pt; }}
 td.num {{ text-align: right; }}
 td.box {{ text-align: center; font-size: 15pt; }}
 .core {{ font-family: system-ui; font-size: 8.5pt; color: #333; margin-top: 0.8mm; }}
 .sw {{ display: inline-block; width: 3mm; height: 3mm; border: 0.2mm solid #000; margin-right: 1mm; vertical-align: -0.4mm; }}
 tr {{ page-break-inside: avoid; }}
 .flags {{ display: grid; grid-template-columns: repeat(3, 1fr); gap: 0; page-break-before: always; }}
 .flag {{ border: 0.2mm dashed #888; padding: 2mm; font: 9pt ui-monospace, monospace; height: 9mm; }}
</style></head><body>
<h1>Pytanyano v2 wiring: checklist</h1>
<p>One row per wire leg. A wire with branches (&#x2514;) is one cut piece per leg, joined at the
first end of the branch. Cut = length to cut (mm), with slack and 8 mm per end to strip.
All ESP32 joints on its <b>top face</b>. Tick: <b>cut</b> &middot; <b>end 1</b> soldered &middot;
<b>end 2</b> soldered &middot; <b>beep</b>-tested (multimeter). The 3D view: <code>harness.html</code>.
<b>Do B1-B4 (end of the list) first.</b> 2&times; = a whole pair: the solid core and the white
twisted with it, kept together (power). Any other "white" is any white core.</p>
<table><colgroup><col style="width:9mm"><col style="width:42mm"><col style="width:33mm"><col style="width:33mm">
<col style="width:11mm"><col style="width:9mm"><col style="width:10mm"><col style="width:10mm"><col style="width:9mm"><col></colgroup>
<thead><tr><th>#</th><th>Label (tape flag)</th><th>From</th><th>To</th><th>Cut</th>
<th>cut</th><th>end 1</th><th>end 2</th><th>beep</th><th>Notes</th></tr></thead>
<tbody>{''.join(rows)}</tbody></table>
{totals}<h2>Before you start, and also</h2><table><colgroup><col style="width:9mm"><col><col style="width:9mm"></colgroup><tbody>{extra}</tbody></table>
<h2 style="page-break-before: always">Tape flags: one per wire end (cut out, fold around the wire ~2 cm from the end)</h2>
<div class="flags" style="page-break-before: avoid">{labels}</div>
</body></html>
"""


def flags_html(m, back_shift=0.0):
    """One strip per wire end: the two ends' names on two lines, twice, left and right of a
    solid fold line (the cut lines are dotted), so both faces read after it is folded around the wire; 6 mm tall so a
    19 mm tape sticks to itself beyond it. The strips touch, so one cut serves two. The sheet
    is printed twice, the second page mirrored left-right, so printed double-sided (long-edge
    binding) each strip carries the same text on its back. back_shift (mm) compensates a printer
    that lays the back side off the front: positive moves the back page's strips to the right,
    as you look at the back page. Both grids keep 1 mm off the page's content edge."""
    def short(n):                      # ADAPTER_+ -> ADP +, AMPL_BCLK -> AMP L BCLK, DISP_SDI(MOSI) -> DISP_SDI
        n = re.sub(r"\(.*?\)", "", n).replace("ADAPTER_", "ADP ")
        return re.sub(r"^(AMP|SPK)([LR])_", r"\1 \2 ", n)
    ends, flags = [], []
    for w in m["wires"]:
        if w["core"] == "spk":
            continue
        for k, leg in enumerate(w["legs"]):
            a, b = (short(x) for x in leg["flag"].split(" - "))
            ends += [a, b]
            txt = f"<span>{a}<br>{b}</span>"
            flags += [f"<div class='flag'>{txt}<i></i>{txt}</div>"] * (4 if leg["double"] else 2)
    cw = max(len(e) for e in ends)      # every strip the same size: each half as wide as the longest name
    s = back_shift
    per = int((210 - 2 * 10 - 2 - abs(s)) // 31)   # strips per row: A4 less the margins, 1 mm of slack and the shift, 31 mm each
    ml = 1 + max(0.0, -s)                 # the front grid's distance from the content box's left edge
    mr = ml + s                           # the back grid's from its right: the mirror of the front, moved by the shift
    # self-check: one strip per core end; the speaker leads (the speakers' own cables) get none
    legs = [leg for w in m["wires"] if w["core"] != "spk" for leg in w["legs"]]
    cores = len(legs) + sum(1 for leg in legs if leg["double"])
    assert len(flags) == 2 * cores, (len(flags), cores)
    n_all = sum(len(w["legs"]) for w in m["wires"])
    count = (f"{len(flags)} strips: {len(legs)} of the {n_all} pieces ({n_all - len(legs)} speaker leads get none), "
             f"{sum(1 for leg in legs if leg['double'])} of them doubled = {cores} cores, 2 ends each")
    return f"""<!doctype html><html><head><meta charset="utf-8"><title>Pytanyano wire flags</title>
<style>
 @page {{ size: A4; margin: 10mm; }}
 body {{ font: 9pt system-ui, sans-serif; color: #222; margin: 0; }}
 .sheet {{ display: flex; flex-wrap: wrap; gap: 0; align-content: flex-start; width: {per * 31}mm; border-top: 0.15mm dotted #666; margin-left: {ml}mm; }}
 .back {{ page-break-before: always; flex-direction: row-reverse; margin: 0 {mr}mm 0 auto; }}  /* the sheet's other side, mirrored left-right: long-edge duplex */
 /* one fine dotted line between neighbours: each strip draws its right (left on the back) and bottom edge, the first of each row
    its outer edge too, the sheet the top. The 1 mm margins keep the outer edges off the page's content edge, where Chrome
    prints a dotted border as a hairline; front and back are shifted opposite ways, so they still mirror exactly. */
 .flag {{ display: inline-flex; align-items: center; box-sizing: border-box; width: 31mm; height: 6mm; border: 0 dotted #666;
          border-width: 0 0.15mm 0.15mm 0; padding: 0 1.2mm; font: 600 5.5pt/1.15 ui-monospace, "DejaVu Sans Mono", monospace;
          white-space: nowrap; break-inside: avoid; }}
 .flag:nth-child({per}n+1) {{ border-left-width: 0.15mm; }}
 .back .flag {{ border-width: 0 0 0.15mm 0.15mm; }}
 .back .flag:nth-child({per}n+1) {{ border-right-width: 0.15mm; }}
 .flag span {{ display: block; width: {cw}ch; padding-top: 0.45mm; }}  /* the font's descent: centre the glyphs, not the line boxes */
 .flag i {{ display: block; width: 0; height: 6mm; margin: 0 2mm; border-left: 0.15mm solid #666; }}  /* the fold: a solid line, the cuts are dotted */
 .flag b {{ color: #000; }}
</style></head><body>
<!-- {count} -->
<div class="sheet">{"".join(flags)}</div>
<div class="sheet back">{"".join(flags)}</div>
</body></html>"""


def to_pdf(html_path, pdf_path):
    """Print an HTML file to PDF with Chrome, if it is installed."""
    import shutil, subprocess
    chrome = next((c for c in ("google-chrome", "chromium", "chromium-browser") if shutil.which(c)), None)
    if not chrome:
        print(f"no Chrome: {pdf_path} not written")
        return
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--no-pdf-header-footer",
                    f"--print-to-pdf={pdf_path}", "file://" + os.path.abspath(html_path)],
                   check=True, capture_output=True)


def main():
    ap = argparse.ArgumentParser(description="Generate the harness pages (harness, checklist, guide, flags).")
    ap.add_argument("--back-shift", type=float, default=0.0, metavar="MM",
                    help="duplex correction for the flags: how far the printer lays the back page's strips off the "
                         "front's, in mm; positive moves them to the right as you look at the back page (default 0)")
    args = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    m = model()
    with open(os.path.join(OUT, "flags.html"), "w") as f:
        f.write(flags_html(m, args.back_shift))
    print(re.search(r"(\d+ strips: .*?2 ends each)", open(os.path.join(OUT, "flags.html")).read()).group(1))
    to_pdf(os.path.join(OUT, "flags.html"), os.path.join(OUT, "flags.pdf"))
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "view.html")) as f:
        tpl = f.read()
    with open(os.path.join(OUT, "harness.html"), "w") as f:
        f.write(tpl.replace("/*MODEL*/null", json.dumps(m)))
    with open(os.path.join(OUT, "checklist.html"), "w") as f:
        f.write(checklist_html(m))
    import guide
    with open(os.path.join(OUT, "guide.html"), "w") as f:
        f.write(guide.guide_html(m, CORE_NAMES))
    total = sum(leg["cut"] for w in m["wires"] for leg in w["legs"])
    print(f"{len(m['wires'])} wires, {sum(len(w['legs']) for w in m['wires'])} pieces, {total / 10:.0f} cm to cut")


if __name__ == "__main__":
    main()
