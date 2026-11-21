// Debug log over Wi-Fi: the board joins the configured network and serves its log
// on a TCP port, so it can be read with the keyboard plugged in and no serial cable
// attached. On the laptop:  python3 tools/netlog.py <board-ip>
//
// It also accepts new firmware over HTTP, so debug builds can be installed without
// touching the board:  curl --data-binary @build/pytanyano.bin http://<board-ip>:8080/ota
//
// A ring buffer keeps the most recent lines, so a client that connects late still
// sees the boot log. Lines are also printed on the UART console as before.

#include <stdio.h>
#include <string.h>
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_phy_init.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "nvs_flash.h"
#include "lwip/sockets.h"
#include <fcntl.h>
#include "esp_http_server.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "sdkconfig.h"

#include "net_log.h"
#include "app_state.h"
#include "midi_log.h"
#include "diag.h"
#include "library.h"
#include "web.h"
#include "netutil.h"
#include "esp_timer.h"

static const char *TAG = "NETLOG";
#define WIFI_START_TRIES 2      // starts in a row that reset the board: then Wi-Fi goes off

#define RING_SIZE 16384

static EXT_RAM_BSS_ATTR char s_ring[RING_SIZE];   // (PSRAM: internal RAM is scarce)
static size_t s_head;               // total bytes ever written; s_head % RING_SIZE is the write position
static SemaphoreHandle_t s_lock;
static vprintf_like_t s_uart_vprintf;

static int ring_vprintf(const char *fmt, va_list args)
{
    // Formatting buffer is static and used under the lock: logging happens from tasks
    // with small stacks (system event task, IPC), which must not lose 256 bytes here
    static char buf[256];
    va_list copy;
    va_copy(copy, args);
    int n = s_uart_vprintf(fmt, args);
    if (xSemaphoreTake(s_lock, 0) == pdTRUE) {
        int len = vsnprintf(buf, sizeof(buf), fmt, copy);
        if (len >= (int)sizeof(buf)) len = sizeof(buf) - 1;
        for (int i = 0; i < len; i++) {
            s_ring[(s_head + i) % RING_SIZE] = buf[i];
        }
        if (len > 0) s_head += len;
        xSemaphoreGive(s_lock);
    }
    va_end(copy);
    return n;
}

// Copy ring bytes [from, s_head) into out; returns count and advances *from
static size_t ring_read(size_t *from, char *out, size_t max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_head - *from > RING_SIZE) *from = s_head - RING_SIZE;   // client fell behind
    size_t n = s_head - *from;
    if (n > max) n = max;
    for (size_t i = 0; i < n; i++) {
        out[i] = s_ring[(*from + i) % RING_SIZE];
    }
    *from += n;
    xSemaphoreGive(s_lock);
    return n;
}

static int open_listener(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return -1;
    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(CONFIG_PYT_LOG_TCP_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 1) != 0) {
        close(fd);
        return -1;
    }
    // Non-blocking, so a waiting new client can be noticed while streaming to an old one
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    return fd;
}

static void server_task(void *arg)
{
    int listener;
    while ((listener = open_listener()) < 0) {
        ESP_LOGE(TAG, "log server: cannot listen on port %d, retrying", CONFIG_PYT_LOG_TCP_PORT);
        vTaskDelay(pdMS_TO_TICKS(5000));
    }

    static EXT_RAM_BSS_ATTR char chunk[1024];
    int client = -1;
    size_t pos = 0;
    while (1) {
        // A new connection replaces the current one: after a board reset or Wi-Fi drop
        // the old client's socket is often dead without either side knowing
        int fresh = accept(listener, NULL, NULL);
        if (fresh >= 0) {
            if (client >= 0) close(client);
            client = fresh;
            // A client that stops reading (a sleeping laptop) must not block this task:
            // sends time out, and dead peers are noticed by keepalive
            struct timeval tv = {.tv_sec = 2};
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
            int on = 1;
            setsockopt(client, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof(on));
            pos = 0;   // start from the oldest buffered line
        }
        if (client < 0) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        size_t n = ring_read(&pos, chunk, sizeof(chunk));
        if (n == 0) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (send(client, chunk, n, 0) < 0) {
            close(client);
            client = -1;
        }
    }
}

