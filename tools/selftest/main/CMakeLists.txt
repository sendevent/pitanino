# The display driver and the pin map are the instrument's own (main/)
idf_component_register(
    SRCS "selftest.c" "../../../main/lcd.c"
    INCLUDE_DIRS "." "../../../main"
    PRIV_REQUIRES esp_driver_spi esp_driver_gpio esp_driver_i2s esp_driver_tsens esp_adc esp_timer
                 esp_wifi esp_netif esp_event esp_psram esp_partition spi_flash touch_cal
)
