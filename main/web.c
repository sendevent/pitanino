// Web page and API on port 80 (when Wi-Fi is up): songs (list, upload, delete),
// Wi-Fi settings, a live screenshot and remote buttons / test keys.
//
//   GET  /                      the page
//   GET  /api/songs             JSON list
//   POST /api/songs?name=x.abc  upload (body = file), validated by parsing
//   POST /api/songs/delete?name=x.abc
//   GET  /api/state             JSON: keyboard, instrument, volume, Wi-Fi, CPU
//   POST /api/key?k=left|right|up|down|enter|esc
//   POST /api/note?n=60&v=100   press a key (v=0 releases) as if on the keyboard
//   POST /api/wifi              body "ssid\npassword"; applied after a restart
//   POST /api/name              body = the player's name
//   GET  /screenshot.bmp        the screen as a BMP
//
// Library and settings calls run inside the GUI task (gui_run), never here. Errors
// are JSON too ({"ok":false,"error":...}), so the page can always show them.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"

#include "app_state.h"
#include "library.h"
#include "midi.h"
#include "synth.h"
#include "gui.h"
#include "lvgl.h"
#include "web.h"
#include "netutil.h"
#include "esp_timer.h"

static const char *TAG = "WEB";

#define UPLOAD_MAX   (256 * 1024)
#define CALL_TIMEOUT 10000
#define RECV_TIMEOUTS 5            // receive timeouts in a row before a request is dropped
#define WEB_NOTE_MAX_MS 4000       // a web test key still down this long is released

extern const char web_page_html[];   // web_page.c

// --------------------------------------------------------------------------- helpers

static bool query(httpd_req_t *req, const char *key, char *out, size_t len)
{
    char q[160];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) return false;
    return httpd_query_key_value(q, key, out, len) == ESP_OK;
}

static esp_err_t send_json(httpd_req_t *req, const char *json)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}

// {"ok":false,"error":"..."} with an HTTP status
static esp_err_t send_error(httpd_req_t *req, const char *status, const char *msg)
{
    char m[120], json[160];
    nu_json_str(m, sizeof(m), msg);
    snprintf(json, sizeof(json), "{\"ok\":false,\"error\":\"%s\"}", m);
    httpd_resp_set_status(req, status);
    send_json(req, json);
    return ESP_FAIL;
}

static void json_str(char *out, size_t len, const char *s)
{
    nu_json_str(out, len, s);
}

// Requests must be addressed to our IP: a page on a foreign name that was made to
// point here (DNS rebinding) is refused, even though it could send our headers
static bool host_ok(httpd_req_t *req)
{
    char host[64];
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) == ESP_OK &&
        nu_host_allowed(host, g_state.wifi_ip)) {
        return true;
    }
    send_error(req, "403 Forbidden", "wrong host");
    return false;
}

// State-changing requests must carry X-Pyt: 1. The page adds it; a foreign web page in
// the same browser cannot send custom headers to us (no CORS), so it can't make the
// device delete songs or change Wi-Fi behind the user's back.
static bool from_our_page(httpd_req_t *req)
{
    if (!host_ok(req)) return false;
    char v[4];
    if (httpd_req_get_hdr_value_str(req, "X-Pyt", v, sizeof(v)) == ESP_OK && strcmp(v, "1") == 0) return true;
    send_error(req, "403 Forbidden", "missing X-Pyt header");
    return false;
}

// The whole body into buf (len bytes); false if the sender stalls or the connection drops
static bool recv_all(httpd_req_t *req, char *buf, size_t len)
{
    size_t got = 0;
    int timeouts = 0;
    while (got < len) {
        int n = httpd_req_recv(req, buf + got, len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < RECV_TIMEOUTS) continue;
        if (n <= 0) return false;
        timeouts = 0;
        got += (size_t)n;
    }
    return true;
}

// --------------------------------------------------------------------------- songs

typedef struct {
    char *buf;
    size_t len, cap;
} json_job_t;

