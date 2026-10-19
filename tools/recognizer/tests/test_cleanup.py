"""Cleanup: raw note events -> one clean line on the grid. Where the quality comes from."""
import numpy as np
import pytest

import recognize as R
from conftest import new_report, steady_grid

NO_ATTACKS = np.array([])


# ------------------------------------------------------------------ normalize_amp

def test_normalize_amp_scales_to_the_loud_notes_and_caps_at_one():
    notes = [(0, 1, 60, a) for a in (0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 5.0)]
    out = R.normalize_amp(notes)
    assert max(n[3] for n in out) == 1.0
    assert out[0][3] == pytest.approx(0.1 / np.percentile([n[3] for n in notes], 90))
    assert [n[:3] for n in out] == [n[:3] for n in notes]


def test_normalize_amp_silence_and_empty():
    assert R.normalize_amp([]) == []
    assert R.normalize_amp([(0, 1, 60, 0.0)]) == [(0, 1, 60, 0.0)]     # no division by zero


# ------------------------------------------------------------------ drop_harmonics

def test_overtones_starting_with_a_louder_note_are_dropped():
    rep = new_report()
    notes = [(0.499, 0.998, 60, 0.71), (0.499, 0.604, 72, 0.39),      # C4 and its octave
             (1.474, 1.987, 67, 0.73), (1.486, 1.683, 86, 0.34),      # G4 and its twelfth (D6)
             (2.0, 2.5, 48, 0.8), (2.01, 2.3, 72, 0.3)]               # C3 and two octaves up
    assert R.drop_harmonics(notes, rep) == [notes[0], notes[2], notes[4]]
    assert rep["harmonics"] == 3


@pytest.mark.parametrize("other", [
    (0.5, 1.0, 72, 0.69),          # as loud: a melody doubled in octaves, or a real chord
    (0.7, 1.0, 72, 0.3),           # starts later: a note of its own
    (0.5, 1.0, 71, 0.3),           # a major seventh is no overtone
    (0.5, 1.0, 64, 0.3),           # a third (the 5th harmonic is too weak to matter)
])
def test_notes_that_are_not_overtones_stay(other):
    notes = [(0.5, 1.0, 60, 0.75), other]
    assert R.drop_harmonics(notes, new_report()) == notes


def test_the_fundamental_is_never_dropped_as_its_own_overtone():
    notes = [(0.5, 1.0, 60, 0.3), (0.5, 1.0, 72, 0.9)]    # the octave is the loud one: keep both
    assert R.drop_harmonics(notes, new_report()) == notes


# ------------------------------------------------------------------ merge_retriggers

def test_merge_held_note_split_by_vibrato():
    rep = new_report()
    out = R.merge_retriggers([(1.0, 1.4, 64, 0.8), (1.4, 2.0, 64, 0.7)], NO_ATTACKS, rep)
    assert out == [(1.0, 2.0, 64, 0.8)]
    assert rep["merged"] == 1


def test_restruck_note_with_no_gap_stays_two():
    # Basic Pitch cuts a re-struck note with no gap: only the attack in the audio tells
    rep = new_report()
    notes = [(1.0, 1.5, 57, 0.8), (1.5, 2.0, 57, 0.8)]
    out = R.merge_retriggers(notes, np.array([1.0, 1.51]), rep)
    assert out == notes
    assert rep["merged"] == 0


def test_attack_must_be_near_the_second_start():
    notes = [(1.0, 1.5, 57, 0.8), (1.5, 2.0, 57, 0.8)]
    assert len(R.merge_retriggers(notes, np.array([1.0, 1.6]), new_report())) == 1     # 100 ms off: not it


def test_a_real_gap_keeps_notes_apart():
    notes = [(1.0, 1.4, 60, 0.8), (1.5, 2.0, 60, 0.8)]
    assert R.merge_retriggers(notes, NO_ATTACKS, new_report()) == notes


def test_different_pitches_never_merge():
    notes = [(1.0, 1.5, 60, 0.8), (1.5, 2.0, 61, 0.8)]
    assert R.merge_retriggers(notes, NO_ATTACKS, new_report()) == notes


def test_ghost_before_a_louder_note_gives_the_louder_start():
    # a faint short C3 90 ms before the real one: the note starts with the real one
    rep = new_report()
    out = R.merge_retriggers([(5.726, 5.819, 48, 0.30), (5.819, 6.772, 48, 0.76)], NO_ATTACKS, rep)
    assert out == [(5.819, 6.772, 48, 0.76)]
    assert rep["merged"] == 1


