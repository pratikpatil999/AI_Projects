#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    bool present;
    uint32_t triggers;
    int64_t state_ms;         /* time in the current state */
    int64_t motion_total_ms;
    int64_t uptime_ms;
} ui_status_t;

/* Start the LCD and show the "starting" screen. */
esp_err_t ui_init(void);

/* Refresh the screen. No-op if ui_init() failed. */
void ui_update(const ui_status_t *st);

/* Replace the status with an error message. */
void ui_show_error(const char *msg);
