// User interface (LVGL) on the ILI9341, with touch, the BOOT button and the
// keyboard's transport/arrow buttons for navigation. Runs in its own task; other
// tasks talk to it only through the functions below.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t gui_start(void);

// A USB-MIDI message from the keyboard (any task). Cable 0 = keys, cable 1 = the
// Keystation's transport/arrow buttons.
void gui_post_midi(uint8_t cable, uint8_t status, uint8_t d1, uint8_t d2);

// Navigation from outside (web page): one of LV_KEY_* (LEFT, RIGHT, ENTER, ESC, ...)
void gui_post_key(uint32_t key);

// Run fn(arg) inside the GUI task and wait for it (other tasks that need the song
// library or settings use this, so those need no locking).
typedef enum {
    GUI_RUN_DONE = 0,       // fn ran: arg may be freed
    GUI_RUN_NOT_QUEUED,     // fn will never run: arg may be freed
    GUI_RUN_LATE,           // queued but not run yet: it may still run, keep arg alive (leak it)
} gui_run_t;
gui_run_t gui_run(void (*fn)(void *arg), void *arg, uint32_t timeout_ms);

// The song is being played right now (or its record signed): it must not be deleted
// under the child's hands. GUI task only.
bool gui_song_in_use(const char *name);
// A song is being played right now (GUI task only)
bool gui_playing(void);
// All results were deleted (web page): the "before this run" values go too, and an
// open summary is drawn again without them. GUI task only.
void gui_progress_reset(void);

// The song library changed (upload/delete): keep the chosen song, refresh lists.
// GUI task only (call it from a gui_run function).
void gui_library_changed(void);

// Copy of the screen as big-endian RGB565, 320x240 (caller frees with free()).
// NULL when the GUI is not running or does not answer within timeout_ms.
uint16_t *gui_screenshot(uint32_t timeout_ms);
