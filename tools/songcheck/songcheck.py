#!/usr/bin/env python3
"""Check song files the way the device will play them, and compare them with references.

Uses tools/songcheck/out/songcheck (the firmware's own ABC/MIDI parser built for the PC).

  songcheck.py check FILE.abc...            parse, bar sums, range, MIDI + WAV preview,
                                            validation JSON (into assets/songs_work)
  songcheck.py melody REF.mid BARS          top line of a reference MIDI as ABC (a start
                    [--staff R|L|all] [--unit 16] [--shift N]
  songcheck.py compare FILE.abc REF.mid BARS [--staff ...] [--shift N] [--transpose T]
                                            note-by-note: our top line vs the reference's

BARS is "a-b" in the reference's bar numbers as songcheck counts them (0 = a pickup
or the first bar). --shift moves the reference's bars so they line up with ours.
"""
import argparse
import json
import os
import re
import subprocess
import sys
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
TOOL = os.path.join(HERE, "out", "songcheck")
WORK = os.path.join(ROOT, "assets", "songs_work")
SF2 = "/usr/share/sounds/sf2/FluidR3_GM.sf2"
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def build():
    subprocess.run(["make", "-s", "-C", HERE], check=True)


def parse(path, mid=None):
    """The device's view of a song: header dict and notes (bar, beat, pitch, dur, staff)."""
    cmd = [TOOL, path] + (["-m", mid] if mid else [])
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit(f"{path}: {r.stdout.strip()} {r.stderr.strip()}")
    head, notes = {}, []
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if f[0] == "n":
            notes.append({"bar": int(f[1]), "beat": float(f[2]), "pitch": int(f[3]), "name": f[4],
                          "dur": float(f[5]), "staff": f[6]})
        else:
            head[f[0]] = f[1:] if len(f) > 2 else f[1]
    return head, notes


# ------------------------------------------------------------------ ABC bar sums

def abc_bar_sums(text):
    """Length of every bar per voice, in whole notes, from the ABC text (our subset).
    Returns (meter, {voice: [Fraction per bar]}) - enough to spot a short or long bar."""
    meter = Fraction(4, 4)
    unit = None
    voices = {}
    cur = "1"
    body = False
    for raw in text.splitlines():
        line = raw.split("%", 1)[0].rstrip()
        m = re.match(r"^([A-Za-z]):(.*)$", line)
        if m and not line.startswith("|"):
            f, v = m.group(1), m.group(2).strip()
            if f == "M":
                if v in ("C", "C|"):
                    meter = Fraction(4, 4) if v == "C" else Fraction(2, 2)
                else:
                    a, b = v.split("/")
                    meter = Fraction(int(a), int(b))
            elif f == "L":
                a, b = v.split("/")
                unit = Fraction(int(a), int(b))
            elif f == "V":
                cur = v.split()[0]
            elif f == "K":
                body = True
            continue
        if not body or not line.strip():
            continue
        if unit is None:
            unit = Fraction(1, 16) if meter < Fraction(3, 4) else Fraction(1, 8)
        line = re.sub(r'"[^"]*"', "", line)               # chord symbols
        line = re.sub(r"![^!]*!", "", line)                # decorations
        line = re.sub(r"\{[^}]*\}", "", line)              # grace notes
        bars = voices.setdefault(cur, [Fraction(0)])
        i = 0
        tup = None                                         # [remaining, factor]
        last = None                                        # duration of the last group (broken rhythm)
        while i < len(line):
            c = line[i]
            if c == "[" and re.match(r"\[[A-Za-z]:", line[i:]):
                j = line.index("]", i)
                f, v = line[i + 1], line[i + 3:j].strip()
                if f == "V":
                    cur = v.split()[0]
                    bars = voices.setdefault(cur, [Fraction(0)])
                elif f == "L":
                    a, b = v.split("/")
                    unit = Fraction(int(a), int(b))
                i = j + 1
                continue
            if c == "|" or c == ":" or (c == "[" and i + 1 < len(line) and line[i + 1] in "12"):
                j = i
                while j < len(line) and line[j] in "|:[]0123456789,-":
                    if line[j] == "[" and j + 1 < len(line) and not line[j + 1].isdigit():
                        break
                    j += 1
                tok = line[i:j]
                if "|" in tok or ":" in tok:
                    bars.append(Fraction(0))
                i = j
                continue
            if c == "(" and i + 1 < len(line) and line[i + 1].isdigit():
                n = int(line[i + 1])
                q = {2: 3, 3: 2, 4: 3, 6: 2}.get(n, 2)
                tup = [n, Fraction(q, n)]
                i += 2
                continue
            if c in "<>":
                k = 1
                while i + k < len(line) and line[i + k] == c:
                    k += 1
                short = Fraction(1, 2 ** k)
                if last is not None:
                    if c == ">":
                        bars[-1] += last * (1 - short)     # the first gets longer
                        pending = -(1 - short)
                    else:
                        bars[-1] -= last * (1 - short)
                        pending = (1 - short)
                    broken_next = pending
                else:
                    broken_next = 0
                i += k
                globals()["_broken"] = broken_next
                continue
            m = re.match(r"(\[[^\]]*\]|[_^=]*[A-Ga-gzx][,']*)(\d*)(/*)(\d*)", line[i:])
            if m and m.group(1):
                num = int(m.group(2)) if m.group(2) else 1
                sl = len(m.group(3))
                den = int(m.group(4)) if m.group(4) else (2 ** sl if sl else 1)
                if sl and m.group(4) and sl > 1:
                    den = int(m.group(4)) * 2 ** (sl - 1)
                d = unit * Fraction(num, den)
                if m.group(1).startswith("["):
                    # a chord: its length is the first note's (and any length after ])
                    inner = re.findall(r"[_^=]*[A-Ga-g][,']*(\d*)(/*)(\d*)", m.group(1))
                    if inner:
                        n2, s2, d2 = inner[0]
                        nn = int(n2) if n2 else 1
                        dd = int(d2) if d2 else (2 ** len(s2) if s2 else 1)
                        d = unit * Fraction(nn, dd) * Fraction(num, den)
                if tup:
                    d *= tup[1]
                    tup[0] -= 1
                    if tup[0] <= 0:
                        tup = None
                b = globals().get("_broken", 0)
                if b:
                    d = d * (1 + b) if b > 0 else d * (1 + b)
                    globals()["_broken"] = 0
                bars[-1] += d
                last = d
                i += len(m.group(0))
                continue
            if c == "Z":
                m = re.match(r"Z(\d*)", line[i:])
                n = int(m.group(1)) if m.group(1) else 1
                bars[-1] += meter * n
                i += len(m.group(0))
                continue
            i += 1
    for v in voices:
        while voices[v] and voices[v][-1] == 0:
            voices[v].pop()
    return meter, voices


