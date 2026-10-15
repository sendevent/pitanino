#!/usr/bin/python3
"""Convert the Salamander Grand Piano (SFZ + WAV) into a compact sample bank for the
ESP32 firmware (bank reader main/piano.c, player in main/synth.c), and render a preview WAV with the same algorithm the
firmware uses, so the result can be judged on the laptop before flashing.

    python3 tools/piano/convert.py --sfz ".../IvyAudio-PianoIn162-Close.sfz" --out assets/out/piano.bin \
        --preview assets/out/piano_preview.wav --reference assets/out/piano_reference.wav

Per sampled note and velocity layer the bank keeps a short mono recording: the real
attack and early decay, then a crossfaded loop on which the firmware continues the
natural decay with an exponential envelope fitted to the recording.

Bank format (little endian), read by main/piano.c:
    header  : "PNO1", u32 version, u32 sample_rate, u32 n_zones, u32 zones_off, u32 data_off,
              u32 data_bytes, 36 bytes reserved                                  (64 bytes)
    zone[n] : u8 root, u8 lo_note, u8 hi_note, u8 lo_vel, u8 hi_vel, u8 layer, u16 pad,
              u32 start, u32 loop_start, u32 loop_end, u32 end, f32 decay_tau, f32 gain,
              u32 pad                                                            (36 bytes)
    data    : int16 mono samples; start/loop/end are sample indices into it. Four extra
              samples after loop_end repeat the loop start, so cubic interpolation can
              read past the loop end without wrapping.
"""

import argparse
import math
import os
import re
import struct
import subprocess
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import resample_poly

NOTE_BASE = {"C": 0, "C#": 1, "D": 2, "D#": 3, "E": 4, "F": 5, "F#": 6, "G": 7, "G#": 8, "A": 9, "A#": 10, "B": 11}


def midi_note(name, octave):
    return NOTE_BASE[name] + (octave + 1) * 12


# --------------------------------------------------------------------------- source

