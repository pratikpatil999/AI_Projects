// Scaffold entry point. CSI capture, detection and Matter integration are added in later steps.
#include <string.h>
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "app";

void app_main(void)
{
    ESP_LOGI(TAG, "XIAO ESP32-C3 CSI occupancy sensor - scaffold");
    ESP_LOGI(TAG, "Wi-Fi credentials %s", strlen(CONFIG_APP_WIFI_SSID) ? "configured" : "missing (see sdkconfig.secrets.example)");
}