# ------------------------------------------------------------------ melody lines

def top_line(notes, bars=None, staff="R", shift=0):
    """Highest note at every onset (one line): [(bar, beat, pitch, dur)]."""
    by_on = {}
    for n in notes:
        if staff != "all" and n["staff"] != staff:
            continue
        if bars and not (bars[0] <= n["bar"] <= bars[1]):
            continue
        key = (n["bar"] + shift, round(n["beat"], 3))
        if key not in by_on or n["pitch"] > by_on[key]["pitch"]:
            by_on[key] = n
    return [(k[0], k[1], v["pitch"], round(v["dur"], 3)) for k, v in sorted(by_on.items())]


def pname(p):
    return f"{NAMES[p % 12]}{p // 12 - 1}"


def abc_pitch(p, prefer_flats=False):
    """ABC for a MIDI pitch, accidentals written out (use with K:C or check carefully)."""
    flats = ["C", "_D", "D", "_E", "E", "F", "_G", "G", "_A", "A", "_B", "B"]
    sharps = ["C", "^C", "D", "^D", "E", "F", "^F", "G", "^G", "A", "^A", "B"]
    name = (flats if prefer_flats else sharps)[p % 12]
    octv = p // 12 - 1
    acc, letter = name[:-1], name[-1]
    if octv >= 5:
        s = acc + letter.lower() + "'" * (octv - 5)
    else:
        s = acc + letter + "," * (4 - octv)
    return s


def cmd_melody(a):
    build()
    _, notes = parse(a.ref)
    lo, hi = map(int, a.bars.split("-"))
    line = top_line(notes, (lo, hi), a.staff, a.shift)
    for b, beat, p, d in line:
        print(f"{b}\t{beat:.3f}\t{pname(p)}\t{d:.3f}\t{abc_pitch(p)}")


