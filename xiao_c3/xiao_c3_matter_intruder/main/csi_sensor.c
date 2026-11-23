// CSI capture and motion/occupancy detection.
//
// Per received frame from the access point, the 52 usable L-LTF subcarrier amplitudes are
// normalised by their mean (removes AGC gain jumps). Over each window the per-subcarrier
// standard deviation is averaged into one "motion score": a still room gives a low, steady score,
// a person moving in the radio path makes the multipath pattern fluctuate and the score rises.
//
// Calibration records the score distribution of the empty area; the detection threshold is
// mean + K*std of that baseline. Calibration runs at boot, whenever the access point changes
// (e.g. the unit was moved), and on request (BOOT button).
#include "csi_sensor.h"

#include <math.h>
#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define LLTF_BYTES   128                // 64 subcarriers x (imag, real)
#define N_SC         51                 // subcarriers 2..26 and -26..-1 (DC/guards/first word skipped)
#define QUEUE_DEPTH  64
#define CALIB_WINDOWS_MAX 240

static const char *TAG = "csi";

typedef struct {
    int8_t buf[LLTF_BYTES];
    int8_t rssi;
} csi_pkt_t;

typedef enum { ST_IDLE, ST_CAL_WAIT, ST_CAL_RUN, ST_RUN } state_t;

static QueueHandle_t s_queue;
static csi_occupancy_cb_t s_cb;
static uint8_t s_ap[6];
static volatile bool s_ap_valid;
static volatile bool s_cal_requested;
static volatile bool s_occupied;
static volatile bool s_calibrated;
static volatile uint32_t s_rx_all, s_rx_drop;
static uint8_t s_sc_index[N_SC];

static void build_subcarrier_index(void)
{
    // Buffer order is subcarrier 0..31 then -32..-1. Usable: 1..26 and -26..-1 (= index 38..63).
    // Subcarrier 1 shares the first word, which the hardware may flag as invalid: skip it too.
    int n = 0;
    for (int k = 2; k <= 26; k++) s_sc_index[n++] = k;
    for (int k = 38; k <= 63; k++) s_sc_index[n++] = k;
}

static void csi_rx_cb(void *ctx, wifi_csi_info_t *info)
{
    s_rx_all++;
    if (!s_ap_valid || info->len < LLTF_BYTES || memcmp(info->mac, s_ap, 6) != 0) {
        return;
    }
    csi_pkt_t p;
    memcpy(p.buf, info->buf, LLTF_BYTES);
    p.rssi = info->rx_ctrl.rssi;
    if (xQueueSend(s_queue, &p, 0) != pdTRUE) {
        s_rx_drop++;
    }
}

static void set_occupied(bool occ)
{
    if (occ == s_occupied) return;
    s_occupied = occ;
    ESP_LOGW(TAG, ">>> %s", occ ? "OCCUPIED (motion detected)" : "VACANT");
    if (s_cb) s_cb(occ);
}

