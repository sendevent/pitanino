#pragma once

#include <stdbool.h>
#include <stdint.h>

// Debug only: join Wi-Fi and serve the log over TCP.
// Does nothing when CONFIG_PYT_WIFI_SSID is empty.
void net_log_start(void);
// Start Wi-Fi now even though the last reset was a brownout (the Wi-Fi dialog's "Try
// again"); once per boot
void net_log_start_now(void);
// Switched off in the settings: the radio stops (net_log_start_now starts it again)
void net_log_stop(void);

// The boot finished (GUI, audio, USB up): with Wi-Fi off the running firmware is
// marked good now; with Wi-Fi, once it has an address (see net_log.c)
void net_log_boot_done(void);

// The joined network's signal (dBm), 0 when not joined
int net_log_rssi(void);

// Networks around, for picking one in the settings. The scan runs in the background
// (a few seconds; the radio starts for it if it was off, and stops again after)
typedef struct {
    char ssid[33];
    int8_t rssi;              // dBm
    bool open;                // no password
} net_ap_t;
void net_scan_start(void);
// -1 while scanning; else the number found (strongest first, at most max)
int net_scan_result(net_ap_t *out, int max);