class Source:
    """A multisampled piano: sampled root notes, velocity layers (ascending), and the
    recording for each (note, layer). Subclasses fill `paths`, `vel` and `gain_db`."""

    def __init__(self):
        self.paths = {}       # (note, layer) -> file
        self.vel = {}         # layer -> (lovel, hivel)
        self.gain_db = {}     # (note, layer) -> region volume in dB

    @property
    def notes(self):
        return sorted({n for n, _ in self.paths})

    @property
    def layers(self):
        return sorted({l for _, l in self.paths})

    def layer_for(self, vel):
        for l in self.layers:
            if self.vel.get(l, (0, 127))[1] >= vel:
                return l
        return self.layers[-1]

    def load(self, note, layer, rate=None, mono=True):
        """Float samples (mono or stereo [n, 2]) at `rate` (None: native), volume applied."""
        x, sr = read_audio(self.paths[(note, layer)])
        x = x * 10 ** (self.gain_db.get((note, layer), 0.0) / 20)
        if mono:
            x = x.mean(axis=1)
        if rate and sr != rate:
            g = math.gcd(sr, rate)
            x = resample_poly(x, rate // g, sr // g, axis=0)
        return x, (rate or sr)


class SalamanderSource(Source):
    """Salamander Grand Piano V3: files named like A0v1.wav, velocity ranges in its SFZ."""
    SAMPLE_RE = re.compile(r"^([A-G]#?)(-?\d)v(\d+)\.wav$")
    
    def __init__(self, src):
        super().__init__()
        for root, _, files in os.walk(src):
            for f in files:
                m = self.SAMPLE_RE.match(f)
                if m:
                    self.paths[(midi_note(m.group(1), int(m.group(2))), int(m.group(3)))] = os.path.join(root, f)
                elif f.endswith(".sfz"):
                    self._read_ranges(os.path.join(root, f))
        if not self.paths:
            sys.exit(f"no Salamander samples found under {src}")

    def _read_ranges(self, path):
        text = open(path, errors="replace").read()
        for region in re.split(r"<region>", text)[1:]:
            sm = re.search(r"sample=\S*?([A-G]#?-?\d)v(\d+)\.wav", region)
            lo = re.search(r"lovel=(\d+)", region)
            hi = re.search(r"hivel=(\d+)", region)
            if sm and lo and hi:
                self.vel.setdefault(int(sm.group(2)), (int(lo.group(1)), int(hi.group(1))))


def sfz_key(v):
    """SFZ key: a MIDI number or a name like c#4 / eb3 (c4 = 60)."""
    if re.fullmatch(r"-?\d+", v):
        return int(v)
    m = re.fullmatch(r"([a-gA-G])([#b]?)(-?\d+)", v)
    if not m:
        raise ValueError(f"bad SFZ key {v!r}")
    n = NOTE_BASE[m.group(1).upper()] + (1 if m.group(2) == "#" else -1 if m.group(2) == "b" else 0)
    return n + (int(m.group(3)) + 1) * 12


class SfzSource(Source):
    """Generic SFZ (e.g. Piano in 162): uses the pedal-up regions, first round robin."""

    def __init__(self, sfz):
        super().__init__()
        base = os.path.dirname(os.path.abspath(sfz))
        text = re.sub(r"//[^\n]*", "", open(sfz, errors="replace").read())
        ranges = set()
        regions = []
        for block in re.split(r"<region>", text)[1:]:
            block = re.split(r"<group>|<global>|<master>|<control>", block)[0]
            kv = dict(re.findall(r"(\w+)=(.+?)(?=\s+\w+=|\s*$)", block, re.M))
            if "sample" not in kv:
                continue
            if "locc64" in kv and int(kv["locc64"]) >= 64:      # pedal-down recordings
                continue
            if float(kv.get("lorand", "0")) > 0:                 # later round robins
                continue
            key = sfz_key(kv.get("pitch_keycenter", kv.get("key", kv.get("lokey", "60"))))
            lo, hi = int(kv.get("lovel", 1)), int(kv.get("hivel", 127))
            if (lo, hi) == (1, 127):                             # not a velocity layer (e.g. noises)
                continue
            path = os.path.join(base, kv["sample"].strip().replace("\\", os.sep))
            regions.append((key, lo, hi, path, float(kv.get("volume", 0))))
            ranges.add((lo, hi))
        order = sorted(ranges)
        for key, lo, hi, path, vol in regions:
            layer = order.index((lo, hi)) + 1
            self.vel[layer] = (lo, hi)
            self.paths[(key, layer)] = path
            self.gain_db[(key, layer)] = vol
        if not self.paths:
            sys.exit(f"no usable regions in {sfz}")


def read_audio(path):
    """(float samples [n, channels], rate). WAV via scipy, anything else via ffmpeg."""
    if path.lower().endswith(".wav"):
        sr, x = wavfile.read(path)
        x = x.astype(np.float64) / (32768.0 if x.dtype == np.int16 else 2147483648.0)
    else:
        info = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
                               "stream=sample_rate,channels", "-of", "csv=p=0", path],
                              capture_output=True, text=True, check=True).stdout.strip().split(",")
        sr, ch = int(info[0]), int(info[1])
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-f", "f32le", "-"],
                             capture_output=True, check=True).stdout
        x = np.frombuffer(raw, dtype="<f4").astype(np.float64).reshape(-1, ch)
    if x.ndim == 1:
        x = x[:, None]
    if x.shape[1] == 1:
        x = np.repeat(x, 2, axis=1)
    return x[:, :2], sr


# --------------------------------------------------------------------------- shaping

def keep_seconds(note):
    """How much of each recording to keep before looping: long in the bass, short on top."""
    pts = [(21, 3.0), (48, 2.4), (60, 2.0), (84, 1.2), (96, 0.7), (108, 0.45)]
    for (n0, s0), (n1, s1) in zip(pts, pts[1:]):
        if note <= n1:
            return s0 + (s1 - s0) * (max(note, n0) - n0) / (n1 - n0)
    return pts[-1][1]


def trim_start(x):
    peak = np.max(np.abs(x))
    idx = np.argmax(np.abs(x) > peak * 0.003)
    return x[max(0, idx - 32):]


def envelope_db(x, rate, frame=0.02):
    n = int(rate * frame)
    k = len(x) // n
    rms = np.sqrt(np.mean(x[: k * n].reshape(k, n) ** 2, axis=1) + 1e-12)
    t = (np.arange(k) + 0.5) * frame
    return t, 20 * np.log10(rms)


