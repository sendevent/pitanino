// Audio task: drains MIDI events, renders the synth, pushes blocks to I2S.
// I2S writes block until DMA has room, which paces the task at SAMPLE_RATE.

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include <stdlib.h>
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"
#include "nvs.h"
#include "uiutil.h"
#include "diag.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_check.h"

#include "config.h"
#include "audio_out.h"
#include "synth.h"
#include "midi.h"
#include "app_state.h"

static const char *TAG = "AUDIO";

#define POT_ADC_CHANNEL   ADC_CHANNEL_3     // GPIO4 on ADC1
#define POT_GPIO          GPIO_NUM_4
#define POT_READ_EVERY    8                 // blocks between pot reads (~23 ms)
#define POT_DEADZONE      0.02f
#define POT_SAMPLES       15                // readings per pot read, median taken (odd)
// The knob is a variable resistor since 2026-11-04 (one end of the track broke off): the pin's
// internal pull-up over the track to GND, 1 uF across it (uu_pot_ratio). Its position is the
// ratio R / Rpull over the ratio at the top of travel, learned (kept in NVS): turn the knob fully
// up once on a new board. POT_REVERSED: the track's end on GND is the clockwise one.
#define POT_VDD_MV        3300
#define POT_REVERSED      0
#define POT_NVS_NS        "pytanyano"
#define POT_NVS_KEY       "pot_top2"          // (was "pot_top": learned from unfiltered spikes, too high)
// The knob ignored (2026-11-13: its reading moves while playing): a fixed level instead, the
// keyboard's slider (CC7) the only volume control, at full level
#define POT_IGNORE        0
#define POT_FIXED_POS     1.0f
#define POT_QUIET_MS      500               // after the keyboard's last input
#define POT_MIN_RUN       22                // the knob is the lowest of this many reads (~0.5 s)

static i2s_chan_handle_t s_tx;
static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static float s_top = UU_POT_TOP_MIN;      // the ratio at the top of travel (learned)
static float s_top_saved;
static int16_t s_block[AUDIO_BLOCK * 2];

static esp_err_t i2s_setup(void)
{
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 4;
    chan_cfg.dma_frame_num = AUDIO_BLOCK;
    chan_cfg.auto_clear = true;     // output silence on underrun instead of repeating old data
    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, &s_tx, NULL), TAG, "i2s_new_channel");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_I2S_BCLK,
            .ws = PIN_I2S_LRCLK,
            .dout = PIN_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_tx, &std_cfg), TAG, "i2s init");
    return i2s_channel_enable(s_tx);
}

