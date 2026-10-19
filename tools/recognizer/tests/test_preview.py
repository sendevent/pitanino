"""The A/B preview: our notes sounded on the original's own beat times."""
import os

import numpy as np
import pytest

import recognize as R


def peak_hz(y, sr=R.SR):
    spec = np.abs(np.fft.rfft(y * np.hanning(len(y))))
    return np.fft.rfftfreq(len(y), 1 / sr)[np.argmax(spec)]


def rms(y):
    return float(np.sqrt(np.mean(y ** 2))) if len(y) else 0.0


# ------------------------------------------------------------------ synth

def test_synth_note_sounds_at_its_time_and_pitch():
    y = R.synth([(0.5, 0.4, 69, 100)], 1.5)
    assert len(y) == int(1.5 * R.SR)
    sr = R.SR
    assert rms(y[:int(0.49 * sr)]) == 0.0                      # silent before
    assert peak_hz(y[int(0.55 * sr):int(0.85 * sr)]) == pytest.approx(440, abs=4)
    assert rms(y[int(1.2 * sr):]) < 1e-6                       # let go: dur + 0.25 s release


def test_synth_louder_with_velocity_and_mixes_notes():
    soft = R.synth([(0.1, 0.3, 60, 20)], 0.5)
    loud = R.synth([(0.1, 0.3, 60, 127)], 0.5)
    assert rms(loud) > 2 * rms(soft)
    chord = R.synth([(0.1, 0.3, 60, 100), (0.1, 0.3, 67, 100)], 0.5)
    assert rms(chord) > rms(R.synth([(0.1, 0.3, 60, 100)], 0.5))


def test_synth_skips_notes_before_the_start_and_clips_at_the_end():
    y = R.synth([(-0.2, 0.5, 60, 100), (0.9, 2.0, 64, 100)], 1.0)
    assert len(y) == R.SR
    assert rms(y[:int(0.85 * R.SR)]) == 0.0


def test_synth_very_high_note_has_no_aliasing_harmonics():
    y = R.synth([(0.0, 0.3, 120, 100)], 0.4)                     # 8.4 kHz: harmonics above Nyquist dropped
    assert np.isfinite(y).all()
    assert peak_hz(y[:int(0.3 * R.SR)]) == pytest.approx(440 * 2 ** (51 / 12), rel=0.01)


# ------------------------------------------------------------------ render_preview

def test_preview_follows_the_original_beats_and_has_three_parts(tmp_path):
    # the original drifts: beats 0.5 s apart, then 0.6 s
    beats = np.concatenate([np.arange(0, 4, 0.5), 4 + np.arange(0, 20) * 0.6])
    grid = R.BeatGrid(beats)
    mid = str(tmp_path / "device.mid")
    # quarter notes from the song start; the song starts at beat 6 (3.0 s)
    R.write_grid_midi(mid, [[0, 4, 60, 1.0], [4, 4, 62, 1.0], [8, 4, 64, 1.0], [12, 4, 65, 1.0]], 16, (4, 4),
                      120.0, 0)
    song = np.zeros((2, 10 * R.SR), dtype=np.float32)
    song[:, int(3.0 * R.SR):] = 0.1
    t_a, t_b = 2.7, 7.0
    notes = R.render_preview(str(tmp_path / "preview_ab.wav"), song, grid, mid, 6.0, 1.0, t_a, t_b)
    starts = [round(n[0] + t_a, 3) for n in notes]
    assert starts == [3.0, 3.5, 4.0, 4.6]                       # beat 8 is where the beats slow down
    assert [round(n[1], 3) for n in notes] == [0.5, 0.5, 0.6, 0.6]
    ab, sr = R.read_wav(str(tmp_path / "preview_ab.wav"))
    part = int((t_b - t_a) * R.SR)
    gap = int(0.8 * R.SR)
    assert sr == R.SR and abs(ab.shape[1] - (3 * part + 2 * gap)) <= 2
    ours, _ = R.read_wav(str(tmp_path / "ours.wav"))
    assert abs(ours.shape[1] - part) <= 2
    assert np.abs(ab).max() <= 1.0
    # the original comes first, ours second: our first note sounds 0.3 s into part two
    o = ab[0, part + gap:2 * part + gap]
    assert rms(o[:int(0.28 * R.SR)]) < 1e-4 and rms(o[int(0.32 * R.SR):int(0.5 * R.SR)]) > 0.01


def test_preview_compound_meter_beats_are_dotted_quarters(tmp_path):
    grid = R.BeatGrid(np.arange(0, 20, 0.75))                    # 80 dotted-quarter beats a minute
    mid = str(tmp_path / "device.mid")
    R.write_grid_midi(mid, [[0, 6, 60, 1.0], [6, 6, 62, 1.0]], 16, (6, 8), 120.0, 0)
    song = np.zeros((2, 6 * R.SR), dtype=np.float32)
    notes = R.render_preview(str(tmp_path / "p.wav"), song, grid, mid, 0.0, 1.5, 0.0, 3.0)
    assert [round(n[0], 3) for n in notes] == [0.0, 0.75]


def test_preview_original_shorter_than_the_window(tmp_path):
    grid = R.BeatGrid(np.arange(0, 20, 0.5))
    mid = str(tmp_path / "device.mid")
    R.write_grid_midi(mid, [[0, 4, 60, 1.0]], 16, (4, 4), 120.0, 0)
    song = np.ones((2, int(1.0 * R.SR)), dtype=np.float32) * 0.1  # the recording ends at 1 s
    R.render_preview(str(tmp_path / "p.wav"), song, grid, mid, 0.0, 1.0, 0.0, 2.0)
    assert os.path.exists(tmp_path / "p.wav")