// POST /ota: stream the request body into the other app slot, then reboot into it
#define OTA_MAX_TIMEOUTS 10     // consecutive receive timeouts before giving up

// Uploads need the token from sdkconfig.secrets (CONFIG_PYT_OTA_TOKEN) in an
// X-Pyt-Token header, so not everyone on the LAN can replace the firmware. Without a
// token the update server does not run at all.
static bool ota_authorized(httpd_req_t *req)
{
    char got[128];
    if (httpd_req_get_hdr_value_str(req, "X-Pyt-Token", got, sizeof(got)) != ESP_OK) return false;
    return nu_token_equal(got, CONFIG_PYT_OTA_TOKEN);
}

static esp_err_t ota_post(httpd_req_t *req)
{
    if (!ota_authorized(req)) {
        httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "bad or missing X-Pyt-Token");
        return ESP_FAIL;
    }
    const esp_partition_t *slot = esp_ota_get_next_update_partition(NULL);
    esp_ota_handle_t ota;
    if (slot == NULL || esp_ota_begin(slot, OTA_SIZE_UNKNOWN, &ota) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "no OTA slot");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "OTA: receiving %d bytes into %s", req->content_len, slot->label);

    static EXT_RAM_BSS_ATTR char buf[4096];   // (esp_ota_write takes a PSRAM source)
    int left = req->content_len;
    int timeouts = 0;
    while (left > 0) {
        int n = httpd_req_recv(req, buf, left < (int)sizeof(buf) ? left : (int)sizeof(buf));
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < OTA_MAX_TIMEOUTS) continue;   // sender vanished?
        timeouts = 0;
        if (n <= 0 || esp_ota_write(ota, buf, n) != ESP_OK) {
            esp_ota_abort(ota);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "write failed");
            return ESP_FAIL;
        }
        left -= n;
    }
    if (esp_ota_end(ota) != ESP_OK || esp_ota_set_boot_partition(slot) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "image rejected");
        return ESP_FAIL;
    }
    httpd_resp_sendstr(req, "OK, rebooting\n");
    ESP_LOGI(TAG, "OTA: done, rebooting");
    vTaskDelay(pdMS_TO_TICKS(500));
    esp_restart();
    return ESP_OK;
}

static void start_ota_server(void)
{
    if (strlen(CONFIG_PYT_OTA_TOKEN) == 0) {
        ESP_LOGW(TAG, "no OTA token (sdkconfig.secrets): updates over Wi-Fi are off");
        return;
    }
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 8080;
    cfg.ctrl_port = 32769;
    cfg.core_id = 0;
    cfg.max_open_sockets = 2;          // uploads only; leave sockets for the web page
    cfg.lru_purge_enable = true;
    httpd_handle_t server;
    if (httpd_start(&server, &cfg) != ESP_OK) return;
    static const httpd_uri_t ota = {.uri = "/ota", .method = HTTP_POST, .handler = ota_post};
    httpd_register_uri_handler(server, &ota);
}

// Reconnecting: right away at first, then backing off up to a minute (a wrong
// password must not keep the radio busy, and its current peaks are what browns out
// a weak supply)
static int s_failures;
static esp_timer_handle_t s_retry;
static bool s_started, s_stopped;     // Wi-Fi set up this boot; switched off since
static bool s_boot_done, s_got_ip;
static bool s_driver, s_radio_on;     // the driver set up (to join, or only to scan); the radio running
static volatile bool s_scan_pause;    // a scan runs: a lost connection waits, no retry

static void retry_cb(void *arg)
{
    esp_wifi_connect();
}

// An update installed over Wi-Fi counts as good once the boot finished and Wi-Fi works
// again (so the next update can come the same way); until then a reset rolls back
static void mark_valid_if_ready(void)
{
    if (s_boot_done && s_got_ip) esp_ota_mark_app_valid_cancel_rollback();
}

