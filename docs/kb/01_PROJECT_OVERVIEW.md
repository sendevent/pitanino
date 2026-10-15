# Project overview

## Goal
Build a DIY keyboard/synthesizer system for Tanya, using an M-Audio Keystation 61 MK3 USB-MIDI controller and an ESP32-S3-based audio/control platform. The original project folder was described as `Pitanyano`, separate from an older `Louder` project.

## Hardware identified in prior discussion
- ESP32-S3 DevKitC-1 **N16R8** (specific variant discussed).
- ILI9341 SPI TFT with XPT2046 resistive touchscreen.
- Two MAX98357 / MAX98357A I2S mono DAC/amplifier modules for stereo channels.
- Three-terminal analog potentiometer for volume.
- M-Audio Keystation 61 MK3 USB-MIDI keyboard.
- Reuse of old TV speakers was considered.
- An older ESP32-WROVER-N16R8 board from the `Louder` project was considered unsuitable for direct native USB host: classic ESP32 lacks the ESP32-S3 native USB OTG capability.

## Requirements explicitly discussed
- USB-host connection to the Keystation; ESP32 should operate as USB host.
- At least **10 simultaneous notes**.
- Notes should sustain and release properly, including **ADSR** (attack, decay, sustain, release) envelope behavior.
- Use existing TFT/rotary-related components, libraries and connections where possible; confirm actual repo implementation before modifying.
- Sound through external speakers and I2S amplification.

## Unresolved design choices
- Exact synthesis method (sample playback, wavetable, oscillator, etc.).
- MIDI library/USB host stack, and current ESP-IDF version.
- Final speaker impedance/power, power budget, amplifier gain and noise performance.
- Whether the current hardware matches all historical proposed pins.
- Whether the Keystation is now fully operational, beyond lighting up.
