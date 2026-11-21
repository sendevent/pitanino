// Name entry with the piano: the keyboard's white keys are letters. Its 49 keys at
// the normal octave (C2..C6) are drawn on screen with their letters: A..Z from the
// lowest C up, then space, delete and done on the last three white keys. The keys on
// screen can be tapped too, or walked with the arrows (the center types; Done is focused
// at the start), Stop skips.
//
// Opened for a new Game record (the name signs it; the run is saved then) or from
// Settings (the player's name, used in greetings).

#include <stdio.h>
#include <string.h>

#include "config.h"
#include "app_state.h"
#include "library.h"
#include "gui_internal.h"
#include "theme.h"
#include "views.h"
#include "widgets.h"
#include "uiutil.h"

#define WHITES      29                  // C2..C6
#define KEY_W       11
#define KEYS_Y      128
#define KEYS_H      72
#define BLACK_W     7
#define BLACK_H     42
#define NAME_LEN_MAX    16
#define K_SPACE     26
#define K_DELETE    27
#define K_DONE      28
#define FLASH_MS    180
#define GUARD_MS    800                 // notes still played when a game ends are not letters
#define IDLE_MS     60000               // a record left unsigned is saved as it is

static const uint8_t s_white_pc[7] = {0, 2, 4, 5, 7, 9, 11};

static char s_name[NAME_LEN_MAX + 1];
static lv_obj_t *s_text, *s_toast, *s_keys[WHITES];
static uint32_t s_flash_ms[WHITES], s_toast_ms;
static uint32_t s_open_ms, s_touched_ms;
static bool s_armed;                    // keys count (after the guard time, with all keys up)
static bool s_edited;                   // the name was changed here (else the stored one stays)
static lv_obj_t *s_hint2;
static int s_shown_left = -1;

// White key index (0..28) of a MIDI note at the keyboard's normal octave, -1 none
static int white_of(int note)
{
    if (note < KBD_LOW_NOTE || note > KBD_HIGH_NOTE) return -1;
    int d = note - KBD_LOW_NOTE, pc = d % 12;
    for (int i = 0; i < 7; i++) {
        if (s_white_pc[i] == pc) return d / 12 * 7 + i;
    }
    return -1;
}

static void show_name(void)
{
    char buf[NAME_LEN_MAX + 4];
    snprintf(buf, sizeof(buf), "%s_", s_name);
    theme_set_text(s_text, buf);
}

static void finish(bool save)
{
    // "  ANNA  MARIA " -> "Anna Maria"; not edited: exactly as stored (it may have come
    // from the web page with characters the keys can't type)
    char name[NAME_LEN_MAX + 1];
    uu_name_tidy(s_name, name, sizeof(name));
    if (g_gui.name_for_learner) {
        // A new player: a free place, the current one from now on (who's playing has no
        // "new" when all are taken). Skipped: back to the choice
        g_gui.name_for_learner = false;
        if (save && name[0] && library_profile_add(name) >= 0) gui_show(g_gui.who_next);
        else gui_show(SCR_WHO);
        return;
    }
    if (!s_edited) strlcpy(name, library_settings()->name, sizeof(name));
    // The player's name (greetings) changes only from Settings: whoever signs a record
    // names that record only (a sibling's record doesn't rename the device)
    if (save && !g_gui.name_for_record) {
        app_settings_t set = *library_settings();
        strlcpy(set.name, name, sizeof(set.name));
        library_settings_save(&set);
    }
    if (g_gui.name_for_record) {
        if (save) history_set_player(&g_gui.last, name);
        if (!g_gui.last_saved) library_history_add(&g_gui.last);
        g_gui.last_saved = true;
        gui_show(SCR_SUMMARY);
    } else {
        gui_show(SCR_SETTINGS);
    }
}

