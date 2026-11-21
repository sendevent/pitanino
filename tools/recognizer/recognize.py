#!/usr/bin/env python3
"""Recognizer: a song recording -> a playable ABC song for Pytanyano (private home use).

  recognize SONG.mp3 [--from 0:42 --to 0:58] --part bass|vocals|other|guitar|piano|mix
        [--hand right|left] [--key auto|Am|...] [--grid 16|12] [--title "..."]
        [--transpose N] [--bpm N] [--downbeat 0:42.31] [--meter 4/4] [--pickup N]
  recognize SONG.mp3 --right vocals --left bass          # two hands, the whole recording

Without --from/--to the whole recording is used. --right/--left give each hand its own
stem: one score with two voices (treble and bass).

Steps: Demucs stems -> notes of each stem (Basic Pitch, or pYIN for vocals) -> beat grid
from the audio -> cleanup (one line per hand, octaves, range, key) -> ABC through
../songcheck/midiref.py -> checked with the firmware's parser -> A/B preview.

Outputs go in out/<slug>/: <slug>.abc, preview_ab.wav, notes.txt, and the stems and
MIDI files for debugging.
"""
import argparse
import os
import re
import subprocess
import sys
import unicodedata
from collections import namedtuple

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SONGCHECK_DIR = os.path.join(ROOT, "tools", "songcheck")
sys.path.insert(0, SONGCHECK_DIR)
import midiref  # noqa: E402  (reference MIDI reader and the ABC writer)
from songcheck import abc_bar_sums  # noqa: E402

SR = 44100
HOP = 256                                            # analysis hop at 22050 Hz (11.6 ms)
NAMES = midiref.NAMES
RANGES = {"right": (60, 84), "left": (36, 60)}      # C4-C6, C2-C4: inside the keyboard's C2-C6

# Basic Pitch settings per stem: onset, frame threshold, minimum note (ms), Hz range
BP_SETTINGS = {
    "bass":   dict(onset=0.5, frame=0.3, min_ms=70, fmin=30, fmax=500),
    "other":  dict(onset=0.5, frame=0.3, min_ms=58, fmin=60, fmax=2100),
    "vocals": dict(onset=0.6, frame=0.4, min_ms=80, fmin=70, fmax=1100),
    "mix":    dict(onset=0.5, frame=0.3, min_ms=58, fmin=30, fmax=2100),
}
BP_SETTINGS["guitar"] = BP_SETTINGS["piano"] = BP_SETTINGS["other"]
PARTS = ["bass", "vocals", "other", "guitar", "piano", "mix"]
SIX_STEMS = {"guitar", "piano"}                      # only htdemucs_6s separates these


def pname(p):
    return midiref.pname(p)


def parse_time(s):
    """'1:02.5' / '62.5' -> seconds."""
    sec = 0.0
    for part in s.split(":"):
        sec = sec * 60 + float(part)
    return sec


CYRILLIC = dict(zip("абвгдеёжзийклмнопрстуфхцчшщъыьэюяіїєґ",
                    ["a", "b", "v", "g", "d", "e", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p", "r",
                     "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya", "i", "yi",
                     "ye", "g"]))


def slugify(s):
    """A file name: Cyrillic transliterated, accents dropped (so 'Орбит без сахара' and
    'Måneskin' don't all become the same 'song')."""
    s = "".join(CYRILLIC.get(c, c) for c in s.lower())
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    s = re.sub(r"[^a-z0-9]+", "_", s).strip("_")
    return s or "song"


def log(*a):
    print(*a, file=sys.stderr, flush=True)


# ------------------------------------------------------------------ audio

def load_audio(path, start=None, end=None, sr=SR, mono=False):
    """Decode with ffmpeg (any format) -> float32 [channels, samples]."""
    cmd = ["ffmpeg", "-v", "error", "-nostdin"]
    if start is not None:
        cmd += ["-ss", f"{max(0.0, start):.3f}"]
    if end is not None:
        cmd += ["-to" if start is None else "-t", f"{end - (start or 0):.3f}"]
    cmd += ["-i", path, "-f", "f32le", "-ac", "1" if mono else "2", "-ar", str(sr), "-"]
    raw = subprocess.run(cmd, capture_output=True, check=True).stdout
    y = np.frombuffer(raw, dtype=np.float32)
    return y.reshape(1, -1) if mono else y.reshape(-1, 2).T.copy()


def write_wav(path, y, sr=SR):
    import soundfile as sf
    y = np.asarray(y, dtype=np.float32)
    sf.write(path, y.T if y.ndim == 2 else y, sr, subtype="PCM_16")


def read_wav(path):
    import soundfile as sf
    y, sr = sf.read(path, dtype="float32", always_2d=True)
    return y.T, sr


# ------------------------------------------------------------------ stems

def separate(clip_wav, work, model, part):
    """Demucs stems of the clip, cached in work/stems (re-runs skip this)."""
    if part == "mix":
        return clip_wav
    stem_dir = os.path.join(work, "stems")
    want = os.path.join(stem_dir, model, "clip", f"{part}.wav")
    stamp = os.path.join(stem_dir, "source.txt")
    st = os.stat(clip_wav)
    key = f"{model} {st.st_size} {st.st_mtime_ns}"
    if os.path.exists(want) and os.path.exists(stamp) and open(stamp).read() == key:
        log(f"stems: cached ({model})")
        return want
    import torch
    dev = "cuda" if torch.cuda.is_available() else "cpu"
    log(f"stems: Demucs {model} on {dev} ...")
    # Demucs shifts the audio by a random offset: seeded, re-runs give the same stems
    run = ("import random, sys, torch; random.seed(0); torch.manual_seed(0); "
           "from demucs.separate import main; main(sys.argv[1:])")
    subprocess.run([sys.executable, "-c", run, "-n", model, "-d", dev, "-o", stem_dir, clip_wav], check=True)
    open(stamp, "w").write(key)
    return want


# ------------------------------------------------------------------ beats

