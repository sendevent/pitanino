# Roadmap

Goal: a home music trainer for a kid. Play freely, follow a score on screen, train
note durations, play a game; get a short summary afterwards. Later, scores come
from photos of paper sheet music via a phone app.

## 0. Done

- USB-MIDI host (patched IDF usb component), synth, I2S out, screen, volume knob.
- Sampled piano (Piano in 162 by Ivy Audio, close mics, 10.3 MB in flash; chosen over Salamander by ear) - pending first flash on the main board.
- Song formats (ABC, MIDI), practice engine, history, LVGL UI with Free play / Follow /
  Train / Game and summaries for every mode, settings, web page (songs, Wi-Fi, remote).
  Notes show as a score (one or two staves, by the song) or a roll: Settings "Notes as"
  (Auto = score in Follow, roll in Train). Hands to practise are a setting too.

## 1. Hardware prerequisites

- **Wi-Fi on the main board**: move the display's VCC from 3V3 to 5V (module has its own
  regulator U2; J1 looks open on the photo - confirm with a beep test). Takes ~95 mA
  off the ESP32's regulator. Then re-test Wi-Fi.
- **Touch**: XPT2046 T_DO was unreliable (X=Y=8191). Fix wiring: T_DO alone on GPIO13
  (drop TFT_MISO; the display does not need to be read), insulate the bare jumper.
- **PSRAM** on the main board (N16R8 has 8 MB): frame buffers, scores, UI.

## 2. Platform

- **UI framework: LVGL** (touch, screens, widgets) instead of the hand-written screen;
  custom drawing only for the staff / piano roll.
- **Layout**: small status items along the edges (volume knob + keyboard slider,
  Wi-Fi state -> tap opens Wi-Fi settings, mode, MIDI channel, instrument, CPU),
  the middle belongs to the current mode.
- **Settings screen** (touch): Wi-Fi network + password (on-screen keyboard),
  instrument, channel filter, brightness, about/credits.
- **Song storage**: LittleFS partition (shrink the piano partition to ~10.5 MB, the
  bank is 10.3 MB) or the display's SD card slot (needs 1 GPIO for SD_CS).
- **Song format on the device**: compact note list (pitch, start, duration, hand/staff,
  bar lines, tempo, time signature). Converted on the laptop/phone from MusicXML or MIDI.
- **Upload over Wi-Fi**: small HTTP API + a web page served by the ESP32, so songs can
  be uploaded from any browser long before the Android app exists. Same channel as OTA.

## 3. Modes

1. **Free play** - just the instrument (today's behaviour), paper score on the stand.
2. **Follow** - the score is shown and scrolls automatically at the song tempo
   (or waits for the right note - "wait mode" is friendlier for beginners).
3. **Train** - notes shown; each note fills with colour while its key is held, showing
   too short / right / too long; wrong keys highlighted.
4. **Game** - notes travel toward a hit line (Chrome-dino / Flappy-bird style with a
   character); pressing the right key for the right duration keeps it going.
5. **Summary** after each run: accuracy (right/wrong/missed notes), timing deviation
   (early/late, ms), duration accuracy, tempo achieved vs target, best streak; history
   per song to see progress.

## 4. Phone app (after Wi-Fi works)

Photo of sheet music -> optical music recognition (OMR) -> MusicXML -> device format ->
upload over Wi-Fi -> pick a mode. OMR is the hard part: on-device options are limited;
practical routes are Audiveris or oemer running on the laptop/server, or a cloud OMR
service. Needs a feasibility spike with real pages of her sheet music.

## Open questions

- Her level: single melody line, or both hands / chords? (drives notation rendering)
- Show real staff notation, a piano roll (falling bars), or both (switchable)?
- Bluetooth: the S3 has BLE only (no Classic); BLE-MIDI possible later.
