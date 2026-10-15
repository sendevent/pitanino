#pragma once

// Debug only: join Wi-Fi and serve the log over TCP.
// Does nothing when CONFIG_PYT_WIFI_SSID is empty.
void net_log_start(void);