class BeatGrid:
    """Maps seconds (in the full song) <-> beat numbers, following the tracked beats so
    tempo drift in a live recording doesn't smear the grid."""

    def __init__(self, beats):
        self.t = np.asarray(beats, dtype=float)
        d = np.median(np.diff(self.t))
        # extend a few beats both ways at the median period, for notes near the ends
        pre = self.t[0] - d * np.arange(32, 0, -1)
        post = self.t[-1] + d * np.arange(1, 33)
        self.t = np.concatenate([pre, self.t, post])
        self.k = np.arange(len(self.t), dtype=float) - 32
        self.period = d

    def beat(self, sec):
        return np.interp(sec, self.t, self.k)

    def sec(self, beat):
        return np.interp(beat, self.k, self.t)

    def bpm_near(self, b0, b1):
        return 60.0 * (b1 - b0) / (self.sec(b1) - self.sec(b0))


def snap_beats(beats, onsets, within=0.05):
    """The tracker's beats sit 15-20 ms late (the onset envelope peaks after the attack):
    each moves to the start of the attack it belongs to, if there is one within 50 ms.
    A beat with no attack near it (syncopation, a held chord) stays where it is."""
    onsets = np.asarray(onsets, dtype=float)
    out = []
    for b in beats:
        if len(onsets) and np.min(np.abs(onsets - b)) < within:
            b = onsets[np.argmin(np.abs(onsets - b))]
        out.append(b)
    return np.array(out, dtype=float)


def track_beats(song, a, t_from, t_to):
    """Beat times of the whole song (librosa), or a steady grid from --bpm + --downbeat."""
    import librosa
    if a.bpm and a.downbeat is not None:
        d0 = parse_time(a.downbeat)
        per = 60.0 / a.bpm
        n0 = int((d0 - 0) / per) + 1
        beats = d0 + per * np.arange(-n0, int((t_to + 30 - d0) / per) + 2)
        return BeatGrid(beats[beats >= 0]), "steady grid from --bpm and --downbeat"
    y = librosa.to_mono(song)
    y = librosa.resample(y, orig_sr=SR, target_sr=22050)
    kw = {"bpm": a.bpm} if a.bpm else {"start_bpm": 120}
    tempo, beats = librosa.beat.beat_track(y=y, sr=22050, hop_length=HOP, units="time", trim=False, **kw)
    on = librosa.onset.onset_detect(y=y, sr=22050, hop_length=HOP, backtrack=True, units="time")
    beats = snap_beats(beats, on)
    if len(beats) < 8:
        raise SystemExit("beat tracking found almost no beats; give --bpm and --downbeat")
    how = f"librosa beat tracking ({'tempo fixed by --bpm' if a.bpm else 'tempo estimated'})"
    return BeatGrid(beats), how


# ------------------------------------------------------------------ transcription

STRUCK, RESTRUCK = 1.25, 1.6          # loudness rise at an attack: a new note / the same one again


def attacks(y, sr, rise=STRUCK):
    """Frames where a note is struck: an onset where the stem gets louder (by `rise`).
    Onsets with no rise are bleed (a hi-hat in a melody stem) or a wobble in a held note.
    Striking the same pitch again must rise more (RESTRUCK): a drum hit leaking into
    the stem lifts a held note a little."""
    import librosa
    rms = librosa.feature.rms(y=y, frame_length=1024, hop_length=HOP)[0]
    out = []
    for f in librosa.onset.onset_detect(y=y, sr=sr, hop_length=HOP, backtrack=False):
        before = rms[max(0, f - 4):max(1, f - 1)].min()
        after = rms[f:f + 4].max()
        if after >= rise * max(before, 1e-6):
            out.append(f)
    return np.array(out, dtype=int)


def stem_mono(stem):
    import librosa
    y, sr = read_wav(stem)
    return librosa.resample(librosa.to_mono(y), orig_sr=sr, target_sr=22050), 22050


def stem_attack_times(stem):
    """Attack times in the stem (seconds from the clip start)."""
    y, sr = stem_mono(stem)
    return attacks(y, sr, RESTRUCK) * HOP / sr


def transcribe_basic_pitch(stem, part, a):
    from basic_pitch import ICASSP_2022_MODEL_PATH
    from basic_pitch.inference import predict
    s = dict(BP_SETTINGS[part])
    for k in ("onset", "frame", "min_ms"):
        if getattr(a, k) is not None:
            s[k] = getattr(a, k)
    _, _, events = predict(stem, ICASSP_2022_MODEL_PATH, onset_threshold=s["onset"],
                           frame_threshold=s["frame"], minimum_note_length=s["min_ms"],
                           minimum_frequency=s["fmin"], maximum_frequency=s["fmax"],
                           multiple_pitch_bends=False, melodia_trick=True)
    notes = [(float(st), float(en), int(p), float(amp)) for st, en, p, amp, *_ in events]
    return sorted(notes), f"Basic Pitch (onset {s['onset']}, frame {s['frame']}, min {s['min_ms']} ms)"


PYIN_LATE_END = 0.045                 # pYIN's 93 ms window keeps a note voiced this long after it ends


def snap_start(start, onsets, back, ahead):
    """Where a pYIN note that follows silence really starts (frames): its window voices
    it early (a slow swell: late), so the nearest attack within back..ahead; none
    nearby, as pYIN says."""
    onsets = np.asarray(onsets, dtype=int)
    near = onsets[(onsets >= start - back) & (onsets <= start + ahead)]
    return int(near[np.argmin(np.abs(near - start))]) if len(near) else start


def departure(midi, first, i, ref, limit, tol=0.15):
    """A pitch change is noticed (frame i) only once the pitch is well away from the
    note's own (ref); the new note starts where the pitch began to leave it, at most
    `limit` frames back. pYIN's pitch comes in 0.1-semitone bins, so a held note
    wobbles by a bin: tol is more than that."""
    j = i
    while j - 1 > first and j - 1 >= i - limit and abs(midi[j - 1] - ref) > tol:
        j -= 1
    return j