def test_long_quiet_first_part_is_not_a_ghost():
    out = R.merge_retriggers([(1.0, 1.5, 48, 0.3), (1.5, 2.0, 48, 0.9)], NO_ATTACKS, new_report())
    assert out == [(1.0, 2.0, 48, 0.3)]


def test_merge_looks_past_a_note_of_another_pitch():
    # a faint C4 sat between two fragments of a held C3 and hid it from the merge
    notes = [(13.557, 14.405, 48, 0.77), (13.719, 13.824, 60, 0.33), (14.405, 14.510, 48, 0.58)]
    out = R.merge_retriggers(notes, NO_ATTACKS, new_report())
    assert (13.557, 14.510, 48, 0.77) in out
    assert len(out) == 2


def test_merge_output_is_in_time_order():
    notes = [(2.0, 2.5, 50, 0.8), (0.0, 1.0, 60, 0.8), (1.0, 1.9, 60, 0.8)]
    out = R.merge_retriggers(notes, NO_ATTACKS, new_report())
    assert out == sorted(out)


# ------------------------------------------------------------------ fix_octaves

def line(pitches, ln=4):
    return [(i * ln, (i + 1) * ln, p, 1.0) for i, p in enumerate(pitches)]


def test_octave_jump_in_a_smooth_line_comes_back():
    rep = new_report()
    out = R.fix_octaves(line([69, 71, 72, 84, 71, 69]), rep)
    assert [n[2] for n in out] == [69, 71, 72, 72, 71, 69]
    assert rep["octave_fixed"] == [(12, 84, 72)]


def test_octave_error_just_inside_the_threshold():
    # A4 heard as A3 among B4-C5: 11-12 below the median
    out = R.fix_octaves(line([71, 72, 57, 72, 71]), new_report())
    assert out[2][2] == 69


def test_octave_drop_comes_back_up():
    out = R.fix_octaves(line([76, 74, 72, 50, 72, 74]), new_report())
    assert out[3][2] == 74


def test_real_leaps_stay():
    # fifths, a minor sixth down (C5 -> E4: 9 from the median) and a major sixth up
    pitches = [67, 74, 67, 74, 72, 64, 72, 81, 72]
    assert [n[2] for n in R.fix_octaves(line(pitches), new_report())] == pitches


def test_too_few_neighbours_to_judge():
    assert [n[2] for n in R.fix_octaves(line([60, 84]), new_report())] == [60, 84]
    assert R.fix_octaves([], new_report()) == []


# ------------------------------------------------------------------ place_in_range

def test_right_hand_line_moves_up_into_c4_c6():
    rep = new_report()
    out, shift = R.place_in_range(line([45, 47, 48, 52]), "right", rep)
    assert shift == 24
    assert [n[2] for n in out] == [69, 71, 72, 76]
    assert rep["folded"] == []


def test_bass_line_moves_down_into_c2_c4():
    out, shift = R.place_in_range(line([64, 67, 64, 62, 60, 59]), "left", new_report())
    assert shift == -12                                   # -24 would push B3 out (B1)
    assert all(36 <= n[2] <= 60 for n in out)


def test_line_in_range_stays():
    out, shift = R.place_in_range(line([40, 43, 40, 38, 36]), "left", new_report())
    assert shift == 0 and [n[2] for n in out] == [40, 43, 40, 38, 36]


def test_whole_line_moves_rather_than_folding_one_note():
    # B1 is under C2: up an octave, the whole line fits (E3..B2), nothing folded
    rep = new_report()
    out, shift = R.place_in_range(line([40, 43, 40, 38, 36, 35]), "left", rep)
    assert shift == 12 and rep["folded"] == []


def test_stragglers_fold_by_octaves_and_are_reported():
    rep = new_report()
    out, shift = R.place_in_range(line([62, 64, 65, 67, 69, 88]), "right", rep)
    assert shift == 0
    assert out[-1][2] == 76                      # E6+4 -> E5
    assert rep["folded"] == [(20, 88, 76)]


def test_wide_line_ends_up_all_inside():
    out, _ = R.place_in_range(line([40, 55, 70, 85, 100]), "right", new_report())
    assert all(60 <= n[2] <= 84 for n in out)


