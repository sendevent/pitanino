// State shared between the audio/USB tasks (writers) and the UI task (reader).
// Single-word fields only, so readers see a consistent value without locks.
#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    USB_STATE_WAITING = 0,   // no device plugged in
    USB_STATE_CONNECTED,     // MIDI device open and streaming
    USB_STATE_NOT_MIDI,      // something plugged in, but no MIDI interface found
    USB_STATE_ERROR,
} usb_state_t;

typedef enum {
    WIFI_STATE_OFF = 0,      // no SSID configured
    WIFI_STATE_CONNECTING,
    WIFI_STATE_UP,           // wifi_ip is valid
    WIFI_STATE_SKIPPED,      // last reset was a brownout: Wi-Fi left off this boot
    WIFI_STATE_DISABLED,     // switched off in the settings
} wifi_state_t;

// A diagnostic: the last non-key USB-MIDI packets on screen (1 only in test builds)
#ifndef MIDI_MONITOR
#define MIDI_MONITOR 0
#endif

typedef struct {
    volatile uint32_t notes_down[4];  // bitmap of sounding keys (MIDI 0..127), set by synth
    volatile usb_state_t usb_state;
    volatile int instrument;          // index into synth patch table
    volatile int volume_pct;          // 0..100, volume knob on the box
    volatile int slider_pct;          // 0..100, keyboard's volume slider (CC7); -1 = not moved yet
    volatile int active_voices;
    volatile int cpu_pct;             // audio task: render time / real time
    volatile bool sustain;
    volatile uint32_t midi_count;     // total MIDI messages received, for diagnostics
    volatile uint32_t input_ms;       // when the keyboard last sent anything (keys, buttons,
                                      // slider; not active sensing): the volume knob waits for quiet
    volatile int key_offset;          // semitones added to the keyboard's keys: undoes its OCTAVE
                                      // shift in songs and Beetles (0 elsewhere; set by the GUI)
    volatile wifi_state_t wifi_state;
    char wifi_ip[16];                 // written before wifi_state flips to UP
    char wifi_ssid[33];               // network being joined, written before Wi-Fi starts
    volatile uint16_t wifi_reason;    // why the last attempt failed (esp_wifi reason, 0 none yet)
    volatile uint16_t wifi_attempts;  // failed attempts since the last connection
    char device_name[40];             // USB product string, written before usb_state flips to CONNECTED
#if MIDI_MONITOR
    volatile uint32_t mon[4];         // the last USB-MIDI packets that aren't keys (raw, a diagnostic)
    volatile uint32_t mon_n;
#endif
} app_state_t;

extern app_state_t g_state;

// The volume heard: the higher of the box's knob and the keyboard's slider (either one
// alone can set it; a slider not moved since start-up and not remembered counts as 0)
static inline int app_volume_pct(void)
{
    int k = g_state.volume_pct, s = g_state.slider_pct;
    return s > k ? s : k;
}
