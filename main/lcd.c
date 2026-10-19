// ILI9341 over SPI2. Commands are polled; LVGL's pixel blocks go out as one queued
// DMA transfer (lcd_draw_rgb565_start), so the next block can be drawn meanwhile.
// Init sequence and landscape orientation mirror the TFT_eSPI setup that was
// verified on this panel (rotation 3, BGR) in the legacy test firmware.

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_rom_sys.h"

#include "config.h"
#include "lcd.h"
#include "font5x7.h"

static const char *TAG = "LCD";

#define CHUNK_BYTES 4096
#define MAX_TRANSFER (LCD_W * 40 * 2)     // per SPI transaction: the S3 sends at most 32 KB at a time
#define MAX_QUEUED   3                    // transactions of one background block (an 80-line band = 2)

static spi_device_handle_t s_spi;
static uint8_t *s_buf;   // DMA-capable scratch buffer
static spi_transaction_t s_async[MAX_QUEUED];
static int s_async_n;                 // queued, results not collected yet

void lcd_wait(void)
{
    for (; s_async_n > 0; s_async_n--) {
        spi_transaction_t *done;
        spi_device_get_trans_result(s_spi, &done, portMAX_DELAY);
    }
}

static void send(bool data, const void *buf, size_t len)
{
    if (len == 0) return;
    lcd_wait();                        // DC must not change under a running transfer
    gpio_set_level(PIN_TFT_DC, data);
    spi_transaction_t t = { .length = len * 8, .tx_buffer = buf };
    spi_device_polling_transmit(s_spi, &t);
}

static void cmd(uint8_t c, const uint8_t *data, size_t len)
{
    send(false, &c, 1);
    send(true, data, len);
}

static void set_window(int x0, int y0, int x1, int y1)
{
    uint8_t ca[4] = { x0 >> 8, x0 & 0xFF, x1 >> 8, x1 & 0xFF };
    uint8_t ra[4] = { y0 >> 8, y0 & 0xFF, y1 >> 8, y1 & 0xFF };
    cmd(0x2A, ca, 4);
    cmd(0x2B, ra, 4);
    cmd(0x2C, NULL, 0);
}

typedef struct {
    uint8_t cmd;
    uint8_t len;
    uint8_t data[15];
} init_cmd_t;

static const init_cmd_t s_init[] = {
    {0xEF, 3, {0x03, 0x80, 0x02}},
    {0xCF, 3, {0x00, 0xC1, 0x30}},
    {0xED, 4, {0x64, 0x03, 0x12, 0x81}},
    {0xE8, 3, {0x85, 0x00, 0x78}},
    {0xCB, 5, {0x39, 0x2C, 0x00, 0x34, 0x02}},
    {0xF7, 1, {0x20}},
    {0xEA, 2, {0x00, 0x00}},
    {0xC0, 1, {0x23}},                 // power control 1
    {0xC1, 1, {0x10}},                 // power control 2
    {0xC5, 2, {0x3E, 0x28}},           // VCOM 1
    {0xC7, 1, {0x86}},                 // VCOM 2
    {0x36, 1, {0xE8}},                 // MADCTL: MX|MY|MV|BGR = landscape (TFT_eSPI rotation 3)
    {0x3A, 1, {0x55}},                 // 16 bit/pixel
    {0xB1, 2, {0x00, 0x13}},           // frame rate 100 Hz
    {0xB6, 3, {0x08, 0x82, 0x27}},     // display function control
    {0xF2, 1, {0x00}},                 // 3-gamma off
    {0x26, 1, {0x01}},                 // gamma curve 1
    {0xE0, 15, {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08, 0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03, 0x0E, 0x09, 0x00}},
    {0xE1, 15, {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07, 0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C, 0x31, 0x36, 0x0F}},
};

// --- the panel's ID, bit-banged at a few hundred kHz (reads need a slow clock)

static bool s_id_ok;

static void bb_byte(uint8_t b)
{
    for (int bit = 7; bit >= 0; bit--) {
        gpio_set_level(PIN_TFT_MOSI, (b >> bit) & 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_TFT_SCLK, 1);
        esp_rom_delay_us(1);
        gpio_set_level(PIN_TFT_SCLK, 0);
    }
}

