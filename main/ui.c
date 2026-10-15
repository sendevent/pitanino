// UI task: redraws only what changed in g_state, ~30 times per second.
//
// Layout (320x240 landscape):
//   0..27    title + USB status
//   36..80   instrument name (big)
//   96..120  volume bars (knob on the box, keyboard slider), pedal / voice count
//   146..239 49-key keyboard, C2..C6

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"

#include "config.h"
#include "ui.h"
#include "lcd.h"
#include "synth.h"
#include "midi.h"
#include "app_state.h"

static const char *TAG = "UI";

#define COL_BG       RGB565(10, 10, 30)
#define COL_TITLE    RGB565(255, 200, 60)
#define COL_TEXT     RGB565(220, 220, 220)
#define COL_DIM      RGB565(110, 110, 140)
#define COL_OK       RGB565(80, 220, 100)
#define COL_WARN     RGB565(255, 180, 0)
#define COL_ERR      RGB565(255, 70, 70)
#define COL_BAR_BG   RGB565(40, 40, 70)
#define COL_WHITE    RGB565(250, 250, 250)
#define COL_BLACK    RGB565(0, 0, 0)
#define COL_KEY_EDGE RGB565(90, 90, 90)

#define KBD_Y        146
#define KBD_H        (LCD_H - KBD_Y)
#define WHITE_W      11
#define BLACK_W      7
#define BLACK_H      56
#define NUM_WHITE    29
#define KBD_X        ((LCD_W - NUM_WHITE * WHITE_W) / 2)

// One bright colour per instrument, used for pressed keys and the instrument name
static const uint16_t s_accent[] = {
    RGB565(255, 90, 90), RGB565(255, 170, 40), RGB565(250, 230, 60),
    RGB565(80, 220, 120), RGB565(80, 170, 255), RGB565(200, 110, 255),
};
#define NUM_ACCENTS (int)(sizeof(s_accent) / sizeof(s_accent[0]))