void net_log_boot_done(void)
{
    s_boot_done = true;
    if (g_state.wifi_state == WIFI_STATE_OFF || g_state.wifi_state == WIFI_STATE_SKIPPED ||
        g_state.wifi_state == WIFI_STATE_DISABLED) {
        esp_ota_mark_app_valid_cancel_rollback();     // no Wi-Fi this boot: nothing to wait for
    } else {
        mark_valid_if_ready();
    }
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (!s_started || s_stopped) return;       // the radio is up only for a scan
#if DIAG_WIFI
        diag_step("wifi: connect (scan, transmit)");
#endif
        g_state.wifi_state = WIFI_STATE_CONNECTING;
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        if (!s_started || s_scan_pause) return;    // (radio up only to scan; or a scan runs)
        g_state.wifi_state = WIFI_STATE_CONNECTING;
        g_state.wifi_ip[0] = '\0';                   // no longer reachable there
        const wifi_event_sta_disconnected_t *d = data;
        if (d) g_state.wifi_reason = d->reason;     // (the Wi-Fi dialog says why)
#if MIDI_LOG
        char t[40];
        snprintf(t, sizeof(t), "wifi failed, reason %d", d ? d->reason : -1);
        midi_log_note(t);
#endif
        g_state.wifi_attempts++;
        if (s_stopped) {                           // switched off: no retries
            g_state.wifi_state = WIFI_STATE_DISABLED;
            return;
        }
        uint32_t ms = nu_backoff_ms(s_failures++);
        if (s_retry && esp_timer_start_once(s_retry, (uint64_t)ms * 1000) == ESP_OK) return;
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = data;
        snprintf(g_state.wifi_ip, sizeof(g_state.wifi_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        g_state.wifi_state = WIFI_STATE_UP;
#if MIDI_LOG
        {
            char t[40];
            snprintf(t, sizeof(t), "wifi up " IPSTR, IP2STR(&ev->ip_info.ip));
            midi_log_note(t);
        }
#endif
        g_state.wifi_reason = 0;
        g_state.wifi_attempts = 0;
        s_failures = 0;
        s_got_ip = true;
        mark_valid_if_ready();
        // The clock (for the practice history's days); synced in the background
        static bool sntp_started;
        if (!sntp_started) {
            esp_sntp_config_t sc = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            sntp_started = esp_netif_sntp_init(&sc) == ESP_OK;
        }
        ESP_LOGI(TAG, "Wi-Fi up, log at " IPSTR ":%d (TCP)", IP2STR(&ev->ip_info.ip),
                 CONFIG_PYT_LOG_TCP_PORT);
    }
}

void net_log_start(void)
{
    // The network set on the device (Settings, web page) wins over the build-time one
    const app_settings_t *set = library_settings();
    const char *ssid = set->wifi_ssid[0] ? set->wifi_ssid : CONFIG_PYT_WIFI_SSID;
    if (strlen(ssid) == 0) return;
    strlcpy(g_state.wifi_ssid, ssid, sizeof(g_state.wifi_ssid));   // (shown also when skipped)
    // Once: a radio calibration stored by a diagnostic build (another board's) goes; the
    // radio makes its own at its next start
    if (library_once("phy_clean")) esp_phy_erase_cal_data_in_nvs();
    // Starts that reset the board (its supply can't take the radio's start): after
    // WIFI_START_TRIES in a row Wi-Fi switches itself off, so the board can't loop
    if (library_wifi_starting() >= WIFI_START_TRIES && !library_wifi_off()) {
        ESP_LOGW(TAG, "Wi-Fi's start reset the board %d times: switched off", library_wifi_starting());
        library_set_wifi_off(true);
        library_set_wifi_auto_off(true);
        library_set_wifi_starting(0);
    }
    if (library_wifi_off()) {
        g_state.wifi_state = WIFI_STATE_DISABLED;      // switched off in the settings (or by itself)
        return;
    }

    // Starting the radio draws current peaks that can brown out a board with a weak
    // 3.3 V supply. If that is why we just reset, stay off so the instrument still works
    // (the Wi-Fi dialog can try again: net_log_start_now)
    if (esp_reset_reason() == ESP_RST_BROWNOUT) {
#if MIDI_LOG
        midi_log_note("wifi skipped (brownout)");
#endif
        g_state.wifi_state = WIFI_STATE_SKIPPED;
        ESP_LOGW(TAG, "last reset was a brownout, leaving Wi-Fi off");
        return;
    }
    net_log_start_now();
}

void net_log_stop(void)
{
    g_state.wifi_state = WIFI_STATE_DISABLED;
    g_state.wifi_ip[0] = '\0';
    if (!s_started || s_stopped) return;
    if (s_retry) esp_timer_stop(s_retry);
    s_stopped = true;                              // (set first: the disconnect event mustn't retry)
    esp_wifi_stop();
    s_radio_on = false;
}

// The driver, once per boot: for joining the network, or only for a scan (Settings'
// network list) when none is set up
// Safe to call again after a failure (e.g. no memory for the driver: the network list
// tries later): each step that worked is done once, and none of them aborts.
static esp_err_t driver_up(void)
{
    static bool s_base, s_inited;
    if (s_driver) return ESP_OK;
    if (!s_base) {
        // NVS is initialised by library_init(), which runs first
        esp_err_t e = esp_netif_init();
        if (e == ESP_OK) e = esp_event_loop_create_default();
        if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return e;     // (INVALID_STATE: it exists)
        if (!esp_netif_create_default_wifi_sta()) return ESP_ERR_NO_MEM;
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL);
        const esp_timer_create_args_t ta = {.callback = retry_cb, .name = "wifi_retry"};
        e = esp_timer_create(&ta, &s_retry);
        if (e != ESP_OK) return e;
        s_base = true;
    }
    esp_err_t err = ESP_OK;
    if (!s_inited) {
        wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
#if DIAG_WIFI
        diag_step("wifi: init");
#endif
        err = esp_wifi_init(&init);
#if DIAG_WIFI
        diag_step("wifi: init done");
#endif
        if (err != ESP_OK) return err;
        s_inited = true;
    }
    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) s_driver = true;
    return err;
}