def transcribe_pyin(stem, a):
    """Monophonic line (a sung melody): pYIN f0, split into notes where the pitch moves,
    the voice stops, or a new syllable starts on the same pitch (an attack). Where each
    note starts:
    - after silence: pYIN's window voices it early (a slow swell: late), so the nearest
      attack;
    - after a pitch change, also across a blip of a few unvoiced frames: where the
      pitch began to leave the note before (pYIN notices the change late).
    pYIN also keeps a note voiced after it ends, so ends are pulled in. --min-ms applies
    to the corrected length."""
    import librosa
    y, sr = stem_mono(stem)
    f0, voiced, prob = librosa.pyin(y, fmin=65.0, fmax=1100.0, sr=sr, frame_length=2048, hop_length=HOP)
    rms = librosa.feature.rms(y=y, frame_length=2048, hop_length=HOP)[0][:len(f0)]
    midi = librosa.hz_to_midi(np.where(voiced, f0, np.nan))
    # attacks begin where the energy starts rising (backtracked), not at the peak of the
    # rise, which comes 50+ ms later on a soft attack (a flute, a sung vowel)
    att = librosa.onset.onset_detect(y=y, sr=sr, hop_length=HOP, backtrack=True)
    restruck = set(attacks(y, sr, RESTRUCK).tolist())
    fps = sr / HOP
    min_sec = (a.min_ms or 80) / 1000
    ahead, back = int(0.12 * fps), int(0.10 * fps)
    blip = 3                                          # unvoiced frames that are a transition, not a rest
    notes = []
    cur = []                                          # frame indices of the note being built
    begin = None                                      # its start frame, if known; None: snap to an attack
    last = None                                       # (first unvoiced frame, previous note's first frame, its pitch)

    def close():
        if len(cur) < 2:
            return
        p = int(round(float(np.median(midi[cur]))))
        amp = float(np.mean(rms[cur]) * np.mean(prob[cur]))
        s0 = (begin if begin is not None else snap_start(cur[0], att, back, ahead)) / fps
        e0 = max(s0 + 1 / fps, (cur[-1] + 1) / fps - PYIN_LATE_END)
        if e0 - s0 >= min_sec:
            notes.append((s0, e0, p, amp))

    for i in range(len(midi)):
        m = midi[i]
        if np.isnan(m):
            if cur:
                last = (i, cur[0], float(np.median(midi[cur])))
                close()
                cur = []
            continue
        if not cur:
            transition = last is not None and i - last[0] <= blip and abs(m - last[2]) > 0.75
            begin = departure(midi, last[1], last[0], last[2], back) if transition else None
        else:
            ref = np.median(midi[cur])                # the note's own pitch: a slow glide still counts
            # a pitch move that lasts (not one wobbly frame), or a fresh attack
            moved = abs(m - ref) > 0.75 and i + 1 < len(midi) and not np.isnan(midi[i + 1]) \
                and abs(midi[i + 1] - ref) > 0.75
            if moved:
                k = departure(midi, cur[0], i, ref, back) - cur[0]
                cur, rest = cur[:k], cur[k:]
                close()
                cur, begin = rest, rest[0] if rest else i
            elif i in restruck and len(cur) >= 2:
                close()
                cur, begin = [], None
        cur.append(i)
    close()
    return notes, "pYIN (librosa), monophonic"


# ------------------------------------------------------------------ cleanup

def normalize_amp(notes):
    if not notes:
        return notes
    ref = np.percentile([n[3] for n in notes], 90) or 1.0
    return [(s, e, p, min(1.0, amp / ref)) for s, e, p, amp in notes]


def drop_harmonics(notes, report, together=0.05, quieter=0.7):
    """Basic Pitch reports a strong overtone as a note of its own: the octave, the
    twelfth or two octaves above a real note, starting with it, and quieter. Taking the
    top note per onset would then pick the overtone (an octave error)."""
    out = []
    for n in notes:
        ghost = any(abs(m[0] - n[0]) < together and n[2] - m[2] in (12, 19, 24) and n[3] < quieter * m[3]
                    for m in notes)
        if ghost:
            report["harmonics"] += 1
        else:
            out.append(n)
    return out


def merge_retriggers(notes, onsets, report, gap=0.05, near=0.04, ghost=0.15):
    """A held note detected as several (vibrato, a bend): same pitch, (almost) no gap,
    and no attack in the audio where the second one starts -> one note. Basic Pitch
    cuts a re-struck note with no gap at all, so only the attack tells them apart.
    A short faint fragment just before a louder one is a ghost: the note starts with the
    louder one."""
    out = []
    for n in sorted(notes):
        prev = next((i for i in range(len(out) - 1, -1, -1) if out[i][2] == n[2]), None)
        if prev is not None:
            s, e, p, amp = out[prev]
            attack = len(onsets) and np.min(np.abs(onsets - n[0])) < near
            if n[0] - e < gap and not attack:
                if e - s < ghost and amp < 0.6 * n[3]:
                    out[prev] = (n[0], n[1], p, n[3])
                else:
                    out[prev] = (s, max(e, n[1]), p, amp)
                report["merged"] += 1
                continue
        out.append(n)
    return sorted(out)


def fix_octaves(notes, report, window=4):
    """Octave errors (vocals especially): a note 10 semitones or more from its
    neighbours' median moves by octaves toward them. An octave error lands about 12
    away; a real leap of a sixth (8-9) stays."""
    ps = [n[2] for n in notes]
    out = []
    for i, n in enumerate(notes):
        nb = ps[max(0, i - window):i] + ps[i + 1:i + 1 + window]
        if len(nb) >= 2:
            med = float(np.median(nb))
            p = n[2]
            while p - med >= 10:
                p -= 12
            while med - p >= 10:
                p += 12
            if p != n[2]:
                report["octave_fixed"].append((n[0], n[2], p))
                n = (n[0], n[1], p, n[3])
        out.append(n)
    return out