// One ID byte through the controller's index register (as Adafruit's driver reads it):
// 0xD9 selects the byte, 0xD3 reads it
static uint8_t read_id_byte(int index)
{
    gpio_set_level(PIN_TFT_CS, 0);
    gpio_set_level(PIN_TFT_DC, 0);
    bb_byte(0xD9);
    gpio_set_level(PIN_TFT_DC, 1);
    bb_byte(0x10 + index);
    gpio_set_level(PIN_TFT_CS, 1);
    esp_rom_delay_us(2);
    gpio_set_level(PIN_TFT_CS, 0);
    gpio_set_level(PIN_TFT_DC, 0);
    bb_byte(0xD3);
    gpio_set_level(PIN_TFT_DC, 1);
    uint8_t v = 0;
    for (int bit = 0; bit < 8; bit++) {
        esp_rom_delay_us(1);
        gpio_set_level(PIN_TFT_SCLK, 1);
        v = (uint8_t)((v << 1) | gpio_get_level(PIN_TFT_MISO));
        esp_rom_delay_us(1);
        gpio_set_level(PIN_TFT_SCLK, 0);
    }
    gpio_set_level(PIN_TFT_CS, 1);
    return v;
}

static void read_id(void)
{
    gpio_config_t out = {
        .pin_bit_mask = (1ULL << PIN_TFT_CS) | (1ULL << PIN_TFT_SCLK) | (1ULL << PIN_TFT_MOSI),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&out);
    gpio_set_level(PIN_TFT_CS, 1);
    gpio_set_level(PIN_TFT_SCLK, 0);
    // An unwired MISO reads 0x00, not noise
    gpio_config_t in = {.pin_bit_mask = 1ULL << PIN_TFT_MISO, .mode = GPIO_MODE_INPUT, .pull_down_en = 1};
    gpio_config(&in);

    uint8_t id[3];
    for (int i = 0; i < 3; i++) id[i] = read_id_byte(i + 1);
    s_id_ok = id[1] == 0x93 && id[2] == 0x41;
    if (s_id_ok) ESP_LOGI(TAG, "panel ID %02X %02X %02X", id[0], id[1], id[2]);
    else ESP_LOGE(TAG, "panel ID %02X %02X %02X: no answer (00 93 41 expected)", id[0], id[1], id[2]);

    // Back to the SPI peripheral
    gpio_reset_pin(PIN_TFT_CS);
    gpio_reset_pin(PIN_TFT_SCLK);
    gpio_reset_pin(PIN_TFT_MOSI);
    gpio_reset_pin(PIN_TFT_MISO);
}

bool lcd_id_ok(void)
{
    return s_id_ok;
}

esp_err_t lcd_init(void)
{
    gpio_config_t io = {
        .pin_bit_mask = (1ULL << PIN_TFT_DC) | (1ULL << PIN_TFT_RST) | (1ULL << PIN_TOUCH_CS),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
    gpio_set_level(PIN_TOUCH_CS, 1);   // keep the touch controller off the bus

    gpio_set_level(PIN_TFT_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_TFT_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(120));
    read_id();

    spi_bus_config_t bus = {
        .mosi_io_num = PIN_TFT_MOSI,
        .miso_io_num = PIN_TFT_MISO,
        .sclk_io_num = PIN_TFT_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = MAX_TRANSFER,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "bus init");

    spi_device_interface_config_t dev = {
        .clock_speed_hz = TFT_SPI_HZ,
        .mode = 0,
        .spics_io_num = PIN_TFT_CS,
        .queue_size = MAX_QUEUED,
    };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &dev, &s_spi), TAG, "add device");

    s_buf = heap_caps_malloc(CHUNK_BYTES, MALLOC_CAP_DMA);
    if (!s_buf) return ESP_ERR_NO_MEM;

    cmd(0x01, NULL, 0);                // software reset (the hardware reset was before the ID)
    vTaskDelay(pdMS_TO_TICKS(150));

    for (size_t i = 0; i < sizeof(s_init) / sizeof(s_init[0]); i++) {
        cmd(s_init[i].cmd, s_init[i].data, s_init[i].len);
    }
    cmd(0x11, NULL, 0);                // sleep out
    vTaskDelay(pdMS_TO_TICKS(120));
    cmd(0x29, NULL, 0);                // display on

    lcd_fill_rect(0, 0, LCD_W, LCD_H, 0);
    ESP_LOGI(TAG, "ILI9341 ready, %dx%d", LCD_W, LCD_H);
    return ESP_OK;
}


