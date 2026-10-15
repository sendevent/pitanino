#include "display.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>

static const char *TAG = "DISPLAY";
static spi_device_handle_t spi;

/* -------------------------------------------------------
   ILI9341 command set
   ------------------------------------------------------- */
#define ILI9341_SWRESET     0x01
#define ILI9341_SLPOUT      0x11
#define ILI9341_DISPON      0x29
#define ILI9341_CASET       0x2A
#define ILI9341_PASET       0x2B
#define ILI9341_RAMWR       0x2C
#define ILI9341_MADCTL      0x36
#define ILI9341_PIXFMT      0x3A
#define ILI9341_FRMCTR1     0xB1
#define ILI9341_DFUNCTR     0xB6
#define ILI9341_PWCTR1      0xC0
#define ILI9341_PWCTR2      0xC1
#define ILI9341_VMCTR1      0xC5
#define ILI9341_VMCTR2      0xC7

/* -------------------------------------------------------
   Basic SPI helpers
   ------------------------------------------------------- */
static void spi_write_command(uint8_t cmd)
{
    gpio_set_level(TFT_DC_PIN, 0);
    spi_transaction_t t = {
        .length = 8,
        .flags = SPI_TRANS_USE_TXDATA,
    };
    t.tx_data[0] = cmd;
    spi_device_polling_transmit(spi, &t);
}

static void spi_write_data(const uint8_t *data, int len)
{
    if (len <= 0) return;
    gpio_set_level(TFT_DC_PIN, 1);
    spi_transaction_t t = {
        .length = len * 8,
        .tx_buffer = data,
    };
    if (len <= 4) {
        t.flags = SPI_TRANS_USE_TXDATA;
        memcpy(t.tx_data, data, len);
    }
    spi_device_polling_transmit(spi, &t);
}

static void spi_write_byte(uint8_t data)
{
    spi_write_data(&data, 1);
}

/* -------------------------------------------------------
   Address window
   ------------------------------------------------------- */
static void display_set_address_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t d[4];
    spi_write_command(ILI9341_CASET);
    d[0] = x0 >> 8; d[1] = x0 & 0xFF;
    d[2] = x1 >> 8; d[3] = x1 & 0xFF;
    spi_write_data(d, 4);

    spi_write_command(ILI9341_PASET);
    d[0] = y0 >> 8; d[1] = y0 & 0xFF;
    d[2] = y1 >> 8; d[3] = y1 & 0xFF;
    spi_write_data(d, 4);

    spi_write_command(ILI9341_RAMWR);
}

/* -------------------------------------------------------
   Initialization
   ------------------------------------------------------- */
bool display_init(void)
{
    ESP_LOGI(TAG, "Initializing display…");

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << TFT_DC_PIN) | (1ULL << TFT_RST_PIN),
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io_conf);

    spi_bus_config_t buscfg = {
        .mosi_io_num = TFT_MOSI_PIN,
        .miso_io_num = TFT_MISO_PIN,
        .sclk_io_num = TFT_SCLK_PIN,
        .max_transfer_sz = TFT_WIDTH * TFT_HEIGHT * 2 + 8,
    };
    esp_err_t ret = spi_bus_initialize(TFT_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
        return false;
    }

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = TFT_SPI_CLOCK,
        .mode = 0,
        .spics_io_num = TFT_CS_PIN,
        .queue_size = 7,
    };
    ret = spi_bus_add_device(TFT_SPI_HOST, &devcfg, &spi);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_add_device failed: %s", esp_err_to_name(ret));
        return false;
    }

    gpio_set_level(TFT_RST_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(TFT_RST_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    spi_write_command(ILI9341_SWRESET);
    vTaskDelay(pdMS_TO_TICKS(150));

    // Basic config
    spi_write_command(ILI9341_PWCTR1); spi_write_byte(0x23);
    spi_write_command(ILI9341_PWCTR2); spi_write_byte(0x10);
    spi_write_command(ILI9341_VMCTR1); uint8_t vcom[2] = {0x3e, 0x28}; spi_write_data(vcom, 2);
    spi_write_command(ILI9341_VMCTR2); spi_write_byte(0x86);
    spi_write_command(ILI9341_MADCTL); spi_write_byte(0x48);
    spi_write_command(ILI9341_PIXFMT); spi_write_byte(0x55);
    spi_write_command(ILI9341_SLPOUT); vTaskDelay(pdMS_TO_TICKS(120));
    spi_write_command(ILI9341_DISPON); vTaskDelay(pdMS_TO_TICKS(100));

    ESP_LOGI(TAG, "Display initialized OK");
    return true;
}

/* -------------------------------------------------------
   Primitive drawing
   ------------------------------------------------------- */
void display_draw_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= TFT_WIDTH || y >= TFT_HEIGHT) return;
    display_set_address_window(x, y, x, y);
    uint8_t d[2] = {color >> 8, color & 0xFF};
    spi_write_data(d, 2);
}