def cmd_compare(a):
    build()
    _, ours = parse(a.abc)
    _, ref = parse(a.ref)
    lo, hi = map(int, a.bars.split("-"))
    mine = top_line(ours, None, a.staff_ours, 0)
    theirs = top_line(ref, (lo, hi), a.staff, a.shift)
    theirs = [(b, t, p + a.transpose, d) for b, t, p, d in theirs]
    ok = 0
    diffs = []
    m = {(b, t): (p, d) for b, t, p, d in mine}
    r = {(b, t): (p, d) for b, t, p, d in theirs}
    for k in sorted(set(m) | set(r)):
        x, y = m.get(k), r.get(k)
        if x and y and x[0] == y[0]:
            ok += 1
        else:
            diffs.append((k, x and pname(x[0]), y and pname(y[0])))
    print(f"onsets: ours {len(mine)}, reference {len(theirs)}, same pitch at the same time {ok}")
    for k, x, y in diffs[:60]:
        print(f"  bar {k[0]} beat {k[1]:.3f}: ours {x}, reference {y}")
    return 0 if not diffs else 1


# ------------------------------------------------------------------ check + previews

def cmd_check(a):
    build()
    os.makedirs(os.path.join(WORK, "previews"), exist_ok=True)
    os.makedirs(os.path.join(WORK, "validation"), exist_ok=True)
    bad = 0
    for path in a.files:
        slug = re.sub(r"^\d+_", "", os.path.splitext(os.path.basename(path))[0])
        mid = os.path.join(WORK, "previews", slug + ".mid")
        head, notes = parse(path, mid)
        meter, voices = abc_bar_sums(open(path, encoding="utf-8").read())
        problems = []
        for v, bars in voices.items():
            for i, s in enumerate(bars):
                first, last = i == 0, i == len(bars) - 1
                if s != meter and not ((first or last) and s < meter):
                    problems.append(f"voice {v} bar {i + 1}: {s} (meter {meter})")
        wav = os.path.join(WORK, "previews", slug + ".wav")
        if os.path.exists(SF2) and not a.no_wav:
            subprocess.run(["fluidsynth", "-ni", "-q", "-g", "0.8", "-r", "22050", "-F", wav, SF2, mid],
                           capture_output=True)
        rng = head["range"]
        info = {
            "file": os.path.relpath(path, ROOT),
            "title": head["title"],
            "meter": head["meter"],
            "bpm": float(head["bpm"]),
            "key_fifths": int(head["key_fifths"]),
            "notes": int(head["notes"]),
            "bars": int(head["bars"]),
            "level": int(head["level"]),
            "lowest": rng[0], "highest": rng[1],
            "fits_c2_c6": head["fits_c2_c6"] == "1",
            "hands": sorted({n["staff"] for n in notes}),
            "bar_sum_problems": problems,
            "preview_mid": os.path.relpath(mid, ROOT),
            "preview_wav": os.path.relpath(wav, ROOT) if os.path.exists(wav) else None,
        }
        vpath = os.path.join(WORK, "validation", slug + ".parse.json")
        json.dump(info, open(vpath, "w"), indent=2, ensure_ascii=False)
        flag = "OK " if not problems and info["fits_c2_c6"] else "BAD"
        bad += flag == "BAD"
        print(f"{flag} {os.path.basename(path)}: {info['title']}, {info['meter']}, {info['bpm']:.0f} bpm, "
              f"{info['notes']} notes, {info['bars']} bars, {info['lowest']}-{info['highest']}")
        for p in problems:
            print("    " + p)
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser()
    sp = ap.add_subparsers(dest="cmd", required=True)
    c = sp.add_parser("check")
    c.add_argument("files", nargs="+")
    c.add_argument("--no-wav", action="store_true")
    m = sp.add_parser("melody")
    m.add_argument("ref")
    m.add_argument("bars")
    m.add_argument("--staff", default="R")
    m.add_argument("--shift", type=int, default=0)
    k = sp.add_parser("compare")
    k.add_argument("abc")
    k.add_argument("ref")
    k.add_argument("bars")
    k.add_argument("--staff", default="R")
    k.add_argument("--staff-ours", default="R")
    k.add_argument("--shift", type=int, default=0)
    k.add_argument("--transpose", type=int, default=0)
    a = ap.parse_args()
    sys.exit({"check": cmd_check, "melody": cmd_melody, "compare": cmd_compare}[a.cmd](a) or 0)


if __name__ == "__main__":
    main()
