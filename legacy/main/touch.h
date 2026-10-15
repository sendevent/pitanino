#ifndef TOUCH_H
#define TOUCH_H

#include <stdint.h>
#include <stdbool.h>

// Touch panel pin definitions (XPT2046)
#define TOUCH_CS_PIN    8
// Touch shares SPI with display:
// T_CLK  -> GPIO12 (same as TFT_SCLK)
// T_DIN  -> GPIO11 (same as TFT_MOSI)
// T_DO   -> GPIO13 (same as TFT_MISO)
// T_IRQ  -> Not connected

// Touch configuration
#define TOUCH_SPI_CLOCK 2500000  // 2.5 MHz for XPT2046

// Touch thresholds
#define TOUCH_PRESSURE_THRESHOLD 100

typedef struct {
    uint16_t x;
    uint16_t y;
    uint16_t z;  // pressure
    bool touched;
} touch_data_t;

// Function prototypes
bool touch_init(void);
bool touch_read(touch_data_t* data);
void touch_calibrate(void);

#endif // TOUCH_H