void display_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    if (x >= TFT_WIDTH || y >= TFT_HEIGHT) return;
    if (x + w > TFT_WIDTH)  w = TFT_WIDTH - x;
    if (y + h > TFT_HEIGHT) h = TFT_HEIGHT - y;

    display_set_address_window(x, y, x + w - 1, y + h - 1);
    gpio_set_level(TFT_DC_PIN, 1);

    // For small fills, send pixel by pixel
    uint8_t d[2] = {color >> 8, color & 0xFF};
    
    for (uint32_t i = 0; i < (uint32_t)w * h; i++)
        spi_write_data(d, 2);
}

void display_fill_screen(uint16_t color)
{
    display_fill_rect(0, 0, TFT_WIDTH, TFT_HEIGHT, color);
}

/* -------------------------------------------------------
   Circle fill test
   ------------------------------------------------------- */
void display_fill_circle(uint16_t x0, uint16_t y0, uint16_t r, uint16_t color)
{
    int16_t x = r, y = 0, err = 0;
    while (x >= y) {
        for (int16_t i = x0 - x; i <= x0 + x; i++) {
            display_draw_pixel(i, y0 + y, color);
            display_draw_pixel(i, y0 - y, color);
        }
        for (int16_t i = x0 - y; i <= x0 + y; i++) {
            display_draw_pixel(i, y0 + x, color);
            display_draw_pixel(i, y0 - x, color);
        }
        if (err <= 0) { y++; err += 2*y + 1; }
        else { x--; err -= 2*x + 1; }
    }
}

/* -------------------------------------------------------
   Quick test pattern
   ------------------------------------------------------- */
void display_flush_buffer(uint16_t *buffer, uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    if (!buffer) return;
    
    display_set_address_window(x, y, x + w - 1, y + h - 1);
    gpio_set_level(TFT_DC_PIN, 1);  // Data mode
    
    // Send row by row (each row is 240 pixels = 480 bytes, well within SPI limits)
    for (uint16_t row = 0; row < h; row++) {
        uint16_t *row_ptr = &buffer[row * w];
        
        // Send row pixels
        for (uint16_t col = 0; col < w; col++) {
            uint16_t pixel = row_ptr[col];
            uint8_t data[2] = {pixel >> 8, pixel & 0xFF};
            spi_write_data(data, 2);
        }
    }
}

void display_test_pattern(void)
{
    ESP_LOGI(TAG, "Running display test pattern…");

    // 1. Color bars
    const uint16_t colors[] = {
        COLOR_RED, COLOR_GREEN, COLOR_BLUE,
        COLOR_YELLOW, COLOR_CYAN, COLOR_MAGENTA, COLOR_WHITE
    };
    int bar_h = TFT_HEIGHT / 7;
    for (int i = 0; i < 7; i++)
        display_fill_rect(0, i * bar_h, TFT_WIDTH, bar_h, colors[i]);
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 2. Checkerboard
    int sq = 20;
    for (int y = 0; y < TFT_HEIGHT; y += sq)
        for (int x = 0; x < TFT_WIDTH; x += sq)
            display_fill_rect(x, y, sq, sq,
                ((x/sq + y/sq) % 2) ? COLOR_WHITE : COLOR_BLACK);
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 3. Gradient
    for (int y = 0; y < TFT_HEIGHT; y++) {
        uint8_t i = (y * 31) / TFT_HEIGHT;
        uint16_t c = (i << 11) | (i << 6) | i;
        display_fill_rect(0, y, TFT_WIDTH, 1, c);
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
}
