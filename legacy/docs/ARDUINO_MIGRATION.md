# Arduino as ESP-IDF Component Migration

## What Changed

Migrated from custom native ESP-IDF display driver to **TFT_eSPI library via Arduino-ESP32 component**.

## New Architecture

```
ESP-IDF Project
├── Arduino-ESP32 (component from registry)
├── TFT_eSPI (Arduino library from /home/denis/Arduino/libraries/)
└── main.cpp (our code using TFT_eSPI)
```

## Benefits

✅ **Mature TFT_eSPI library** - Battle-tested, no artifacts  
✅ **Hardware acceleration** - Built-in optimizations  
✅ **Still ESP-IDF** - Uses `idf.py` build system  
✅ **Your pin config** - Uses existing User_Setup.h  
✅ **Instant rendering** - TFT_eSPI handles buffering efficiently  

## File Changes

### Added
- `main/idf_component.yml` - Declares Arduino dependency
- `main/main.cpp` - C++ code using TFT_eSPI (was main.c)
- `components/tft_espi/` - Wrapper component for TFT_eSPI library

### Modified
- `main/CMakeLists.txt` - Now uses C++ and requires arduino-esp32
- `sdkconfig.defaults` - Added Arduino configuration

### Kept (Not Used)
- `main/display.c/h` - Custom driver (kept for reference)
- `main/touch.c/h` - Custom touch driver (kept for reference)

## Pin Configuration

TFT_eSPI uses your existing pin configuration from:
```
/home/denis/Arduino/libraries/TFT_eSPI/User_Setup.h
```

Current settings:
- MOSI: GPIO11
- MISO: GPIO13
- SCLK: GPIO12
- CS: GPIO10
- DC: GPIO9
- RST: GPIO14
- Touch CS: GPIO8

## Build Instructions

```bash
cd /home/denis/develop/me/esp32/pytanyano

# Clean build (first time only)
rm -rf build sdkconfig

# Build (will download Arduino component automatically)
./build.sh build

# Flash
./build.sh flash monitor
```

## First Build Notes

- **Takes longer**: Arduino component download (~2-3 minutes first time)
- **Larger binary**: ~500KB additional flash usage for Arduino framework
- **Component manager**: Will download `espressif/arduino-esp32` automatically

## Code Comparison

### Old (Native ESP-IDF)
```c
display_init();
display_fill_screen(COLOR_WHITE);
display_fill_circle(120, 160, 80, COLOR_BLACK);
```

### New (TFT_eSPI)
```cpp
tft.init();
tft.fillScreen(TFT_WHITE);
tft.fillCircle(120, 160, 80, TFT_BLACK);
```

## Features Available

With TFT_eSPI you now have access to:
- `fillScreen()` - Fast full-screen fills
- `fillCircle()`, `drawCircle()` - Optimized circle drawing
- `fillRect()`, `drawRect()` - Rectangle functions
- `drawLine()` - Line drawing
- `setTextColor()`, `drawString()` - Advanced text rendering
- `pushImage()` - Image display with DMA
- `startWrite()`, `endWrite()` - Transaction batching
- **Sprites** - Offscreen rendering for flicker-free updates
- **Button** library - Touch-responsive UI elements

## Troubleshooting

### Build fails with "arduino-esp32 not found"
```bash
# Ensure component manager is enabled
export IDF_COMPONENT_MANAGER=1
```

### Wrong colors/artifacts
- Check User_Setup.h pin definitions match hardware
- Verify SPI_FREQUENCY setting (currently 27MHz in User_Setup.h)

### "Multiple definition" errors
- Ensure only main.cpp is compiled (not main.c)
- Check no duplicate display drivers are linked

## Performance

TFT_eSPI is **highly optimized**:
- DMA transfers for large fills
- 16-bit writes instead of 8-bit
- Transaction batching
- Sprite support for zero-flicker animations

Expected rendering speed at 27MHz SPI:
- Full screen fill: ~50ms
- Circle draw: ~10ms  
- No visible line-by-line artifacts

## Reverting to Native Driver

If needed, revert by:
```bash
git checkout main/CMakeLists.txt main/main.c
rm main/main.cpp main/idf_component.yml
rm -rf components/tft_espi
```

## Next Steps

Now that TFT_eSPI works:
1. Add touch input using TFT_eSPI touch functions
2. Create UI with buttons and text
3. Add sprites for smooth animations
4. Integrate I2S audio playback


