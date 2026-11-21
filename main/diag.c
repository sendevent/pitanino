// See diag.h
#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_attr.h"

#include "esp_err.h"
#include "diag.h"
#include "midi_log.h"

#if DIAG_CAL
#include "nvs.h"
#include "esp_mac.h"

static const uint8_t s_cal[] = {
#include "diag_cal_data.inc"
};

void diag_put_cal(void)
{
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    nvs_handle_t h;
    if (nvs_open("phy", NVS_READWRITE, &h) != ESP_OK) return;
    static uint8_t cal[sizeof(s_cal)];
    memcpy(cal, s_cal, sizeof(cal));
    memcpy(cal + 4, mac, 6);              // (the data carries the MAC too)
    nvs_set_u32(h, "cal_version", (uint32_t)cal[0] | (uint32_t)cal[1] << 8 | (uint32_t)cal[2] << 16 |
                                      (uint32_t)cal[3] << 24);
    nvs_set_blob(h, "cal_mac", mac, 6);
    nvs_set_blob(h, "cal_data", cal, sizeof(cal));
    esp_err_t err = nvs_commit(h);
    nvs_close(h);
#if MIDI_LOG
    char t[64];
    snprintf(t, sizeof(t), "calibration from the spare put in NVS: %s", esp_err_to_name(err));
    midi_log_sync(t);
#endif
}
#endif

#if DIAG_RF
#include "esp_phy_cert_test.h"

typedef struct {
    bool ble;
    uint32_t level;                       // BLE: power level; Wi-Fi: backoff in 0.25 dB
} rf_tx_t;

// The TX commands block until their packets are out: in a task of their own
static void rf_tx_task(void *arg)
{
    const rf_tx_t *t = arg;
    esp_phy_test_start_stop(3);
    if (t->ble) esp_phy_ble_tx(t->level, 0, 37, PHY_BLE_TYPE_prbs9, 0x71764129, PHY_BLE_RATE_1M, 20);
    else esp_phy_wifi_tx(1, PHY_RATE_1M, (int8_t)t->level, 100, 2000, 20);
    vTaskDelete(NULL);
}

static void rf_tx(bool ble, uint32_t level, const char *what)
{
    static rf_tx_t t;
    t.ble = ble;
    t.level = level;
    diag_step(what);
    xTaskCreatePinnedToCore(rf_tx_task, "rftx", 4096, &t, 5, NULL, 0);
    vTaskDelay(pdMS_TO_TICKS(600));       // 20 packets, 2 ms apart
    esp_phy_test_start_stop(0);
    vTaskDelay(pdMS_TO_TICKS(100));
}

void diag_rf_test(void)
{
    diag_step("rf 1: radio power domain on");
    esp_wifi_power_domain_on();
    diag_step("rf 2: RF test mode (radio power-up, calibration)");
    esp_phy_rftest_config(1);
    esp_phy_rftest_init();
    diag_step("rf 3: receive only, channel 1");
    esp_phy_test_start_stop(3);
    esp_phy_wifi_rx(1, PHY_RATE_1M);
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_phy_test_start_stop(0);
    vTaskDelay(pdMS_TO_TICKS(100));
    rf_tx(true, 0, "rf 4: BLE 20 packets, level 0 (about -24 dBm)");
    rf_tx(true, 4, "rf 5: BLE 20 packets, level 4 (about -12 dBm)");
    rf_tx(true, 8, "rf 6: BLE 20 packets, level 8 (about 0 dBm)");
    rf_tx(false, 80, "rf 7: Wi-Fi 20 packets, 20 dB below max");
    rf_tx(false, 40, "rf 8: Wi-Fi 20 packets, 10 dB below max");
    rf_tx(false, 0, "rf 9: Wi-Fi 20 packets, max power");
    diag_step("rf: all steps done");
}
#endif

#if DIAG_WIFI

// The probe: GPIO 4 was the volume knob's wiper, the 3V3 rail itself with the knob fully up; since
// 2026-11-04 the knob is a variable resistor on a pull-up (no 3V3): use GPIO 5 (ADC_CHANNEL_4) with a 3V3 jumper
#define PROBE_CH ADC_CHANNEL_4           // GPIO 5 (jumpered to 3V3)

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static volatile int s_now_mv, s_min_mv = 9999;
// Kept over a brownout reset (not over power-off): the last step and the lowest reading
// before it, logged by the next boot
#define RTC_MAGIC 0x5056d1a6
static RTC_NOINIT_ATTR uint32_t s_rtc_magic;
static RTC_NOINIT_ATTR int s_rtc_low, s_rtc_last, s_rtc_samples;
static RTC_NOINIT_ATTR char s_rtc_step[40];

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
            s_rtc_last = mv;
            if (mv < s_rtc_low) s_rtc_low = mv;
            s_rtc_samples++;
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
    if (s_rtc_magic == RTC_MAGIC) {
        // What the probe saw last before this reset
        char t[120];
        s_rtc_step[sizeof(s_rtc_step) - 1] = '\0';
        snprintf(t, sizeof(t), "before this reset: step \"%s\", 3V3 last %d mV, lowest %d mV (%d readings)",
                 s_rtc_step, s_rtc_last, s_rtc_low, s_rtc_samples);
        midi_log_sync(t);
    }
    s_rtc_magic = RTC_MAGIC;
    s_rtc_low = 9999;
    s_rtc_last = -1;
    s_rtc_samples = 0;
    strlcpy(s_rtc_step, "boot", sizeof(s_rtc_step));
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
    strlcpy(s_rtc_step, what, sizeof(s_rtc_step));
    s_rtc_low = 9999;
}

#endif
