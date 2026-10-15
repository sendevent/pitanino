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
//   GET  /screenshot.bmp        the screen as a BMP
//
// Library and settings calls run inside the GUI task (gui_run), never here.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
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

static const char *TAG = "WEB";

#define UPLOAD_MAX   (256 * 1024)
#define CALL_TIMEOUT 10000

extern const char web_page_html[];   // web_page.c

// --------------------------------------------------------------------------- helpers

static bool query(httpd_req_t *req, const char *key, char *out, size_t len)
{
    char q[160];
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) != ESP_OK) return false;
    return httpd_query_key_value(q, key, out, len) == ESP_OK;
}

// State-changing requests must carry X-Pyt: 1. The page adds it; a foreign web page in
// the same browser cannot send custom headers to us (no CORS), so it can't make the
// device delete songs or change Wi-Fi behind the user's back.
static bool from_our_page(httpd_req_t *req)
{
    char v[4];
    if (httpd_req_get_hdr_value_str(req, "X-Pyt", v, sizeof(v)) == ESP_OK && strcmp(v, "1") == 0) return true;
    httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "missing X-Pyt header");
    return false;
}

static esp_err_t send_json(httpd_req_t *req, const char *json)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}

// Escape a string for JSON (quotes, backslash, control characters)
static void json_str(char *out, size_t len, const char *s)
{
    size_t o = 0;
    for (; *s && o + 7 < len; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            out[o++] = '\\';
            out[o++] = (char)c;
        } else if (c < 0x20) {
            o += snprintf(out + o, len - o, "\\u%04x", c);
        } else {
            out[o++] = (char)c;
        }
    }
    out[o] = '\0';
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
                      "\"bpm\":%d,\"notes\":%d,\"best\":[%d,%d,%d,%d]}",
                      i ? "," : "", name, title, e->builtin ? "true" : "false", e->two_hands ? 2 : 1, e->ts_num,
                      e->ts_den, e->bpm, e->n_notes, e->best[0], e->best[1], e->best[2], e->best[3]);
    }
    snprintf(j->buf + o, j->cap - o, "]}");
    j->len = strlen(j->buf);
}

static esp_err_t songs_get(httpd_req_t *req)
{
    json_job_t *j = calloc(1, sizeof(*j));
    if (!j) return httpd_resp_send_500(req);
    j->cap = 24 * 1024;
    j->buf = heap_caps_malloc(j->cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!j->buf) {
        free(j);
        return httpd_resp_send_500(req);
    }
    j->buf[0] = '\0';
    if (!gui_run(list_songs_job, j, CALL_TIMEOUT)) return httpd_resp_send_500(req);   // j leaks: GUI may still use it
    esp_err_t r = send_json(req, j->buf);
    free(j->buf);
    free(j);
    return r;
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
    if (!j) return httpd_resp_send_500(req);
    if (!query(req, "name", j->name, sizeof(j->name)) || req->content_len == 0 || req->content_len > UPLOAD_MAX) {
        free(j);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "need ?name=song.abc and a body up to 256 KB");
        return ESP_FAIL;
    }
    j->len = req->content_len;
    j->data = heap_caps_malloc(j->len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!j->data) {
        free(j);
        return httpd_resp_send_500(req);
    }
    size_t got = 0;
    int timeouts = 0;
    while (got < j->len) {
        int n = httpd_req_recv(req, (char *)j->data + got, j->len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
        if (n <= 0) {
            free(j->data);
            free(j);
            return ESP_FAIL;
        }
        got += n;
    }
    if (!gui_run(upload_job, j, CALL_TIMEOUT)) return httpd_resp_send_500(req);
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
    j->result = library_delete(j->name);
    if (j->result == ESP_OK) gui_library_changed();
}

static esp_err_t songs_delete(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    delete_job_t *j = calloc(1, sizeof(*j));
    if (!j) return httpd_resp_send_500(req);
    if (!query(req, "name", j->name, sizeof(j->name))) {
        free(j);
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "need ?name=");
        return ESP_FAIL;
    }
    if (!gui_run(delete_job, j, CALL_TIMEOUT)) return httpd_resp_send_500(req);
    esp_err_t r = send_json(req, j->result == ESP_OK ? "{\"ok\":true}" : "{\"ok\":false}");
    free(j);
    return r;
}

// --------------------------------------------------------------------------- state, keys, notes

static void name_get_job(void *arg)
{
    strlcpy(arg, library_settings()->name, sizeof(library_settings()->name));
}

