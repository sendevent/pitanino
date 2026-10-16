#!/usr/bin/env python3
"""Generates hardware/kicad: the instrument's schematic and its perfboard layout.

The perfboard (7 x 9 cm, 24 x 30 holes, columns A..X, rows 1..30) carries the ESP32
board, both amps, two capacitors and solder landings for the cables (power, display,
volume knob). The tracks are the Cat6 wires: bottom side (B.Cu) unless a wire has to
hop over another one (top side, F.Cu, through a free hole). Each net is routed as a
tree from its ESP32 pin: one wire leaves the pin and splits only at a client pin or a
free hole (a splice), never two wires on one ESP32 pin.

    /usr/bin/python3 tools/kicad/gen.py      (needs KiCad's pcbnew module)

Writes the project, a wiring list (hardware/kicad/wiring.md) and nothing else."""
import heapq, itertools, os, random, uuid

import pcbnew

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "hardware", "kicad")
LIB = "pytanyano"
PRETTY = os.path.join(OUT, LIB + ".pretty")
P = 2.54
COLS, ROWS = 24, 30
ORIGIN = (100.0, 60.0)              # hole A1 on the PCB sheet (mm)
MARGIN_X = (70.0 - (COLS - 1) * P) / 2
MARGIN_Y = (90.0 - (ROWS - 1) * P) / 2


def uid():
    return str(uuid.uuid4())


def col_name(c):
    return "ABCDEFGHIJKLMNOPQRSTUVWX"[c]


def hole_name(c, r):
    return f"{col_name(c)}{r + 1}"


# --------------------------------------------------------------------------- parts

ESP_LEFT = ["3V3", "3V3", "RST", "IO4", "IO5", "IO6", "IO7", "IO15", "IO16", "IO17", "IO18",
            "IO8", "IO3", "IO46", "IO9", "IO10", "IO11", "IO12", "IO13", "IO14", "5V", "GND"]
ESP_RIGHT = ["GND", "TX", "RX", "IO1", "IO2", "IO42", "IO41", "IO40", "IO39", "IO38", "IO37",
             "IO36", "IO35", "IO0", "IO45", "IO48", "IO47", "IO21", "IO20", "IO19", "GND", "GND"]
AMP_PINS = ["LRC", "BCLK", "DIN", "GAIN", "SD", "GND", "VIN"]
DISP_PINS = ["VCC", "GND", "CS", "RESET", "DC", "SDI(MOSI)", "SCK", "LED", "SDO(MISO)",
             "T_CLK", "T_CS", "T_DIN", "T_DO", "T_IRQ"]
# Display cable landing: ordered like the ESP32 pins they come from (fewest crossings)
J_DISP = ["LED", "T_IRQ", "T_CS", "DC", "CS", "MOSI", "SCK", "MISO", "RESET", "VCC", "GND"]
J_KNOB = ["VCC", "OUT", "GND"]
J_PWR = ["5V", "GND"]

# On-board parts: footprint, hole of pad 1, pad positions as (dc, dr) from pad 1
def esp_pads():
    return {str(i + 1): (0, i) for i in range(22)} | {str(i + 23): (10, i) for i in range(22)}

PARTS = {
    "U1": dict(fp="ESP32S3_DevKit", at=(12, 0), pads=esp_pads()),
    # Amps: header row along the bottom edge of each amp board, the board above it
    "U3": dict(fp="MAX98357A_Breakout", at=(0, 11), pads={str(i + 1): (i, 0) for i in range(7)}),
    "U4": dict(fp="MAX98357A_Breakout", at=(0, 20), pads={str(i + 1): (i, 0) for i in range(7)}),
    "J1": dict(fp="Landing_Power", at=(0, 26), pads={"1": (0, 0), "2": (0, 1)}, names=J_PWR, side=1),
    # Cable landings in column K, each hole level with the ESP32 pin it belongs to
    "J3": dict(fp="Landing_Display", at=(10, 1), names=J_DISP, side=-1, ref_at=(-6.0, 22.0),
               pads={str(k + 1): (0, r - 1) for k, r in enumerate((1, 6, 11, 14, 15, 16, 17, 18, 19, 20, 21))}),
    "J4": dict(fp="Landing_Knob", at=(10, 0), names=J_KNOB, side=-1, ref_at=(-6.0, 1.27), pads={"1": (0, 0), "2": (0, 3), "3": (0, 2)}),
    "C1": dict(fp="Capacitor_THT:CP_Radial_D10.0mm_P5.00mm", at=(6, 24), pads={"1": (0, 0), "2": (-2, 0)}, rot=180),
    "C2": dict(fp="Capacitor_THT:CP_Radial_D6.3mm_P2.50mm", at=(8, 24), pads={"1": (0, 0), "2": (1, 0)}),
}


def pin_hole(ref, pad):
    p = PARTS[ref]
    dc, dr = p["pads"][pad]
    return (p["at"][0] + dc, p["at"][1] + dr)


def esp(name, nth=0):
    """ESP32 pad number of a pin by its silkscreen name (nth for 3V3/GND)."""
    names = ESP_LEFT + ESP_RIGHT
    hits = [i + 1 for i, n in enumerate(names) if n == name]
    return ("U1", str(hits[nth]))


def amp(ref, name):
    return (ref, str(AMP_PINS.index(name) + 1))


def jd(name):
    return ("J3", str(J_DISP.index(name) + 1))


