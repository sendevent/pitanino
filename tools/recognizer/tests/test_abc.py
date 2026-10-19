"""The line -> MIDI -> ABC (midiref) -> the firmware's parser: what the device plays must
be exactly the line we built, in every meter, with pickups, ties and accidentals."""
import os
import subprocess

import pytest

import recognize as R
from conftest import args


def build_abc(tmp_path, q, exe, meter="4/4", grid=16, n_bars=2, pickup=0, key="C", hand="right", bpm=120.0,
              title="Test Song", composer=""):
    mt = R.meter_units(meter, grid)
    mid = str(tmp_path / "line.grid.mid")
    R.write_grid_midi(mid, q, grid, (mt.num, mt.den), bpm * mt.quarters_per_beat,
                      mt.bar_units - pickup if pickup else 0)
    a = args(grid=grid, meter=meter, hand=hand, title=title, composer=composer)
    abc = R.to_abc(mid, n_bars, a, key, bpm * mt.quarters_per_beat, pickup)
    path = str(tmp_path / "song.abc")
    open(path, "w").write(abc)
    head, problems = R.device_check(exe, path, str(tmp_path / "device.mid"))
    return abc, path, head, problems


def device_notes(exe, path, grid):
    """What the device plays: [(step from the song start, length in steps, pitch)]."""
    m = R.midiref.Midi(_parsed_mid(exe, path))
    per_step = m.ppq * 4 // grid
    return [(t // per_step, d // per_step, p) for t, d, p, v, ch in m.part("all")]


def _parsed_mid(exe, path):
    out = path + ".mid"
    subprocess.run([exe, path, "-m", out], check=True, capture_output=True)
    return out


def body(abc):
    return [l for l in abc.splitlines() if "|" in l]


def roundtrip(tmp_path, exe, q, **kw):
    abc, path, head, problems = build_abc(tmp_path, q, exe, **kw)
    assert head is not None and problems == [], (abc, problems)
    got = device_notes(exe, path, kw.get("grid", 16))
    assert got == [(s, ln, p) for s, ln, p, _ in q], abc
    return abc, head


# ------------------------------------------------------------------ write_grid_midi

def test_grid_midi_reads_back_exactly(tmp_path):
    p = str(tmp_path / "x.mid")
    R.write_grid_midi(p, [[0, 4, 60, 1.0], [4, 2, 62, 0.0], [6, 2, 62, 0.5]], 16, (3, 4), 100.0, 0)
    m = R.midiref.Midi(p)
    assert m.ppq == 480 and m.tempo == 600000 and m.ts == (3, 4)
    assert m.part("1") == [(0, 480, 60, 127, 0), (480, 240, 62, 40, 0), (720, 240, 62, 83, 0)]


def test_grid_midi_pad_shifts_everything(tmp_path):
    p = str(tmp_path / "x.mid")
    R.write_grid_midi(p, [[0, 4, 60, 1.0]], 16, (4, 4), 120.0, 12)
    assert R.midiref.Midi(p).part("1")[0][0] == 12 * 120


def test_grid_midi_repeated_pitch_is_two_whole_notes(tmp_path):
    # the off of the first must come before the on of the second, or a reader joins them
    p = str(tmp_path / "x.mid")
    R.write_grid_midi(p, [[0, 4, 57, 1.0], [4, 4, 57, 1.0]], 16, (4, 4), 120.0, 0)
    assert [n[:3] for n in R.midiref.Midi(p).part("1")] == [(0, 480, 57), (480, 480, 57)]


def test_grid_midi_triplet_grid_and_compound_meter(tmp_path):
    p = str(tmp_path / "x.mid")
    R.write_grid_midi(p, [[1, 1, 60, 1.0]], 12, (6, 8), 90.0, 0)
    m = R.midiref.Midi(p)
    assert m.ts == (6, 8) and m.part("1")[0][:2] == (160, 160)


def test_grid_midi_long_times_use_multibyte_lengths(tmp_path):
    p = str(tmp_path / "x.mid")
    R.write_grid_midi(p, [[0, 1, 60, 1.0], [2000, 400, 62, 1.0]], 16, (4, 4), 120.0, 0)
    assert R.midiref.Midi(p).part("1")[1][:2] == (240000, 48000)


# ------------------------------------------------------------------ the roundtrip

def test_plain_4_4_line(tmp_path, songcheck_exe):
    q = [[0, 6, 64, 1], [6, 2, 64, 1], [8, 3, 67, 1], [11, 3, 64, 1], [14, 2, 62, 1], [16, 8, 60, 1],
         [24, 4, 59, 1]]
    abc, head = roundtrip(tmp_path, songcheck_exe, q)
    assert "M:4/4" in abc and "L:1/16" in abc and "Q:1/4=120" in abc and "K:C" in abc
    assert head["notes"] == ["7"] and head["meter"] == ["4/4"]


def test_rests_and_a_note_tied_over_the_bar_line(tmp_path, songcheck_exe):
    q = [[2, 4, 60, 1], [12, 8, 62, 1], [24, 2, 64, 1]]
    abc, _ = roundtrip(tmp_path, songcheck_exe, q)
    assert "-" in abc                                            # D4 tied into bar 2
    assert body(abc)[0].startswith("z2")


def test_accidentals_last_the_bar_and_are_written_again_after(tmp_path, songcheck_exe):
    # C#4 C4 C#4 | C#4 in C: ^C =C ^C | ^C again (a new bar)
    q = [[0, 4, 61, 1], [4, 4, 60, 1], [8, 8, 61, 1], [16, 16, 61, 1]]
    abc, _ = roundtrip(tmp_path, songcheck_exe, q)
    assert body(abc)[0].replace(" ", "").startswith("^C4=C4^C8|^C16")


@pytest.mark.parametrize("key, pitches", [
    ("Em", [64, 66, 67, 71, 72, 75]),          # F#, and the raised D# (leading note)
    ("Bb", [70, 63, 65, 69, 71, 66]),          # flats; B natural and Gb written out
    ("F#m", [66, 68, 69, 73, 74, 77]),
    ("Ebm", [63, 66, 70, 73, 74, 62]),
])
def test_keys_spell_the_line_and_the_device_plays_the_same_pitches(tmp_path, songcheck_exe, key, pitches):
    q = [[i * 4, 4, p, 1] for i, p in enumerate(pitches)]
    abc, head = roundtrip(tmp_path, songcheck_exe, q, key=key)
    assert f"K:{key}" in abc
    assert int(head["key_fifths"][0]) == R.midiref.key_fifths(key)


def test_left_hand_goes_on_the_bass_staff(tmp_path, songcheck_exe):
    q = [[0, 8, 40, 1], [8, 8, 47, 1], [16, 16, 36, 1]]
    abc, _ = roundtrip(tmp_path, songcheck_exe, q, hand="left", key="Em")
    assert "K:Em clef=bass" in abc
    out = subprocess.run([songcheck_exe, str(tmp_path / "song.abc")], capture_output=True, text=True).stdout
    assert {l.split("\t")[6] for l in out.splitlines() if l.startswith("n\t")} == {"L"}


def test_pickup_bar(tmp_path, songcheck_exe):
    # Happy Birthday: a quarter pickup (G G), then 3/4 bars
    q = [[0, 3, 67, 1], [3, 1, 67, 1], [4, 4, 69, 1], [8, 4, 67, 1], [12, 4, 72, 1], [16, 8, 71, 1]]
    abc, head = roundtrip(tmp_path, songcheck_exe, q, meter="3/4", pickup=4, n_bars=2)
    first = body(abc)[0].split("|")
    assert first[0].split() == ["G3", "G"]                     # the pickup bar is only the pickup
    assert head["bars"] == ["3"]


@pytest.mark.parametrize("meter, n_bars", [("3/4", 3), ("6/8", 2), ("2/4", 4), ("5/4", 2), ("12/8", 1),
                                           ("2/2", 2)])
def test_other_meters(tmp_path, songcheck_exe, meter, n_bars):
    mt = R.meter_units(meter, 16)
    total = n_bars * mt.bar_units
    q = [[s, 2, 60 + (s // 2) % 12, 1] for s in range(0, total, 2)]
    abc, head = roundtrip(tmp_path, songcheck_exe, q, meter=meter, n_bars=n_bars)
    assert head["meter"] == [meter]
    assert int(head["bars"][0]) == n_bars


def test_compound_meter_tempo_is_in_quarters(tmp_path, songcheck_exe):
    # 6/8 at 80 dotted-quarter beats a minute is 120 quarters a minute
    abc, head = roundtrip(tmp_path, songcheck_exe, [[0, 12, 60, 1]], meter="6/8", n_bars=1, bpm=80.0)
    assert "Q:1/4=120" in abc and float(head["bpm"][0]) == pytest.approx(120, abs=0.5)


def test_triplet_grid(tmp_path, songcheck_exe):
    # swung eighths: long-short on a 12 grid (2 + 1 steps)
    q = [[s, 2 if s % 3 == 0 else 1, 60 + s % 5, 1] for s in range(0, 24) if s % 3 in (0, 2)]
    roundtrip(tmp_path, songcheck_exe, q, grid=12, n_bars=2)


def test_title_and_composer(tmp_path, songcheck_exe):
    abc, head = roundtrip(tmp_path, songcheck_exe, [[0, 16, 60, 1]], n_bars=1, title="Zitti e buoni",
                          composer="Maneskin")
    assert "T:Zitti e buoni" in abc and "C:Maneskin" in abc
    assert head["title"] == ["Zitti e buoni"]


def test_empty_bars_are_whole_rests(tmp_path, songcheck_exe):
    abc, _ = roundtrip(tmp_path, songcheck_exe, [[16, 4, 60, 1]], n_bars=3)
    assert body(abc)[0].split("|")[0].split() == ["z16"]


# ------------------------------------------------------------------ device_check

def write(tmp_path, text):
    p = str(tmp_path / "t.abc")
    open(p, "w").write(text)
    return p


HEAD = "X:1\nT:t\nM:4/4\nL:1/16\nQ:1/4=120\nK:C\n"


def test_device_check_ok(tmp_path, songcheck_exe):
    head, problems = R.device_check(songcheck_exe, write(tmp_path, HEAD + "C16 | D16 |]\n"), str(tmp_path / "o.mid"))
    assert problems == [] and head["notes"] == ["2"]
    assert os.path.exists(tmp_path / "o.mid")


def test_device_check_bar_too_long(tmp_path, songcheck_exe):
    _, problems = R.device_check(songcheck_exe, write(tmp_path, HEAD + "C16 | D20 | E16 |]\n"), str(tmp_path / "o.mid"))
    assert any("bar 2" in p for p in problems)


def test_device_check_short_middle_bar(tmp_path, songcheck_exe):
    _, problems = R.device_check(songcheck_exe, write(tmp_path, HEAD + "C16 | D12 | E16 |]\n"), str(tmp_path / "o.mid"))
    assert any("bar 2" in p for p in problems)


def test_device_check_short_first_and_last_bars_are_fine(tmp_path, songcheck_exe):
    _, problems = R.device_check(songcheck_exe, write(tmp_path, HEAD + "C4 | D16 | E8 |]\n"), str(tmp_path / "o.mid"))
    assert problems == []


def test_device_check_outside_the_keyboard(tmp_path, songcheck_exe):
    _, problems = R.device_check(songcheck_exe, write(tmp_path, HEAD + "c'16 | d'16 |]\n"), str(tmp_path / "o.mid"))
    assert "notes outside C2-C6" in problems


def test_device_check_rejected_file(tmp_path, songcheck_exe):
    head, problems = R.device_check(songcheck_exe, write(tmp_path, "this is not a song\n"), str(tmp_path / "o.mid"))
    assert head is None and "rejects" in problems[0]


# ------------------------------------------------------------------ songcheck_bin

def test_songcheck_bin_builds_once(tmp_path):
    exe = R.songcheck_bin(str(tmp_path))
    assert os.access(exe, os.X_OK)
    t = os.path.getmtime(exe)
    assert R.songcheck_bin(str(tmp_path)) == exe and os.path.getmtime(exe) == t


def test_songcheck_bin_rebuilds_when_older_than_the_parser(tmp_path):
    exe = R.songcheck_bin(str(tmp_path))
    os.utime(exe, (1, 1))                                      # older than every source
    R.songcheck_bin(str(tmp_path))
    assert os.path.getmtime(exe) > 1
