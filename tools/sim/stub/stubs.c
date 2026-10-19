// What the GUI code needs from the rest of the firmware: just enough to draw
#include <string.h>
#include "app_state.h"
#include "library.h"
#include "synth.h"
#include "gui_internal.h"
#include "esp_random.h"

app_state_t g_state;
gui_ctx_t g_gui;
uint32_t sim_now_ms;
static library_beetles_t s_bt;
static app_settings_t s_settings = {.name = "ANNA"};

uint32_t gui_now_ms(void) { return sim_now_ms; }
void gui_toast(const char *text) {}
void gui_modal_begin(void) {}
void gui_modal_end(void) {}
void gui_show(scr_id_t id) {}
scr_id_t gui_current(void) { return SCR_BEETLES; }
void gui_open_wifi_settings(void) {}
uint32_t esp_random(void) { return 12345; }
void synth_sfx(synth_sfx_t kind) {}
library_beetles_t *library_beetles(void) { return &s_bt; }
static library_course_t s_course = {.l = {{"ANNA", 3}, {"DENIS", 0}}, .current = 0};
library_course_t *library_course(void) { return &s_course; }
esp_err_t library_course_save(void) { return ESP_OK; }
esp_err_t library_beetles_save(void) { return ESP_OK; }
int library_profile(void) { return s_course.current; }
int library_profile_count(void)
{
    int n = 0;
    for (int i = 0; i < LIBRARY_LEARNERS; i++) n += s_course.l[i].name[0] != 0;
    return n;
}
void library_set_profile(int p) { s_course.current = (uint8_t)p; }
int library_profile_add(const char *name) { return -1; }
const app_settings_t *library_settings(void) { return &s_settings; }
uint8_t library_game(void) { return 0; }
esp_err_t library_history_add(history_rec_t *rec) { return ESP_OK; }
uint8_t library_note_names(void) { return 0; }
int synth_patch_id(int i) { return i; }
int synth_patch_count(void) { return 6; }
const char *synth_patch_name(int i) { return "Piano"; }
static library_song_t s_song = {.title = "Für Elise (theme)", .level = 2, .builtin = true, .ts_num = 3, .ts_den = 8, .bpm = 70};
int library_best(const library_song_t *e, int mode, int level) { return 86; }
bool library_storage_ok(void) { return true; }
int library_count(void) { return 8; }
static library_song_t s_course_song = {.title = "Jingle Bells (chorus)", .level = 1, .builtin = true, .ts_num = 4, .ts_den = 4, .bpm = 90};
const library_song_t *library_get(int idx) { return idx == 100 ? &s_course_song : &s_song; }
int library_find(const char *name) { return 100; }
int library_week_mask(void) { return 0x15; }
uint32_t library_run_count(void) { return 12; }
void gui_start_mode(practice_mode_t mode) {}
bool gui_select_song(int idx) { return true; }

int net_log_rssi(void) { return g_state.wifi_state == WIFI_STATE_UP ? -58 : 0; }
void gui_set_instrument(int idx) { g_state.instrument = idx; }
void net_log_start_now(void) {}
esp_err_t library_set_wifi_off(bool off) { (void)off; return 0; }
bool library_wifi_auto_off(void) { return false; }
void library_set_wifi_auto_off(bool on) { (void)on; }
