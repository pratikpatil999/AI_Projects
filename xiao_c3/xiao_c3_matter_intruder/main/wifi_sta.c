#include "wifi_sta.h"

#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

#define RECONNECT_DELAY_US   (2 * 1000 * 1000)
#define MAX_PINNED_FAILURES  5

static const char *TAG = "wifi_sta";
static wifi_sta_cbs_t s_cbs;
static esp_timer_handle_t s_reconnect_timer;
static wifi_config_t s_cfg;
static int s_failures;
static bool s_connected;

static void reconnect_cb(void *arg)
{
    esp_wifi_connect();
}

static void unpin_bssid(void)
{
    if (s_cfg.sta.bssid_set) {
        ESP_LOGW(TAG, "Pinned access point unreachable, scanning for the strongest one");
        s_cfg.sta.bssid_set = false;
        esp_wifi_set_config(WIFI_IF_STA, &s_cfg);
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *ev = data;
        if (s_connected) {
            s_connected = false;
            if (s_cbs.on_disconnected) {
                s_cbs.on_disconnected();
            }
        }
        s_failures++;
        if (s_failures <= 3 || s_failures % 10 == 0) {
            ESP_LOGW(TAG, "Disconnected (reason %d), retry %d", ev->reason, s_failures);
        }
        if (s_failures >= MAX_PINNED_FAILURES) {
            unpin_bssid();
        }
        esp_timer_start_once(s_reconnect_timer, RECONNECT_DELAY_US);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = data;
        wifi_ap_record_t ap = {0};
        esp_wifi_sta_get_ap_info(&ap);
        s_failures = 0;
        s_connected = true;
#if CONFIG_APP_LOG_NETWORK_IDS
        ESP_LOGI(TAG, "Connected: ip " IPSTR ", gw " IPSTR ", bssid " MACSTR ", ch %d, rssi %d dBm",
                 IP2STR(&ev->ip_info.ip), IP2STR(&ev->ip_info.gw), MAC2STR(ap.bssid), ap.primary, ap.rssi);
#else
        ESP_LOGI(TAG, "Connected: ch %d, rssi %d dBm", ap.primary, ap.rssi);
#endif
        // Stay on this access point from now on.
        if (!s_cfg.sta.bssid_set || memcmp(s_cfg.sta.bssid, ap.bssid, 6) != 0) {
            memcpy(s_cfg.sta.bssid, ap.bssid, 6);
            s_cfg.sta.bssid_set = true;
            esp_wifi_set_config(WIFI_IF_STA, &s_cfg);
        }
        if (s_cbs.on_connected) {
            s_cbs.on_connected(ap.bssid, ev->ip_info.gw.addr, ap.rssi, ap.primary);
        }
    }
}

void wifi_sta_start(const wifi_sta_cbs_t *cbs)
{
    s_cbs = *cbs;

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    // Clear name in the router's device list (sent with the DHCP request).
    ESP_ERROR_CHECK(esp_netif_set_hostname(netif, CONFIG_APP_HOSTNAME));

    // The Wi-Fi driver's info logs include the SSID: keep them to warnings and above.
    esp_log_level_set("wifi", ESP_LOG_WARN);
#if !CONFIG_APP_LOG_NETWORK_IDS
    esp_log_level_set("esp_netif_handlers", ESP_LOG_WARN);   // prints the IP and gateway
#endif

    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    const esp_timer_create_args_t targs = {.callback = reconnect_cb, .name = "wifi_reconnect"};
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_reconnect_timer));

    memset(&s_cfg, 0, sizeof(s_cfg));
    strlcpy((char *)s_cfg.sta.ssid, CONFIG_APP_WIFI_SSID, sizeof(s_cfg.sta.ssid));
    strlcpy((char *)s_cfg.sta.password, CONFIG_APP_WIFI_PASSWORD, sizeof(s_cfg.sta.password));
    s_cfg.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;      // see every mesh point...
    s_cfg.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;  // ...and join the strongest
    s_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    s_cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &s_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    // CSI needs every packet: no modem sleep. 20 MHz keeps the 64-subcarrier layout fixed.
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW20));
}
