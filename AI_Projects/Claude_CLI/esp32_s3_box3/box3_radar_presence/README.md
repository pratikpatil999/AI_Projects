# box3_radar_presence

Motion and presence detection on the **ESP32-S3-BOX-3** using the AT581X 5.8 GHz microwave radar
on the BOX-3-SENSOR dock, with a live status screen on the LCD. Built with ESP-IDF in C.

## Hardware
| Part | Details |
|------|---------|
| Main unit | ESP32-S3-BOX-3: ESP32-S3 (dual-core 240 MHz), 16 MB flash, 16 MB PSRAM |
| Dock | ESP32-S3-BOX-3-SENSOR: AT581X radar, AHT20 temp/humidity, IR TX/RX |
| Radar config bus | I2C (port 1, 100 kHz), SDA GPIO41 / SCL GPIO40, address `0x28` |
| Display | 320x240 ILI9341 LCD, driven by the [`esp-box-3`](https://components.espressif.com/components/espressif/esp-box-3) BSP and LVGL 9 |
| Radar output | GPIO21, high while motion is detected |

## How it works
1. The I2C bus to the dock is scanned. If no AT581X is found at `0x28`, the firmware reports that the dock is missing.
2. The radar is configured over I2C through Espressif's [`at581x`](https://components.espressif.com/components/espressif/at581x)
   component. The settings are the detection threshold, gain, trigger hold time, protection (blind) time and RF power.
3. GPIO21 raises an interrupt on any edge. The ISR records the level and a timestamp and passes them through a FreeRTOS
   queue to the main task.
4. The main task waits out the radar's ~2 s power-on self-check and discards those edges. It then logs each motion
   start and stop with its duration, plus a status line every 10 s (current state, trigger count, total motion time).

```
AT581X --I2C config--> ESP32-S3 (GPIO40/41)
AT581X --OUT---------> GPIO21 ISR -> queue -> app task -> log + LCD (LVGL)
```

### Display
The background is red with **MOTION** while the radar output is active, and dark blue with **CLEAR** otherwise.
Below that are the time in motion or since the last motion, the trigger count, total motion time and uptime.
It refreshes about five times a second. If the dock is missing, the screen reports that.

The BSP's internal I2C bus (touch) is moved to port 0 (`CONFIG_BSP_I2C_NUM=0`), because the radar driver uses port 1.

Tuning options are under `idf.py menuconfig` → **BOX-3 Radar**:

| Option | Default | Effect |
|--------|---------|--------|
| `RADAR_DELTA` | 200 | Detection threshold (0–1023). Higher means shorter range |
| `RADAR_GAIN` | 3 | Gain stage (0–12, 3–9 recommended). Higher means less gain (less sensitive), per the driver header |
| `RADAR_KEEP_MS` | 1500 | How long OUT stays high after a trigger |
| `RADAR_PROTECT_MS` | 1000 | Blind time after OUT drops |
| `RADAR_STATUS_PERIOD_S` | 10 | Interval between status log lines |

## Build & flash
Requires ESP-IDF ≥ 5.4 (tested on 6.1). This project uses no Wi-Fi and needs no credentials.
```sh
idf.py set-target esp32s3
idf.py build
idf.py -p <PORT> flash
```
The BOX-3 uses the ESP32-S3's built-in USB-Serial-JTAG for its console. After flashing, the chip may stay in
download mode. Reset it with the button, or run `python ../../tools/serial_capture.py <PORT> --reset -t 30`
to start the app and capture its logs.

Example output:
```
I (3145) app: Radar ready: delta=200 gain=3 hold=1500 ms on GPIO21. Waiting for motion...
I (15905) app: MOTION #1 (quiet for 12767 ms)
I (17445) app: CLEAR (motion lasted 1536 ms)
I (23445) app: status: clear | triggers=1 | motion time=1536 ms | uptime=23 s
```

## Results
- Verified on hardware: the dock is detected over I2C and the radar is configured. A hand wave sets the output, which
  stays high for the configured ~1.5 s hold time. No false triggers were seen while the scene was still.
- Display firmware boots and runs alongside the radar: five motion events were logged in a 45 s capture.
- The power-on self-check pulse (~2.1 s) is filtered out, so it no longer counts as motion.

## Status / roadmap
- [x] AT581X configuration over I2C, interrupt-driven presence events
- [x] Show presence state on the BOX-3 display
- [ ] Read the dock's AHT20 temperature and humidity
- [ ] Measure detection range against the delta/gain settings
- [ ] Wi-Fi and Matter occupancy sensor
