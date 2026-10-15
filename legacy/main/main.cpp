#include <Arduino.h>
#include <TFT_eSPI.h>
#include <math.h>

extern "C" {
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "driver/adc.h"
#include "esp_adc_cal.h"
#include "esp_log.h"
}

static const char* TAG = "MAIN";

// TFT_eSPI instance
TFT_eSPI tft = TFT_eSPI();

// I2S audio handle
i2s_chan_handle_t i2s_tx_handle = NULL;

// Volume control (from potentiometer)
#define VOLUME_POT_PIN 4  // GPIO4 = ADC1_CH3
volatile int current_volume_amplitude = 3000;  // Default moderate volume

// Touch interrupt handling
#define TOUCH_IRQ_PIN 7
volatile bool touch_interrupt_triggered = false;
volatile uint32_t touch_interrupt_count = 0;

// Touch interrupt handler
void IRAM_ATTR touch_isr_handler(void* arg) {
    touch_interrupt_triggered = true;
    touch_interrupt_count++;
}

// Test pattern enumeration
enum TestPattern {
    PATTERN_HALLOWEEN = 0,  // Halloween pumpkin - perfect for tonight!
    PATTERN_TOUCH_TEST,
    PATTERN_AUDIO_TEST,     // NEW: Audio/I2S test with tones
    PATTERN_COLORS,
    PATTERN_GRADIENTS,
    PATTERN_SHAPES,
    PATTERN_TEXT_FONTS,
    PATTERN_CHECKERBOARD,
    PATTERN_STRIPES,
    PATTERN_LINES,
    PATTERN_CIRCLES,
    PATTERN_GLOBE,
    PATTERN_COUNT  // Must be last
};

static TestPattern current_pattern = PATTERN_AUDIO_TEST;  // Start with audio test (touch doesn't work)
static uint8_t screen_rotation = 3;  // 0, 1, 2, 3 = 0°, 90°CW, 180°, 270°CW (90°CCW)

// Pin configuration info
typedef struct {
    const char* name;
    int gpio_num;
    const char* function;
} pin_info_t;

static const pin_info_t pin_list[] = {
    {"TFT_MOSI", 11, "Display SPI MOSI"},
    {"TFT_MISO", 13, "Display SPI MISO"},
    {"TFT_SCLK", 12, "Display SPI Clock"},
    {"TFT_CS",   10, "Display Chip Select"},
    {"TFT_DC",    9, "Display Data/Command"},
    {"TFT_RST",  14, "Display Reset"},
    {"TOUCH_CS",  8, "Touch Chip Select"},
    {"POT_OUT",   4, "Volume Potentiometer"},
    {"L_BCLK",   16, "I2S Bit Clock"},
    {"L_LRCLK",  17, "I2S LR Clock"},
    {"L_DIN",    18, "I2S Data In"},
};

static void print_pin_configuration(void) {
    ESP_LOGI(TAG, "=== PIN CONFIGURATION ===");
    for (int i = 0; i < sizeof(pin_list) / sizeof(pin_list[0]); i++) {
        ESP_LOGI(TAG, "%-12s GPIO%-2d  %s", 
                 pin_list[i].name, 
                 pin_list[i].gpio_num, 
                 pin_list[i].function);
    }
    ESP_LOGI(TAG, "========================");
}