# Nets: on-board pins in routing order (the first is the root: the wire starts there)
NETS = {
    "I2S_BCLK": [esp("IO16"), amp("U3", "BCLK"), amp("U4", "BCLK")],
    "I2S_LRCLK": [esp("IO17"), amp("U3", "LRC"), amp("U4", "LRC")],
    "I2S_DIN": [esp("IO18"), amp("U3", "DIN"), amp("U4", "DIN")],
    "TFT_CS": [esp("IO10"), jd("CS")],
    "TFT_DC": [esp("IO9"), jd("DC")],
    "TFT_RST": [esp("IO14"), jd("RESET")],
    "SPI_MOSI": [esp("IO11"), jd("MOSI")],
    "SPI_SCK": [esp("IO12"), jd("SCK")],
    "SPI_MISO": [esp("IO13"), jd("MISO")],
    "TOUCH_CS": [esp("IO8"), jd("T_CS")],
    "TOUCH_IRQ": [esp("IO7"), jd("T_IRQ")],
    "VOLUME": [esp("IO4"), ("J4", "2")],
    "GND_KNOB": [esp("GND", 1), ("J4", "3")],          # the knob's own ground (the GND pin by TX)
    "3V3_KNOB": [esp("3V3", 0), ("J4", "1")],
    "3V3_LED": [esp("3V3", 1), jd("LED")],
    "5V": [("J1", "1"), ("C1", "1"), amp("U4", "VIN"), amp("U3", "VIN"), jd("VCC"), esp("5V"), ("C2", "1")],
    "GND": [("J1", "2"), ("C1", "2"), amp("U4", "GND"), amp("U3", "GND"), amp("U3", "GAIN"), amp("U4", "GAIN"),
            ("C2", "2"), jd("GND"), esp("GND", 0)],
}
POWER = {"5V", "GND"}
# The two 3V3 wires are one net (3V3) electrically; separate keys only to give each its own ESP32 pin
NET_NAME = {"3V3_KNOB": "3V3", "3V3_LED": "3V3", "GND_KNOB": "GND"}

# --------------------------------------------------------------------------- router

W_SIG, W_PWR = 0.4, 0.6
GRID = 2                             # router cells per hole pitch (1.27 mm)
NI, NJ = (COLS - 1) * GRID + 1, (ROWS - 1) * GRID + 1
B, F = 0, 1


def rect_cells(c0, r0, c1, r1):
    return {(i, j) for i in range(NI) for j in range(NJ)
            if c0 <= i / GRID <= c1 and r0 <= j / GRID <= r1}


# The top side is covered where parts sit (no wires under them there)
TOP_BLOCK = (rect_cells(11.4, -1, 22.6, 23.5) | rect_cells(12.4, 23.5, 21.6, 29) |   # ESP32 + USB plugs
             rect_cells(-1, 4.1, 6.75, 11.6) | rect_cells(-1, 13.1, 6.75, 20.6) |    # amps
             rect_cells(3, 22, 7, 26) | rect_cells(7.2, 22.7, 9.8, 25.3))            # C1, C2
# Under the ESP32 board wires are possible but long and hidden: avoid
UNDER_ESP = rect_cells(12.5, 0, 21.5, 23.5)
# Nothing right under the antenna end of the module
ALL_BLOCK = rect_cells(12.5, 0, 21.5, 1.2)


def pad_cells():
    cells = {}
    for ref, p in PARTS.items():
        for pad in p["pads"]:
            c, r = pin_hole(ref, pad)
            cells[(c * GRID, r * GRID)] = (ref, pad)
    return cells


PADS = pad_cells()
PAD_R = {"C1": 1.0, "C2": 0.8}       # stock capacitor pads are bigger than the 1.5 mm holes


def is_hole(i, j):
    return i % GRID == 0 and j % GRID == 0


def blocked_cells():
    """Hard blocks: (i, j, layer) -> net allowed there (pads and the halo of big pads)."""
    owner = {}
    net_of_pad = {}
    for net, pins in NETS.items():
        for ref, pad in pins:
            c, r = pin_hole(ref, pad)
            net_of_pad[(c * GRID, r * GRID)] = net
    for cell, (ref, pad) in PADS.items():
        net = net_of_pad.get(cell, "__nc__")
        cells = [cell]
        if ref in PAD_R:
            cells += [(cell[0] + di, cell[1] + dj) for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1))]
        for c in cells:
            for L in (B, F):
                owner[(c[0], c[1], L)] = net
    return owner


def route_net(net, owner, use, hist, pres):
    """One net as a tree from its root pin. use: cell -> {net: count} of the other nets."""
    pins = NETS[net]
    c, r = pin_hole(*pins[0])
    root = (c * GRID, r * GRID)
    tree = {(root[0], root[1], B), (root[0], root[1], F)}
    segs = []
    for ref, pad in pins[1:]:
        c, r = pin_hole(ref, pad)
        goal = (c * GRID, r * GRID)
        path = search(goal, tree, net, owner, use, hist, pres)
        if path is None:              # boxed in by its own wires: join one of them anywhere
            path = search(goal, tree, net, owner, use, hist, pres, anywhere=True)
        if path is None:
            return None
        tree |= set(path) | {(goal[0], goal[1], B), (goal[0], goal[1], F)}
        segs.append(path)
    return segs


def search(goal, tree, net, owner, use, hist, pres, anywhere=False):
    """From the goal pin back to the net's tree (a pad or a hole of it, never mid-wire).
    Manhattan moves; through a free hole to the other side; bends and the top side
    cost more; cells other nets use cost more each round (negotiated congestion)."""
    targets = set(tree) if anywhere else {t for t in tree if is_hole(t[0], t[1])}
    dist, prev, pq = {}, {}, []
    for L in (B, F):
        st = ((goal[0], goal[1], L), -1)
        dist[st] = 0.0
        heapq.heappush(pq, (0.0, st))

    def enter(n):
        o = owner.get(n)
        if o is not None and o != net:
            return None
        if n in tree and n not in targets:
            return None
        others = sum(k for nn, k in use.get(n, {}).items() if nn != net)
        return (1.0 + hist.get(n, 0.0)) * (1.0 + pres * others)

    while pq:
        d, st = heapq.heappop(pq)
        if d > dist.get(st, 1e18):
            continue
        cell, dr = st
        if cell in targets and cell[:2] != goal:
            path = [cell]
            while st in prev:
                st = prev[st]
                path.append(st[0])
            return path
        i, j, L = cell
        moves = []
        for k, (di, dj) in enumerate(((1, 0), (-1, 0), (0, 1), (0, -1))):
            ni, nj = i + di, j + dj
            if not (0 <= ni < NI and 0 <= nj < NJ):
                continue
            if (ni, nj) in ALL_BLOCK and (ni, nj) not in PADS:
                continue
            if L == F and (ni, nj) in TOP_BLOCK and (ni, nj) not in PADS:
                continue
            c = enter((ni, nj, L))
            if c is None:
                continue
            step = c * (1.0 if L == B else 3.0) * (4.0 if (ni, nj) in UNDER_ESP else 1.0)
            step += 2.0 if dr not in (-1, k) else 0.0
            moves.append((((ni, nj, L), k), step))
        if is_hole(i, j) and (i, j) not in PADS:
            c = enter((i, j, 1 - L))
            if c is not None:
                moves.append((((i, j, 1 - L), -1), 12.0 * c))
        for nst, step in moves:
            nd = d + step
            if nd < dist.get(nst, 1e18):
                dist[nst] = nd
                prev[nst] = st
                heapq.heappush(pq, (nd, nst))
    return None


