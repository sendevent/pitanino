// Pin map and global tuning for the Pytanyano standalone instrument.
// Pins match the wiring verified by the legacy hardware-test firmware (legacy/main/main.cpp).
#pragma once

// ILI9341 display (SPI2)
#define PIN_TFT_MOSI      11
#define PIN_TFT_MISO      13
#define PIN_TFT_SCLK      12
#define PIN_TFT_CS        10
#define PIN_TFT_DC        9
#define PIN_TFT_RST       14
#define TFT_SPI_HZ        (40 * 1000 * 1000)

// XPT2046 touch (shared SPI bus, own CS; main/touch.c, calibrated in Settings > Touch)
#define PIN_TOUCH_CS      8
#define PIN_TOUCH_IRQ     7

// Volume potentiometer wiper (ADC1_CH3)
#define PIN_VOLUME_POT    4

// I2S to the two MAX98357A amps (SD unconnected: both play (L+R)/2; GAIN open = 9 dB,
// GAIN to GND = 12 dB on the v2 perfboard, hardware/kicad)
#define PIN_I2S_BCLK      16
#define PIN_I2S_LRCLK     17
#define PIN_I2S_DOUT      18

// The BOOT and RST buttons are for the board only (flashing, reset): the firmware
// doesn't use them. Navigation is the keyboard's buttons and the touch screen.

// Native USB OTG (D-/D+ = GPIO19/20) is used as USB host for the keyboard.

// Local time for the practice history (set from the network with SNTP): Central Europe
#define APP_TZ            "CET-1CEST,M3.5.0,M10.5.0/3"

// Audio
#define SAMPLE_RATE       44100
#define AUDIO_BLOCK       128     // frames per render block (~2.9 ms)
#define MAX_VOICES        24

// Keystation 49 range at default octave: C2 (36) .. C6 (84)
#define KBD_LOW_NOTE      36
#define KBD_HIGH_NOTE     84
