// XPT2046 touch controller (shares SPI2 with the display; call lcd_init first).
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "touch_cal.h"

#define TOUCH_W 320
#define TOUCH_H 240

esp_err_t touch_init(void);
// The controller answered at start: its temperature sensor read back a plausible value,
// which needs T_CS and the T_CLK, T_DIN, T_DO lines (the panel itself is not tested)
bool touch_answers(void);
void touch_set_calibration(const touch_cal_t *cal);
const touch_cal_t *touch_calibration(void);
// Screen coordinates of the current touch; false when not touched or reading is bad
bool touch_read(int *x, int *y);
// Raw 12-bit readings, for calibration
bool touch_read_raw(uint16_t *x, uint16_t *y);
// A check of the panel past the controller (the start-up screen's touch line): the T_IRQ
// line's level (0 = pressed) and the pressure reading, read whatever T_IRQ says; a press
// with a low pressure and no IRQ, or the reverse, points at the wire that's off
void touch_probe(int *irq, uint16_t *z1);
