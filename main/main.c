// Pytanyano: standalone keyboard instrument.
// USB-MIDI keyboard -> ESP32-S3 (USB host) -> synth -> I2S -> MAX98357A amps -> speakers,
// with an ILI9341 status screen. No phone or computer needed.

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "esp_ota_ops.h"

#include "config.h"
#include "midi.h"
#include "app_state.h"
#include "audio_out.h"
#include "usb_midi_host.h"
#include "ui.h"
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
    net_log_start();            // debug log over Wi-Fi, if configured
    ESP_LOGI(TAG, "Pytanyano starting");
    g_midi_queue = xQueueCreate(256, sizeof(midi_msg_t));

    ESP_ERROR_CHECK(audio_out_start());
    ui_start();                 // display failure is not fatal
    play_startup_chime();
    usb_midi_host_start();      // nor is USB failure: the screen will say so
#if CONFIG_PYT_SAMPLE_BENCH
    bench_start();
#endif
    // Got this far: tell the bootloader this firmware works, so an update that
    // crashes on start rolls back to the previous one instead
    esp_ota_mark_app_valid_cancel_rollback();
}
