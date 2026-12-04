# Wi-Fi CSI Intruder Detection → Matter Occupancy Sensor (XIAO ESP32-C3)

Device-free presence detection using **Wi-Fi Channel State Information (CSI)** on a
Seeed Studio XIAO ESP32-C3, exposed to **Google Home** as a standard **Matter Occupancy Sensor**.
No camera, no PIR — motion is inferred from how a person disturbs the Wi-Fi channel between the
board and the home router.

> **Status:** in development. Wi-Fi + CSI motion detection with on-site calibration runs on the
> board; Matter integration is next. See the roadmap below.

## Hardware
| Part | Notes |
|------|-------|
| Seeed Studio XIAO ESP32-C3 | RISC-V @160 MHz, 4 MB flash, Wi-Fi 4 + BLE 5 |
| External U.FL antenna | improves link stability and CSI sensitivity |
| Wi-Fi mesh router | Access point (CSI source); Matter controller via Google Home |

## How it works
1. **Steady CSI source.** The ESP32-C3 joins the strongest mesh point (2.4 GHz, 20 MHz, power
   save off), then stays on that access point so the radio baseline doesn't change under it. It
   pings the gateway every 10 ms, and every reply produces one CSI sample (about 50–110 per second).
2. **Feature extraction.** For each frame from the access point, it takes the 51 usable L-LTF
   subcarrier amplitudes and normalises them by their mean, which cancels out automatic gain jumps.
3. **Motion score.** Each 1 s window gives a score: the mean, across subcarriers, of the standard
   deviation of the normalised amplitudes. A still room produces a low, flat score. A person moving
   through the radio path changes the multipath pattern, and the score rises.
4. **On-site calibration.** At boot there's a 15 s countdown, then 30 s of empty-room baseline is
   recorded. The threshold is set to *mean + 4σ*, and at least 15 % above the mean. Calibration
   repeats automatically when the unit joins a different access point, such as after being moved
   to another room or floor, and on demand with the **BOOT** button.
5. **Decision.** Motion is reported after 2 consecutive windows above the threshold, and occupancy
   is held for 30 s after the last motion. All of these values are configurable in `menuconfig`
   → *CSI sensing*.
6. **Next:** the occupancy state will drive the Matter **Occupancy Sensing** cluster, so Google Home
   can show it and run automations.

## Code layout
| File | Role |
|------|------|
| `main/wifi_sta.c` | Station connection: strongest-AP selection, staying on one access point, reconnect with fallback |
| `main/csi_sensor.c` | CSI callback → queue → processing task, plus the calibration and detection state machine |
| `main/main.c` | Wiring, ping traffic generator, BOOT-button recalibration |
| `main/Kconfig.projbuild` | Credentials (loaded from `sdkconfig.secrets`) and detection tuning options |

## Tech stack
ESP-IDF 6.1 (C, FreeRTOS) · Wi-Fi CSI API · lwIP ping · esp-matter (Matter over Wi-Fi, planned) · Google Home

## Build & flash
```sh
cd xiao_c3/xiao_c3_matter_intruder
cp sdkconfig.secrets.example sdkconfig.secrets   # fill in your Wi-Fi credentials (gitignored)
idf.py set-target esp32c3
idf.py build
idf.py -p <PORT> flash
python ../../tools/serial_capture.py <PORT> -t 60 --reset   # start the app and capture its logs
```
Credentials are never committed: `CMakeLists.txt` loads `sdkconfig.secrets` only if it exists.
The serial log leaves out the SSID, IP, gateway and BSSID unless `APP_LOG_NETWORK_IDS` is enabled.

> On the XIAO's built-in USB-Serial-JTAG, the reset at the end of `idf.py flash` leaves the chip in
> download mode. `serial_capture.py --reset` uses esptool's watchdog reset, which boots the app.

## Roadmap
- [x] Wi-Fi STA + CSI capture and logging
- [x] Motion detection with on-site calibration (boot, access-point change, BOOT button)
- [ ] Walk-test tuning of the threshold, window and hold time
- [ ] Matter Occupancy Sensor endpoint, commissioned to Google Home
- [ ] Walk-test evaluation: detection rate, false positives, latency

## Results
First run, at a desk about −42 dBm from the access point:
| Measure | Value |
|---------|-------|
| CSI rate | 50–110 samples/s at a 10 ms ping interval |
| Empty-room baseline | mean 0.0467, σ 0.0015 (30 s) → threshold 0.0537 |
| Idle after calibration | 0.85–0.94 × threshold; one single-window spike (1.10×), filtered by the 2-window rule |
| Firmware size | 0.81 MB (19 % of a 1 MB app partition free) |

**Walk test 1** (2 min: walking in the room for 60 s, then leaving for the adjacent room):
| Phase | Result |
|-------|--------|
| Walking in the room | Detected: scores 1.0–2.3× the threshold, ~70 % of windows above it, occupied throughout |
| After leaving | Switched to vacant 30 s after the last motion, matching the hold time |
| Walking in the adjacent room | Weak response (~1.1×), occasionally crossing the threshold |

_Next: tune the threshold so it separates in-room motion from the adjacent room._
