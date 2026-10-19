"""The self-test's reading of known songs, and the real pipeline (Demucs, Basic Pitch,
pYIN) on synthesized audio: slow, deselect with -m "not slow"."""
import os

import pytest

import recognize as R
import selftest

SONGS = os.path.join(R.ROOT, "assets", "songs")
SCORES = os.path.join(R.ROOT, "assets", "songs_work", "scores")


@pytest.mark.parametrize("song, pickup, first", [
    ("10_korobeiniki.abc", 0.0, (0.0, 1.0, 76)),        # no pickup: E5 a quarter long at the start
    ("07_happy_birthday.abc", 1.0, (0.0, 0.75, 67)),    # G>G: a quarter of pickup
])
def test_notes_of_finds_the_pickup(tmp_path, songcheck_exe, song, pickup, first):
    notes, head, pk = selftest.notes_of(songcheck_exe, os.path.join(SONGS, song), str(tmp_path / "x.mid"))
    assert pk == pytest.approx(pickup)
    assert notes[0] == pytest.approx(first)


def test_notes_of_stops_on_a_song_the_device_rejects(tmp_path, songcheck_exe):
    bad = tmp_path / "bad.abc"
    bad.write_text("not a song\n")
    with pytest.raises(SystemExit, match="rejects"):
        selftest.notes_of(songcheck_exe, str(bad), str(tmp_path / "x.mid"))


def test_notes_of_takes_one_hand(tmp_path, songcheck_exe):
    notes, _, _ = selftest.notes_of(songcheck_exe, os.path.join(SONGS, "09_fur_elise.abc"), str(tmp_path / "x.mid"))
    assert min(p for _, _, p in notes) >= 57                      # the right hand only, no A,, in the bass


@pytest.mark.slow
@pytest.mark.parametrize("argv", [
    # what each recognizes today, note for note: a drop is a regression
    ["--song", os.path.join(SCORES, "seven_nation_army.abc"), "--part", "bass", "--require", "100"],
    ["--part", "other", "--require", "100"],
    ["--part", "other", "--program", "73", "--transcriber", "pyin", "--require", "100"],
    ["--song", os.path.join(SONGS, "07_happy_birthday.abc"), "--part", "other", "--require", "100"],
], ids=["bass-riff", "piano-melody", "flute-pyin", "pickup-3-4"])
def test_real_pipeline_recognizes_known_songs(argv):
    if "seven_nation_army" in argv[1] and not os.path.exists(argv[1]):
        pytest.skip("the scores work area isn't here")
    assert selftest.main(argv) == 0
