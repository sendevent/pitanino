# Pytanyano Hardware Test Firmware

ESP32-based hardware test firmware for display, touch panel, and peripheral verification.

## Hardware Configuration

### Display (ILI9341 via SPI)
| Signal    | ESP32 GPIO | Description          |
|-----------|------------|----------------------|
| TFT_MOSI  | GPIO11     | SPI MOSI             |
| TFT_MISO  | GPIO13     | SPI MISO             |
| TFT_SCLK  | GPIO12     | SPI Clock            |
| TFT_CS    | GPIO10     | Chip Select          |
| TFT_DC    | GPIO9      | Data/Command         |
| TFT_RST   | GPIO14     | Reset                |
| TFT_VCC   | 3V3        | Power                |
| TFT_GND   | GND        | Ground               |
| TFT_LED+  | 3V3/5V     | Backlight            |

### Touch Panel (XPT2046)
| Signal    | ESP32 GPIO | Description          |
|-----------|------------|----------------------|
| TOUCH_CS  | GPIO8      | Chip Select          |
| T_CLK     | GPIO12     | SPI Clock (shared)   |
| T_DIN     | GPIO11     | SPI MOSI (shared)    |
| T_DO      | GPIO13     | SPI MISO (shared)    |
| T_IRQ     | N/C        | Interrupt (optional) |

### Volume Potentiometer
| Signal    | ESP32 GPIO | Description          |
|-----------|------------|----------------------|
| POT_OUT   | GPIO4      | ADC1_CH3             |
| POT_VCC   | 3V3        | Power                |
| POT_GND   | GND        | Ground               |

### I²S Audio (MAX98357A)
| Signal    | ESP32 GPIO | Description          |
|-----------|------------|----------------------|
| BCLK      | GPIO16     | Bit Clock            |
| LRCLK     | GPIO17     | LR Clock             |
| DIN       | GPIO18     | Data Input           |
| VIN       | 5V         | Power                |
| GND       | GND        | Ground               |
| SD_MODE   | 5V         | Shutdown (tied high) |

**Note:** Left amp LRC → GND, Right amp LRC → 3V3/float

### Power
- **Input:** 5V via barrel jack
- **ESP32 VIN:** 5V
- **3V3 Rail:** ESP32 onboard regulator
- **Common Ground:** All GND tied together

## Project Structure

```
pytanyano/
├── CMakeLists.txt           # Top-level CMake configuration
├── sdkconfig.defaults       # Default ESP-IDF configuration
├── main/
│   ├── CMakeLists.txt       # Main component CMake
│   ├── main.c               # Main application entry point
│   ├── display.h/c          # ILI9341 display driver
│   └── touch.h/c            # XPT2046 touch controller driver
└── README.md                # This file
```

## Prerequisites

1. **ESP-IDF v4.4 or later**
   ```bash
   # Install ESP-IDF if not already installed
   mkdir -p ~/esp
   cd ~/esp
   git clone --recursive https://github.com/espressif/esp-idf.git
   cd esp-idf
   ./install.sh esp32
   . ./export.sh
   ```

2. **USB-to-Serial driver** for your ESP32 board

3. **Python 3.7+** (required by ESP-IDF)

## Building the Firmware

1. **Set up ESP-IDF environment:**
   ```bash
   . $HOME/esp/esp-idf/export.sh
   ```
   Or if you have ESP-IDF installed elsewhere:
   ```bash
   . /path/to/esp-idf/export.sh
   ```

2. **Navigate to project directory:**
   ```bash
   cd /home/denis/develop/me/esp32/pytanyano
   ```

3. **Configure the project (optional):**
   ```bash
   idf.py menuconfig
   ```
   The defaults in `sdkconfig.defaults` should work for most cases.

4. **Build the firmware:**
   ```bash
   idf.py build
   ```

## Flashing to ESP32

1. **Connect ESP32 via USB**

2. **Identify the serial port:**
   ```bash
   ls /dev/ttyUSB*
   # or
   ls /dev/ttyACM*
   ```
   Typically `/dev/ttyUSB0` or `/dev/ttyACM0`

3. **Flash the firmware:**
   ```bash
   idf.py -p /dev/ttyUSB0 flash
   ```
   Replace `/dev/ttyUSB0` with your actual port.

4. **Flash and monitor in one command:**
   ```bash
   idf.py -p /dev/ttyUSB0 flash monitor
   ```

## Monitoring Serial Output

To view serial output and logs:

```bash
idf.py -p /dev/ttyUSB0 monitor
```

Press `Ctrl+]` to exit the monitor.

