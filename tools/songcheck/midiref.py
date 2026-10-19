#!/usr/bin/env python3
"""Reference MIDI files: look inside them, and turn one line of one into ABC.

  midiref.py tracks REF.mid                      tracks/channels: name, instrument, notes,
                                                 range, the bar of the first note
  midiref.py show REF.mid TRACK[:CH] BARS        the notes of that part, bar by bar
  midiref.py abc REF.mid TRACK[:CH] BARS         the part (top note at each onset) as ABC
        [--grid 16] [--transpose N] [--key K] [--title T] [--bass] [--tempo Q]
        [--meter 4/4] [--unit 16]

Bars are counted from 1 at the file's first bar line (the time signature in force at
tick 0). A part is "track" or "track:channel". The ABC is quantized to the grid (16 =
sixteenths; 12 = eighth-note triplets) and written with explicit accidentals.
"""
import argparse
import struct
import sys
from fractions import Fraction

GM = ["Ac.Grand", "BrightPiano", "E.Grand", "HonkyTonk", "E.Piano1", "E.Piano2", "Harpsichord", "Clavi",
      "Celesta", "Glockenspiel", "MusicBox", "Vibraphone", "Marimba", "Xylophone", "TubularBells", "Dulcimer",
      "DrawbarOrgan", "PercOrgan", "RockOrgan", "ChurchOrgan", "ReedOrgan", "Accordion", "Harmonica", "TangoAcc",
      "NylonGtr", "SteelGtr", "JazzGtr", "CleanGtr", "MutedGtr", "OverdriveGtr", "DistortionGtr", "GtrHarmonics",
      "AcBass", "FingerBass", "PickBass", "Fretless", "SlapBass1", "SlapBass2", "SynthBass1", "SynthBass2",
      "Violin", "Viola", "Cello", "Contrabass", "TremoloStr", "PizzStr", "Harp", "Timpani",
      "Strings1", "Strings2", "SynStr1", "SynStr2", "ChoirAahs", "VoiceOohs", "SynthVoice", "OrchHit",
      "Trumpet", "Trombone", "Tuba", "MutedTpt", "FrenchHorn", "Brass", "SynBrass1", "SynBrass2",
      "SopSax", "AltoSax", "TenorSax", "BariSax", "Oboe", "EnglishHorn", "Bassoon", "Clarinet",
      "Piccolo", "Flute", "Recorder", "PanFlute", "BlownBottle", "Shakuhachi", "Whistle", "Ocarina",
      "SquareLead", "SawLead", "CalliopeLead", "ChiffLead", "CharangLead", "VoiceLead", "FifthsLead", "Bass+Lead",
      "NewAgePad", "WarmPad", "PolySynth", "ChoirPad", "BowedPad", "MetalPad", "HaloPad", "SweepPad",
      "Rain", "Soundtrack", "Crystal", "Atmosphere", "Brightness", "Goblins", "Echoes", "SciFi",
      "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai",
      "TinkleBell", "Agogo", "SteelDrums", "Woodblock", "TaikoDrum", "MelodicTom", "SynthDrum", "ReverseCym",
      "FretNoise", "BreathNoise", "Seashore", "BirdTweet", "Telephone", "Helicopter", "Applause", "Gunshot"]
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def pname(p):
    return f"{NAMES[p % 12]}{p // 12 - 1}"


