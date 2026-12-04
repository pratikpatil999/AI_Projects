#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    bool present;          /* OUT level after the edge */
    int64_t timestamp_us;  /* esp_timer time of the edge */
} radar_event_t;

/* Configure the AT581X over I2C and start watching its OUT pin.
 * Edges are delivered through radar_wait_event(). */
esp_err_t radar_init(void);

/* Block up to timeout_ms for the next presence edge. Returns true if one arrived. */
bool radar_wait_event(radar_event_t *ev, uint32_t timeout_ms);

/* Current OUT pin level (true = motion/presence). */
bool radar_is_present(void);
