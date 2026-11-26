# Pytanyano: what the instrument can do (a brief for designing learning programs)

Pytanyano is a home-made, stand-alone piano trainer. A USB-MIDI keyboard (M-Audio
Keystation 49 MK3, 49 keys, C2–C6 at its normal octave) plugs into a small box with a
320×240 colour touch screen, speakers and a volume knob. The box makes the sound itself
and shows notes, hints and results; no phone or computer is needed while practising.
Learners: a 9-year-old and an adult beginner, at home. Interface languages: English,
Russian, Montenegrin.

Use this document to design practice material the device can run as it is: songs,
course lessons and note-reading levels. What it can and cannot check is listed, so a
program only asks for things the device can verify.

## 1. Controls and feedback

- **Sound**: 7 instruments (grand piano sample, FM piano, organ, bells, flute, 8-bit,
  strings), velocity-sensitive, sustain pedal, pitch and mod wheels.
- **Screen**: the music as a scrolling score (one or two staves) or as a "piano roll"
  (bars as long as the notes are held); a key strip (the keyboard drawn on screen)
  that lights the keys to play next.
- **Hand colours**: keys for the right hand light sky blue, the left hand amber; a
  moment for both hands says "left A, right C".
- **Metronome** (per player): off / soft / loud; on a song's beats, every tick the
  same, starting with the first key pressed and then running steadily like an external
  metronome.
- **Navigation**: the keyboard's arrow, centre, Play and Stop buttons, or touch.
- **Players**: several named profiles; each keeps its own settings, progress, best
  results and history.

## 2. Practice modes

| Mode | What the learner does | What is measured |
|---|---|---|
| **Free play** | Plays anything (a paper score on the stand). | Notes played, pace, loudness range. |
| **Follow** | The score scrolls; it **waits at every note** until it is played. | Right / wrong notes, accuracy. |
| **Train** | The song **keeps the beat**; it waits only briefly for a late note (setting: none / ½ beat / 1 beat / 2 beats / always), then counts it missed. | Early / on time / late (±80 ms is "on time"), note length short / right / long (±30 %), right / missed / wrong. |
| **Game** | Notes fly towards a mascot; catch them in time. Levels Easy / Normal / Hard (60 / 80 / 100 % tempo, timing window 300 / 200 / 120 ms, fewer notes on Easy), lives, score, combos, optional speed-up. | Score, hits, misses, streak. |
| **Beetles** | Note reading: a note appears on the staff, the learner presses its key. | Right first time, time per note. |
| **Course** | Short lessons of pages and tasks (below). | Each task's own check. |

Per-song practice settings (per player): tempo 40–150 %, which hand to practise (left /
both / right; the other hand can play by itself), key hints on/off per mode, count-in,
score or roll view.

Every run ends with a summary (accuracy, medals at 60 / 80 / 95 %, timing and length
counts, tempo played, best streak) and is kept in a per-player history, shown on the
web page too.

## 3. Songs (the main content you can write)

Songs are plain-text **ABC notation** files (or standard MIDI files), uploaded on the
device's web page or built in. What the device reads:

- Headers: `X:` `T:` `M:` (meter) `L:` (unit length) `Q:` (tempo) `K:` (key, any
  major/minor/mode). One tempo and one meter for the whole song.
- Notes: `C D E F G A B` = the octave from middle C (C4); `c` = C5, `c'` = C6, `C,` = C3,
  `C,,` = C2. Accidentals `^` `_` `=`; lengths `C2`, `C/2`, `C3/2`; rests `z`; chords
  `[CEG]`; ties `-`; triplets `(3`; broken rhythm `>` `<`; repeats `|: :|` with endings.
- **Two hands**: `V:1 clef=treble` (right hand) and `V:2 clef=bass` (left hand).
- Ignored without error: lyrics, decorations, grace notes, slurs, chord symbols.
- Limits: 4096 notes after repeats; **every note must lie in C2–C6** (the 49 keys);
  bars must be complete.

Example:

```abc
X:1
T:Minuet in G (opening)
M:3/4
L:1/8
Q:1/4=100
K:G
V:1 clef=treble
d2 G A B c | d2 G2 G2 | e2 c d e f | g2 G2 G2 |
V:2 clef=bass
[G,B,D]4 A,2 | B,6 | C6 | B,6 |
```

