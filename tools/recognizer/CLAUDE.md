# Recognizer: audio → playable ABC songs (instructions for Claude)

A desktop helper that turns a song recording into a short, playable ABC song for the
Pytanyano device. It is for songs with no usable score or MIDI. Everything is for private
home use: the user supplies the audio (their own MP3s or rips), and the outputs are never
published.

This is a subproject of the Pytanyano firmware repo. Read `../../README.md` (the device)
and `../../docs/SONG_FORMAT.md` (the ABC subset the device plays) first.

## The goal

```
song.mp3 ─▶ separate stems ─▶ transcribe one stem ─▶ beat-grid quantize ─▶ cut the hook ─▶ ABC + A/B preview
            (Demucs: vocals/   (Basic Pitch →          (tempo and downbeats     (user gives the
             bass/other)        MIDI notes)             from the audio)          time range)
```

One command, for example:

```
tools/recognizer/recognize song.mp3 --from 0:42 --to 0:58 --part bass|vocals|other|mix \
    [--hand right|left] [--key auto|Am|...] [--grid 16|12] [--title "..."] [--transpose N]
```

The outputs go in `out/<slug>/`:
- `<slug>.abc`: the playable song.
- `preview_ab.wav`: the original passage, then our version (the parsed ABC rendered with a
  simple piano-ish synth), then both together quietly. The user judges by ear.
- `notes.txt`: bar-by-bar notes, range, and anything that was dropped or changed.
- the intermediate stems and MIDI, for debugging (keep them out of git).

## Building blocks (don't write models ourselves)

- **Stem separation: Demucs** (`htdemucs` or `htdemucs_ft`), MIT. The machine has an
  RTX 4070 laptop GPU, 22 threads and 62 GB RAM, so use CUDA when it's there and fall
  back to CPU.
- **Transcription: Basic Pitch** (Spotify, Apache-2.0). It gives note events with pitch
  bends. Tune onset/frame thresholds and the minimum note length per stem. Consider
  CREPE or pYIN (librosa) for strictly monophonic vocals: they're often cleaner than
  Basic Pitch on a sung line.
- **Beats: librosa** beat tracking, or madmom/BeatNet if librosa misbeats. Ask for
  `--bpm` / `--downbeat` overrides: the user can fix tempo and bar 1 by ear.
- **Quantize and write ABC: reuse `../songcheck/midiref.py abc`**. It already quantizes a
  MIDI part to a grid and writes ABC with explicit accidentals. Extend it rather than
  duplicating it.
- **Check what the device will play: `../songcheck/`** (`songcheck.c` uses the firmware's own
  parser: `make -C tools/songcheck`, then `songcheck song.abc -m out.mid`).

Use a Python venv inside `tools/recognizer/.venv` (git-ignored), and pin versions in
`requirements.txt`. Use Python 3.10 (pyenv 3.10.9 is the system default here).

## Cleanup rules (where the quality comes from)

- **Monophonic line:** keep the top note per onset for melodies and the lowest for bass;
  drop notes shorter than a grid step unless they are clearly articulated.
- **Merge** repeated detections of one held note (a vibrato or bend shows up as
  re-triggers).
- **Octave:** Basic Pitch often jumps octaves on vocals. Pick the octave that keeps the
  line smooth, then place it in the hand's range:
  - right hand around C4–C6;
  - left hand on the bass staff, C2–C4.
  - The whole keyboard is C2–C6 (49 keys); the keyboard's OCTAVE buttons shift it, but songs
    must fit C2–C6 as written.
- **Key:** estimate it (Krumhansl profile over the passage) and write `K:` so accidentals
  read naturally. Keep the original key unless the user asks. These learners want the
  song's character, not easy C major.
- **Rhythm:** keep syncopation, and offer `--grid 12` for swing/triplet feel. Train mode
  checks timing, so prefer clean, readable rhythm over every micro-timing.
- **Length:** a passage (`--from/--to`) is best 8–16 bars, the recognizable hook. Without
  them the whole recording is transcribed (since 2026-11-14), for the user to run on their
  own audio for private learning; Claude builds and tests the tool on free or synthetic
  material and doesn't run whole copyrighted songs through it itself. Whole bars only; a
  pickup bar is allowed.
- **Two hands:** `--right PART --left PART`, one voice each (V:1 treble, V:2 bass); the left
  hand takes the lowest note per onset, the right the top one.