def path_cells(path):
    """Cells a path takes; a hop through a hole takes the hole on both sides."""
    cells = set(path)
    for (i, j) in hops(path):
        cells |= {(i, j, B), (i, j, F)}
    return cells


def best_routing(rounds=60):
    """Negotiated congestion (PathFinder): every round each net is ripped up and routed
    again, paying more for cells other nets use and for cells that were fought over."""
    owner = blocked_cells()
    order = list(NETS)
    routes, use, hist = {}, {}, {}
    pres = 0.5
    for rnd in range(rounds):
        for net in order:
            for cell in routes.get(net, set()):
                use[cell][net] -= 1
            segs = route_net(net, owner, use, hist, pres)
            if segs is None:
                raise SystemExit(f"routing failed: {net}")
            cells = set().union(*(path_cells(p) for p in segs))
            for cell in cells:
                use.setdefault(cell, {}).setdefault(net, 0)
                use[cell][net] += 1
            routes[net] = cells
            routes[net + "#segs"] = segs
        shared = [c for c, d in use.items() if sum(1 for k in d.values() if k > 0) > 1]
        if not shared:
            width = {n: (W_PWR if n in POWER else W_SIG) for n in order}
            paths = {n: (routes[n + "#segs"], width[n]) for n in order}
            cost = sum(len(p) for segs, _ in paths.values() for p in segs)
            return paths, cost
        for c in shared:
            hist[c] = hist.get(c, 0.0) + 1.0
        pres *= 1.6
    raise SystemExit(f"routing failed: {len(shared)} cells still shared")


# --------------------------------------------------------------------------- footprints

def fp_header(name, descr):
    return [f'(footprint "{name}"', '(version 20241229)', '(generator "pytanyano_gen")',
            '(layer "F.Cu")', f'(descr "{descr}")']


def fp_prop(key, value, x, y, layer, hide=False):
    h = " (hide yes)" if hide else ""
    return (f'(property "{key}" "{value}" (at {x:.3f} {y:.3f} 0) (layer "{layer}"){h} (uuid "{uid()}") '
            f'(effects (font (size 1 1) (thickness 0.15))))')


def fp_rect(x0, y0, x1, y1, layer, w=0.12):
    return (f'(fp_rect (start {x0:.3f} {y0:.3f}) (end {x1:.3f} {y1:.3f}) (stroke (width {w}) (type solid)) '
            f'(fill no) (layer "{layer}") (uuid "{uid()}"))')


def fp_text(text, x, y, layer, size=1.0, rot=0):
    return (f'(fp_text user "{text}" (at {x:.3f} {y:.3f} {rot}) (layer "{layer}") (uuid "{uid()}") '
            f'(effects (font (size {size} {size}) (thickness {size * 0.15:.3f}))))')


def fp_pad(num, x, y, square=False):
    shape = "rect" if square else "circle"
    return (f'(pad "{num}" thru_hole {shape} (at {x:.3f} {y:.3f}) (size 1.5 1.5) (drill 0.9) '
            f'(layers "*.Cu" "*.Mask") (uuid "{uid()}"))')


def write_fp(name, lines):
    with open(os.path.join(PRETTY, name + ".kicad_mod"), "w") as f:
        f.write("\n".join(lines + [")"]) + "\n")