def fit_tau(x, rate, t0, t1):
    """Exponential decay time constant (s) of the envelope between t0 and t1."""
    t, db = envelope_db(x, rate)
    sel = (t >= t0) & (t <= t1)
    if sel.sum() < 4:
        return 4.0
    slope = np.polyfit(t[sel], db[sel], 1)[0]   # dB per second (negative)
    if slope >= -0.5:
        return 20.0
    return -20 * math.log10(math.e) / slope     # tau = 8.686 / |dB/s|


def make_loop(x, rate, note, keep):
    """Cut the recording at `keep` seconds with a seamless loop before it.

    The loop region is flattened (its decay divided out) so it can repeat without
    level jumps; the firmware re-applies the decay with the fitted tau from loop_start.
    """
    freq = 440.0 * 2 ** ((note - 69) / 12)
    period = rate / freq
    end = min(len(x), int(keep * rate))
    loop_len_target = max(0.12, min(0.4, 40 * period / rate))   # several periods, 120..400 ms
    nper = max(1, round(loop_len_target * rate / period))
    loop_len = int(round(nper * period))
    loop_end = end
    loop_start = loop_end - loop_len

    # Decay over the second half of what we keep, re-applied by the firmware
    tau = fit_tau(x[:end], rate, keep * 0.4, keep)

    y = x[:end].copy()
    # Undo the decay inside the loop so it is level
    t = (np.arange(loop_start, end) - loop_start) / rate
    y[loop_start:end] *= np.exp(t / tau)

    # Refine loop start to the best match with the loop end. Treble notes have short,
    # irregular (inharmonic) waveforms, so search a range of many periods, not just one.
    win = int(min(loop_len * 0.5, 0.03 * rate))
    ref = y[loop_end - win:loop_end]
    best, best_c = loop_start, -2.0
    reach = int(max(period, 0.025 * rate))
    for s in range(loop_start - reach, min(loop_start + reach, loop_end - int(0.05 * rate)) + 1):
        if s - win < 0:
            continue
        cand = y[s - win:s]
        c = np.dot(cand, ref) / (np.linalg.norm(cand) * np.linalg.norm(ref) + 1e-12)
        if c > best_c:
            best, best_c = s, c
    loop_start = best

    # Crossfade: the last `xf` samples before loop_end blend into the samples before loop_start
    xf = min(int(0.6 * (loop_end - loop_start)), int(0.08 * rate))
    a = np.linspace(0.0, 1.0, xf)
    fade_in = np.sqrt(a)
    fade_out = np.sqrt(1.0 - a)
    tail = y[loop_end - xf:loop_end]
    pre = y[loop_start - xf:loop_start]
    y[loop_end - xf:loop_end] = tail * fade_out + pre * fade_in
    return y, loop_start, loop_end, tau, best_c


# --------------------------------------------------------------------------- bank

def default_layers(all_layers):
    """Three layers spread over the range, loudest included: Salamander 16 -> 6,11,16,
    a five-layer library -> 2,4,5."""
    n = len(all_layers)
    if n <= 3:
        return ",".join(str(l) for l in all_layers)
    picks = [all_layers[round((n - 1) * f)] for f in (1 / 3, 2 / 3, 1.0)]
    return ",".join(str(l) for l in picks)


def open_source(args):
    return SfzSource(args.sfz) if args.sfz else SalamanderSource(args.src)