// Test Pattern 0: Halloween Pumpkin with Flickering Candle
static void draw_halloween_pumpkin(void) {
    static bool initialized = false;
    static float flicker = 0;
    static int flicker_dir = 1;
    static int frame_count = 0;
    static int last_glow = 0;
    
    // Evil red eyes random flash with gradient transition
    static unsigned long next_evil_flash = 0;
    static unsigned long evil_flash_start = 0;
    static bool evil_eyes_active = false;
    static const int EVIL_TRANSITION_DURATION = 5000;  // 5 seconds total transition
    
    // Touch detection tracking
    static uint16_t last_touch_x = 0, last_touch_y = 0;
    static bool last_touched = false;
    static unsigned long touch_count = 0;
    
    int16_t w = tft.width();
    int16_t h = tft.height();
    int16_t cx = w / 2;
    int16_t cy = h / 2;
    
    // Pumpkin dimensions
    int16_t pumpkin_w = 140;
    int16_t pumpkin_h = 120;
    int16_t pumpkin_x = cx;
    int16_t pumpkin_y = cy + 10;
    
    // Colors
    uint16_t orange = tft.color565(255, 140, 0);
    uint16_t dark_orange = tft.color565(200, 100, 0);
    uint16_t green = tft.color565(0, 180, 0);
    uint16_t dark_green = tft.color565(0, 100, 0);
    
    // Initial draw - draw static parts only once
    if (!initialized) {
        tft.fillScreen(TFT_BLACK);
        
        // Draw "Happy Halloween" title
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(cx - 70, 10);
        tft.print("Happy");
        tft.setCursor(cx - 70, 28);
        tft.print("Halloween!");
        
        // Draw pumpkin body (as an oval with ridges) - STATIC
        tft.fillCircle(pumpkin_x, pumpkin_y, pumpkin_w/2, orange);
        tft.fillEllipse(pumpkin_x, pumpkin_y, pumpkin_w/2, pumpkin_h/2, orange);
        
        // Draw vertical ridges for texture
        for (int i = -3; i <= 3; i++) {
            int x_offset = i * (pumpkin_w / 8);
            tft.drawLine(pumpkin_x + x_offset, pumpkin_y - pumpkin_h/2 + 10,
                         pumpkin_x + x_offset, pumpkin_y + pumpkin_h/2 - 10, dark_orange);
        }
        
        // Draw stem on top
        int16_t stem_x = pumpkin_x;
        int16_t stem_y = pumpkin_y - pumpkin_h/2 - 15;
        tft.fillRect(stem_x - 8, stem_y, 16, 20, green);
        tft.fillRect(stem_x - 10, stem_y, 4, 8, dark_green);
        tft.fillRect(stem_x + 6, stem_y + 4, 4, 8, dark_green);
        
        // Add spooky text at bottom - STATIC
        tft.setTextSize(1);
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
        tft.setCursor(cx - 50, h - 20);
        tft.print("Trick or Treat!");
        
        // Small decorative stars - STATIC
        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, cy - 30);
        tft.print("*");
        tft.setCursor(w - 20, cy + 20);
        tft.print("*");
        tft.setCursor(15, cy + 40);
        tft.print("*");
        tft.setCursor(w - 25, cy - 10);
        tft.print("*");
        
        initialized = true;
    }
    
    // Evil eyes random trigger logic with smooth gradient transition
    unsigned long current_time = millis();
    if (next_evil_flash == 0) {
        // Set first random flash time (5-30 seconds from now)
        next_evil_flash = current_time + random(5000, 30000);
    }
    
    // Check if it's time for evil eyes
    if (current_time >= next_evil_flash && !evil_eyes_active) {
        evil_eyes_active = true;
        evil_flash_start = current_time;
        ESP_LOGI(TAG, "👹 EVIL EYES TRANSITION STARTING! (5 second gradient: black→red→yellow)");
    }
    
    // Calculate transition progress (0.0 to 1.0 over 5 seconds)
    float transition_progress = 0.0f;
    if (evil_eyes_active) {
        unsigned long elapsed = current_time - evil_flash_start;
        transition_progress = (float)elapsed / EVIL_TRANSITION_DURATION;
        
        // End transition after 5 seconds
        if (transition_progress >= 1.0f) {
            evil_eyes_active = false;
            next_evil_flash = current_time + random(5000, 30000);  // Schedule next flash in 5-30s
            ESP_LOGI(TAG, "👼 Eyes back to normal. Next flash in %ld seconds", (next_evil_flash - current_time) / 1000);
        }
    }
    
    // Smooth flickering candle effect - slower, more subtle
    flicker += 0.08 * flicker_dir;  // Reduced from 0.3 to 0.08
    if (flicker > 5) flicker_dir = -1;  // Reduced range from 10 to 5
    if (flicker < -5) flicker_dir = 1;
    
    int brightness = 200 + (int)flicker;
    uint16_t flame_color = tft.color565(255, brightness, 0);
    uint16_t glow_color = tft.color565(255, 180, 0);
    
    // Calculate candle glow intensity - smoother changes
    int glow_intensity = 100 + (int)flicker * 2;
    
    // Only redraw face area every few frames for smoother animation
    // BUT: always redraw during evil eyes transition for smooth gradient
    int current_glow = glow_intensity / 5;  // Quantize to reduce redraws
    static bool last_evil_state = false;
    bool force_redraw = (evil_eyes_active != last_evil_state) || evil_eyes_active;  // Always redraw during transition
    last_evil_state = evil_eyes_active;
    
    if (current_glow != last_glow || frame_count == 0 || force_redraw) {
        last_glow = current_glow;
        
        // Clear and redraw only the face area (not the whole pumpkin)
        tft.fillEllipse(pumpkin_x, pumpkin_y, pumpkin_w/2 - 5, pumpkin_h/2 - 5, orange);
        
        // Carve the face (eyes, nose, mouth) - filled with glowing yellow OR GRADIENT TO EVIL RED!
        uint16_t inner_glow;
        uint16_t eye_color;
        
        if (evil_eyes_active) {
            // Smooth gradient transition: black → red → yellow over 5 seconds
            uint8_t r, g, b;
            uint8_t normal_yellow_g = glow_intensity + 100;  // Normal yellow green component
            
            if (transition_progress < 0.5f) {
                // First half (0.0 to 0.5): Black → Red (2.5 seconds)
                float t = transition_progress * 2.0f;  // 0.0 to 1.0
                r = (uint8_t)(255 * t);
                g = 0;
                b = 0;
            } else {
                // Second half (0.5 to 1.0): Red → Yellow (2.5 seconds)
                float t = (transition_progress - 0.5f) * 2.0f;  // 0.0 to 1.0
                r = 255;
                g = (uint8_t)(normal_yellow_g * t);  // Fade in green to make yellow
                b = 0;
            }
            
            eye_color = tft.color565(r, g, b);
            inner_glow = tft.color565(255, normal_yellow_g, 0);  // Normal glow for mouth/nose
        } else {
            // Normal yellow glow
            eye_color = tft.color565(255, glow_intensity + 100, 0);
            inner_glow = eye_color;
        }
        
        // ANGRY EYEBROWS! (thick lines above eyes)
        tft.fillTriangle(pumpkin_x - 55, pumpkin_y - 28,
                         pumpkin_x - 35, pumpkin_y - 33,
                         pumpkin_x - 35, pumpkin_y - 25,
                         TFT_BLACK);
        tft.fillTriangle(pumpkin_x - 18, pumpkin_y - 28,
                         pumpkin_x - 18, pumpkin_y - 25,
                         pumpkin_x - 3, pumpkin_y - 28,
                         TFT_BLACK);
        
        // Right angry eyebrow
        tft.fillTriangle(pumpkin_x + 55, pumpkin_y - 28,
                         pumpkin_x + 35, pumpkin_y - 25,
                         pumpkin_x + 35, pumpkin_y - 33,
                         TFT_BLACK);
        tft.fillTriangle(pumpkin_x + 18, pumpkin_y - 28,
                         pumpkin_x + 3, pumpkin_y - 28,
                         pumpkin_x + 18, pumpkin_y - 25,
                         TFT_BLACK);
        
        // Left eye (triangle) - Gradient black→red→yellow
        tft.fillTriangle(pumpkin_x - 35, pumpkin_y - 20,
                         pumpkin_x - 50, pumpkin_y - 5,
                         pumpkin_x - 20, pumpkin_y - 5,
                         eye_color);
        
        // Right eye (triangle) - Gradient black→red→yellow
        tft.fillTriangle(pumpkin_x + 35, pumpkin_y - 20,
                         pumpkin_x + 20, pumpkin_y - 5,
                         pumpkin_x + 50, pumpkin_y - 5,
                         eye_color);
    
        // Nose (small triangle)
        tft.fillTriangle(pumpkin_x, pumpkin_y + 5,
                         pumpkin_x - 8, pumpkin_y + 15,
                         pumpkin_x + 8, pumpkin_y + 15,
                         inner_glow);
        
        // Mouth (scary grin with teeth)
        // Draw curved mouth segments
        for (int i = -50; i <= 50; i += 2) {
            int y_offset = abs(i) / 4;  // Smile curve
            tft.drawPixel(pumpkin_x + i, pumpkin_y + 35 - y_offset, inner_glow);
            tft.drawPixel(pumpkin_x + i, pumpkin_y + 36 - y_offset, inner_glow);
            tft.drawPixel(pumpkin_x + i, pumpkin_y + 37 - y_offset, inner_glow);
        }
        
        // Draw teeth (dark triangles in the mouth)
        for (int t = -40; t <= 40; t += 20) {
            tft.fillTriangle(pumpkin_x + t - 5, pumpkin_y + 35 - abs(t)/4,
                             pumpkin_x + t, pumpkin_y + 45 - abs(t)/4,
                             pumpkin_x + t + 5, pumpkin_y + 35 - abs(t)/4,
                             TFT_BLACK);
        }
        
        // Draw flickering candle flame inside (visible through the face)
        int flame_x = pumpkin_x;
        int flame_y = pumpkin_y + 10;
        int flame_h = 15 + (int)(flicker / 2);
        
        // Flame glow halo
        tft.fillCircle(flame_x, flame_y, 8 + abs((int)flicker/3), glow_color);
        
        // Main flame
        tft.fillCircle(flame_x, flame_y - 5, 6, flame_color);
        tft.fillTriangle(flame_x, flame_y - flame_h,
                         flame_x - 5, flame_y,
                         flame_x + 5, flame_y,
                         flame_color);
        
        // Bright flame center
        tft.fillCircle(flame_x, flame_y - 3, 3, TFT_YELLOW);
    }
    
    // Touch detection via simple polling (no interrupt)
    uint16_t touch_x = 0, touch_y = 0;
    bool touched = tft.getTouch(&touch_x, &touch_y);
    
    // Get RAW touch values for calibration debugging
    static uint16_t raw_x = 0, raw_y = 0;  // Static to display on screen
    bool raw_touched = tft.getTouchRaw(&raw_x, &raw_y);
    
    // DIAGNOSTIC: Log ALL touch attempts to see raw values
    static int poll_count = 0;
    static bool last_raw_touched = false;
    
    // Log when touch state changes OR periodically if touched
    if (raw_touched != last_raw_touched) {
        if (raw_touched) {
            touch_count++;
            ESP_LOGI(TAG, "🔴 Touch #%lu DETECTED!", touch_count);
            ESP_LOGI(TAG, "   RAW: X=%d Y=%d (12-bit ADC values)", raw_x, raw_y);
            ESP_LOGI(TAG, "   CALIBRATED: X=%d Y=%d (screen coordinates)", touch_x, touch_y);
            last_touch_x = touch_x;
            last_touch_y = touch_y;
        } else {
            ESP_LOGI(TAG, "🔵 Touch released");
        }
        last_raw_touched = raw_touched;
    } else if (raw_touched && (poll_count++ % 10 == 0)) {
        // While touched, log every 10th frame to see coordinate changes
        ESP_LOGI(TAG, "   RAW: X=%d Y=%d | CAL: X=%d Y=%d", raw_x, raw_y, touch_x, touch_y);
    }
    
    // Accept ANY touch that has raw values
    touched = raw_touched;
    
    // Use calibrated coordinates if available, otherwise use raw
    if (touched) {
        if (touch_x > 0 || touch_y > 0) {
            last_touch_x = touch_x;
            last_touch_y = touch_y;
        } else if (raw_x > 0 || raw_y > 0) {
            // Fallback: scale raw to screen size (rough approximation)
            last_touch_x = (raw_x * tft.width()) / 4096;
            last_touch_y = (raw_y * tft.height()) / 4096;
        }
    }
    
    last_touched = touched;
    
    // Display touch info in top-right corner (non-intrusive)
    int info_x = w - 110;
    int info_y = 5;
    
    // Clear info area
    tft.fillRect(info_x, info_y, 105, 35, TFT_BLACK);
    
    // Draw border
    tft.drawRect(info_x, info_y, 105, 35, TFT_DARKGREY);
    
    // Display touch status with RAW values
    tft.setTextSize(1);
    if (touched) {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setCursor(info_x + 3, info_y + 3);
        tft.printf("TOUCH #%lu", touch_count);
        tft.setCursor(info_x + 3, info_y + 13);
        tft.printf("RAW:%d,%d", raw_x, raw_y);
        tft.setCursor(info_x + 3, info_y + 23);
        tft.printf("CAL:%d,%d", touch_x, touch_y);
    } else if (touch_count > 0) {
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setCursor(info_x + 3, info_y + 3);
        tft.printf("Last #%lu", touch_count);
        tft.setCursor(info_x + 3, info_y + 13);
        tft.printf("X:%d Y:%d", last_touch_x, last_touch_y);
        tft.setCursor(info_x + 3, info_y + 23);
        tft.printf("Released");
    } else {
        tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
        tft.setCursor(info_x + 3, info_y + 3);
        tft.printf("Touch Info");
        tft.setCursor(info_x + 3, info_y + 13);
        tft.printf("Waiting...");
        tft.setCursor(info_x + 3, info_y + 23);
        tft.printf("Tap screen");
    }
    
    frame_count++;
}

