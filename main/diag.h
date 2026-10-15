// A diagnostic (DIAG_WIFI builds only, with MIDI_LOG): Wi-Fi's start step by step into
// the log, each line in flash before the next step, with the 3.3 V supply as the ADC
// sees it on GPIO 4 (the volume knob turned fully up is the 3V3 rail); what it saw last
// before a brownout reset is logged by the next boot
#pragma once

#ifndef DIAG_WIFI
#define DIAG_WIFI 0
#endif

#if DIAG_WIFI
#include "esp_adc/adc_oneshot.h"
void diag_start(void);                   // the supply probe (before Wi-Fi starts)
void diag_step(const char *what);        // a step: the supply now and its lowest since the last
adc_oneshot_unit_handle_t diag_adc1(void);   // the ADC unit, shared with the volume knob
#endif