class Midi:
    def __init__(self, path):
        data = open(path, "rb").read()
        if data[:4] == b"RIFF":                        # RMID wrapper
            data = data[data.index(b"MThd"):]
        assert data[:4] == b"MThd", "not a MIDI file"
        _, self.fmt, ntr, self.ppq = struct.unpack(">IHHH", data[4:14])
        self.tempo = 500000
        self.ts = (4, 4)
        self.key = None
        self.tracks = []                               # [{name, notes:[(tick,dur,pitch,vel,ch)], progs}]
        pos = 14
        tempo_set = ts_set = False
        for _ in range(ntr):
            while data[pos:pos + 4] != b"MTrk":
                pos += 1
            ln = struct.unpack(">I", data[pos + 4:pos + 8])[0]
            trk = data[pos + 8:pos + 8 + ln]
            pos += 8 + ln
            t, i, status = 0, 0, 0
            name, notes, on, progs = "", [], {}, {}
            while i < len(trk):
                d = 0
                while True:
                    b = trk[i]; i += 1
                    d = (d << 7) | (b & 0x7F)
                    if not b & 0x80:
                        break
                t += d
                b = trk[i]
                if b & 0x80:
                    status = b; i += 1
                if status == 0xFF:
                    typ = trk[i]; i += 1
                    ln2 = 0
                    while True:
                        b = trk[i]; i += 1
                        ln2 = (ln2 << 7) | (b & 0x7F)
                        if not b & 0x80:
                            break
                    payload = trk[i:i + ln2]; i += ln2
                    if typ == 0x03 and not name:
                        name = payload.decode("latin-1", "replace").strip()
                    elif typ == 0x51 and not tempo_set:
                        self.tempo = int.from_bytes(payload, "big"); tempo_set = True
                    elif typ == 0x58 and not ts_set and t == 0:
                        self.ts = (payload[0], 2 ** payload[1]); ts_set = True
                    elif typ == 0x59 and self.key is None:
                        self.key = (struct.unpack("b", payload[:1])[0], payload[1])
                    elif typ == 0x2F:
                        break
                    continue
                if status in (0xF0, 0xF7):
                    ln2 = 0
                    while True:
                        b = trk[i]; i += 1
                        ln2 = (ln2 << 7) | (b & 0x7F)
                        if not b & 0x80:
                            break
                    i += ln2
                    continue
                hi, ch = status & 0xF0, status & 0x0F
                if hi in (0xC0, 0xD0):
                    if hi == 0xC0:
                        progs.setdefault(ch, trk[i])
                    i += 1
                    continue
                a1, a2 = trk[i], trk[i + 1]; i += 2
                if hi == 0x90 and a2 > 0:
                    on.setdefault((ch, a1), []).append((t, a2))
                elif hi == 0x80 or (hi == 0x90 and a2 == 0):
                    lst = on.get((ch, a1))
                    if lst:
                        st, v = lst.pop(0)
                        if t > st:
                            notes.append((st, t - st, a1, v, ch))
            self.tracks.append({"name": name, "notes": sorted(notes), "progs": progs})
        self.bar = self.ppq * 4 * self.ts[0] // self.ts[1]

    def part(self, spec):
        if spec == "all":
            return sorted(n for t in self.tracks for n in t["notes"] if n[4] != 9)
        if "+" in spec:
            return sorted(n for sp in spec.split("+") for n in self.part(sp))
        if ":" in spec:
            tr, ch = spec.split(":")
            return [n for n in self.tracks[int(tr)]["notes"] if n[4] == int(ch)]
        return self.tracks[int(spec)]["notes"]

    def bar_of(self, tick):
        return tick // self.bar + 1


def cmd_tracks(a):
    m = Midi(a.ref)
    print(f"format {m.fmt}, ppq {m.ppq}, tempo {60e6 / m.tempo:.1f} bpm, meter {m.ts[0]}/{m.ts[1]}, key {m.key}")
    for ti, t in enumerate(m.tracks):
        chans = sorted({n[4] for n in t["notes"]})
        for ch in chans:
            ns = [n for n in t["notes"] if n[4] == ch]
            prog = t["progs"].get(ch)
            inst = "drums" if ch == 9 else (GM[prog] if prog is not None else "?")
            lo, hi = min(n[2] for n in ns), max(n[2] for n in ns)
            print(f"  {ti}:{ch}\t{t['name'][:28]:28}\t{inst:14}\t{len(ns):5} notes\t{pname(lo)}-{pname(hi)}\t"
                  f"bars {m.bar_of(ns[0][0])}-{m.bar_of(ns[-1][0])}")