def place_in_range(notes, hand, report):
    """Whole line by octaves into the hand's range (the move that fits the most notes;
    on a tie, none if it fits as heard, else the one nearest the middle); stragglers
    are folded in by octaves."""
    lo, hi = RANGES[hand]
    if not notes:
        return notes, 0
    ps = np.array([n[2] for n in notes])
    best = None
    for k in range(-5, 6):
        q = ps + 12 * k
        inside = np.sum((q >= lo) & (q <= hi))
        cost = (-inside, k != 0, abs(np.median(q) - (lo + hi) / 2))
        if best is None or cost < best[0]:
            best = (cost, k)
    k = best[1]
    out = []
    for s, e, p, amp in notes:
        q = p + 12 * k
        if not lo <= q <= hi:
            r = q                                     # both ranges are two octaves wide: this lands inside
            while r < lo:
                r += 12
            while r > hi:
                r -= 12
            report["folded"].append((s, q, r))
            q = r
        out.append((s, e, q, amp))
    return out, 12 * k


# Krumhansl-Kessler key profiles
KK_MAJOR = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88]
KK_MINOR = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17]
MAJOR_NAMES = ["C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]
MINOR_NAMES = ["Cm", "C#m", "Dm", "Ebm", "Em", "Fm", "F#m", "Gm", "G#m", "Am", "Bbm", "Bm"]


def estimate_key(qnotes):
    """Krumhansl-Schmuckler over the duration-weighted pitch classes -> (key, r, runner-up)."""
    h = np.zeros(12)
    for s, ln, p in qnotes:
        h[p % 12] += ln
    if h.sum() == 0 or np.ptp(h) == 0:                  # nothing, or every pitch class alike
        return "C", 0.0, None
    scores = []
    for tonic in range(12):
        for prof, names in ((KK_MAJOR, MAJOR_NAMES), (KK_MINOR, MINOR_NAMES)):
            r = np.corrcoef(h, np.roll(prof, tonic))[0, 1]
            scores.append((r, names[tonic]))
    scores.sort(reverse=True)
    return scores[0][1], scores[0][0], scores[1]


def transpose_key(key, n):
    """A key name moved by n semitones, spelled as estimate_key spells keys."""
    if n % 12 == 0:
        return key
    minor = key.endswith("m")
    names = MINOR_NAMES if minor else MAJOR_NAMES
    lookup = {"Gb": "F#", "C#": "Db", "Cb": "B", "D#m": "Ebm", "A#m": "Bbm", "Abm": "G#m", "Dbm": "C#m",
              "Gbm": "F#m"}
    key = lookup.get(key, key)
    return names[(names.index(key) + n) % 12]


def quantize(notes, grid, b_start, units_per_beat, total_units, mode, report):
    """Seconds -> grid units from the song start; one note per onset (top or lowest),
    each cut at the next onset. Notes shorter than a grid step are dropped unless loud."""
    by_on = {}
    for s, e, p, amp in notes:
        u0 = (grid.beat(s) - b_start) * units_per_beat
        u1 = (grid.beat(e) - b_start) * units_per_beat
        on = int(round(u0))
        if on < 0 or on >= total_units:                # outside the passage (the clip's margins)
            continue
        if u1 - u0 < 0.6 and amp < 0.8:
            report["short"] += 1
            continue
        ln = max(1, int(round(u1)) - on)
        by_on.setdefault(on, []).append((p, ln, amp))
    out = []
    for on in sorted(by_on):
        cands = by_on[on]
        pick = max(cands) if mode == "top" else min(cands)
        report["polyphony"] += len(cands) - 1
        # skyline: a quieter note under (over, for bass) a line note that covers it is
        # accompaniment; a louder one, or one that outlasts it, is the next line note (the
        # old one was only ringing out, or the transcriber held it too long)
        if out and on + pick[1] <= out[-1][0] + out[-1][1] and pick[2] < 0.8 * out[-1][3] and \
                (pick[0] < out[-1][2] if mode == "top" else pick[0] > out[-1][2]):
            report["polyphony"] += 1
            continue
        out.append([on, pick[1], pick[0], pick[2]])
    for i in range(len(out)):
        nxt = out[i + 1][0] if i + 1 < len(out) else total_units
        out[i][1] = max(1, min(out[i][1], nxt - out[i][0]))
    return out


def close_gaps(q, legato, total_units):
    """Gaps of up to `legato` grid steps join the note before: no fussy short rests."""
    for i in range(len(q)):
        nxt = q[i + 1][0] if i + 1 < len(q) else total_units
        if 0 < nxt - (q[i][0] + q[i][1]) <= legato:
            q[i][1] = nxt - q[i][0]
    return q


# ------------------------------------------------------------------ ABC (via midiref)

def write_grid_midi(path, q, grid, meter, bpm_q, pad_units):
    """The quantized line as a type-1 MIDI on exact grid ticks (track 1 = the part),
    shifted by pad_units so midiref sees the pickup before its bar."""
    ppq = 480
    tpu = ppq * 4 // grid
    num, den = meter

    def var(v):
        b = [v & 0x7F]
        while v > 0x7F:
            v >>= 7
            b.insert(0, 0x80 | (v & 0x7F))
        return bytes(b)

    tempo = int(round(60e6 / bpm_q))
    conductor = (var(0) + b"\xff\x51\x03" + tempo.to_bytes(3, "big") +
                 var(0) + b"\xff\x58\x04" + bytes([num, den.bit_length() - 1, 24, 8]) +
                 var(0) + b"\xff\x2f\x00")
    ev = []
    for on, ln, p, amp in q:
        t0 = (on + pad_units) * tpu
        ev.append((t0, 1, p, max(30, min(127, int(40 + 87 * amp)))))
        ev.append((t0 + ln * tpu, 0, p, 0))
    ev.sort(key=lambda x: (x[0], x[1]))
    trk = b""
    now = 0
    for t, on, p, v in ev:
        trk += var(t - now) + bytes([0x90 if on else 0x80, p, v])
        now = t
    trk += var(0) + b"\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + (6).to_bytes(4, "big") + (1).to_bytes(2, "big") + (2).to_bytes(2, "big") +
                ppq.to_bytes(2, "big"))
        for chunk in (conductor, trk):
            f.write(b"MTrk" + len(chunk).to_bytes(4, "big") + chunk)


