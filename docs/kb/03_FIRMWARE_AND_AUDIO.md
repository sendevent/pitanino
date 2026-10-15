# Firmware and audio requirements

## Functional targets
- Receive USB-MIDI from M-Audio Keystation 61 MK3 as a USB host.
- Polyphony >= 10 simultaneous notes.
- Proper note-on, note-off, sustain/release and ADSR behavior.
- Output PCM audio over I2S to two mono amplifier modules arranged for stereo (subject to module pinout verification).
- User interface on ILI9341 with XPT2046 touch; volume control from an analog potentiometer.

## Architectural considerations (not confirmed implementation)
- ESP-IDF USB host or suitable supported USB-MIDI host stack on ESP32-S3.
- MIDI parsing separate from synthesis/audio output so audio deadlines are predictable.
- Voice allocation/stealing for >=10 notes, with correct sustain-pedal handling if desired.
- Stable I2S sample rate and bounded latency; avoid display updates blocking audio.
- ADC smoothing for potentiometer and a logarithmic/perceptual volume mapping.
- Verify actual ESP-IDF version, build configuration, and repo structure before writing code.

## Discussion history
Prior exchanges covered ESP-IDF versions and display performance, but exact version numbers, benchmarks and final code decisions were not recoverable here. These are deliberately **not fabricated**.