// Test Pattern 1: Touch Wiring Test
static void draw_touch_test(void) {
    static bool initialized = false;
    static uint16_t last_x = 0, last_y = 0;
    static bool last_touched = false;
    static unsigned long touch_count = 0;
    
    int16_t w = tft.width();
    int16_t h = tft.height();
    
    // Initial screen setup
    if (!initialized) {
        tft.fillScreen(TFT_BLACK);
        
        // Draw title
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("TOUCH TEST");
        
        // Draw instructions
        tft.setTextSize(1);
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setCursor(5, 30);
        tft.print("Touch screen to test");
        tft.setCursor(5, 40);
        tft.print("wiring & calibration");
        
        // Draw touch info area
        tft.drawRect(5, 55, w - 10, 50, TFT_WHITE);
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setCursor(10, 60);
        tft.print("Touch Status:");
        
        // Draw test area
        tft.drawRect(5, 110, w - 10, h - 115, TFT_BLUE);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(10, 115);
        tft.print("Touch Test Area");
        tft.setCursor(10, 125);
        tft.print("(Draw by touching)");
        
        // Diagnostic help at bottom
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
        tft.setCursor(5, h - 35);
        tft.print("Check serial for raw");
        tft.setCursor(5, h - 25);
        tft.print("values (1Hz updates)");
        tft.setCursor(5, h - 15);
        tft.print("Raw 0,0? Wiring issue!");
        
        initialized = true;
    }
    
    // Read touch - try to get raw values for diagnostics
    uint16_t x = 0, y = 0;
    bool touched = tft.getTouch(&x, &y);
    
    // Get raw touch values for diagnostics (even when not "touched")
    uint16_t raw_x = 0, raw_y = 0;
    bool has_raw = tft.getTouchRaw(&raw_x, &raw_y);
    
    // Log raw values periodically for debugging
    static unsigned long last_log = 0;
    if (millis() - last_log > 1000) {
        ESP_LOGI(TAG, "Touch debug - Touched:%d X:%d Y:%d RawX:%d RawY:%d HasRaw:%d", 
                 touched, x, y, raw_x, raw_y, has_raw);
        last_log = millis();
    }
    
    // Update touch status display
    if (touched != last_touched) {
        // Clear status area
        tft.fillRect(10, 70, w - 20, 30, TFT_BLACK);
        
        if (touched) {
            touch_count++;
            tft.setTextColor(TFT_GREEN, TFT_BLACK);
            tft.setTextSize(1);
            tft.setCursor(10, 70);
            tft.printf("TOUCHED #%lu", touch_count);
            tft.setCursor(10, 80);
            tft.printf("X:%d Y:%d", x, y);
            tft.setCursor(10, 90);
            tft.printf("Raw: %d,%d", raw_x, raw_y);
            
            ESP_LOGI(TAG, "Touch detected: X=%d, Y=%d Raw:%d,%d (count=%lu)", x, y, raw_x, raw_y, touch_count);
        } else {
            tft.setTextColor(TFT_RED, TFT_BLACK);
            tft.setTextSize(1);
            tft.setCursor(10, 70);
            tft.print("NOT TOUCHED");
            tft.setCursor(10, 80);
            tft.printf("Last: X:%d Y:%d", last_x, last_y);
            tft.setCursor(10, 90);
            tft.printf("Raw: %d,%d", raw_x, raw_y);
        }
    }
    
    // Always show raw values for diagnostics (update every frame)
    tft.fillRect(10, 80, w - 20, 20, TFT_BLACK);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(10, 80);
    tft.printf("Cal: X:%d Y:%d", x, y);
    tft.setCursor(10, 90);
    tft.printf("Raw: X:%d Y:%d", raw_x, raw_y);
    
    // Draw on screen where touched (in test area)
    if (touched) {
        
        // Draw crosshair at touch point
        tft.drawFastHLine(x - 10, y, 20, TFT_RED);
        tft.drawFastVLine(x, y - 10, 20, TFT_RED);
        
        // Draw a small filled circle at touch point
        tft.fillCircle(x, y, 3, TFT_YELLOW);
        
        // Draw line connecting consecutive touches (drawing effect)
        if (last_touched && (abs(x - last_x) < 50) && (abs(y - last_y) < 50)) {
            tft.drawLine(last_x, last_y, x, y, TFT_CYAN);
        }
        
        last_x = x;
        last_y = y;
    }
    
    last_touched = touched;
    
    // Add note at bottom
    if (!initialized) {
        tft.setTextSize(1);
        tft.setTextColor(TFT_MAGENTA, TFT_BLACK);
        tft.setCursor(5, h - 10);
        tft.print("Tap to cycle patterns");
    }
}

// Read volume potentiometer and update global volume
static int read_volume_pot(void) {
    // Read ADC value (0-4095 for 12-bit ADC)
    int adc_value = analogRead(VOLUME_POT_PIN);
    
    // Map to amplitude range: 0 (silent) to 8000 (loud)
    // Using non-linear curve for better control feel
    int amplitude = (adc_value * adc_value) / 2048;  // 0 to ~8192
    if (amplitude > 8000) amplitude = 8000;
    
    return amplitude;
}

