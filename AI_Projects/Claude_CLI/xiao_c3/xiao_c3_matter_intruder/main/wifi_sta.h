#pragma once
#include <stdint.h>

typedef struct {
    // Called when an IP is obtained. bssid = access point actually joined, gw = gateway IPv4 (network order).
    void (*on_connected)(const uint8_t bssid[6], uint32_t gw, int8_t rssi, uint8_t channel);
    void (*on_disconnected)(void);
} wifi_sta_cbs_t;

// Connects to CONFIG_APP_WIFI_SSID, picking the strongest access point. After the first connection
// the station stays on that access point (no roaming) so the CSI baseline stays valid; if it can't
// reconnect to it several times in a row, it falls back to the strongest available one again.
void wifi_sta_start(const wifi_sta_cbs_t *cbs);