def build(args):
    src = open_source(args)
    vel = src.vel
    all_notes = src.notes
    # Chromatic libraries are thinned to every `--note-step`th key from A0 (21), so a
    # bank stays within the flash budget and compares fairly with Salamander (minor thirds)
    notes = [n for n in all_notes if (n - 21) % args.note_step == 0] if args.note_step > 1 else all_notes
    all_layers = src.layers
    layers = [int(v) for v in (args.layers or default_layers(all_layers)).split(",")]
    for l in layers:
        if l not in all_layers:
            sys.exit(f"layer {l} not in source (have {all_layers})")
    print(f"{len(all_notes)} sampled notes, using {len(notes)} ({notes[0]}..{notes[-1]}), layers available {all_layers}")
    print("SFZ velocity ranges:", {l: vel.get(l) for l in all_layers})

    # Velocity split for the chosen layers: each layer takes the SFZ ranges of the
    # skipped layers up to (and including) itself
    vsplit = {}
    lo = 1
    for l in layers:
        hi = vel.get(l, (0, round(127 * l / max(all_layers))))[1]
        if l == layers[-1]:
            hi = 127
        vsplit[l] = (lo, hi)
        lo = hi + 1
    print("velocity split:", vsplit)

    zones, chunks, pos = [], [], 0
    peak = 0.0
    for i, n in enumerate(notes):
        lo_note = 0 if i == 0 else (notes[i - 1] + n) // 2 + 1
        hi_note = 127 if i == len(notes) - 1 else (n + notes[i + 1]) // 2
        for l in layers:
            x, _ = src.load(n, l, args.rate)
            x = trim_start(x)
            y, ls, le, tau, corr = make_loop(x, args.rate, n, keep_seconds(n))
            peak = max(peak, np.max(np.abs(y)))
            zones.append(dict(root=n, lo_note=lo_note, hi_note=hi_note, lo_vel=vsplit[l][0],
                              hi_vel=vsplit[l][1], layer=l, start=pos, loop_start=pos + ls,
                              loop_end=pos + le, end=pos + le + 4, tau=tau, corr=corr))
            chunks.append(np.concatenate([y[:le], y[ls:ls + 4]]))
            pos += le + 4

    scale = 0.97 / peak
    data = np.concatenate(chunks) * scale
    pcm = np.clip(np.round(data * 32767), -32768, 32767).astype("<i2")

    header_size, zone_size = 64, 36
    zones_off = header_size
    data_off = zones_off + zone_size * len(zones)
    data_off = (data_off + 15) & ~15
    out = bytearray(struct.pack("<4sIIIIII36x", b"PNO1", 1, args.rate, len(zones),
                                zones_off, data_off, pcm.nbytes))
    for z in zones:
        out += struct.pack("<BBBBBBHIIIIffI", z["root"], z["lo_note"], z["hi_note"], z["lo_vel"],
                           z["hi_vel"], z["layer"], 0, z["start"], z["loop_start"], z["loop_end"],
                           z["end"], z["tau"], 1.0, 0)
    out += bytes(data_off - len(out))
    out += pcm.tobytes()
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "wb") as f:
        f.write(out)

    worst = sorted(zones, key=lambda z: z["corr"])[:5]
    print(f"bank: {len(zones)} zones, {pcm.nbytes / 1e6:.2f} MB samples, {len(out) / 1e6:.2f} MB total")
    print("loop match (1.0 = perfect), worst:", [(z["root"], z["layer"], round(z["corr"], 3)) for z in worst])
    print("decay tau range: %.1f .. %.1f s" % (min(z["tau"] for z in zones), max(z["tau"] for z in zones)))
    return zones, pcm.astype(np.float64) / 32767.0


# --------------------------------------------------------------------------- preview

def render_note(zones, data, rate, out_rate, note, vel, dur, release):
    """Same algorithm as main/synth.c: pick zone, cubic interpolation, loop, decay, release."""
    z = next(z for z in zones if z["lo_note"] <= note <= z["hi_note"] and z["lo_vel"] <= vel <= z["hi_vel"])
    step = 2 ** ((note - z["root"]) / 12) * rate / out_rate
    n_out = int((dur + release * 6) * out_rate)
    p = z["start"] + 1 + np.arange(n_out) * step   # the firmware starts at start + 1 too
    ls, le = z["loop_start"], z["loop_end"]
    over = p >= le
    p[over] = ls + (p[over] - ls) % (le - ls)
    i = np.floor(p).astype(int)
    t = p - i
    xm1, x0, x1, x2 = data[i - 1], data[i], data[i + 1], data[i + 2]
    c1 = 0.5 * (x1 - xm1)
    c2 = xm1 - 2.5 * x0 + 2 * x1 - 0.5 * x2
    c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1)
    s = ((c3 * t + c2) * t + c1) * t + x0
    # decay once the loop is reached (time measured in source samples)
    src_t = (np.arange(n_out) * step - (ls - z["start"] - 1)) / rate
    env = np.where(src_t > 0, np.exp(-np.maximum(src_t, 0) / z["tau"]), 1.0)
    # release (dampers); the top 1.5 octaves of a piano have no dampers
    rel_tau = release if note < 89 else 1.2   # NO_DAMPER_NOTE / NO_DAMPER_TAU in synth.c
    tt = np.arange(n_out) / out_rate
    env *= np.where(tt > dur, np.exp(-(tt - dur) / rel_tau), 1.0)
    gain = (0.6 + 0.4 * (vel - z["lo_vel"]) / max(1, z["hi_vel"] - z["lo_vel"]))
    return s * env * gain