// Test Pattern 2: Audio/I2S Test with MAX98357 - L/R Channel Test
static void draw_audio_test(void) {
    static bool initialized = false;
    static unsigned long last_event_time = 0;
    static int test_phase = 0;  // 0=left, 1=silence, 2=right, 3=silence, 4=both
    static unsigned long last_volume_read = 0;
    
    int16_t w = tft.width();
    int16_t h = tft.height();
    
    const int test_freq = 440;  // 440 Hz (A4)
    
    // Read volume potentiometer every 100ms
    unsigned long current_time_ms = millis();
    if (current_time_ms - last_volume_read > 100) {
        current_volume_amplitude = read_volume_pot();
        last_volume_read = current_time_ms;
    }
    
    // Initial screen setup
    if (!initialized) {
        tft.fillScreen(TFT_BLACK);
        
        // Draw title
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(10, 5);
        tft.print("AUDIO TEST");
        
        // Draw instructions
        tft.setTextSize(1);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setCursor(5, 30);
        tft.print("MAX98357 I2S Amplifiers");
        tft.setCursor(5, 40);
        tft.print("L/R Channel Test:");
        tft.setCursor(5, 50);
        tft.print("  LEFT -> pause -> RIGHT");
        tft.setCursor(5, 60);
        tft.print("  pause -> BOTH -> pause");
        
        // Draw I2S pins info
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setCursor(5, 75);
        tft.print("I2S: GPIO16/17/18");
        
        // Volume control info
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setCursor(5, 90);
        tft.print("Volume: Turn POT on GPIO4");
        
        // Volume difference warning
        tft.setTextColor(TFT_ORANGE, TFT_BLACK);
        tft.setCursor(5, 105);
        tft.print("If L/R unbalanced: check");
        tft.setCursor(5, 115);
        tft.print("MAX98357 GAIN jumpers");
        
        // Draw status area
        tft.drawRect(5, 130, w - 10, 80, TFT_YELLOW);
        
        initialized = true;
        last_event_time = millis();
        test_phase = 0;
    }
    
    unsigned long current_time = millis();
    unsigned long elapsed = current_time - last_event_time;
    
    // State machine for L/R channel test pattern
    bool needs_update = false;
    
    if (test_phase == 0 && elapsed >= 500) {
        // Left channel done, move to silence
        test_phase = 1;
        last_event_time = current_time;
        needs_update = true;
        
        // Send silence buffer to prevent noise
        if (i2s_tx_handle != NULL) {
            const int sample_rate = 44100;
            const int duration_ms = 1000;  // 1 second of silence
            const int num_samples = (sample_rate * duration_ms) / 1000;
            
            int16_t *silence_buffer = (int16_t*)calloc(num_samples * 2, sizeof(int16_t));  // calloc = zeros
            if (silence_buffer) {
                size_t bytes_written;
                i2s_channel_write(i2s_tx_handle, silence_buffer, num_samples * 2 * sizeof(int16_t), &bytes_written, 1000);
                free(silence_buffer);
            }
        }
    } else if (test_phase == 1 && elapsed >= 1000) {
        // Silence after left done, play right channel
        test_phase = 2;
        last_event_time = current_time;
        needs_update = true;
        
        // Play RIGHT channel tone with fade-in/fade-out
        if (i2s_tx_handle != NULL) {
            const int sample_rate = 44100;
            const int duration_ms = 500;
            const int num_samples = (sample_rate * duration_ms) / 1000;
            const int amplitude = current_volume_amplitude;  // Use pot value
            const int fade_samples = sample_rate / 100;  // 10ms fade
            
            int16_t *audio_buffer = (int16_t*)malloc(num_samples * 2 * sizeof(int16_t));
            if (audio_buffer) {
                for (int i = 0; i < num_samples; i++) {
                    float sample = sin(2.0 * M_PI * test_freq * i / sample_rate) * amplitude;
                    
                    // Apply fade-in at start
                    if (i < fade_samples) {
                        sample *= (float)i / fade_samples;
                    }
                    // Apply fade-out at end
                    if (i > num_samples - fade_samples) {
                        sample *= (float)(num_samples - i) / fade_samples;
                    }
                    
                    int16_t sample_value = (int16_t)sample;
                    audio_buffer[i * 2] = 0;                 // Left channel SILENT
                    audio_buffer[i * 2 + 1] = sample_value;  // Right channel TONE
                }
                
                size_t bytes_written;
                i2s_channel_write(i2s_tx_handle, audio_buffer, num_samples * 2 * sizeof(int16_t), &bytes_written, 1000);
                free(audio_buffer);
            }
        }
    } else if (test_phase == 2 && elapsed >= 500) {
        // Right channel done, move to silence
        test_phase = 3;
        last_event_time = current_time;
        needs_update = true;
        
        // Send silence buffer to prevent noise
        if (i2s_tx_handle != NULL) {
            const int sample_rate = 44100;
            const int duration_ms = 1000;  // 1 second of silence
            const int num_samples = (sample_rate * duration_ms) / 1000;
            
            int16_t *silence_buffer = (int16_t*)calloc(num_samples * 2, sizeof(int16_t));  // calloc = zeros
            if (silence_buffer) {
                size_t bytes_written;
                i2s_channel_write(i2s_tx_handle, silence_buffer, num_samples * 2 * sizeof(int16_t), &bytes_written, 1000);
                free(silence_buffer);
            }
        }
    } else if (test_phase == 3 && elapsed >= 1000) {
        // Silence after right done, play BOTH channels
        test_phase = 4;
        last_event_time = current_time;
        needs_update = true;
        
        // Play BOTH channels tone with fade-in/fade-out
        if (i2s_tx_handle != NULL) {
            const int sample_rate = 44100;
            const int duration_ms = 500;
            const int num_samples = (sample_rate * duration_ms) / 1000;
            const int amplitude = current_volume_amplitude;  // Use pot value
            const int fade_samples = sample_rate / 100;  // 10ms fade
            
            int16_t *audio_buffer = (int16_t*)malloc(num_samples * 2 * sizeof(int16_t));
            if (audio_buffer) {
                for (int i = 0; i < num_samples; i++) {
                    float sample = sin(2.0 * M_PI * test_freq * i / sample_rate) * amplitude;
                    
                    // Apply fade-in at start
                    if (i < fade_samples) {
                        sample *= (float)i / fade_samples;
                    }
                    // Apply fade-out at end
                    if (i > num_samples - fade_samples) {
                        sample *= (float)(num_samples - i) / fade_samples;
                    }
                    
                    int16_t sample_value = (int16_t)sample;
                    audio_buffer[i * 2] = sample_value;      // Left channel TONE
                    audio_buffer[i * 2 + 1] = sample_value;  // Right channel TONE (BOTH!)
                }
                
                size_t bytes_written;
                i2s_channel_write(i2s_tx_handle, audio_buffer, num_samples * 2 * sizeof(int16_t), &bytes_written, 1000);
                free(audio_buffer);
            }
        }
    } else if (test_phase == 4 && elapsed >= 500) {
        // Both channels done, move to silence
        test_phase = 5;
        last_event_time = current_time;
        needs_update = true;
        
        // Send silence buffer to prevent noise
        if (i2s_tx_handle != NULL) {
            const int sample_rate = 44100;
            const int duration_ms = 1000;  // 1 second of silence
            const int num_samples = (sample_rate * duration_ms) / 1000;
            
            int16_t *silence_buffer = (int16_t*)calloc(num_samples * 2, sizeof(int16_t));
            if (silence_buffer) {
                size_t bytes_written;
                i2s_channel_write(i2s_tx_handle, silence_buffer, num_samples * 2 * sizeof(int16_t), &bytes_written, 1000);
                free(silence_buffer);
            }
        }
    } else if (test_phase == 5 && elapsed >= 1000) {
        // Silence after both done, restart with left channel
        test_phase = 0;
        last_event_time = current_time;
        needs_update = true;
        
        // Play LEFT channel tone with fade-in/fade-out
        if (i2s_tx_handle != NULL) {
            const int sample_rate = 44100;
            const int duration_ms = 500;
            const int num_samples = (sample_rate * duration_ms) / 1000;
            const int amplitude = current_volume_amplitude;  // Use pot value
            const int fade_samples = sample_rate / 100;  // 10ms fade
            
            int16_t *audio_buffer = (int16_t*)malloc(num_samples * 2 * sizeof(int16_t));
            if (audio_buffer) {
                for (int i = 0; i < num_samples; i++) {
                    float sample = sin(2.0 * M_PI * test_freq * i / sample_rate) * amplitude;
                    
                    // Apply fade-in at start
                    if (i < fade_samples) {
                        sample *= (float)i / fade_samples;
                    }
                    // Apply fade-out at end
                    if (i > num_samples - fade_samples) {
                        sample *= (float)(num_samples - i) / fade_samples;
                    }
                    
                    int16_t sample_value = (int16_t)sample;
                    audio_buffer[i * 2] = sample_value;      // Left channel TONE
                    audio_buffer[i * 2 + 1] = 0;             // Right channel SILENT
                }
                
                size_t bytes_written;
                i2s_channel_write(i2s_tx_handle, audio_buffer, num_samples * 2 * sizeof(int16_t), &bytes_written, 1000);
                free(audio_buffer);
            }
        }
    }
    
    // Update status display
    if (needs_update || (elapsed % 100 == 0)) {  // Update display periodically
        tft.fillRect(10, 135, w - 20, 70, TFT_BLACK);
        
        tft.setTextSize(2);
        tft.setTextColor(TFT_YELLOW, TFT_BLACK);
        tft.setCursor(15, 140);
        
        // Show current phase
        if (test_phase == 0) {
            tft.setTextColor(TFT_GREEN, TFT_BLACK);
            tft.print("LEFT  Playing");
            // Draw L/R indicators
            tft.fillCircle(30, 170, 15, TFT_GREEN);  // Left active
            tft.drawCircle(w - 40, 170, 15, TFT_DARKGREY);  // Right inactive
        } else if (test_phase == 1 || test_phase == 3 || test_phase == 5) {
            tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
            tft.print("Pause (1s)");
            tft.drawCircle(30, 170, 15, TFT_DARKGREY);
            tft.drawCircle(w - 40, 170, 15, TFT_DARKGREY);
        } else if (test_phase == 2) {
            tft.setTextColor(TFT_CYAN, TFT_BLACK);
            tft.print("RIGHT Playing");
            tft.drawCircle(30, 170, 15, TFT_DARKGREY);  // Left inactive
            tft.fillCircle(w - 40, 170, 15, TFT_CYAN);  // Right active
        } else if (test_phase == 4) {
            tft.setTextColor(TFT_YELLOW, TFT_BLACK);
            tft.print("BOTH Playing!");
            tft.fillCircle(30, 170, 15, TFT_YELLOW);  // Left active
            tft.fillCircle(w - 40, 170, 15, TFT_YELLOW);  // Right active
        }
        
        // Channel labels
        tft.setTextSize(1);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setCursor(20, 195);
        tft.print("L");
        tft.setCursor(w - 45, 195);
        tft.print("R");
        
        // Frequency and volume
        tft.setCursor(15, 160);
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.printf("Freq: %dHz", test_freq);
        
        // Volume level (from potentiometer)
        tft.setCursor(120, 160);
        int volume_percent = (current_volume_amplitude * 100) / 8000;
        if (volume_percent > 100) volume_percent = 100;
        tft.setTextColor(TFT_MAGENTA, TFT_BLACK);
        tft.printf("Vol:%d%%", volume_percent);
        
        // Volume bar (visual indicator)
        int bar_width = (volume_percent * 80) / 100;  // 0-80 pixels
        tft.drawRect(15, 175, 82, 8, TFT_WHITE);  // Border
        tft.fillRect(16, 176, 80, 6, TFT_BLACK);  // Clear inside
        if (bar_width > 0) {
            uint16_t bar_color = TFT_GREEN;
            if (volume_percent > 75) bar_color = TFT_RED;
            else if (volume_percent > 50) bar_color = TFT_YELLOW;
            tft.fillRect(16, 176, bar_width, 6, bar_color);
        }
    }
    
    // Instructions at bottom
    tft.setTextSize(1);
    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.setCursor(5, h - 40);
    tft.print("Listen for L/R/BOTH tones");
    tft.setCursor(5, h - 30);
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.print("Turn POT to adjust volume");
    tft.setCursor(5, h - 20);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.printf("GPIO4 (ADC): %d", analogRead(VOLUME_POT_PIN));
    tft.setCursor(5, h - 10);
    if (i2s_tx_handle != NULL) {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.print("I2S Active");
    } else {
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.print("ERROR: I2S not initialized!");
    }
}

