# Pytanyano

A standalone keyboard instrument for a kid: plug a USB-MIDI keyboard into the
ESP32-S3, and it plays through its own speakers and shows what is happening on
the screen. No phone or laptop needed.

```
USB-MIDI keyboard ──USB──▶ ESP32-S3 (USB host) ──I2S──▶ 2× MAX98357A ──▶ speakers L/R
                                │
                                ├─SPI──▶ ILI9341 status screen
                                └─ADC──◀ volume potentiometer
```

Works with any class-compliant USB-MIDI keyboard. Current target: M-Audio
Keystation 49 (the Keystation 61 MK3 is under repair, see `docs/kb/`).

## Firmware (`main/`)

| File | Role |
|---|---|
| `usb_midi_host.c` | USB host: finds the Audio/MIDIStreaming interface, streams bulk IN, unpacks USB-MIDI packets |
| `synth.c` | 16-voice synth, 6 instruments (Piano, Organ, Bells, Flute, Chip, Strings), ADSR, sustain pedal, pitch bend, mod-wheel vibrato, limiter |
| `audio_out.c` | Audio task on core 1: MIDI queue → synth → I2S 44.1 kHz stereo; reads the volume pot |
| `lcd.c`, `font5x7.h` | Small ILI9341 driver (landscape, DMA chunks, scaled text) |
| `ui.c` | Status screen and BOOT-button handling |
| `config.h` | Pin map and tuning constants |
| `net_log.c` | Debug only: log over Wi-Fi and Wi-Fi firmware updates (off unless an SSID is set) |

Plain ESP-IDF **v5.5.1** (with a patched copy of its USB host component in `components/usb/`), no Arduino.
The earlier Arduino/TFT_eSPI hardware-test firmware is kept in `legacy/`.

## Controls

- **Keys**: play. The 49 on-screen keys light up in the instrument's colour.
- **BOOT button** on the DevKitC: next instrument.
- **Volume pot** (GPIO4): master volume, bottom of travel = silence.
- Keyboard **volume slider** (CC7), **sustain pedal** (CC64), **pitch wheel**, **mod wheel** (vibrato) all work.
- MIDI **Program Change** selects the instrument too (on the Keystation: Advanced → PROGRAM, then octave +/−).
- Any **MIDI channel** is accepted (the Keystation's channel is easy to change by accident in Advanced mode).
- Advanced → RESET (Reset All Controllers) clears pitch bend, mod wheel and sustain.
- The Keystation's transport and arrow buttons arrive on a second virtual port (USB-MIDI cable 1) and are ignored for now.
- If the keyboard's settings get scrambled: power it off, hold octave **+** and **−**, power on, release (factory reset).
- `<<` / `>>` on screen: keys are being played outside the drawn C2–C6 range (octave buttons).

On power-up you should hear a short C-E-G-C chime. That confirms the audio path before any keyboard is connected.

## Wiring

| Function | GPIO |
|---|---|
| TFT MOSI / MISO / SCLK | 11 / 13 / 12 |
| TFT CS / DC / RST | 10 / 9 / 14 |
| Touch CS (held high, unused for now) | 8 |
| Volume pot wiper | 4 |
| I2S BCLK / LRCLK / DIN | 16 / 17 / 18 |
| Keyboard USB D- / D+ | 19 / 20 |

## Build and flash

```bash
. ~/esp/esp-idf/export.sh
idf.py build
```

Flashing: see `docs/wiring.md` → Flashing (through the native "USB" port in
download mode, adapter off). The console is on UART0, but the "COM" port stops
working with the `USB-OTG` jumper bridged; for logs use the Wi-Fi debug log on
a board with a healthy supply (`docs/wiring.md` → Debugging over Wi-Fi).

`components/usb/` is a patched copy of the ESP-IDF v5.5.1 USB host stack, needed
for the Keystation 49 MK3 to enumerate (see `components/usb/PYTANYANO.md`).

## Power

One 5 V wall adapter on the board's 5V pin powers the ESP32 and the amps; the
keyboard plugs into the board's native "USB" port, powered via the bridged
`USB-OTG` jumper. Never plug a computer into that port. See `docs/wiring.md`.

## Status

- [x] USB-MIDI host, synth, I2S output, screen, volume pot: written and builds cleanly
- [x] Synth tested on the PC: levels, limiter, sustain pedal, voice count, CPU headroom
- [x] Keystation 49 MK3 enumerates and sends notes (spare board, 2026-10-15)
- [ ] Full test on the main board (sound from keys)
- [ ] Touch-screen instrument picker (XPT2046 T_DO wiring was unreliable)
- [ ] Sample-based piano, reverb, record/playback, kid-friendly games

## Docs

`docs/kb/`: project knowledge base exported from earlier ChatGPT sessions
(hardware decisions and the Keystation 61 repair log). Measurements there are
reliable; the circuit interpretations are not verified.
