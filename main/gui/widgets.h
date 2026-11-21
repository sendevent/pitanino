// Widgets shared by several screens: status bar, header, bottom bar, key strip,
// mascot, medals, tiles.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"

#define STATUS_H   20
#define HEADER_H   28
#define BOTTOM_Y   222
#define STRIP_Y    178
#define STRIP_H    44

#define STATUS_MAX_LIVES 7
#define PYT_SYMBOL_HEART        "\xEF\x80\x84"   // U+F004 (FontAwesome, in our fonts)
#define PYT_SYMBOL_HEART_BROKEN "\xEF\x9E\xA9"   // U+F7A9
#define PYT_SYMBOL_FLAG         "\xEF\x84\x9E"   // U+F11E chequered flag
#define PYT_SYMBOL_LOCK         "\xEF\x80\xA3"   // U+F023 lock
#define PYT_SYMBOL_DRUM         "\xEF\x95\xA9"   // U+F569 drum (the metronome)

// ---- top status bar (y 0..20): MODE + title on the left; tempo, keyboard, lives,
// Wi-Fi and volume on the right
typedef struct {
    lv_obj_t *bar;
    lv_obj_t *left;           // mode name (accent colour)
    lv_obj_t *title;          // song title / screen name
    lv_obj_t *info;           // dim text: tempo, elapsed time, instrument ...
    lv_obj_t *kbd;            // keyboard indicator (home, no-keyboard screen)
    lv_obj_t *lives;          // game: a heart per life, broken when lost
    lv_obj_t *life[STATUS_MAX_LIVES];
    int shown_lives, max_lives;
    lv_obj_t *wifi;           // Wi-Fi indicator (tap: Wi-Fi settings)
    lv_obj_t *vol;            // volume knob %
} status_bar_t;

void status_bar_create(status_bar_t *sb, lv_obj_t *parent, const char *left, lv_color_t left_color, const char *title);
void status_bar_set_info(status_bar_t *sb, const char *text);
// Keyboard indicator: shows the instrument (connected) or "no keys" in red
void status_bar_show_keyboard(status_bar_t *sb, bool show);
// A small tappable icon in the status bar, before the Wi-Fi icon (pause, hints)
lv_obj_t *status_bar_add_icon(status_bar_t *sb, const char *symbol, lv_color_t color, lv_event_cb_t cb);
// Game lives: max hearts, lives of them whole (red), the rest broken (grey); -1 hides
void status_bar_set_lives(status_bar_t *sb, int lives, int max);
// The last heart blinks (on = shown): call every frame while one life is left
void status_bar_blink_last(status_bar_t *sb, bool on);
// Refresh the live parts (volume, Wi-Fi, keyboard). Cheap; call every frame.
void status_bar_update(status_bar_t *sb);
// The bar's instrument and Wi-Fi as buttons in the focus group (Home): the instrument
// opens its dialog (Wi-Fi opens its own anyway)
void status_bar_make_buttons(status_bar_t *sb);
// A focus ring for a small item of the bar (a label used as a button)
void status_bar_focusable(lv_obj_t *item);

// ---- header for list screens (y 0..28): back button, title, right side free
// Returns the header; *back gets the back button (focusable)
lv_obj_t *header_create(lv_obj_t *parent, const char *title, lv_event_cb_t back_cb, lv_obj_t **back);

// ---- bottom bar of the music screens (y 222..240): left texts + a right text
typedef struct {
    lv_obj_t *bar;
    lv_obj_t *l[3];           // left: three labels (colour set by the caller)
    lv_obj_t *right;          // right: dim text
} bottom_bar_t;

void bottom_bar_create(bottom_bar_t *bb, lv_obj_t *parent);

// ---- key strip (y 178..222): the whole keyboard (49 keys, four octaves and a C, as
// on the Keystation), coloured by state; it follows the keyboard's OCTAVE shift as
// the keys show it
#define KEYSTRIP_WHITES 29
#define KEYSTRIP_KEYS   49

typedef enum {
    KEY_DEFAULT = 0,
    KEY_OTHER,                // other hand (auto)
    KEY_NEXT,                 // to play
    KEY_HELD,                 // down and right (or any key in free play)
    KEY_WRONG,                // down and not expected
    KEY_SOON,                 // after the next ones (a faint preview)
    KEY_WARN,                 // down: the right name in another octave
    KEY_NEXT_LEFT,            // to play with the left hand (bass staff); KEY_NEXT is the right
    KEY_SOON_LEFT,            // KEY_SOON for the left hand
} key_state_t;

typedef struct {
    lv_obj_t *box;
    lv_obj_t *white[KEYSTRIP_WHITES];
    lv_obj_t *white_label[KEYSTRIP_WHITES];
    lv_obj_t *black[KEYSTRIP_WHITES];
    lv_obj_t *mid_c;
    lv_obj_t *edge[2], *edge_label[2];   // "◀ C2" / "C6 ▶": a key off the strip is down or next
    uint8_t edge_shown[2];    // pitch + 1 shown there, 0 = hidden
    uint8_t edge_state[2];    // ... and its state
    int8_t key_fifths;        // the song's key, for spelling the edge chips' notes
    uint8_t low;              // first key: a C (the keyboard's lowest)
    bool note_colors;         // next keys in note colours (game) instead of sky
    bool dim;                 // no keyboard
    uint8_t shown[128];       // last drawn state + 1 (0 = not drawn yet)
} keystrip_t;

// Starts at the keyboard's lowest key as last seen (C2 at first)
void keystrip_create(keystrip_t *ks, lv_obj_t *parent);
// A key arrived: one outside the strip means the keyboard was shifted (its OCTAVE
// buttons): the strip moves with it (and new strips start there); true then
bool keystrip_saw_key(keystrip_t *ks, uint8_t pitch);
// Move the window (a C); repaints
void keystrip_set_low(keystrip_t *ks, uint8_t low);
// state[128] per MIDI note
void keystrip_update(keystrip_t *ks, const uint8_t state[128]);
void keystrip_set_dim(keystrip_t *ks, bool dim);

// ---- mascot "Pyta": teal body, eyes, cheeks, feet; size = width in px
lv_obj_t *mascot_create(lv_obj_t *parent, int x, int y, int size);

// ---- medals: three 8 px dots, `n` filled sun
lv_obj_t *medals_create(lv_obj_t *parent, int n);

// ---- small helpers
// A little beetle (18 x 13), the Beetles mode's icon
lv_obj_t *beetle_icon_create(lv_obj_t *parent, int x, int y, lv_color_t c);
// Pill-shaped chip with text (h px tall, radius h/2)
lv_obj_t *chip_create(lv_obj_t *parent, const char *text, const lv_font_t *font, lv_color_t bg, lv_color_t fg, int h);
// Tile: big value + caption, surface background
lv_obj_t *stat_tile(lv_obj_t *parent, int x, int y, int w, int h, const char *value, const char *caption,
                    lv_obj_t **value_label);
// Wi-Fi colour for the current state
lv_color_t wifi_color(void);
