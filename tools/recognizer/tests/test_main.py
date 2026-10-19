"""The whole command, with the two models faked (Demucs, the transcriber) and everything
else real: the beat grid, cleanup, midiref, the firmware's parser, the preview, notes.txt."""
import os
import subprocess

import numpy as np
import pytest
import soundfile as sf

import recognize as R
from conftest import args, new_report
from test_beats import clicks


@pytest.fixture
def song(tmp_path):
    """20 s of clicks at 120 bpm, the first at 0.5 s (beat k at 0.5 + k/2 s)."""
    y, _ = clicks(120, 20)
    p = str(tmp_path / "Test Song.flac")
    sf.write(p, y.T, R.SR)
    return p


class Fakes:
    def __init__(self, monkeypatch, notes):
        self.notes = notes                    # in song seconds; returned in clip time
        self.separated, self.transcribed = [], []
        monkeypatch.setattr(R, "separate", self.separate)
        monkeypatch.setattr(R, "transcribe_basic_pitch", self.basic_pitch)
        monkeypatch.setattr(R, "transcribe_pyin", self.pyin)
        # every note is struck (a real stem has an attack at each)
        monkeypatch.setattr(R, "stem_attack_times", lambda stem: np.array([n[0] - self.c0 for n in self.notes]))

    def separate(self, clip_wav, work, model, part):
        self.separated.append(part)
        self.c0 = float(open(os.path.join(work, "clip.txt")).read().split()[-2])
        return clip_wav

    def _out(self, name):
        return [(s - self.c0, e - self.c0, p, a) for s, e, p, a in self.notes], name

    def basic_pitch(self, stem, part, a):
        self.transcribed.append("basicpitch")
        return self._out("fake Basic Pitch")

    def pyin(self, stem, a):
        self.transcribed.append("pyin")
        return self._out("fake pYIN")


def beat(k):
    return 0.5 + k * 0.5


