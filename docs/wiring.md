# Wiring (v1: wall power → ESP32 → Keystation 49 MK3 → speakers)

One 5 V wall adapter powers everything. The keyboard plugs straight into the
board's native "USB" USB-C port with an ordinary cable; the board passes the
adapter's 5 V through to it. No spliced cables, no hub, no second supply.

```
 Alien CS-0520 5V/2A ──[switch]──── board "5V" pin ──▶|── board 5V rail ──[USB-OTG bridged]── "USB" port VBUS ── keyboard
                                          │       (IN-OUT diode,                               (USB-B ↔ USB-C cable,
                                          │        jumper open)                                 or USB-A cable + USB-C OTG adapter)
                                          ├── MAX98357 L VIN   (wired at the 5V pin)
                                          └── MAX98357 R VIN

 GND: adapter, ESP32, both amps: one common ground
```

## Board jumpers (clone ESP32-S3 DevKitC, Sixspan S3-N16R8 / YD-ESP32-S3 style)

- `IN-OUT`: leave **open**. The diode it bypasses lets the adapter feed the
  board through the 5V pin but nothing flows back out. Measured: with USB power
  only, the 5V pin sits at 0.3 V, so the amps are dead without the adapter.
  The diode also drops the keyboard's supply by ~0.3 V (5.36 → ~5.0 V).
- `USB-OTG`: **bridge** (solder). Connects the board's 5V rail straight to the
  "USB" port's VBUS so the keyboard is powered. Before soldering, with the
  adapter on, the pad pair should read ~5.0 V on one side and ~0 V on the other.

The `USB-OTG` pads are on the underside and unreachable once the board is
soldered down, but they only short a diode that sits on the top side. The three
SMD diodes next to the "USB" port (stacked above the `IN-OUT` label), as mapped by
continuity on a spare board:

| Diode | Left end | Right end | Role |
|---|---|---|---|
| top | rail | "COM" port VBUS | keeps the adapter out of the laptop: never short |
| middle | rail | "USB" port VBUS | = `USB-OTG`: **short this one** |
| bottom | rail | 5V pin | = `IN-OUT`: keep open |

All three left ends are the common 5V rail. Done on the installed board
(2026-10-15): middle diode shorted, "USB" port VBUS measures 4.93 V.

After bridging `USB-OTG`, the "USB" port is host-only: **never plug a computer
into it.** Flash and debug through the "COM"/UART port only.

## Signal pins

| Function | GPIO |
|---|---|
| TFT MOSI / MISO / SCLK | 11 / 13 / 12 |
| TFT CS / DC / RST | 10 / 9 / 14 |
| Touch CS / IRQ (XPT2046 on the same SPI bus) | 8 / 7 |
| Volume pot wiper | 4 |
| I2S BCLK / LRCLK / DIN (both amps) | 16 / 17 / 18 |
| Keyboard USB D- / D+ | 19 / 20 (native "USB" port, on-board) |

MAX98357A header, left to right: LRC, BCLK, DIN, GAIN, SD, GND, VIN.
GAIN and SD unconnected: 9 dB, L+R mix on both amps (v1). The v2 perfboard ties
GAIN to GND: 12 dB.

### v2: one perfboard (spare board, 2026-10-16)

`hardware/kicad/` is the rebuild on the spare ESP32: schematic, a 7 x 9 cm
perfboard layout whose tracks are the Cat6 wires, a printable picture
(`pytanyano-wiring.pdf`, 2x size) and a wire-by-wire list with cut lengths
(`wiring.md`). Same GPIOs as above (no firmware change). What is new:

- Both amps and two capacitors (1000 µF at the amps, 220 µF at the ESP32's 5V
  pin) sit on the board; every ESP32 pin has one wire, which splits at a part pin
  or a splice hole (BCLK/LRCLK/DIN go ESP32 → amp L → amp R).
- The display and knob cables land in column K, each hole level with its ESP32
  pin. Display cable: 11 wires; SDI+T_DIN, SCK+T_CLK and SDO+T_DO are joined at
  the display end.
- The knob has its own GND pin (the one by TX), away from the amps' ground.
- The module's antenna end overhangs the board's top margin: no copper or wire
  under it.