def test_a_line_that_fits_as_heard_is_not_moved():
    # C4..G4 fits at +0 and at +12: as heard wins
    out, shift = R.place_in_range(line([60, 62, 64, 67]), "right", new_report())
    assert shift == 0


def test_when_it_must_move_ties_go_to_the_middle():
    # A1..C2 heard (A1, B1 below the keys): up one octave (A2..C3) or two (A3..C4) both
    # fit; the middle of C2-C4 is C3
    out, shift = R.place_in_range(line([33, 35, 36]), "left", new_report())
    assert shift == 12


@pytest.mark.parametrize("hand", ["right", "left"])
def test_any_pitch_folds_inside_the_hand(hand):
    lo, hi = R.RANGES[hand]
    out, _ = R.place_in_range(line([60] * 8 + list(range(0, 128, 7))), hand, new_report())
    assert all(lo <= n[2] <= hi for n in out)
    assert 36 <= lo and hi <= 84                                   # and the ranges are on the keyboard


def test_place_in_range_empty():
    assert R.place_in_range([], "right", new_report()) == ([], 0)


# ------------------------------------------------------------------ quantize

def q16(notes, total=64, mode="top", grid=None, rep=None, b_start=0.0):
    """Quantize on a steady 120 bpm grid: one beat 0.5 s, a sixteenth 0.125 s."""
    rep = rep if rep is not None else new_report()
    return R.quantize(notes, grid or steady_grid(120), b_start, 4, total, mode, rep), rep


def test_quantize_rounds_to_the_nearest_step():
    out, _ = q16([(0.51, 0.99, 60, 1.0), (1.06, 1.24, 62, 1.0), (1.30, 1.49, 64, 1.0)])
    assert out == [[4, 4, 60, 1.0], [8, 2, 62, 1.0], [10, 2, 64, 1.0]]


def test_quantize_counts_from_the_song_start_beat():
    out, _ = q16([(2.0, 2.5, 60, 1.0)], b_start=4.0)       # beat 4 is step 0
    assert out == [[0, 4, 60, 1.0]]


def test_quantize_drops_notes_outside_the_passage_without_counting_them():
    out, rep = q16([(-0.3, -0.25, 60, 0.1), (0.0, 0.5, 62, 1.0), (8.0, 8.03, 64, 0.1), (9.0, 9.5, 65, 1.0)],
                   total=16)
    assert out == [[0, 4, 62, 1.0]]
    assert rep["short"] == 0                              # the margins aren't "dropped as short"


def test_short_quiet_note_dropped_short_loud_note_kept():
    out, rep = q16([(0.0, 0.05, 60, 0.5), (0.5, 0.55, 62, 0.9)])
    assert out == [[4, 1, 62, 0.9]]
    assert rep["short"] == 1


def test_one_note_per_onset_top_for_melody_lowest_for_bass():
    notes = [(0.0, 0.5, 60, 1.0), (0.0, 0.5, 64, 1.0), (0.0, 0.5, 67, 0.9)]
    top, rep = q16(notes, mode="top")
    low, _ = q16(notes, mode="low")
    assert top == [[0, 4, 67, 0.9]]
    assert low == [[0, 4, 60, 1.0]]
    assert rep["polyphony"] == 2


def test_each_note_is_cut_at_the_next_onset():
    out, _ = q16([(0.0, 1.0, 60, 1.0), (0.5, 1.0, 64, 1.0)])
    assert out == [[0, 4, 60, 1.0], [4, 4, 64, 1.0]]


def test_last_note_ends_at_the_passage_end():
    out, _ = q16([(1.5, 3.0, 60, 1.0)], total=16)
    assert out == [[12, 4, 60, 1.0]]


def test_skyline_drops_a_quieter_covered_note_under_the_melody():
    # a kick read as F2 while A4 is held: accompaniment
    out, rep = q16([(0.0, 1.0, 69, 1.0), (0.5, 0.6, 41, 0.3)])
    assert out == [[0, 8, 69, 1.0]]
    assert rep["polyphony"] == 1


def test_skyline_keeps_a_louder_note_under_a_held_one():
    # Basic Pitch held the E5 too long: the louder B4 is the next melody note
    out, _ = q16([(0.0, 1.0, 76, 0.7), (0.5, 0.75, 71, 0.84)])
    assert out == [[0, 4, 76, 0.7], [4, 2, 71, 0.84]]


