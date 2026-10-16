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

// Short rising arpeggio so it's audible that the speakers work, even without a keyboard
static void play_startup_chime(void)
{
    static const uint8_t notes[] = {60, 64, 67, 72};
    for (int i = 0; i < 4; i++) {
        midi_post(0x90, notes[i], 70);
        vTaskDelay(pdMS_TO_TICKS(110));
        midi_post(0x80, notes[i], 0);
    }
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
    play_startup_chime();
    usb_midi_host_start();      // nor is USB failure: the screen will say so
#if CONFIG_PYT_SAMPLE_BENCH
    bench_start();
#endif
    // Got this far: the firmware is marked good (with Wi-Fi: once it is connected), so
    // an update that crashes on start, or loses Wi-Fi, rolls back on the next reset
    net_log_boot_done();
}
