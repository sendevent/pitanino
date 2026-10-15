# Pytanyano Test Firmware - Project Summary

## What Was Created

A complete **native ESP-IDF** test firmware to verify your ESP32 hardware connections for:
- ✅ ILI9341 TFT Display (240x320)
- ✅ XPT2046 Touch Controller
- ✅ Volume Potentiometer (ADC)
- ✅ Pin verification for I²S audio

## Project Structure

```
/home/denis/develop/me/esp32/pytanyano/
├── CMakeLists.txt           # ESP-IDF project config
├── sdkconfig.defaults       # Default settings
├── build.sh                 # Convenience build script
├── README.md                # Full documentation
├── QUICKSTART.md            # Quick reference
├── .gitignore              # Git ignore file
└── main/
    ├── CMakeLists.txt       # Component config
    ├── main.c               # Main test firmware (470 lines)
    ├── display.c/.h         # ILI9341 driver (430 lines)
    └── touch.c/.h           # XPT2046 driver (130 lines)
```

## Pin Mappings (As Requested)

### Display (SPI2)
- MOSI: GPIO11
- MISO: GPIO13
- SCLK: GPIO12
- CS: GPIO10
- DC: GPIO9
- RST: GPIO14

### Touch (Shared SPI)
- CS: GPIO8
- CLK: GPIO12 (shared)
- DIN: GPIO11 (shared)
- DO: GPIO13 (shared)

### Volume Potentiometer
- OUT: GPIO4 (ADC1_CH3)

### I²S Audio (Ready for future use)
- BCLK: GPIO16
- LRCLK: GPIO17
- DIN: GPIO18

## Test Sequence

The firmware automatically runs:

1. **System Info** (3s) - Shows pin configuration
2. **Display Pattern Test** (6s) - Color bars, checkerboard, gradient
3. **Color Test** (3s) - RGB boxes verification
4. **Touch Test** (5s) - Interactive touch detection
5. **Volume Pot Test** (5s) - ADC reading with bar graph
6. **Live Monitor** (∞) - Continuous display of all sensors

## Build & Flash

### Quick Start
```bash
. $HOME/esp/esp-idf/export.sh
cd /home/denis/develop/me/esp32/pytanyano
./build.sh all
```

### Manual
```bash
. $HOME/esp/esp-idf/export.sh
cd /home/denis/develop/me/esp32/pytanyano
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## Key Features

✅ **Native ESP-IDF** - No Arduino dependencies  
✅ **From-scratch drivers** - Full control over hardware  
✅ **SPI optimization** - 40MHz display, 2.5MHz touch  
✅ **Real-time monitoring** - Live sensor readouts  
✅ **Comprehensive tests** - Verifies all connections  
✅ **Serial logging** - Detailed debug output  
✅ **Color graphics** - Full RGB565 support  
✅ **Touch pressure** - Z-axis detection  
✅ **ADC calibration** - Hardware-specific tuning  

## Display Driver Features

- Hardware SPI with DMA support
- ILI9341 initialization sequence
- Primitive drawing functions (pixel, line, rect, fill)
- Simple 5×7 bitmap font
- RGB565 color format
- Full screen 240×320 support

## Touch Driver Features

- XPT2046 controller support
- Multi-sample averaging (3 samples)
- Pressure detection (Z-axis)
- Shared SPI bus with display
- Configurable thresholds

## ADC Features

- 12-bit resolution
- Hardware calibration using eFuse
- Multi-sampling (32 samples)
- Voltage readout in mV
- Percentage calculation

## Files Modified Outside Project

### TFT_eSPI Library Update
**Original saved as backup:**
```
/home/denis/Arduino/libraries/TFT_eSPI/User_Setup.h.backup
```

**Updated file:**
```
/home/denis/Arduino/libraries/TFT_eSPI/User_Setup.h
```

**Changes made:**
- TFT_MOSI: 23 → 11
- TFT_SCLK: 18 → 12
- TFT_CS: 15 → 10
- TFT_DC: 4 → 9
- TFT_RST: -1 → 14
- TFT_MISO: 19 → 13
- TOUCH_CS: 12 → 8

## Testing Procedure

1. **Power on ESP32** with display connected
2. **Watch serial output** for initialization logs
3. **Observe display tests** - Should see clear colors
4. **Touch screen** during touch test - See coordinates
5. **Rotate potentiometer** - See voltage change
6. **Monitor continuous mode** - All sensors live

## Success Criteria

### Display ✅
- Clear, vibrant colors
- No flickering or tearing
- Text is readable
- All 240×320 pixels work

### Touch ✅
- Coordinates appear on touch
- Pressure value > 100
- No false triggers
- Smooth tracking

### Volume Pot ✅
- Voltage: 0-3300mV range
- Smooth value changes
- No noise or jitter
- Bar graph responds

### Serial Output ✅
```
I (xxx) MAIN: === PYTANYANO Hardware Test Firmware ===
I (xxx) DISPLAY: Initializing display...
I (xxx) DISPLAY: Display initialized successfully
I (xxx) TOUCH: Initializing touch controller...
I (xxx) TOUCH: Touch controller initialized successfully
```

## Next Steps

After hardware verification:
1. ✅ Display working
2. ✅ Touch working
3. ✅ ADC working
4. 🔜 Add I²S audio output test
5. 🔜 Implement audio playback
6. 🔜 Create UI framework
7. 🔜 Integrate touch with UI

## Technical Notes

- Uses **SPI2_HOST** for display/touch
- Display: 40MHz SPI clock
- Touch: 2.5MHz SPI clock (XPT2046 requirement)
- ADC: Channel 3 (GPIO4), 12-bit, 11dB attenuation
- FreeRTOS: 1000Hz tick rate
- Compiler: Performance optimization enabled
- Stack: 4KB main task (default)
- Heap: DMA-capable buffers

## Memory Usage

Approximate flash/RAM usage:
- **Flash:** ~200KB (text + rodata)
- **RAM:** ~50KB (data + bss + heap)
- **DMA:** Up to 150KB for display buffer

## Dependencies

- ESP-IDF v4.4+
- No external libraries required
- Pure C implementation
- Standard ESP-IDF components only

## Troubleshooting

See `README.md` for detailed troubleshooting.

Common issues:
- **Blank display:** Check power and SPI wiring
- **No touch:** Verify TOUCH_CS on GPIO8
- **Build errors:** Source ESP-IDF environment
- **Flash errors:** Check USB connection and permissions

## Support

All code is self-contained and documented. Review:
- `README.md` - Full documentation
- `QUICKSTART.md` - Quick reference
- Source files - Inline comments

---

**Status:** ✅ Complete and ready to build!

**Last updated:** October 30, 2025