// Test Pattern 3: Solid Colors Cycling
static void draw_colors_test(void) {
    static int color_index = 0;
    uint16_t colors[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_YELLOW, 
                         TFT_CYAN, TFT_MAGENTA, TFT_WHITE, TFT_ORANGE,
                         TFT_PINK, TFT_PURPLE, TFT_GREENYELLOW, TFT_NAVY};
    const char* color_names[] = {"RED", "GREEN", "BLUE", "YELLOW",
                                  "CYAN", "MAGENTA", "WHITE", "ORANGE",
                                  "PINK", "PURPLE", "GREENYELLOW", "NAVY"};
    
    tft.fillScreen(colors[color_index]);
    
    // Draw label with contrasting color
    uint16_t text_color = (color_index == 6) ? TFT_BLACK : TFT_WHITE;
    tft.setTextColor(text_color, colors[color_index]);
    tft.setTextSize(3);
    tft.setCursor(20, 20);
    tft.printf("Color Test\n%s", color_names[color_index]);
    
    color_index = (color_index + 1) % 12;
}

// Test Pattern 2: Gradients
static void draw_gradients_test(void) {
    int16_t w = tft.width();
    int16_t h = tft.height();
    
    // Draw horizontal gradient
    for (int y = 0; y < h/2; y++) {
        uint8_t r = (y * 255) / (h/2);
        uint16_t color = tft.color565(r, 0, 255-r);
        tft.drawFastHLine(0, y, w, color);
    }
    
    // Draw vertical gradient
    for (int x = 0; x < w; x++) {
        uint8_t g = (x * 255) / w;
        uint16_t color = tft.color565(0, g, 255-g);
        tft.drawFastVLine(x, h/2, h/2, color);
    }
    
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextSize(2);
    tft.fillRect(10, 10, 150, 25, TFT_BLACK);
    tft.setCursor(15, 15);
    tft.print("Gradients");
}

