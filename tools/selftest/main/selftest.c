// Hardware self-test for the wired board: each check reports into the log (native USB)
// and onto the screen. The whole log is also appended to flash (the first 256 KB of
// the unused ota_1 slot), every run after the last, so a run without the laptop (on
// the adapter) can be read back later in download mode: ./build.sh selftest-log
//
//  0. The board: chip, MAC, flash, PSRAM, chip temperature, why it last reset.
//  1. Bridges: every wired GPIO driven low and high in turn, the others read back with
//     the opposite pull. A pin that follows another one is joined to it (a solder bridge,
//     a crossed wire); one that reads against its pull before anything is driven is held
//     there from outside (expected only for the knob's wiper).
//  2. Display: its ID read back (bit-banged, slow), which needs CS, DC, SCK, MOSI and
//     MISO all wired right. Then colour fills and the live screen.
//  3. Touch controller: its temperature sensor read, which needs T_CS and the three
//     jumpers (T_CLK, T_DIN, T_DO). Touches are shown as dots and logged.
//  4. Knob: its ADC reading, live.
//  5. Amps: a short beep every 2 s at the knob's volume (both amps play it).
//  6. Radio: a Wi-Fi scan (no network joined), at reduced transmit power.
//  Then a line every 30 s (uptime, knob, chip temperature): where they stop, the board
//  lost power or reset.

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/i2s_std.h"
#include "esp_adc/adc_oneshot.h"
#include "driver/temperature_sensor.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_chip_info.h"
#include "esp_mac.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"

#include "config.h"
#include "lcd.h"
#include "touch_cal.h"

static const char *TAG = "SELFTEST";

#define WHITE  RGB565(255, 255, 255)
#define BLACK  0
#define GREEN  RGB565(0, 220, 0)
#define RED    RGB565(255, 40, 40)
#define YELLOW RGB565(255, 220, 0)
#define GREY   RGB565(150, 150, 150)

// ---------------------------------------------------------------- the log in flash

#define FLOG_SIZE  0x40000
#define FLOG_MAGIC "PYTLOG1\n"

static const esp_partition_t *s_flog;
static size_t s_flog_end;              // the first unwritten byte (flash erased = 0xFF)
static vprintf_like_t s_console;

// Log lines wait in RAM and a task of its own writes them to flash: the log is also
// called from inside the Wi-Fi driver, where writing flash (or waiting) would crash
#define RING 8192
static char s_ring[RING];
static size_t s_head, s_tail;          // written up to / flushed up to (both run on, mod RING)
static portMUX_TYPE s_ring_mux = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t s_flush_lock;

static void flog_write(const char *s, size_t n)
{
    if (!s_flog || n == 0) return;
    if (s_flog_end + n > FLOG_SIZE - 64) {
        static bool told;
        if (!told) {
            told = true;
            const char *full = "\n[log full]\n";
            esp_partition_write(s_flog, s_flog_end, full, strlen(full));
            s_flog_end += strlen(full);
        }
        return;
    }
    if (esp_partition_write(s_flog, s_flog_end, s, n) == ESP_OK) s_flog_end += n;
}

// Everything waiting in RAM into flash (from tasks only)
static void flog_flush(void)
{
    static char chunk[512];
    xSemaphoreTake(s_flush_lock, portMAX_DELAY);
    while (1) {
        portENTER_CRITICAL(&s_ring_mux);
        size_t n = 0;
        while (s_tail != s_head && n < sizeof(chunk)) chunk[n++] = s_ring[s_tail++ % RING];
        portEXIT_CRITICAL(&s_ring_mux);
        if (n == 0) break;
        flog_write(chunk, n);
    }
    xSemaphoreGive(s_flush_lock);
}

