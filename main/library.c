// Songs, practice history and settings (see library.h).

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "app_state.h"
#include "library.h"
#include "netutil.h"
#include "practice.h"

static const char *TAG = "LIBRARY";

#define FS_BASE        "/fs"
#define SONG_DIR       FS_BASE "/songs"
#define HISTORY_FILE   FS_BASE "/history.txt"
#define RECORDS_FILE   FS_BASE "/records.txt"   // Game bests per song and level (history format)
#define HISTORY_MAX    (48 * 1024)        // trimmed to the newer half beyond this
#define SONG_FILE_MAX  (256 * 1024)
#define NVS_NS         "pytanyano"
#define RECENT_TIMES   32             // days with runs kept for the week view (newest)
#define CLOCK_VALID    1700000000u    // Unix time later than this: the clock was set
#define SETTINGS_VER   3              // bump when app_settings_t changes

// Generated from assets/songs by main/CMakeLists.txt
typedef struct {
    const char *name;
    const uint8_t *data;
    size_t len;
} builtin_song_t;
extern const builtin_song_t g_builtin_songs[];
extern const int g_builtin_song_count;

static EXT_RAM_BSS_ATTR library_song_t s_songs[LIBRARY_MAX_SONGS];   // (PSRAM: internal RAM is scarce)
static int s_count;
static bool s_fs_ok;
static app_settings_t s_settings;
static uint8_t s_hint_modes = LIBRARY_HINTS_DEFAULT;
static uint8_t s_lang, s_note_names, s_wifi_off;
static uint8_t s_game = LIBRARY_GAME_DEFAULT;
static library_beetles_t s_beetles;
static library_course_t s_course;
static touch_cal_t s_touch_cal;
static bool s_touch_cal_ok;
static uint32_t s_hist_seq;
// Per profile: a ring of the newest runs' end times, the runs so far
static uint32_t s_recent_times[LIBRARY_LEARNERS][RECENT_TIMES];
static int s_recent_n[LIBRARY_LEARNERS];
static uint32_t s_runs[LIBRARY_LEARNERS];

static int32_t local_day(time_t t);
static void name_profile(const char *name);
static void load_profile(void);

// The metronome of the current profile (see library_set_metronome)
static uint8_t s_metro, s_metro_bpm = LIBRARY_METRO_BPM_DEFAULT;
static bool s_metro_dirty;

// Whose run a record is: older lines (no profile) are the first profile's
static int prof_of(const history_rec_t *r)
{
    return r->profile >= 0 && r->profile < LIBRARY_LEARNERS ? r->profile : 0;
}

static int cur(void)
{
    return s_course.current < LIBRARY_LEARNERS ? s_course.current : 0;
}

// One entry per day (the newest run of it), so a busy week keeps all its days
static void remember_time(int p, uint32_t t)
{
    if (t < CLOCK_VALID) return;
    uint32_t *times = s_recent_times[p];
    if (s_recent_n[p] > 0) {
        uint32_t *last = &times[(s_recent_n[p] - 1) % RECENT_TIMES];
        if (local_day((time_t)*last) == local_day((time_t)t)) {
            *last = t;
            return;
        }
    }
    times[s_recent_n[p] % RECENT_TIMES] = t;
    s_recent_n[p]++;
}

static const app_settings_t s_default_settings = {
    .tempo_pct = 100,
    .hands = PRACTICE_HANDS_BOTH,
    .train_patience = LIBRARY_PATIENCE_DEFAULT,
    .count_in = true,
    .autoplay_other_hand = true,
    .instrument = 0,
};

// --------------------------------------------------------------------------- files

static uint8_t *read_file(const char *path, size_t *len_out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = NULL;
    if (len >= 0 && len <= SONG_FILE_MAX + HISTORY_MAX) {
        buf = heap_caps_malloc(len ? len : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!buf) buf = malloc(len ? len : 1);
        if (buf && fread(buf, 1, len, f) != (size_t)len) {
            free(buf);
            buf = NULL;
        }
    }
    fclose(f);
    if (buf) *len_out = (size_t)len;
    return buf;
}

// Song file names: letters, digits, '-', '_', '.', ending in .abc or .mid
static bool valid_name(const char *name)
{
    return nu_song_name_valid(name, LIBRARY_NAME_LEN);
}

// --------------------------------------------------------------------------- index

static void describe(library_song_t *e, const song_t *s)
{
    strlcpy(e->title, s->title[0] ? s->title : e->name, sizeof(e->title));
    e->ts_num = s->ts_num;
    e->ts_den = s->ts_den;
    e->bpm = (uint16_t)(song_bpm(s) + 0.5f);
    e->n_notes = (uint16_t)s->n_notes;
    e->level = (uint8_t)song_level(s);
    bool left = false, right = false;
    for (uint32_t i = 0; i < s->n_notes; i++) {
        if (s->notes[i].staff == STAFF_BASS) left = true;
        else right = true;
    }
    e->two_hands = left && right;
    e->left_only = left && !right;
}

