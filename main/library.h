// Songs, practice history and settings on the device.
//
// Songs come from two places: built-in demo songs compiled into the firmware
// (assets/songs, read-only) and songs uploaded later, stored in the "storage"
// LittleFS partition under /fs/songs. History lines (components/music history.h)
// are appended to /fs/history.txt. Settings live in NVS.
//
// Not thread-safe: call from the GUI task only (the web server hands uploads to it).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#include "song.h"
#include "history.h"
#include "practice.h"
#include "touch_cal.h"

#define LIBRARY_MAX_SONGS 64
#define LIBRARY_NAME_LEN  40
#define LIBRARY_LEARNERS  4                // player profiles (the course's learners)

typedef struct {
    char name[LIBRARY_NAME_LEN];       // file name, e.g. "ode_to_joy.abc"
    char title[SONG_TITLE_LEN];
    bool builtin;
    bool two_hands;                    // has notes on both staves (the hands can be chosen)
    bool left_only;                    // only bass-staff notes (a left-hand riff)
    uint8_t ts_num, ts_den;
    uint16_t bpm;
    uint16_t n_notes;
    uint8_t level;                     // 1 easy .. 3 hard (song_level)
    int16_t best[4];                   // the current profile's best accuracy per practice mode (any
                                       // level), -1 = never played
    int16_t bests[LIBRARY_LEARNERS][4];   // ... every profile's
    int16_t game_best[3];              // Game: best accuracy per level (easy, normal, hard), -1 none
    uint32_t game_record[3];           // Game: top score per level, 0 none
    char game_holder[3][HISTORY_NAME_LEN];   // who made it ("" unknown)
} library_song_t;

// Best accuracy of a song in a mode; Game at a level (0..2)
int library_best(const library_song_t *e, int mode, int level);

// Train: how long the song stands at a note not played in time before going on (Follow
// always waits). The values start at 2: the byte held the old "wait for notes" switch
// (0/1), which reads as the default.
typedef enum {
    LIBRARY_PATIENCE_NONE = 2,         // keeps the beat strictly
    LIBRARY_PATIENCE_HALF_BEAT,
    LIBRARY_PATIENCE_BEAT,
    LIBRARY_PATIENCE_2_BEATS,
    LIBRARY_PATIENCE_ALWAYS,           // until the note is played
} library_patience_t;
#define LIBRARY_PATIENCE_DEFAULT LIBRARY_PATIENCE_BEAT
#define LIBRARY_PATIENCE_VALID(v) ((v) >= LIBRARY_PATIENCE_NONE && (v) <= LIBRARY_PATIENCE_ALWAYS)

typedef struct {
    uint8_t tempo_pct;                 // 40..150, % of the written tempo
    uint8_t hands;                     // PRACTICE_HAND_* mask
    uint8_t train_patience;            // library_patience_t
    bool count_in;                     // one bar of lead-in before the first note
    bool autoplay_other_hand;          // play the hand that is not practised
    uint8_t instrument;
    uint8_t view;                      // Follow/Train: 0 auto (score / roll), 1 score, 2 roll
    char name[17];                     // the player's name for greetings, "" none
    char wifi_ssid[33];
    char wifi_pass[65];
} app_settings_t;

esp_err_t library_init(void);
bool library_storage_ok(void);         // false: songs can't be saved (only built-in ones)

int library_count(void);
const library_song_t *library_get(int idx);
int library_find(const char *name);    // index or -1
song_err_t library_load(int idx, song_t *out, song_status_t *st);

// Uploaded songs: validated by parsing before they are stored
song_err_t library_save(const char *name, const uint8_t *data, size_t len, song_status_t *st);
esp_err_t library_delete(const char *name);

// History
esp_err_t library_history_add(history_rec_t *rec);   // fills rec->seq
// Last `max` runs of a song (NULL = any) in a mode (-1 = any) by a profile (-1 = anyone's),
// oldest first
int library_history_recent(const char *song, int mode, int profile, history_rec_t *out, int max);

// Beetles progress (own NVS key): levels unlocked, best % per level, how well each
// note is known (the trainer asks the weak ones more)
#define LIBRARY_BEETLE_LEVELS 16
typedef struct {
    uint8_t unlocked;                  // levels 0..unlocked are open
    uint8_t best[LIBRARY_BEETLE_LEVELS];   // best % per level, 255 never played
    uint8_t mastery[128];              // per MIDI note, 0..255
} library_beetles_t;
library_beetles_t *library_beetles(void);
esp_err_t library_beetles_save(void);

// The course (components/course): each learner's place in it (own NVS key). The learners
// are the player profiles (below)
typedef struct {
    char name[HISTORY_NAME_LEN];       // "" = a free place
    uint8_t lessons_done;              // the next lesson to take
} library_learner_t;
typedef struct {
    library_learner_t l[LIBRARY_LEARNERS];
    uint8_t current;                   // who was learning last
} library_course_t;
library_course_t *library_course(void);
esp_err_t library_course_save(void);