static bool is_black(int note)
{
    int pc = note % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

// Index of the white key at or just left of this note, counted from KBD_LOW_NOTE (a C)
static int white_index(int note)
{
    static const int8_t white_of_pc[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
    int rel = note - KBD_LOW_NOTE;
    return (rel / 12) * 7 + white_of_pc[rel % 12];
}

static bool note_down(const uint32_t *bits, int note)
{
    return (bits[note >> 5] >> (note & 31)) & 1;
}

static uint16_t accent(void)
{
    return s_accent[g_state.instrument % NUM_ACCENTS];
}

static void draw_black_key(int note, bool down)
{
    int x = KBD_X + (white_index(note) + 1) * WHITE_W - BLACK_W / 2;
    lcd_fill_rect(x, KBD_Y, BLACK_W, BLACK_H, down ? accent() : COL_BLACK);
}

static void draw_white_key(int note, bool down, const uint32_t *bits)
{
    int x = KBD_X + white_index(note) * WHITE_W;
    lcd_fill_rect(x, KBD_Y, 1, KBD_H, COL_KEY_EDGE);
    lcd_fill_rect(x + 1, KBD_Y, WHITE_W - 1, KBD_H, down ? accent() : COL_WHITE);
    // Repaint neighbouring black keys that overlap this white key
    if (note - 1 >= KBD_LOW_NOTE && is_black(note - 1)) draw_black_key(note - 1, note_down(bits, note - 1));
    if (note + 1 <= KBD_HIGH_NOTE && is_black(note + 1)) draw_black_key(note + 1, note_down(bits, note + 1));
}

static void draw_keyboard(const uint32_t *bits, const uint32_t *prev, bool full)
{
    for (int n = KBD_LOW_NOTE; n <= KBD_HIGH_NOTE; n++) {
        bool d = note_down(bits, n);
        if (!full && d == note_down(prev, n)) continue;
        if (is_black(n)) draw_black_key(n, d);
        else draw_white_key(n, d, bits);
    }
    if (full) {
        int right = KBD_X + NUM_WHITE * WHITE_W;
        lcd_fill_rect(right, KBD_Y, 1, KBD_H, COL_KEY_EDGE);
    }
}

#define WIFI_X 196   // the status row is shared: USB on the left, Wi-Fi on the right

static void draw_wifi_status(void)
{
    char buf[24] = "";
    uint16_t col = COL_DIM;
    switch (g_state.wifi_state) {
    case WIFI_STATE_CONNECTING: strcpy(buf, "WiFi ..."); break;
    case WIFI_STATE_UP:
        snprintf(buf, sizeof(buf), "WiFi %s", g_state.wifi_ip);
        col = COL_OK;
        break;
    case WIFI_STATE_SKIPPED:
        strcpy(buf, "WiFi off: power");
        col = COL_WARN;
        break;
    default: break;
    }
    lcd_fill_rect(WIFI_X, 18, LCD_W - WIFI_X, 10, COL_BG);
    lcd_text(LCD_W - lcd_text_width(buf, 1) - 6, 19, buf, col, COL_BG, 1);
}

static void draw_usb_status(void)
{
    char buf[48];
    uint16_t col;
    switch (g_state.usb_state) {
    case USB_STATE_CONNECTED:
        snprintf(buf, sizeof(buf), "%.28s", g_state.device_name);
        col = COL_OK;
        break;
    case USB_STATE_NOT_MIDI:
        strcpy(buf, "Not a MIDI device");
        col = COL_ERR;
        break;
    case USB_STATE_ERROR:
        strcpy(buf, "USB error");
        col = COL_ERR;
        break;
    default:
        strcpy(buf, "Plug in keyboard");
        col = COL_WARN;
        break;
    }
    lcd_fill_rect(0, 18, WIFI_X, 10, COL_BG);
    lcd_fill_rect(6, 19, 8, 8, col);
    lcd_text(20, 19, buf, col, COL_BG, 1);
}

static void draw_instrument(void)
{
    const char *name = synth_patch_name(g_state.instrument);
    int scale = 4;
    int w = lcd_text_width(name, scale);
    lcd_fill_rect(0, 36, LCD_W, 32, COL_BG);
    lcd_text((LCD_W - w) / 2, 36, name, accent(), COL_BG, scale);
}

static void draw_volume_bar(int y, int pct)
{
    const int x = 50, w = 200, h = 9;
    if (pct < 0) {   // keyboard slider not moved yet: position unknown
        lcd_fill_rect(x, y, w, h, COL_BAR_BG);
        lcd_text(x + w + 8, y + 1, "  --", COL_DIM, COL_BG, 1);
        return;
    }
    int fill = pct * w / 100;
    lcd_fill_rect(x, y, fill, h, COL_OK);
    lcd_fill_rect(x + fill, y, w - fill, h, COL_BAR_BG);
    char buf[16];
    snprintf(buf, sizeof(buf), "%3d%%", pct);
    lcd_text(x + w + 8, y + 1, buf, COL_TEXT, COL_BG, 1);
}

static void draw_status_line(bool sustain, int voices, const uint32_t *bits)
{
    // Keys outside the drawn range (keyboard octave buttons) are shown as arrows
    bool below = false, above = false;
    for (int n = 0; n < KBD_LOW_NOTE; n++) below |= note_down(bits, n);
    for (int n = KBD_HIGH_NOTE + 1; n < 128; n++) above |= note_down(bits, n);

    char buf[40];
    snprintf(buf, sizeof(buf), "%s  %s voices:%2d cpu:%3d%%  %s", below ? "<<" : "  ",
             sustain ? "PEDAL" : "     ", voices, g_state.cpu_pct, above ? ">>" : "  ");
    lcd_text(10, 122, buf, COL_DIM, COL_BG, 1);
}

static void draw_static(void)
{
    lcd_fill_rect(0, 0, LCD_W, KBD_Y, COL_BG);
    lcd_text(6, 4, "PYTANYANO", COL_TITLE, COL_BG, 1);
    lcd_text(LCD_W - lcd_text_width("BOOT = next sound", 1) - 6, 4, "BOOT = next sound", COL_DIM, COL_BG, 1);
    lcd_text(10, 97, "Knob", COL_TEXT, COL_BG, 1);
    lcd_text(10, 109, "Keys", COL_TEXT, COL_BG, 1);
}

static void ui_task(void *arg)
{
    uint32_t prev_bits[4] = {0};
    int prev_instr = -1, prev_vol = -1, prev_slider = -2, prev_voices = -1, prev_cpu = -1;
    usb_state_t prev_usb = (usb_state_t)-1;
    wifi_state_t prev_wifi = (wifi_state_t)-1;
    bool prev_sustain = false;
    bool first = true;
    draw_static();

    while (1) {
        uint32_t bits[4];
        for (int i = 0; i < 4; i++) bits[i] = g_state.notes_down[i];

        int instr = g_state.instrument;
        if (instr != prev_instr) {
            draw_instrument();
            draw_keyboard(bits, prev_bits, true);   // pressed-key colour follows the instrument
            prev_instr = instr;
        } else if (first || memcmp(bits, prev_bits, sizeof(bits)) != 0) {
            draw_keyboard(bits, prev_bits, first);
        }

        if (g_state.usb_state != prev_usb) {
            prev_usb = g_state.usb_state;
            draw_usb_status();
        }
        if (g_state.wifi_state != prev_wifi) {
            prev_wifi = g_state.wifi_state;
            draw_wifi_status();
        }

        int vol = g_state.volume_pct;
        if (vol > 100) vol = 100;
        if (vol != prev_vol) {
            draw_volume_bar(96, vol);
            prev_vol = vol;
        }
        int slider = g_state.slider_pct;   // -1 = unknown
        if (slider != prev_slider) {
            draw_volume_bar(108, slider);
            prev_slider = slider;
        }

        int voices = g_state.active_voices;
        bool sustain = g_state.sustain;
        int cpu = g_state.cpu_pct;
        if (first || voices != prev_voices || sustain != prev_sustain || cpu != prev_cpu ||
            memcmp(bits, prev_bits, sizeof(bits)) != 0) {
            prev_cpu = cpu;
            draw_status_line(sustain, voices, bits);
            prev_voices = voices;
            prev_sustain = sustain;
        }
        memcpy(prev_bits, bits, sizeof(bits));
        first = false;
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}

// BOOT button: falling edge, 250 ms debounce -> next instrument. Its own task, so
// instruments can be switched even when the display failed to start.
static void button_task(void *arg)
{
    int btn_prev = 1;
    TickType_t btn_last = 0;
    while (1) {
        int btn = gpio_get_level(PIN_BOOT_BUTTON);
        TickType_t now = xTaskGetTickCount();
        if (btn == 0 && btn_prev == 1 && now - btn_last > pdMS_TO_TICKS(250)) {
            btn_last = now;
            midi_post(0xC0, (g_state.instrument + 1) % synth_patch_count(), 0);
        }
        btn_prev = btn;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

esp_err_t ui_start(void)
{
    gpio_config_t btn = {
        .pin_bit_mask = 1ULL << PIN_BOOT_BUTTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&btn);
    xTaskCreatePinnedToCore(button_task, "button", 2048, NULL, 3, NULL, 0);

    esp_err_t err = lcd_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "display init failed: %s (instrument still plays)", esp_err_to_name(err));
        return err;
    }
    xTaskCreatePinnedToCore(ui_task, "ui", 4096, NULL, 3, NULL, 0);
    return ESP_OK;
}
