// A diagnostic (DIAG_WIFI builds only, with MIDI_LOG): Wi-Fi's start step by step into
// the log, each line in flash before the next step, with the 3.3 V supply as the ADC
// sees it on GPIO 4 (the volume knob turned fully up is the 3V3 rail); what it saw last
// before a brownout reset is logged by the next boot
#pragma once

#ifndef DIAG_WIFI
#define DIAG_WIFI 0
#endif

// An experiment for a board whose 3.3 V supply dips at Wi-Fi's start: no brownout
// reset at all (the detector off in sdkconfig, and the bootloader's analog one off
// here), so a short dip is ridden out instead of resetting the chip
#ifndef DIAG_NO_BOD
#define DIAG_NO_BOD 0
#endif

// An experiment: the spare board's radio calibration put into this board's NVS before
// Wi-Fi starts (with CONFIG_ESP_PHY_CALIBRATION_MODE "none": no calibration, its peak
// avoided). Needs main/diag_cal_data.inc (generated, not committed)
#ifndef DIAG_CAL
#define DIAG_CAL 0
#endif
#if DIAG_CAL
void diag_put_cal(void);
#endif

// The radio tested step by step with ESP-IDF's RF certification API (as Espressif's RF
// test tool does), no Wi-Fi stack: power domain, RF test mode (power-up and
// calibration), receive, BLE packets and Wi-Fi packets at rising power. Each step is in
// the log before it runs: the last line before a reset names the step. Needs
// CONFIG_ESP_PHY_ENABLE_CERT_TEST; Wi-Fi itself is not started
#ifndef DIAG_RF
#define DIAG_RF 0
#endif
#if DIAG_RF
void diag_rf_test(void);
#endif

#if DIAG_WIFI
#include "esp_adc/adc_oneshot.h"
void diag_start(void);                   // the supply probe (before Wi-Fi starts)
void diag_step(const char *what);        // a step: the supply now and its lowest since the last
adc_oneshot_unit_handle_t diag_adc1(void);   // the ADC unit, shared with the volume knob
#endif
