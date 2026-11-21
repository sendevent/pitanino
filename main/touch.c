// XPT2046 resistive touch controller on the display's SPI bus (own CS, slow clock).
//
// The panel's T_IRQ line goes low while touched, so the controller is only read
// then. Readings are averaged and sanity-checked: a broken T_DO wire reads as all
// ones (8191 in the old firmware), which must count as "not touched".
// Only called from the GUI task, so the shared SPI bus needs no extra locking.

#include <stdlib.h>
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"

#include "config.h"
#include "touch.h"

static const char *TAG = "TOUCH";

#define TOUCH_SPI_HZ   (2 * 1000 * 1000)
#define CMD_X          0xD0      // 12-bit, differential, X position
#define CMD_Y          0x90
#define CMD_Z1         0xB0
#define SAMPLES        5
#define RAW_MIN        100       // readings outside this range are noise / wiring faults
#define RAW_MAX        4000
#define Z_MIN          80        // minimum pressure
#define CMD_TEMP0      0x87      // temperature diode; reference on (and T_IRQ off) until the next command

// Raw corners for landscape (rotation matching lcd.c): a guess until the panel is
// calibrated (Settings > Touch), then the stored calibration replaces it. The
// directions are this panel's (checked on the spare board with tools/selftest: both
// axes run against the raw readings)
static touch_cal_t s_cal = {.x_min = 300, .x_max = 3800, .y_min = 300, .y_max = 3800, .swap_xy = true,
                            .invert_x = true, .invert_y = true};

static spi_device_handle_t s_dev;
static bool s_ok, s_answers;

static int cmp_u16(const void *a, const void *b);

static uint16_t read12(uint8_t cmd)
{
    uint8_t tx[3] = {cmd, 0, 0}, rx[3] = {0};
    spi_transaction_t t = {.length = 24, .tx_buffer = tx, .rx_buffer = rx};
    if (spi_device_polling_transmit(s_dev, &t) != ESP_OK) return 0xFFFF;
    return (uint16_t)(((rx[1] << 8) | rx[2]) >> 3) & 0x0FFF;
}

esp_err_t touch_init(void)
{
    gpio_config_t irq = {.pin_bit_mask = 1ULL << PIN_TOUCH_IRQ, .mode = GPIO_MODE_INPUT, .pull_up_en = 1};
    gpio_config(&irq);
    spi_device_interface_config_t dev = {
        .clock_speed_hz = TOUCH_SPI_HZ,
        .mode = 0,
        .spics_io_num = PIN_TOUCH_CS,
        .queue_size = 1,
    };
    esp_err_t err = spi_bus_add_device(SPI2_HOST, &dev, &s_dev);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "add device: %s", esp_err_to_name(err));
        return err;
    }
    s_ok = true;

    // The diode reads about 0.6 V: a few hundred to ~1500 counts, whatever reference the
    // module uses; all zeros or all ones = nobody answers
    uint16_t v[5];
    read12(CMD_TEMP0);
    for (int i = 0; i < 5; i++) v[i] = read12(CMD_TEMP0);
    read12(CMD_X);                     // power-down mode again: T_IRQ back on
    qsort(v, 5, sizeof(v[0]), cmp_u16);
    s_answers = v[2] > 200 && v[2] < 1800;
    if (s_answers) ESP_LOGI(TAG, "controller answers (temperature reading %u)", v[2]);
    else ESP_LOGE(TAG, "controller does not answer (temperature reading %u)", v[2]);
    return ESP_OK;
}

bool touch_answers(void)
{
    return s_answers;
}

void touch_set_calibration(const touch_cal_t *cal)
{
    s_cal = *cal;
}

const touch_cal_t *touch_calibration(void)
{
    return &s_cal;
}

static int cmp_u16(const void *a, const void *b)
{
    return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

static bool sample(uint8_t cmd, uint16_t *out)
{
    uint16_t v[SAMPLES];
    for (int i = 0; i < SAMPLES; i++) {
        v[i] = read12(cmd);
        if (v[i] < RAW_MIN || v[i] > RAW_MAX) return false;
    }
    qsort(v, SAMPLES, sizeof(v[0]), cmp_u16);
    if (v[SAMPLES - 1] - v[0] > 300) return false;   // finger still moving / bouncing
    *out = v[SAMPLES / 2];
    return true;
}

bool touch_read_raw(uint16_t *x, uint16_t *y)
{
    if (!s_ok || gpio_get_level(PIN_TOUCH_IRQ) != 0) return false;
    if (read12(CMD_Z1) < Z_MIN) return false;
    return sample(CMD_X, x) && sample(CMD_Y, y);
}

void touch_probe(int *irq, uint16_t *z1)
{
    *irq = s_ok ? gpio_get_level(PIN_TOUCH_IRQ) : 1;
    *z1 = s_ok ? read12(CMD_Z1) : 0;
}

bool touch_read(int *x, int *y)
{
    uint16_t rx, ry;
    if (!touch_read_raw(&rx, &ry)) return false;
    touch_cal_map(&s_cal, rx, ry, TOUCH_W, TOUCH_H, x, y);
    return true;
}