static esp_err_t state_get(httpd_req_t *req)
{
    char dev[96], name[40], json[380];
    json_str(dev, sizeof(dev), g_state.usb_state == USB_STATE_CONNECTED ? g_state.device_name : "");
    // Settings belong to the GUI task: copy the name there (heap: a late job must not
    // write into this stack frame)
    char *raw = calloc(1, sizeof(library_settings()->name));
    if (raw && !gui_run(name_get_job, raw, CALL_TIMEOUT)) raw = NULL;   // leaked on timeout
    json_str(name, sizeof(name), raw ? raw : "");
    free(raw);
    snprintf(json, sizeof(json),
             "{\"keyboard\":\"%s\",\"instrument\":\"%s\",\"volume\":%d,\"slider\":%d,\"cpu\":%d,\"voices\":%d,"
             "\"wifi\":\"%s\",\"name\":\"%s\",\"free_heap\":%u}",
             dev, synth_patch_name(g_state.instrument), g_state.volume_pct, g_state.slider_pct, g_state.cpu_pct,
             g_state.active_voices, g_state.wifi_ip, name, (unsigned)esp_get_free_heap_size());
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
    httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "k=left|right|up|down|enter|esc|next|prev");
    return ESP_FAIL;
}

static esp_err_t note_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    char n[8], v[8] = "100";
    if (!query(req, "n", n, sizeof(n))) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "n=<0..127>&v=<0..127>");
        return ESP_FAIL;
    }
    query(req, "v", v, sizeof(v));
    int note = atoi(n), vel = atoi(v);
    if (note < 0 || note > 127 || vel < 0 || vel > 127) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "out of range");
        return ESP_FAIL;
    }
    // Exactly what a keyboard key does: sound + practice engine
    uint8_t status = vel ? 0x90 : 0x80;
    midi_post(status, (uint8_t)note, (uint8_t)vel);
    gui_post_midi(0, status, (uint8_t)note, (uint8_t)vel);
    return send_json(req, "{\"ok\":true}");
}

// --------------------------------------------------------------------------- Wi-Fi settings

typedef struct {
    char ssid[33], pass[65];
} wifi_job_t;

static void wifi_job(void *arg)
{
    wifi_job_t *j = arg;
    app_settings_t s = *library_settings();
    strlcpy(s.wifi_ssid, j->ssid, sizeof(s.wifi_ssid));
    strlcpy(s.wifi_pass, j->pass, sizeof(s.wifi_pass));
    library_settings_save(&s);
}

static esp_err_t wifi_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    char body[100] = {0};
    size_t got = 0;
    if (req->content_len >= sizeof(body)) got = SIZE_MAX;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) {
            got = SIZE_MAX;
            break;
        }
        got += n;
    }
    char *nl = got != SIZE_MAX ? strchr(body, '\n') : NULL;
    if (!nl || nl - body > 32 || strlen(nl + 1) > 64) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "body: ssid\\npassword");
        return ESP_FAIL;
    }
    wifi_job_t *j = calloc(1, sizeof(*j));
    if (!j) return httpd_resp_send_500(req);
    memcpy(j->ssid, body, nl - body);
    strlcpy(j->pass, nl + 1, sizeof(j->pass));
    if (!gui_run(wifi_job, j, CALL_TIMEOUT)) return httpd_resp_send_500(req);
    free(j);
    return send_json(req, "{\"ok\":true,\"note\":\"restart the instrument to use the new network\"}");
}

// --------------------------------------------------------------------------- player name

static void name_job(void *arg)
{
    app_settings_t s = *library_settings();
    strlcpy(s.name, arg, sizeof(s.name));
    library_settings_save(&s);
    gui_library_changed();             // redraws the home screen's greeting
}

static esp_err_t name_post(httpd_req_t *req)
{
    if (!from_our_page(req)) return ESP_FAIL;
    char body[sizeof(library_settings()->name)] = {0};
    size_t got = 0;
    if (req->content_len >= sizeof(body)) got = SIZE_MAX;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, body + got, req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) {
            got = SIZE_MAX;
            break;
        }
        got += n;
    }
    // The screen font has Latin letters only: refuse what it cannot show
    bool ok = got != SIZE_MAX;
    for (size_t i = 0; ok && body[i]; i++) ok = body[i] >= 0x20 && body[i] < 0x7F;
    if (!ok) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "name: up to 16 Latin letters");
        return ESP_FAIL;
    }
    // On the heap: after a timeout the GUI task may still run the job later (then it leaks)
    char *copy = strdup(body);
    if (!copy) return httpd_resp_send_500(req);
    if (!gui_run(name_job, copy, CALL_TIMEOUT)) return httpd_resp_send_500(req);
    free(copy);
    return send_json(req, "{\"ok\":true}");
}

// --------------------------------------------------------------------------- screenshot

static esp_err_t screenshot_get(httpd_req_t *req)
{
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
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_sendstr(req, web_page_html);
}

// --------------------------------------------------------------------------- start

void web_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.ctrl_port = 32770;
    cfg.max_uri_handlers = 12;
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
        {.uri = "/screenshot.bmp", .method = HTTP_GET, .handler = screenshot_get},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) httpd_register_uri_handler(server, &uris[i]);
    ESP_LOGI(TAG, "web page on port 80");
}