def footprints():
    os.makedirs(PRETTY, exist_ok=True)
    # ESP32-S3 board (YD-ESP32-S3 / Sixspan S3-N16R8 clone): 2 x 22 pins, rows 25.4 mm apart
    L = fp_header("ESP32S3_DevKit", "ESP32-S3 N16R8 dev board (YD-ESP32-S3 style), 2x22 pins, 25.4 mm rows; "
                  "the module's antenna end must overhang the perfboard (no copper under it)")
    L += [fp_prop("Reference", "REF**", 12.7, 30, "F.SilkS"), fp_prop("Value", "ESP32S3_DevKit", 12.7, 33, "F.Fab")]
    L += [fp_rect(-1.3, -1.5, 26.7, 60.2, "F.SilkS"), fp_rect(-1.55, -8.0, 26.95, 60.45, "F.CrtYd", 0.05),
          fp_rect(2.9, -7.4, 21.6, 17.0, "F.Fab"), fp_rect(2.9, -7.4, 21.6, -1.0, "F.SilkS"),
          fp_text("ANTENNA: no copper below", 12.25, -4.2, "F.SilkS", 0.9),
          fp_rect(1.5, 54.0, 9.5, 60.2, "F.SilkS"), fp_rect(13.5, 54.0, 21.5, 60.2, "F.SilkS"),
          fp_text("USB plugs: keep free", 12.7, 61.6, "F.SilkS", 0.8)]
    for i, n in enumerate(ESP_LEFT):
        L.append(fp_pad(i + 1, 0, i * P, square=(i == 0)))
        L.append(fp_text(n, 2.6, i * P, "F.SilkS", 0.8))
    for i, n in enumerate(ESP_RIGHT):
        L.append(fp_pad(i + 23, 25.4, i * P))
        L.append(fp_text(n, 22.6, i * P, "F.SilkS", 0.8))
    # The board joins its two 3V3 pins and its four GND pins
    L.append('(jumper_pad_groups ("1" "2") ("22" "23" "43" "44"))')
    write_fp("ESP32S3_DevKit", L)
    # MAX98357A breakout: header along the bottom edge, speaker terminal at the top
    L = fp_header("MAX98357A_Breakout", "MAX98357A I2S amp breakout (19 x 19 mm), header pins LRC..VIN; "
                  "terminal block (speaker) at the far edge")
    L += [fp_prop("Reference", "REF**", 7.62, -9, "F.SilkS"), fp_prop("Value", "MAX98357A", 7.62, -6, "F.Fab"),
          fp_rect(-1.88, -17.5, 17.12, 1.5, "F.SilkS"), fp_rect(-2.1, -17.75, 17.35, 1.75, "F.CrtYd", 0.05),
          fp_rect(2.5, -17.5, 12.7, -11.5, "F.SilkS"), fp_text("SPK + / -", 7.62, -14.5, "F.SilkS", 0.9)]
    # The speaker terminal sits on the amp board, not in the perfboard: two marker pads
    # (no hole) only so the schematic's OUT+/OUT- pins have somewhere to go
    for num, x in (("8", 5.1), ("9", 10.1)):
        L.append(f'(pad "{num}" smd rect (at {x:.3f} -14.5) (size 2 2) (layers "F.Cu") (uuid "{uid()}"))')
    for i, n in enumerate(AMP_PINS):
        L.append(fp_pad(i + 1, i * P, 0, square=(i == 0)))
        L.append(f'(fp_text user "{n}" (at {i * P:.3f} -1.3 90) (layer "F.SilkS") (uuid "{uid()}") '
                 f'(effects (font (size 0.8 0.8) (thickness 0.12)) (justify left)))')
    write_fp("MAX98357A_Breakout", L)
    # Solder landings for cables (holes where a cable's wires are soldered)
    for ref in ("J1", "J3", "J4"):
        p = PARTS[ref]
        L = fp_header(p["fp"], f"perfboard holes where the {VALUES[ref].lower()} wires are soldered")
        rx, ry = p.get("ref_at", (0, -2.0))
        L += [fp_prop("Reference", "REF**", rx, ry, "F.SilkS"), fp_prop("Value", p["fp"], 0, -4, "F.Fab", hide=True)]
        for k, pn in enumerate(p["names"]):
            dc, dr = p["pads"][str(k + 1)]
            x, y = dc * P, dr * P
            L.append(fp_pad(k + 1, x, y, square=(k == 0)))
            just = "left" if p["side"] > 0 else "right"
            L.append(f'(fp_text user "{pn}" (at {x + 1.2 * p["side"]:.3f} {y:.3f} 0) (layer "F.SilkS") (uuid "{uid()}") '
                     f'(effects (font (size 0.8 0.8) (thickness 0.12)) (justify {just})))')
        write_fp(p["fp"], L)


# --------------------------------------------------------------------------- PCB

def mm(x, y):
    return pcbnew.VECTOR2I_MM(x, y)


def hole_mm(c, r):
    return ORIGIN[0] + c * P, ORIGIN[1] + r * P


def cell_mm(i, j):
    return ORIGIN[0] + i * P / GRID, ORIGIN[1] + j * P / GRID


def build_pcb(paths, sym_uuids):
    board = pcbnew.BOARD()
    ds = board.GetDesignSettings()
    ds.m_MinClearance = pcbnew.FromMM(0.2)
    # Nets exactly as the schematic names them (so "Update PCB" and DRC parity agree)
    nets, pad_net = {}, {}
    for (ref, pin), name in sch_netlist().items():
        if name not in nets:
            ni = pcbnew.NETINFO_ITEM(board, name)
            board.Add(ni)
            nets[name] = ni
        pad_net[(ref, pin)] = nets[name]
    nets |= {key: nets["/" + NET_NAME.get(key, key)] for key in NETS}
    for ref, p in PARTS.items():
        lib, name = (p["fp"].split(":") if ":" in p["fp"] else (LIB, p["fp"]))
        path = PRETTY if lib == LIB else os.path.join("/usr/share/kicad/footprints", lib + ".pretty")
        fp = pcbnew.FootprintLoad(path, name)
        fp.SetFPID(pcbnew.LIB_ID(lib, name))
        fp.SetReference(ref)
        fp.SetValue(VALUES[ref])
        x, y = hole_mm(*p["at"])
        fp.SetPosition(mm(x, y))
        if p.get("rot"):
            fp.SetOrientationDegrees(p["rot"])
        fp.SetPath(pcbnew.KIID_PATH("/" + sym_uuids[ref]))
        board.Add(fp)
        for pad in fp.Pads():
            n = pad_net.get((ref, pad.GetNumber()))
            if n:
                pad.SetNet(n)
    # Board edge: the 7 x 9 cm perfboard
    x0, y0 = ORIGIN[0] - MARGIN_X, ORIGIN[1] - MARGIN_Y
    x1, y1 = x0 + 70.0, y0 + 90.0
    for a, b in (((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0))):
        s = pcbnew.PCB_SHAPE(board)
        s.SetShape(pcbnew.SHAPE_T_SEGMENT)
        s.SetStart(mm(*a))
        s.SetEnd(mm(*b))
        s.SetLayer(pcbnew.Edge_Cuts)
        s.SetWidth(pcbnew.FromMM(0.1))
        board.Add(s)
    # The perfboard's holes (drawing only) and the column / row names
    for c in range(COLS):
        for r in range(ROWS):
            s = pcbnew.PCB_SHAPE(board)
            s.SetShape(pcbnew.SHAPE_T_CIRCLE)
            x, y = hole_mm(c, r)
            s.SetCenter(mm(x, y))
            s.SetEnd(mm(x + 0.5, y))
            s.SetLayer(pcbnew.Dwgs_User)
            s.SetWidth(pcbnew.FromMM(0.05))
            board.Add(s)
    for c in range(COLS):
        add_text(board, col_name(c), *hole_mm(c, -1.6), 0.9)
        add_text(board, col_name(c), *hole_mm(c, ROWS - 1 + 1.6), 0.9)
    for r in range(ROWS):
        add_text(board, str(r + 1), *hole_mm(-1.5, r), 0.9)
        add_text(board, str(r + 1), *hole_mm(COLS - 1 + 1.5, r), 0.9)
    # Wires
    for key, (segs, width) in paths.items():
        net = nets[key]
        for path in segs:
            for (a, b, L) in runs(path):
                t = pcbnew.PCB_TRACK(board)
                t.SetStart(mm(*cell_mm(*a)))
                t.SetEnd(mm(*cell_mm(*b)))
                t.SetWidth(pcbnew.FromMM(width))
                t.SetLayer(pcbnew.B_Cu if L == B else pcbnew.F_Cu)
                t.SetNet(net)
                board.Add(t)
            for (i, j) in hops(path):
                v = pcbnew.PCB_VIA(board)
                v.SetPosition(mm(*cell_mm(i, j)))
                v.SetDrill(pcbnew.FromMM(0.9))
                v.SetWidth(pcbnew.FromMM(1.5))
                v.SetNet(net)
                board.Add(v)
    pcbnew.SaveBoard(os.path.join(OUT, "pytanyano.kicad_pcb"), board)


