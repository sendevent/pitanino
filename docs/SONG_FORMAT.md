# Song format

Pytanyano plays songs from two kinds of files:

| Format | Extension | Use it when |
|---|---|---|
| **ABC notation** | `.abc` | Writing or editing by hand, or asking an LLM to transcribe sheet music. Plain text. |
| **Standard MIDI file** | `.mid` | Exporting from notation software (MuseScore, etc.) or downloading. |

MusicXML is not read directly: export it as MIDI from MuseScore, or ask an LLM to
convert it to ABC.

Internally both become the same model (`components/music/include/song.h`): a list of
notes (pitch, start, length, staff/hand), one tempo, one time signature, one key.

## ABC notation (the recommended format)

ABC is a decades-old text notation for tunes. A whole song looks like this:

```abc
X:1
T:Twinkle, Twinkle, Little Star
M:4/4
L:1/4
Q:1/4=100
K:C
C C G G | A A G2 | F F E E | D D C2 |
G G F F | E E D2 | G G F F | E E D2 |
C C G G | A A G2 | F F E E | D D C2 |]
```

### Header lines (one per line, before the music)

| Field | Meaning | Example |
|---|---|---|
| `X:` | Tune number (any number; starts the tune) | `X:1` |
| `T:` | Title | `T:Ode to Joy` |
| `M:` | Meter (time signature); `C` = 4/4, `C|` = 2/2 | `M:3/4` |
| `L:` | Unit note length: what a plain letter means | `L:1/8` |
| `Q:` | Tempo, beats per minute | `Q:1/4=90` (or just `Q:90`) |
| `K:` | Key, **last header line**; music follows | `K:G`, `K:F`, `K:Am`, `K:Bb`, `K:Em` |
| `V:` | Voice (for two hands), see below | `V:2 clef=bass` |

Defaults: `M:4/4`, `Q:1/4=100`, `K:C`, and `L:` per the ABC standard (1/8, or 1/16
when the meter is below 3/4, e.g. 2/4). `Q:90` means 90 quarter notes per minute; the
old form `Q:C=120` is accepted too. Only the first tempo and meter are used for the
whole song (a later `M:` still sets how long a `Z` bar rest is).

Keys: all major and minor keys, mode words (`K:Ddor`, `K:Gmix`, ...) and `K:none`.

Only the first tune of a file is played (from its `X:` to the next `X:`). A blank line
ends the tune, unless the next line continues the music: a line starting with `V:`,
`[V:`, `K:`, `L:`, `M:`, `Q:`, `w:`, `%`, or any line containing a bar line `|`. So
blank lines between the voices of a two-hand piece are fine, and prose after the
tune is ignored.

### Notes

- **Pitch**: `C D E F G A B` is the octave starting at middle C (C4); `c d e f g a b`
  is one octave higher. `'` raises an octave, `,` lowers one:
  `C,` = C3, `C` = C4 (middle C), `c` = C5, `c'` = C6.
- **Accidentals** before the letter: `^` sharp, `_` flat, `=` natural, `^^` / `__`
  double. Like printed music, an accidental lasts until the bar line; the key
  signature applies otherwise.
- **Length** after the letter, as a multiple of `L:`: `C2` twice as long, `C/2` or
  `C/` half, `C3/2` one and a half, `C//` a quarter.
- **Rests**: `z` (same length rules, e.g. `z2`); `x` is an invisible rest; `Z` / `Z4`
  rest for one / four whole bars.
- **Chords**: notes played together in square brackets: `[CEG]2`.
- **Ties**: `-` joins a note to the next one of the same pitch: `G2-G` is one long G.
- **Triplets**: `(3CDE` = three notes in the time of two.
- **Broken rhythm**: `C>D` = dotted C + short D; `C<D` the opposite.
- **Bar lines**: `|`, `||`, `|]`. Repeats: `|:` ... `:|` (also `::`), with endings
  `[1` ... `:|[2` ..., `|1`, lists and ranges (`[1,3`, `[1-2`), up to 8 passes. A `:|`
  without `|:` repeats from the start (or from the previous repeat).
- **Accidentals** carry through the bar for the same letter in the same octave (as in
  printed music); a tie carries one across the bar line.

### Two hands

Each hand is a voice. `clef=bass` puts it on the lower staff (left hand):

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

Voices can also alternate line by line (`V:1` line, `V:2` line, `V:1` line...); each
voice keeps its own position in time. A voice goes to the left hand with `clef=bass`
(or just `bass`) on its `V:` or `K:` line; without any clef, the first voice is the
right hand and the second the left. Inline fields `[V:2]`, `[K:G]`, `[L:1/16]` work
inside a line, and `&` overlays a second voice within a bar.

Notes struck twice at the same moment (two voices in unison) are played once.

### What is ignored

Lyrics (`w:`), decorations (`!p!`, `.`, `~`), grace notes (`{g}`), slurs (`(` `)`),
chord symbols in quotes (`"Am"`), comments (`%`) and other header fields are skipped
without error, so most ABC found online plays as-is.

### Asking an LLM for ABC

> Transcribe this sheet music into ABC notation for a beginner keyboard trainer.
> Use one `X:` tune with `T:`, `M:`, `L:`, `Q:`, `K:` headers. If there are two staves,
> write them as `V:1 clef=treble` (right hand) and `V:2 clef=bass` (left hand). Keep
> every bar complete, use `z` for rests, and output only the ABC text.

Check the result by loading it: the device reports the line number (counted from
the top of the file) of anything it cannot read.

Limits: 4096 notes after repeats are expanded, 16 voices, 512 repeat/ending marks.

## Standard MIDI files

Format 0 and 1 are supported (format 2 and SMPTE timing are not). Notes on MIDI
channel 10 (drums) are ignored. The first tempo, time signature and key signature
events apply to the whole song. The title is the name of the first track (the
conductor track), else the first named track; non-ASCII characters are dropped
because the screen font has no glyphs for them. Hands: in a multi-track file the
first track with notes is the right hand and the second the left hand; further tracks
and single-track files are split at middle C (C4 and up = right hand). The song
length is rounded up to a whole bar. Notes still held at the end of a track end
there; zero-length notes are dropped.