static void sensor_task(void *arg)
{
    float sum[N_SC], sumsq[N_SC];
    int n = 0;
    int32_t rssi_sum = 0;
    memset(sum, 0, sizeof(sum));
    memset(sumsq, 0, sizeof(sumsq));

    state_t st = ST_IDLE;
    int64_t window_start = esp_timer_get_time();
    int64_t state_t0 = 0;
    static float cal[CALIB_WINDOWS_MAX];
    int cal_n = 0, cal_windows = 0;
    float base_mean = 0, base_std = 0, thr = 0;
    int above = 0;
    int64_t last_motion = 0;
    uint32_t last_all = 0, last_drop = 0;

    const int64_t window_us = (int64_t)CONFIG_APP_WINDOW_MS * 1000;
    const int cal_windows_target = (CONFIG_APP_CALIB_DURATION_S * 1000) / CONFIG_APP_WINDOW_MS;

    for (;;) {
        csi_pkt_t p;
        if (xQueueReceive(s_queue, &p, pdMS_TO_TICKS(20)) == pdTRUE) {
            float amp[N_SC], mean = 0;
            for (int i = 0; i < N_SC; i++) {
                int k = s_sc_index[i];
                float im = p.buf[2 * k], re = p.buf[2 * k + 1];
                amp[i] = sqrtf(re * re + im * im);
                mean += amp[i];
            }
            mean /= N_SC;
            if (mean > 0.5f) {
                for (int i = 0; i < N_SC; i++) {
                    float x = amp[i] / mean;
                    sum[i] += x;
                    sumsq[i] += x * x;
                }
                n++;
                rssi_sum += p.rssi;
            }
        }

        // Handle requests / connection state.
        if (s_cal_requested) {
            s_cal_requested = false;
            st = ST_CAL_WAIT;
            s_calibrated = false;
            state_t0 = esp_timer_get_time();
            set_occupied(false);
            ESP_LOGW(TAG, "Calibration requested: starts in %d s - leave the area or keep still",
                     CONFIG_APP_CALIB_DELAY_S);
        }
        if (!s_ap_valid && (st == ST_CAL_WAIT || st == ST_CAL_RUN)) {
            ESP_LOGW(TAG, "Disconnected during calibration - will restart it after reconnect");
            st = ST_IDLE;
            s_cal_requested = false;
            // csi_sensor_set_ap() re-requests calibration while not calibrated.
        }

        int64_t now = esp_timer_get_time();
        if (now - window_start < window_us) continue;
        window_start = now;

        // ---- End of window ----
        bool valid = n >= CONFIG_APP_MIN_PKTS_PER_WINDOW;
        float score = 0;
        if (valid) {
            for (int i = 0; i < N_SC; i++) {
                float m = sum[i] / n;
                float var = sumsq[i] / n - m * m;
                score += var > 0 ? sqrtf(var) : 0;
            }
            score /= N_SC;
        }
        int pkts = n;
        int rssi = n ? (int)(rssi_sum / n) : 0;
        n = 0;
        rssi_sum = 0;
        memset(sum, 0, sizeof(sum));
        memset(sumsq, 0, sizeof(sumsq));
        uint32_t all = s_rx_all, drop = s_rx_drop;
        uint32_t d_all = all - last_all, d_drop = drop - last_drop;
        last_all = all;
        last_drop = drop;

        switch (st) {
        case ST_IDLE:
            if (s_ap_valid) {
                ESP_LOGI(TAG, "pkts=%d (all=%lu drop=%lu) rssi=%d score=%.4f [not calibrated]", pkts,
                         (unsigned long)d_all, (unsigned long)d_drop, rssi, score);
            }
            break;

        case ST_CAL_WAIT: {
            int remaining = CONFIG_APP_CALIB_DELAY_S - (int)((now - state_t0) / 1000000);
            if (remaining > 0) {
                if (remaining % 5 == 0 || remaining <= 3) {
                    ESP_LOGW(TAG, "Calibration in %d s (pkts=%d rssi=%d)", remaining, pkts, rssi);
                }
                break;
            }
            ESP_LOGW(TAG, "Calibrating for %d s - keep the area empty", CONFIG_APP_CALIB_DURATION_S);
            st = ST_CAL_RUN;
            cal_n = 0;
            cal_windows = 0;
            break;
        }

        case ST_CAL_RUN:
            cal_windows++;
            if (valid && cal_n < CALIB_WINDOWS_MAX) cal[cal_n++] = score;
            ESP_LOGI(TAG, "cal %d/%d pkts=%d rssi=%d score=%.4f%s", cal_windows, cal_windows_target, pkts,
                     rssi, score, valid ? "" : " (too few packets)");
            if (cal_windows < cal_windows_target) break;
            if (cal_n < cal_windows_target / 2) {
                ESP_LOGE(TAG, "Calibration failed: only %d/%d valid windows (low CSI rate?) - retrying", cal_n,
                         cal_windows_target);
                s_cal_requested = true;
                st = ST_IDLE;
                break;
            }
            {
                float m = 0, v = 0, mx = 0;
                for (int i = 0; i < cal_n; i++) m += cal[i];
                m /= cal_n;
                for (int i = 0; i < cal_n; i++) {
                    v += (cal[i] - m) * (cal[i] - m);
                    if (cal[i] > mx) mx = cal[i];
                }
                base_mean = m;
                base_std = sqrtf(v / cal_n);
                float k = CONFIG_APP_DETECT_K_X10 / 10.0f;
                float min_thr = m * (1.0f + CONFIG_APP_DETECT_MIN_MARGIN_PCT / 100.0f);
                thr = m + k * base_std;
                if (thr < min_thr) thr = min_thr;
                ESP_LOGW(TAG, "Calibration done: baseline mean=%.4f std=%.4f max=%.4f -> threshold=%.4f",
                         base_mean, base_std, mx, thr);
            }
            above = 0;
            s_calibrated = true;
            st = ST_RUN;
            break;

        case ST_RUN: {
            bool motion = false;
            if (valid) {
                above = score > thr ? above + 1 : 0;
                if (above >= CONFIG_APP_DETECT_CONSECUTIVE) {
                    motion = true;
                    last_motion = now;
                    set_occupied(true);
                }
            }
            if (s_occupied && now - last_motion > (int64_t)CONFIG_APP_HOLD_TIME_S * 1000000) {
                set_occupied(false);
            }
            ESP_LOGI(TAG, "pkts=%d rssi=%d score=%.4f thr=%.4f x%.2f%s%s", pkts, rssi, score, thr,
                     thr > 0 ? score / thr : 0, motion ? " MOTION" : "", s_occupied ? " [occupied]" : "");
            if (!valid && s_ap_valid) {
                ESP_LOGW(TAG, "Low CSI rate (all=%lu drop=%lu)", (unsigned long)d_all, (unsigned long)d_drop);
            }
            break;
        }
        }
    }
}

void csi_sensor_start(csi_occupancy_cb_t cb)
{
    s_cb = cb;
    build_subcarrier_index();
    s_queue = xQueueCreate(QUEUE_DEPTH, sizeof(csi_pkt_t));
    configASSERT(s_queue);
    xTaskCreate(sensor_task, "csi_sensor", 4096, NULL, 5, NULL);

    wifi_csi_config_t cfg = {
        .lltf_en = true,
        .htltf_en = false,
        .stbc_htltf2_en = false,
        .ltf_merge_en = false,
        .channel_filter_en = false,  // keep subcarriers independent
        .manu_scale = false,
        .shift = 0,
    };
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(csi_rx_cb, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));
}

void csi_sensor_set_ap(const uint8_t bssid[6])
{
    static uint8_t calibrated_ap[6];
    static bool have_calibrated_ap;

    if (!bssid) {
        s_ap_valid = false;
        return;
    }
    memcpy(s_ap, bssid, 6);
    s_ap_valid = true;
    if (!have_calibrated_ap || memcmp(calibrated_ap, bssid, 6) != 0 || !s_calibrated) {
        if (have_calibrated_ap && memcmp(calibrated_ap, bssid, 6) != 0) {
            ESP_LOGW(TAG, "Access point changed - recalibrating");
        }
        memcpy(calibrated_ap, bssid, 6);
        have_calibrated_ap = true;
        s_cal_requested = true;
    }
}

void csi_sensor_request_calibration(void)
{
    s_cal_requested = true;
}

bool csi_sensor_is_occupied(void)
{
    return s_occupied;
}