def sch_netlist():
    """(ref, pin) -> net name, from KiCad's own netlist of the schematic."""
    import re, subprocess, tempfile
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "n.net")
        subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadsexpr", "-o", out,
                        os.path.join(OUT, "pytanyano.kicad_sch")], check=True, capture_output=True)
        text = open(out).read()
    res = {}
    for net in find_lists(parse_sexpr(text), "net"):
        name = next(x[1] for x in net if isinstance(x, list) and x[0] == "name")
        for node in (x for x in net if isinstance(x, list) and x[0] == "node"):
            f = {x[0]: x[1] for x in node if isinstance(x, list) and len(x) > 1}
            res[(f["ref"], f["pin"])] = name
    return res


def parse_sexpr(text):
    import re
    stack, cur = [], []
    for tok in re.findall(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()]+', text):
        if tok == "(":
            stack.append(cur)
            cur = []
        elif tok == ")":
            done = cur
            cur = stack.pop()
            cur.append(done)
        else:
            cur.append(tok[1:-1] if tok.startswith('"') else tok)
    return cur


def find_lists(tree, head):
    for x in tree:
        if isinstance(x, list):
            if x and x[0] == head:
                yield x
            else:
                yield from find_lists(x, head)


def add_text(board, text, x, y, size):
    t = pcbnew.PCB_TEXT(board)
    t.SetText(text)
    t.SetPosition(mm(x, y))
    t.SetLayer(pcbnew.Dwgs_User)
    t.SetTextSize(pcbnew.VECTOR2I_MM(size, size))
    t.SetTextThickness(pcbnew.FromMM(size * 0.15))
    board.Add(t)


def runs(path):
    """A cell path -> straight runs (start, end, layer)."""
    out = []
    k = 0
    while k < len(path) - 1:
        a = path[k]
        if a[2] != path[k + 1][2]:
            k += 1
            continue
        d = (path[k + 1][0] - a[0], path[k + 1][1] - a[1])
        m = k + 1
        while (m + 1 < len(path) and path[m + 1][2] == a[2] and
               (path[m + 1][0] - path[m][0], path[m + 1][1] - path[m][1]) == d):
            m += 1
        out.append(((a[0], a[1]), (path[m][0], path[m][1]), a[2]))
        k = m
    return out


def hops(path):
    return [(path[k][0], path[k][1]) for k in range(len(path) - 1) if path[k][2] != path[k + 1][2]]


# --------------------------------------------------------------------------- schematic

VALUES = {"U1": "ESP32-S3 N16R8 board", "U2": "ILI9341 2.8 inch TFT + XPT2046", "U3": "MAX98357A (left)",
          "U4": "MAX98357A (right)", "J1": "Power in", "J2": "Adapter 5V 2A", "J3": "Display cable",
          "J4": "Knob cable", "RV1": "Volume knob module", "SW1": "Power switch", "LS1": "Speaker L",
          "LS2": "Speaker R", "C1": "1000uF 10V", "C2": "220uF 10V"}


class Sym:
    """A schematic symbol: a box with pins on the left/right (passive)."""

    def __init__(self, name, left, right, width=20.32, fp="", ref="U", top=None, bottom=None, jumpers=""):
        self.name, self.left, self.right, self.width, self.fp, self.ref = name, left, right, width, fp, ref
        self.jumpers = jumpers
        self.top, self.bottom = top or [], bottom or []
        n = max(len(left), len(right), 1)
        self.height = (n + 1) * P

    def pins(self):
        """(number, name, x, y, angle) in symbol coordinates (y up), connection points."""
        out = []
        top = self.height / 2
        for k, (num, name) in enumerate(self.left):
            out.append((num, name, -self.width / 2 - P, top - (k + 1) * P, 0))
        for k, (num, name) in enumerate(self.right):
            out.append((num, name, self.width / 2 + P, top - (k + 1) * P, 180))
        return out

    def lib(self):
        h = self.height / 2
        pins = "\n".join(
            f'(pin passive line (at {x:.2f} {y:.2f} {a}) (length 2.54) (name "{name}" (effects (font (size 1.27 1.27)))) '
            f'(number "{num}" (effects (font (size 1.27 1.27)))))' for num, name, x, y, a in self.pins())
        return f'''(symbol "{LIB}:{self.name}" (pin_names (offset 1.016)) (exclude_from_sim no) (in_bom yes) (on_board yes){self.jumpers}
  (property "Reference" "{self.ref}" (at 0 {h + 1.27:.2f} 0) (effects (font (size 1.27 1.27))))
  (property "Value" "{self.name}" (at 0 {-h - 1.27:.2f} 0) (effects (font (size 1.27 1.27))))
  (property "Footprint" "{self.fp}" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
  (property "Datasheet" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
  (property "Description" "" (at 0 0 0) (effects (font (size 1.27 1.27)) (hide yes)))
  (symbol "{self.name}_0_1" (rectangle (start {-self.width / 2:.2f} {h:.2f}) (end {self.width / 2:.2f} {-h:.2f})
    (stroke (width 0.254) (type default)) (fill (type background))))
  (symbol "{self.name}_1_1"
{pins}
  )
)'''


