// Pytanyano: standalone keyboard instrument.
// USB-MIDI keyboard -> ESP32-S3 (USB host) -> synth -> I2S -> MAX98357A amps -> speakers,
// with an ILI9341 touch screen for the practice modes. No phone or computer needed.

#include <stdlib.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

#include "config.h"
#include "midi.h"
#include "app_state.h"
#include "midi_log.h"
#include "diag.h"
#if DIAG_NO_BOD
#include "hal/brownout_ll.h"
#endif
#include "esp_system.h"
#include "audio_out.h"
#include "usb_midi_host.h"
#include "library.h"
#include "gui.h"
#include "net_log.h"
#include "bench.h"

static const char *TAG = "MAIN";

QueueHandle_t g_midi_queue;
app_state_t g_state;

// The start-up jingle: the opening of Orff's "O Fortuna" (Carmina Burana), fff, as in
// the piano score (Heumann's arrangement, bars 1-2: "O For-tu-na, ve-lut lu-na"): the
// bass D, C, B-flat; the left hand's F-A, E-A, D-A; the right hand's accented seconds
// D-E, C-F, C-D, B-flat-D. Then a D minor chord. A bit faster than the score's
// quarter = 60, so it fits the start-up check (the speakers prove themselves there)
typedef struct {
    uint16_t on_ms, off_ms;
    uint8_t note, vel;
} jingle_note_t;

#define J_Q 500                                   // ms per quarter (the score: pesante, 60-80)
#define J_ON(b) ((b) * J_Q)
#define J_OFF(b) ((b) * J_Q - 20)
// Two notes from beat `on` to beat `off`
#define J2(on, off, a, b, v) {J_ON(on), J_OFF(off), a, v}, {J_ON(on), J_OFF(off), b, v}
// One bar from beat o: bass in octaves; left-hand thirds/fourths; right-hand seconds
#define J_BAR(o) \
    J2((o) + 0, (o) + 2, 38, 50, 118),  J2((o) + 1, (o) + 3, 65, 69, 105), J2((o) + 1, (o) + 3, 74, 76, 112), \
    J2((o) + 2, (o) + 4, 36, 48, 118),  J2((o) + 3, (o) + 5, 64, 69, 105), J2((o) + 3, (o) + 4, 72, 77, 112), \
    J2((o) + 4, (o) + 6, 34, 46, 118),  J2((o) + 4, (o) + 5, 72, 74, 112), \
    J2((o) + 5, (o) + 6, 62, 69, 105),  J2((o) + 5, (o) + 6, 70, 74, 112)

static const jingle_note_t s_jingle[] = {
    J_BAR(0),                                     // O For-tu-na
    J_BAR(6),                                     // ve-lut lu-na
    J2(12, 15, 38, 50, 115), J2(12, 15, 65, 69, 100), {J_ON(12), J_OFF(15), 74, 100},   // D minor
};
#define JINGLE_N (int)(sizeof(s_jingle) / sizeof(s_jingle[0]))
#define JINGLE_MS (15 * J_Q)

static void jingle_task(void *arg)
{
    for (uint32_t t = 0; t <= JINGLE_MS; t += 10) {
        // Releases first: a note that ends as the same one starts again sounds anew
        for (int i = 0; i < JINGLE_N; i++) {
            if (s_jingle[i].off_ms == t) midi_post(0x80, s_jingle[i].note, 0);
        }
        for (int i = 0; i < JINGLE_N; i++) {
            if (s_jingle[i].on_ms == t) midi_post(0x90, s_jingle[i].note, s_jingle[i].vel);
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    vTaskDelete(NULL);
}

static void play_startup_jingle(void)
{
    xTaskCreate(jingle_task, "jingle", 2048, NULL, 5, NULL);
}

void app_main(void)
{
#if DIAG_NO_BOD
    brownout_ll_ana_reset_enable(false);     // (the bootloader's analog brownout reset: off)
#endif
    setenv("TZ", APP_TZ, 1);    // local days for the practice history
    tzset();
    // The MIDI queue first: the web page's test keys post to it as soon as Wi-Fi is up
    g_midi_queue = xQueueCreate(256, sizeof(midi_msg_t));
    library_init();             // settings (NVS), songs, history; first: Wi-Fi reads its settings
#if MIDI_LOG
    {
        // (a diagnostic build: the keyboard's packets and Wi-Fi's story into a file)
        char t[40];
        snprintf(t, sizeof(t), "reset reason %d", (int)esp_reset_reason());
        midi_log_start(t);
    }
#if DIAG_WIFI
    diag_start();               // (the supply probe, before Wi-Fi starts)
#endif
#if DIAG_CAL
    diag_put_cal();             // (the spare's radio calibration: none of our own)
#endif
#endif
#if DIAG_RF
    diag_rf_test();             // (the radio step by step; no Wi-Fi this build)
#else
    net_log_start();            // Wi-Fi log, web page and updates, if a network is configured
#endif
    ESP_LOGI(TAG, "Pytanyano starting");

    ESP_ERROR_CHECK(audio_out_start());
    gui_start();                // display failure is not fatal
    play_startup_jingle();
    usb_midi_host_start();      // nor is USB failure: the screen will say so
#if CONFIG_PYT_SAMPLE_BENCH
    bench_start();
#endif
    // Got this far: the firmware is marked good (with Wi-Fi: once it is connected), so
    // an update that crashes on start, or loses Wi-Fi, rolls back on the next reset
    net_log_boot_done();
}