// Test Pattern 3: Geometric Shapes
static void draw_shapes_test(void) {
    tft.fillScreen(TFT_BLACK);
    int16_t w = tft.width();
    int16_t h = tft.height();
    
    // Draw filled rectangles
    tft.fillRect(10, 10, 60, 40, TFT_RED);
    tft.fillRect(80, 10, 60, 40, TFT_GREEN);
    tft.fillRect(150, 10, 60, 40, TFT_BLUE);
    
    // Draw circles
    tft.fillCircle(40, 100, 25, TFT_YELLOW);
    tft.drawCircle(110, 100, 25, TFT_CYAN);
    tft.fillCircle(180, 100, 25, TFT_MAGENTA);
    
    // Draw triangles
    tft.fillTriangle(20, 150, 60, 150, 40, 190, TFT_ORANGE);
    tft.drawTriangle(90, 150, 130, 150, 110, 190, TFT_PINK);
    tft.fillTriangle(160, 150, 200, 150, 180, 190, TFT_PURPLE);
    
    // Draw rounded rectangles
    tft.drawRoundRect(10, 210, 60, 40, 8, TFT_WHITE);
    tft.fillRoundRect(80, 210, 60, 40, 8, TFT_GREENYELLOW);
    
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(10, h - 25);
    tft.print("Shapes Test");
}

// Test Pattern 4: Text and Fonts
static void draw_text_test(void) {
    tft.fillScreen(TFT_BLACK);
    int y = 10;
    
    // Size 1
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(1);
    tft.setCursor(10, y);
    tft.println("Size 1: ABCDEFGHIJKLM");
    y += 12;
    
    // Size 2
    tft.setTextColor(TFT_RED);
    tft.setTextSize(2);
    tft.setCursor(10, y);
    tft.println("Size 2: Text");
    y += 20;
    
    // Size 3
    tft.setTextColor(TFT_GREEN);
    tft.setTextSize(3);
    tft.setCursor(10, y);
    tft.println("Size 3");
    y += 28;
    
    // Size 4
    tft.setTextColor(TFT_BLUE);
    tft.setTextSize(4);
    tft.setCursor(10, y);
    tft.println("Big!");
    y += 40;
    
    // Colors
    tft.setTextSize(2);
    y += 10;
    tft.setTextColor(TFT_YELLOW);
    tft.setCursor(10, y); tft.print("Yellow ");
    tft.setTextColor(TFT_CYAN);
    tft.print("Cyan ");
    tft.setTextColor(TFT_MAGENTA);
    tft.println("Mag");
    y += 20;
    
    // Background
    tft.setTextColor(TFT_WHITE, TFT_RED);
    tft.setCursor(10, y);
    tft.println("White on Red");
    
    tft.setTextColor(TFT_BLACK, TFT_YELLOW);
    tft.setCursor(10, y + 20);
    tft.println("Black on Yellow");
}

// Test Pattern 5: Checkerboard
static void draw_checkerboard_test(void) {
    int16_t w = tft.width();
    int16_t h = tft.height();
    int square_size = 20;
    
    for (int y = 0; y < h; y += square_size) {
        for (int x = 0; x < w; x += square_size) {
            uint16_t color = ((x/square_size + y/square_size) % 2) ? TFT_WHITE : TFT_BLACK;
            tft.fillRect(x, y, square_size, square_size, color);
        }
    }
    
    // Label
    tft.fillRect(10, 10, 160, 30, TFT_RED);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(15, 15);
    tft.print("Checkerboard");
}

// Test Pattern 6: Stripes
static void draw_stripes_test(void) {
    int16_t w = tft.width();
    int16_t h = tft.height();
    int stripe_width = 15;
    uint16_t colors[] = {TFT_RED, TFT_ORANGE, TFT_YELLOW, TFT_GREEN, 
                         TFT_CYAN, TFT_BLUE, TFT_PURPLE, TFT_MAGENTA};
    
    int color_idx = 0;
    for (int x = 0; x < w; x += stripe_width) {
        tft.fillRect(x, 0, stripe_width, h, colors[color_idx % 8]);
        color_idx++;
    }
    
    // Label
    tft.fillRect(10, h/2 - 15, 100, 30, TFT_BLACK);
    tft.drawRect(10, h/2 - 15, 100, 30, TFT_WHITE);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(20, h/2 - 8);
    tft.print("Stripes");
}

// Test Pattern 7: Lines
static void draw_lines_test(void) {
    tft.fillScreen(TFT_BLACK);
    int16_t w = tft.width();
    int16_t h = tft.height();
    
    // Horizontal lines
    for (int y = 0; y < h/2; y += 10) {
        tft.drawFastHLine(0, y, w, tft.color565(255, y*2, 0));
    }
    
    // Vertical lines
    for (int x = 0; x < w; x += 10) {
        tft.drawFastVLine(x, h/2, h/2, tft.color565(0, x, 255));
    }
    
    // Diagonal lines
    for (int i = 0; i < 10; i++) {
        tft.drawLine(0, 0, w, h * i / 10, TFT_WHITE);
        tft.drawLine(w, 0, 0, h * i / 10, TFT_CYAN);
    }
    
    tft.fillRect(10, 10, 100, 25, TFT_BLACK);
    tft.setTextColor(TFT_YELLOW);
    tft.setTextSize(2);
    tft.setCursor(15, 15);
    tft.print("Lines");
}

// Test Pattern 8: Circles
static void draw_circles_test(void) {
    tft.fillScreen(TFT_BLACK);
    int16_t w = tft.width();
    int16_t h = tft.height();
    int16_t cx = w / 2;
    int16_t cy = h / 2;
    
    // Concentric circles
    for (int r = 10; r < min(w, h) / 2; r += 15) {
        uint8_t hue = (r * 255) / (min(w, h) / 2);
        uint16_t color = tft.color565(hue, 255 - hue, 128);
        tft.drawCircle(cx, cy, r, color);
    }
    
    // Filled circles in corners
    tft.fillCircle(30, 30, 25, TFT_RED);
    tft.fillCircle(w-30, 30, 25, TFT_GREEN);
    tft.fillCircle(30, h-30, 25, TFT_BLUE);
    tft.fillCircle(w-30, h-30, 25, TFT_YELLOW);
    
    tft.fillRect(cx - 50, 10, 100, 25, TFT_BLACK);
    tft.setTextColor(TFT_WHITE);
    tft.setTextSize(2);
    tft.setCursor(cx - 45, 15);
    tft.print("Circles");
}

static void draw_meridian(int16_t center_x, int16_t center_y, int16_t radius, float rotation, float meridian_angle, uint16_t color) {
    // Draw a meridian (vertical line around sphere)
    int points = 60;
    int16_t last_x = -1, last_y = -1;
    
    for (int i = 0; i <= points; i++) {
        float v = (float)i / points * 3.14159; // 0 to PI (top to bottom)
        
        // 3D point on sphere
        float x3d = radius * sin(v) * cos(meridian_angle + rotation);
        float y3d = radius * cos(v);
        float z3d = radius * sin(v) * sin(meridian_angle + rotation);
        
        // Only draw front-facing parts (z >= 0)
        if (z3d >= 0) {
            int16_t x2d = center_x + (int16_t)x3d;
            int16_t y2d = center_y + (int16_t)y3d;
            
            if (last_x >= 0) {
                tft.drawLine(last_x, last_y, x2d, y2d, color);
            }
            last_x = x2d;
            last_y = y2d;
        } else {
            last_x = -1;
        }
    }
}

