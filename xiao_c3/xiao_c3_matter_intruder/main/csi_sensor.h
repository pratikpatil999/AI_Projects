#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef void (*csi_occupancy_cb_t)(bool occupied);

// Registers the CSI callback and starts the processing task. Call after Wi-Fi is started.
void csi_sensor_start(csi_occupancy_cb_t cb);

// Sets the access point whose frames are analysed (NULL while disconnected).
// A different access point than the one calibrated against triggers a new calibration.
void csi_sensor_set_ap(const uint8_t bssid[6]);

// Starts a new empty-room calibration (after the configured countdown).
void csi_sensor_request_calibration(void);

bool csi_sensor_is_occupied(void);