// The radio's start (its calibration draws the current peaks that brown out a weak
// supply): noted before, cleared after, so a reset in between is counted
static esp_err_t radio_start(void)
{
    library_set_wifi_starting((uint8_t)(library_wifi_starting() + 1));
    esp_err_t err = esp_wifi_start();
    library_set_wifi_starting(0);
    if (err == ESP_OK) s_radio_on = true;
    return err;
}

// --------------------------------------------------------------------------- scan

#define SCAN_MAX 16
static net_ap_t s_found[SCAN_MAX];
static volatile int s_found_n;
static volatile bool s_scanning;

static int cmp_rssi(const void *a, const void *b)
{
    return ((const net_ap_t *)b)->rssi - ((const net_ap_t *)a)->rssi;
}

static void scan_task(void *arg)
{
    static EXT_RAM_BSS_ATTR wifi_ap_record_t rec[24];
    int n = 0;
    bool was_on = s_radio_on;
    esp_err_t err = driver_up();
    if (err == ESP_OK && !s_radio_on) err = radio_start();
    // While joining (not connected yet) the driver can't scan: the attempts pause
    bool joining = s_started && !s_stopped && g_state.wifi_state != WIFI_STATE_UP;
    if (err == ESP_OK) {
        if (joining) {
            s_scan_pause = true;
            if (s_retry) esp_timer_stop(s_retry);
            esp_wifi_disconnect();
        }
        wifi_scan_config_t sc = {.show_hidden = false};
        err = esp_wifi_scan_start(&sc, true);
        uint16_t got = sizeof(rec) / sizeof(rec[0]);
        if (err == ESP_OK) err = esp_wifi_scan_get_ap_records(&got, rec);
        // One line per name (a mesh or two bands: the strongest), hidden ones left out
        for (int i = 0; err == ESP_OK && i < got; i++) {
            const char *name = (const char *)rec[i].ssid;
            if (!name[0]) continue;
            int k = 0;
            while (k < n && strcmp(s_found[k].ssid, name) != 0) k++;
            if (k == n) {
                if (n == SCAN_MAX) continue;
                strlcpy(s_found[n].ssid, name, sizeof(s_found[n].ssid));
                s_found[n].rssi = rec[i].rssi;
                s_found[n].open = rec[i].authmode == WIFI_AUTH_OPEN;
                n++;
            } else if (rec[i].rssi > s_found[k].rssi) {
                s_found[k].rssi = rec[i].rssi;
            }
        }
        qsort(s_found, (size_t)n, sizeof(s_found[0]), cmp_rssi);
        if (joining) {
            s_scan_pause = false;
            esp_wifi_connect();
        }
        // Up only for this scan: off again (switched off in the settings, or no network)
        if (!was_on && (!s_started || s_stopped)) {
            esp_wifi_stop();
            s_radio_on = false;
        }
    }
    if (err != ESP_OK) ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
    ESP_LOGI(TAG, "scan: %d networks", n);
    s_found_n = n;
    s_scanning = false;
    vTaskDelete(NULL);
}