static void add_entry(const char *name, bool builtin, const uint8_t *data, size_t len)
{
    if (s_count >= LIBRARY_MAX_SONGS) return;
    library_song_t *e = &s_songs[s_count];
    memset(e, 0, sizeof(*e));
    strlcpy(e->name, name, sizeof(e->name));
    e->builtin = builtin;
    for (int m = 0; m < 4; m++) e->best[m] = -1;
    memset(e->bests, 0xFF, sizeof(e->bests));          // (-1 each)
    for (int l = 0; l < 3; l++) e->game_best[l] = -1;
    song_t s;
    song_status_t st;
    if (song_parse(data, len, &s, &st) != SONG_OK) {
        ESP_LOGW(TAG, "%s: %s (line %d) - skipped", name, st.msg, st.line);
        return;
    }
    describe(e, &s);
    song_free(&s);
    s_count++;
}

static int cmp_entry(const void *a, const void *b)
{
    const library_song_t *x = a, *y = b;
    if (x->builtin != y->builtin) return x->builtin ? -1 : 1;   // demo songs first
    return strcmp(x->name, y->name);
}

// Replace path with tmp in one step (LittleFS renames over an existing file
// atomically: a power cut leaves the old or the new one, never neither)
static bool replace_file(const char *tmp, const char *path)
{
    if (rename(tmp, path) == 0) return true;
    remove(path);                      // a file system that won't rename over a file
    return rename(tmp, path) == 0;
}

// A run's result into its song's bests and records; true when a best or a Game
// record changed (they are kept in RECORDS_FILE too: the history gets trimmed)
static bool note_result(const history_rec_t *r)
{
    int idx = library_find(r->song);
    if (idx < 0 || r->mode >= 4) return false;
    library_song_t *e = &s_songs[idx];
    bool changed = false;
    int p = prof_of(r);
    if (r->accuracy > e->bests[p][r->mode]) {
        e->bests[p][r->mode] = r->accuracy;
        if (p == cur()) e->best[r->mode] = r->accuracy;
        changed = true;
    }
    if (r->mode != PRACTICE_GAME || r->level < 0 || r->level > 2) return changed;
    int l = r->level;
    if (r->accuracy > e->game_best[l]) {
        e->game_best[l] = r->accuracy;
        changed = true;
    }
    if (r->score > e->game_record[l]) {
        e->game_record[l] = r->score;
        strlcpy(e->game_holder[l], r->player, sizeof(e->game_holder[l]));
        changed = true;
    }
    return changed;
}

// The history file is trimmed when it grows: Game records live in their own file,
// rewritten when one changes (a line per song and level, history format)
static void save_records(void)
{
    if (!s_fs_ok) return;
    FILE *f = fopen(RECORDS_FILE ".tmp", "wb");
    if (!f) return;
    bool ok = true;
    for (int i = 0; i < s_count && ok; i++) {
        const library_song_t *e = &s_songs[i];
        // Follow and Train bests, each profile's (Free play has no accuracy; Game's are
        // per level below, the device's)
        for (int p = 0; p < LIBRARY_LEARNERS; p++) {
            for (int m = PRACTICE_FOLLOW; m <= PRACTICE_TRAIN && ok; m++) {
                if (e->bests[p][m] < 0) continue;
                history_rec_t r = {.mode = (uint8_t)m, .accuracy = e->bests[p][m], .timing_ms = -1,
                                   .duration_pct = -1, .tempo_bpm = -1, .level = -1, .profile = (int8_t)p};
                strlcpy(r.song, e->name, sizeof(r.song));
                char line[HISTORY_LINE_MAX];
                size_t n = history_format(line, sizeof(line), &r);
                if (n) ok = fwrite(line, 1, n, f) == n;
            }
        }
        for (int l = 0; l < 3; l++) {
            if (e->game_best[l] < 0 && e->game_record[l] == 0) continue;
            history_rec_t r = {.mode = PRACTICE_GAME, .accuracy = e->game_best[l], .timing_ms = -1,
                               .duration_pct = -1, .tempo_bpm = -1, .score = e->game_record[l], .level = (int8_t)l,
                               .profile = -1};
            strlcpy(r.song, e->name, sizeof(r.song));
            strlcpy(r.player, e->game_holder[l], sizeof(r.player));
            char line[HISTORY_LINE_MAX];
            size_t n = history_format(line, sizeof(line), &r);
            if (n) ok = fwrite(line, 1, n, f) == n;
        }
    }
    ok = (fclose(f) == 0) && ok;
    if (ok) replace_file(RECORDS_FILE ".tmp", RECORDS_FILE);
    else remove(RECORDS_FILE ".tmp");
}

static void load_records(void)
{
    size_t len;
    char *buf = (char *)read_file(RECORDS_FILE, &len);
    if (!buf) return;
    for (size_t i = 0; i < len;) {
        size_t j = i;
        while (j < len && buf[j] != '\n') j++;
        history_rec_t r;
        if (history_parse(buf + i, j - i, &r)) note_result(&r);
        i = j + 1;
    }
    free(buf);
}

