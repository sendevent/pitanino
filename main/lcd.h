// Minimal ILI9341 driver: landscape 320x240, filled rectangles, pixel blocks (for LVGL)
// and scaled 5x7 text (boot messages). The SPI2 bus is shared with the touch controller.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define LCD_W 320
#define LCD_H 240

// RGB565
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

esp_err_t lcd_init(void);
// The panel answered with its ID at start (an ILI9341 sends 00 93 41), read back
// slowly before the fast bus is set up: CS, DC, SCK, MOSI and MISO all work
bool lcd_id_ok(void);
void lcd_fill_rect(int x, int y, int w, int h, uint16_t color);
// Copy a block of big-endian RGB565 pixels (DMA-capable memory) to the screen
void lcd_draw_rgb565(int x, int y, int w, int h, const uint16_t *px);
// The same as one background transfer (at most one LVGL draw buffer): px must stay
// untouched until lcd_wait() returns. Any other drawing waits for it first.
void lcd_draw_rgb565_start(int x, int y, int w, int h, const uint16_t *px);
void lcd_wait(void);

// Draws text with a solid background; returns the width drawn in pixels
int lcd_text(int x, int y, const char *s, uint16_t fg, uint16_t bg, int scale);
int lcd_text_width(const char *s, int scale);
