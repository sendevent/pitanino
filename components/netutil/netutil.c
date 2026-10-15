// See netutil.h.

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "netutil.h"

bool nu_song_name_valid(const char *name, size_t max_len)
{
    if (!name) return false;
    size_t n = strlen(name);
    if (n < 5 || n >= max_len || name[0] == '.') return false;
    for (size_t i = 0; i < n; i++) {
        char c = name[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                  c == '_' || c == '.';
        if (!ok) return false;
    }
    const char *ext = name + n - 4;
    return strcasecmp(ext, ".abc") == 0 || strcasecmp(ext, ".mid") == 0;
}

size_t nu_json_str(char *out, size_t len, const char *s)
{
    if (!out || len == 0) return 0;
    size_t o = 0;
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            if (o + 2 >= len) break;
            out[o++] = '\\';
            out[o++] = (char)c;
        } else if (c < 0x20) {
            if (o + 6 >= len) break;
            o += (size_t)snprintf(out + o, len - o, "\\u%04x", c);
        } else if (c >= 0x80) {
            // A whole UTF-8 character or none
            size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
            if (o + need >= len) break;
            size_t k = 0;
            for (; k < need && s[k]; k++) out[o + k] = s[k];
            o += k;
            s += k - 1;
        } else {
            if (o + 1 >= len) break;
            out[o++] = (char)c;
        }
    }
    out[o] = '\0';
    return o;
}

bool nu_host_allowed(const char *host, const char *our_ip)
{
    if (!host || !our_ip || !our_ip[0]) return false;
    size_t n = strlen(our_ip);
    if (strncmp(host, our_ip, n) != 0) return false;
    return host[n] == '\0' || strcmp(host + n, ":80") == 0;
}

bool nu_token_equal(const char *a, const char *b)
{
    if (!a || !b) return false;
    size_t la = strlen(a), lb = strlen(b);
    unsigned diff = (unsigned)(la ^ lb);
    for (size_t i = 0; i < la; i++) diff |= (unsigned char)a[i] ^ (unsigned char)(i < lb ? b[i] : 0);
    return diff == 0 && la > 0;
}

static bool printable(const char *s, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7F) return false;
    }
    return true;
}

bool nu_parse_wifi_body(const char *body, size_t len, char ssid[33], char pass[65])
{
    if (!body) return false;
    const char *nl = memchr(body, '\n', len);
    if (!nl) return false;
    size_t ls = (size_t)(nl - body), lp = len - ls - 1;
    if (lp > 0 && body[len - 1] == '\r') lp--;          // tolerate CRLF / trailing CR
    if (ls < 1 || ls > 32 || (lp > 0 && lp < 8) || lp > 64) return false;
    if (!printable(body, ls) || !printable(nl + 1, lp)) return false;
    memcpy(ssid, body, ls);
    ssid[ls] = '\0';
    memcpy(pass, nl + 1, lp);
    pass[lp] = '\0';
    return true;
}

bool nu_name_valid(const char *s, size_t len)
{
    if (!s || len < 1 || len > 16) return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c > 0x7E || c == ';') return false;
    }
    return true;
}

uint32_t nu_backoff_ms(int failures)
{
    if (failures <= 0) return 1000;
    if (failures >= 6) return 60000;
    uint32_t ms = 1000u << failures;
    return ms > 60000 ? 60000 : ms;
}

void nu_held_on(nu_held_t *h, uint8_t note, uint32_t now_ms)
{
    h->down_ms[note & 0x7F] = now_ms ? now_ms : 1;
}

void nu_held_off(nu_held_t *h, uint8_t note)
{
    h->down_ms[note & 0x7F] = 0;
}

int nu_held_expired(nu_held_t *h, uint32_t now_ms, uint32_t max_ms, uint8_t *out)
{
    int n = 0;
    for (int i = 0; i < 128; i++) {
        uint32_t t = h->down_ms[i];
        if (t && now_ms - t > max_ms) {
            h->down_ms[i] = 0;
            out[n++] = (uint8_t)i;
        }
    }
    return n;
}

nu_wifi_why_t nu_wifi_why(int reason)
{
    switch (reason) {
    case 201:                          // NO_AP_FOUND
    case 210:                          // ... with compatible security
    case 211:                          // ... in the auth mode threshold
    case 212:                          // ... in the RSSI threshold
        return NU_WIFI_NOT_FOUND;
    case 2:                            // AUTH_EXPIRE
    case 15:                           // 4WAY_HANDSHAKE_TIMEOUT
    case 202:                          // AUTH_FAIL
    case 204:                          // HANDSHAKE_TIMEOUT
        return NU_WIFI_BAD_PASSWORD;
    default:
        return NU_WIFI_OTHER;
    }
}

int nu_wifi_signal(int rssi)
{
    return rssi >= -60 ? 2 : rssi >= -72 ? 1 : 0;
}
