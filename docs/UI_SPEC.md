# Pytanyano UI spec (LVGL 9, 320×240, RGB565)

From the Claude Design project "Pytanyano UI Redesign" (artboards in "Pytanyano
Screens"). Implemented in main/gui (colours and fonts in theme.h). Where the firmware
differs from the design:

- Home has a settings button (the design reached settings only through the Wi-Fi icon,
  which is no use with the buttons alone). Home is the "Home v2" list of the design
  (2026-10-21): no mascot, greeting or week dots any more.
- Game: next keys on the strip are sky like elsewhere (note colours made C look like a
  wrong key).
- Settings: no metronome row (there is no metronome yet); "Sound" is the instrument.
- Add songs: .abc and .mid files (the design said .mid or .xml).
- "Plug in the keyboard" can be put aside (any button, a tap, or a web-page note) to
  play without keys.

## Colour tokens
| token | hex | use |
|---|---|---|
| bg | #0F1330 | screen background |
| bar | #0A0D24 | status bar, bottom bar, key-strip bed, roll gutter |
| surface | #1A2047 | cards, list rows, tiles |
| surface2 | #252C5C | buttons, future roll bars, chips |
| line | #343C70 | tracks, dividers, empty dots, switch off |
| scroll | #5A628F | scrollbar thumb, game hit line |
| text | #F3F1EA | primary text |
| text-dim | #A7ADCF | labels, units, meta (≥10 px) |
| text-mute | #8A91B8 | inactive labels only |
| paper | #F6F1E4 | score background |
| paper-band | #DDE7F7 | playhead band on paper |
| ink | #23263A | staff symbols, upcoming notes on paper |
| staff | #9A9585 | staff lines |
| teal | #2EC4A6 | right / held / success, Free play, primary button |
| sky | #4C9DFF | next notes, Follow, links |
| sun | #FFC23D | FOCUS ring, Train, "too short", medals, brand |
| coral | #FF7A59 | too long, late |
| red | #F0564A | wrong key, missed |
| pink | #FF6FA8 | Game, lives |
| lilac | #A88BFF | other hand |

Mode colours (mode label in status bar + home tile icon): Free teal · Follow sky · Train sun · Game pink.

Note-name colours (Game pills, Free-play "last notes"): C #FF6B6B · D #FFA94D · E #FFD43B · F #69DB7C · G #4DABF7 · A #9775FA · B #F783AC. Text on them is always bg #0F1330.

## Note states
| state | key strip | dark roll / game | paper score |
|---|---|---|---|
| next (to play) | sky #4C9DFF + note name | sky / note colour | #2F7FE0 + "play E" chip |
| held (correct, down) | teal #2EC4A6 | teal fill grows from bar start to hit line | — |
| played OK | — | teal | #17A086 |
| missed | — | red | #D8443A |
| wrong key | red #F0564A | — | — |
| other hand (auto) | lilac #A88BFF | lilac | #7E5FE0 |
| upcoming | key default | surface2 #252C5C, label text-dim | ink #23263A |
| too short / right / too long (Train) | — | sun / teal / coral | — |
| early / on time / late (Summary) | — | sky / teal / coral | — |
Priority on a key: wrong > held > next > other > default.

## Type (Montserrat regular only)
- 28: count-in beat numbers
- 24: Free-play timer
- 20: screen hero titles ("Get ready!", "Plug in the keyboard"), instrument name, summary %, stat values
- 16: home row titles, header titles, score, primary button, "Great!"
- 14: list titles, settings labels/values, secondary buttons, tempo/streak values
- 12: status bar, descriptions, bottom-bar counters, chips, pill letters
- 10: units/meta/parent numbers only (never essential for the child), key-strip labels
Line heights: 10→12, 12→14, 14→16, 16→20, 20→24, 24→28, 28→32.

## Layout grid
- Status bar: y 0–20, pad 6, gap 6. Left: MODE (mode colour) + song title. Right: tempo (bell icon + value, dim), Wi-Fi icon (teal=connected, line=off, red=error; tap → Wi-Fi settings), volume knob (volume icon + %). Game: lives (5 × 9 px circles, 2 px pink border, filled = alive) before Wi-Fi.
- List/menu screens: header bar y 0–28 (back button 26×22 r6 surface2).
- Music screens: content y 20–178, key strip y 178–222, bottom bar y 222–240 (pad 6, 10–12 px: bar n/N, counters, instrument, keyboard slider %, CPU optional).
- Margins 6–8 px; card radius 8–10; pill/button radius = h/2.

## Key strip (child DC: KeyStrip)
- Bed 320×44, colour bar. Range 3 octaves, 21 white keys, default C3–B5 (MIDI 48–83); window shifts by octave to keep the song's range.
- White: x = 3 + i·15, y 2, 14×40, radius 0 0 3 3, #F4F1E8.
- Black: after white 0,1,3,4,5 of each octave: x = 3 + (i+1)·15 − 5, y 2, 9×24, radius 0 0 2 2, #1A1D2E.
- Labels: note letter, 10 px, colour bg, bottom-aligned (pad 3) on coloured white keys only.
- Middle C marker: 4 px dot #B5AE9C, 2 px above the label baseline, when C4 is uncoloured.
- Disconnected: whites #4A5078, blacks #1A1E38.

## Focus (keys: next / select / back)
- Focused object: outline 2 px sun #FFC23D, outline_pad 2 (buttons, tiles), 1 for stacked list rows.
- Exactly one focused object per screen; default focus on the most likely action (last mode, current song, "Again").
- Next = move focus (wraps), Select = activate / enter edit (steppers, segmented), Back = leave edit, then screen back. In Follow/Train/Game: Back = pause → Summary.

## Screens
- Home ("Home v2", the song row kept out of the list): under the status bar one vertical list (y 20–202) of 6 rows 294 × 46 r12, 6 apart, 8 from the left and 18 from the right; 3 fit, the fourth cut by the list's bottom edge; under it the chosen song as a fixed row 304 × 33 at y 204 (surface, sky note icon, "Song N of M" 10 px over the title 14 px, best % + medals or a "new" chip, chevron); always-on 4 px scrollbar (thumb mute #8A91B8 r2, pad 6 right, 4 top/bottom) over a pale surface2 track; the focused row scrolls into view. Row: bg gradient #232B5E → surface (vertical), 1 px top border line #343C70, shadow width 6, offset y 3, #05071A at 60 %; icon disc 32 px at (10, 7) in the mode colour, name 16 px at (52, 4) (14 px if too long), hint 12 px dim at (52, 25) (Beetles: lilac), chevron 12 px mute 12 px from the right. Order: Free play, Follow, Train, Game, Beetles, Course; the arrows run on from the last row to the song row.
- Songs: rows 306×40, gap 4; level badge 24×24 (1 teal, 2 sun, 3 coral); title 14, meta 10 (hands, meter, tempo); right: best % + 3 medals, or "new" sun pill. Scrollbar 3 px at x 315. Footer: upload hint + IP.
- Follow: grand staff, staff space 6 px, treble lines y 52–76, bass y 112–136, 24 px per beat, playhead x 108 (band 20 px + 2 px sky line), clef/key/time area x 0–58 painted over scrolling notes. Progress 3 px at top of paper. Notehead 9×7 ellipse; stem 1 px × 17; beam 3 px.
- Train: 5–7 pitch lanes × 30 px from y 24, gutter 28 px (labels 10 px, current lane sun), hit line x 95 (2 px sun), 36 px per beat, bars h 20 r10. Current: sun 2 px border, teal fill to hit line. Bottom bar: short / right / long counters.
- Game: lanes by pitch (22 px), hit line x 64, runner (mascot 32 px) on ground y 162, pill h 18 r9, caught pill flashes white + 2 rings (22 & 36 px, 2 px, 200 ms). Score 16 px + combo chip (sun) top right. "Great!/Good/Miss" 16 px, 600 ms.
- Free play: instrument picker (focused, left/right cycles), timer, 3 tiles (notes, notes/min, velocity range bar 0–127), last 9 notes as note-coloured chips (newest right, 2 px text ring).
- Summary: lv_arc 76 px (width 7, teal on surface2), title sun 20, last-6-runs bars (10 px, current teal), timing & length stacked bars (h 10), tempo & streak tiles, buttons 38 px tall: Again (teal, focused), Next song, Home.
- Settings: rows 304×30, gap 3; stepper buttons 22×22; segmented (selected sky); switch 32×18 (on teal, off line).
- Count-in: 4 discs 48 px (past #2B4A80, current sky + sun ring, future 2 px line border), number 28 px; first-note chip; next key lit on strip.
- No keyboard: shown whenever USB host has no MIDI device; replaces any screen; strip dimmed; returns automatically.
- Add songs: lv_qrcode 84 px (21 modules × 4) on paper card, 3 numbered steps, storage bar, focused "Back to songs".

## Mascot "Pyta" (shapes only)
Body circle teal (100%×88%), feet 2 × rounded rect #22A88E, eyes #F3F1EA with bg pupils, cheeks #FF8FB8, mouth half-ellipse bg. Draw as lv_obj circles; scale by size.

## Performance notes
Only flat fills; one vertical gradient (Game sky #161D4E→#0F1330). No opacity layers. Redraw only roll/score area per frame; status/bottom bars on change.