def numbered(names, start=1):
    return [(str(i + start), n) for i, n in enumerate(names)]


SYMS = {
    "U1": Sym("ESP32S3_DevKit", numbered(ESP_LEFT), numbered(ESP_RIGHT, 23), width=22.86, fp=f"{LIB}:ESP32S3_DevKit",
               jumpers=' (jumper_pin_groups ("1" "2") ("22" "23" "43" "44"))'),
    "U2": Sym("ILI9341_Module", numbered(DISP_PINS), [], width=20.32),
    "U3": Sym("MAX98357A", numbered(AMP_PINS), [("8", "OUT+"), ("9", "OUT-")], width=15.24, fp=f"{LIB}:MAX98357A_Breakout"),
    "U4": Sym("MAX98357A", numbered(AMP_PINS), [("8", "OUT+"), ("9", "OUT-")], width=15.24, fp=f"{LIB}:MAX98357A_Breakout"),
    "J1": Sym("Landing_2", [], numbered(J_PWR), width=10.16, fp=f"{LIB}:Landing_Power", ref="J"),
    "J2": Sym("Adapter_5V", [], [("1", "+5V"), ("2", "GND")], width=12.7, ref="J"),
    "SW1": Sym("Switch", [("1", "A")], [("2", "B")], width=7.62, ref="SW"),
    "J3": Sym("Landing_11", numbered(J_DISP), [], width=10.16, fp=f"{LIB}:Landing_Display", ref="J"),
    "J4": Sym("Landing_3", numbered(J_KNOB), [], width=10.16, fp=f"{LIB}:Landing_Knob", ref="J"),
    "RV1": Sym("Pot_Module", [], [("1", "VCC"), ("2", "OUT"), ("3", "GND")], width=12.7, ref="RV"),
    "LS1": Sym("Speaker", [("1", "+"), ("2", "-")], [], width=7.62, ref="LS"),
    "LS2": Sym("Speaker", [("1", "+"), ("2", "-")], [], width=7.62, ref="LS"),
    "C1": Sym("CP", [("1", "+")], [("2", "-")], width=5.08, fp="Capacitor_THT:CP_Radial_D10.0mm_P5.00mm", ref="C"),
    "C2": Sym("CP", [("1", "+")], [("2", "-")], width=5.08, fp="Capacitor_THT:CP_Radial_D6.3mm_P2.50mm", ref="C"),
}
OFF_BOARD = {"U2", "J2", "SW1", "RV1", "LS1", "LS2"}

# Schematic-only connections (cables and off-board parts): (ref, pin) -> net
SCH_NETS = {
    ("U1", "43"): "GND", ("U1", "44"): "GND",   # the board's other GND pins
    ("J2", "1"): "5V_RAW", ("SW1", "1"): "5V_RAW", ("SW1", "2"): "5V", ("J2", "2"): "GND",
    ("U2", "1"): "5V", ("U2", "2"): "GND", ("U2", "3"): "TFT_CS", ("U2", "4"): "TFT_RST", ("U2", "5"): "TFT_DC",
    ("U2", "6"): "SPI_MOSI", ("U2", "7"): "SPI_SCK", ("U2", "8"): "3V3", ("U2", "9"): "SPI_MISO",
    ("U2", "10"): "SPI_SCK", ("U2", "11"): "TOUCH_CS", ("U2", "12"): "SPI_MOSI", ("U2", "13"): "SPI_MISO",
    ("U2", "14"): "TOUCH_IRQ",
    ("RV1", "1"): "3V3", ("RV1", "2"): "VOLUME", ("RV1", "3"): "GND",
    ("U3", "8"): "SPK_L+", ("U3", "9"): "SPK_L-", ("LS1", "1"): "SPK_L+", ("LS1", "2"): "SPK_L-",
    ("U4", "8"): "SPK_R+", ("U4", "9"): "SPK_R-", ("LS2", "1"): "SPK_R+", ("LS2", "2"): "SPK_R-",
}

PLACE = {"U1": (180, 110), "U2": (300, 175), "U3": (80, 70), "U4": (80, 140), "J1": (60, 210),
         "J2": (25, 210), "SW1": (40, 225), "J3": (250, 175), "J4": (250, 60), "RV1": (300, 60),
         "LS1": (135, 70), "LS2": (135, 140), "C1": (60, 240), "C2": (100, 240)}


def sch_nets():
    nets = dict(SCH_NETS)
    for key, pins in NETS.items():
        for ref, pad in pins:
            nets[(ref, pad)] = NET_NAME.get(key, key)
    return nets