def to_abc(mid, n_bars, a, key, bpm_q, pickup, hand=None):
    pad_bars = 1 if pickup else 0
    lo = 1 + pad_bars
    cmd = [sys.executable, os.path.join(SONGCHECK_DIR, "midiref.py"), "abc", mid, "1", f"{lo}-{lo + n_bars - 1}",
           "--grid", str(a.grid), "--key", key, "--title", a.title, "--tempo", str(int(round(bpm_q))),
           "--meter", a.meter, "--legato", "0"]
    if pickup:
        cmd += ["--pickup", str(pickup)]
    if (hand or a.hand) == "left":
        cmd += ["--bass"]
    if a.composer:
        cmd += ["--composer", a.composer]
    return subprocess.run(cmd, capture_output=True, text=True, check=True).stdout


def merge_hands(right, left):
    """Two one-voice ABCs from midiref (same header, bars aligned) -> one score with
    V:1 (treble, the right hand) and V:2 (bass, the left)."""
    def split(abc):
        lines = abc.strip().splitlines()
        k = next(i for i, l in enumerate(lines) if l.startswith("K:"))
        return lines[:k + 1], lines[k + 1:]
    head, body_r = split(right)
    _, body_l = split(left)
    head[-1] = re.sub(r"\s+clef=\w+", "", head[-1])
    return "\n".join(head + ["V:1 clef=treble"] + body_r + ["V:2 clef=bass"] + body_l) + "\n"


def songcheck_bin(work_root):
    """The firmware's parser built for the PC, into our own out/ (the songcheck tool's
    build directory belongs to its own users)."""
    exe = os.path.join(work_root, "songcheck")
    music = os.path.join(ROOT, "components", "music")
    srcs = sorted(os.path.join(music, f) for f in os.listdir(music) if f.endswith(".c"))
    deps = srcs + [os.path.join(SONGCHECK_DIR, "songcheck.c")] + \
        [os.path.join(music, "include", f) for f in os.listdir(os.path.join(music, "include"))]
    if not os.path.exists(exe) or any(os.path.getmtime(d) > os.path.getmtime(exe) for d in deps):
        os.makedirs(work_root, exist_ok=True)
        subprocess.run(["cc", "-std=gnu17", "-O1", "-Wall", "-Wno-unused-parameter", "-I", os.path.join(music, "include"),
                        os.path.join(SONGCHECK_DIR, "songcheck.c")] + srcs + ["-o", exe, "-lm"], check=True)
    return exe


def device_check(exe, abc_path, mid_out):
    r = subprocess.run([exe, abc_path, "-m", mid_out], capture_output=True, text=True)
    if r.returncode != 0:
        return None, [f"the device's parser rejects it: {r.stdout.strip()} {r.stderr.strip()}"]
    head = {}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if f[0] != "n":
            head[f[0]] = f[1:]
    problems = []
    meter, voices = abc_bar_sums(open(abc_path, encoding="utf-8").read())
    for v, bars in voices.items():
        for i, s in enumerate(bars):
            first, last = i == 0, i == len(bars) - 1
            if s != meter and not ((first or last) and s < meter):
                problems.append(f"voice {v} bar {i + 1} lasts {s}, the meter is {meter}")
    if head.get("fits_c2_c6", ["0"])[0] != "1":
        problems.append("notes outside C2-C6")
    return head, problems


# ------------------------------------------------------------------ preview

def synth(notes_sec, length, sr=SR):
    """A simple piano-ish voice: a few decaying harmonics with a soft attack."""
    out = np.zeros(int(length * sr) + sr, dtype=np.float32)
    for t0, dur, p, vel in notes_sec:
        f = 440.0 * 2 ** ((p - 69) / 12)
        n = int((dur + 0.25) * sr)
        t = np.arange(n) / sr
        tone = sum(amp * np.sin(2 * np.pi * f * h * t) for h, amp in ((1, 1.0), (2, 0.45), (3, 0.22), (4, 0.12))
                   if f * h < sr / 2)
        env = np.exp(-t * (1.6 + p / 40.0)) * np.minimum(1, t / 0.004)
        rel = np.clip((dur + 0.25 - t) / 0.25, 0, 1)    # let go at the note's end
        seg = (tone * env * rel * (0.25 + 0.6 * vel / 127)).astype(np.float32)
        i0 = int(t0 * sr)
        if i0 < 0:
            continue
        seg = seg[:len(out) - i0]
        out[i0:i0 + len(seg)] += seg
    return out[:int(length * sr)]


PREVIEW_AB_MAX = 60.0                 # longer passages: preview_ab.wav has only the two together


def render_preview(path, song, grid, mid_parsed, b_start, quarters_per_beat, t_a, t_b):
    """Original passage, then ours (on the original's beat times), then both together."""
    m = midiref.Midi(mid_parsed)
    notes = []
    for tick, dur, p, vel, ch in m.part("all"):
        bq0 = b_start + (tick / m.ppq) / quarters_per_beat
        bq1 = b_start + ((tick + dur) / m.ppq) / quarters_per_beat
        s0, s1 = grid.sec(bq0), grid.sec(bq1)
        notes.append((s0 - t_a, s1 - s0, p, vel))
    length = t_b - t_a
    ours = synth(notes, length)
    orig = to_mono(song[:, int(t_a * SR):int(t_b * SR)])
    orig = orig[:len(ours)]
    if len(orig) < len(ours):
        orig = np.pad(orig, (0, len(ours) - len(orig)))

    def norm(x, peak):
        m = np.max(np.abs(x)) or 1.0
        return x * (peak / m)

    gap = np.zeros(int(0.8 * SR), dtype=np.float32)
    both = norm(orig, 0.45) + norm(ours, 0.6)
    if length > PREVIEW_AB_MAX:
        ab = norm(both, 0.9)                          # a whole song: both together (each also on its own)
    else:
        ab = np.concatenate([norm(orig, 0.8), gap, norm(ours, 0.8), gap, norm(both, 0.9)])
    write_wav(path, ab)
    write_wav(os.path.join(os.path.dirname(path), "ours.wav"), norm(ours, 0.8))
    return notes