def top_notes(m, spec, lo, hi, grid, transpose=0, pickup=0, dedouble=False, below=None, legato=0):
    """Quantized top line of a part in bars lo..hi: [(start_unit, len_units, pitch)], units
    of 1/grid, from `pickup` units before bar lo. dedouble: a top note doubled an octave
    below counts as the lower one (melodies played in octaves). below: ignore notes at or
    above this pitch (another part on top)."""
    unit = Fraction(m.ppq * 4, grid)                   # ticks per grid step
    first = (lo - 1) * m.bar - pickup * unit
    last = hi * m.bar
    at = {}
    for t, d, p, v, ch in m.part(spec):
        # half a step of slack: a note played a hair early still belongs to its beat
        if not (first - unit / 2 <= t < last - unit / 2) or (below is not None and p >= below):
            continue
        s = max(0, round(Fraction(t - first) / unit))
        ln = max(1, round(Fraction(d) / unit))
        at.setdefault(s, []).append((p, ln))
    by_on = {}
    for s, lst in at.items():
        p, ln = max(lst)
        if dedouble and any(q == p - 12 for q, _ in lst):
            p, ln = p - 12, max(l2 for q, l2 in lst if q == p - 12)
        by_on[s] = (ln, p)
    out = []
    keys = sorted(by_on)
    end = round(Fraction(last - first) / unit)
    for i, s in enumerate(keys):
        ln, p = by_on[s]
        nxt = keys[i + 1] if i + 1 < len(keys) else end
        ln = min(ln, nxt - s)
        if nxt - s - ln <= legato:                     # short gaps closed: no fussy rests
            ln = nxt - s
        out.append((s, ln, p + transpose))
    return out