def riff(first_beat=4, bars=2, pitch_shift=0):
    """Seven Nation Army's riff (E2 octave as a bass plays it) from beat `first_beat`."""
    one = [(0, 6, 40), (6, 2, 40), (8, 3, 43), (11, 3, 40), (14, 2, 38), (16, 8, 36), (24, 4, 35)]
    out = []
    for rep in range(bars // 2):
        for s, ln, p in one:
            t0 = beat(first_beat + rep * 8 + s / 4)
            out.append((t0, t0 + ln / 8 - 0.02, p + pitch_shift, 0.9))
    return out


def run(tmp_path, song, *extra):
    argv = [song, "--out", str(tmp_path / "out")] + list(extra)
    rc = R.main(argv)
    a = R.parse_args(argv)
    work = os.path.join(str(tmp_path / "out"), a.slug or R.slugify(a.title))
    slug = os.path.basename(work)
    abc = open(os.path.join(work, slug + ".abc")).read()
    notes = open(os.path.join(work, "notes.txt")).read()
    return rc, abc, notes, work


def device(work):
    exe = R.songcheck_bin(os.path.join(os.path.dirname(work), ".bin"))
    slug = os.path.basename(work)
    out = subprocess.run([exe, os.path.join(work, slug + ".abc")], capture_output=True, text=True).stdout
    return [(int(f[1]), float(f[2]), int(f[3]), float(f[5])) for f in (l.split("\t") for l in out.splitlines())
            if f[0] == "n"]


def body(abc):
    return " ".join(l for l in abc.splitlines() if "|" in l)


# ------------------------------------------------------------------ the happy path

def test_bass_riff_end_to_end_with_tracked_beats(tmp_path, song, monkeypatch):
    fakes = Fakes(monkeypatch, riff(first_beat=4, bars=2))
    rc, abc, notes, work = run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--part", "bass")
    assert rc == 0, notes
    assert fakes.separated == ["bass"] and fakes.transcribed == ["basicpitch"]
    assert "K:Em clef=bass" in abc and "Q:1/4=120" in abc and "T:Test Song" in abc
    # B1 is under the keyboard, so the riff goes up an octave (as the songs/ riff is written)
    assert body(abc).split() == "E,6 E,2 G,3 E,3 D,2 | C,8 B,,4 z4 |]".split()
    assert "moved +12 semitones" in notes
    for f in ("preview_ab.wav", "ours.wav", "original.wav", "clip.wav", "test_song.grid.mid",
              "test_song.device.mid"):
        assert os.path.exists(os.path.join(work, f)), f
    assert "parses OK" in notes and "Em (estimated" in notes and "2 bars" in notes
    assert "hand       left" in notes


def test_steady_grid_from_bpm_and_downbeat(tmp_path, song, monkeypatch):
    Fakes(monkeypatch, riff(first_beat=4, bars=2))
    rc, abc, notes, _ = run(tmp_path, song, "--from", "2.3", "--to", "6.5", "--bpm", "120", "--downbeat", "2.5")
    assert rc == 0
    assert body(abc).startswith("E,6 E,2")
    assert "steady grid" in notes


def test_wrong_downbeat_shifts_bar_one(tmp_path, song, monkeypatch):
    # bar 1 one beat early: the riff starts on beat 2 (step 4) of bar 1
    Fakes(monkeypatch, riff(first_beat=4, bars=2))
    rc, abc, _, _ = run(tmp_path, song, "--from", "2.0", "--to", "6.0", "--bpm", "120", "--downbeat", "2.0")
    assert body(abc).startswith("z4 E,6")


def test_melody_right_hand_moved_into_range_and_key_given_transposed(tmp_path, song, monkeypatch):
    # an A-minor phrase heard an octave low; --key Am --transpose 2 -> written in Bm
    phrase = [(beat(4 + i), beat(5 + i) - 0.02, p, 0.9) for i, p in enumerate([57, 60, 64, 62, 60, 59, 57, 57])]
    Fakes(monkeypatch, phrase)
    rc, abc, notes, work = run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--part", "other", "--key", "Am",
                               "--transpose", "2")
    assert rc == 0, notes
    assert "K:Bm" in abc and "clef=bass" not in abc
    assert [n[2] for n in device(work)] == [p + 12 + 2 for p in (57, 60, 64, 62, 60, 59, 57, 57)]
    assert "moved +12 semitones" in notes and "transposed +2" in notes and "given Am, transposed +2" in notes


def test_vocals_use_pyin_and_smooth_octaves(tmp_path, song, monkeypatch):
    line = [(beat(4 + i), beat(5 + i) - 0.02, p, 0.9) for i, p in enumerate([69, 71, 72, 84, 71, 69, 67, 69])]
    fakes = Fakes(monkeypatch, line)
    rc, abc, notes, work = run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--part", "vocals")
    assert rc == 0
    assert fakes.transcribed == ["pyin"]
    assert [n[2] for n in device(work)] == [69, 71, 72, 72, 71, 69, 67, 69]
    assert "heard as C6 was moved to C5" in notes


def test_transcriber_override(tmp_path, song, monkeypatch):
    fakes = Fakes(monkeypatch, riff())
    run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--part", "vocals", "--transcriber", "basicpitch")
    run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--part", "bass", "--transcriber", "pyin")
    assert fakes.transcribed == ["basicpitch", "pyin"]


def test_pickup_end_to_end(tmp_path, song, monkeypatch):
    # 3/4, a quarter pickup on beat 5, bar 1 on beat 6
    notes = [(beat(5), beat(6) - 0.02, 67, 0.9)] + \
            [(beat(6 + i), beat(7 + i) - 0.02, p, 0.9) for i, p in enumerate([69, 67, 72, 71, 71, 71])]
    Fakes(monkeypatch, notes)
    rc, abc, txt, work = run(tmp_path, song, "--from", "3.5", "--to", "6.5", "--part", "other", "--meter", "3/4",
                             "--pickup", "4")
    assert rc == 0, txt
    assert body(abc).split("|")[0].split() == ["G4"]
    got = device(work)
    assert got[0][:3] == (0, 1.0, 67) and got[1][:3] == (1, 1.0, 69)      # pickup is bar 0
    assert "pickup of 4 steps" in txt and "   0: G4@8/4" in txt     # the last beat of a 3/4 bar


