# ESP32-S3 Target Configuration

## Hardware Detected

Your board is **ESP32-S3**, not ESP32.

## Changes Made

Updated `sdkconfig.defaults`:
```
CONFIG_IDF_TARGET="esp32s3"
```

## Build Instructions

The build directory has been cleaned. Now rebuild for ESP32-S3:

```bash
cd /home/denis/develop/me/esp32/pytanyano

# Source ESP-IDF environment
. $HOME/esp/esp-idf/export.sh

# Build for ESP32-S3
idf.py build

# Flash and monitor
idf.py -p /dev/ttyACM0 flash monitor
```

Or use the build script:
```bash
./build.sh all
```

## ESP32-S3 vs ESP32 Differences

The code is compatible with both, but ESP32-S3 has:
- ✅ Better performance (dual-core Xtensa LX7 @ 240MHz)
- ✅ More GPIO pins
- ✅ Better USB support (native USB)
- ✅ More RAM (SRAM + optional PSRAM)
- ✅ Same SPI peripheral interface

## Pin Configuration

Your pin configuration is compatible with ESP32-S3:
- GPIO 8-14, 16-18 are all valid on ESP32-S3
- SPI2_HOST works the same way
- No changes needed to pin assignments

The firmware will work identically on ESP32-S3!


