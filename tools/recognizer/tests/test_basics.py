"""Small pure helpers: times, names, meters, keys."""
import pytest

import recognize as R


# ------------------------------------------------------------------ times and names

@pytest.mark.parametrize("text, sec", [("42", 42.0), ("0:42", 42.0), ("1:02.5", 62.5), ("1:00:01", 3601.0),
                                       ("0:00", 0.0), ("3.25", 3.25)])
def test_parse_time(text, sec):
    assert R.parse_time(text) == pytest.approx(sec)


def test_parse_time_rejects_garbage():
    with pytest.raises(ValueError):
        R.parse_time("1m20")


@pytest.mark.parametrize("title, slug", [
    ("Seven Nation Army", "seven_nation_army"),
    ("Zitti e buoni", "zitti_e_buoni"),
    ("Måneskin - I Wanna Be Your Slave!", "maneskin_i_wanna_be_your_slave"),
    ("Орбит без сахара", "orbit_bez_sakhara"),
    ("Сплин: Выхода нет", "splin_vykhoda_net"),
    ("Becoming Insane (Infected Mushroom)", "becoming_insane_infected_mushroom"),
    ("!!!", "song"),
])
def test_slugify(title, slug):
    assert R.slugify(title) == slug


def test_slugify_keeps_cyrillic_titles_apart():
    # these used to share one output folder ("song")
    names = ["Орбит без сахара", "Романс", "Выхода нет"]
    assert len({R.slugify(n) for n in names}) == 3


@pytest.mark.parametrize("p, name", [(60, "C4"), (36, "C2"), (84, "C6"), (61, "C#4"), (47, "B2"), (69, "A4")])
def test_pname(p, name):
    assert R.pname(p) == name


# ------------------------------------------------------------------ meters

@pytest.mark.parametrize("meter, grid, want", [
    # meter, grid -> (bar_units, quarters_per_beat, units_per_beat, beats_per_bar)
    ("4/4", 16, (16, 1.0, 4, 4)),
    ("3/4", 16, (12, 1.0, 4, 3)),
    ("2/4", 16, (8, 1.0, 4, 2)),
    ("5/4", 16, (20, 1.0, 4, 5)),
    ("2/2", 16, (16, 2.0, 8, 2)),
    ("6/8", 16, (12, 1.5, 6, 2)),           # compound: the beat is a dotted quarter
    ("12/8", 16, (24, 1.5, 6, 4)),
    ("3/8", 16, (6, 1.5, 6, 1)),
    ("7/8", 16, (14, 0.5, 2, 7)),           # not compound: the beat is an eighth
    ("4/4", 12, (12, 1.0, 3, 4)),
    ("3/4", 12, (9, 1.0, 3, 3)),
    ("2/2", 12, (12, 2.0, 6, 2)),
])
def test_meter_units(meter, grid, want):
    m = R.meter_units(meter, grid)
    assert (m.bar_units, m.quarters_per_beat, m.units_per_beat, m.beats_per_bar) == want
    assert m.units_per_beat * m.beats_per_bar == m.bar_units


@pytest.mark.parametrize("meter, grid", [
    ("6/8", 12),       # a dotted quarter is 4.5 triplet steps: used to be cut to 4 silently
    ("7/8", 12),       # an eighth is 1.5 triplet steps
    ("4/3", 16), ("0/4", 16), ("four/4", 16), ("4", 16),
])
def test_meter_units_refuses_what_the_grid_cant_hold(meter, grid):
    with pytest.raises(SystemExit):
        R.meter_units(meter, grid)


# ------------------------------------------------------------------ keys

@pytest.mark.parametrize("key", ["auto", "C", "F#", "Gb", "Bb", "Am", "C#m", "Ebm", "Bbm", "G#m"])
def test_check_key_accepts(key):
    assert R.check_key(key) == key


@pytest.mark.parametrize("key", ["H", "Hm", "Xm", "m", "c", "C major", "Ddor"])
def test_check_key_refuses_with_a_message(key):
    with pytest.raises(SystemExit):
        R.check_key(key)


@pytest.mark.parametrize("key, n, want", [
    ("Am", 2, "Bm"), ("C", -1, "B"), ("F#", 1, "G"), ("Gb", 1, "G"), ("C#", 1, "D"),
    ("A#m", 1, "Bm"), ("D#m", 2, "Fm"), ("Bb", 12, "Bb"), ("E", -14, "D"), ("Em", 0, "Em"),
    ("Ebm", 0, "Ebm"), ("G", 5, "C"), ("Dm", -2, "Cm"),
])
def test_transpose_key(key, n, want):
    assert R.transpose_key(key, n) == want


def test_every_key_name_we_write_is_one_midiref_reads():
    for name in R.MAJOR_NAMES + R.MINOR_NAMES:
        R.midiref.key_fifths(name)               # raises on a name it doesn't know
    for name in R.MAJOR_NAMES + R.MINOR_NAMES:
        for n in range(-12, 13):
            R.midiref.key_fifths(R.transpose_key(name, n))


def scale(tonic_pc, steps, octave=60, weights=None):
    """(step, length, pitch) of a scale, the tonic and fifth held longer."""
    out, t = [], 0
    for i, s in enumerate(steps):
        ln = (weights or {}).get(i, 2)
        out.append((t, ln, octave + tonic_pc + s))
        t += ln
    return out


MAJOR = [0, 2, 4, 5, 7, 9, 11, 12]
MINOR = [0, 2, 3, 5, 7, 8, 10, 12]


@pytest.mark.parametrize("tonic, name", [(0, "C"), (7, "G"), (2, "D"), (5, "F"), (10, "Bb"), (3, "Eb"), (6, "F#")])
def test_estimate_key_major(tonic, name):
    key, r, runner = R.estimate_key(scale(tonic, MAJOR, weights={0: 8, 4: 6, 7: 8}))
    assert key == name
    assert r > runner[0]


@pytest.mark.parametrize("tonic, name", [(9, "Am"), (4, "Em"), (2, "Dm"), (11, "Bm"), (1, "C#m")])
def test_estimate_key_minor(tonic, name):
    key, _, _ = R.estimate_key(scale(tonic, MINOR, weights={0: 8, 2: 6, 4: 8, 7: 8}))
    assert key == name


def test_estimate_key_seven_nation_army_riff_is_e_minor():
    riff = [(0, 6, 40), (6, 2, 40), (8, 3, 43), (11, 3, 40), (14, 2, 38), (16, 8, 36), (24, 4, 35)]
    assert R.estimate_key(riff * 2)[0] == "Em"


def test_estimate_key_nothing_to_go_on():
    assert R.estimate_key([]) == ("C", 0.0, None)
    # every pitch class alike: no correlation exists (used to rank NaNs)
    chromatic = [(i, 1, 60 + i) for i in range(12)]
    assert R.estimate_key(chromatic) == ("C", 0.0, None)