def test_skyline_keeps_a_note_that_outlasts_the_held_one():
    out, _ = q16([(0.0, 1.0, 76, 1.0), (0.5, 1.5, 71, 0.5)])
    assert [n[2] for n in out] == [76, 71]


def test_skyline_for_bass_is_mirrored():
    # bass held, a quieter higher note under it is something else (a guitar bleed)
    out, _ = q16([(0.0, 1.0, 40, 1.0), (0.5, 0.6, 64, 0.3)], mode="low")
    assert out == [[0, 8, 40, 1.0]]
    # and a lower note under a held bass note is the line moving down
    out, _ = q16([(0.0, 1.0, 40, 1.0), (0.5, 1.0, 35, 0.3)], mode="low")
    assert [n[2] for n in out] == [40, 35]


def test_quantize_follows_tempo_drift():
    beats = np.cumsum([0] + [0.5] * 4 + [0.6] * 4 + [0.45] * 40)   # speeds up and slows down
    grid = R.BeatGrid(beats)
    s = (beats[5] + beats[6]) / 2                                    # halfway through beat 5
    out, _ = q16([(s, beats[7], 60, 1.0)], grid=grid)
    assert out == [[22, 6, 60, 1.0]]


def test_quantize_triplet_grid():
    # 12 grid: 3 steps per beat; triplet eighths at 0, 1/3, 2/3 of a beat
    rep = new_report()
    notes = [(0.0, 0.16, 60, 1.0), (0.1667, 0.33, 62, 1.0), (0.3333, 0.5, 64, 1.0)]
    out = R.quantize(notes, steady_grid(120), 0.0, 3, 12, "top", rep)
    assert out == [[0, 1, 60, 1.0], [1, 1, 62, 1.0], [2, 1, 64, 1.0]]


# ------------------------------------------------------------------ close_gaps

def test_close_gaps_up_to_legato():
    q = [[0, 3, 60, 1], [4, 2, 62, 1], [8, 4, 64, 1]]
    assert R.close_gaps([n[:] for n in q], 1, 16) == [[0, 4, 60, 1], [4, 2, 62, 1], [8, 4, 64, 1]]
    assert R.close_gaps([n[:] for n in q], 2, 16) == [[0, 4, 60, 1], [4, 4, 62, 1], [8, 4, 64, 1]]


def test_close_gaps_keeps_real_rests_and_the_end():
    q = [[0, 4, 60, 1], [8, 4, 62, 1]]
    assert R.close_gaps([n[:] for n in q], 1, 16) == q            # a 4-step rest stays; so does the end
    assert R.close_gaps([[0, 15, 60, 1]], 1, 16) == [[0, 16, 60, 1]]
    assert R.close_gaps([[0, 4, 60, 1]], 0, 16) == [[0, 4, 60, 1]]


# ------------------------------------------------------------------ clean_line (the chain)

def test_clean_line_bass_riff_octave_and_transpose():
    mt = R.meter_units("4/4", 16)
    grid = steady_grid(120)
    # E3 G3 E3 heard an octave high (E4...), merged vibrato fragments, a quiet kick bleed
    raw = [(0.0, 0.4, 64, 0.8), (0.4, 0.75, 64, 0.8), (0.75, 1.1, 67, 0.8), (1.1, 1.5, 64, 0.8),
           (1.2, 1.25, 30, 0.05), (0.75, 0.9, 79, 0.3)]                # and G3's twelfth
    q, rep, shift = R.clean_line(raw, np.array([0.0, 0.75, 1.1]), grid, 0.0, mt, 16, "bass", "left",
                                 transpose=-2, legato=1, smooth_octaves=False)
    assert shift == -12
    assert q == [[0, 6, 50, 1.0], [6, 3, 53, 1.0], [9, 3, 50, 1.0]]     # the rest to the end stays
    assert rep["merged"] == 1 and rep["short"] == 1 and rep["harmonics"] == 1


def test_clean_line_vocals_smooth_octaves():
    mt = R.meter_units("4/4", 16)
    raw = [(i * 0.5, i * 0.5 + 0.45, p, 1.0) for i, p in enumerate([69, 71, 84, 71, 69])]
    q, rep, _ = R.clean_line(raw, NO_ATTACKS, steady_grid(120), 0.0, mt, 32, "vocals", "right", 0, 1,
                             smooth_octaves=True)
    assert [n[2] for n in q] == [69, 71, 72, 71, 69]
    assert len(rep["octave_fixed"]) == 1