int library_best(const library_song_t *e, int mode, int level)
{
    if (!e || mode < 0 || mode >= 4) return -1;
    if (mode == PRACTICE_GAME && level >= 0 && level <= 2) return e->game_best[level];
    return e->best[mode];
}

static void apply_history_bests(void)
{
    size_t len;
    char *buf = (char *)read_file(HISTORY_FILE, &len);
    if (!buf) return;
    size_t i = 0;
    while (i < len) {
        size_t j = i;
        while (j < len && buf[j] != '\n') j++;
        history_rec_t r;
        if (history_parse(buf + i, j - i, &r)) {
            if (r.seq > s_hist_seq) s_hist_seq = r.seq;
            remember_time(prof_of(&r), r.time);
            s_runs[prof_of(&r)]++;
            note_result(&r);
        }
        i = j + 1;
    }
    free(buf);
}

static void scan(void)
{
    s_count = 0;
    memset(s_recent_n, 0, sizeof(s_recent_n));
    memset(s_runs, 0, sizeof(s_runs));
    for (int i = 0; i < g_builtin_song_count; i++) {
        add_entry(g_builtin_songs[i].name, true, g_builtin_songs[i].data, g_builtin_songs[i].len);
    }
    if (s_fs_ok) {
        DIR *d = opendir(SONG_DIR);
        struct dirent *de;
        while (d && (de = readdir(d)) != NULL) {
            if (!valid_name(de->d_name)) continue;
            char path[sizeof(SONG_DIR) + 260];
            snprintf(path, sizeof(path), SONG_DIR "/%s", de->d_name);
            size_t len;
            uint8_t *data = read_file(path, &len);
            if (data) {
                add_entry(de->d_name, false, data, len);
                free(data);
            }
        }
        if (d) closedir(d);
    }
    qsort(s_songs, s_count, sizeof(s_songs[0]), cmp_entry);
    apply_history_bests();
    load_records();
    ESP_LOGI(TAG, "%d songs (%d built in)", s_count, g_builtin_song_count);
}

// --------------------------------------------------------------------------- settings

static void load_settings(void)
{
    memset(&s_beetles, 0, sizeof(s_beetles));         // nothing stored: level 1, never played
    memset(s_beetles.best, 255, sizeof(s_beetles.best));
    s_settings = s_default_settings;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    uint8_t ver = 0;
    app_settings_t tmp;
    size_t len = sizeof(tmp);
    if (nvs_get_u8(h, "set_ver", &ver) == ESP_OK && ver == SETTINGS_VER &&
        nvs_get_blob(h, "settings", &tmp, &len) == ESP_OK && len == sizeof(tmp)) {
        tmp.wifi_ssid[sizeof(tmp.wifi_ssid) - 1] = '\0';
        tmp.wifi_pass[sizeof(tmp.wifi_pass) - 1] = '\0';
        tmp.name[sizeof(tmp.name) - 1] = '\0';
        if (tmp.tempo_pct < 40 || tmp.tempo_pct > 150) tmp.tempo_pct = 100;
        if ((tmp.hands & PRACTICE_HANDS_BOTH) == 0) tmp.hands = PRACTICE_HANDS_BOTH;
        if (tmp.view > 2) tmp.view = 0;
        if (!LIBRARY_PATIENCE_VALID(tmp.train_patience)) tmp.train_patience = LIBRARY_PATIENCE_DEFAULT;
        s_settings = tmp;
    }
    // Wi-Fi credentials have their own keys, so a settings layout change keeps them
    size_t n = sizeof(s_settings.wifi_ssid);
    if (nvs_get_str(h, "wifi_ssid", s_settings.wifi_ssid, &n) != ESP_OK) s_settings.wifi_ssid[0] = '\0';
    n = sizeof(s_settings.wifi_pass);
    if (nvs_get_str(h, "wifi_pass", s_settings.wifi_pass, &n) != ESP_OK) s_settings.wifi_pass[0] = '\0';
    n = sizeof(s_settings.name);
    if (nvs_get_str(h, "name", s_settings.name, &n) != ESP_OK) s_settings.name[0] = '\0';
    if (nvs_get_u8(h, "hints", &s_hint_modes) != ESP_OK) s_hint_modes = LIBRARY_HINTS_DEFAULT;
    if (nvs_get_u8(h, "lang", &s_lang) != ESP_OK) s_lang = 0;
    if (nvs_get_u8(h, "wifi_off", &s_wifi_off) != ESP_OK) s_wifi_off = 0;
    len = sizeof(s_course);
    if (nvs_get_blob(h, "course", &s_course, &len) != ESP_OK || len != sizeof(s_course)) {
        memset(&s_course, 0, sizeof(s_course));
    }
    for (int i = 0; i < LIBRARY_LEARNERS; i++) s_course.l[i].name[HISTORY_NAME_LEN - 1] = '\0';
    if (s_course.current >= LIBRARY_LEARNERS) s_course.current = 0;
    if (nvs_get_u8(h, "game", &s_game) != ESP_OK || LIBRARY_GAME_LEVEL(s_game) > LIBRARY_GAME_HARD) {
        s_game = LIBRARY_GAME_DEFAULT;
    }
    if (nvs_get_u8(h, "notenames", &s_note_names) != ESP_OK || s_note_names > LIBRARY_NOTES_SOLFEGE) s_note_names = 0;
    len = sizeof(s_touch_cal);
    s_touch_cal_ok = nvs_get_blob(h, "touch_cal", &s_touch_cal, &len) == ESP_OK && len == sizeof(s_touch_cal) &&
                     s_touch_cal.x_max > s_touch_cal.x_min && s_touch_cal.y_max > s_touch_cal.y_min;
    nvs_close(h);
}

