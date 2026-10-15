// See diag.h
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#include "diag.h"
#include "midi_log.h"

#if DIAG_WIFI

#define PROBE_CH ADC_CHANNEL_4           // GPIO 5

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static volatile int s_now_mv, s_min_mv = 9999;

adc_oneshot_unit_handle_t diag_adc1(void)
{
    return s_adc;
}

static int read_mv(void)
{
    int raw, mv;
    if (adc_oneshot_read(s_adc, PROBE_CH, &raw) != ESP_OK) return -1;
    if (s_cali && adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) return mv;
    return raw * 3100 / 4095;
}

// About 1000 readings a second: the lowest is kept for the next step's line
// For the first 15 s (Wi-Fi's start and first tries) a line every 250 ms, so the
// readings just before a reset are kept too
static void probe_task(void *arg)
{
    for (uint32_t n = 1;; n++) {
        int mv = read_mv();
        if (mv >= 0) {
            s_now_mv = mv;
            if (mv < s_min_mv) s_min_mv = mv;
        }
        if (n % 250 == 0 && n <= 15000) diag_step("running");
        vTaskDelay(1);
    }
}

void diag_start(void)
{
    adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    if (adc_oneshot_new_unit(&unit, &s_adc) != ESP_OK) return;
    adc_oneshot_chan_cfg_t ch = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    adc_oneshot_config_channel(s_adc, PROBE_CH, &ch);
    adc_cali_curve_fitting_config_t cc = {.unit_id = ADC_UNIT_1, .chan = PROBE_CH, .atten = ADC_ATTEN_DB_12,
                                          .bitwidth = ADC_BITWIDTH_12};
    if (adc_cali_create_scheme_curve_fitting(&cc, &s_cali) != ESP_OK) s_cali = NULL;
    xTaskCreatePinnedToCore(probe_task, "probe", 3072, NULL, configMAX_PRIORITIES - 2, NULL, 0);
    vTaskDelay(pdMS_TO_TICKS(20));
    diag_step("probe started");
}

void diag_step(const char *what)
{
    char t[96];
    int now = s_now_mv, low = s_min_mv;
    if (!s_adc || now < 200) snprintf(t, sizeof(t), "%s (no probe)", what);
    else snprintf(t, sizeof(t), "%s: 3V3 %d mV, lowest since last %d mV", what, now, low);
    s_min_mv = 9999;
    midi_log_sync(t);
}

#endif