static void list_songs_job(void *arg)
{
    json_job_t *j = arg;
    size_t o = 0;
    o += snprintf(j->buf + o, j->cap - o, "{\"storage\":%s,\"songs\":[", library_storage_ok() ? "true" : "false");
    for (int i = 0; i < library_count() && o + 300 < j->cap; i++) {
        const library_song_t *e = library_get(i);
        char title[2 * SONG_TITLE_LEN], name[2 * LIBRARY_NAME_LEN];
        json_str(title, sizeof(title), e->title);
        json_str(name, sizeof(name), e->name);
        o += snprintf(j->buf + o, j->cap - o,
                      "%s{\"name\":\"%s\",\"title\":\"%s\",\"builtin\":%s,\"hands\":%d,\"meter\":\"%d/%d\","
                      "\"bpm\":%d,\"notes\":%d,\"best\":[%d,%d,%d,%d],\"game\":[%d,%d,%d]}",
                      i ? "," : "", name, title, e->builtin ? "true" : "false", e->two_hands ? 2 : 1, e->ts_num,
                      e->ts_den, e->bpm, e->n_notes, e->best[0], e->best[1], e->best[2], e->best[3], e->game_best[0],
                      e->game_best[1], e->game_best[2]);
    }
    snprintf(j->buf + o, j->cap - o, "]}");
    j->len = strlen(j->buf);
}

static esp_err_t songs_get(httpd_req_t *req)
{
    if (!host_ok(req)) return ESP_FAIL;
    json_job_t *j = calloc(1, sizeof(*j));
    if (!j) return send_error(req, "500 Internal Server Error", "out of memory");
    j->cap = 24 * 1024;
    j->buf = heap_caps_malloc(j->cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!j->buf) {
        free(j);
        return send_error(req, "500 Internal Server Error", "out of memory");
    }
    j->buf[0] = '\0';
    gui_run_t r = gui_run(list_songs_job, j, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) {      // late: the GUI may still use j, so it stays
            free(j->buf);
            free(j);
        }
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    esp_err_t res = send_json(req, j->buf);
    free(j->buf);
    free(j);
    return res;
}

typedef struct {
    char name[LIBRARY_NAME_LEN];
    uint8_t *data;
    size_t len;
    song_err_t result;
    song_status_t st;
} upload_job_t;

static void upload_job(void *arg)
{
    upload_job_t *j = arg;
    j->result = library_save(j->name, j->data, j->len, &j->st);
    if (j->result == SONG_OK) gui_library_changed();
}

static esp_err_t songs_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    upload_job_t *j = calloc(1, sizeof(*j));
    if (!j) return send_error(req, "500 Internal Server Error", "out of memory");
    if (!query(req, "name", j->name, sizeof(j->name)) || !nu_song_name_valid(j->name, sizeof(j->name))) {
        free(j);
        return send_error(req, "400 Bad Request", "file name: letters, digits, - _ . up to 39, .abc or .mid");
    }
    if (req->content_len == 0 || req->content_len > UPLOAD_MAX) {
        free(j);
        return send_error(req, "400 Bad Request", "the file must be 1 byte to 256 KB");
    }
    j->len = req->content_len;
    j->data = heap_caps_malloc(j->len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!j->data) {
        free(j);
        return send_error(req, "500 Internal Server Error", "out of memory");
    }
    if (!recv_all(req, (char *)j->data, j->len)) {
        free(j->data);
        free(j);
        return ESP_FAIL;                    // the connection is gone: nobody to answer
    }
    gui_run_t r = gui_run(upload_job, j, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) {
            free(j->data);
            free(j);
        }
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    char msg[160];
    if (j->result == SONG_OK) {
        snprintf(msg, sizeof(msg), "{\"ok\":true}");
    } else {
        char m[120];
        json_str(m, sizeof(m), j->st.msg[0] ? j->st.msg : song_err_name(j->result));
        snprintf(msg, sizeof(msg), "{\"ok\":false,\"line\":%d,\"error\":\"%s\"}", j->st.line, m);
    }
    free(j->data);
    free(j);
    return send_json(req, msg);
}

typedef struct {
    char name[LIBRARY_NAME_LEN];
    esp_err_t result;
} delete_job_t;

static void delete_job(void *arg)
{
    delete_job_t *j = arg;
    if (gui_song_in_use(j->name)) {
        j->result = ESP_ERR_INVALID_STATE;
        return;
    }
    j->result = library_delete(j->name);
    if (j->result == ESP_OK) gui_library_changed();
}

