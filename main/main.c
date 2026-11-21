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
#include "crash_rec.h"
#include "bench.h"

static const char *TAG = "MAIN";

QueueHandle_t g_midi_queue;
app_state_t g_state;

// The start-up jingle: the riff of the White Stripes' "Seven Nation Army", low and in
// octaves like the guitar's octave pedal, at about 124 BPM:
//   E. E G. E. D | C - B -  |  E. E G. E. D | C D C B -
// Heard while the start-up check runs, so the speakers prove themselves even without a
// keyboard
typedef struct {
    uint16_t on_ms, off_ms;
    uint8_t note, vel;
} jingle_note_t;

#define J_U 120                                   // ms per sixteenth
// One riff note (E3 = 52...) with the octave below, from sixteenth `at` for `len`
#define J_NOTE(at, len, n) {(at) * J_U, ((at) + (len)) * J_U - 30, n, 105}, \
                           {(at) * J_U, ((at) + (len)) * J_U - 30, (uint8_t)((n) - 12), 115}
#define J_TWO_BARS(o) J_NOTE((o) + 0, 6, 52), J_NOTE((o) + 6, 2, 52), J_NOTE((o) + 8, 3, 55), \
                      J_NOTE((o) + 11, 3, 52), J_NOTE((o) + 14, 2, 50)

static const jingle_note_t s_jingle[] = {
    J_TWO_BARS(0), J_NOTE(16, 8, 48), J_NOTE(24, 8, 47),                         // ... C   B
    J_TWO_BARS(32), J_NOTE(48, 4, 48), J_NOTE(52, 2, 50), J_NOTE(54, 2, 48),     // ... C D C
    J_NOTE(56, 8, 47),                                                            // B
};
#define JINGLE_N (int)(sizeof(s_jingle) / sizeof(s_jingle[0]))
#define JINGLE_MS (64 * J_U)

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
    ESP_LOGI(TAG, "Pytanyano starting (reset reason %d)", (int)esp_reset_reason());
    crash_rec_report();         // what the last crash was, into the Wi-Fi log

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
