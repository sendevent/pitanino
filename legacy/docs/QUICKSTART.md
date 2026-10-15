# Quick Start Guide - Display Test

## Setup (First Time Only)

```bash
# 1. Setup ESP-IDF environment
. $HOME/esp/esp-idf/export.sh

# 2. Navigate to project
cd /home/denis/develop/me/esp32/pytanyano
```

## Build and Flash

### Option 1: Using the build script (Easiest)
```bash
# Build, flash, and monitor in one command
./build.sh all

# Or individual commands:
./build.sh build          # Build only
./build.sh flash          # Flash only
./build.sh monitor        # Monitor only
```

### Option 2: Using idf.py directly
```bash
# Build
idf.py build

# Flash and monitor
idf.py -p /dev/ttyUSB0 flash monitor
```

## What to Expect

The firmware will:
1. Initialize the ILI9341 display
2. Show **static information** at the top:
   - Title: "PYTANYANO DISPLAY TEST"
   - Display type: ILI9341
   - Resolution: 240x320
   - Pin configuration (MOSI, MISO, SCLK, CS, DC, RST)
   - Status: "DISPLAY OK" in green box
3. **Color cycling at the bottom** (changes every 1 second):
   - RED → GREEN → BLUE → YELLOW → (repeat)
   - Color name displayed in large text

The text information **does NOT get overwritten** - only the bottom color section changes!

## Display Layout

```
┌─────────────────────────────┐
│ PYTANYANO DISPLAY TEST      │  ← Static header
├─────────────────────────────┤
│ Display: ILI9341            │
│ Resolution: 240x320         │
│                             │
│ Pin Configuration:          │  ← Static text
│ MOSI: GPIO11                │    (never changes)
│ MISO: GPIO13                │
│ SCLK: GPIO12                │
│ CS:   GPIO10                │
│ DC:   GPIO9                 │
│ RST:  GPIO14                │
│                             │
│ [  DISPLAY OK  ]            │  ← Static status
├─────────────────────────────┤
│                             │
│        RED/GREEN/           │  ← Cycling colors
│        BLUE/YELLOW          │    (1 sec each)
│                             │
└─────────────────────────────┘
```

## Pin Quick Reference

```
Display:  MOSI=11, MISO=13, SCLK=12, CS=10, DC=9, RST=14
Power:    VCC=3V3, GND=GND, LED+=3V3/5V
```

## Serial Monitor Output

You'll see in the terminal:
```
I (xxx) MAIN: === PYTANYANO Display Test Firmware ===
I (xxx) MAIN: === PIN CONFIGURATION ===
I (xxx) MAIN: TFT_MOSI    GPIO11  Display SPI MOSI
I (xxx) MAIN: TFT_MISO    GPIO13  Display SPI MISO
...
I (xxx) DISPLAY: Initializing display...
I (xxx) DISPLAY: Display initialized successfully
I (xxx) MAIN: Starting color cycling test...
I (xxx) MAIN: Cycling to: RED
I (xxx) MAIN: Cycling to: GREEN
I (xxx) MAIN: Cycling to: BLUE
I (xxx) MAIN: Cycling to: YELLOW
```

## Troubleshooting One-Liners

```bash
# Wrong serial port? Try:
ls /dev/tty* | grep -E "(USB|ACM)"

# Permission denied? Run:
sudo usermod -a -G dialout $USER
# Then log out and back in

# Build issues? Clean and retry:
./build.sh clean && ./build.sh build

# Need different port?
SERIAL_PORT=/dev/ttyACM0 ./build.sh flash-monitor
```

## Success Indicators

✅ **Display works:** You see colored text and cycling colors  
✅ **Wiring correct:** All pins display correctly, no corruption  
✅ **SPI working:** Color changes are smooth, no flickering  

## Serial Monitor Controls

- `Ctrl+]` - Exit monitor
- `Ctrl+T` `Ctrl+R` - Reset ESP32
- `Ctrl+T` `Ctrl+H` - Help

## What This Tests

- ✅ **SPI Communication** - All 6 display pins
- ✅ **Display Controller** - ILI9341 initialization
- ✅ **Graphics Output** - Text rendering, rectangles, fills
- ✅ **Color Output** - RGB565 color format
- ✅ **Timing** - 1 second delays work correctly