def cmd_show(a):
    m = Midi(a.ref)
    lo, hi = map(int, a.bars.split("-"))
    unit = 4 * m.ppq / a.grid
    per_bar = m.bar / unit
    cur = None
    for s, ln, p in top_notes(m, a.part, lo, hi, a.grid, dedouble=a.dedouble):
        b = lo + int(s // per_bar)
        if b != cur:
            print(f"\nbar {b}:", end="")
            cur = b
        print(f" {pname(p)}@{s % per_bar:g}/{ln}", end="")
    print()


# ------------------------------------------------------------------ ABC writing

MAJOR_FIFTHS = {"Cb": -7, "Gb": -6, "Db": -5, "Ab": -4, "Eb": -3, "Bb": -2, "F": -1, "C": 0, "G": 1, "D": 2,
                "A": 3, "E": 4, "B": 5, "F#": 6, "C#": 7}
LETTERS = "CDEFGAB"
LETTER_PC = [0, 2, 4, 5, 7, 9, 11]


def key_fifths(k):
    minor = k.endswith("m") and k not in ("m",)
    base = k[:-1] if minor else k
    rel = {"A": "C", "E": "G", "B": "D", "F#": "A", "C#": "E", "G#": "B", "D#": "F#", "A#": "C#",
           "D": "F", "G": "Bb", "C": "Eb", "F": "Ab", "Bb": "Db", "Eb": "Gb", "Ab": "Cb"}
    return MAJOR_FIFTHS[rel[base]] if minor else MAJOR_FIFTHS[base]


def key_acc(fifths):
    acc = [0] * 7
    order_s, order_f = "FCGDAEB", "BEADGCF"
    for i in range(abs(fifths)):
        acc[LETTERS.index((order_s if fifths > 0 else order_f)[i])] = 1 if fifths > 0 else -1
    return acc


def spell(p, fifths):
    """(letter index, alteration, octave) for a pitch in a key: key notes as the key
    spells them, others as sharps in sharp keys, flats in flat keys."""
    acc = key_acc(fifths)
    pc = p % 12
    for li in range(7):
        if (LETTER_PC[li] + acc[li]) % 12 == pc:
            alt = acc[li]
            octv = (p - LETTER_PC[li] - alt) // 12 - 1
            return li, alt, octv
    for li in range(7):                                # a key note made natural (B in F major)
        if LETTER_PC[li] == pc and acc[li] != 0:
            return li, 0, (p - LETTER_PC[li]) // 12 - 1
    for li in range(7):                                # chromatic note
        for alt in ((1, -1) if fifths >= 0 else (-1, 1)):
            if (LETTER_PC[li] + alt) % 12 == pc:
                octv = (p - LETTER_PC[li] - alt) // 12 - 1
                return li, alt, octv
    raise ValueError(p)


def abc_note(li, octv):
    s = LETTERS[li]
    if octv >= 5:
        return s.lower() + "'" * (octv - 5)
    return s + "," * (4 - octv)


def split_len(n, pos, bar_units, grid):
    """Note values for n grid units starting at pos within a bar (ties between them):
    standard values only (whole, half, quarter, eighth, sixteenth and dotted ones)."""
    good = sorted({grid // d for d in (1, 2, 4, 8, 16) if grid % d == 0} |
                  {grid * 3 // (2 * d) for d in (2, 4, 8) if (grid * 3) % (2 * d) == 0}, reverse=True)
    good = [g for g in good if g > 0]
    out = []
    while n > 0:
        for g in good:
            if g <= n:
                out.append(g)
                n -= g
                break
        else:
            out.append(n)
            n = 0
    return out


def cmd_abc(a):
    m = Midi(a.ref)
    lo, hi = map(int, a.bars.split("-"))
    grid = a.grid
    meter = a.meter or f"{m.ts[0]}/{m.ts[1]}"
    mn, md = map(int, meter.split("/"))
    bar_units = grid * mn // md
    notes = top_notes(m, a.part, lo, hi, grid, a.transpose, a.pickup, a.dedouble, a.below, a.legato)
    fifths = key_fifths(a.key)
    kacc = key_acc(fifths)
    unit = a.unit or grid                              # L:1/unit
    scale = grid // unit if grid % unit == 0 else None
    tempo = a.tempo or round(60e6 / m.tempo)
    lines = [f"X:1", f"T:{a.title}", f"M:{meter}", f"L:1/{unit}", f"Q:1/4={tempo}"]
    if a.composer:
        lines.append(f"C:{a.composer}")
    lines.append(f"K:{a.key}" + (" clef=bass" if a.bass else ""))
    # the reference's bars (its own meter); re-barred into ours, the last bar padded with rest
    total = (hi - lo + 1) * (grid * m.ts[0] // m.ts[1]) + a.pickup
    start = (bar_units - a.pickup) % bar_units if a.pickup else 0
    total += (-(start + total)) % bar_units
    # Events: (start, len, pitch|None)
    ev = []
    t = 0
    for s, ln, p in notes:
        if s > t:
            ev.append((t, s - t, None))
        ev.append((s, ln, p))
        t = s + ln
    if t < total:
        ev.append((t, total - t, None))
    bars_txt = []
    cur = []
    bar_acc = {}
    pos = (bar_units - a.pickup) % bar_units if a.pickup else 0

    def length_txt(u):
        if scale:
            return "" if u == scale else (str(u // scale) if u % scale == 0 else f"{u}/{scale}")
        return f"{u}/{grid // unit}"

    def flush():
        nonlocal cur, bar_acc
        bars_txt.append(" ".join(cur))
        cur = []
        bar_acc = {}

    for s, ln, p in ev:
        remaining = ln
        first_piece = True
        while remaining > 0:
            in_bar = pos % bar_units
            room = bar_units - in_bar
            take = min(room, remaining)
            pieces = split_len(take, in_bar, bar_units, grid)
            for k, u in enumerate(pieces):
                if p is None:
                    cur.append("z" + length_txt(u))
                else:
                    li, alt, octv = spell(p, fifths)
                    keyalt = bar_acc.get((li, octv), kacc[li])
                    acc = ""
                    if alt != keyalt:
                        acc = {1: "^", -1: "_", 0: "=", 2: "^^", -2: "__"}[alt]
                        bar_acc[(li, octv)] = alt
                    tie = "-" if (k < len(pieces) - 1 or take < remaining) else ""
                    cur.append(acc + abc_note(li, octv) + length_txt(u) + tie)
            pos += take
            remaining -= take
            first_piece = False
            if pos % bar_units == 0:
                flush()
    if cur:
        flush()
    body = []
    for i in range(0, len(bars_txt), 4):
        body.append(" | ".join(bars_txt[i:i + 4]) + " |")
    body[-1] = body[-1][:-1] + "|]"
    print("\n".join(lines + body))


def cmd_verify(a):
    """Our ABC, as the device parses it, against the reference part: every note's onset,
    pitch and length (on the grid), after the declared transpose/pickup/dedouble."""
    import subprocess, os
    tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out", "songcheck")
    subprocess.run(["make", "-s", "-C", os.path.dirname(tool) + "/.."], check=True)
    r = subprocess.run([tool, a.abc], capture_output=True, text=True, check=True)
    staff = "L" if a.bass else "R"
    ours = []
    head = {}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if f[0] != "n":
            head[f[0]] = f[1]
            continue
        if f[6] != staff:
            continue
        ours.append((f[1], f[2], int(f[3]), float(f[5])))
    # absolute grid units from the song start (bars from the parser: pickup = bar 0)
    mn, md = map(int, head["meter"].split("/"))
    bar_q = 4 * mn / md
    pk = a.pickup / a.grid * 4                       # pickup in quarters
    def units(bar, beat):
        if pk and int(bar) == 0:
            q = float(beat) - 1                      # the pickup bar starts the song
        else:
            q = pk + (int(bar) - (1 if pk else 0)) * bar_q + (float(beat) - 1)
        return round(q * a.grid / 4)
    mine = {}
    for bar, beat, p, d in ours:
        u = units(bar, beat)
        if u not in mine or p > mine[u][0]:
            mine[u] = (p, round(d * a.grid / 4))
    m = Midi(a.ref)
    lo, hi = map(int, a.bars.split("-"))
    ref = {s: (p, ln) for s, ln, p in top_notes(m, a.part, lo, hi, a.grid, a.transpose, a.pickup, a.dedouble, a.below, a.legato)}
    same = sum(1 for k in ref if k in mine and mine[k] == ref[k])
    diffs = [(k, mine.get(k), ref.get(k)) for k in sorted(set(mine) | set(ref)) if mine.get(k) != ref.get(k)]
    print(f"reference notes {len(ref)}, ours {len(mine)}, identical (onset, pitch, length) {same}")
    for k, x, y in diffs[:40]:
        fx = f"{pname(x[0])}/{x[1]}" if x else "-"
        fy = f"{pname(y[0])}/{y[1]}" if y else "-"
        print(f"  unit {k}: ours {fx}, reference {fy}")
    return 0 if not diffs else 1


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    t = sp.add_parser("tracks"); t.add_argument("ref")
    s = sp.add_parser("show"); s.add_argument("ref"); s.add_argument("part"); s.add_argument("bars")
    s.add_argument("--grid", type=int, default=16); s.add_argument("--dedouble", action="store_true")
    b = sp.add_parser("abc"); b.add_argument("ref"); b.add_argument("part"); b.add_argument("bars")
    b.add_argument("--grid", type=int, default=16); b.add_argument("--unit", type=int, default=0)
    b.add_argument("--transpose", type=int, default=0); b.add_argument("--key", default="C")
    b.add_argument("--title", default="Untitled"); b.add_argument("--composer", default="")
    b.add_argument("--bass", action="store_true"); b.add_argument("--tempo", type=int, default=0)
    b.add_argument("--meter", default=""); b.add_argument("--pickup", type=int, default=0)
    b.add_argument("--dedouble", action="store_true"); b.add_argument("--below", type=int, default=None)
    b.add_argument("--legato", type=int, default=0)
    v = sp.add_parser("verify"); v.add_argument("abc"); v.add_argument("ref"); v.add_argument("part")
    v.add_argument("bars"); v.add_argument("--grid", type=int, default=16)
    v.add_argument("--transpose", type=int, default=0); v.add_argument("--pickup", type=int, default=0)
    v.add_argument("--dedouble", action="store_true"); v.add_argument("--below", type=int, default=None)
    v.add_argument("--bass", action="store_true"); v.add_argument("--legato", type=int, default=0)
    a = ap.parse_args()
    sys.exit({"tracks": cmd_tracks, "show": cmd_show, "abc": cmd_abc, "verify": cmd_verify}[a.cmd](a) or 0)


if __name__ == "__main__":
    main()
