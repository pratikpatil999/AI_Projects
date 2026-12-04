/*
 * Radar status screen on the BOX-3's 320x240 LCD (esp-box-3 BSP + LVGL 9).
 * The background colour follows the radar state so it is readable across a room.
 */
#include "ui.h"

#include <inttypes.h>
#include <stdio.h>
#include "bsp/esp-bsp.h"
#include "esp_check.h"
#include "lvgl.h"

static const char *TAG = "ui";

#define COLOR_IDLE    0x1B263B
#define COLOR_MOTION  0xB3261E
#define COLOR_ERROR   0x7A4B00
#define LOCK_MS       100

static bool s_ready;
static lv_obj_t *s_screen, *s_state, *s_detail;
static lv_obj_t *s_value[3];

static void fmt_duration(char *buf, size_t len, int64_t ms)
{
    int64_t s = ms / 1000;
    if (s < 60) {
        snprintf(buf, len, "%" PRId64 " s", s);
    } else if (s < 3600) {
        snprintf(buf, len, "%" PRId64 "m %02" PRId64 "s", s / 60, s % 60);
    } else {
        snprintf(buf, len, "%" PRId64 "h %02" PRId64 "m", s / 3600, (s / 60) % 60);
    }
}

static void set_background(uint32_t color)
{
    lv_obj_set_style_bg_color(s_screen, lv_color_hex(color), 0);
}

static lv_obj_t *make_label(const lv_font_t *font, const char *text, lv_align_t align, int x, int y)
{
    lv_obj_t *l = lv_label_create(s_screen);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, text);
    lv_obj_align(l, align, x, y);
    return l;
}

esp_err_t ui_init(void)
{
    ESP_RETURN_ON_FALSE(bsp_display_start(), ESP_FAIL, TAG, "display start failed");
    ESP_RETURN_ON_FALSE(bsp_display_lock(0), ESP_ERR_TIMEOUT, TAG, "display lock failed");

    s_screen = lv_screen_active();
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(s_screen, false);
    set_background(COLOR_IDLE);

    make_label(&lv_font_montserrat_20, "Room radar", LV_ALIGN_TOP_MID, 0, 14);
    s_state = make_label(&lv_font_montserrat_48, "STARTING", LV_ALIGN_CENTER, 0, -28);
    s_detail = make_label(&lv_font_montserrat_20, "Radar self-check...", LV_ALIGN_CENTER, 0, 18);

    static const char *const names[3] = {"Triggers", "Motion time", "Uptime"};
    for (int i = 0; i < 3; i++) {
        int x = (i - 1) * 104;
        make_label(&lv_font_montserrat_14, names[i], LV_ALIGN_BOTTOM_MID, x, -42);
        s_value[i] = make_label(&lv_font_montserrat_20, "-", LV_ALIGN_BOTTOM_MID, x, -14);
    }
    bsp_display_unlock();
    bsp_display_backlight_on();
    s_ready = true;
    return ESP_OK;
}

void ui_update(const ui_status_t *st)
{
    char dur[24], line[48];
    if (!s_ready || !bsp_display_lock(LOCK_MS)) {
        return;
    }
    set_background(st->present ? COLOR_MOTION : COLOR_IDLE);
    lv_label_set_text_static(s_state, st->present ? "MOTION" : "CLEAR");

    fmt_duration(dur, sizeof(dur), st->state_ms);
    if (st->present) {
        snprintf(line, sizeof(line), "for %s", dur);
    } else if (st->triggers == 0) {
        snprintf(line, sizeof(line), "No motion yet");
    } else {
        snprintf(line, sizeof(line), "Last motion %s ago", dur);
    }
    lv_label_set_text(s_detail, line);

    lv_label_set_text_fmt(s_value[0], "%" PRIu32, st->triggers);
    fmt_duration(dur, sizeof(dur), st->motion_total_ms);
    lv_label_set_text(s_value[1], dur);
    fmt_duration(dur, sizeof(dur), st->uptime_ms);
    lv_label_set_text(s_value[2], dur);
    bsp_display_unlock();
}

void ui_show_error(const char *msg)
{
    if (!s_ready || !bsp_display_lock(0)) {
        return;
    }
    set_background(COLOR_ERROR);
    lv_label_set_text(s_state, "ERROR");
    lv_label_set_text(s_detail, msg);
    bsp_display_unlock();
}
