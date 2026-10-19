"""The beat grid: seconds <-> beats, tracking, overrides, and where the passage's bars fall."""
import numpy as np
import pytest

import recognize as R
from conftest import args, steady_grid


def clicks(bpm, seconds, sr=R.SR, first=0.5, accent_every=4):
    """A click track (stereo, like a decoded song): a short decaying 1 kHz blip per beat."""
    y = np.zeros(int(seconds * sr), dtype=np.float32)
    blip = np.sin(2 * np.pi * 1000 * np.arange(int(0.03 * sr)) / sr) * np.exp(-np.arange(int(0.03 * sr)) / (0.005 * sr))
    times = np.arange(first, seconds - 0.1, 60.0 / bpm)
    for i, t in enumerate(times):
        i0 = int(t * sr)
        y[i0:i0 + len(blip)] += blip * (1.0 if i % accent_every == 0 else 0.6)
    return np.stack([y, y]), times


# ------------------------------------------------------------------ BeatGrid

def test_grid_maps_both_ways_and_interpolates():
    g = R.BeatGrid([1.0, 1.5, 2.0, 2.6, 3.2])
    assert g.beat(1.5) == pytest.approx(1.0)
    assert g.beat(2.3) == pytest.approx(2.5)                # halfway through a longer beat
    assert g.sec(3.5) == pytest.approx(2.9)
    for b in (0.0, 0.25, 1.7, 3.9):
        assert g.beat(g.sec(b)) == pytest.approx(b)


def test_grid_extends_past_the_tracked_beats():
    g = R.BeatGrid([1.0, 1.5, 2.0, 2.5])
    assert g.beat(0.0) == pytest.approx(-2.0)                # before the first tracked beat
    assert g.sec(10) == pytest.approx(6.0)                   # after the last
    assert g.period == pytest.approx(0.5)


def test_bpm_near_is_local():
    beats = np.concatenate([np.arange(0, 10, 0.5), 10 + np.arange(0, 10, 0.4)])
    g = R.BeatGrid(beats)
    assert g.bpm_near(0, 8) == pytest.approx(120)
    assert g.bpm_near(24, 32) == pytest.approx(150)


# ------------------------------------------------------------------ track_beats

def test_snap_beats_to_attack_starts():
    beats = [1.018, 1.518, 2.019, 2.52]
    onsets = [1.0, 1.5, 1.75, 2.49]                       # no attack near 2.019 (a held chord)
    assert list(R.snap_beats(beats, onsets)) == [1.0, 1.5, 2.019, 2.49]
    assert list(R.snap_beats(beats, [])) == beats
    # an off-beat attack 60 ms away is not this beat's
    assert list(R.snap_beats([3.0], [2.94, 3.06])) == [3.0]


def test_steady_grid_from_bpm_and_downbeat():
    song = np.zeros((2, R.SR * 30), dtype=np.float32)
    g, how = R.track_beats(song, args(bpm=128.0, downbeat="0:10.25"), 10.0, 20.0)
    assert "steady" in how
    assert g.beat(10.25) == pytest.approx(round(g.beat(10.25)))     # the downbeat is a beat
    assert g.bpm_near(0, 16) == pytest.approx(128)
    assert g.sec(np.round(g.beat(10.25)) + 4) == pytest.approx(10.25 + 4 * 60 / 128)
    assert g.t[32] >= 0                                               # tracked beats start at 0 s or later


def test_tracker_finds_tempo_and_beats_of_a_click_track():
    song, times = clicks(100, 20)
    g, how = R.track_beats(song, args(), 2.0, 15.0)
    assert "estimated" in how
    assert g.bpm_near(g.beat(3.0), g.beat(15.0)) == pytest.approx(100, abs=1.5)
    # the grid's beats sit on the clicks (librosa alone is 15-20 ms late: a sixteenth
    # at 120 bpm is 125 ms, so that lag would eat a third of the rounding margin)
    for t in times[4:-4]:
        assert abs(g.sec(np.round(g.beat(t))) - t) < 0.015


def test_tracker_with_bpm_given_follows_it():
    song, _ = clicks(100, 20)
    g, how = R.track_beats(song, args(bpm=100.0), 2.0, 15.0)
    assert "fixed by --bpm" in how
    assert g.bpm_near(g.beat(3.0), g.beat(15.0)) == pytest.approx(100, abs=1.5)


def test_tracker_gives_up_on_silence_with_advice():
    song = np.zeros((2, R.SR * 10), dtype=np.float32)
    with pytest.raises(SystemExit, match="--bpm and --downbeat"):
        R.track_beats(song, args(), 1.0, 5.0)


# ------------------------------------------------------------------ plan_passage

def test_bar_one_is_the_beat_nearest_from():
    g = steady_grid(120)                                     # beat k at k/2 s
    b_start, n_bars = R.plan_passage(g, 2.1, 10.0, None, 4)
    assert b_start == 4.0 and n_bars == 4


def test_downbeat_overrides_from():
    b_start, n_bars = R.plan_passage(steady_grid(120), 2.1, 10.0, 3.0, 4)
    assert b_start == 6.0 and n_bars == 4                   # (20 - 6) / 4 = 3.5 -> 4 bars


def test_bars_end_on_the_bar_line_nearest_to():
    g = steady_grid(120)
    assert R.plan_passage(g, 0.0, 7.4, None, 4)[1] == 4      # beat 14.8: 3.7 bars -> 4
    assert R.plan_passage(g, 0.0, 6.9, None, 4)[1] == 3      # beat 13.8: 3.45 bars -> 3
    assert R.plan_passage(g, 0.0, 6.9, None, 3)[1] == 5      # 3/4: 4.6 bars -> 5


def test_at_least_one_bar():
    assert R.plan_passage(steady_grid(120), 2.0, 2.2, None, 4)[1] == 1
