# Wi-Fi CSI Intruder Detection → Matter Occupancy Sensor (XIAO ESP32-C3)

Device-free presence detection using **Wi-Fi Channel State Information (CSI)** on a
Seeed Studio XIAO ESP32-C3, exposed to **Google Home** as a standard **Matter Occupancy Sensor**.
No camera, no PIR — motion is inferred from how a person disturbs the Wi-Fi channel between the
board and the home router.

> **Status:** in development — project scaffold only. See the roadmap below.

## Hardware
| Part | Notes |
|------|-------|
| Seeed Studio XIAO ESP32-C3 | RISC-V @160 MHz, 4 MB flash, Wi-Fi 4 + BLE 5 |
| External U.FL antenna | improves link stability and CSI sensitivity |
| Google Nest Wifi Pro | Wi-Fi AP (CSI source) and Matter controller via Google Home |

## How it works (planned)
1. The ESP32-C3 joins the 2.4 GHz network and receives a steady stream of packets from the router.
2. For every packet the Wi-Fi driver reports CSI — per-subcarrier amplitude/phase.
3. `esp-radar` / `esp_wifi_sensing` computes motion metrics (amplitude variance over a sliding window).
4. After calibration on an empty room, a threshold + hold-time decides *occupied / unoccupied*.
5. The result drives the Matter **Occupancy Sensing** cluster, so Google Home can show it and run
   automations (e.g. notify when motion is detected while away).

## Tech stack
ESP-IDF ≥ 5.4 (C) · esp-radar / esp_wifi_sensing · esp-matter (Matter over Wi-Fi) · Google Home

## Build & flash
```sh
cd xiao_c3/xiao_c3_matter_intruder
cp sdkconfig.secrets.example sdkconfig.secrets   # fill in your Wi-Fi credentials (gitignored)
idf.py set-target esp32c3
idf.py build
idf.py -p <PORT> flash
python ../../tools/serial_capture.py <PORT> -t 15 --reset   # time-limited log capture
```
Credentials are never committed: `CMakeLists.txt` loads `sdkconfig.secrets` only if it exists.

## Roadmap
- [ ] Wi-Fi STA + CSI capture and logging
- [ ] Motion/presence detection with empty-room calibration
- [ ] Matter Occupancy Sensor endpoint, commissioned to Google Home
- [ ] Walk-test evaluation: detection rate, false positives, latency

## Results
_To be added after walk tests._
