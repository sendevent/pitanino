# Pytanyano

A home music trainer for a kid: plug a USB-MIDI keyboard into the ESP32-S3, and it
plays through its own speakers (sampled grand piano and more), shows the notes on a
touch screen, and offers four ways to practise. No phone or laptop needed.

```
USB-MIDI keyboard ──USB──▶ ESP32-S3 (USB host) ──I2S──▶ 2× MAX98357A ──▶ speakers L/R
                                │
                                ├─SPI──▶ ILI9341 touch screen (LVGL)
                                ├─ADC──◀ volume potentiometer
                                └─Wi-Fi─▶ web page: songs, settings, remote screen
```

Works with any class-compliant USB-MIDI keyboard. Current target: M-Audio
Keystation 49 MK3 (the Keystation 61 MK3 is under repair, see `docs/kb/`).

## Modes

All four end with a summary and are kept in a history, so progress shows per song.

| Mode | What it does |
|---|---|
| **Free play** | Just play (paper score on the stand). Counts notes, pace, loudness range. |
| **Follow** | The score scrolls on screen (one or two staves). It waits at each note until it is played; the next keys are hinted on the key strip. |
| **Train** | In time: the song keeps the beat, standing at a note not played in time for a moment (Settings: Train waits no / half a beat / 1 beat / 2 beats / always) before it counts as missed. Notes as bars as long as they should be held; a held key fills its bar and a chip says "keep holding" / "let go!"; played bars turn teal (right), yellow (too short) or coral (too long). |
| **Game** | Note pills fly towards Pyta the mascot; catch them in time for points and combos. Levels Easy / Normal / Hard (60 / 80 / 100 % of the chosen tempo; one key a beat (the top note of a chord) / an eighth apart / every note to catch, the rest playing by themselves; timing window 300 / 200 / 120 ms; 7 / 5 / 3 hearts, Easy has no game over), catch and miss sounds, optional speed-up (+5 % per 10 hits in a row, up to +30 %), a finish line at the end. |
| **Beetles** | Note reading: a beetle sits on the staff where a note is (or only its name is shown) and the child presses its key. Thirteen levels, from C-G around middle C to both clefs with sharps and flats, then note lengths (hold the key for the note's value, with a metronome tick). Each opens the next at 90 % right first time and a median of 3 s a note; the first levels forgive the octave. Missed and slow notes come back more often. |

Picking a song in the list asks how to play it (Follow, Train or Game). The key strip
is the whole keyboard (49 keys, C2..C6, the same four groups of black keys). The
keyboard doesn't report its OCTAVE shift (checked with a MIDI log: the buttons send
nothing, and the shift survives power-off), so a song run or a Beetles round from the
levels starts with "press the leftmost white key": that key tells the shift, and the
board undoes it for the run (sound and judging; Enter starts without it). A shift
changed mid-run is followed. Nothing ever asks to press OCTAVE; Free play keeps the
keyboard as it is. Every built-in song fits the 49 keys (Für Elise uses E2..E5). The
right note in the wrong octave turns its key yellow and says where the note is ("hand
to the right"). Song modes start with a count-in that shows the first note. The summary shows the
right-notes ring, the last runs, early / on time / late and short / ok / long counts,
the tempo played and the best streak; songs earn up to three medals (60 / 80 / 95 %).
With network time, Home shows the days practised this week.

Settings: tempo (40-150 %), which hand to practise (the other hand can play along),
how long Train waits for a late note, the metronome (off / soft / loud, per player; on a song's beats, every tick the
same, from the first key pressed and then running steadily like an external one; in Free play at the "tempo, no song" setting; the drum icon in the top bar switches it while playing), notes as score or roll, count-in, key hints per mode (the keys to
press next, and faintly the ones after; holding the key strip toggles them while
playing), sound, language (English, Russian, Montenegrin), note names (C D E or
Do Re Mi / До Ре Ми), Use Wi-Fi (off: the radio stays off, e.g. on a board whose supply can't start it), Wi-Fi (arrows between the fields and buttons; Enter types into a field with the on-screen keyboard, its ✓ goes on, Stop back), touch calibration (tap four crosses). The player's name
(the course, records) is set on the web page or typed with the piano (Settings >
Player name: the white keys are A..Z). A new Game record (records are per level)
asks who played the same way.

The UI follows the Claude Design redesign: [docs/UI_SPEC.md](docs/UI_SPEC.md).

## Firmware

| Path | Role |
|---|---|
| `components/music/` | Platform-independent core, unit-tested on the PC: song model, **ABC** and **MIDI** parsers, practice engine, notation helpers, history lines |
| `components/usb/` | Patched copy of the ESP-IDF USB host stack (Keystation enumeration fix) |
| `main/usb_midi_host.c` | USB host: finds the MIDIStreaming interface, streams bulk IN, recovers from errors |
| `main/synth.c`, `piano.c` | 24-voice synth: sampled grand piano from flash plus FM/additive instruments, limiter |
| `main/audio_out.c` | Audio task on core 1: MIDI queue → synth → I2S 44.1 kHz; volume pot |
| `main/gui/` | LVGL user interface: home, songs, add songs (QR code), play (score / roll / game views, count-in), summary, settings, "plug in the keyboard" |
| `main/library.c` | Built-in songs (`assets/songs`, compiled in), uploaded songs and history (LittleFS), settings (NVS) |
| `main/web.c` | Web page and API on port 80: songs, player name, Wi-Fi, live screenshot, remote keys |
| `main/net_log.c` | Wi-Fi start (brownout-safe), log server, firmware upload over Wi-Fi |
| `main/lcd.c`, `touch.c` | ILI9341 and XPT2046 drivers |
| `components/i18n/` | UI texts in English, Russian, Montenegrin (`include/i18n_strings.h`, side by side) |
| `tools/gen_fonts.sh` | UI fonts with Cyrillic and Montenegrin letters (Montserrat + LVGL symbols) |
| `tools/piano/convert.py` | Builds the piano sample bank from Salamander / any SFZ, with preview WAVs |
| `tools/gen_glyphs.py` | Music symbols (Noto Music) as bitmaps for the score |
| `tools/read_midilog.py` | Reads a `MIDI_LOG` build's log of the keyboard's raw USB-MIDI packets from the board (a diagnostic) |
| `tools/sim/` | Screens rendered on the PC into PNGs (`make -C tools/sim`, after a firmware build): the Beetles screen in all its states, Home and the song list, in every language |

Plain ESP-IDF **v5.5.1** with managed components LVGL 9.2 and LittleFS. The earlier
Arduino test firmware is kept in `legacy/`.

## Controls

- **Status bar** (Home): the instrument (a list to pick from), settings and Wi-Fi (its
  network, connected or why not (not found: only 2.4 GHz; wrong password), signal, a
  way to its settings) are buttons; up from the first row of the list reaches them,
  left and right walk along the bar, down returns to the list. The Wi-Fi
  icon opens the same on every screen.
- **Touch** the screen (calibrate it once: Settings > Touch screen), or:
- **BOOT / RST**: only for the board (flashing, reset); the firmware doesn't use them.
- **Keystation buttons** (DAW mode "Mackie", the default), the same on every screen:
  the **arrows move the focus** to the nearest control in their direction (up/down between
  rows, left/right along a row; a yellow ring shows it), the **button in the middle of the
  arrows presses** it, **Stop goes back** (while playing: pauses; in the pause: finishes).
  A value in Settings: the middle button starts editing, left/right change it, up/down or
  the middle button end it. While playing, the controls are on screen: pause (focused at
  the start, so the middle button pauses), the key hints' eye, the sound, the restart ↻ at
  the bottom right; the pause panel has Go on / Restart / Finish / Songs / Settings
  (Settings' Back starts the song again with them). **Play**: pause / go on; twice quickly:
  restart; before the first key it starts without it. Unplugging the keyboard pauses too.
  Beetles works the same way (Play twice: the level again); the course has the sound and
  Settings in its top bar and its answers as buttons. The name screen's keys can be walked
  with the arrows too. The keys to play light sky blue for the right hand, amber for the
  left; a moment for both hands says so ("left A, right C").
  Other buttons are logged (and shown with GUI_PERF builds).
- **Web page** (`http://<ip>/` when Wi-Fi is up): remote buttons, test keys, live screen.
- **Volume pot** and the keyboard's **volume slider** (CC7): the higher of the two is the
  volume (knob 30 %, slider 12 % plays at 30 %). The slider's last position is remembered
  over restarts (a keyboard sends it only when it moves); a pop-up shows both whenever one
  moves, the one in effect bright (not while playing, so it never covers the notes; the
  top bar shows the level). Sustain pedal, pitch wheel, mod wheel (vibrato) and Program Change work;
  any MIDI channel is accepted.
- Keyboard settings scrambled? Power it off, hold octave **+** and **−**, power on, release.

On power-up you hear a short C-E-G-C chime: the audio path works before any keyboard is connected.

## Songs

Nineteen songs are built in (`assets/songs`), listed easiest first: Stomp Steps (an original practice piece: one hand, then both), Seven Nation Army (riff), Du hast (riff), Bella Ciao, Oye Como Va (bass riff), We Wish You a Merry Christmas, In the Hall of the Mountain King, Sweet Dreams (bass riff), Jingle Bells, Happy Birthday, Eine kleine Nachtmusik, Mission: Impossible (bass riff), Für Elise, Korobeiniki (the Tetris theme), The Pink Panther, Megalovania, Katyusha, the Turkish March and The Entertainer. The riffs are left-hand songs. More can be uploaded on the web page as
**ABC** text or **MIDI** files; see [docs/SONG_FORMAT.md](docs/SONG_FORMAT.md), including
a prompt for getting ABC from an LLM.

## Wiring

| Function | GPIO |
|---|---|
| TFT MOSI / MISO / SCLK | 11 / 13 / 12 |
| TFT CS / DC / RST | 10 / 9 / 14 |
| Touch CS / IRQ (XPT2046, T_DO shares MISO) | 8 / 7 |
| Volume pot wiper | 4 |
| I2S BCLK / LRCLK / DIN | 16 / 17 / 18 |
| Keyboard USB D- / D+ | 19 / 20 |

## Build, test and flash

```bash
. ~/esp/esp-idf/export.sh
./build.sh test                 # host unit tests (components/music), ASan/UBSan
./build.sh build                # main board (sdkconfig)
./build.sh build spare          # test bench board (sdkconfig.spare: Wi-Fi, PSRAM)
```

Wi-Fi credentials and the firmware-upload token live in `sdkconfig.secrets`
(git-ignored); the network can also be set on the device (Settings or web page).

**Main board** (COM port unusable with `USB-OTG` bridged): adapter **off**, keyboard
unplugged, laptop in the native "USB" port, hold BOOT + tap RST, then

```bash
./build.sh flash-usb main --with-piano    # app + partition table + piano bank (first time)
./build.sh flash-usb main                 # app only (later)
```

Unplug the laptop before switching the adapter on. With Wi-Fi working, later updates:
`./build.sh ota <ip>` (the board shows its IP top right).

The piano bank (`assets/out/piano.bin`) is rebuilt with
`/usr/bin/python3 tools/piano/convert.py --sfz "assets/src/piano162/Ivy Audio - Piano in 162 sfz/IvyAudio-PianoIn162-Close.sfz" --out assets/out/piano.bin`
(Piano in 162 by Ivy Audio, close mics; it sounded better than Salamander, which `--src` still builds).

## Power

One 5 V wall adapter on the board's 5V pin powers the ESP32 and the amps; the
keyboard plugs into the board's native "USB" port, powered via the bridged
`USB-OTG` jumper. Never plug a computer into that port. See `docs/wiring.md`.

## Status

- [x] USB-MIDI host (Keystation 49 MK3 fix), synth, sampled grand piano, I2S, volume
- [x] Practice engine, ABC/MIDI songs, history, beaming, touch calibration, translations: 118 host unit tests
- [x] LVGL UI (Claude Design redesign) with all four modes and summaries, checked on the spare board (screenshots over Wi-Fi)
- [x] Web page: songs upload/delete, Wi-Fi, remote screen and keys
- [x] Main board: new layout + Piano in 162 bank flashed (2026-10-15)
- [ ] Main board: calibrate touch, play-test the louder piano
- [x] Main board: display VCC on 5V (its own regulator): no more dimming on redraws (see docs/wiring.md)
- [ ] Main board Wi-Fi: its radio start collapses the supply even with a second regulator: most likely the module (Wi-Fi off there; see docs/wiring.md)
- [ ] Phone app: photo of sheet music -> ABC -> upload

## Docs

- [docs/SONG_FORMAT.md](docs/SONG_FORMAT.md): ABC and MIDI songs
- [docs/wiring.md](docs/wiring.md): wiring, power findings, flashing
- [docs/ROADMAP.md](docs/ROADMAP.md): plans
- [docs/wifi_test_plan.md](docs/wifi_test_plan.md): main board Wi-Fi, external or internal (test plan)
- `docs/kb/`: project knowledge base exported from earlier ChatGPT sessions
(hardware decisions and the Keystation 61 repair log). Measurements there are
reliable; the circuit interpretations are not verified.
