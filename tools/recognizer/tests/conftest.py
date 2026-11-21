"""Shared helpers: synthetic signals, a steady beat grid, recognize's argument object."""
import os
import sys
from types import SimpleNamespace

import numpy as np
import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import recognize as R  # noqa: E402


def hz(p):
    return 440.0 * 2 ** ((p - 69) / 12)


def tone(pitches, sr=22050, harmonics=((1, 1.0), (2, 0.5), (3, 0.25))):
    """A pitch track (one MIDI pitch, or nan for silence, per sample) -> a harmonic tone
    with continuous phase, so glides and vibrato are real glides and vibrato."""
    f = np.where(np.isnan(pitches), 0.0, hz(np.nan_to_num(pitches, nan=69.0)))
    phase = 2 * np.pi * np.cumsum(f) / sr
    y = sum(a * np.sin(h * phase) for h, a in harmonics)
    return (y * ~np.isnan(pitches)).astype(np.float32)


def track(segments, sr=22050, total=None):
    """[(start s, end s, pitch)] -> a per-sample pitch track (nan = silence)."""
    n = int((total or max(e for _, e, _ in segments)) * sr)
    p = np.full(n, np.nan)
    for s, e, pitch in segments:
        p[int(s * sr):int(e * sr)] = pitch
    return p


def plucked(notes, sr=22050, total=None, decay=3.0):
    """[(start, end, pitch)] -> a plucked/piano-like signal (sharp attack, decay)."""
    n = int((total or max(e for _, e, _ in notes) + 0.5) * sr)
    y = np.zeros(n, dtype=np.float32)
    for s, e, p in notes:
        t = np.arange(int((e - s) * sr)) / sr
        env = np.exp(-decay * t) * np.minimum(1, t / 0.003) * np.clip((e - s - t) / 0.02, 0, 1)
        seg = sum(a * np.sin(2 * np.pi * hz(p) * h * t) for h, a in ((1, 1.0), (2, 0.5), (3, 0.3), (4, 0.15)))
        i0 = int(s * sr)
        y[i0:i0 + len(t)] += (0.5 * env * seg).astype(np.float32)
    return y


def steady_grid(bpm=120.0, first=0.0, n=200):
    return R.BeatGrid(first + 60.0 / bpm * np.arange(n))


def args(**kw):
    """The namespace recognize's functions read (as parse_args would build it)."""
    base = dict(audio="song.wav", t_from="0:00", t_to="0:08", part="bass", hand="left", key="auto", grid=16,
                meter="4/4", title="Test Song", composer="", transpose=0, bpm=None, downbeat=None, pickup=0,
                transcriber="auto", onset=None, frame=None, min_ms=None, legato=1, model="htdemucs",
                slug=None, out=None, whole=False, hands=None, right=None, left=None)
    base.update(kw)
    return SimpleNamespace(**base)


def new_report():
    return {"merged": 0, "short": 0, "polyphony": 0, "harmonics": 0, "octave_fixed": [], "folded": []}


@pytest.fixture(scope="session")
def songcheck_exe(tmp_path_factory):
    return R.songcheck_bin(str(tmp_path_factory.mktemp("bin")))