def phrase():
    events = []   # (start s, note, vel, dur s)
    t = 0.0
    for k, n in enumerate([60, 62, 64, 65, 67, 69, 71, 72]):          # C major scale, mf
        events.append((t, n, 70, 0.35)); t += 0.4
    t += 0.4
    for chord, v in [((48, 60, 64, 67), 50), ((53, 60, 65, 69), 80), ((55, 59, 62, 67), 110), ((48, 60, 64, 72), 127)]:
        for n in chord:
            events.append((t, n, v, 1.1))
        t += 1.3
    t += 0.3
    for n in [21, 33, 45, 57, 69, 81, 93, 105]:                       # A0..A7 at forte
        events.append((t, n, 100, 0.9)); t += 1.0
    for v in [20, 45, 70, 95, 120]:                                    # velocity ramp on one key
        events.append((t, 64, v, 0.6)); t += 0.7
    t += 0.3
    events.append((t, 36, 90, 5.0)); events.append((t, 48, 70, 5.0))  # long low notes: loop and decay
    t += 6.0
    return events, t


def preview(zones, data, rate, path, out_rate=44100):
    events, t = phrase()
    out = np.zeros(int((t + 2) * out_rate))
    for (start, n, v, d) in events:
        s = render_note(zones, data, rate, out_rate, n, v, d, 0.12)   # DAMPER_TAU in synth.c
        i0 = int(start * out_rate)
        seg = out[i0:i0 + len(s)]
        seg += s[:len(seg)]
    out *= 0.9 / max(1e-9, np.max(np.abs(out)))
    wavfile.write(path, out_rate, (out * 32767).astype(np.int16))
    print(f"preview: {path} ({t:.0f} s)")


def reference(args, path, out_rate=44100):
    """The same test phrase from the original recordings (every sampled note and layer,
    stereo, full length, no loops), to hear what the reduction costs."""
    src = open_source(args)
    notes = src.notes
    cache = {}

    def note_audio(note, v, dur):
        root = min(notes, key=lambda n: abs(n - note))
        layer = src.layer_for(v)
        key = (root, layer)
        if key not in cache:
            x, sr = src.load(root, layer, out_rate, mono=False)
            mono = x.mean(axis=1)
            start = len(mono) - len(trim_start(mono))
            cache[key] = x[start:]
        x = cache[key]
        step = 2 ** ((note - root) / 12)
        n_out = min(int((dur + 0.9) * out_rate), int((len(x) - 2) / step))
        p = np.arange(n_out) * step
        i = p.astype(int); t = (p - i)[:, None]
        y = x[i] * (1 - t) + x[i + 1] * t
        tt = np.arange(n_out) / out_rate
        rel = 0.12 if note < 89 else 1.2   # same dampers as the firmware
        return y * np.where(tt > dur, np.exp(-(tt - dur) / rel), 1.0)[:, None]

    events, t = phrase()
    out = np.zeros((int((t + 2) * out_rate), 2))
    for (start, n, v, d) in events:
        y = note_audio(n, v, d)
        i0 = int(start * out_rate)
        seg = out[i0:i0 + len(y)]
        seg += y[:len(seg)]
    out *= 0.9 / max(1e-9, np.max(np.abs(out)))
    wavfile.write(path, out_rate, (out * 32767).astype(np.int16))
    print(f"reference: {path}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", help="extracted Salamander folder")
    ap.add_argument("--sfz", help="any SFZ instrument instead (e.g. Piano in 162); pedal-up, first round robin")
    ap.add_argument("--note-step", type=int, default=0,
                    help="keep every Nth key from A0 (default: 3 for --sfz, all for Salamander)")
    ap.add_argument("--out", required=True, help="bank file to write")
    ap.add_argument("--rate", type=int, default=32000)
    ap.add_argument("--layers", help="velocity layers to keep (default: 3 spread over the range)")
    ap.add_argument("--preview", help="also render a test phrase to this WAV")
    ap.add_argument("--reference", help="render the same phrase from the original recordings")
    args = ap.parse_args()
    if not args.src and not args.sfz:
        ap.error("give --src (Salamander) or --sfz")
    if args.note_step == 0:
        args.note_step = 3 if args.sfz else 1
    zones, data = build(args)
    if args.preview:
        preview(zones, data, args.rate, args.preview)
    if args.reference:
        reference(args, args.reference)


if __name__ == "__main__":
    main()
