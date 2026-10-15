// I2S output to the MAX98357A amps, volume potentiometer, and the audio render task.
#pragma once

#include "esp_err.h"

// Sets up I2S + ADC and starts the audio task pinned to core 1.
esp_err_t audio_out_start(void);