static esp_err_t songs_delete(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    delete_job_t *j = calloc(1, sizeof(*j));
    if (!j) return send_error(req, "500 Internal Server Error", "out of memory");
    if (!query(req, "name", j->name, sizeof(j->name))) {
        free(j);
        return send_error(req, "400 Bad Request", "need ?name=");
    }
    gui_run_t r = gui_run(delete_job, j, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) free(j);
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    esp_err_t res = j->result == ESP_OK ? send_json(req, "{\"ok\":true}")
                    : j->result == ESP_ERR_INVALID_STATE ? send_error(req, "409 Conflict", "it is being played right now")
                                                         : send_error(req, "400 Bad Request", "cannot delete that song");
    free(j);
    return res;
}

// --------------------------------------------------------------------------- progress

#define HISTORY_SHOWN 40

static void history_job(void *arg)
{
    json_job_t *j = arg;
    // Reading the whole history file would stall the screen mid-song: later
    if (gui_playing()) {
        snprintf(j->buf, j->cap, "{\"playing\":true}");
        return;
    }
    history_rec_t *runs = malloc(sizeof(history_rec_t) * HISTORY_SHOWN);
    int n = runs ? library_history_recent(NULL, -1, -1, runs, HISTORY_SHOWN) : 0;
    const app_settings_t *set = library_settings();
    static const char *const patience[] = {"none", "half_beat", "beat", "2_beats", "always"};
    size_t o = (size_t)snprintf(j->buf, j->cap,
                                "{\"settings\":{\"tempo\":%d,\"hands\":%d,\"train_patience\":\"%s\",\"count_in\":%s,"
                                "\"other_hand\":%s,\"hints\":%d,\"game\":%d,\"lang\":%d,\"notes\":%d},\"runs\":[",
                                set->tempo_pct, set->hands,
                                patience[LIBRARY_PATIENCE_VALID(set->train_patience)
                                             ? set->train_patience - LIBRARY_PATIENCE_NONE
                                             : LIBRARY_PATIENCE_DEFAULT - LIBRARY_PATIENCE_NONE],
                                set->count_in ? "true" : "false", set->autoplay_other_hand ? "true" : "false",
                                library_hint_modes(), library_game(), library_lang(), library_note_names());
    // Newest first
    for (int i = n - 1; i >= 0 && o + 300 < j->cap; i--) {
        const history_rec_t *r = &runs[i];
        int idx = library_find(r->song);
        char title[2 * SONG_TITLE_LEN], player[2 * HISTORY_NAME_LEN];
        json_str(title, sizeof(title), idx >= 0 ? library_get(idx)->title : r->song);
        json_str(player, sizeof(player), r->player);
        o += (size_t)snprintf(j->buf + o, j->cap - o,
                              "%s{\"time\":%lu,\"mode\":%u,\"song\":\"%s\",\"acc\":%d,\"score\":%lu,\"level\":%d,"
                              "\"player\":\"%s\",\"secs\":%lu}",
                              i == n - 1 ? "" : ",", (unsigned long)r->time, (unsigned)r->mode, title, r->accuracy,
                              (unsigned long)r->score, r->level, player, (unsigned long)r->elapsed_s);
    }
    snprintf(j->buf + o, j->cap - o, "]}");
    free(runs);
}

static esp_err_t history_get(httpd_req_t *req)
{
    if (!host_ok(req)) return ESP_FAIL;
    json_job_t *j = calloc(1, sizeof(*j));
    if (!j) return send_error(req, "500 Internal Server Error", "out of memory");
    j->cap = 16 * 1024;
    j->buf = heap_caps_malloc(j->cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!j->buf) {
        free(j);
        return send_error(req, "500 Internal Server Error", "out of memory");
    }
    j->buf[0] = '\0';
    gui_run_t r = gui_run(history_job, j, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) {
            free(j->buf);
            free(j);
        }
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    esp_err_t res = send_json(req, j->buf);
    free(j->buf);
    free(j);
    return res;
}

static void reset_job(void *arg)
{
    *(esp_err_t *)arg = library_reset_progress();
    gui_progress_reset();              // lists, Home and an open summary show no bests now
}

static esp_err_t reset_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    esp_err_t *res = calloc(1, sizeof(*res));
    if (!res) return send_error(req, "500 Internal Server Error", "out of memory");
    gui_run_t r = gui_run(reset_job, res, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) free(res);
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    esp_err_t e = *res;
    free(res);
    return e == ESP_OK ? send_json(req, "{\"ok\":true}") : send_error(req, "500 Internal Server Error", "could not delete");
}