Good songs for these learners: **catchy, instantly recognisable, with drive** (riffs,
groove, film and game themes, rock, Latin, swing). Not nursery tunes. Built in today:
an original warm-up (Stomp Steps), Seven Nation Army, Du hast, Bella Ciao, Oye Como Va,
We Wish You a Merry Christmas, In the Hall of the Mountain King, Sweet Dreams, Jingle
Bells, Happy Birthday, Eine kleine Nachtmusik, Mission: Impossible, Für Elise,
Korobeiniki (Tetris), The Pink Panther, Megalovania, Katyusha, the Turkish March, The
Entertainer. Riffs are often one-hand (left-hand bass riffs work well).

Useful for a program: several **versions of one song in rising difficulty** (melody
only → melody with a simple bass → both hands), as separate ABC files with clear titles.

## 4. The course (lessons the device runs step by step)

A lesson is a list of steps: explanation pages and tasks. A task is passed after a set
number of right answers. These step types exist (new lessons must use them):

| Step | The learner… |
|---|---|
| **Page** | reads a short text, optionally with a picture: staff, treble / bass clef, note lengths, sharps / flats, sitting posture, hand shape, a rhythm, fingering on a small keyboard, a key signature, chords. Keys can be lit on the strip. |
| **Group** | presses a black key from a group of 2 or 3. |
| **Name** | presses the named note (any octave), from a given set. |
| **Every** | finds a named note in N octaves. |
| **Key** | presses one exact key (e.g. middle C). |
| **Meet** | meets a new note: its key lit, then presses it. |
| **Ear** | hears two notes and says whether the second is higher or lower. |
| **Seq** | plays a sequence of exact keys in order, optionally steadily (even timing). |
| **Beat** | presses any key on N metronome ticks in a row. |
| **Hold** | holds a key for N beats (it ticks while held). |
| **Detach** | plays notes one by one, each let go before the next (no smudging). |
| **Even** | presses a note N times, evenly loud. |
| **Rhythm** | taps a rhythm pattern with the ticks (eighths: note, held, rest); a bar to listen, then N clean passes. |
| **Held** | holds one key down and plays a sequence over it. |
| **Chord** | plays chords, all keys of each together. |
| **Beetles** | passes a Beetles level (hand-over to that mode). |
| **Song** | plays a built-in song in Follow or Train, to a target accuracy. |

A task can be "blind" (no key strip: played by feel). Texts can show note names in the
learner's notation (C D E or Do Re Mi). Each text exists in English, Russian and
Montenegrin, and must fit a 320×240 screen: a page is 2–4 short lines.

The current course (19 lessons): black-key groups; C, D and E; F, G, A, B; octaves;
middle C; sitting and touch; right hand; left hand; reading notes; beat and note
lengths; sharps and flats; bass clef; first songs; eighths and rests; both hands; the C
major scale; key signatures; first chords; Für Elise.

## 5. Beetles (note-reading levels)

A beetle sits where a note is on the staff; the learner presses its key. A level has a
range of notes, a clef (treble / bass / both), with or without sharps and flats, an
optional time limit per note, optionally "the name only" (no staff), and optionally
**note lengths** (hold the key for the note's value with a metronome tick: whole,
dotted half, half, quarter, eighth). A level opens the next at 90 % right first time and
a median of 3 s a note; missed and slow notes come back more often. The 13 levels go
from C–G around middle C, through ledger lines, the bass clef, both clefs, sharps and
flats, to note lengths.

## 6. What the device cannot do

- It does not listen to an acoustic piano or the voice: only the MIDI keyboard.
- No fingering check (it cannot see fingers), no dynamics marking (p/f) beyond the
  "evenly loud" task, no pedalling exercises, no tempo or meter changes inside a song.
- No audio playback of recordings; songs are notes, played by its own synthesizer.
- One song file = one tempo, one meter, one key; at most two hands.

## 7. What to produce

1. **Songs** as ABC (section 3): ready to upload. State the target mode (Follow /
   Train / Game) and tempo for each.
2. **Lessons** as a list of steps using only the step types in section 4, each with its
   text (short, in English; translations can follow), its parameters (notes as names
   with octave, e.g. C4, counts), and which picture or lit keys a page shows.
3. **Beetles level ideas**: note range, clef, accidentals, time limit, lengths.
4. **A plan**: which lessons, levels and songs in which order, with how much daily time,
   for each learner (a 9-year-old, an adult), and what result means "move on".
