// Pure helpers of the web server and the network code (host-tested in test/host):
// request validation, JSON escaping, Wi-Fi retry timing, web test-key bookkeeping.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Song file names: letters, digits, '-', '_', '.', not starting with '.', ending in
// .abc or .mid (any case), shorter than max_len (the buffer size with its NUL)
bool nu_song_name_valid(const char *name, size_t max_len);

// Escapes s for a JSON string (quotes, backslash, control characters); never splits
// an escape or a UTF-8 character at the end. Returns the length written.
size_t nu_json_str(char *out, size_t len, const char *s);

// The Host header of a request to our page: our IP (optionally with ":80"). Anything
// else is a rebound or foreign name (DNS rebinding) and is refused. An empty IP
// (no network) refuses everything.
bool nu_host_allowed(const char *host, const char *our_ip);

// Same length and content, in time that does not depend on where they differ
bool nu_token_equal(const char *a, const char *b);

// Body "ssid\npassword": ssid 1..32 bytes, password 0 or 8..64 bytes (WPA), no
// control characters. ssid/pass get NUL-terminated copies.
bool nu_parse_wifi_body(const char *body, size_t len, char ssid[33], char pass[65]);

// A player name from the web page: 1..16 printable ASCII characters, no ';'
bool nu_name_valid(const char *s, size_t len);

// Wi-Fi reconnect delay after `failures` failed attempts in a row: 1 s, 2 s, 4 s ...
// up to 60 s
uint32_t nu_backoff_ms(int failures);

// Why Wi-Fi didn't connect, from the station's disconnect reason (esp_wifi codes):
// the network isn't there (or not on 2.4 GHz), the password is wrong, or other
typedef enum { NU_WIFI_OTHER = 0, NU_WIFI_NOT_FOUND, NU_WIFI_BAD_PASSWORD } nu_wifi_why_t;
nu_wifi_why_t nu_wifi_why(int reason);
// A signal level in words: 2 strong, 1 fair, 0 weak (RSSI in dBm)
int nu_wifi_signal(int rssi);

// Keys pressed from the web page: a note-off can be lost or overtaken by the note-on
// (separate requests), so notes still down after a while are released.
typedef struct {
    uint32_t down_ms[128];             // when it went down, 0 = up
} nu_held_t;

void nu_held_on(nu_held_t *h, uint8_t note, uint32_t now_ms);
void nu_held_off(nu_held_t *h, uint8_t note);
// Notes down for longer than max_ms: written to out (up to 128), marked up; count
int nu_held_expired(nu_held_t *h, uint32_t now_ms, uint32_t max_ms, uint8_t *out);

#ifdef __cplusplus
}
#endif