static void press(int k)
{
    if (k < 0 || k >= WHITES) return;
    s_flash_ms[k] = gui_now_ms() | 1;
    theme_set_color(s_keys[k], COL_SKY);
    size_t n = strlen(s_name);
    s_touched_ms = gui_now_ms();
    if (k != K_DONE) s_edited = true;
    if (k == K_DONE) {
        finish(true);
        return;
    }
    if (k == K_DELETE) {
        if (n > 0) s_name[n - 1] = '\0';
    } else if (n < NAME_LEN_MAX) {
        if (k == K_SPACE) {
            if (n > 0 && s_name[n - 1] != ' ') s_name[n++] = ' ';   // no leading or double spaces
        } else {
            s_name[n++] = (char)('A' + k);
        }
        s_name[n] = '\0';
    }
    show_name();
}

static void key_clicked(lv_event_t *e)
{
    press((int)(intptr_t)lv_event_get_user_data(e));
}

static void back_clicked(lv_event_t *e)
{
    finish(false);
}

static void create(lv_obj_t *scr)
{
    lv_obj_t *back;
    header_create(scr, tr(g_gui.name_for_learner ? S_WHO_NEW : g_gui.name_for_record ? S_SIGN_RECORD : S_YOUR_NAME),
                  back_clicked, &back);
    // Keys mean letters and Done here: the back button keeps its tap, not the focus ring
    lv_group_remove_obj(back);
    s_open_ms = s_touched_ms = gui_now_ms();
    s_armed = false;
    s_edited = false;
    s_shown_left = -1;
    // The current name, in capitals like the keys (a new learner: none yet)
    uu_name_for_keys(g_gui.name_for_learner ? "" : library_settings()->name, s_name, sizeof(s_name));

    lv_obj_t *box = theme_rect(scr, 10, 38, 300, 42, COL_SURFACE, 10);
    lv_obj_set_style_border_color(box, COL_SUN, 0);
    lv_obj_set_style_border_width(box, 2, 0);
    s_text = theme_label(box, FONT_20, COL_TEXT, "");
    lv_obj_center(s_text);
    show_name();

    lv_obj_t *h1 = theme_label(scr, FONT_12, COL_DIM, tr(S_NAME_HINT));
    lv_obj_align(h1, LV_ALIGN_TOP_MID, 0, 88);
    lv_obj_t *h2 = theme_label(scr, FONT_12, COL_DIM, tr(S_NAME_DONE_HINT));
    s_hint2 = h2;
    lv_obj_align(h2, LV_ALIGN_TOP_MID, 0, 106);

    // The keyboard: white keys with their letters, black keys between
    int x0 = (320 - WHITES * KEY_W) / 2;
    for (int i = 0; i < WHITES; i++) {
        bool special = i >= K_SPACE;
        lv_obj_t *k = theme_rect(scr, x0 + i * KEY_W, KEYS_Y, KEY_W - 1, KEYS_H,
                                 i == K_DONE ? COL_TEAL : special ? COL_KEY_WHITE_OFF : COL_KEY_WHITE, 2);
        lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(k, 1);
        lv_obj_add_event_cb(k, key_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        // In the focus order like any button: the arrows walk the keys, the center types
        lv_obj_set_style_outline_color(k, COL_SUN, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_width(k, 2, LV_STATE_FOCUSED);
        lv_obj_set_style_outline_pad(k, 1, LV_STATE_FOCUSED);
        if (lv_group_get_default()) lv_group_add_obj(lv_group_get_default(), k);
        char t[8];
        if (i < 26) snprintf(t, sizeof(t), "%c", 'A' + i);
        else snprintf(t, sizeof(t), "%s", i == K_SPACE ? LV_SYMBOL_MINUS : i == K_DELETE ? LV_SYMBOL_BACKSPACE : LV_SYMBOL_OK);
        lv_obj_t *l = theme_label(k, FONT_10, COL_BG, t);   // "W" in 12 px is wider than a key
        lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -3);
        s_keys[i] = k;
        s_flash_ms[i] = 0;
    }
    lv_group_focus_obj(s_keys[K_DONE]);                 // the center button: done
    for (int i = 0; i < WHITES - 1; i++) {
        int pos = i % 7;
        if (pos == 2 || pos == 6) continue;          // no black key after E and B
        theme_rect(scr, x0 + (i + 1) * KEY_W - BLACK_W / 2 - 1, KEYS_Y, BLACK_W, BLACK_H, COL_KEY_BLACK, 1);
    }
    // Middle C (C4) has the usual dot: a landmark on the real keyboard
    int c4 = white_of(60);
    theme_rect(scr, x0 + c4 * KEY_W + KEY_W / 2 - 3, KEYS_Y + KEYS_H - 22, 4, 4, COL_MID_C, LV_RADIUS_CIRCLE);

    s_toast = theme_rect(scr, 10, 208, 300, 24, COL_CORAL, 12);
    lv_obj_center(theme_label(s_toast, FONT_12, COL_BG, tr(S_OCTAVE_OFF)));
    lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
}

static void midi(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t)
{
    if ((status & 0xF0) != 0x90 || d2 == 0 || !s_armed) return;
    int k = white_of(d1);
    if (k >= 0) {
        press(k);
        return;
    }
    // A key outside C2..C6 (or a black key: nothing). Outside means the keyboard's
    // octave is shifted, so every letter would be off
    if (d1 < KBD_LOW_NOTE || d1 > KBD_HIGH_NOTE) {
        lv_obj_remove_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
        s_toast_ms = gui_now_ms();
    }
}

static bool keys_up(void)
{
    for (size_t i = 0; i < sizeof(g_state.notes_down) / sizeof(g_state.notes_down[0]); i++) {
        if (g_state.notes_down[i]) return false;
    }
    return true;
}

static void frame(uint32_t now)
{
    if (!s_armed && now - s_open_ms > GUARD_MS && keys_up()) s_armed = true;
    // Nobody signs the record: keep it with the name it has
    if (g_gui.name_for_record && now - s_touched_ms > IDLE_MS) {
        finish(false);
        return;
    }
    // The last 15 s before an unsigned record is kept: count down where the hint is
    if (g_gui.name_for_record) {
        int left = (int)((IDLE_MS - (now - s_touched_ms)) / 1000);
        if (left < 15 && left != s_shown_left) {
            char t[16];
            snprintf(t, sizeof(t), "%d", left + 1);
            theme_set_text(s_hint2, t);
            theme_set_text_color(s_hint2, COL_SUN);
        } else if (left >= 15 && s_shown_left >= 0 && s_shown_left < 15) {
            theme_set_text(s_hint2, tr(S_NAME_DONE_HINT));
            theme_set_text_color(s_hint2, COL_DIM);
        }
        s_shown_left = left;
    }
    for (int i = 0; i < WHITES; i++) {
        if (s_flash_ms[i] && now - s_flash_ms[i] > FLASH_MS) {
            s_flash_ms[i] = 0;
            theme_set_color(s_keys[i], i == K_DONE ? COL_TEAL : i >= K_SPACE ? COL_KEY_WHITE_OFF : COL_KEY_WHITE);
        }
    }
    if (!lv_obj_has_flag(s_toast, LV_OBJ_FLAG_HIDDEN) && now - s_toast_ms > 3000) {
        lv_obj_add_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
    }
}

// The keys, as on every screen: the arrows walk the keys on screen, the center types the
// focused one (Done is focused at the start: the center finishes), Stop skips
static bool key(uint32_t k)
{
    s_touched_ms = gui_now_ms();
    if (!s_armed && k == LV_KEY_ENTER) return true;   // the play screen's stop key, still pressed
    if (k == LV_KEY_ESC) {
        finish(false);
        return true;
    }
    return false;                                     // arrows and the center: the focus (gui.c)
}

static void leave(void)
{
    // Leaving some other way (a song deleted from the web sends everyone home): the
    // run still counts
    if (g_gui.name_for_record && !g_gui.last_saved) {
        library_history_add(&g_gui.last);
        g_gui.last_saved = true;
    }
    g_gui.name_for_record = false;
    g_gui.name_for_learner = false;
}

const gui_screen_t scr_name = {.create = create, .frame = frame, .midi = midi, .key = key, .leave = leave};