// --------------------------------------------------------------------------- state, keys, notes

static void name_get_job(void *arg)
{
    strlcpy(arg, library_settings()->name, sizeof(library_settings()->name));
}

static esp_err_t state_get(httpd_req_t *req)
{
    if (!host_ok(req)) return ESP_FAIL;
    char dev[96], name[40], ssid[70], json[768], stacks[200];
    json_str(dev, sizeof(dev), g_state.usb_state == USB_STATE_CONNECTED ? g_state.device_name : "");
    // Each task's least free stack so far (bytes), to size them: "name":bytes
    static const char *const tasks[] = {"gui", "gui_jobs", "audio", "usb_host", "usb_midi", "netlog", "httpd", "wifi_scan"};
    size_t so = 0;
    stacks[0] = '\0';
    for (size_t i = 0; i < sizeof(tasks) / sizeof(tasks[0]); i++) {
        TaskHandle_t t = xTaskGetHandle(tasks[i]);
        if (!t) continue;
        int n = snprintf(stacks + so, sizeof(stacks) - so, "%s\"%s\":%u", so ? "," : "", tasks[i],
                         (unsigned)uxTaskGetStackHighWaterMark(t));
        if (n < 0 || (size_t)n >= sizeof(stacks) - so) {
            stacks[so] = '\0';                         // (no cut-off entry in the JSON)
            break;
        }
        so += (size_t)n;
    }
    // Settings belong to the GUI task: copy the name there (heap: a late job must not
    // write into this stack frame)
    char *raw = calloc(1, sizeof(library_settings()->name));
    if (raw) {
        gui_run_t r = gui_run(name_get_job, raw, CALL_TIMEOUT);
        if (r == GUI_RUN_NOT_QUEUED) {
            free(raw);
            raw = NULL;
        } else if (r == GUI_RUN_LATE) {
            raw = NULL;                     // leaked: the GUI may still write into it
        }
    }
    json_str(name, sizeof(name), raw ? raw : "");
    json_str(ssid, sizeof(ssid), g_state.wifi_ssid);
    free(raw);
    snprintf(json, sizeof(json),
             "{\"keyboard\":\"%s\",\"instrument\":\"%s\",\"volume\":%d,\"slider\":%d,\"cpu\":%d,\"voices\":%d,"
             "\"wifi\":\"%s\",\"ssid\":\"%s\",\"name\":\"%s\",\"free_heap\":%u,"
             "\"internal_free\":%u,\"internal_min\":%u,\"internal_largest\":%u,\"stack_free_min\":{%s}}",
             dev, synth_patch_name(g_state.instrument), g_state.volume_pct, g_state.slider_pct, g_state.cpu_pct,
             g_state.active_voices, g_state.wifi_ip, ssid, name, (unsigned)esp_get_free_heap_size(),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), stacks);
    return send_json(req, json);
}

static esp_err_t key_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    static const struct { const char *name; uint32_t key; } keys[] = {
        {"left", LV_KEY_LEFT}, {"right", LV_KEY_RIGHT}, {"up", LV_KEY_UP}, {"down", LV_KEY_DOWN},
        {"enter", LV_KEY_ENTER}, {"esc", LV_KEY_ESC}, {"next", LV_KEY_NEXT}, {"prev", LV_KEY_PREV},
    };
    char k[12];
    if (query(req, "k", k, sizeof(k))) {
        for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
            if (strcmp(k, keys[i].name) == 0) {
                gui_post_key(keys[i].key);
                return send_json(req, "{\"ok\":true}");
            }
        }
    }
    return send_error(req, "400 Bad Request", "k=left|right|up|down|enter|esc|next|prev");
}

// Test keys of the page: their note-offs are separate requests that can get lost or
// overtaken, so a note still down after WEB_NOTE_MAX_MS is released here
static nu_held_t s_held;
static portMUX_TYPE s_held_lock = portMUX_INITIALIZER_UNLOCKED;
static esp_timer_handle_t s_held_timer;

static void web_note(uint8_t note, uint8_t vel)
{
    uint8_t status = vel ? 0x90 : 0x80;
    midi_post(status, note, vel);
    gui_post_midi(0, status, note, vel);
}