## Quick Start (All-in-one)

```bash
# Setup environment and build
. $HOME/esp/esp-idf/export.sh
cd /home/denis/develop/me/esp32/pytanyano
idf.py build

# Flash and monitor
idf.py -p /dev/ttyUSB0 flash monitor
```

## Test Sequence

The firmware runs the following tests automatically on boot:

1. **System Information Display**
   - Shows pin configuration
   - Display resolution
   - I²S audio pins
   - 3 seconds

2. **Display Pattern Test**
   - Color bars (red, green, blue, yellow, cyan, magenta, white)
   - Checkerboard pattern
   - Gradient test
   - 2 seconds each

3. **Color Box Test**
   - Six colored boxes with labels
   - Verifies RGB color output
   - 3 seconds

4. **Touch Panel Test**
   - Prompts to touch screen
   - Displays touch coordinates and pressure
   - 5 seconds

5. **Volume Potentiometer Test**
   - Reads ADC from GPIO4
   - Displays voltage and percentage
   - Shows bar graph
   - 5 seconds

6. **Continuous Monitor Mode**
   - Live display of:
     - Volume level (percentage and bar)
     - Touch status (coordinates when touched)
     - System heap memory
     - Pin status indicator
   - Updates continuously at 10Hz

## Expected Results

### Display Test
- **PASS:** Clear, crisp colors with no flickering
- **FAIL:** Blank screen, corrupted graphics, wrong colors

### Touch Test
- **PASS:** Touch coordinates appear when screen is touched
- **FAIL:** No response to touch, erratic readings

### Volume Pot Test
- **PASS:** Voltage changes from ~0mV to ~3300mV when pot is rotated
- **FAIL:** Fixed reading, no response to rotation

## Troubleshooting

### Display Not Working
1. Check power connections (3V3 to VCC, GND to GND)
2. Verify SPI wiring (MOSI=11, MISO=13, SCLK=12)
3. Check CS=10, DC=9, RST=14 connections
4. Verify backlight is powered (LED+ to 3V3 or 5V)

### Touch Not Responding
1. Check TOUCH_CS connected to GPIO8
2. Verify touch shares SPI bus with display
3. Touch IRQ can be left unconnected

### Volume Pot Issues
1. Verify POT_OUT connected to GPIO4
2. Check 3V3 power to potentiometer
3. Ensure good ground connection

### Build Errors
```bash
# Clean and rebuild
idf.py fullclean
idf.py build
```

### Flash Errors
```bash
# Try slower baud rate
idf.py -p /dev/ttyUSB0 -b 115200 flash

# Hold BOOT button during "Connecting..." message
```

### Permission Denied on Linux
```bash
# Add user to dialout group
sudo usermod -a -G dialout $USER
# Log out and back in for changes to take effect
```

## Serial Monitor Commands

While in monitor mode (`idf.py monitor`):
- `Ctrl+]` - Exit monitor
- `Ctrl+T` + `Ctrl+H` - Show help
- `Ctrl+T` + `Ctrl+R` - Reset ESP32
- `Ctrl+T` + `Ctrl+Y` - Toggle log output

## Pin Usage Summary

| GPIO | Function              | Direction |
|------|-----------------------|-----------|
| 4    | ADC (Volume Pot)      | Input     |
| 8    | Touch CS              | Output    |
| 9    | Display DC            | Output    |
| 10   | Display CS            | Output    |
| 11   | SPI MOSI              | Output    |
| 12   | SPI SCLK              | Output    |
| 13   | SPI MISO              | Input     |
| 14   | Display RST           | Output    |
| 16   | I²S BCLK              | Output    |
| 17   | I²S LRCLK             | Output    |
| 18   | I²S DIN               | Output    |

## TFT_eSPI Library Note

The TFT_eSPI Arduino library configuration has been updated at:
```
/home/denis/Arduino/libraries/TFT_eSPI/User_Setup.h
```

**Backup saved as:** `User_Setup.h.backup`

If you need to use the library with Arduino IDE, the pins are already configured correctly.

## Native ESP-IDF Implementation

This project uses **native ESP-IDF** (not Arduino framework or PlatformIO). The display driver is implemented from scratch using ESP-IDF's SPI master driver API for maximum performance and control.

## Next Steps

After verifying all hardware works:
1. Add I²S audio output test
2. Implement audio playback
3. Add UI for audio controls
4. Integrate touch with UI elements

## License

This is a hardware test/bringup firmware. Modify as needed for your project.

## Author

Created for the Pytanyano ESP32 audio project.