def test_compound_meter_end_to_end(tmp_path, song, monkeypatch):
    # 6/8 with the tracked beat a dotted quarter: 120 dotted quarters = 180 quarters a minute
    line = [(beat(4 + i / 3), beat(4 + (i + 1) / 3) - 0.02, 60 + i % 5, 0.9) for i in range(12)]
    Fakes(monkeypatch, line)
    rc, abc, txt, _ = run(tmp_path, song, "--from", "2.5", "--to", "4.5", "--part", "other", "--meter", "6/8")
    assert rc == 0, txt
    assert "M:6/8" in abc and "Q:1/4=180" in abc
    assert body(abc).count("|") == 2                            # two bars of 6/8


def test_reruns_reuse_the_clip_and_a_new_passage_replaces_it(tmp_path, song, monkeypatch):
    Fakes(monkeypatch, riff(first_beat=16))
    _, _, _, work = run(tmp_path, song, "--from", "8.5", "--to", "12.5")
    clip = os.path.join(work, "clip.wav")
    t = os.stat(clip).st_mtime_ns
    run(tmp_path, song, "--from", "8.5", "--to", "12.5", "--key", "Em")      # same passage, other options
    assert os.stat(clip).st_mtime_ns == t
    run(tmp_path, song, "--from", "9.0", "--to", "12.5")                      # the clip starts 0.5 s later
    assert os.stat(clip).st_mtime_ns != t
    assert open(os.path.join(work, "clip.txt")).read().split()[-2] == "5.0"


def test_slug_and_title(tmp_path, song, monkeypatch):
    Fakes(monkeypatch, riff())
    rc, abc, _, work = run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--title", "Орбит без сахара")
    assert os.path.basename(work) == "orbit_bez_sakhara"
    _, _, _, work = run(tmp_path, song, "--from", "2.5", "--to", "6.5", "--slug", "mine")
    assert os.path.basename(work) == "mine"


# ------------------------------------------------------------------ when things are wrong

def test_nothing_heard_fails_and_says_so(tmp_path, song, monkeypatch):
    Fakes(monkeypatch, [])
    rc, abc, notes, work = run(tmp_path, song, "--from", "2.5", "--to", "6.5")
    assert rc == 1
    assert "PROBLEMS" in notes and "no notes were recognized" in notes
    assert "nothing heard here" in notes
    assert not os.path.exists(os.path.join(work, "preview_ab.wav"))


def test_unclear_bars_are_flagged_not_filled(tmp_path, song, monkeypatch):
    # bar 1 loud, bar 2 empty, bar 3 faint
    notes = [(beat(4 + i), beat(5 + i) - 0.02, 64, 1.0) for i in range(4)] + \
            [(beat(12 + i), beat(13 + i) - 0.02, 64, 0.2) for i in range(4)]
    Fakes(monkeypatch, notes)
    rc, abc, txt, _ = run(tmp_path, song, "--from", "2.5", "--to", "8.5", "--part", "other")
    assert rc == 0
    assert "   2:    <- nothing heard here" in txt
    assert "faint: check by ear" in txt
    assert "unclear    bars 2, 3" in txt
    assert body(abc).split("|")[1].split() == ["z16"]


def test_out_of_keyboard_after_transpose_is_a_problem(tmp_path, song, monkeypatch):
    Fakes(monkeypatch, [(beat(4 + i), beat(5 + i) - 0.02, 84, 1.0) for i in range(4)])
    rc, _, txt, _ = run(tmp_path, song, "--from", "2.5", "--to", "4.5", "--part", "other", "--transpose", "3")
    assert rc == 1 and "notes outside C2-C6" in txt


