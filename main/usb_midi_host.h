// USB host driver for class-compliant USB-MIDI keyboards (e.g. M-Audio Keystation).
#pragma once

#include "esp_err.h"

// Installs the USB host library and starts the host + client tasks.
// Incoming MIDI is forwarded to g_midi_queue; connection status goes to g_state.
esp_err_t usb_midi_host_start(void);
