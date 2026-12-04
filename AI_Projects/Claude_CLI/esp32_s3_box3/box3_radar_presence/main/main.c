/*
 * ESP32-S3-BOX-3 + BOX-3-SENSOR dock: AT581X radar presence detection.
 * Shows the live state on the LCD and logs every motion start/stop with its duration,
 * plus a periodic status line.
 */
#include <inttypes.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "radar.h"
#include "ui.h"

static const char *TAG = "app";

#define STATUS_PERIOD_US ((int64_t)CONFIG_RADAR_STATUS_PERIOD_S * 1000000)

void app_main(void)
{
    /* Display first, so a missing dock can be reported on screen. Without it, keep logging. */
    esp_err_t err = ui_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Display init failed: %s", esp_err_to_name(err));
    }
    err = radar_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Radar init failed: %s", esp_err_to_name(err));
        ui_show_error(err == ESP_ERR_NOT_FOUND ? "Sensor dock not found" : "Radar init failed");
        return;
    }
    /* The AT581X pulses OUT high during its ~2 s power-on self-check: wait it out and
     * drop those edges so they aren't counted as motion. (Also gives USB-Serial-JTAG time
     * to re-enumerate so the lines below reach the host.) */
    vTaskDelay(pdMS_TO_TICKS(3000));
    radar_event_t ev;
    while (radar_wait_event(&ev, 0)) {
    }
    ESP_LOGI(TAG, "Radar ready: delta=%d gain=%d hold=%d ms on GPIO%d. Waiting for motion...",
             CONFIG_RADAR_DELTA, CONFIG_RADAR_GAIN, CONFIG_RADAR_KEEP_MS, CONFIG_RADAR_OUT_GPIO);

    bool present = radar_is_present();
    int64_t since_us = esp_timer_get_time();
    uint32_t triggers = 0;
    int64_t present_total_us = 0;
    int64_t next_status_us = since_us + STATUS_PERIOD_US;

    while (true) {
        /* Edges can bounce or arrive in pairs; only act on real state changes. */
        if (radar_wait_event(&ev, 200) && ev.present != present) {
            int64_t dur_ms = (ev.timestamp_us - since_us) / 1000;
            if (ev.present) {
                triggers++;
                ESP_LOGI(TAG, "MOTION #%" PRIu32 " (quiet for %" PRId64 " ms)", triggers, dur_ms);
            } else {
                present_total_us += ev.timestamp_us - since_us;
                ESP_LOGI(TAG, "CLEAR (motion lasted %" PRId64 " ms)", dur_ms);
            }
            present = ev.present;
            since_us = ev.timestamp_us;
        }

        int64_t now = esp_timer_get_time();
        int64_t active_ms = (present_total_us + (present ? now - since_us : 0)) / 1000;
        const ui_status_t st = {
            .present = present,
            .triggers = triggers,
            .state_ms = (now - since_us) / 1000,
            .motion_total_ms = active_ms,
            .uptime_ms = now / 1000,
        };
        ui_update(&st);

        if (now >= next_status_us) {
            ESP_LOGI(TAG, "status: %s | triggers=%" PRIu32 " | motion time=%" PRId64 " ms | uptime=%" PRId64 " s",
                     present ? "MOTION" : "clear", triggers, active_ms, now / 1000000);
            next_status_us = now + STATUS_PERIOD_US;
        }
    }
}
