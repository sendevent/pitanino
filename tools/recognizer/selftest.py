#!/usr/bin/env python3
"""Self-test: a known ABC line -> audio (FluidSynth: the line on an instrument plus a
drum beat, with a lead-in) -> recognize -> compare the result note by note.

  selftest.py [--song SONG.abc] [--part mix|bass|other] [--program 33] [--bpm 110]
              [--lead 2] [--repeat 2] [any recognize option]

No recording needed, so the whole pipeline can be checked and tuned on known answers.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import recognize as R  # noqa: E402

SF2 = "/usr/share/sounds/sf2/FluidR3_GM.sf2"
DEFAULT = os.path.join(R.ROOT, "assets", "songs", "10_korobeiniki.abc")


def notes_of(exe, abc, mid):
    """The device's notes of one hand (the right, if it has any): [(quarters from the
    start, quarters, pitch)], and the pickup's length in quarters."""
    head, problems = R.device_check(exe, abc, mid)
    if head is None:
        raise SystemExit("\n".join(problems))
    m = R.midiref.Midi(mid)
    notes = m.part("all")
    hand = 0 if any(n[4] == 0 for n in notes) else 1
    # songcheck prints the notes in time order; bar 1 is the first full bar after a pickup
    rows = [l.split("\t") for l in subprocess.run([exe, abc], capture_output=True, text=True).stdout.splitlines()
            if l.startswith("n\t")]
    starts = sorted(t for t, d, p, v, ch in notes)
    pickup = next((starts[i] / m.ppq - (float(f[2]) - 1) for i, f in enumerate(rows) if f[1] == "1"), 0.0)
    num, den = map(int, head["meter"][0].split("/"))
    if abs(pickup - 4 * num / den) < 1e-6:
        pickup = 0.0
    return [(t / m.ppq, d / m.ppq, p) for t, d, p, v, ch in notes if ch == hand], head, pickup


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--song", dest="abc", default=DEFAULT, help="the known ABC (default: Korobeiniki)")
    ap.add_argument("--part", default="mix")
    ap.add_argument("--program", type=int, default=None, help="GM program (default: 33 bass, 0 piano)")
    ap.add_argument("--bpm", type=float, default=None, help="default: the song's Q:")
    ap.add_argument("--lead", type=int, default=2, help="bars of drums before the line")
    ap.add_argument("--repeat", type=int, default=2, help="times the line is played")
    ap.add_argument("--require", type=float, default=90, help="%% of notes (onset and pitch) to pass")
    a, rest = ap.parse_known_args(argv)                      # the rest goes to recognize

    out = os.path.join(HERE, "out", "selftest")
    os.makedirs(out, exist_ok=True)
    exe = R.songcheck_bin(os.path.join(HERE, "out", ".bin"))
    ref, head, pickup_q = notes_of(exe, a.abc, os.path.join(out, "ref.mid"))
    num, den = map(int, head["meter"][0].split("/"))
    bar_q = 4 * num / den
    bpm = a.bpm or float(head["bpm"][0])
    bass = min(p for _, _, p in ref) < 60
    hand = "left" if bass else "right"
    prog = a.program if a.program is not None else (33 if bass else 0)
    span_bars = int(round(max(s + d for s, d, _ in ref) / bar_q + 0.49))
    total_q = (a.lead + a.repeat * span_bars + 2) * bar_q

    # the audio: line on `prog`, kick on every beat, snare on 2 and 4, hats on eighths
    ppq = 480
    ev = [(0, 0xC0, prog, None), (0, 0xC9, 0, None)]
    for r in range(a.repeat):
        off = (a.lead + r * span_bars) * bar_q - pickup_q       # bar 1 on a bar line
        for s, d, p in ref:
            t0 = int((off + s) * ppq)
            ev += [(t0, 0x90, p, 100), (t0 + int(d * ppq * 0.92), 0x80, p, 0)]
    beat = 0.0
    while beat < total_q - bar_q:
        t = int(beat * ppq)
        b_in_bar = int(beat % bar_q)
        ev += [(t, 0x99, 36 if b_in_bar % 2 == 0 else 38, 110), (t + 100, 0x89, 36 if b_in_bar % 2 == 0 else 38, 0),
               (t, 0x99, 42, 70), (t + 60, 0x89, 42, 0),
               (t + ppq // 2, 0x99, 42, 50), (t + ppq // 2 + 60, 0x89, 42, 0)]
        beat += 1
    ev.sort(key=lambda e: (e[0], e[1] & 0xF0 != 0x80))
    def var(v):
        b = [v & 0x7F]
        while v > 0x7F:
            v >>= 7
            b.insert(0, 0x80 | (v & 0x7F))
        return bytes(b)

    tempo = int(60e6 / bpm)
    trk = var(0) + b"\xff\x51\x03" + tempo.to_bytes(3, "big")
    now = 0
    for t, st, d1, d2 in ev:
        trk += var(t - now) + bytes([st, d1] + ([] if d2 is None else [d2]))
        now = t
    trk += var(0) + b"\xff\x2f\x00"
    mid = os.path.join(out, "song.mid")
    with open(mid, "wb") as f:
        f.write(b"MThd" + (6).to_bytes(4, "big") + bytes([0, 0, 0, 1]) + ppq.to_bytes(2, "big"))
        f.write(b"MTrk" + len(trk).to_bytes(4, "big") + trk)
    wav = os.path.join(out, "song.wav")
    subprocess.run(["fluidsynth", "-ni", "-q", "-g", "0.7", "-r", "44100", "-F", wav, SF2, mid],
                   check=True, capture_output=True)

    # recognize the first pass of the line, as a user would: from its first bar, by ear
    sec_q = 60.0 / bpm
    t_from = a.lead * bar_q * sec_q
    t_to = (a.lead + span_bars) * bar_q * sec_q
    title = "Selftest " + os.path.splitext(os.path.basename(a.abc))[0]
    cmd = [sys.executable, os.path.join(HERE, "recognize.py"), wav, "--from", f"{t_from:.3f}",
           "--to", f"{t_to:.3f}", "--part", a.part, "--hand", hand, "--title", title, "--slug", "selftest_result",
           "--meter", head["meter"][0], "--key", "auto"] + \
        (["--pickup", str(int(round(pickup_q * 4)))] if pickup_q else []) + rest
    print("$ " + " ".join(cmd), flush=True)
    r = subprocess.run(cmd)
    if r.returncode not in (0, 1):
        return r.returncode
    abc = os.path.join(HERE, "out", "selftest_result", "selftest_result.abc")
    got, _, _ = notes_of(exe, abc, os.path.join(out, "got.mid"))

    # compare onsets (in sixteenths), pitch and length; octave-only differences counted apart
    k = lambda x: int(round(x * 4))
    want = {k(s): (p, k(d)) for s, d, p in ref}
    have = {k(s): (p, k(d)) for s, d, p in got}
    same = sum(1 for u in want if u in have and have[u][0] == want[u][0])
    octv = sum(1 for u in want if u in have and have[u][0] != want[u][0] and (have[u][0] - want[u][0]) % 12 == 0)
    lens = sum(1 for u in want if u in have and have[u] == want[u])
    print(f"\nselftest: reference {len(want)} notes, recognized {len(have)}; "
          f"same onset+pitch {same} ({100 * same / len(want):.0f}%), +length {lens}, octave-off {octv}, "
          f"missing {sum(1 for u in want if u not in have)}, extra {sum(1 for u in have if u not in want)}")
    for u in sorted(set(want) | set(have)):
        w, h = want.get(u), have.get(u)
        if not w or not h or w[0] != h[0]:
            f = lambda x: f"{R.pname(x[0])}/{x[1]}" if x else "-"
            print(f"  bar {u // int(bar_q * 4) + 1} step {u % int(bar_q * 4):2}: score {f(w):7} recognized {f(h)}")
    return 0 if same >= a.require / 100 * len(want) else 1


if __name__ == "__main__":
    sys.exit(main())