def build_sch(sym_uuids):
    root = uid()
    nets = sch_nets()
    libs = {}
    for ref, s in SYMS.items():
        libs[s.name] = s.lib()
    items = []
    for ref, s in SYMS.items():
        X, Y = (round(v / P) * P for v in PLACE[ref])
        u = sym_uuids[ref]
        h = s.height / 2
        onb = "no" if ref in OFF_BOARD else "yes"
        pin_uuids = "\n".join(f'(pin "{num}" (uuid "{uid()}"))' for num, *_ in s.pins())
        items.append(f'''(symbol (lib_id "{LIB}:{s.name}") (at {X:.2f} {Y:.2f} 0) (unit 1) (exclude_from_sim no) (in_bom yes) (on_board {onb}) (dnp no) (uuid "{u}")
  (property "Reference" "{ref}" (at {X:.2f} {Y - h - 1.27:.2f} 0) (effects (font (size 1.27 1.27))))
  (property "Value" "{VALUES[ref]}" (at {X:.2f} {Y + h + 1.27:.2f} 0) (effects (font (size 1.27 1.27))))
  (property "Footprint" "{s.fp}" (at {X:.2f} {Y:.2f} 0) (effects (font (size 1.27 1.27)) (hide yes)))
  (property "Datasheet" "" (at {X:.2f} {Y:.2f} 0) (effects (font (size 1.27 1.27)) (hide yes)))
  (property "Description" "" (at {X:.2f} {Y:.2f} 0) (effects (font (size 1.27 1.27)) (hide yes)))
{pin_uuids}
  (instances (project "pytanyano" (path "/{root}" (reference "{ref}") (unit 1))))
)''')
        for num, name, x, y, a in s.pins():
            px, py = X + x, Y - y
            net = nets.get((ref, num))
            if net is None:
                items.append(f'(no_connect (at {px:.2f} {py:.2f}) (uuid "{uid()}"))')
                continue
            dx = -P if a == 0 else P
            ex = px + dx
            items.append(f'(wire (pts (xy {px:.2f} {py:.2f}) (xy {ex:.2f} {py:.2f})) (stroke (width 0) (type default)) (uuid "{uid()}"))')
            ang, just = (180, "right") if a == 0 else (0, "left")
            items.append(f'(label "{net}" (at {ex:.2f} {py:.2f} {ang}) (effects (font (size 1.27 1.27)) (justify {just} bottom)) (uuid "{uid()}"))')
    notes = [
        "Pytanyano: ESP32-S3 + ILI9341 display + 2x MAX98357A + volume knob, on a 7x9 cm perfboard (see the PCB for the wire layout).",
        "Amps: GAIN tied to GND = 12 dB (+3 dB over open). SD open = both amps play (L+R)/2. Speaker + to amp +, both speakers the same polarity.",
        "Display module: VCC on 5 V (its own 3.3 V regulator; the module's own jumper J1 stays open), LED on 3V3. At the display end of its cable: SDI+T_DIN, SCK+T_CLK, SDO+T_DO joined.",
        "C1 at the amps, C2 at the ESP32's 5V pin: stripe (-) to GND.",
    ]
    for k, t in enumerate(notes):
        items.append(f'(text "{t}" (exclude_from_sim no) (at 20 {265 + k * 5} 0) (effects (font (size 1.8 1.8)) (justify left bottom)) (uuid "{uid()}"))')
    body = "\n".join(items)
    lib_body = "\n".join(libs.values())
    text = f'''(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid "{root}") (paper "A3")
(title_block (title "Pytanyano") (comment 1 "generated by tools/kicad/gen.py"))
(lib_symbols
{lib_body}
)
{body}
(sheet_instances (path "/" (page "1")))
)
'''
    with open(os.path.join(OUT, "pytanyano.kicad_sch"), "w") as f:
        f.write(text)
    # The same symbols as a project library
    with open(os.path.join(OUT, LIB + ".kicad_sym"), "w") as f:
        f.write('(kicad_symbol_lib (version 20241209) (generator "pytanyano_gen")\n')
        for s in {s.name: s for s in SYMS.values()}.values():
            f.write(s.lib().replace(f'(symbol "{LIB}:', '(symbol "', 1) + "\n")
        f.write(")\n")


def project_files():
    with open(os.path.join(OUT, "sym-lib-table"), "w") as f:
        f.write(f'(sym_lib_table (version 7)\n  (lib (name "{LIB}")(type "KiCad")(uri "${{KIPRJMOD}}/{LIB}.kicad_sym")(options "")(descr ""))\n)\n')
    with open(os.path.join(OUT, "fp-lib-table"), "w") as f:
        f.write(f'(fp_lib_table (version 7)\n  (lib (name "{LIB}")(type "KiCad")(uri "${{KIPRJMOD}}/{LIB}.pretty")(options "")(descr ""))\n'
                '  (lib (name "Capacitor_THT")(type "KiCad")(uri "${KICAD10_FOOTPRINT_DIR}/Capacitor_THT.pretty")(options "")(descr ""))\n)\n')
    pro = os.path.join(OUT, "pytanyano.kicad_pro")
    if not os.path.exists(pro):
        with open(pro, "w") as f:
            f.write('{"meta": {"filename": "pytanyano.kicad_pro", "version": 1}}\n')


# --------------------------------------------------------------------------- wiring list

def wires_of(segs):
    """A net's routed cells -> wires: chains between nodes (pins, splices, hops, ends).
    Returns [(node_a, node_b, cells, layer, mid_splice)]."""
    adj = {}
    for path in segs:
        for a, b in zip(path, path[1:]):
            adj.setdefault(a, set()).add(b)
            adj.setdefault(b, set()).add(a)
    nodes = set()
    for c, nb in adj.items():
        flat = [n for n in nb if n[2] == c[2]]
        hop = any(n[2] != c[2] for n in nb)
        if (c[0], c[1]) in PADS or len(flat) != 2 or hop:
            nodes.add(c)
    wires, seen = [], set()
    for n0 in nodes:
        for n1 in adj[n0]:
            if n1[2] != n0[2] or (n0, n1) in seen:
                continue
            chain = [n0, n1]
            while chain[-1] not in nodes:
                nxt = [n for n in adj[chain[-1]] if n != chain[-2] and n[2] == chain[-1][2]]
                chain.append(nxt[0])
            seen |= {(chain[k], chain[k + 1]) for k in range(len(chain) - 1)}
            seen |= {(chain[k + 1], chain[k]) for k in range(len(chain) - 1)}
            ends = [chain[0], chain[-1]]
            mid = [e for e in ends if not is_hole(e[0], e[1])]
            wires.append((chain[0], chain[-1], chain, chain[0][2], bool(mid)))
    return wires


