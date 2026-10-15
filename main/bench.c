// Sample-playback benchmark (spare board only, CONFIG_PYT_SAMPLE_BENCH).
//
// Before writing a sampled piano we need to know how many voices the S3 can play
// back from each kind of memory: N voices read 16-bit mono samples at their own
// pitch (step 0.5..2.0, i.e. +/- one octave), interpolate, and mix to stereo float,
// in 128-frame blocks like the real audio task. Results go to the log; the real-time
// budget for one block at 44.1 kHz is 2902 us.

#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"
#include "esp_ota_ops.h"
#include "esp_random.h"

#include "bench.h"

static const char *TAG = "BENCH";

#define BLOCK       128
#define BLOCKS      300
#define MAX_VOICES  64

typedef struct {
    uint32_t pos;       // integer sample index
    uint32_t frac;      // fractional position, Q16
    uint32_t step;      // pitch step, Q16
    float gain_l, gain_r;
} bvoice_t;

static float s_mix_l[BLOCK], s_mix_r[BLOCK];
static bvoice_t s_v[MAX_VOICES];

static void voices_init(int n, uint32_t len)
{
    for (int i = 0; i < n; i++) {
        s_v[i].pos = (uint32_t)((uint64_t)esp_random() * (len - 8) >> 32);
        s_v[i].frac = 0;
        s_v[i].step = 32768 + esp_random() % 98304;   // 0.5 .. 2.0 in Q16
        s_v[i].gain_l = 0.5f;
        s_v[i].gain_r = 0.5f;
    }
}

static void render_linear(const int16_t *data, uint32_t len, int n)
{
    memset(s_mix_l, 0, sizeof(s_mix_l));
    memset(s_mix_r, 0, sizeof(s_mix_r));
    for (int v = 0; v < n; v++) {
        bvoice_t *vc = &s_v[v];
        uint32_t pos = vc->pos, frac = vc->frac, step = vc->step;
        float gl = vc->gain_l, gr = vc->gain_r;
        for (int i = 0; i < BLOCK; i++) {
            float s0 = data[pos], s1 = data[pos + 1];
            float s = s0 + (s1 - s0) * (frac * (1.0f / 65536.0f));
            s_mix_l[i] += s * gl;
            s_mix_r[i] += s * gr;
            frac += step;
            pos += frac >> 16;
            frac &= 0xFFFF;
            if (pos >= len - 4) pos = 0;
        }
        vc->pos = pos;
        vc->frac = frac;
    }
}

static void render_cubic(const int16_t *data, uint32_t len, int n)
{
    memset(s_mix_l, 0, sizeof(s_mix_l));
    memset(s_mix_r, 0, sizeof(s_mix_r));
    for (int v = 0; v < n; v++) {
        bvoice_t *vc = &s_v[v];
        uint32_t pos = vc->pos, frac = vc->frac, step = vc->step;
        float gl = vc->gain_l, gr = vc->gain_r;
        for (int i = 0; i < BLOCK; i++) {
            // 4-point Hermite
            float xm1 = data[pos], x0 = data[pos + 1], x1 = data[pos + 2], x2 = data[pos + 3];
            float t = frac * (1.0f / 65536.0f);
            float c1 = 0.5f * (x1 - xm1);
            float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            float s = ((c3 * t + c2) * t + c1) * t + x0;
            s_mix_l[i] += s * gl;
            s_mix_r[i] += s * gr;
            frac += step;
            pos += frac >> 16;
            frac &= 0xFFFF;
            if (pos >= len - 4) pos = 0;
        }
        vc->pos = pos;
        vc->frac = frac;
    }
}

static void run(const char *src, const int16_t *data, uint32_t len)
{
    static const int counts[] = {8, 16, 24, 32, 48, 64};
    for (int interp = 0; interp < 2; interp++) {
        for (int c = 0; c < sizeof(counts) / sizeof(counts[0]); c++) {
            int n = counts[c];
            voices_init(n, len);
            int64_t worst = 0, total = 0;
            for (int b = 0; b < BLOCKS; b++) {
                int64_t t0 = esp_timer_get_time();
                if (interp) render_cubic(data, len, n);
                else render_linear(data, len, n);
                int64_t dt = esp_timer_get_time() - t0;
                total += dt;
                if (dt > worst) worst = dt;
                if ((b & 31) == 31) vTaskDelay(1);   // let the idle task feed the watchdog
            }
            ESP_LOGI(TAG, "%-6s %-6s voices=%2d  avg=%4lld us  worst=%4lld us  (%3lld%% of real time)",
                     src, interp ? "cubic" : "linear", n, total / BLOCKS, worst, total / BLOCKS * 100 / 2902);
        }
    }
}

static void fill_noise(int16_t *d, uint32_t len)
{
    for (uint32_t i = 0; i < len; i++) d[i] = (int16_t)esp_random();
}

static void bench_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(8000));   // let Wi-Fi and the log client connect first
    ESP_LOGI(TAG, "PSRAM total %u KB, free %u KB; internal free %u KB",
             heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024,
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024,
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);

    // 1. Internal RAM: fast but tiny (64 KB of samples)
    uint32_t ilen = 32 * 1024;
    int16_t *iram = heap_caps_malloc(ilen * 2, MALLOC_CAP_INTERNAL);
    if (iram) {
        fill_noise(iram, ilen);
        run("iram", iram, ilen);
        free(iram);
    }

    // 2. PSRAM: 4 MB of samples, spread so voices miss the cache like a real piano would
    uint32_t plen = 2 * 1024 * 1024;
    int16_t *psram = heap_caps_malloc(plen * 2, MALLOC_CAP_SPIRAM);
    if (psram) {
        fill_noise(psram, plen);
        run("psram", psram, plen);
        free(psram);
    } else {
        ESP_LOGW(TAG, "no PSRAM");
    }

    // 3. Flash, memory-mapped: the inactive app slot stands in for a sample partition
    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    const void *map;
    esp_partition_mmap_handle_t h;
    if (part && esp_partition_mmap(part, 0, part->size, ESP_PARTITION_MMAP_DATA, &map, &h) == ESP_OK) {
        run("flash", map, part->size / 2);
        esp_partition_munmap(h);
    } else {
        ESP_LOGW(TAG, "flash mmap failed");
    }
    ESP_LOGI(TAG, "done");
    vTaskDelete(NULL);
}

void bench_start(void)
{
    // Core 1 at a priority above the audio task: the spare has no speakers, so
    // starving audio is fine, and we measure the CPU the synth would really get
    xTaskCreatePinnedToCore(bench_task, "bench", 4096, NULL, configMAX_PRIORITIES - 2, NULL, 1);
}
