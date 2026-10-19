"""Audio in, notes out: decoding, attacks, pYIN and Basic Pitch on signals with known notes."""
import os

import numpy as np
import pytest
import soundfile as sf

import recognize as R
from conftest import args, plucked, tone, track

SR = 22050


def wav(tmp_path, y, sr=SR, name="stem.wav"):
    p = str(tmp_path / name)
    sf.write(p, np.asarray(y).T if np.ndim(y) == 2 else y, sr)
    return p


def near(a, b, tol):
    return abs(a - b) <= tol


# ------------------------------------------------------------------ audio files

def test_load_audio_whole_and_a_range(tmp_path):
    t = np.arange(2 * R.SR) / R.SR
    left, right = np.sin(2 * np.pi * 440 * t), np.zeros_like(t)
    p = wav(tmp_path, np.stack([left, right]) * 0.5, sr=R.SR, name="song.flac")
    y = R.load_audio(p)
    assert y.shape == (2, 2 * R.SR)
    assert np.abs(y[0]).max() > 0.4 and np.abs(y[1]).max() < 1e-3      # channels kept apart
    part = R.load_audio(p, start=0.5, end=1.5)
    assert abs(part.shape[1] - R.SR) < 50
    mono = R.load_audio(p, mono=True)
    assert mono.shape[0] == 1


def test_load_audio_resamples(tmp_path):
    p = wav(tmp_path, np.zeros(48000, dtype=np.float32), sr=48000, name="a48k.wav")
    assert R.load_audio(p).shape == (2, R.SR)


def test_load_audio_missing_file_fails_loudly(tmp_path):
    with pytest.raises(Exception):
        R.load_audio(str(tmp_path / "nope.mp3"))


def test_write_and_read_wav_roundtrip(tmp_path):
    y = (np.random.default_rng(0).uniform(-0.5, 0.5, (2, 1000))).astype(np.float32)
    p = str(tmp_path / "x.wav")
    R.write_wav(p, y)
    back, sr = R.read_wav(p)
    assert sr == R.SR and back.shape == (2, 1000)
    assert np.allclose(back, y, atol=1e-4)                 # 16-bit
    R.write_wav(p, y[0])                                   # mono too
    assert R.read_wav(p)[0].shape == (1, 1000)


# ------------------------------------------------------------------ attacks

def restruck_tone(dip_to, total=2.0, at=1.0):
    """A held A4 whose loudness dips to `dip_to` just before `at` and comes back: a
    re-struck note (dip_to small) or a held one with a wobble (dip_to near 1)."""
    y = tone(track([(0.2, total, 69)], total=total)) * 0.4
    env = np.ones_like(y)
    i0, i1 = int((at - 0.06) * SR), int(at * SR)
    env[i0:i1] = dip_to
    return y * env


def frames_near(frames, t, tol=0.035):
    return [f for f in frames if abs(f * R.HOP / SR - t) < tol]


def test_attack_where_a_note_is_struck_again():
    a = R.attacks(restruck_tone(0.05), SR, R.RESTRUCK)
    assert frames_near(a, 1.0)
    assert frames_near(a, 0.2)                              # the first strike too


def test_hihat_bleed_on_a_held_note_is_not_a_restrike():
    import librosa
    y = restruck_tone(1.0)                                  # no dip: one held note
    burst = np.random.default_rng(1).normal(0, 0.12, int(0.02 * SR)) * np.exp(-np.arange(int(0.02 * SR)) / 80)
    for t in (0.6, 1.0, 1.4):                               # hi-hats leaking into the stem
        y[int(t * SR):int(t * SR) + len(burst)] += burst
    onsets = librosa.onset.onset_detect(y=y, sr=SR, hop_length=R.HOP)
    assert frames_near(onsets, 1.0)                         # the onset detector does fire on it ...
    assert not frames_near(R.attacks(y, SR, R.RESTRUCK), 1.0)  # ... but it is no re-strike
    assert not frames_near(R.attacks(y, SR, R.RESTRUCK), 0.6)


def test_stem_attack_times_in_seconds(tmp_path):
    p = wav(tmp_path, plucked([(0.5, 1.0, 60), (1.0, 1.5, 60), (1.5, 2.2, 64)]), name="p.wav")
    t = R.stem_attack_times(p)
    for want in (0.5, 1.0, 1.5):
        assert any(near(x, want, 0.03) for x in t), (want, t)


# ------------------------------------------------------------------ pYIN