const app_settings_t *library_settings(void)
{
    return &s_settings;
}

// --------------------------------------------------------------------------- profiles

// A profile's practice preferences (own NVS key "prefsN"): app_settings_t's fields of
// the same names
typedef struct {
    uint8_t tempo_pct, hands;
    uint8_t train_patience;            // (was bool wait_for_notes: the same byte)
    bool count_in, autoplay_other_hand;
    uint8_t view;
} prefs_t;

// Profile 0 keeps the keys from before profiles ("beetles"): its progress stays
static void beetles_key(int p, char *key, size_t len)
{
    if (p == 0) snprintf(key, len, "beetles");
    else snprintf(key, len, "beetles%d", p);
}

static void prefs_key(int p, char *key, size_t len)
{
    snprintf(key, len, "prefs%d", p);
}

static void prefs_from(prefs_t *pr, const app_settings_t *s)
{
    *pr = (prefs_t){s->tempo_pct, s->hands, s->train_patience, s->count_in, s->autoplay_other_hand, s->view};
}

static void prefs_to(app_settings_t *s, const prefs_t *pr)
{
    s->tempo_pct = pr->tempo_pct >= 40 && pr->tempo_pct <= 150 ? pr->tempo_pct : 100;
    s->hands = pr->hands & PRACTICE_HANDS_BOTH ? pr->hands : PRACTICE_HANDS_BOTH;
    s->train_patience = LIBRARY_PATIENCE_VALID(pr->train_patience) ? pr->train_patience : LIBRARY_PATIENCE_DEFAULT;
    s->count_in = pr->count_in;
    s->autoplay_other_hand = pr->autoplay_other_hand;
    s->view = pr->view <= 2 ? pr->view : 0;
}

// The current profile's progress and preferences into RAM; a profile never played
// starts afresh (profile 0 with no preferences of its own: the device's settings, as
// before profiles)
static void load_profile(void)
{
    int p = cur();
    memset(&s_beetles, 0, sizeof(s_beetles));         // nothing stored: level 1, never played
    memset(s_beetles.best, 255, sizeof(s_beetles.best));
    nvs_handle_t h;
    bool open = nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK;
    char key[16];
    beetles_key(p, key, sizeof(key));
    size_t len = sizeof(s_beetles);
    if (!open || nvs_get_blob(h, key, &s_beetles, &len) != ESP_OK || len != sizeof(s_beetles)) {
        memset(&s_beetles, 0, sizeof(s_beetles));
        memset(s_beetles.best, 255, sizeof(s_beetles.best));
    }
    // Damaged values: within the levels there are, percentages up to 100
    if (s_beetles.unlocked >= LIBRARY_BEETLE_LEVELS) s_beetles.unlocked = 0;
    for (int i = 0; i < LIBRARY_BEETLE_LEVELS; i++) {
        if (s_beetles.best[i] > 100) s_beetles.best[i] = 255;
    }
    prefs_t pr;
    prefs_key(p, key, sizeof(key));
    len = sizeof(pr);
    if (open && nvs_get_blob(h, key, &pr, &len) == ESP_OK && len == sizeof(pr)) {
        prefs_to(&s_settings, &pr);
    } else if (p != 0) {
        prefs_from(&pr, &s_default_settings);
        prefs_to(&s_settings, &pr);
    }
    if (open) nvs_close(h);
    if (s_course.l[p].name[0]) strlcpy(s_settings.name, s_course.l[p].name, sizeof(s_settings.name));
    else if (p != 0) s_settings.name[0] = '\0';
    for (int i = 0; i < s_count; i++) memcpy(s_songs[i].best, s_songs[i].bests[p], sizeof(s_songs[i].best));
    // The metronome: level (low byte) and Free play's tempo (high byte); none stored: off
    s_metro = LIBRARY_METRO_OFF;
    s_metro_bpm = LIBRARY_METRO_BPM_DEFAULT;
    s_metro_dirty = false;
    snprintf(key, sizeof(key), "metro%d", p);
    uint16_t m;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u16(h, key, &m) == ESP_OK) {
            uint8_t lv = m & 0xFF, bpm = m >> 8;
            if (lv <= LIBRARY_METRO_LOUD) s_metro = lv;
            if (bpm >= LIBRARY_METRO_BPM_MIN && bpm <= LIBRARY_METRO_BPM_MAX) s_metro_bpm = bpm;
        }
        nvs_close(h);
    }
}

