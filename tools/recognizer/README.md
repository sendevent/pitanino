# Recognizer

Turns a song recording into a short song the Pytanyano device can play. It separates the
instruments (Demucs), turns the chosen part into notes (Basic Pitch, or pYIN for a sung
line), lines them up with the beat, and cuts out the hook as an ABC file. An A/B audio
preview lets you compare it with the original by ear.

It is for songs that have no score or MIDI to work from. Home use only: the audio and
everything made from it stay out of git.

## Install

Needs Python 3.10, `ffmpeg` and a C compiler (for the device's song parser). An NVIDIA GPU
makes Demucs fast. Without one, it runs on the CPU, about a minute per 20 s clip.

```sh
cd tools/recognizer
python3.10 -m venv .venv
.venv/bin/pip install --no-cache-dir torch==2.5.1 torchaudio==2.5.1 \
    --index-url https://download.pytorch.org/whl/cu121
.venv/bin/pip install --no-cache-dir -r requirements.txt
```

The first run downloads the Demucs model (about 80 MB, into `~/.cache/torch`).

## Use

Listen to the song and note where the hook starts and ends. `--from` should be close to
the first beat of its first bar.

```sh
tools/recognizer/recognize song.mp3 --from 0:42 --to 0:58 --part bass   # one passage, one hand
tools/recognizer/recognize song.mp3 --right vocals --left bass          # the whole recording, two hands
```

- `--from`/`--to`: the passage. Leave both out for the whole recording (either alone runs to
  the start or the end).
- `--right PART --left PART`: two hands, one score with two voices (treble and bass). Each
  hand gets its own stem; give one of them for a single hand. The same stem for both (a
  piano, say) splits it: the top notes for the right hand, the lowest for the left.

- `--part bass|vocals|other|guitar|piano|mix`: which stem to transcribe (one hand). `other`
  holds guitars, synths and keys. `guitar` and `piano` switch to the 6-stem model
  (`htdemucs_6s`). `mix` skips separation (for a solo instrument).
- `--hand left|right`: which staff and range: left C2–C4 (the default for bass), right
  C4–C6.
- `--key auto|Am|Eb|...`: the key signature. `auto` estimates it.
- `--grid 16|12`: sixteenths, or eighth-note triplets for a swing feel.
- `--title "..."`, `--composer "..."`, `--transpose N` (semitones).
- `--pickup N`: N grid steps before bar 1 belong to the hook.

If the beat is wrong (the tempo is double or half, or bar 1 is off), fix it by ear:

- `--bpm 128`: the tempo. With only this, the tracker still follows any drift.
- `--bpm 128 --downbeat 0:42.31`: a steady grid from that moment. This is best for
  electronic music.

Basic Pitch can be tuned with `--onset`, `--frame` and `--min-ms`. Lower values catch
more notes and more noise. `--transcriber pyin|basicpitch` overrides the automatic
choice: pYIN for vocals, Basic Pitch for everything else. For a sung line or a legato
lead, try both and keep the one that sounds closer. A re-run reuses the stems, so it
takes seconds.

### What comes out

In `tools/recognizer/out/<slug>/`:

- `<slug>.abc`: the song.
- `preview_ab.wav`: the original passage, then ours, then both together. Over a minute
  (a whole song), only the two together. `ours.wav` and `original.wav` are each on their own.
- `notes.txt`: tempo, key, range, bar-by-bar notes, what was dropped or moved, and bars
  that were unclear. Unclear bars are left as heard, never filled in.
- `stems/`, `clip.wav`, `*.grid.mid`, `*.device.mid`: for debugging. Re-runs on the same
  passage reuse the stems.

Every ABC is parsed by the firmware's own parser (built from `components/music`), and
each bar is checked against the meter. The exit code is 1 if anything is wrong.

When a song sounds right, copy it to `assets/songs/NN_slug.abc` (see `CLAUDE.md`).

## Tests

```sh
.venv/bin/pip install --no-cache-dir -r requirements-dev.txt
.venv/bin/python -m pytest                     # everything, about 2 minutes
.venv/bin/python -m pytest -m "not slow"       # without the real models, about 40 s
```

Every stage has its own tests, written around how it could go wrong:

- the arithmetic of meters, bars and keys;
- the beat grid on a click track;
- attacks, pYIN and Basic Pitch on synthetic notes with known answers;
- each cleanup rule (overtones, re-triggers, ghosts, skyline, octaves, range, rests);
- the line → MIDI → ABC → firmware-parser roundtrip in every meter, with pickups,
  ties and accidentals;
- the stem cache, the preview's timing and `notes.txt`;
- the whole command, with the models faked and everything else real.

The `slow` tests run the real Demucs and Basic Pitch through the self-test. They require
what each case recognizes today, note for note, so a drop fails.

## Self-test

```sh
.venv/bin/python selftest.py                       # Korobeiniki on piano + drums, the mix
.venv/bin/python selftest.py --song ../../assets/songs_work/scores/seven_nation_army.abc --part bass
.venv/bin/python selftest.py --part other --program 73 --transcriber pyin   # a flute, pYIN
```

The self-test synthesizes audio from a known ABC with FluidSynth (the line plus a drum
beat), recognizes it, and compares the result with the score note by note. The bass
riff, a piano melody and a flute through pYIN all come back note for note. FluidSynth's
choir and voice pads swell in slowly and overlap their notes, so they make poor test
singers (40–60%). Basic Pitch starts such slow attacks about a sixteenth late.