def to_mono(y):
    return y.mean(axis=0) if y.ndim == 2 else y


# ------------------------------------------------------------------ planning

Meter = namedtuple("Meter", "num den bar_units quarters_per_beat units_per_beat beats_per_bar")


def meter_units(meter, grid):
    """Grid arithmetic of a meter. One tracked beat is a quarter in x/4 (a half in x/2),
    a dotted quarter in compound meters (6/8, 9/8, 12/8, 3/8)."""
    try:
        num, den = map(int, meter.split("/"))
    except ValueError:
        raise SystemExit(f"meter {meter!r}: write it like 4/4 or 6/8")
    if num < 1 or den not in (1, 2, 4, 8, 16):
        raise SystemExit(f"meter {meter}: not a time signature")
    compound = den == 8 and num % 3 == 0
    qpb = 1.5 if compound else 4 / den
    if (grid * num) % den or (grid * qpb) % 4:
        raise SystemExit(f"meter {meter} doesn't fit a {grid} grid (a beat must be whole grid steps)")
    bar_units = grid * num // den
    upb = int(grid * qpb / 4)
    return Meter(num, den, bar_units, qpb, upb, bar_units // upb)


def plan_passage(grid, t_from, t_to, downbeat, beats_per_bar):
    """Bar 1 (a beat number) and how many whole bars: bar 1 is the --downbeat, else the
    beat nearest --from; the bars end on the bar line nearest --to."""
    b_start = float(np.round(grid.beat(downbeat if downbeat is not None else t_from)))
    n_bars = max(1, int(round((grid.beat(t_to) - b_start) / beats_per_bar)))
    return b_start, n_bars


def line_mode(part, hand):
    """Which note of an onset is the line's: the lowest for bass and the left hand."""
    return "low" if part == "bass" or hand == "left" else "top"


def clean_line(raw, attack_times, grid, b_song, mt, total_units, part, hand, transpose, legato,
               smooth_octaves):
    """Raw notes (song seconds) -> the playable line [[step, length, pitch, amp]] from the
    song start, with what was changed on the way (report) and the octave move."""
    report = {"merged": 0, "short": 0, "polyphony": 0, "harmonics": 0, "octave_fixed": [], "folded": []}
    notes = normalize_amp(raw)
    notes = drop_harmonics(notes, report)
    notes = merge_retriggers(notes, attack_times, report)
    mode = line_mode(part, hand)
    q = quantize(notes, grid, b_song, mt.units_per_beat, total_units, mode, report)
    line = [(s, s + ln, p, amp) for s, ln, p, amp in q]       # (start, end, pitch, amp) in steps
    if smooth_octaves:
        line = fix_octaves(line, report)
    line, octave_shift = place_in_range(line, hand, report)
    q = [[s, e - s, p + transpose, amp] for s, e, p, amp in line]
    q = close_gaps(q, legato, total_units)
    return q, report, octave_shift


def check_key(key):
    if key == "auto":
        return key
    try:
        midiref.key_fifths(key)
    except (KeyError, IndexError):
        raise SystemExit(f"key {key!r}: use a name like C, F#, Bb, Am, C#m, Ebm")
    return key


def notes_report(a, info, hands, head, problems):
    """The lines of notes.txt: where the passage is, what was heard, changed, dropped,
    and which bars are unclear (they are left as heard, never filled in). hands: one dict
    per hand: hand, part, q, report, octave_shift, tname."""
    mt, pickup, n_bars = info["meter"], a.pickup, info["n_bars"]
    where = "the whole recording" if a.whole else f"{a.t_from or '0:00'} - {a.t_to or 'end'}"
    lines = [f"source     {a.audio}",
             f"passage    {where}; bar 1 at {info['t_bar1']:.2f}s, end {info['t_end']:.2f}s, "
             f"{n_bars} bars" + (f" + pickup of {pickup} steps" if pickup else ""),
             f"beats      {info['how']}; {info['bpm']:.1f} bpm here (Q:1/4={int(round(info['bpm_q']))})"]
    for h in hands:
        part = h["part"]
        lines += [f"{h['hand']:<10} {part} ({'stem: Demucs ' + a.model if part != 'mix' else 'the full mix'}), "
                  f"{h['tname']}; {'lowest' if line_mode(part, h['hand']) == 'low' else 'top'} note per onset; "
                  f"range {pname(RANGES[h['hand']][0])}-{pname(RANGES[h['hand']][1])}, "
                  f"moved {h['octave_shift']:+d} semitones to fit"
                  + (f", then transposed {a.transpose:+d}" if a.transpose else "")]
    lines += [f"key        {info['key']}" + (
                  f" (estimated, r={info['key_r']:.2f}; next {info['runner'][1]} r={info['runner'][0]:.2f})"
                  if a.key == "auto" and info["runner"] else
                  " (estimated: too few notes to tell)" if a.key == "auto" else
                  f" (given {a.key}" + (f", transposed {a.transpose:+d}" if a.transpose else "")
                  + f"; estimate {info['key_est']} r={info['key_r']:.2f})"),
              f"grid       1/{a.grid}, meter {a.meter}, rests up to {a.legato} step(s) closed",
              ""]
    two = len(hands) > 1
    for h in hands:
        q, report = h["q"], h["report"]
        tag = f"{h['hand']}: " if two else ""
        if q:
            lines.append(f"range      {tag}{pname(min(n[2] for n in q))} - {pname(max(n[2] for n in q))}, "
                         f"{len(q)} notes")
        lines.append(f"dropped    {tag}{report['short']} too short and quiet, {report['polyphony']} under/over "
                     f"the line (polyphony), {report['harmonics']} overtones, {report['merged']} re-triggers "
                     f"merged into held notes")
        sh = h["octave_shift"] + a.transpose
        for st, p0, p1 in report["octave_fixed"]:
            lines.append(f"octave     {tag}a note at step {st} heard as {pname(p0 + sh)} was moved to "
                         f"{pname(p1 + sh)} (next to its neighbours)")
        for st, p0, p1 in report["folded"]:
            lines.append(f"folded     {tag}step {st}: {pname(p0 + a.transpose)} is outside the hand's range, "
                         f"written as {pname(p1 + a.transpose)}")
    if not a.whole and not 8 <= n_bars <= 16:
        lines.append(f"length     {n_bars} bars; a hook is best 8-16")
    lines.append("")
    if head is None or problems:
        lines += ["PROBLEMS"] + [f"  {p}" for p in problems] + [""]
    else:
        lines.append(f"device     parses OK: {head['notes'][0]} notes, {head['bars'][0]} bars, "
                     f"level {head['level'][0]}, {head['range'][0]}-{head['range'][1]}")
        lines.append("")
    unclear = {}
    for h in hands:
        lines.append(("%s hand, " % h["hand"] if two else "") + "bar by bar (pitch@step/length, steps of 1/%d):" % a.grid)
        per_bar = {}
        for st, ln, p, amp in h["q"]:
            per_bar.setdefault((st - pickup) // mt.bar_units + 1, []).append((st, ln, p, amp))
        for b in range(0 if pickup else 1, n_bars + 1):
            ns = per_bar.get(b, [])
            txt = " ".join(f"{pname(p)}@{(st - pickup) % mt.bar_units}/{ln}" for st, ln, p, _ in ns)
            quiet = ns and np.mean([n[3] for n in ns]) < 0.35
            flag = "   <- nothing heard here" if not ns else ("   <- faint: check by ear" if quiet else "")
            if flag:
                unclear.setdefault(h["hand"], []).append(b)
            lines.append(f"  {b:2}: {txt}{flag}")
        lines.append("")
    for hand, bars in unclear.items():
        lines.append(f"unclear    {hand + ' hand, ' if two else ''}bars {compact(bars)}: left as heard (not filled in)")
    return lines


def compact(bars):
    """[1, 2, 3, 7, 9, 10] -> "1-3, 7, 9-10" (a whole song can have long runs)."""
    out, i = [], 0
    while i < len(bars):
        j = i
        while j + 1 < len(bars) and bars[j + 1] == bars[j] + 1:
            j += 1
        out.append(str(bars[i]) if j == i else f"{bars[i]}-{bars[j]}")
        i = j + 1
    return ", ".join(out)


# ------------------------------------------------------------------ main

def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("audio")
    ap.add_argument("--from", dest="t_from", help="start, m:ss (about bar 1); default: the beginning")
    ap.add_argument("--to", dest="t_to", help="end, m:ss; default: the end of the recording")
    ap.add_argument("--part", choices=PARTS, default="bass", help="the stem for one hand")
    ap.add_argument("--hand", choices=["right", "left"], help="default: left for bass, right otherwise")
    ap.add_argument("--right", choices=PARTS, help="two hands: the right hand's stem (e.g. vocals)")
    ap.add_argument("--left", choices=PARTS, help="two hands: the left hand's stem (e.g. bass)")
    ap.add_argument("--key", default="auto", help="auto, or the song's key (it follows --transpose)")
    ap.add_argument("--grid", type=int, choices=[16, 12], default=16, help="16 = sixteenths, 12 = triplet eighths")
    ap.add_argument("--meter", default="4/4")
    ap.add_argument("--title")
    ap.add_argument("--composer", default="")
    ap.add_argument("--transpose", type=int, default=0, help="semitones, after the range placement")
    ap.add_argument("--bpm", type=float, help="tempo in beats per minute (fixes the tracker's guess)")
    ap.add_argument("--downbeat", help="time of bar 1, beat 1 (m:ss.xx); with --bpm: a steady grid")
    ap.add_argument("--pickup", type=int, default=0, help="grid steps before bar 1 that belong to the hook")
    ap.add_argument("--transcriber", choices=["auto", "basicpitch", "pyin"], default="auto",
                    help="auto: pYIN for vocals, Basic Pitch otherwise")
    ap.add_argument("--onset", type=float, help="Basic Pitch onset threshold")
    ap.add_argument("--frame", type=float, help="Basic Pitch frame threshold")
    ap.add_argument("--min-ms", dest="min_ms", type=float, help="shortest note kept, ms")
    ap.add_argument("--legato", type=int, default=1, help="close rests up to this many grid steps")
    ap.add_argument("--model", default="htdemucs", help="Demucs model (htdemucs, htdemucs_ft)")
    ap.add_argument("--slug")
    ap.add_argument("--out", default=os.path.join(HERE, "out"))
    a = ap.parse_args(argv)
    a.hand = a.hand or ("left" if a.part == "bass" else "right")
    if a.right or a.left:
        a.hands = [(h, p) for h, p in (("right", a.right), ("left", a.left)) if p]
    else:
        a.hands = [(a.hand, a.part)]
    a.whole = a.t_from is None and a.t_to is None
    if {p for _, p in a.hands} & SIX_STEMS and a.model == "htdemucs":
        a.model = "htdemucs_6s"                         # the only model with guitar and piano stems
    base = os.path.splitext(os.path.basename(a.audio))[0]
    a.title = a.title or re.sub(r"[_-]+", " ", base).strip().title()
    check_key(a.key)
    if a.pickup < 0:
        raise SystemExit("--pickup is a number of grid steps, 0 or more")
    return a


def main(argv=None):
    a = parse_args(argv)
    slug = a.slug or slugify(a.title)
    work = os.path.join(a.out, slug)
    os.makedirs(work, exist_ok=True)
    mt = meter_units(a.meter, a.grid)
    if a.pickup >= mt.bar_units:
        raise SystemExit(f"--pickup {a.pickup} is a whole bar or more ({mt.bar_units} steps): move --from instead")
    # 1. audio: the whole song (for the beat) and a clip with margins (for the stems)
    log(f"audio: {a.audio}")
    song = load_audio(a.audio)
    dur_song = song.shape[1] / SR
    t_from = parse_time(a.t_from) if a.t_from is not None else 0.0
    t_to = parse_time(a.t_to) if a.t_to is not None else dur_song
    if t_from >= dur_song:
        raise SystemExit(f"--from {a.t_from} is past the end of the recording ({dur_song:.1f}s)")
    if t_to <= t_from:
        raise SystemExit("--to must be after --from")
    margin = 4.0
    c0, c1 = max(0.0, t_from - margin), min(dur_song, t_to + margin)
    clip = song[:, int(c0 * SR):int(c1 * SR)]
    clip_wav = os.path.join(work, "clip.wav")
    clip_txt = os.path.join(work, "clip.txt")
    st = os.stat(a.audio)
    clip_key = f"{os.path.abspath(a.audio)} {st.st_size} {st.st_mtime_ns} {c0} {c1}"
    if not (os.path.exists(clip_wav) and os.path.exists(clip_txt) and open(clip_txt).read() == clip_key):
        write_wav(clip_wav, clip)                       # a new clip: the stems get redone too
        open(clip_txt, "w").write(clip_key)

    # 2. beats
    grid, how = track_beats(song, a, t_from, t_to)
    downbeat = parse_time(a.downbeat) if a.downbeat is not None else None
    b_start, n_bars = plan_passage(grid, t_from, t_to, downbeat, mt.beats_per_bar)
    b_end = b_start + n_bars * mt.beats_per_bar
    bpm = grid.bpm_near(b_start, b_end)
    info = {"meter": mt, "n_bars": n_bars, "how": how, "bpm": bpm, "bpm_q": bpm * mt.quarters_per_beat,
            "t_bar1": float(grid.sec(b_start)), "t_end": float(grid.sec(b_end))}
    log(f"beats: {how}; {bpm:.1f} bpm here, bar 1 at {info['t_bar1']:.2f}s, {n_bars} bars to {info['t_end']:.2f}s")

    # 3./4. per hand: its stem, its notes, one cleaned line on the grid
    total_units = a.pickup + n_bars * mt.bar_units
    b_song = b_start - a.pickup / mt.units_per_beat         # where the song (pickup) starts
    hands = []
    for hand, part in a.hands:
        stem = separate(clip_wav, work, a.model, part)
        use_pyin = a.transcriber == "pyin" or (a.transcriber == "auto" and part == "vocals")
        if use_pyin:
            raw, tname = transcribe_pyin(stem, a)
        else:
            raw, tname = transcribe_basic_pitch(stem, part, a)
        raw = [(s + c0, e + c0, p, amp) for s, e, p, amp in raw]   # clip time -> song time
        log(f"notes: {hand} hand, {len(raw)} from {tname}")
        q, report, octave_shift = clean_line(
            raw, stem_attack_times(stem) + c0, grid, b_song, mt, total_units, part, hand, a.transpose,
            a.legato, smooth_octaves=part == "vocals" or use_pyin)
        hands.append({"hand": hand, "part": part, "q": q, "report": report, "octave_shift": octave_shift,
                      "tname": tname})
    every = [(s, ln, p) for h in hands for s, ln, p, _ in h["q"]]
    info["key_est"], info["key_r"], info["runner"] = estimate_key(every)
    info["key"] = info["key_est"] if a.key == "auto" else transpose_key(a.key, a.transpose)

    # 5. ABC through midiref (one voice per hand), then the device's own parser
    # with a pickup, midiref reads bars from 2 on and the pickup is the end of bar 1
    abcs = {}
    for h in hands:
        grid_mid = os.path.join(work, f"{slug}.{h['hand']}.grid.mid" if len(hands) > 1 else f"{slug}.grid.mid")
        write_grid_midi(grid_mid, h["q"], a.grid, (mt.num, mt.den), info["bpm_q"],
                        mt.bar_units - a.pickup if a.pickup else 0)
        abcs[h["hand"]] = to_abc(grid_mid, n_bars, a, info["key"], info["bpm_q"], a.pickup, h["hand"])
    abc = merge_hands(abcs["right"], abcs["left"]) if len(abcs) == 2 else next(iter(abcs.values()))
    abc_path = os.path.join(work, f"{slug}.abc")
    with open(abc_path, "w", encoding="utf-8") as f:
        f.write(abc)
    exe = songcheck_bin(os.path.join(a.out, ".bin"))
    parsed_mid = os.path.join(work, f"{slug}.device.mid")
    if every:
        head, problems = device_check(exe, abc_path, parsed_mid)
    else:
        head, problems = None, ["no notes were recognized in the passage: check --part, --from/--to"]

    # 6. preview
    t_a = max(0.0, float(grid.sec(b_song)) - 0.3)
    t_b = min(dur_song, info["t_end"] + 1.0)
    if head is not None:
        render_preview(os.path.join(work, "preview_ab.wav"), song, grid, parsed_mid, b_song,
                       mt.quarters_per_beat, t_a, t_b)
    write_wav(os.path.join(work, "original.wav"), song[:, int(t_a * SR):int(t_b * SR)])

    # 7. notes.txt
    lines = notes_report(a, info, hands, head, problems)
    open(os.path.join(work, "notes.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")

    print(abc)
    print("\n".join(l for l in lines if not l.startswith("  ")))
    print(f"\n-> {abc_path}\n-> {os.path.join(work, 'preview_ab.wav')}")
    return 1 if head is None or problems else 0


if __name__ == "__main__":
    sys.exit(main())
