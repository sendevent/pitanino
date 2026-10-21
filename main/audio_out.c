// Audio task: drains MIDI events, renders the synth, pushes blocks to I2S.
// I2S writes block until DMA has room, which paces the task at SAMPLE_RATE.

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/i2s_std.h"
#include <stdlib.h>
#include "esp_adc/adc_oneshot.h"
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
#define POT_READ_EVERY    8                 // blocks between pot reads (~23 ms)
#define POT_DEADZONE      0.02f
#define POT_SAMPLES       15                // readings per pot read, median taken (odd)
#define POT_RAW_MIN       40                // ADC reading at the bottom of travel
#define POT_RAW_MAX       3900              // the ESP32-S3 ADC tops out below 4095 (read 3955 at the top)
#define POT_SHOW_HYST     0.75f             // the displayed % moves 1 % at a time, once the reading is this far past it
#define POT_SHOW_CONFIRM  6                 // ... for this many reads in a row (~140 ms)

static i2s_chan_handle_t s_tx;
static adc_oneshot_unit_handle_t s_adc;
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

static void adc_setup(void)
{
    adc_oneshot_unit_init_cfg_t unit_cfg = { .unit_id = ADC_UNIT_1 };
#if DIAG_WIFI
    s_adc = diag_adc1();                 // (the supply probe made the unit already)
    if (s_adc) {
        adc_oneshot_chan_cfg_t ch = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12 };
        adc_oneshot_config_channel(s_adc, POT_ADC_CHANNEL, &ch);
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
}

static int cmp_int(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

// Returns pot position 0..1: median of a burst of readings (drops spikes, e.g. from
// the 3.3 V rail dipping on loud notes, and most of the ADC noise), then a light
// low-pass with no noticeable lag: a heavier one made the shown % trail the knob
static float read_pot(void)
{
    static float filtered = -1.0f;
    int raw = 2048;
    if (s_adc) {
        int v[POT_SAMPLES];
        for (int i = 0; i < POT_SAMPLES; i++) {
            if (adc_oneshot_read(s_adc, POT_ADC_CHANNEL, &v[i]) != ESP_OK) v[i] = 2048;
        }
        qsort(v, POT_SAMPLES, sizeof(v[0]), cmp_int);
        raw = v[POT_SAMPLES / 2];
    }
    float x = (float)(raw - POT_RAW_MIN) / (POT_RAW_MAX - POT_RAW_MIN);
    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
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
            float pos = read_pot();
            // Squared curve feels roughly logarithmic; bottom of travel is true silence
            gain = pos < POT_DEADZONE ? 0.0f : pos * pos;
            // 1 % steps with a little hysteresis, and the reading has to stay beyond it for a few
            // reads in a row: a noise excursion (Wi-Fi, the rail dipping on a loud note) lasts one
            // or two reads, a turned knob lasts as long as it is turned
            static int beyond = 0;
            float v = pos * 100.0f;
            int shown = g_state.volume_pct;
            if (v >= shown + POT_SHOW_HYST || v <= shown - POT_SHOW_HYST) {
                if (++beyond >= POT_SHOW_CONFIRM) {
                    g_state.volume_pct = (int)(v + 0.5f);
                    beyond = 0;
                }
            } else {
                beyond = 0;
            }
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