def wiring_md(paths):
    lines = ["# Perfboard wiring (generated by tools/kicad/gen.py)", "",
             "7 x 9 cm perfboard, 24 x 30 holes, seen from the **top** (parts side): columns A..X",
             "left to right, rows 1..30 top to bottom, the ESP32's antenna end at the top edge",
             "(over the bare margin: no copper, no wires under it). The picture is",
             "`pytanyano-wiring.pdf`; KiCad's PCB view shows the same (bottom side blue, top red).", "",
             "Wires: Cat6 cores (24 AWG solid), on the **bottom** side unless marked *top*. A",
             "hole named as an end with no part pin in it is a **splice**: every wire end listed",
             "there is soldered into that one hole. A *top* wire passes through its end holes",
             "to the top side and back. Lengths include ~5 mm at each end to bend into the hole.",
             "Power wires (5V, GND): two cores twisted together, or one doubled.", ""]
    lines += ["## Parts", "", "| Part | Holes | Note |", "|---|---|---|"]
    notes = {"U1": "ESP32 board: pins in M1..M22 (3V3 at M1) and W1..W22; USB-C ports at the bottom, antenna end over the top edge",
             "U3": "amp L: header pins LRC..VIN left to right, the amp board above its header row (speaker terminal up)",
             "U4": "amp R: the same way",
             "J1": "adapter cable, after the switch: 5V, GND",
             "J3": "display cable, each hole level with its ESP32 pin",
             "J4": "knob cable: VCC (3V3), GND, OUT",
             "C1": "1000 uF 10 V: + (long leg) in the square pad, stripe (-) in the round one",
             "C2": "220 uF 10 V: the same"}
    for ref, p in PARTS.items():
        hs = [(pad, pin_hole(ref, pad)) for pad in p["pads"]]
        if ref == "U1":
            span = "M1..M22, W1..W22"
        elif ref in ("C1", "C2"):
            span = f"+ {hole_name(*pin_hole(ref, '1'))}, - {hole_name(*pin_hole(ref, '2'))}"
        elif ref in ("J1", "J3", "J4"):
            span = ", ".join(f"{pin_name(ref, pad)} {hole_name(*h)}" for pad, h in hs)
        else:
            span = f"{hole_name(*hs[0][1])}..{hole_name(*hs[-1][1])}"
        lines.append(f"| {ref} | {span} | {notes.get(ref, '')} |")
    lines += ["", "## Wires", "", "| Signal | From | To | Side | Cut (mm) |", "|---|---|---|---|---|"]
    pin_label = {}
    for key, pins in NETS.items():
        for ref, pad in pins:
            pin_label[pin_hole(ref, pad)] = f"{ref} {pin_name(ref, pad)}"
    total, mids = 0, 0
    for key, (segs, width) in paths.items():
        name = NET_NAME.get(key, key)
        hopset = {h for path in segs for h in hops(path)}
        for a, b, chain, L, mid in wires_of(segs):
            length = (len(chain) - 1) * P / GRID + 10
            total += length
            mids += mid
            ea, eb = end_name(a, pin_label, hopset), end_name(b, pin_label, hopset)
            if eb < ea and "(" not in ea:
                ea, eb = eb, ea
            lines.append(f"| {name} | {ea} | {eb} | {'*top*' if L == F else 'bottom'} | {length:.0f} |"
                         + (" mid-wire splice!" if mid else ""))
    lines += ["", f"Total wire: about {total / 10:.0f} cm of Cat6 cores."]
    if mids:
        lines.append(f"{mids} branch(es) join a wire between holes: strip a few mm of that wire there.")
    with open(os.path.join(OUT, "wiring.md"), "w") as f:
        f.write("\n".join(lines) + "\n")


def end_name(cell, pin_label, hopset):
    i, j = cell[0], cell[1]
    if is_hole(i, j):
        h = (i // GRID, j // GRID)
        lab = pin_label.get(h)
        if lab:
            return f"{hole_name(*h)} ({lab})"
        return f"{hole_name(*h)} " + ("(through)" if (i, j) in hopset else "splice")
    return f"near {hole_name(i // GRID, j // GRID)}"


def pin_name(ref, pad):
    if ref == "U1":
        k = int(pad) - 1
        return (ESP_LEFT + ESP_RIGHT)[k]
    if ref in ("U3", "U4"):
        return AMP_PINS[int(pad) - 1]
    if ref == "J3":
        return J_DISP[int(pad) - 1]
    if ref == "J4":
        return J_KNOB[int(pad) - 1]
    if ref == "J1":
        return J_PWR[int(pad) - 1]
    return "+" if pad == "1" else "-"


def main():
    os.makedirs(OUT, exist_ok=True)
    footprints()
    project_files()
    sym_uuids = {ref: uid() for ref in SYMS}
    paths, cost = best_routing()
    if paths is None:
        raise SystemExit("routing failed")
    nvia = sum(len(hops(p)) for segs, _ in paths.values() for p in segs)
    ntop = sum(1 for segs, _ in paths.values() for p in segs for (_, _, L) in runs(p) if L == F)
    print(f"routed: cost {cost:.0f}, {nvia} hops through holes, {ntop} top-side runs")
    build_sch(sym_uuids)
    build_pcb(paths, sym_uuids)
    wiring_md(paths)
    export_pdfs()


def export_pdfs():
    """The wiring picture and the schematic as PDFs (what to print for the bench)."""
    import subprocess
    pcb, sch = (os.path.join(OUT, "pytanyano." + e) for e in ("kicad_pcb", "kicad_sch"))
    subprocess.run(["kicad-cli", "pcb", "export", "pdf", "--mode-single", "--scale", "2", "-l",
                    "F.Cu,B.Cu,F.Silkscreen,Edge.Cuts,User.Drawings", "-o",
                    os.path.join(OUT, "pytanyano-wiring.pdf"), pcb], check=True, capture_output=True)
    subprocess.run(["kicad-cli", "sch", "export", "pdf", "-o", os.path.join(OUT, "pytanyano-schematic.pdf"), sch],
                   check=True, capture_output=True)


if __name__ == "__main__":
    main()