// Player profiles: who is playing. Each has its own course place, Beetles progress, song
// bests, history and week, practice preferences (tempo, hands, waiting, count-in, the
// other hand, the view) and the greeting name: library_settings() and library_beetles()
// are the current profile's. Game records, Wi-Fi, the instrument, the language and the
// screen are the device's. Nobody named yet: profile 0 (it gets the first name given)
int library_profile(void);
int library_profile_count(void);           // profiles with a name
void library_set_profile(int p);
// A new profile (a free place), made the current one; -1 when all places are taken
int library_profile_add(const char *name);

// Forget all practice results: history, bests and records (a parent's "start over")
esp_err_t library_reset_progress(void);

// Days of the current week (bit 0 = Monday) with at least one run, by local time.
// -1 when the clock is not set (no network yet), so it is unknown which day it is.
int library_week_mask(void);
// Runs recorded on this device so far
uint32_t library_run_count(void);
// Storage space for uploaded songs and history; false without storage
bool library_storage_info(size_t *total, size_t *used);

// Settings
const app_settings_t *library_settings(void);
esp_err_t library_settings_save(const app_settings_t *s);
// The same in RAM only, written by library_settings_flush() (a flash write stalls the
// audio: nothing is written while a song plays)
void library_settings_save_later(const app_settings_t *s);
esp_err_t library_settings_flush(void);
// The keyboard's volume slider as last seen (0..100, kept with the settings), or -1
int library_slider(void);

// Key hints on the key strip, per practice mode (bit 1 << mode). Kept apart from
// app_settings_t (own NVS key) so adding them did not reset the other settings.
#define LIBRARY_HINTS_DEFAULT ((1 << PRACTICE_FOLLOW) | (1 << PRACTICE_TRAIN) | (1 << PRACTICE_GAME))
uint8_t library_hint_modes(void);
esp_err_t library_set_hint_modes(uint8_t mask);

// UI language (i18n_lang_t) and note names (LIBRARY_NOTES_*), own NVS keys
#define LIBRARY_NOTES_AUTO     0       // solfège for Russian, letters otherwise
#define LIBRARY_NOTES_LETTERS  1
#define LIBRARY_NOTES_SOLFEGE  2
// Wi-Fi switched off in the settings (a board whose supply can't start it): kept apart
// from the settings blob, so its layout stays
bool library_wifi_off(void);
esp_err_t library_set_wifi_off(bool off);
// Wi-Fi's start in progress, kept over a reset: a start that resets the board leaves it
// set; after WIFI_START_TRIES such starts in a row Wi-Fi switches itself off (auto_off:
// the dialog says why)
uint8_t library_wifi_starting(void);
void library_set_wifi_starting(uint8_t n);
bool library_wifi_auto_off(void);
void library_set_wifi_auto_off(bool on);
// True the first time a one-off job with this key runs on this board (then never again)
bool library_once(const char *key);
uint8_t library_lang(void);
esp_err_t library_set_lang(uint8_t lang);
uint8_t library_note_names(void);
esp_err_t library_set_note_names(uint8_t mode);

// Game options (own NVS key): level in bits 0-1 (LIBRARY_GAME_EASY..HARD), flags
#define LIBRARY_GAME_EASY      0       // wide window, 7 lives
#define LIBRARY_GAME_NORMAL    1       // 200 ms, 5 lives
#define LIBRARY_GAME_HARD      2       // tight window, 3 lives
#define LIBRARY_GAME_LEVEL(g)  ((g) & 0x03)
#define LIBRARY_GAME_SOUNDS    0x04    // catch / miss sounds
#define LIBRARY_GAME_SPEEDUP   0x08    // faster with every 10 hits in a row
#define LIBRARY_GAME_DEFAULT   (LIBRARY_GAME_NORMAL | LIBRARY_GAME_SOUNDS)
uint8_t library_game(void);
// The song and mode chosen last (kept over restarts); "" / 0 none
void library_last_choice(char *song, size_t len, uint8_t *mode);
void library_set_last_choice(const char *song, uint8_t mode);
esp_err_t library_set_game(uint8_t game);

// The metronome, per player (own NVS key "metroN"): its level for every mode that plays in
// time (Free play, Follow, Train, Game), and Free play's tempo (songs keep their own).
// A change is kept in RAM and written with the settings (library_settings_flush: the
// screen changes), as flash writes gap the audio.
#define LIBRARY_METRO_OFF          0
#define LIBRARY_METRO_SOFT         1
#define LIBRARY_METRO_LOUD         2
#define LIBRARY_METRO_BPM_MIN      40
#define LIBRARY_METRO_BPM_MAX      208
#define LIBRARY_METRO_BPM_DEFAULT  90
uint8_t library_metronome(void);
uint8_t library_metronome_bpm(void);
void library_set_metronome(uint8_t level, uint8_t bpm);

// Touch calibration (own NVS key); false when the panel was never calibrated
bool library_touch_cal(touch_cal_t *out);
esp_err_t library_touch_cal_save(const touch_cal_t *cal);