- **Never invent notes.** If a passage is unclear, say so in `notes.txt` rather than
  smoothing it into something plausible.

## The device's ABC subset (what the output may use)

Fields X, T, C, M, L, Q, K, V (`V:1 clef=treble`, `V:2 clef=bass`). Notes with `,` and
`'` octaves, `^ _ =` accidentals, lengths, rests `z`, ties `-`, triplets `(3`, broken
rhythm `>`/`<`, bar lines, repeats `|: :|` `[1 [2`.
- Avoid chords for these songs: one note at a time per voice.
- No lyrics, decorations or grace notes; they're ignored anyway.

Full details are in `docs/SONG_FORMAT.md`. The limits are 4096 notes and 16 voices.

## Status (built)

`recognize` (wrapper for `recognize.py`) and `selftest.py` work end to end. `tests/` covers
every stage (see README.md, Tests): run `.venv/bin/python -m pytest` after any change.
Things the tests taught, so that they aren't undone:
- Basic Pitch cuts a re-struck note with no gap, so same-pitch merging is decided by an
  attack in the stem (an onset with a loudness rise), not by the gap. A drum hit leaking
  into a melody stem lifts a held note a little: re-striking the same pitch needs a
  bigger rise (`RESTRUCK`).
- Skyline: a lower note is accompaniment only if a line note covers it and it is
  quieter. Basic Pitch holds notes too long, so "still sounding" alone drops melody.
- pYIN starts notes early (its window) or late (a slow swell): starts snap to the
  nearest onset. Split on the note's own median pitch, so a slow glide still splits.
- Basic Pitch reports strong overtones (an octave, a twelfth or two octaves up, starting
  with a louder note) as notes: `drop_harmonics`. Otherwise "top note per onset" picks
  them and makes octave errors.
- pYIN: its pitch comes in 0.1-semitone bins, so a held note wobbles by a bin. It ends
  notes about 45 ms late. It notices a pitch change late, so a change starts where the
  pitch began to leave (`departure`), also across a blip of up to 3 unvoiced frames.
  Only notes after real silence snap to an attack (backtracked onsets).
- librosa's beats are 15-20 ms late: they snap to the backtracked onset within 50 ms
  (`snap_beats`). Snapping Basic Pitch note starts back the same way made things worse
  (tried and reverted).
- `place_in_range`: a line that fits as heard isn't moved.
- tflite-runtime (Basic Pitch on Python 3.10) needs numpy 1.x.
- Demucs is seeded (it shifts randomly), and stems are cached per clip.
- The ABC comes from `midiref.py abc` run on a grid-exact MIDI file the recognizer
  writes. midiref itself is unchanged.

## Where results go

- The work area is `../../assets/songs_work/`: scores, validation and previews. It's
  shared with the reference-checking pipeline, so look at `status.csv` there for which
  songs still need this tool.
- A song the user approves by ear moves to `../../assets/songs/NN_slug.abc`. NN orders the
  library (the easiest first). Keep the existing file names: history keys use them.
  Then update `test/host/test_builtin_songs.c` (count) and the song list in `README.md`.
- Don't commit downloaded or ripped audio, stems or protected reference files. Add them
  to `.gitignore`.

## First batch

These are the songs no score or MIDI could be found for, so this tool is their only way in:
- Zitti e buoni, I Wanna Be Your Slave (Måneskin)
- Becoming Insane, Deeply Disturbed (Infected Mushroom)
- Орбит без сахара (Сплин)
- Pasadena (Maywood)

Plus whatever `assets/songs_work/status.csv` marks as `not_found` or unverified. Start
with one easy single-line riff (for example, a bass riff) to tune the pipeline, then the
batch.

## Done means

- `recognize` works end to end on at least one song, and the A/B preview sounds right to
  the user.
- `songcheck` parses every produced ABC, and every bar sums to the meter.
- The host tests still pass (`make -C test/host`).
- A short `README.md` here explains the install and usage for the user.

## House rules (same as the main repo)

- Commit only when everything is green. End commit messages with the session
  attribution line if one is given.
- Never touch `.claude/` or `hardware/kicad`.
- Never put the Wi-Fi credentials or the OTA token in any file. They live only in the
  git-ignored `sdkconfig.secrets`.
- Don't flash or OTA the board unless the user says it is available.