def test_snap_start_goes_to_the_nearest_attack_either_way():
    assert R.snap_start(100, [96, 140], back=8, ahead=10) == 96             # voiced early... or late
    assert R.snap_start(100, [93, 104], back=8, ahead=10) == 104            # nearest wins
    assert R.snap_start(100, [80, 120], back=8, ahead=10) == 100            # none near: as pYIN says
    assert R.snap_start(100, [], back=8, ahead=10) == 100


def test_departure_finds_where_the_pitch_began_to_leave():
    # C5 held, then sliding down to B4: noticed at frame 14, the slide began at frame 9
    midi = np.array([72.09] * 9 + [71.89, 71.79, 71.69, 71.49, 71.29, 71.09, 70.99])
    assert R.departure(midi, 0, 14, 72.09, limit=10) == 9
    # a clean jump: the change is where it was noticed
    midi = np.array([72.0] * 10 + [71.0] * 5)
    assert R.departure(midi, 0, 10, 72.0, limit=10) == 10


def test_departure_ignores_pyins_one_bin_wobble():
    # a held A4 read as 68.99 and 69.09 (pYIN's 0.1-semitone bins), median 68.99
    midi = np.array([68.99] * 8 + [69.09] * 20 + [69.19])
    assert R.departure(midi, 0, 29, 68.99, limit=40) == 28


def test_departure_stays_within_the_note_and_the_limit():
    midi = np.array([71.5] * 30)
    assert R.departure(midi, 0, 5, 72.0, limit=10) == 1           # not past the note's start
    assert R.departure(midi, 0, 29, 72.0, limit=8) == 21          # not further back than the limit


def pyin(tmp_path, y):
    return R.transcribe_pyin(wav(tmp_path, y), args(min_ms=None))[0]


def test_pyin_a_plain_melody(tmp_path):
    segs = [(0.3, 0.8, 64), (0.8, 1.05, 59), (1.05, 1.3, 60), (1.3, 1.8, 62), (1.8, 2.3, 57)]
    notes = pyin(tmp_path, tone(track(segs, total=2.6)) * 0.4)
    assert [n[2] for n in notes] == [64, 59, 60, 62, 57]
    for (s, e, p), n in zip(segs, notes):
        assert near(n[0], s, 0.04), (n, s)


def test_pyin_vibrato_is_one_note(tmp_path):
    t = np.arange(int(1.6 * SR)) / SR
    p = 69 + 0.4 * np.sin(2 * np.pi * 5.5 * t)             # +-40 cents at 5.5 Hz, like a singer
    p[:int(0.2 * SR)] = np.nan
    p[int(1.4 * SR):] = np.nan
    notes = pyin(tmp_path, tone(p) * 0.4)
    assert [n[2] for n in notes] == [69]


def test_pyin_slow_glide_still_splits(tmp_path):
    # C5 sliding to B4 over 90 ms: a reference that followed the slide never split it
    n = int(2.0 * SR)
    p = np.full(n, np.nan)
    p[int(0.3 * SR):int(1.0 * SR)] = 72
    g0, g1 = int(1.0 * SR), int(1.09 * SR)
    p[g0:g1] = np.linspace(72, 71, g1 - g0)
    p[g1:int(1.7 * SR)] = 71
    notes = pyin(tmp_path, tone(p) * 0.4)
    assert [x[2] for x in notes] == [72, 71]
    assert near(notes[1][0], 1.0, 0.03)                    # where the slide began


def test_pyin_same_pitch_sung_again_is_two_notes(tmp_path):
    y = tone(track([(0.3, 1.6, 64)], total=2.0)) * 0.4
    env = np.ones_like(y)
    env[int(0.88 * SR):int(0.95 * SR)] = 0.03              # a breath between two syllables
    notes = pyin(tmp_path, y * env)
    assert [x[2] for x in notes] == [64, 64]
    assert near(notes[1][0], 0.95, 0.05)


def test_pyin_slow_swell_starts_on_the_attack_not_late(tmp_path):
    y = tone(track([(0.5, 1.5, 67)], total=2.0)) * 0.4
    env = np.ones_like(y)
    i0 = int(0.5 * SR)
    env[i0:i0 + int(0.12 * SR)] = np.linspace(0.05, 1, int(0.12 * SR)) ** 2
    notes = pyin(tmp_path, y * env)
    assert [x[2] for x in notes] == [67]
    assert near(notes[0][0], 0.5, 0.06)