// Test Pattern 9: Rotating Globe (animated)
static void draw_rotating_globe(void) {
    static bool initialized = false;
    static float rotation = 0;
    static unsigned long last_frame_time = 0;
    static float fps = 0;
    
    int16_t width = tft.width();
    int16_t height = tft.height();
    int16_t center_x = width / 2;
    int16_t center_y = height / 2;
    int16_t radius = 80;
    
    // Initial draw
    if (!initialized) {
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_CYAN, TFT_BLACK);
        tft.setTextSize(2);
        tft.setCursor(20, 10);
        tft.print("Rotating Globe");
        initialized = true;
        last_frame_time = millis();
    }
    
    // Clear only the sphere area
    tft.fillCircle(center_x, center_y, radius + 2, TFT_BLACK);
    
    // Draw white sphere outline
    tft.drawCircle(center_x, center_y, radius, TFT_WHITE);
    
    // Draw equator (horizontal circle)
    for (float a = 0; a < 6.28; a += 0.1) {
        int16_t x = center_x + radius * cos(a) * 0.999;
        int16_t y = center_y;
        tft.drawPixel(x, y, TFT_YELLOW);
    }
    
    // Draw 6 meridians at different angles
    for (int m = 0; m < 6; m++) {
        float meridian_angle = m * 3.14159 / 3;  // 60 degrees apart
        
        // Color alternates for visibility
        uint16_t color = (m % 2 == 0) ? TFT_CYAN : TFT_GREEN;
        draw_meridian(center_x, center_y, radius, rotation, meridian_angle, color);
    }
    
    // Calculate actual FPS
    unsigned long frame_time = millis() - last_frame_time;
    last_frame_time = millis();
    if (frame_time > 0) {
        fps = 1000.0 / frame_time;  // Convert ms to FPS
    }
    
    // Draw status at bottom
    tft.fillRect(10, height - 20, width - 20, 15, TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setCursor(10, height - 15);
    tft.printf("Rotation: %.0f deg  FPS: %.1f", rotation * 57.3, fps);
    
    // Update rotation
    rotation += 0.025;  // Smaller steps for smoothness
    if (rotation > 6.28) {
        rotation = 0;
    }
}

// Get pattern name
static const char* get_pattern_name(TestPattern pattern) {
    switch (pattern) {
        case PATTERN_HALLOWEEN: return "Halloween Pumpkin";
        case PATTERN_TOUCH_TEST: return "Touch Test";
        case PATTERN_AUDIO_TEST: return "Audio Test";
        case PATTERN_COLORS: return "Colors";
        case PATTERN_GRADIENTS: return "Gradients";
        case PATTERN_SHAPES: return "Shapes";
        case PATTERN_TEXT_FONTS: return "Text/Fonts";
        case PATTERN_CHECKERBOARD: return "Checkerboard";
        case PATTERN_STRIPES: return "Stripes";
        case PATTERN_LINES: return "Lines";
        case PATTERN_CIRCLES: return "Circles";
        case PATTERN_GLOBE: return "Globe";
        default: return "Unknown";
    }
}

// Draw current test pattern
static void draw_current_pattern(void) {
    switch (current_pattern) {
        case PATTERN_HALLOWEEN:
            draw_halloween_pumpkin();
            break;
        case PATTERN_TOUCH_TEST:
            draw_touch_test();
            break;
        case PATTERN_AUDIO_TEST:
            draw_audio_test();
            break;
        case PATTERN_COLORS:
            draw_colors_test();
            break;
        case PATTERN_GRADIENTS:
            draw_gradients_test();
            break;
        case PATTERN_SHAPES:
            draw_shapes_test();
            break;
        case PATTERN_TEXT_FONTS:
            draw_text_test();
            break;
        case PATTERN_CHECKERBOARD:
            draw_checkerboard_test();
            break;
        case PATTERN_STRIPES:
            draw_stripes_test();
            break;
        case PATTERN_LINES:
            draw_lines_test();
            break;
        case PATTERN_CIRCLES:
            draw_circles_test();
            break;
        case PATTERN_GLOBE:
            draw_rotating_globe();
            break;
        default:
            break;
    }
}

