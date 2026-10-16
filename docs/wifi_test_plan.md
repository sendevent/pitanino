# Main board Wi-Fi: external or internal? (test plan, no soldering)

The main board's ESP32 resets whenever its radio powers up (`esp_wifi_start`,
`esp_phy_rftest_init`); the spare board (same model) runs the same build and joins
the network in 1.8 s. See docs/wiring.md for every measurement so far.

## What is settled

| Candidate | Status | Evidence |
|---|---|---|
| Firmware, settings, credentials | out | the same build connects on the spare |
| Module type, flash/PSRAM, VDD_SPI, strapping | out | eFuse dump and pin scan equal to the spare's |
| Pin plan | out | no strapping, flash, PSRAM or ADC2 pins used; knob on ADC1 |
| Static short or leak (solder, flux) | out | 3V3-GND and 5V-GND in kOhm, 3V3 a steady 3.28 V |
| Display, amps, keyboard load | out | fails on laptop power with all of them unpowered |
| EN/RST picking up RF | out | nothing is wired to RST (photo) |
| Regulator too weak | unlikely | fails with the spare's regulator in parallel |
| Antenna selection (R6 next to the u.FL) | out | macro photos 2026-10-16: the 0 Ohm sits in the same position on both modules (the spare works without a u.FL antenna, so that is the PCB antenna) |
| Antenna surroundings (perfboard copper, nearby wiring) | out | test A 2026-10-16: the spare laid over the main board's pads next to its antenna (main unpowered, all installed) connected in 2 s, no reset; control run on the laptop the same |
| Amps / speakers drawing or leaking | out | on laptop power the amps are unpowered (5V pin ~0.3 V), and the reset comes before the audio output starts (its pins float); the speakers only hang on the amps' outputs |

## What is open (all results so far fit both)

1. **External: the antenna's surroundings.** The main board's PCB antenna sits a few
   mm above the perfboard's copper pads; the 3V3 pins, their joints and the volume
   knob's bare 3V3 wire are ~1 cm from it. A detuned antenna reflects RF into the
   module and its surroundings; RF picked up by the 3V3 wiring goes straight into the
   supply. This explains why a second regulator and skipping the calibration didn't
   help (the energy comes with the radio, not from too little current).
2. **Internal: the main module's radio section** draws far more than a healthy one
   at power-up.

## The antenna selection (checked)

The modules have both a PCB antenna and a u.FL connector; a 0 Ohm resistor (R6, left
of the connector) selects which one the radio uses. The macro photos show it in the
same position on both modules. The photos also confirm the main board's antenna end
overhangs the dev board and lies directly over the perfboard's top row of copper
pads and plated holes (candidate 1 below; test A checks exactly that).

## Tests (each ~5 minutes; the spare carries a known-good module)

Firmware for the spare: the DIAG_WIFI + MIDI_LOG build (main sdkconfig, 10 dBm, no
display: GUI_NO_DISPLAY), which logs every Wi-Fi step to flash. Read the log with
`tools/read_midilog.py` (the spare on the laptop, download mode).

**A. The spare in the main board's antenna surroundings, on its own power.**
The spare on the laptop's USB (its own regulator), laid on the main board's
perfboard so that its antenna is over the same copper pads, at the same height
(~2-3 mm, a piece of paper under it), the main board unpowered. Tap RST on the spare,
wait 30 s, then download mode and read the log.
- resets at "wifi: start": **the antenna surroundings are the cause (external)**
- "wifi up": the surroundings alone are fine -> test B

**B. The spare on the main board's supply, away from it.**
Jumpers spare GND -> main GND, spare 3V3 -> main 3V3; the spare's USB unplugged and
laid ~30 cm away on wood. Main board on its adapter, in download mode (its radio
off). Tap RST on the spare, wait 30 s; then the spare on the laptop, download mode,
read the log.
- resets at "wifi: start": **the main board's supply path is the cause (external)**
- "wifi up": the supply is fine -> test C

**C. Both: the spare on the main board's supply, antenna over the main board's
antenna** (as B, but the spare laid on top, antenna over antenna, on paper).
- resets: **the 3V3 wiring next to the antenna picks up the RF (external)**: move the
  knob's 3V3 wire away from the antenna (re-route, no soldering needed to test:
  lift it and hold it away with tape), shorten/sleeve the bare strand
- "wifi up": **the main module itself is faulty (internal)**: every external factor
  (copper under the antenna, wiring, supply, joints) has been given to a good module,
  and it works

**D (only if the speakers or other metal lie within ~10 cm of the main board's
antenna end):** move them ~30 cm away and power the main board up with Wi-Fi on
(Settings > Use Wi-Fi, or the dialog's Turn on). Old TV speakers have big magnets and
metal frames: near the antenna they detune it like copper does.

If A, B and C all pass, the answer is internal with no external factor left untested:
the good module saw the same surroundings, the same supply and the same wiring.