static void held_check(void *arg)
{
    uint8_t out[128];
    portENTER_CRITICAL(&s_held_lock);
    int n = nu_held_expired(&s_held, (uint32_t)(esp_timer_get_time() / 1000), WEB_NOTE_MAX_MS, out);
    portEXIT_CRITICAL(&s_held_lock);
    for (int i = 0; i < n; i++) web_note(out[i], 0);
}

static esp_err_t note_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    char n[8], v[8] = "100";
    if (!query(req, "n", n, sizeof(n))) {
        return send_error(req, "400 Bad Request", "n=<0..127>&v=<0..127>");
    }
    query(req, "v", v, sizeof(v));
    int note = atoi(n), vel = atoi(v);
    if (note < 0 || note > 127 || vel < 0 || vel > 127) {
        return send_error(req, "400 Bad Request", "out of range");
    }
    // Exactly what a keyboard key does: sound + practice engine
    portENTER_CRITICAL(&s_held_lock);
    if (vel) nu_held_on(&s_held, (uint8_t)note, (uint32_t)(esp_timer_get_time() / 1000));
    else nu_held_off(&s_held, (uint8_t)note);
    portEXIT_CRITICAL(&s_held_lock);
    web_note((uint8_t)note, (uint8_t)vel);
    return send_json(req, "{\"ok\":true}");
}

// --------------------------------------------------------------------------- Wi-Fi settings

typedef struct {
    char ssid[33], pass[65];
    esp_err_t result;
} wifi_job_t;

static void wifi_job(void *arg)
{
    wifi_job_t *j = arg;
    app_settings_t s = *library_settings();
    strlcpy(s.wifi_ssid, j->ssid, sizeof(s.wifi_ssid));
    strlcpy(s.wifi_pass, j->pass, sizeof(s.wifi_pass));
    j->result = library_settings_save(&s);
}

static esp_err_t wifi_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    char body[100];
    if (req->content_len >= sizeof(body)) return send_error(req, "400 Bad Request", "too long");
    if (!recv_all(req, body, req->content_len)) return ESP_FAIL;
    wifi_job_t *j = calloc(1, sizeof(*j));
    if (!j) return send_error(req, "500 Internal Server Error", "out of memory");
    if (!nu_parse_wifi_body(body, req->content_len, j->ssid, j->pass)) {
        free(j);
        return send_error(req, "400 Bad Request", "name 1-32 characters, password empty or 8-64");
    }
    gui_run_t r = gui_run(wifi_job, j, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) free(j);
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    esp_err_t res = j->result == ESP_OK
                        ? send_json(req, "{\"ok\":true,\"note\":\"restart the instrument to use the new network\"}")
                        : send_error(req, "500 Internal Server Error", "could not save");
    free(j);
    return res;
}

static esp_err_t restart_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    send_json(req, "{\"ok\":true}");
    vTaskDelay(pdMS_TO_TICKS(300));
    esp_restart();
    return ESP_OK;
}

// --------------------------------------------------------------------------- player name

typedef struct {
    char name[17];
    esp_err_t result;
} name_job_t;

static void name_job(void *arg)
{
    name_job_t *j = arg;
    app_settings_t s = *library_settings();
    strlcpy(s.name, j->name, sizeof(s.name));
    j->result = library_settings_save(&s);
    gui_library_changed();             // redraws the home screen's greeting
}

static esp_err_t name_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    char body[17];
    if (req->content_len >= sizeof(body)) return send_error(req, "400 Bad Request", "name: up to 16 Latin letters");
    if (!recv_all(req, body, req->content_len)) return ESP_FAIL;
    // An empty name clears it; otherwise what the screen font and the history can keep
    if (req->content_len > 0 && !nu_name_valid(body, req->content_len)) {
        return send_error(req, "400 Bad Request", "name: up to 16 Latin letters");
    }
    name_job_t *j = calloc(1, sizeof(*j));
    if (!j) return send_error(req, "500 Internal Server Error", "out of memory");
    memcpy(j->name, body, req->content_len);
    gui_run_t r = gui_run(name_job, j, CALL_TIMEOUT);
    if (r != GUI_RUN_DONE) {
        if (r == GUI_RUN_NOT_QUEUED) free(j);
        return send_error(req, "503 Service Unavailable", "busy, try again");
    }
    esp_err_t res = j->result == ESP_OK ? send_json(req, "{\"ok\":true}")
                                        : send_error(req, "500 Internal Server Error", "could not save");
    free(j);
    return res;
}

