#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdint.h>
#include <stdbool.h>

// Pin definitions for ILI9341 display
#define TFT_MOSI_PIN    11
#define TFT_MISO_PIN    13
#define TFT_SCLK_PIN    12
#define TFT_CS_PIN      10
#define TFT_DC_PIN      9
#define TFT_RST_PIN     14

// Display dimensions
#define TFT_WIDTH       240
#define TFT_HEIGHT      320

// SPI Configuration
#define TFT_SPI_HOST    SPI2_HOST
#define TFT_SPI_CLOCK   80000000  // 80 MHz

// Color definitions (RGB565 format)
#define COLOR_BLACK     0x0000
#define COLOR_WHITE     0xFFFF
#define COLOR_RED       0xF800
#define COLOR_GREEN     0x07E0
#define COLOR_BLUE      0x001F
#define COLOR_YELLOW    0xFFE0
#define COLOR_CYAN      0x07FF
#define COLOR_MAGENTA   0xF81F
#define COLOR_ORANGE    0xFD20
#define COLOR_PURPLE    0x8010

// Function prototypes
bool display_init(void);
void display_fill_screen(uint16_t color);
void display_draw_pixel(uint16_t x, uint16_t y, uint16_t color);
void display_draw_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void display_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void display_draw_line(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint16_t color);
void display_draw_circle(uint16_t x0, uint16_t y0, uint16_t r, uint16_t color);
void display_fill_circle(uint16_t x0, uint16_t y0, uint16_t r, uint16_t color);
void display_print_text(uint16_t x, uint16_t y, const char* text, uint16_t color, uint16_t bg_color, uint8_t size);
void display_test_pattern(void);
void display_flush_buffer(uint16_t *buffer, uint16_t x, uint16_t y, uint16_t w, uint16_t h);

#endif // DISPLAY_H


