// Shared between the GUI modules (gui.c and the screens). GUI task only.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "i18n.h"

#include "song.h"
#include "practice.h"
#include "history.h"

// Diagnostics on screen (frame times, unknown keyboard buttons, voices/CPU in Free
// play): 0 for the child, 1 while tuning (e.g. idf.py -DGUI_PERF=1 ... or here)
// A diagnostic: 1 = the firmware leaves the display unused (to test without its load)
#ifndef GUI_NO_DISPLAY
#define GUI_NO_DISPLAY 0
#endif
#ifndef GUI_PERF
#define GUI_PERF 0
#endif

typedef enum {
    SCR_HOME = 0,
    SCR_SONGS,
    SCR_PLAY,
    SCR_SUMMARY,
    SCR_SETTINGS,
    SCR_ADD_SONGS,
    SCR_TOUCH_CAL,
    SCR_NAME,
    SCR_BEETLES,
    SCR_SPLASH,
    SCR_COURSE,
    SCR_WHO,
    SCR_COUNT,
} scr_id_t;

typedef struct {
    void (*create)(lv_obj_t *scr);                                   // build widgets
    void (*frame)(uint32_t now_ms);                                  // ~30 times a second
    void (*midi)(uint8_t status, uint8_t d1, uint8_t d2, uint32_t t); // keyboard keys
    bool (*key)(uint32_t key);                                       // navigation; true = handled
    void (*leave)(void);                                             // before the screen goes away
} gui_screen_t;

typedef struct {
    int song_idx;                 // library index of the chosen song, -1 none
    char song_name[40];           // its file name (indices move when songs are added)
    song_t song;                  // loaded song (song_loaded)
    bool song_loaded;
    practice_mode_t mode;         // mode chosen on the home screen
    practice_t run;               // current or last run
    bool run_valid;               // run holds a finished run (summary) or an active one
    history_rec_t last;           // the finished run as stored in the history
    int16_t prev_best;            // best accuracy before this run, -1 none
    scr_id_t after_songs;         // where the song list goes after a pick
    scr_id_t settings_return;     // where Settings' Back goes (Home unless a pause sent it)
    bool open_wifi;               // settings: open the Wi-Fi editor right away
    bool name_for_record;         // the name screen signs a new Game record (else: Settings)
    bool name_for_learner;        // ... names a new player (a profile: who's playing / the course)
    scr_id_t who_next;            // who's playing: where to after a pick (or a new player)
    bool last_saved;              // `last` is in the history (the name screen saves it later)
    bool new_record;              // the last run set the Game record for its level
    uint32_t prev_record;         // Game: the record score before this run, 0 none
    char prev_holder[HISTORY_NAME_LEN];
    // The course handed over to Beetles or a song (CO_HANDOFF_*): those come back to it
    // with how it went
    uint8_t course_handoff;
    uint8_t course_level;         // Beetles: the level to play
    bool course_result;           // a round / run was finished there
    bool course_passed;           // Beetles: a round passed
    int16_t course_pct;           // the best % there
} gui_ctx_t;

#define CO_HANDOFF_NONE     0
#define CO_HANDOFF_BEETLES  1
#define CO_HANDOFF_SONG     2

extern gui_ctx_t g_gui;

extern const gui_screen_t scr_home, scr_songs, scr_play, scr_summary, scr_settings, scr_add_songs,
    scr_touch_cal, scr_name, scr_beetles, scr_splash, scr_course, scr_who;
// A name's first letter (one UTF-8 character): the player's disc
void who_initial(const char *name, char out[5]);
// A course text with its note names ({C}... as the setting says): scr_course.c
void course_text(i18n_str_t id, char *out, size_t len);

void gui_show(scr_id_t id);
uint32_t gui_now_ms(void);
// Choose and load a song (library index); false if it cannot be read
bool gui_select_song(int idx);
// Start the chosen mode (going through the song list first if a song is needed)
void gui_start_mode(practice_mode_t mode);
// Instrument selection (also persisted)
void gui_set_instrument(int idx);
// Settings with the Wi-Fi editor open (the status bar's Wi-Fi icon)
void gui_open_wifi_settings(void);
// The screen shown now
scr_id_t gui_current(void);
// A short message at the bottom of any screen for a few seconds
void gui_toast(const char *text);
// A panel over a screen takes the keys alone: widgets created after begin (in the
// default group) are the only ones focus moves through, until end (or a screen change)
void gui_modal_begin(void);
void gui_modal_end(void);
// Dialogs from the status bar (dialogs.c): the instrument, Wi-Fi. One at a time, over
// any screen; Stop or a tap beside it closes it
void dialog_instrument(void);
void dialog_wifi(void);
bool dialog_open(void);
void dialog_close(void);
void dialog_frame(uint32_t now);
// The keyboard's Play button, given to the screen's key() as is (play: pause / go on)
#define GUI_KEY_PLAY 0x1000