// After the channel's set-up: that leaves the pad floating, the knob needs its pull-up
static void pot_pin_setup(void)
{
    gpio_pullup_en(POT_GPIO);
    adc_cali_curve_fitting_config_t cc = {.unit_id = ADC_UNIT_1, .chan = POT_ADC_CHANNEL,
                                          .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    if (adc_cali_create_scheme_curve_fitting(&cc, &s_cali) != ESP_OK) s_cali = NULL;
    nvs_handle_t h;
    uint32_t v;
    if (nvs_open(POT_NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u32(h, POT_NVS_KEY, &v) == ESP_OK) s_top = uu_pot_learn(UU_POT_TOP_MIN, v / 10000.0f);
        nvs_close(h);
    }
    s_top_saved = s_top;
    ESP_LOGI(TAG, "pot: pull-up on GPIO%d, top ratio %.3f%s", POT_GPIO, s_top,
             s_cali ? "" : " (no ADC calibration)");
}

// The learned top into NVS (rarely: only once it rose by 1 % and the knob has rested a while)
static void pot_save_top(void)
{
    nvs_handle_t h;
    if (nvs_open(POT_NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_u32(h, POT_NVS_KEY, (uint32_t)(s_top * 10000.0f + 0.5f)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
    s_top_saved = s_top;
    ESP_LOGI(TAG, "pot: top ratio %.3f saved", s_top);
}

static void adc_setup(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
#if DIAG_WIFI
    s_adc = diag_adc1();                 // (the supply probe made the unit already)
    if (s_adc) {
        adc_oneshot_chan_cfg_t ch = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
        adc_oneshot_config_channel(s_adc, POT_ADC_CHANNEL, &ch);
        pot_pin_setup();
        return;
    }
#endif
    if (adc_oneshot_new_unit(&unit_cfg, &s_adc) != ESP_OK) {
        ESP_LOGE(TAG, "ADC init failed, volume fixed at 50%%");
        s_adc = NULL;
        return;
    }
    adc_oneshot_chan_cfg_t ch_cfg = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
    adc_oneshot_config_channel(s_adc, POT_ADC_CHANNEL, &ch_cfg);
    pot_pin_setup();
}

static int cmp_int(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

// Returns pot position 0..1: median of a burst of readings (drops spikes, e.g. from
// the 3.3 V rail dipping on loud notes, and most of the ADC noise), then a light
// low-pass with no noticeable lag: a heavier one made the shown % trail the knob.
// An open reading (the wiper lifted off the track) keeps the last position. The top is
// learned (and saved) only while quiet: playing lifts every read of the window (the start-up
// chime alone lasts ~8 s), and a top learned from them never falls again.
static float __attribute__((unused)) read_pot(bool quiet)
{
    static float filtered = -1.0f;
    static int rest;                     // reads since the top last rose
    if (!s_adc) return 0.5f;
    int v[POT_SAMPLES];
    for (int i = 0; i < POT_SAMPLES; i++) {
        if (adc_oneshot_read(s_adc, POT_ADC_CHANNEL, &v[i]) != ESP_OK) v[i] = 0;
    }
    qsort(v, POT_SAMPLES, sizeof(v[0]), cmp_int);
    int raw = v[POT_SAMPLES / 2], mv;
    if (!s_cali || adc_cali_raw_to_voltage(s_cali, raw, &mv) != ESP_OK) mv = raw * 3100 / 4095;
    float ratio = uu_pot_ratio(mv, POT_VDD_MV);
    if (ratio < 0.0f) return filtered < 0.0f ? 0.0f : filtered;
    // Playing lifts the reading for a moment (the amps' current; seen up to +15 % on chords,
    // never below the true value, 2026-11-13): the lowest ratio of the last POT_MIN_RUN reads
    // is the knob. Turned down it follows at once, turned up after POT_MIN_RUN reads
    static float recent[POT_MIN_RUN];
    static int i_recent, n;
    recent[i_recent] = ratio;
    i_recent = (i_recent + 1) % POT_MIN_RUN;
    if (n < POT_MIN_RUN) n++;
    float held = recent[0];
    for (int i = 1; i < n; i++) {
        if (recent[i] < held) held = recent[i];
    }
    ratio = held;
    float top = quiet ? uu_pot_learn(s_top, ratio) : s_top;
    if (top > s_top) { s_top = top; rest = 0; }
    else if (quiet && s_top > s_top_saved * 1.01f && ++rest == 90) pot_save_top();   // ~2 s at rest, silent
    float x = uu_pot_pos(ratio, s_top, POT_REVERSED);
    filtered = filtered < 0.0f ? x : filtered + 0.5f * (x - filtered);
    return filtered;
}

static void audio_task(void *arg)
{
    int blocks = 0;
    float gain = 0.0f;
    midi_msg_t m;

    while (1) {
        while (xQueueReceive(g_midi_queue, &m, 0) == pdTRUE) {
            synth_handle_midi(&m);
        }

        if (blocks++ % POT_READ_EVERY == 0) {
            // Held still at rest (the keyboard's presses dip the supply, and the reading with it);
            // a real turn is followed (uu_knob_step)
#if POT_IGNORE
            float pos = POT_FIXED_POS;
#else
            static uu_knob_t knob = {.out = -1.0f};
            // Playing (notes sounding, or the keyboard used within POT_QUIET_MS) lifts the
            // reading: then the knob may only lower the volume; turned up, it counts once quiet
            uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
            bool quiet = g_state.active_voices == 0 && now_ms - g_state.input_ms > POT_QUIET_MS;
            float raw = read_pot(quiet);
            if (!quiet && knob.out >= 0.0f && raw > knob.out) raw = knob.out;
            float pos = uu_knob_step(&knob, raw);
#endif
            g_state.volume_pct = (int)(pos * 100.0f + 0.5f);
            // The level: the higher of the knob and the keyboard's slider (the same scale:
            // knob 30 %, slider 12 % plays as 30 %)
            int slider = g_state.slider_pct;
            if (slider >= 0 && slider / 100.0f > pos) pos = slider / 100.0f;
            // Squared curve feels roughly logarithmic; bottom of travel is true silence
            gain = pos < POT_DEADZONE ? 0.0f : pos * pos;
        }

        int64_t t0 = esp_timer_get_time();
        synth_render(s_block, AUDIO_BLOCK, gain);
        // Smoothed share of the block period spent rendering, for the status line
        static float load;
        float busy = (float)(esp_timer_get_time() - t0) * SAMPLE_RATE / (AUDIO_BLOCK * 1e6f);
        load += 0.05f * (busy - load);
        g_state.cpu_pct = (int)(load * 100.0f + 0.5f);

        size_t written;
        i2s_channel_write(s_tx, s_block, sizeof(s_block), &written, portMAX_DELAY);
    }
}

esp_err_t audio_out_start(void)
{
    synth_init();
    adc_setup();
    esp_err_t err = i2s_setup();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S setup failed: %s", esp_err_to_name(err));
        return err;
    }
    xTaskCreatePinnedToCore(audio_task, "audio", 4096, NULL, configMAX_PRIORITIES - 2, NULL, 1);
    ESP_LOGI(TAG, "audio running: %d Hz, %d voices, block %d", SAMPLE_RATE, MAX_VOICES, AUDIO_BLOCK);
    return ESP_OK;
}
