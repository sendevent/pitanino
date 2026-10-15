#include "touch.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "TOUCH";
static spi_device_handle_t touch_spi;

// XPT2046 commands
#define XPT2046_CMD_X   0xD0
#define XPT2046_CMD_Y   0x90
#define XPT2046_CMD_Z1  0xB0
#define XPT2046_CMD_Z2  0xC0

static uint16_t touch_spi_read(uint8_t cmd) {
    uint8_t tx_data[3] = {cmd, 0x00, 0x00};
    uint8_t rx_data[3] = {0};
    
    spi_transaction_t t = {
        .length = 24,
        .tx_buffer = tx_data,
        .rx_buffer = rx_data,
    };
    
    esp_err_t ret = spi_device_polling_transmit(touch_spi, &t);
    if (ret != ESP_OK) {
        return 0;
    }
    
    return ((rx_data[1] << 8) | rx_data[2]) >> 3;
}

bool touch_init(void) {
    ESP_LOGI(TAG, "Initializing touch controller...");
    
    // Note: SPI bus is already initialized by display
    // We just need to add the touch device to the same bus
    
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = TOUCH_SPI_CLOCK,
        .mode = 0,
        .spics_io_num = TOUCH_CS_PIN,
        .queue_size = 1,
        .pre_cb = NULL,
    };
    
    esp_err_t ret = spi_bus_add_device(SPI2_HOST, &devcfg, &touch_spi);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add touch SPI device: %s", esp_err_to_name(ret));
        return false;
    }
    
    ESP_LOGI(TAG, "Touch controller initialized successfully");
    return true;
}

bool touch_read(touch_data_t* data) {
    if (!data) return false;
    
    // Read touch coordinates multiple times and average
    uint16_t x_sum = 0, y_sum = 0;
    int samples = 0;
    const int max_samples = 3;
    
    for (int i = 0; i < max_samples; i++) {
        uint16_t x = touch_spi_read(XPT2046_CMD_X);
        uint16_t y = touch_spi_read(XPT2046_CMD_Y);
        
        if (x > 0 && y > 0) {
            x_sum += x;
            y_sum += y;
            samples++;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    
    if (samples == 0) {
        data->touched = false;
        data->x = 0;
        data->y = 0;
        data->z = 0;
        return false;
    }
    
    // Average the samples
    data->x = x_sum / samples;
    data->y = y_sum / samples;
    
    // Read pressure (z)
    uint16_t z1 = touch_spi_read(XPT2046_CMD_Z1);
    uint16_t z2 = touch_spi_read(XPT2046_CMD_Z2);
    
    // Calculate pressure
    if (z1 > 0) {
        data->z = 4095 - (z2 - z1);
    } else {
        data->z = 0;
    }
    
    data->touched = (data->z > TOUCH_PRESSURE_THRESHOLD);
    
    return data->touched;
}

void touch_calibrate(void) {
    ESP_LOGI(TAG, "Touch calibration - please touch corners when prompted");
    // Placeholder for calibration routine
    // In a full implementation, you would:
    // 1. Display calibration points
    // 2. Read touch positions
    // 3. Calculate transformation matrix
}




