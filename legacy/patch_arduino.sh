#!/bin/bash
# Patch Arduino-ESP32 to fix LITTLEFS issue

ARDUINO_FILE="managed_components/espressif__arduino-esp32/cores/esp32/chip-debug-report.cpp"

if [ -f "$ARDUINO_FILE" ]; then
    echo "Patching $ARDUINO_FILE..."
    
    # Comment out the LITTLEFS case that doesn't exist in ESP-IDF 5.1.2
    sed -i 's/case ESP_PARTITION_SUBTYPE_DATA_LITTLEFS:/\/\/ case ESP_PARTITION_SUBTYPE_DATA_LITTLEFS:/g' "$ARDUINO_FILE"
    sed -i 's/chip_report_printf("LITTLEFS");/\/\/ chip_report_printf("LITTLEFS");/g' "$ARDUINO_FILE"
    
    echo "Patch applied successfully!"
else
    echo "Arduino component not found. Run 'idf.py reconfigure' first."
fi