uint8_t library_metronome(void)
{
    return s_metro;
}

uint8_t library_metronome_bpm(void)
{
    return s_metro_bpm;
}

void library_set_metronome(uint8_t level, uint8_t bpm)
{
    if (level > LIBRARY_METRO_LOUD) level = LIBRARY_METRO_OFF;
    if (bpm < LIBRARY_METRO_BPM_MIN) bpm = LIBRARY_METRO_BPM_MIN;
    if (bpm > LIBRARY_METRO_BPM_MAX) bpm = LIBRARY_METRO_BPM_MAX;
    if (level == s_metro && bpm == s_metro_bpm) return;
    s_metro = level;
    s_metro_bpm = bpm;
    s_metro_dirty = true;
}

static void metro_flush(void)
{
    if (!s_metro_dirty) return;
    s_metro_dirty = false;
    char key[16];
    snprintf(key, sizeof(key), "metro%d", cur());
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_u16(h, key, (uint16_t)(s_metro | (s_metro_bpm << 8))) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

int library_profile(void)
{
    return cur();
}

int library_profile_count(void)
{
    int n = 0;
    for (int i = 0; i < LIBRARY_LEARNERS; i++) n += s_course.l[i].name[0] != '\0';
    return n;
}

void library_set_profile(int p)
{
    if (p < 0 || p >= LIBRARY_LEARNERS) return;
    library_settings_flush();                       // the last one's preferences kept
    if (p == cur()) return;
    s_course.current = (uint8_t)p;
    library_course_save();
    load_profile();
    ESP_LOGI(TAG, "profile %d", p);
}

int library_profile_add(const char *name)
{
    if (!name || !name[0]) return -1;
    int k = 0;
    while (k < LIBRARY_LEARNERS && s_course.l[k].name[0]) k++;
    if (k >= LIBRARY_LEARNERS) return -1;
    library_settings_flush();
    memset(&s_course.l[k], 0, sizeof(s_course.l[k]));
    strlcpy(s_course.l[k].name, name, sizeof(s_course.l[k].name));
    s_course.current = (uint8_t)k;
    library_course_save();
    load_profile();
    return k;
}

// The keyboard's volume slider, last seen (one for the device): a controller sends it only
// when it moves, so after a restart or re-plug this is the best guess. -2: not read yet.
static int s_slider_saved = -2;

int library_slider(void)
{
    if (s_slider_saved == -2) {
        s_slider_saved = -1;
        nvs_handle_t h;
        uint8_t v;
        if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
            if (nvs_get_u8(h, "slider", &v) == ESP_OK && v <= 100) s_slider_saved = v;
            nvs_close(h);
        }
    }
    return s_slider_saved;
}

static void slider_flush(void)
{
    int now = g_state.slider_pct;
    if (now < 0 || now == library_slider()) return;
    s_slider_saved = now;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_u8(h, "slider", (uint8_t)now) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

static bool s_settings_dirty;

void library_settings_save_later(const app_settings_t *s)
{
    s_settings = *s;
    s_settings_dirty = true;
}

esp_err_t library_settings_flush(void)
{
    metro_flush();                                  // (before a profile change: it is that player's)
    slider_flush();
    if (!s_settings_dirty) return ESP_OK;
    app_settings_t s = s_settings;
    return library_settings_save(&s);
}

esp_err_t library_settings_save(const app_settings_t *s)
{
    s_settings_dirty = false;
    s_settings = *s;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, "set_ver", SETTINGS_VER);
    if (err == ESP_OK) err = nvs_set_blob(h, "settings", s, sizeof(*s));
    // ... and the current profile's preferences
    prefs_t pr;
    prefs_from(&pr, s);
    char key[16];
    prefs_key(cur(), key, sizeof(key));
    if (err == ESP_OK) err = nvs_set_blob(h, key, &pr, sizeof(pr));
    if (err == ESP_OK) err = nvs_set_str(h, "wifi_ssid", s->wifi_ssid);
    if (err == ESP_OK) err = nvs_set_str(h, "wifi_pass", s->wifi_pass);
    if (err == ESP_OK) err = nvs_set_str(h, "name", s->name);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    name_profile(s->name);
    return err;
}

uint8_t library_hint_modes(void)
{
    return s_hint_modes;
}

esp_err_t library_set_hint_modes(uint8_t mask)
{
    s_hint_modes = mask;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, "hints", mask);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

static esp_err_t save_u8(const char *key, uint8_t v)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_u8(h, key, v);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

static uint8_t get_u8(const char *key)
{
    nvs_handle_t h;
    uint8_t v = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u8(h, key, &v) != ESP_OK) v = 0;
        nvs_close(h);
    }
    return v;
}

uint8_t library_wifi_starting(void)
{
    return get_u8("wifi_start");
}

void library_set_wifi_starting(uint8_t n)
{
    save_u8("wifi_start", n);
}

