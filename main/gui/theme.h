// Colours, fonts and shared styles (Claude Design "Pytanyano UI Redesign", see
// docs/UI_SPEC.md for the full token table and layout grid).
#pragma once

#include "lvgl.h"
#include "i18n.h"

// ---- surfaces
#define COL_BG          lv_color_hex(0x0F1330)   // screen background
#define COL_BAR         lv_color_hex(0x0A0D24)   // status bar, bottom bar, key-strip bed
#define COL_SURFACE     lv_color_hex(0x1A2047)   // cards, list rows, tiles
#define COL_SURFACE2    lv_color_hex(0x252C5C)   // buttons, upcoming bars, chips
#define COL_LINE        lv_color_hex(0x343C70)   // tracks, dividers, empty dots, switch off
#define COL_SCROLL      lv_color_hex(0x5A628F)   // scrollbar thumb, game hit line
// ---- text
#define COL_TEXT        lv_color_hex(0xF3F1EA)
#define COL_DIM         lv_color_hex(0xA7ADCF)   // labels, units, meta
#define COL_MUTE        lv_color_hex(0x8A91B8)   // inactive labels only
// ---- paper (score)
#define COL_PAPER       lv_color_hex(0xF6F1E4)
#define COL_PAPER_BAND  lv_color_hex(0xDDE7F7)   // playhead band
#define COL_INK         lv_color_hex(0x23263A)   // staff symbols, upcoming notes
#define COL_STAFF       lv_color_hex(0x9A9585)   // staff lines
#define COL_INK_NEXT    lv_color_hex(0x2F7FE0)
#define COL_INK_DONE    lv_color_hex(0x17A086)
#define COL_INK_MISS    lv_color_hex(0xD8443A)
#define COL_INK_OTHER   lv_color_hex(0x7E5FE0)
// ---- accents
#define COL_TEAL        lv_color_hex(0x2EC4A6)   // right / held / success, Free play, primary
#define COL_SKY         lv_color_hex(0x4C9DFF)   // next notes, Follow, links
#define COL_SUN         lv_color_hex(0xFFC23D)   // focus ring, Train, too short, medals, brand
#define COL_CORAL       lv_color_hex(0xFF7A59)   // too long, late
#define COL_RED         lv_color_hex(0xF0564A)   // wrong key, missed
#define COL_PINK        lv_color_hex(0xFF6FA8)   // Game, lives
#define COL_LILAC       lv_color_hex(0xA88BFF)   // other hand
// ---- keys
#define COL_KEY_WHITE   lv_color_hex(0xF4F1E8)
#define COL_KEY_BLACK   lv_color_hex(0x1A1D2E)
#define COL_KEY_WHITE_OFF lv_color_hex(0x4A5078)  // no keyboard
#define COL_KEY_BLACK_OFF lv_color_hex(0x1A1E38)
#define COL_MID_C       lv_color_hex(0xB5AE9C)
// ---- mascot
#define COL_MASCOT_FEET lv_color_hex(0x22A88E)
#define COL_CHEEK       lv_color_hex(0xFF8FB8)

// Montserrat with Cyrillic and the Montenegrin letters (tools/gen_fonts.sh); 24 and 28
// show digits only and are LVGL's built-in ones
LV_FONT_DECLARE(pyt_montserrat_10)
LV_FONT_DECLARE(pyt_montserrat_12)
LV_FONT_DECLARE(pyt_montserrat_14)
LV_FONT_DECLARE(pyt_montserrat_16)
LV_FONT_DECLARE(pyt_montserrat_20)
#define FONT_10  (&pyt_montserrat_10)   // units, meta, key labels
#define FONT_12  (&pyt_montserrat_12)   // status bar, descriptions, counters, chips
#define FONT_14  (&pyt_montserrat_14)   // list titles, settings, secondary buttons
#define FONT_16  (&pyt_montserrat_16)   // greeting, tile and header titles, primary button
#define FONT_20  (&pyt_montserrat_20)   // hero titles, summary %, stat values
#define FONT_24  (&lv_font_montserrat_24)   // Free-play timer
#define FONT_28  (&lv_font_montserrat_28)   // count-in numbers

// Accent colour of each practice mode (free, follow, train, game)
lv_color_t theme_mode_color(int mode);
// Colour of a note name (pitch class; sharps/flats take their letter's colour)
lv_color_t theme_note_color(int pitch);
// Short name of a pitch for pills and key labels ("C", "C#" or "До", "Со#"...),
// as the note-name setting says
const char *theme_note_letter(int pitch);
// Name of a pitch spelled in the key, e.g. "F#4" / "Фа#4" (with_octave false: "F#");
// short_form: two-letter solfège names
void theme_note_name(uint8_t pitch, int8_t key_fifths, bool with_octave, bool short_form, char *out, size_t len);
// Solfège names (Do Re Mi) instead of letters
bool theme_solfege(void);
// The upper-case status-bar name of a practice mode
const char *theme_mode_caps(int mode);
// The name of a practice mode ("Follow"...)
const char *theme_mode_name(int mode);
// The name of a sound (synth patch) in the UI language
const char *theme_patch_name(int idx);

// A plain container: no padding, border, scrolling or background
lv_obj_t *theme_box(lv_obj_t *parent);
// A filled box (radius in px, LV_RADIUS_CIRCLE for discs)
lv_obj_t *theme_rect(lv_obj_t *parent, int x, int y, int w, int h, lv_color_t c, int radius);
// Text label with font and colour
lv_obj_t *theme_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, const char *text);
// Button that takes keypad focus (sun focus ring); radius 10
lv_obj_t *theme_button(lv_obj_t *parent, lv_color_t bg);
// Set a label's text only when it changed (avoids redraws)
void theme_set_text(lv_obj_t *label, const char *text);
void theme_set_color(lv_obj_t *obj, lv_color_t c);         // background
void theme_set_text_color(lv_obj_t *obj, lv_color_t c);