Regenerate after changing `tools/kicad/gen.py` (the parts, pins and placement):
`/usr/bin/python3 tools/kicad/gen.py` (needs KiCad's Python module).

### v2 wire harness (the build as wired)

`hardware/harness/` is the build as it is actually wired: the parts lie flat (the
ESP32's USB-C ports at the back edge, for the box later), every ESP32 joint is on its
top face, and the wires are Cat6 cores twisted into three bundles (display, amps,
knob). `harness.html` is a 3D view with a tickable wire list (open it in a browser;
it loads three.js from unpkg), and `checklist.html` prints the list with boxes to tick.
`flags.pdf` (from `flags.html`) is the sheet of tape flags: one 6 mm strip per wire end
with the text twice around a fold line, so it reads on both faces once folded around the
wire and taped over. 25 wires, 40 pieces. Change `tools/harness/gen.py` and run
`python3 tools/harness/gen.py` to update both. The order of work (measuring, board
prep, moving the wires one at a time in tested stages): `hardware/harness/guide.html`.

### Amps: what the open pins mean, and options

- **SD open:** the breakout's pull-up (1 MΩ to VIN) against the chip's internal
  100 kΩ pull-down sits at ~0.45 V, which selects "(L+R)/2": both speakers play
  the same mono mix. Nothing to fix for a mono box. For true stereo, tie one amp's
  SD straight to VIN (left) and give the other ~0.8-1.4 V (right; e.g. 330 kΩ
  from SD to GND) - not worth it here, the synth pans only slightly.
- **GAIN open:** 9 dB. Options: GAIN to GND = 12 dB (+3 dB), GAIN through 100 kΩ
  to GND = 15 dB (+6 dB, the maximum); GAIN to VIN = 6 dB. More gain makes loud
  chords run into the 5 V supply (clipping), so try the firmware level first.
- **Loudness was mostly firmware (2026-10-15):** a single piano note at full
  volume peaked at only -12..-18 dBFS (the bank is normalised to its loudest
  sample). `SAMPLE_GAIN` in `main/synth.c` now brings it to about -3 dBFS, like
  the FM sounds; the limiter keeps chords from distorting.
- **Speakers:** at 5 V a MAX98357A gives ~3 W into 4 Ω but ~1.8 W into 8 Ω.
- **Supply:** a 470-1000 µF capacitor across VIN/GND at the amps helps on bass
  notes and loud chords (see below).

## Power measurements (2026-10-15)

Adapter 5.6 V unloaded, 5.36 V at the 5V pin with the ESP32 and amps running.
With the 5V pin powered by the adapter, the old test firmware beeps on both speakers.

## First power-up checklist

1. Adapter on, keyboard unplugged: startup chime, "Plug in keyboard" on screen.
2. Keyboard plugged into the "USB" port, keyboard's POWER switch on: the screen
   shows its name; pressing keys plays sound.

If the ESP32 resets at high volume (brownout in the log), add a 470–1000 µF
capacitor across 5V/GND near the amps (stripe = negative to GND) or lower
`MAX_MASTER_GAIN` in `main/audio_out.c`.

## Flashing

With `USB-OTG` bridged, the laptop no longer sees the board on "COM" (no 5 V
arrives from a USB-C laptop port; observed on both boards, cause unknown).
Flash through the "USB" port instead, **with the adapter OFF and the keyboard
unplugged** (that port is hard-wired to the adapter's 5 V):

1. Laptop into "USB", hold BOOT, tap RST, release BOOT (download mode).
2. `cd build && python -m esptool --chip esp32s3 -p /dev/ttyACM0 -b 460800 --before no_reset --after no_reset write_flash "@flash_args"`
3. Unplug the laptop *before* switching the adapter on.

A dumb USB-A charger on "COM" still powers the board (no USB-C negotiation).

## Main board 3.3 V supply is weak: the display runs from 5 V

Wi-Fi start-up browned out the main board even on laptop power, and with a
1000 uF capacitor on 3V3 (measured dips to 3.03 V on the meter). The display on
3V3 also dimmed for a moment whenever the screen was redrawn (a key in Follow, the
volume pop-up): the clone's 3.3 V regulator ran at its limit.

Fix (2026-10-16): the display module's **VCC** is wired to the 5 V rail (the 5V
pin, with the amps). The module (red "2.8" TFT 240xRGBx320 V1.1", ILI9341 +
XPT2046) has its own 3.3 V regulator (U2) with **J1 open** (as delivered: J1 shorted
would bypass it, never use 5 V then). Its **LED** pin stays on 3V3 (it only
switches the backlight transistor Q1); the data and touch pins are 3.3 V logic as
before. No more dimming.

Wi-Fi still browns the main board out (2026-10-16, boot log of a diagnostic build):
Wi-Fi start resets the ESP32 at once (reset reason 9, brownout) even on laptop power
alone, with the display unused and the amps unpowered, at 10 dBm transmit power. A step-by-step log (DIAG_WIFI build) places it in
`esp_wifi_start`, the radio's calibration, with nothing else running yet. The same
build on the spare board (same ESP32-S3 rev 0.2, 8 MB PSRAM, laptop power) gets past
it and joins the network in 1.8 s. So it is the main board's hardware: its 3.3 V
regulator or the 3V3/GND wiring (a 3V3 -> GPIO 5 jumper lets the DIAG_WIFI build log
the supply voltage at each step). The firmware skips Wi-Fi after such a reset (the
Wi-Fi dialog says so and can try again).

Measured (DIAG_WIFI, the volume knob turned up = the 3V3 rail on GPIO 4, ~1000
readings a second, the last ones kept over the reset): 3V3 stays at the ADC's top
(>= 3.15 V) up to the radio calibration, then collapses within a millisecond, mostly
below the power-on-reset level (reset reason 1, a boot loop) and once caught by the
brownout detector (reason 9). Not a slow sag: a sudden collapse, like a regulator
dropping out or in current limit, or a contact opening under load. A pin scan in
download mode (pull-up / pull-down on every free pin) found no shorts: only the
knob (GPIO 4) and the display / touch lines (7..14, low while the display is unpowered)
differ from the spare board.

Software-only attempts (2026-10-16), none helped:
- no brownout reset at all (detector off, the bootloader's analog one too,
  DIAG_NO_BOD): every boot then ends in a power-on reset at the same step (a boot
  loop): the supply collapses, it doesn't just dip;
- no calibration: the spare's calibration copied into this board's NVS (its MAC
  swapped in, DIAG_CAL) with CONFIG_ESP_PHY_CALIBRATION_MODE "none": still a reset
  in `esp_wifi_start`. So it is the radio powering up at all, not the calibration;
- transmit power was already at its 10 dBm minimum.
At rest everything measures right (5Vin 5.12 V, the 1117's input 4.76 V, output and
both 3V3 pins 3.28 V, no leak: 3V3-GND and 5V-GND in the kOhm). Left: the regulator
stage's response to a fast load step (the 1117, or one of its two small capacitors).

Then the spare board's regulator was wired in parallel (spare 3V3 and GND to the main
board's, the spare idle in download mode): still the same reset. Two 1117s easily
cover a healthy radio start (a few hundred mA), so the main board's ESP32 module
itself most likely draws far more than normal when its radio powers up (a damaged
radio power section). Everything else on it works. The main board runs with Wi-Fi
off (Settings > Use Wi-Fi); the spare board, same model, starts Wi-Fi fine.

Radio self-test (DIAG_RF, ESP-IDF's RF certification API as in Espressif's RF test
tool, no Wi-Fi stack; 27 boots): the radio's power domain switches on fine
(`esp_wifi_power_domain_on`), then every boot resets in `esp_phy_rftest_init` (the
radio's power-up and calibration), the supply sagging ~5 % in its last ~70 ms before
it collapses. BLE and Wi-Fi transmit were never reached: Bluetooth can't stand in for
Wi-Fi on this board either. Verdict: the module's radio draws far more at power-up
than a healthy ESP32-S3 (a damaged radio power section). Firmware: Wi-Fi switches
itself off after two starts in a row that reset the board.
On laptop power only (flashing) the display stays dark: the 5V pin isn't fed from
USB (see IN-OUT above); the board itself runs and flashes as before.

## Debugging over Wi-Fi (spare board)

Put `CONFIG_PYT_WIFI_SSID` / `CONFIG_PYT_WIFI_PASSWORD` in `sdkconfig.secrets` (git-ignored; 2.4 GHz
network, same network as the laptop). Then:
- log: `python3 tools/netlog.py <board-ip>`
- install a new build: `curl --data-binary @build/pytanyano.bin http://<board-ip>:8080/ota`

The old spliced USB cable / socket on the adapter wiring is not used.