@pytest.mark.parametrize("extra, message", [
    (["--from", "6", "--to", "5"], "--to must be after --from"),
    (["--from", "2", "--to", "5", "--pickup", "16"], "whole bar or more"),
    (["--from", "2", "--to", "5", "--pickup", "-1"], "0 or more"),
    (["--from", "2", "--to", "5", "--key", "H"], "key 'H'"),
    (["--from", "2", "--to", "5", "--meter", "6/8", "--grid", "12"], "doesn't fit a 12 grid"),
    (["--from", "25", "--to", "30"], "past the end"),
])
def test_bad_arguments_stop_with_a_message(tmp_path, song, monkeypatch, extra, message, capsys):
    Fakes(monkeypatch, riff())
    with pytest.raises(SystemExit) as e:
        R.main([song, "--out", str(tmp_path / "out")] + extra)
    assert message in str(e.value)


# ------------------------------------------------------------------ notes_report on its own

def info(**kw):
    base = {"meter": R.meter_units("4/4", 16), "n_bars": 2, "how": "steady grid", "bpm": 120.0, "bpm_q": 120.0,
            "t_bar1": 2.5, "t_end": 6.5, "tname": "fake", "octave_shift": 0, "key": "C", "key_est": "C",
            "key_r": 0.8, "runner": (0.6, "Am")}
    base.update(kw)
    return base


HEAD = {"notes": ["3"], "bars": ["2"], "level": ["1"], "range": ["C4", "E4"]}


def test_report_lists_bars_and_positions():
    q = [[0, 8, 60, 1.0], [8, 8, 62, 1.0], [16, 16, 64, 1.0]]
    lines = R.notes_report(args(part="other", hand="right"), info(), q, new_report(), HEAD, [])
    assert "   1: C4@0/8 D4@8/8" in lines and "   2: E4@0/16" in lines
    assert any(l.startswith("range      C4 - E4, 3 notes") for l in lines)
    assert any("next Am r=0.60" in l for l in lines)


def test_report_octave_and_fold_lines_name_the_written_pitches():
    rep = new_report()
    rep["octave_fixed"] = [(4, 57, 69)]             # before the range move
    rep["folded"] = [(8, 88, 76)]                   # after the move, before the transpose
    lines = R.notes_report(args(part="vocals", hand="right", transpose=-2), info(octave_shift=12),
                           [[0, 16, 60, 1.0]], rep, HEAD, [])
    text = "\n".join(lines)
    assert "heard as G4 was moved to G5" in text      # 57+12-2, 69+12-2
    assert "D6 is outside the hand's range, written as D5" in text


def test_report_length_warning_and_problems():
    lines = R.notes_report(args(), info(n_bars=20), [[0, 4, 40, 1.0]], new_report(), None, ["it broke"])
    text = "\n".join(lines)
    assert "length     20 bars" in text and "PROBLEMS\n  it broke" in text


def test_report_key_with_too_few_notes():
    lines = R.notes_report(args(), info(runner=None, key_r=0.0), [], new_report(), HEAD, [])
    assert any("too few notes to tell" in l for l in lines)


# ------------------------------------------------------------------ arguments and the wrapper

def test_defaults_hand_follows_the_part_and_title_the_file_name():
    a = R.parse_args(["/x/zitti_e-buoni.mp3", "--from", "1", "--to", "2"])
    assert a.part == "bass" and a.hand == "left" and a.title == "Zitti E Buoni" and a.key == "auto"
    assert R.parse_args(["s.mp3", "--from", "1", "--to", "2", "--part", "vocals"]).hand == "right"
    assert R.parse_args(["s.mp3", "--from", "1", "--to", "2", "--part", "bass", "--hand", "right"]).hand == "right"


def test_from_and_to_are_required():
    with pytest.raises(SystemExit):
        R.parse_args(["s.mp3", "--from", "1"])


def test_the_wrapper_runs_in_the_venv():
    r = subprocess.run([os.path.join(R.HERE, "recognize"), "--help"], capture_output=True, text=True)
    assert r.returncode == 0 and "--part" in r.stdout
