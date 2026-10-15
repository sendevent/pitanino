idf_component_register(
    SRCS "main.c" "usb_midi_host.c" "synth.c" "audio_out.c" "lcd.c" "ui.c" "net_log.c" "bench.c" "piano.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES usb esp_driver_i2s esp_driver_spi esp_driver_gpio esp_adc
                 esp_wifi esp_netif esp_event nvs_flash lwip esp_http_server app_update esp_timer esp_partition esp_psram
)