// Main test loop
static void run_display_tests(void) {
    ESP_LOGI(TAG, "Starting comprehensive display tests...");
    ESP_LOGI(TAG, "Touch: Short tap = next pattern, Long press (>1s) = rotate screen");
    
    bool last_touch_state = false;
    unsigned long touch_start_time = 0;
    bool pattern_changed = true;
    uint16_t touch_x = 0, touch_y = 0;
    
    while (1) {
        // Check for touch using TFT_eSPI's built-in touch support
        bool touched = tft.getTouch(&touch_x, &touch_y);
        
        // Detect touch press (rising edge)
        if (touched && !last_touch_state) {
            touch_start_time = millis();
        }
        
        // Detect touch release (falling edge)
        if (!touched && last_touch_state) {
            unsigned long touch_duration = millis() - touch_start_time;
            
            if (touch_duration > 1000) {
                // Long press: rotate screen
                screen_rotation = (screen_rotation + 1) % 4;
                tft.setRotation(screen_rotation);
                pattern_changed = true;
                ESP_LOGI(TAG, "Screen rotated to %d degrees", screen_rotation * 90);
            } else {
                // Short tap: next pattern
                current_pattern = (TestPattern)((current_pattern + 1) % PATTERN_COUNT);
                pattern_changed = true;
                ESP_LOGI(TAG, "Switched to pattern: %s", get_pattern_name(current_pattern));
            }
        }
        
        last_touch_state = touched;
        
        // Redraw pattern
        if (pattern_changed) {
            // Full redraw for static patterns
            if (current_pattern != PATTERN_GLOBE && 
                current_pattern != PATTERN_TOUCH_TEST && 
                current_pattern != PATTERN_HALLOWEEN &&
                current_pattern != PATTERN_AUDIO_TEST) {
                draw_current_pattern();
                pattern_changed = false;
            } else {
                pattern_changed = false;
            }
        } else if (current_pattern == PATTERN_GLOBE || 
                   current_pattern == PATTERN_TOUCH_TEST || 
                   current_pattern == PATTERN_HALLOWEEN ||
                   current_pattern == PATTERN_AUDIO_TEST) {
            // Continuously update animated/interactive patterns
            draw_current_pattern();
            if (current_pattern == PATTERN_HALLOWEEN) {
                vTaskDelay(pdMS_TO_TICKS(100));  // ~10 FPS for smooth, gentle flicker
            } else if (current_pattern == PATTERN_AUDIO_TEST) {
                vTaskDelay(pdMS_TO_TICKS(50));  // Update audio display
            } else {
                vTaskDelay(pdMS_TO_TICKS(50));  // ~20 FPS for other animations
            }
        } else {
            // Static pattern - just wait for touch
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
}

extern "C" void app_main(void)
{
    ESP_LOGI(TAG, "=== PYTANYANO Display Test (TFT_eSPI) ===");
    ESP_LOGI(TAG, "ESP32-S3 Display Hardware Verification");
    ESP_LOGI(TAG, "ESP-IDF Version: %s", esp_get_idf_version());
    
    // Print pin configuration
    print_pin_configuration();
    
    // Initialize Arduino
    ESP_LOGI(TAG, "Initializing Arduino framework...");
    initArduino();
    
    // Initialize TFT_eSPI
    ESP_LOGI(TAG, "Initializing TFT_eSPI display library...");
    tft.init();
    tft.setRotation(3);  // 90° counter-clockwise (landscape)
    
    ESP_LOGI(TAG, "Display initialized: %dx%d", tft.width(), tft.height());
    ESP_LOGI(TAG, "Using TFT_eSPI - hardware-accelerated rendering");
    
    // Initialize touch controller (built-in to TFT_eSPI)
    ESP_LOGI(TAG, "Initializing touch controller...");

    // Explicitly configure touch CS pin with strong drive
    pinMode(8, OUTPUT);
    digitalWrite(8, HIGH);  // Deselect initially
    delay(10);  // Let it stabilize
    
    // Verify GPIO8 is HIGH
    int gpio8_state = digitalRead(8);
    ESP_LOGI(TAG, "Touch CS (GPIO8) configured: state=%d (should be 1/HIGH)", gpio8_state);
    
    // Verify all SPI pins
    ESP_LOGI(TAG, "SPI Pin Status:");
    ESP_LOGI(TAG, "  TFT_CS (GPIO10): %d", digitalRead(10));
    ESP_LOGI(TAG, "  TOUCH_CS (GPIO8): %d", digitalRead(8));
    ESP_LOGI(TAG, "  TFT_MISO (GPIO13): %d", digitalRead(13));
    ESP_LOGI(TAG, "  T_IRQ (GPIO7): %d (1=not touched, 0=touched)", digitalRead(7));

    // Set touch calibration values (you may need to calibrate these for your display)
    // Format: tft.setTouch(cal_x_min, cal_x_max, cal_y_min, cal_y_max)
    // Default values - adjust after testing if coordinates seem off
    uint16_t calData[5] = {300, 3600, 300, 3600, 2};
    tft.setTouch(calData);
    
    // Test touch controller responsiveness
    ESP_LOGI(TAG, "Testing touch controller SPI communication...");
    uint16_t test_x, test_y;
    bool touch_test = tft.getTouch(&test_x, &test_y);
    ESP_LOGI(TAG, "Touch test read: %s, X=%d, Y=%d", touch_test ? "SUCCESS" : "FAILED", test_x, test_y);
    if (!touch_test && test_x == 0 && test_y == 0) {
        ESP_LOGW(TAG, "⚠️  Touch controller not responding - check wiring:");
        ESP_LOGW(TAG, "  1. TOUCH_CS (GPIO8) connected to T_CS?");
        ESP_LOGW(TAG, "  2. T_DO connected to GPIO13?");
        ESP_LOGW(TAG, "  3. Touch panel powered (3.3V)?");
    }
    
    // DISABLE interrupt for now - T_IRQ is too noisy
    ESP_LOGI(TAG, "Configuring T_IRQ (GPIO7) as input (no interrupt)...");
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;  // NO interrupt - polling only
    io_conf.pin_bit_mask = (1ULL << TOUCH_IRQ_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;  // Pull-up (IRQ is active LOW)
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    gpio_config(&io_conf);
    
    ESP_LOGI(TAG, "Touch controller ready (polling mode - no interrupt)!");
    ESP_LOGI(TAG, "=== TOUCH WIRING PINS ===");
    ESP_LOGI(TAG, "TOUCH_CS  : GPIO8 (shared SPI bus with display)");
    ESP_LOGI(TAG, "T_CLK     : GPIO12 (same as TFT_SCLK)");
    ESP_LOGI(TAG, "T_DIN     : GPIO11 (same as TFT_MOSI)");
    ESP_LOGI(TAG, "T_DO      : GPIO13 (same as TFT_MISO)");
    ESP_LOGI(TAG, "T_IRQ     : GPIO7 (input, not used - too noisy)");
    ESP_LOGI(TAG, "========================");
    
    // Initialize ADC for volume potentiometer
    ESP_LOGI(TAG, "Initializing volume potentiometer (ADC)...");
    pinMode(VOLUME_POT_PIN, INPUT);
    analogSetAttenuation(ADC_11db);  // 0-3.3V range
    analogReadResolution(12);        // 12-bit resolution (0-4095)
    
    // Read initial volume
    int initial_adc = analogRead(VOLUME_POT_PIN);
    current_volume_amplitude = read_volume_pot();
    ESP_LOGI(TAG, "Volume POT on GPIO4: ADC=%d, Amplitude=%d", initial_adc, current_volume_amplitude);
    ESP_LOGI(TAG, "=== VOLUME CONTROL ===");
    ESP_LOGI(TAG, "POT_OUT  : GPIO4 (ADC1_CH3)");
    ESP_LOGI(TAG, "POT_VCC  : 3.3V");
    ESP_LOGI(TAG, "POT_GND  : GND");
    ESP_LOGI(TAG, "Range    : 0%% (silent) to 100%% (loud)");
    ESP_LOGI(TAG, "========================");
    
    // Initialize I2S for audio output (MAX98357)
    ESP_LOGI(TAG, "Initializing I2S audio...");
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    i2s_new_channel(&chan_cfg, &i2s_tx_handle, NULL);
    
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(44100),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)16,   // L_BCLK
            .ws   = (gpio_num_t)17,   // L_LRCLK
            .dout = (gpio_num_t)18,   // L_DIN
            .din  = I2S_GPIO_UNUSED,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };
    
    esp_err_t i2s_err = i2s_channel_init_std_mode(i2s_tx_handle, &std_cfg);
    if (i2s_err == ESP_OK) {
        i2s_channel_enable(i2s_tx_handle);
        ESP_LOGI(TAG, "I2S audio initialized successfully!");
        ESP_LOGI(TAG, "=== I2S AUDIO PINS ===");
        ESP_LOGI(TAG, "L_BCLK   : GPIO16 (Bit Clock)");
        ESP_LOGI(TAG, "L_LRCLK  : GPIO17 (Left/Right Clock)");
        ESP_LOGI(TAG, "L_DIN    : GPIO18 (Data Out to MAX98357)");
        ESP_LOGI(TAG, "Sample Rate: 44.1kHz, 16-bit stereo");
        ESP_LOGI(TAG, "========================");
    } else {
        ESP_LOGE(TAG, "❌ I2S initialization failed: %s", esp_err_to_name(i2s_err));
        ESP_LOGE(TAG, "Audio test will not work!");
    }
    
    ESP_LOGI(TAG, "USAGE:");
    ESP_LOGI(TAG, "  - Short tap: cycle through test patterns");
    ESP_LOGI(TAG, "  - Long press (>1s): rotate screen by 90 degrees");
    ESP_LOGI(TAG, "========================");
    ESP_LOGI(TAG, "🔊 AUDIO TEST STARTING 🔊");
    ESP_LOGI(TAG, "Testing I2S audio with L/R channel separation");
    ESP_LOGI(TAG, "Pattern:");
    ESP_LOGI(TAG, "  1. 0.5s tone on LEFT channel");
    ESP_LOGI(TAG, "  2. 1.0s silence");
    ESP_LOGI(TAG, "  3. 0.5s tone on RIGHT channel");
    ESP_LOGI(TAG, "  4. 1.0s silence");
    ESP_LOGI(TAG, "  5. 0.5s tone on BOTH channels");
    ESP_LOGI(TAG, "  6. 1.0s silence");
    ESP_LOGI(TAG, "  [Repeats continuously]");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "Frequency: 440 Hz (A4)");
    ESP_LOGI(TAG, "Volume: Controlled by potentiometer (GPIO4)");
    ESP_LOGI(TAG, "  🎚️  Turn POT to adjust volume (0-100%%)");
    ESP_LOGI(TAG, "  📊 Volume bar shown on display");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "ℹ️  If one channel louder: Check MAX98357 GAIN pins");
    ESP_LOGI(TAG, "   (solder jumpers on amp board set gain: 3/6/9/12/15dB)");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "⚠️  Touch disabled (T_DO wire issue - X=8191, Y=8191)");
    ESP_LOGI(TAG, "   Fix: Connect T_DO to GPIO13");
    ESP_LOGI(TAG, "========================");
    
    // Start comprehensive display tests
    run_display_tests();
    
    // Never reached (test loop runs forever)
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