void lcd_draw_rgb565_start(int x, int y, int w, int h, const uint16_t *px)
{
    size_t total = (size_t)w * h * 2;
    if (w <= 0 || h <= 0) return;
    if (total > (size_t)MAX_TRANSFER * MAX_QUEUED) {   // larger than a draw buffer: wait for it
        lcd_draw_rgb565(x, y, w, h, px);
        return;
    }
    set_window(x, y, x + w - 1, y + h - 1);
    gpio_set_level(PIN_TFT_DC, 1);
    // Back-to-back pieces of the same window: the panel keeps writing on (no command between)
    const uint8_t *p = (const uint8_t *)px;
    while (total > 0) {
        size_t n = total < MAX_TRANSFER ? total : MAX_TRANSFER;
        spi_transaction_t *t = &s_async[s_async_n];
        *t = (spi_transaction_t){.length = n * 8, .tx_buffer = p};
        if (spi_device_queue_trans(s_spi, t, portMAX_DELAY) != ESP_OK) break;
        s_async_n++;
        p += n;
        total -= n;
    }
}

void lcd_draw_rgb565(int x, int y, int w, int h, const uint16_t *px)
{
    if (w <= 0 || h <= 0) return;
    set_window(x, y, x + w - 1, y + h - 1);
    // px must be DMA-capable (LVGL's draw buffers are allocated that way)
    size_t total = (size_t)w * h * 2;
    const uint8_t *p = (const uint8_t *)px;
    while (total > 0) {
        size_t n = total < MAX_TRANSFER ? total : MAX_TRANSFER;
        send(true, p, n);
        p += n;
        total -= n;
    }
}

void lcd_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_W) w = LCD_W - x;
    if (y + h > LCD_H) h = LCD_H - y;
    if (w <= 0 || h <= 0) return;

    set_window(x, y, x + w - 1, y + h - 1);
    size_t total = (size_t)w * h * 2;
    size_t fill = total < CHUNK_BYTES ? total : CHUNK_BYTES;
    for (size_t i = 0; i < fill; i += 2) {
        s_buf[i] = color >> 8;
        s_buf[i + 1] = color & 0xFF;
    }
    while (total > 0) {
        size_t n = total < CHUNK_BYTES ? total : CHUNK_BYTES;
        send(true, s_buf, n);
        total -= n;
    }
}

int lcd_text_width(const char *s, int scale)
{
    return (int)strlen(s) * 6 * scale;
}

// Each glyph is rendered into the scratch buffer as a 6x8 cell (with spacing) and blitted at once
int lcd_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale)
{
    // One glyph (6 x 8 pixels, scaled, 2 bytes each) must fit the scratch buffer
    while (scale > 1 && 6 * scale * 8 * scale * 2 > CHUNK_BYTES) scale--;
    if (scale < 1) scale = 1;
    const int cw = 6 * scale, ch = 8 * scale;
    int x0 = x;

    for (; *s; s++) {
        if (x + cw > LCD_W) break;
        char c = *s;
        if (c < FONT_FIRST || c > FONT_LAST) c = '?';
        const uint8_t *g = font5x7[c - FONT_FIRST];

        uint8_t *p = s_buf;
        for (int row = 0; row < ch; row++) {
            int fy = row / scale;
            for (int col = 0; col < cw; col++) {
                int fx = col / scale;
                bool on = fx < 5 && (g[fx] >> fy) & 1;
                uint16_t px = on ? fg : bg;
                *p++ = px >> 8;
                *p++ = px & 0xFF;
            }
        }
        set_window(x, y, x + cw - 1, y + ch - 1);
        send(true, s_buf, (size_t)cw * ch * 2);
        x += cw;
    }
    return x - x0;
}
