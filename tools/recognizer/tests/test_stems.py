"""Stem separation: the Demucs call and its cache (stale stems would transcribe the wrong song)."""
import os

import numpy as np
import pytest

import recognize as R


class FakeDemucs:
    """Stands in for the Demucs subprocess: records calls, writes the four stems."""

    def __init__(self):
        self.calls = []

    def __call__(self, cmd, check=False, **kw):
        self.calls.append(cmd)
        out = cmd[cmd.index("-o") + 1]
        model = cmd[cmd.index("-n") + 1]
        name = os.path.splitext(os.path.basename(cmd[-1]))[0]
        d = os.path.join(out, model, name)
        os.makedirs(d, exist_ok=True)
        for stem in ("vocals", "bass", "other", "drums"):
            open(os.path.join(d, stem + ".wav"), "w").write(f"{len(self.calls)}")


@pytest.fixture
def demucs(monkeypatch):
    fake = FakeDemucs()
    monkeypatch.setattr(R.subprocess, "run", fake)
    return fake


@pytest.fixture
def clip(tmp_path):
    p = str(tmp_path / "clip.wav")
    R.write_wav(p, np.zeros((2, 1000), dtype=np.float32))
    return p


def test_mix_needs_no_separation(tmp_path, clip, demucs):
    assert R.separate(clip, str(tmp_path), "htdemucs", "mix") == clip
    assert demucs.calls == []


def test_separates_once_then_uses_the_cache(tmp_path, clip, demucs):
    stem = R.separate(clip, str(tmp_path), "htdemucs", "bass")
    assert stem == str(tmp_path / "stems" / "htdemucs" / "clip" / "bass.wav")
    assert os.path.exists(stem)
    assert R.separate(clip, str(tmp_path), "htdemucs", "vocals").endswith("vocals.wav")
    assert len(demucs.calls) == 1                               # one run gives every stem


def test_the_demucs_call_is_seeded_and_names_model_and_device(tmp_path, clip, demucs):
    R.separate(clip, str(tmp_path), "htdemucs_ft", "other")
    cmd = demucs.calls[0]
    assert "random.seed(0)" in cmd[2] and "torch.manual_seed(0)" in cmd[2]
    assert cmd[cmd.index("-n") + 1] == "htdemucs_ft"
    assert cmd[cmd.index("-d") + 1] in ("cuda", "cpu")
    assert cmd[-1] == clip


def test_a_new_clip_is_separated_again_even_within_the_same_second(tmp_path, clip, demucs):
    R.separate(clip, str(tmp_path), "htdemucs", "bass")
    st = os.stat(clip)
    R.write_wav(clip, np.ones((2, 1000), dtype=np.float32) * 0.1)   # same size, a new passage
    os.utime(clip, ns=(st.st_atime_ns, st.st_mtime_ns + 1000))      # 1 us later: same second
    R.separate(clip, str(tmp_path), "htdemucs", "bass")
    assert len(demucs.calls) == 2


def test_another_model_is_separated_again(tmp_path, clip, demucs):
    R.separate(clip, str(tmp_path), "htdemucs", "bass")
    R.separate(clip, str(tmp_path), "htdemucs_ft", "bass")
    assert len(demucs.calls) == 2


def test_a_missing_stem_file_is_separated_again(tmp_path, clip, demucs):
    stem = R.separate(clip, str(tmp_path), "htdemucs", "bass")
    os.remove(stem)
    R.separate(clip, str(tmp_path), "htdemucs", "bass")
    assert len(demucs.calls) == 2


def test_a_failed_run_leaves_no_cache_stamp(tmp_path, clip, monkeypatch):
    def boom(cmd, check=False, **kw):
        raise R.subprocess.CalledProcessError(1, cmd)
    monkeypatch.setattr(R.subprocess, "run", boom)
    with pytest.raises(R.subprocess.CalledProcessError):
        R.separate(clip, str(tmp_path), "htdemucs", "bass")
    assert not os.path.exists(tmp_path / "stems" / "source.txt")