static void flog_task(void *arg)
{
    while (1) {
        flog_flush();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// Every log line goes to the console as before and into the RAM queue for flash
static int flog_vprintf(const char *fmt, va_list ap)
{
    char line[200];
    va_list copy;
    va_copy(copy, ap);
    int n = vsnprintf(line, sizeof(line), fmt, copy);
    va_end(copy);
    if (n > 0) {
        size_t len = n < (int)sizeof(line) ? (size_t)n : sizeof(line) - 1;
        portENTER_CRITICAL(&s_ring_mux);
        for (size_t i = 0; i < len; i++) {
            if (line[i] == 0x1b) {             // without the colour codes
                while (i < len && line[i] != 'm') i++;
                continue;
            }
            if ((uint8_t)line[i] == 0xFF || s_head - s_tail >= RING) continue;
            s_ring[s_head++ % RING] = line[i];
        }
        portEXIT_CRITICAL(&s_ring_mux);
    }
    return s_console(fmt, ap);
}

// Finds the end of the earlier runs' log; starts a fresh log when the area holds
// something else (an old firmware image)
static void flog_init(void)
{
    s_flog = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
    if (!s_flog) return;
    char head[8];
    esp_partition_read(s_flog, 0, head, sizeof(head));
    if (memcmp(head, FLOG_MAGIC, 8) != 0) {
        esp_partition_erase_range(s_flog, 0, FLOG_SIZE);
        esp_partition_write(s_flog, 0, FLOG_MAGIC, 8);
    }
    static uint8_t buf[1024];
    int runs = 0;
    s_flog_end = FLOG_SIZE;
    for (size_t off = 0; off < FLOG_SIZE; off += sizeof(buf)) {
        esp_partition_read(s_flog, off, buf, sizeof(buf));
        for (size_t i = 0; i < sizeof(buf); i++) {
            if (buf[i] == 0xFF) {
                s_flog_end = off + i;
                break;
            }
            if (buf[i] == '#' && i + 4 < sizeof(buf) && memcmp(&buf[i], "#RUN", 4) == 0) runs++;
        }
        if (s_flog_end < FLOG_SIZE) break;
    }
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "\n#RUN %d ==========================\n", runs + 1);
    flog_write(hdr, strlen(hdr));
    s_flush_lock = xSemaphoreCreateMutex();
    s_console = esp_log_set_vprintf(flog_vprintf);
    xTaskCreate(flog_task, "flog", 3072, NULL, 2, NULL);
}

// ---------------------------------------------------------------- 0. the board

static temperature_sensor_handle_t s_tsens;

static float chip_temp(void)
{
    float t = NAN;
    if (s_tsens) temperature_sensor_get_celsius(s_tsens, &t);
    return t;
}

static void log_board(void)
{
    static const char *reasons[] = {"unknown", "power-on", "external pin", "software", "panic", "int watchdog",
                                    "task watchdog", "watchdog", "deep sleep", "BROWNOUT", "SDIO", "USB",
                                    "JTAG", "eFuse", "power glitch", "CPU lockup"};
    int r = (int)esp_reset_reason();
    ESP_LOGI(TAG, "reset reason: %s (%d)", r < (int)(sizeof(reasons) / sizeof(reasons[0])) ? reasons[r] : "?", r);

    esp_chip_info_t chip;
    esp_chip_info(&chip);
    ESP_LOGI(TAG, "chip: ESP32-S3 rev %d.%d, %d cores, features 0x%lx", chip.revision / 100, chip.revision % 100,
             chip.cores, (unsigned long)chip.features);
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    ESP_LOGI(TAG, "MAC (Wi-Fi): %02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    uint32_t flash_id = 0, flash_size = 0;
    esp_flash_read_id(NULL, &flash_id);
    esp_flash_get_size(NULL, &flash_size);
    ESP_LOGI(TAG, "flash: id 0x%06lx, %lu MB", (unsigned long)flash_id, (unsigned long)(flash_size >> 20));
    ESP_LOGI(TAG, "PSRAM: %u KB (8192 expected)", (unsigned)(esp_psram_get_size() >> 10));
    ESP_LOGI(TAG, "free heap: %u internal, %u PSRAM", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    temperature_sensor_config_t tcfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    if (temperature_sensor_install(&tcfg, &s_tsens) == ESP_OK) temperature_sensor_enable(s_tsens);
    ESP_LOGI(TAG, "chip temperature: %.1f C", chip_temp());
}

// ---------------------------------------------------------------- 1. bridges

typedef struct {
    int pin;
    const char *name;
} wired_t;

static const wired_t WIRED[] = {
    {PIN_VOLUME_POT, "4 KNOB_OUT"}, {PIN_TOUCH_IRQ, "7 T_IRQ"}, {PIN_TOUCH_CS, "8 T_CS"},
    {PIN_TFT_DC, "9 DC"}, {PIN_TFT_CS, "10 CS"}, {PIN_TFT_MOSI, "11 SDI"}, {PIN_TFT_SCLK, "12 SCK"},
    {PIN_TFT_MISO, "13 SDO"}, {PIN_TFT_RST, "14 RESET"}, {PIN_I2S_BCLK, "16 BCLK"},
    {PIN_I2S_LRCLK, "17 LRC"}, {PIN_I2S_DOUT, "18 DIN"},
};
#define N_WIRED (int)(sizeof(WIRED) / sizeof(WIRED[0]))

static void pin_input(int pin, bool pull_up)
{
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(pin, pull_up ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY);
}

static void all_inputs(bool pull_up)
{
    for (int i = 0; i < N_WIRED; i++) pin_input(WIRED[i].pin, pull_up);
    esp_rom_delay_us(2000);
}

// Returns the number of problems found (the knob's wiper reading against a pull is not one)
static int test_bridges(char *summary, size_t len)
{
    int base_up[N_WIRED], base_dn[N_WIRED], problems = 0;
    summary[0] = 0;

    all_inputs(true);
    for (int i = 0; i < N_WIRED; i++) base_up[i] = gpio_get_level(WIRED[i].pin);
    all_inputs(false);
    for (int i = 0; i < N_WIRED; i++) base_dn[i] = gpio_get_level(WIRED[i].pin);

    for (int i = 0; i < N_WIRED; i++) {
        // The knob's wiper sits wherever the knob is; the touch controller holds T_IRQ
        // high while nothing touches the screen
        bool knob = WIRED[i].pin == PIN_VOLUME_POT;
        bool irq_high = WIRED[i].pin == PIN_TOUCH_IRQ && base_up[i] && base_dn[i];
        const char *why = knob ? " (the knob's wiper: fine)" : (irq_high ? " (the touch controller: fine)" : "");
        if (!base_up[i]) ESP_LOGW(TAG, "%-10s reads LOW against its pull-up%s", WIRED[i].name, why);
        if (base_dn[i]) ESP_LOGW(TAG, "%-10s reads HIGH against its pull-down%s", WIRED[i].name, why);
        if (!knob && !irq_high && (!base_up[i] || base_dn[i])) {
            problems++;
            snprintf(summary + strlen(summary), len - strlen(summary), "%s held; ", WIRED[i].name);
        }
    }
    if (problems >= 6) {
        ESP_LOGW(TAG, "most display pins held low: is the display's VCC powered? (the board's 5V pin "
                      "only gets power from the adapter, not from USB)");
    }

    bool joined[N_WIRED][N_WIRED] = {0};
    for (int i = 0; i < N_WIRED; i++) {
        for (int level = 0; level <= 1; level++) {
            // The others pulled the opposite way: one that follows the driven pin is joined to it
            all_inputs(level == 0);
            gpio_reset_pin(WIRED[i].pin);
            gpio_set_direction(WIRED[i].pin, GPIO_MODE_OUTPUT);
            gpio_set_level(WIRED[i].pin, level);
            esp_rom_delay_us(2000);
            for (int j = 0; j < N_WIRED; j++) {
                // The knob's wiper sits wherever the knob is (mid-way reads either level)
                if (j == i || WIRED[j].pin == PIN_VOLUME_POT) continue;
                int base = level == 0 ? base_up[j] : base_dn[j];
                int now = gpio_get_level(WIRED[j].pin);
                // A chip select pulled low lets that chip drive its data out (SDO): expected
                bool selected = level == 0 && WIRED[j].pin == PIN_TFT_MISO &&
                                (WIRED[i].pin == PIN_TOUCH_CS || WIRED[i].pin == PIN_TFT_CS);
                if (now == level && base != level && selected) {
                    ESP_LOGI(TAG, "%s follows %s (driven low): that chip answering, fine", WIRED[j].name,
                             WIRED[i].name);
                } else if (now == level && base != level) {
                    ESP_LOGE(TAG, "BRIDGE: %s follows %s (driven %s)", WIRED[j].name, WIRED[i].name,
                             level ? "high" : "low");
                    if (!joined[i][j]) {           // each pair once in the summary
                        joined[i][j] = joined[j][i] = true;
                        problems++;
                        snprintf(summary + strlen(summary), len - strlen(summary), "%s-%s; ",
                                 WIRED[i].name, WIRED[j].name);
                    }
                }
            }
        }
    }
    for (int i = 0; i < N_WIRED; i++) gpio_reset_pin(WIRED[i].pin);
    if (problems == 0) snprintf(summary, len, "none");
    ESP_LOGI(TAG, "bridges: %s", summary);
    return problems;
}

// ---------------------------------------------------------------- 2. display ID

static void bb_byte(uint8_t b)
{
    for (int bit = 7; bit >= 0; bit--) {
        gpio_set_level(PIN_TFT_MOSI, (b >> bit) & 1);
        esp_rom_delay_us(2);
        gpio_set_level(PIN_TFT_SCLK, 1);
        esp_rom_delay_us(2);
        gpio_set_level(PIN_TFT_SCLK, 0);
    }
}

static uint8_t bb_read(void)
{
    uint8_t b = 0;
    for (int bit = 0; bit < 8; bit++) {
        esp_rom_delay_us(2);
        gpio_set_level(PIN_TFT_SCLK, 1);
        b = (uint8_t)((b << 1) | gpio_get_level(PIN_TFT_MISO));
        esp_rom_delay_us(2);
        gpio_set_level(PIN_TFT_SCLK, 0);
    }
    return b;
}

// The ILI9341's ID bytes through its undocumented index register (as Adafruit's driver
// reads them): 0xD9 selects the byte, 0xD3 reads it
static uint8_t read_id_byte(int index)
{
    gpio_set_level(PIN_TFT_CS, 0);
    gpio_set_level(PIN_TFT_DC, 0);
    bb_byte(0xD9);
    gpio_set_level(PIN_TFT_DC, 1);
    bb_byte(0x10 + index);
    gpio_set_level(PIN_TFT_CS, 1);
    esp_rom_delay_us(5);
    gpio_set_level(PIN_TFT_CS, 0);
    gpio_set_level(PIN_TFT_DC, 0);
    bb_byte(0xD3);
    gpio_set_level(PIN_TFT_DC, 1);
    uint8_t v = bb_read();
    gpio_set_level(PIN_TFT_CS, 1);
    return v;
}

static bool test_display_id(char *out, size_t len)
{
    const int outs[] = {PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_RST, PIN_TOUCH_CS};
    for (size_t i = 0; i < sizeof(outs) / sizeof(outs[0]); i++) {
        gpio_reset_pin(outs[i]);
        gpio_set_direction(outs[i], GPIO_MODE_OUTPUT);
        gpio_set_level(outs[i], 1);
    }
    gpio_set_level(PIN_TFT_SCLK, 0);
    pin_input(PIN_TFT_MISO, false);    // an unwired MISO reads 0x00, not noise

    gpio_set_level(PIN_TFT_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TFT_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(150));

    uint8_t id[3];
    for (int i = 0; i < 3; i++) id[i] = read_id_byte(i + 1);
    bool ok = id[1] == 0x93 && id[2] == 0x41;
    snprintf(out, len, "%02X %02X %02X", id[0], id[1], id[2]);
    ESP_LOGI(TAG, "display ID %s: %s (an ILI9341 answers 00 93 41; 00 00 00 or FF FF FF = no answer)",
             out, ok ? "OK" : "WRONG");

    const int all[] = {PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_SCLK, PIN_TFT_MOSI, PIN_TFT_MISO, PIN_TFT_RST, PIN_TOUCH_CS};
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) gpio_reset_pin(all[i]);
    return ok;
}

// ---------------------------------------------------------------- 3. touch controller

#define XPT_TEMP0  0x87    // temperature diode, single-ended, reference and ADC on
#define XPT_X      0xD0
#define XPT_Y      0x90
#define XPT_Z1     0xB0

static spi_device_handle_t s_xpt;

static uint16_t xpt_read(uint8_t cmd)
{
    uint8_t tx[3] = {cmd, 0, 0}, rx[3] = {0};
    spi_transaction_t t = {.length = 24, .tx_buffer = tx, .rx_buffer = rx};
    if (spi_device_polling_transmit(s_xpt, &t) != ESP_OK) return 0xFFFF;
    return (uint16_t)(((rx[1] << 8) | rx[2]) >> 3) & 0x0FFF;
}

static int cmp_u16(const void *a, const void *b)
{
    return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

static uint16_t xpt_median(uint8_t cmd)
{
    uint16_t v[7];
    for (int i = 0; i < 7; i++) v[i] = xpt_read(cmd);
    qsort(v, 7, sizeof(v[0]), cmp_u16);
    return v[3];
}

static bool test_touch_controller(char *out, size_t len)
{
    gpio_config_t irq = {.pin_bit_mask = 1ULL << PIN_TOUCH_IRQ, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&irq);
    spi_device_interface_config_t dev = {.clock_speed_hz = 2 * 1000 * 1000, .mode = 0,
                                         .spics_io_num = PIN_TOUCH_CS, .queue_size = 1};
    if (spi_bus_add_device(SPI2_HOST, &dev, &s_xpt) != ESP_OK) {
        snprintf(out, len, "SPI error");
        return false;
    }
    xpt_read(XPT_TEMP0);               // switches the reference on
    vTaskDelay(pdMS_TO_TICKS(5));
    uint16_t temp = xpt_median(XPT_TEMP0);
    // The diode sits at about 0.6 V: a few hundred to about 1500 counts, whichever
    // reference the module uses. All zeros or all ones = the controller doesn't answer
    bool ok = temp > 200 && temp < 1800;
    snprintf(out, len, "%u", temp);
    ESP_LOGI(TAG, "touch controller temperature reading %u: %s (expected ~300..1500; 0 or 4095 = no answer)",
             temp, ok ? "OK" : "WRONG");
    ESP_LOGI(TAG, "T_IRQ at rest: %d (1 = not touched, as it should be)", gpio_get_level(PIN_TOUCH_IRQ));
    return ok;
}

// The same rough mapping the instrument starts with before calibration
static const touch_cal_t s_cal = {.x_min = 300, .x_max = 3800, .y_min = 300, .y_max = 3800, .swap_xy = true,
                                  .invert_x = false, .invert_y = true};

#define XPT_Z2     0xC0

typedef struct {
    int irq;                           // T_IRQ: 0 while pressed
    uint16_t x, y, z1, z2;             // raw 12-bit readings
} touch_raw_t;

// Everything the controller reports, read every time whether T_IRQ says "pressed" or
// not: a panel whose IRQ never goes low but whose Z (pressure) rises still shows here
static void touch_poll(touch_raw_t *t)
{
    t->irq = gpio_get_level(PIN_TOUCH_IRQ);
    t->z1 = xpt_median(XPT_Z1);
    t->z2 = xpt_median(XPT_Z2);
    t->x = xpt_median(XPT_X);
    t->y = xpt_median(XPT_Y);
}

static bool touch_pressed(const touch_raw_t *t)
{
    return t->z1 > 80 && t->x > 100 && t->x < 4000 && t->y > 100 && t->y < 4000;
}

// ---------------------------------------------------------------- 4. knob, 5. beep

static adc_oneshot_unit_handle_t s_adc;
static volatile float s_gain;

static int knob_raw(void)
{
    int v[5];
    for (int i = 0; i < 5; i++) {
        if (adc_oneshot_read(s_adc, ADC_CHANNEL_3, &v[i]) != ESP_OK) v[i] = -1;
    }
    for (int i = 1; i < 5; i++)          // median of five
        for (int j = i; j > 0 && v[j - 1] > v[j]; j--) {
            int t = v[j]; v[j] = v[j - 1]; v[j - 1] = t;
        }
    return v[2];
}

static void beep_task(void *arg)
{
    i2s_chan_handle_t tx;
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.auto_clear = true;
    i2s_new_channel(&chan, &tx, NULL);
    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = PIN_I2S_BCLK, .ws = PIN_I2S_LRCLK,
                     .dout = PIN_I2S_DOUT, .din = I2S_GPIO_UNUSED},
    };
    i2s_channel_init_std_mode(tx, &std);
    i2s_channel_enable(tx);

    static int16_t buf[256 * 2];
    const int beep = SAMPLE_RATE * 3 / 10, period = SAMPLE_RATE * 2;
    int n = 0;
    while (1) {
        for (int i = 0; i < 256; i++, n = (n + 1) % period) {
            float s = 0.0f;
            if (n < beep) {
                float env = n < 400 ? n / 400.0f : (n > beep - 400 ? (beep - n) / 400.0f : 1.0f);
                s = sinf(2.0f * (float)M_PI * 440.0f * n / SAMPLE_RATE) * env * s_gain * 0.5f;
            }
            buf[2 * i] = buf[2 * i + 1] = (int16_t)(s * 32767.0f);
        }
        size_t written;
        i2s_channel_write(tx, buf, sizeof(buf), &written, portMAX_DELAY);
    }
}

// ---------------------------------------------------------------- 6. radio

static int wifi_scan(char *out, size_t len)
{
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable = 0;                // leaves the instrument's settings alone
    ESP_LOGI(TAG, "Wi-Fi: starting (a reset right after this line = the supply dips under the radio)");
    flog_flush();                      // in flash before the radio draws its first burst
    if (esp_wifi_init(&cfg) != ESP_OK || esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        snprintf(out, len, "start failed");
        ESP_LOGE(TAG, "Wi-Fi: start failed");
        return -1;
    }
    esp_wifi_set_max_tx_power(40);     // 10 dBm, as the instrument uses
    ESP_LOGI(TAG, "Wi-Fi: started, scanning");
    if (esp_wifi_scan_start(NULL, true) != ESP_OK) {
        snprintf(out, len, "scan failed");
        ESP_LOGE(TAG, "Wi-Fi: scan failed");
        return -1;
    }
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    static wifi_ap_record_t ap[16];
    uint16_t got = sizeof(ap) / sizeof(ap[0]);
    esp_wifi_scan_get_ap_records(&got, ap);
    int best = got ? ap[0].rssi : 0;
    for (int i = 0; i < got; i++) ESP_LOGI(TAG, "Wi-Fi: %4d dBm  channel %2d", ap[i].rssi, ap[i].primary);
    snprintf(out, len, "%u networks, best %d dBm", n, best);
    ESP_LOGI(TAG, "Wi-Fi: %s", out);
    esp_wifi_stop();
    return n;
}

// ---------------------------------------------------------------- screen

// The screen's coordinates: (0,0) in the top-left corner, x growing to the right along
// the top edge, y growing downwards along the left edge (arrows to 319 and 239)
static void draw_axes(void)
{
    lcd_fill_rect(0, 0, 4, 4, RED);                    // the origin pixel, enlarged
    lcd_text(6, 6, "0,0", RED, BLACK, 1);
    lcd_fill_rect(0, 0, LCD_W, 2, RED);                // x axis
    for (int i = 0; i < 7; i++) lcd_fill_rect(LCD_W - 7 + i, 0, 1, 7 - i, RED);
    lcd_text(LCD_W - 40, 6, "x 319>", RED, BLACK, 1);
    lcd_fill_rect(0, 0, 2, LCD_H, RED);                // y axis
    for (int i = 0; i < 7; i++) lcd_fill_rect(0, LCD_H - 7 + i, 7 - i, 1, RED);
    lcd_text(6, LCD_H - 20, "y", RED, BLACK, 1);
    lcd_text(6, LCD_H - 10, "239", RED, BLACK, 1);
}

static void line(int row, const char *label, const char *value, uint16_t colour)
{
    char s[40];
    snprintf(s, sizeof(s), "%-7s %-18s", label, value);
    lcd_text(4, 30 + row * 22, s, colour, BLACK, 2);
}

void app_main(void)
{
    flog_init();
    vTaskDelay(pdMS_TO_TICKS(1500));   // time for the laptop to open the USB log
    ESP_LOGI(TAG, "=== Pytanyano self-test ===");
    log_board();

    char bridges[160], id[16], temp[16], radio[48];
    int bridge_problems = test_bridges(bridges, sizeof(bridges));
    bool id_ok = test_display_id(id, sizeof(id));

    if (lcd_init() != ESP_OK) {
        ESP_LOGE(TAG, "display driver failed to start");
    }
    const struct { uint16_t c; const char *name; } fills[] = {
        {RGB565(255, 0, 0), "red"}, {RGB565(0, 255, 0), "green"}, {RGB565(0, 0, 255), "blue"},
        {WHITE, "white"}, {BLACK, "black"},
    };
    for (size_t i = 0; i < sizeof(fills) / sizeof(fills[0]); i++) {
        ESP_LOGI(TAG, "screen: %s", fills[i].name);
        lcd_fill_rect(0, 0, LCD_W, LCD_H, fills[i].c);
        vTaskDelay(pdMS_TO_TICKS(700));
    }
    bool touch_ok = test_touch_controller(temp, sizeof(temp));

    adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    adc_oneshot_new_unit(&unit, &s_adc);
    adc_oneshot_chan_cfg_t ch = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_12};
    adc_oneshot_config_channel(s_adc, ADC_CHANNEL_3, &ch);

    lcd_text(40, 6, "SELF-TEST", WHITE, BLACK, 2);
    line(0, "Bridge", bridge_problems ? "FAULT (see log)" : "none: OK", bridge_problems ? RED : GREEN);
    if (bridge_problems) lcd_text(30, LCD_H - 22, bridges, RED, BLACK, 1);
    char s[40];
    snprintf(s, sizeof(s), "%s %s", id, id_ok ? "OK" : "WRONG");
    line(1, "LCD ID", s, id_ok ? GREEN : RED);
    snprintf(s, sizeof(s), "%s %s", temp, touch_ok ? "OK" : "WRONG");
    line(2, "Touch", s, touch_ok ? GREEN : RED);
    line(5, "Radio", "scanning...", GREY);

    int nets = wifi_scan(radio, sizeof(radio));
    line(5, "Radio", radio, nets > 0 ? GREEN : RED);
    xTaskCreatePinnedToCore(beep_task, "beep", 4096, NULL, 5, NULL, 1);
    lcd_text(30, LCD_H - 10, "Press firmly (stylus, nail); turn the knob", GREY, BLACK, 1);
    draw_axes();
    ESP_LOGI(TAG, "all checks done; from now on a line every 30 s");

    int last_raw = -100;
    int64_t next_beat = esp_timer_get_time() + 30000000, last_touch_log = 0;
    while (1) {
        int raw = knob_raw();
        float pos = (raw - 40) / 3860.0f;
        pos = pos < 0 ? 0 : (pos > 1 ? 1 : pos);
        s_gain = pos < 0.02f ? 0.0f : pos * pos;
        if (abs(raw - last_raw) > 40) {
            last_raw = raw;
            snprintf(s, sizeof(s), "%4d = %3d%%", raw, (int)(pos * 100 + 0.5f));
            line(3, "Knob", s, YELLOW);
            ESP_LOGI(TAG, "knob %s", s);
        }

        int64_t now = esp_timer_get_time();
        touch_raw_t t;
        touch_poll(&t);
        bool pressed = touch_pressed(&t);
        // The raw readings live on screen; a dot where the press maps to
        snprintf(s, sizeof(s), "IRQ %d Z1 %4u Z2 %4u", t.irq, t.z1, t.z2);
        line(4, "Touch", s, pressed ? YELLOW : (t.irq == 0 ? RED : GREY));
        snprintf(s, sizeof(s), "X %4u  Y %4u", t.x, t.y);
        line(6, "Raw", s, pressed ? YELLOW : GREY);
        if (pressed) {
            int x, y;
            touch_cal_map(&s_cal, t.x, t.y, LCD_W, LCD_H, &x, &y);
            lcd_fill_rect(x - 2, y - 2, 5, 5, YELLOW);
            snprintf(s, sizeof(s), "%3d, %3d", x, y);
            line(7, "Screen", s, YELLOW);
        }
        // Into the log: every change of T_IRQ, and while pressed at most twice a second
        static int last_irq = -1;
        if (t.irq != last_irq || (pressed && now - last_touch_log > 500000)) {
            last_irq = t.irq;
            last_touch_log = now;
            ESP_LOGI(TAG, "touch IRQ %d Z1 %u Z2 %u X %u Y %u%s", t.irq, t.z1, t.z2, t.x, t.y,
                     pressed ? " (pressed)" : "");
        }
        if (now > next_beat) {
            next_beat = now + 30000000;
            ESP_LOGI(TAG, "alive %lld s, knob %d, chip %.1f C", now / 1000000, raw, chip_temp());
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
