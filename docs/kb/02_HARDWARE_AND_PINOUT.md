# Hardware and proposed wiring

**Status: historical proposals, NOT an as-built verified pinout.** Inspect the actual wiring and firmware before using.

| Function | ESP32-S3 GPIO | Status |
|---|---:|---|
| ILI9341 TFT MOSI | 11 | Proposed |
| ILI9341 TFT SCLK | 12 | Proposed |
| ILI9341 TFT MISO | 13 | Proposed |
| TFT CS | 10 | Proposed |
| TFT DC | 9 | Proposed |
| TFT RESET | 14 | Proposed |
| XPT2046 TOUCH_CS | 8 | Proposed |
| Analog potentiometer wiper | 4 | Proposed |
| I2S BCLK | 16 | Proposed |
| I2S LRCLK/WS | 17 | Proposed |
| I2S DIN | 18 | Proposed |
| Native USB D- / D+ | 19 / 20 | Reserved for USB OTG; verify board wiring |

Two MAX98357 amplifier modules were proposed to share BCLK, LRCLK and DIN, with different left/right selection configurations. An earlier assistant suggested `LRC -> GND` for left and `LRC -> 3V3` for right, `GAIN -> GND`, `SD -> 5V`, `VIN -> 5V`. **These channel-strapping and SD suggestions must be verified against the exact breakout board datasheet and silkscreen**; pin functions and accepted voltage levels can differ. Never assume a pin named `LRC` on an amplifier is a channel-select pin: it may be the I2S word-select clock.

Power plan discussed: common regulated 5 V supply (roughly 2–3 A was proposed), common ground, USB VBUS to Keystation via a protected power switch or powered USB hub. Do not assume the proposed amperage is sufficient without measured peak draw. A nominal 5 V supply previously measured ~5.6 V unloaded; **do not connect it to USB/ESP32 hardware until its regulated loaded voltage and overshoot are verified**.

## Outstanding verification
- Exact ESP32-S3 board model and USB connector path.
- Which amplifier breakout pins are actually present and their channel selection method.
- Whether display and touch share the same SPI bus and require separate CS.
- Physical potentiometer orientation and ADC calibration.
- USB host 5 V source, current limiting and backfeed protection.