void net_scan_start(void)
{
    if (s_scanning) return;
    s_scanning = true;
    s_found_n = 0;
    if (xTaskCreatePinnedToCore(scan_task, "wifi_scan", 4096, NULL, 3, NULL, 0) != pdPASS) s_scanning = false;
}

int net_scan_result(net_ap_t *out, int max)
{
    if (s_scanning) return -1;
    int n = s_found_n < max ? s_found_n : max;
    memcpy(out, s_found, sizeof(net_ap_t) * (size_t)n);
    return n;
}

void net_log_start_now(void)
{
    if (s_started) {
        if (s_stopped) {                           // switched on again: the radio only
            s_stopped = false;
            g_state.wifi_state = WIFI_STATE_CONNECTING;
            g_state.wifi_attempts = 0;
            g_state.wifi_reason = 0;
            if (s_radio_on) esp_wifi_connect();    // (running for a scan: no start event)
            else if (radio_start() != ESP_OK) g_state.wifi_state = WIFI_STATE_OFF;
        }
        return;
    }
    const app_settings_t *set = library_settings();
    const char *ssid = set->wifi_ssid[0] ? set->wifi_ssid : CONFIG_PYT_WIFI_SSID;
    const char *pass = set->wifi_ssid[0] ? set->wifi_pass : CONFIG_PYT_WIFI_PASSWORD;
    if (strlen(ssid) == 0) return;
    s_started = true;
    g_state.wifi_state = WIFI_STATE_CONNECTING;

    s_lock = xSemaphoreCreateMutex();
    s_uart_vprintf = esp_log_set_vprintf(ring_vprintf);

    // These fields need no terminating NUL: a 32-byte SSID or a 64-digit key fits whole
    wifi_config_t cfg = {0};
    memcpy(cfg.sta.ssid, ssid, strnlen(ssid, sizeof(cfg.sta.ssid)));
    memcpy(cfg.sta.password, pass, strnlen(pass, sizeof(cfg.sta.password)));
    strlcpy(g_state.wifi_ssid, ssid, sizeof(g_state.wifi_ssid));
    // Settings typed on the device or the web page may be refused by the driver: then
    // no Wi-Fi this boot, but the instrument must still start (no abort, no boot loop)
    esp_err_t err = driver_up();
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (err == ESP_OK && s_radio_on) {
        esp_wifi_connect();                        // (already running for a scan: no start event)
    } else if (err == ESP_OK) {
#if DIAG_WIFI
        diag_step("wifi: start (radio calibration)");
#endif
        err = radio_start();
#if DIAG_WIFI
        diag_step("wifi: start done");
#endif
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi not started: %s", esp_err_to_name(err));
        g_state.wifi_state = WIFI_STATE_OFF;
        return;
    }

    // Its stack in PSRAM (internal RAM is scarce): it only uses sockets and the log ring,
    // never flash, and it never ends (a WithCaps task must be deleted with vTaskDeleteWithCaps)
    if (xTaskCreatePinnedToCoreWithCaps(server_task, "netlog", 4096, NULL, 2, NULL, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        xTaskCreatePinnedToCore(server_task, "netlog", 4096, NULL, 2, NULL, 0);
    }
    start_ota_server();
    web_start();
    ESP_LOGI(TAG, "joining Wi-Fi \"%s\"", ssid);
}

int net_log_rssi(void)
{
    wifi_ap_record_t ap;
    if (g_state.wifi_state != WIFI_STATE_UP || esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return 0;
    return ap.rssi;
}