bool library_wifi_auto_off(void)
{
    return get_u8("wifi_auto") != 0;
}

void library_set_wifi_auto_off(bool on)
{
    save_u8("wifi_auto", on);
}

bool library_wifi_off(void)
{
    return s_wifi_off != 0;
}

esp_err_t library_set_wifi_off(bool off)
{
    s_wifi_off = off;
    return save_u8("wifi_off", off);
}

bool library_once(const char *key)
{
    nvs_handle_t h;
    uint8_t done = 0;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u8(h, key, &done) != ESP_OK) done = 0;
        nvs_close(h);
    }
    if (done) return false;
    save_u8(key, 1);
    return true;
}

uint8_t library_lang(void)
{
    return s_lang;
}

esp_err_t library_set_lang(uint8_t lang)
{
    s_lang = lang;
    return save_u8("lang", lang);
}

void library_last_choice(char *song, size_t len, uint8_t *mode)
{
    song[0] = '\0';
    *mode = 0;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) return;
    size_t n = len;
    if (nvs_get_str(h, "last_song", song, &n) != ESP_OK) song[0] = '\0';
    if (nvs_get_u8(h, "last_mode", mode) != ESP_OK || *mode >= PRACTICE_MODE_COUNT) *mode = 0;
    nvs_close(h);
}

void library_set_last_choice(const char *song, uint8_t mode)
{
    // Written only when it changes (flash wear; and never while a song plays)
    static char s_song[LIBRARY_NAME_LEN];
    static int s_mode = -1;
    if (strcmp(s_song, song) == 0 && s_mode == mode) return;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_str(h, "last_song", song) == ESP_OK && nvs_set_u8(h, "last_mode", mode) == ESP_OK &&
        nvs_commit(h) == ESP_OK) {
        strlcpy(s_song, song, sizeof(s_song));
        s_mode = mode;
    }
    nvs_close(h);
}

// The name in the settings is the current profile's: a new one names it (nobody named
// yet: the first profile gets it), and renames it
static void name_profile(const char *name)
{
    library_learner_t *l = &s_course.l[cur()];
    if (!name[0] || strcmp(l->name, name) == 0) return;
    strlcpy(l->name, name, sizeof(l->name));
    library_course_save();
}

library_beetles_t *library_beetles(void)
{
    return &s_beetles;
}

library_course_t *library_course(void)
{
    return &s_course;
}

esp_err_t library_course_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "course", &s_course, sizeof(s_course));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t library_beetles_save(void)
{
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    char key[16];
    beetles_key(cur(), key, sizeof(key));
    err = nvs_set_blob(h, key, &s_beetles, sizeof(s_beetles));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

uint8_t library_game(void)
{
    return s_game;
}

esp_err_t library_set_game(uint8_t game)
{
    s_game = game;
    return save_u8("game", game);
}

uint8_t library_note_names(void)
{
    return s_note_names;
}

esp_err_t library_set_note_names(uint8_t mode)
{
    s_note_names = mode;
    return save_u8("notenames", mode);
}

bool library_touch_cal(touch_cal_t *out)
{
    if (s_touch_cal_ok) *out = s_touch_cal;
    return s_touch_cal_ok;
}

esp_err_t library_touch_cal_save(const touch_cal_t *cal)
{
    s_touch_cal = *cal;
    s_touch_cal_ok = true;
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, "touch_cal", cal, sizeof(*cal));
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

// --------------------------------------------------------------------------- public

esp_err_t library_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    load_settings();
    // Before profiles: the name given is the first profile's, the settings its preferences
    if (library_profile_count() == 0 && s_settings.name[0]) {
        s_course.current = 0;
        name_profile(s_settings.name);
    }
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        prefs_t pr;
        size_t len = sizeof(pr);
        if (nvs_get_blob(h, "prefs0", &pr, &len) != ESP_OK) {
            prefs_from(&pr, &s_settings);
            if (nvs_set_blob(h, "prefs0", &pr, sizeof(pr)) == ESP_OK) nvs_commit(h);
        }
        nvs_close(h);
    }

    esp_vfs_littlefs_conf_t conf = {
        .base_path = FS_BASE,
        .partition_label = "storage",
        .format_if_mount_failed = true,
    };
    err = esp_vfs_littlefs_register(&conf);
    if (err == ESP_OK) {
        mkdir(SONG_DIR, 0775);
        s_fs_ok = true;
        // Leftovers of writes cut short (power cut): never listed, only taking space
        remove(HISTORY_FILE ".tmp");
        remove(RECORDS_FILE ".tmp");
        DIR *d = opendir(SONG_DIR);
        for (struct dirent *de; d && (de = readdir(d)) != NULL;) {
            size_t n = strlen(de->d_name);
            if (n > 4 && strcmp(de->d_name + n - 4, ".tmp") == 0) {
                char path[300];
                snprintf(path, sizeof(path), SONG_DIR "/%s", de->d_name);
                remove(path);
            }
        }
        if (d) closedir(d);
    } else {
        ESP_LOGE(TAG, "storage not available (%s): only built-in songs", esp_err_to_name(err));
    }
    scan();
    load_profile();
    return ESP_OK;
}