def test_pyin_ends_are_not_late(tmp_path):
    # the window keeps a note voiced ~50 ms after it ends; a late end turns rests into notes
    notes = pyin(tmp_path, tone(track([(0.6, 1.2, 64)], total=1.6)) * 0.4)
    assert len(notes) == 1
    assert near(notes[0][0], 0.6, 0.02) and near(notes[0][1], 1.2, 0.02)


def test_pyin_change_across_an_unvoiced_blip_starts_where_the_pitch_left(tmp_path):
    # C5 bending up for 12 ms, 2 unvoiced frames, then E5: one change, not a rest
    sr = SR
    p = np.full(int(1.6 * sr), np.nan)
    p[int(0.2 * sr):int(1.0 * sr)] = 72
    p[int(1.0 * sr):int(1.012 * sr)] = 72.3
    p[int(1.035 * sr):int(1.5 * sr)] = 76
    notes = pyin(tmp_path, tone(p) * 0.4)
    assert [x[2] for x in notes] == [72, 76]
    assert near(notes[1][0], 1.0, 0.03)


def test_pyin_silence_gives_nothing(tmp_path):
    assert pyin(tmp_path, np.zeros(SR, dtype=np.float32)) == []


def test_pyin_min_ms_drops_blips(tmp_path):
    y = tone(track([(0.3, 0.34, 72), (0.6, 1.2, 64)], total=1.5)) * 0.4
    notes = R.transcribe_pyin(wav(tmp_path, y), args(min_ms=80))[0]
    assert [x[2] for x in notes] == [64]


# ------------------------------------------------------------------ Basic Pitch

def has(notes, s, p, tol=0.04):
    return any(n[2] == p and near(n[0], s, tol) for n in notes)


def test_basic_pitch_finds_plucked_notes_and_restrikes(tmp_path):
    melody = [(0.5, 1.0, 60), (1.0, 1.25, 64), (1.25, 1.5, 64), (1.5, 2.0, 67), (2.0, 2.5, 72)]
    notes, name = R.transcribe_basic_pitch(wav(tmp_path, plucked(melody)), "other", args())
    assert "Basic Pitch" in name
    assert notes == sorted(notes)
    for s, e, p in melody:
        assert has(notes, s, p), (s, p)          # every note, the re-struck E4 twice
    # what else it reports is overtones (cleanup's drop_harmonics removes them)
    rep = {"harmonics": 0}
    clean = R.drop_harmonics(R.normalize_amp(notes), rep)
    assert sorted((round(n[0], 1), n[2]) for n in clean) == [(0.5, 60), (1.0, 64), (1.2, 64), (1.5, 67), (2.0, 72)]


def test_basic_pitch_bass_settings_reach_low_notes(tmp_path):
    riff = [(0.5, 1.0, 40), (1.0, 1.25, 43), (1.25, 1.75, 38), (1.75, 2.5, 36)]   # E2 G2 D2 C2
    notes, _ = R.transcribe_basic_pitch(wav(tmp_path, plucked(riff)), "bass", args())
    for s, e, p in riff:
        assert has(notes, s, p), (s, p)
    assert min(n[2] for n in notes) == 36


def test_basic_pitch_settings_per_stem_and_overrides(monkeypatch, tmp_path):
    import basic_pitch.inference as bpi
    seen = {}

    def fake_predict(path, model, **kw):
        seen.update(kw)
        return None, None, [(1.0, 1.5, 60, 0.7, []), (0.5, 0.9, 62, 0.6, [])]

    monkeypatch.setattr(bpi, "predict", fake_predict)
    notes, name = R.transcribe_basic_pitch("x.wav", "vocals", args())
    assert seen["onset_threshold"] == 0.6 and seen["frame_threshold"] == 0.4
    assert seen["minimum_frequency"] == 70 and seen["maximum_frequency"] == 1100
    assert notes == [(0.5, 0.9, 62, 0.6), (1.0, 1.5, 60, 0.7)]          # sorted, bends dropped
    R.transcribe_basic_pitch("x.wav", "bass", args(onset=0.3, frame=0.2, min_ms=40))
    assert (seen["onset_threshold"], seen["frame_threshold"], seen["minimum_note_length"]) == (0.3, 0.2, 40)
    assert seen["maximum_frequency"] == 500
    assert "onset 0.3" in R.transcribe_basic_pitch("x.wav", "bass", args(onset=0.3))[1]