// --------------------------------------------------------------------------- screenshot

static esp_err_t screenshot_get(httpd_req_t *req)
{
    if (!host_ok(req)) return ESP_FAIL;
    uint16_t *px = gui_screenshot(2000);
    if (!px) return httpd_resp_send_500(req);
    // 16-bit BMP with RGB565 bit masks, rows top-down (negative height)
    const int w = 320, h = 240;
    uint8_t hdr[66] = {0};
    uint32_t data = (uint32_t)w * h * 2, total = sizeof(hdr) + data;
    hdr[0] = 'B'; hdr[1] = 'M';
    memcpy(hdr + 2, &total, 4);
    uint32_t off = sizeof(hdr), dib = 40, comp = 3, mr = 0xF800, mg = 0x07E0, mb = 0x001F;
    int32_t wi = w, hi = -h;
    uint16_t planes = 1, bpp = 16;
    memcpy(hdr + 10, &off, 4);
    memcpy(hdr + 14, &dib, 4);
    memcpy(hdr + 18, &wi, 4);
    memcpy(hdr + 22, &hi, 4);
    memcpy(hdr + 26, &planes, 2);
    memcpy(hdr + 28, &bpp, 2);
    memcpy(hdr + 30, &comp, 4);
    memcpy(hdr + 34, &data, 4);
    memcpy(hdr + 54, &mr, 4);
    memcpy(hdr + 58, &mg, 4);
    memcpy(hdr + 62, &mb, 4);
    for (int i = 0; i < w * h; i++) px[i] = (uint16_t)((px[i] >> 8) | (px[i] << 8));   // back to little-endian
    httpd_resp_set_type(req, "image/bmp");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t r = httpd_resp_send_chunk(req, (const char *)hdr, sizeof(hdr));
    if (r == ESP_OK) r = httpd_resp_send_chunk(req, (const char *)px, data);
    if (r == ESP_OK) r = httpd_resp_send_chunk(req, NULL, 0);
    free(px);
    return r;
}

static esp_err_t page_get(httpd_req_t *req)
{
    if (!host_ok(req)) return ESP_FAIL;
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_sendstr(req, web_page_html);
}

// --------------------------------------------------------------------------- start

void web_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.ctrl_port = 32770;
    cfg.max_uri_handlers = 16;
    cfg.stack_size = 6144;
    cfg.core_id = 0;
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.max_open_sockets = 5;
    cfg.lru_purge_enable = true;       // a new browser connection replaces the oldest idle one
    httpd_handle_t server;
    if (httpd_start(&server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "web server did not start");
        return;
    }
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = page_get},
        {.uri = "/api/songs", .method = HTTP_GET, .handler = songs_get},
        {.uri = "/api/songs", .method = HTTP_POST, .handler = songs_post},
        {.uri = "/api/songs/delete", .method = HTTP_POST, .handler = songs_delete},
        {.uri = "/api/state", .method = HTTP_GET, .handler = state_get},
        {.uri = "/api/key", .method = HTTP_POST, .handler = key_post},
        {.uri = "/api/note", .method = HTTP_POST, .handler = note_post},
        {.uri = "/api/wifi", .method = HTTP_POST, .handler = wifi_post},
        {.uri = "/api/name", .method = HTTP_POST, .handler = name_post},
        {.uri = "/api/restart", .method = HTTP_POST, .handler = restart_post},
        {.uri = "/api/history", .method = HTTP_GET, .handler = history_get},
        {.uri = "/api/progress/reset", .method = HTTP_POST, .handler = reset_post},
        {.uri = "/screenshot.bmp", .method = HTTP_GET, .handler = screenshot_get},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) httpd_register_uri_handler(server, &uris[i]);
    const esp_timer_create_args_t ta = {.callback = held_check, .name = "web_keys"};
    if (esp_timer_create(&ta, &s_held_timer) == ESP_OK) esp_timer_start_periodic(s_held_timer, 1000 * 1000);
    ESP_LOGI(TAG, "web page on port 80");
}