bool library_storage_ok(void) { return s_fs_ok; }

bool library_storage_info(size_t *total, size_t *used)
{
    *total = *used = 0;
    return s_fs_ok && esp_littlefs_info("storage", total, used) == ESP_OK;
}

static int32_t local_day(time_t t)
{
    struct tm tm;
    localtime_r(&t, &tm);
    return history_day_number(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

uint32_t library_run_count(void)
{
    return s_runs[cur()];
}

int library_week_mask(void)
{
    time_t now = time(NULL);
    if (now < (time_t)CLOCK_VALID) return -1;
    int p = cur();
    int n = s_recent_n[p] < RECENT_TIMES ? s_recent_n[p] : RECENT_TIMES;
    int32_t days[RECENT_TIMES];
    for (int i = 0; i < n; i++) days[i] = local_day((time_t)s_recent_times[p][i]);
    return history_week_mask(days, n, local_day(now));
}
int library_count(void) { return s_count; }

const library_song_t *library_get(int idx)
{
    return idx >= 0 && idx < s_count ? &s_songs[idx] : NULL;
}

int library_find(const char *name)
{
    for (int i = 0; i < s_count; i++) {
        if (strcmp(s_songs[i].name, name) == 0) return i;
    }
    return -1;
}

song_err_t library_load(int idx, song_t *out, song_status_t *st)
{
    const library_song_t *e = library_get(idx);
    if (!e) return SONG_ERR_FORMAT;
    if (e->builtin) {
        for (int i = 0; i < g_builtin_song_count; i++) {
            if (strcmp(g_builtin_songs[i].name, e->name) == 0) {
                return song_parse(g_builtin_songs[i].data, g_builtin_songs[i].len, out, st);
            }
        }
        return SONG_ERR_FORMAT;
    }
    char path[80];
    snprintf(path, sizeof(path), SONG_DIR "/%s", e->name);
    size_t len;
    uint8_t *data = read_file(path, &len);
    if (!data) return SONG_ERR_FORMAT;
    song_err_t r = song_parse(data, len, out, st);
    free(data);
    return r;
}

song_err_t library_save(const char *name, const uint8_t *data, size_t len, song_status_t *st)
{
    if (st) memset(st, 0, sizeof(*st));
    if (!s_fs_ok || !valid_name(name) || len > SONG_FILE_MAX) {
        if (st) {
            st->code = SONG_ERR_FORMAT;
            strlcpy(st->msg, !s_fs_ok ? "no storage" : len > SONG_FILE_MAX ? "file too big" : "bad file name",
                    sizeof(st->msg));
        }
        return SONG_ERR_FORMAT;
    }
    // A built-in song keeps its name; and only songs that will be listed are stored
    int existing = library_find(name);
    const char *refuse = NULL;
    if (existing >= 0 && s_songs[existing].builtin) refuse = "a built-in song has this name";
    else if (existing < 0 && s_count >= LIBRARY_MAX_SONGS) refuse = "song list is full, delete one first";
    if (refuse) {
        if (st) {
            st->code = SONG_ERR_TOO_BIG;
            strlcpy(st->msg, refuse, sizeof(st->msg));
        }
        return SONG_ERR_TOO_BIG;
    }
    song_t s;
    song_err_t err = song_parse(data, len, &s, st);
    if (err != SONG_OK) return err;

    // Write to a temporary file first, so a power cut never leaves half a song
    char path[80], tmp[84];
    snprintf(path, sizeof(path), SONG_DIR "/%s", name);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f) ok = (fclose(f) == 0) && ok;
    if (ok) ok = replace_file(tmp, path);
    if (!ok) {
        song_free(&s);
        remove(tmp);
        if (st) {
            st->code = SONG_ERR_NOMEM;
            strlcpy(st->msg, "storage full or write error", sizeof(st->msg));
        }
        return SONG_ERR_NOMEM;
    }
    ESP_LOGI(TAG, "saved %s (%u bytes)", name, (unsigned)len);
    // Only this entry changes (a full scan re-reads every song: slow, on the GUI task)
    if (existing >= 0) {
        describe(&s_songs[existing], &s);
    } else {
        library_song_t *e = &s_songs[s_count];
        memset(e, 0, sizeof(*e));
        strlcpy(e->name, name, sizeof(e->name));
        for (int m = 0; m < 4; m++) e->best[m] = -1;
        memset(e->bests, 0xFF, sizeof(e->bests));
        for (int l = 0; l < 3; l++) e->game_best[l] = -1;
        describe(e, &s);
        s_count++;
        qsort(s_songs, s_count, sizeof(s_songs[0]), cmp_entry);
    }
    song_free(&s);
    return SONG_OK;
}

esp_err_t library_delete(const char *name)
{
    if (!s_fs_ok || !valid_name(name)) return ESP_ERR_INVALID_ARG;
    char path[80];
    snprintf(path, sizeof(path), SONG_DIR "/%s", name);
    int idx = library_find(name);
    if (idx >= 0 && s_songs[idx].builtin) return ESP_ERR_INVALID_ARG;
    if (remove(path) != 0) return ESP_ERR_NOT_FOUND;
    if (idx >= 0) {
        memmove(&s_songs[idx], &s_songs[idx + 1], sizeof(s_songs[0]) * (size_t)(s_count - idx - 1));
        s_count--;
    }
    return ESP_OK;
}

// Keep the history file bounded: drop the older half when it grows too large
static void trim_history(void)
{
    struct stat sb;
    if (stat(HISTORY_FILE, &sb) != 0 || sb.st_size < HISTORY_MAX) return;
    size_t len;
    char *buf = (char *)read_file(HISTORY_FILE, &len);
    if (!buf) return;
    size_t cut = len / 2;
    while (cut < len && buf[cut] != '\n') cut++;
    if (cut < len) cut++;
    FILE *f = fopen(HISTORY_FILE ".tmp", "wb");
    if (f) {
        bool ok = fwrite(buf + cut, 1, len - cut, f) == len - cut;
        ok = (fclose(f) == 0) && ok;
        if (ok) replace_file(HISTORY_FILE ".tmp", HISTORY_FILE);
        else remove(HISTORY_FILE ".tmp");
    }
    free(buf);
}

esp_err_t library_reset_progress(void)
{
    for (int i = 0; i < s_count; i++) {
        library_song_t *e = &s_songs[i];
        for (int m = 0; m < 4; m++) e->best[m] = -1;
        memset(e->bests, 0xFF, sizeof(e->bests));
        for (int l = 0; l < 3; l++) {
            e->game_best[l] = -1;
            e->game_record[l] = 0;
            e->game_holder[l][0] = '\0';
        }
    }
    memset(s_recent_n, 0, sizeof(s_recent_n));
    memset(s_runs, 0, sizeof(s_runs));
    // Every profile's Beetles afresh (the current one's last: it stays in RAM)
    int p = cur();
    memset(&s_beetles, 0, sizeof(s_beetles));
    memset(s_beetles.best, 255, sizeof(s_beetles.best));
    for (int i = 0; i < LIBRARY_LEARNERS; i++) {
        s_course.current = (uint8_t)i;
        library_beetles_save();
    }
    s_course.current = (uint8_t)p;
    for (int i = 0; i < LIBRARY_LEARNERS; i++) s_course.l[i].lessons_done = 0;   // (the learners stay)
    library_course_save();
    if (!s_fs_ok) return ESP_OK;
    bool ok = (remove(HISTORY_FILE) == 0 || errno == ENOENT);
    ok = (remove(RECORDS_FILE) == 0 || errno == ENOENT) && ok;
    return ok ? ESP_OK : ESP_FAIL;
}

esp_err_t library_history_add(history_rec_t *rec)
{
    rec->seq = ++s_hist_seq;
    rec->profile = (int8_t)cur();
    time_t now = time(NULL);
    rec->time = now >= (time_t)CLOCK_VALID ? (uint32_t)now : 0;
    remember_time(cur(), rec->time);
    s_runs[cur()]++;
    if (note_result(rec)) save_records();
    if (!s_fs_ok) return ESP_ERR_INVALID_STATE;
    char line[HISTORY_LINE_MAX];
    size_t n = history_format(line, sizeof(line), rec);
    if (n == 0) return ESP_ERR_INVALID_SIZE;
    trim_history();
    FILE *f = fopen(HISTORY_FILE, "ab");
    if (!f) return ESP_FAIL;
    bool ok = fwrite(line, 1, n, f) == n;
    ok = (fclose(f) == 0) && ok;
    return ok ? ESP_OK : ESP_FAIL;
}

int library_history_recent(const char *song, int mode, int profile, history_rec_t *out, int max)
{
    if (max <= 0) return 0;
    size_t len;
    char *buf = (char *)read_file(HISTORY_FILE, &len);
    if (!buf) return 0;
    int count = 0;
    size_t i = 0;
    while (i < len) {
        size_t j = i;
        while (j < len && buf[j] != '\n') j++;
        history_rec_t r;
        if (history_parse(buf + i, j - i, &r) && (!song || strcmp(r.song, song) == 0) && (mode < 0 || r.mode == mode) &&
            (profile < 0 || prof_of(&r) == profile)) {
            // Ring of the newest `max`, put in order below
            out[count % max] = r;
            count++;
        }
        i = j + 1;
    }
    free(buf);
    int n = count < max ? count : max;
    if (count > max) {
        // rotate so the oldest of the kept runs comes first
        history_rec_t *tmp = malloc(sizeof(history_rec_t) * max);
        if (tmp) {
            for (int k = 0; k < max; k++) tmp[k] = out[(count + k) % max];
            memcpy(out, tmp, sizeof(history_rec_t) * max);
            free(tmp);
        }
    }
    return n;
}
