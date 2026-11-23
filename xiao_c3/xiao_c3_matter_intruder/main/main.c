// XIAO ESP32-C3 Wi-Fi CSI occupancy sensor.
// Step 1: Wi-Fi station + CSI motion detection with on-site calibration. Matter comes later.
#include <string.h>
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/ip_addr.h"
#include "nvs_flash.h"
#include "ping/ping_sock.h"
#include "sdkconfig.h"

#include "csi_sensor.h"
#include "wifi_sta.h"

#define BOOT_BUTTON_GPIO GPIO_NUM_9  // XIAO ESP32-C3 "B" button, active low

static const char *TAG = "app";
static esp_ping_handle_t s_ping;

// Steady ICMP traffic to the router: every reply is a CSI sample from the access point.
static void ping_start(uint32_t gw)
{
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.target_addr.type = IPADDR_TYPE_V4;
    cfg.target_addr.u_addr.ip4.addr = gw;
    cfg.count = ESP_PING_COUNT_INFINITE;
    cfg.interval_ms = CONFIG_APP_PING_INTERVAL_MS;
    cfg.timeout_ms = 1000;
    cfg.data_size = 16;
    esp_ping_callbacks_t cbs = {0};
    if (esp_ping_new_session(&cfg, &cbs, &s_ping) == ESP_OK) {
        esp_ping_start(s_ping);
    } else {
        ESP_LOGE(TAG, "Failed to start ping session");
        s_ping = NULL;
    }
}

static void ping_stop(void)
{
    if (s_ping) {
        esp_ping_stop(s_ping);
        esp_ping_delete_session(s_ping);
        s_ping = NULL;
    }
}

static void on_connected(const uint8_t bssid[6], uint32_t gw, int8_t rssi, uint8_t channel)
{
    ping_stop();
    csi_sensor_set_ap(bssid);
    ping_start(gw);
}

static void on_disconnected(void)
{
    ping_stop();
    csi_sensor_set_ap(NULL);
}

static void on_occupancy(bool occupied)
{
    // Step 3 will report this through the Matter Occupancy Sensing cluster.
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_LOGI(TAG, "XIAO ESP32-C3 CSI occupancy sensor");
    if (strlen(CONFIG_APP_WIFI_SSID) == 0) {
        ESP_LOGE(TAG, "No Wi-Fi credentials: copy sdkconfig.secrets.example to sdkconfig.secrets, "
                      "delete sdkconfig and rebuild");
        return;
    }

    const wifi_sta_cbs_t cbs = {.on_connected = on_connected, .on_disconnected = on_disconnected};
    wifi_sta_start(&cbs);
    csi_sensor_start(on_occupancy);

    gpio_config_t btn = {
        .pin_bit_mask = 1ULL << BOOT_BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&btn);
    ESP_LOGI(TAG, "Press BOOT to recalibrate (e.g. after moving the unit)");

    bool was_pressed = false;
    for (;;) {
        bool pressed = gpio_get_level(BOOT_BUTTON_GPIO) == 0;
        if (pressed && !was_pressed) {
            ESP_LOGW(TAG, "BOOT pressed");
            csi_sensor_request_calibration();
        }
        was_pressed = pressed;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}
