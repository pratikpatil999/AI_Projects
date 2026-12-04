# ESP-IDF Projects (built with Claude Code)

Embedded firmware projects built with Espressif **ESP-IDF** (C), focused on Wi-Fi sensing and
smart-home integration via **Matter**. Organised by board, then by project.

| Board | Project | Summary | Status |
|-------|---------|---------|--------|
| [Seeed XIAO ESP32-C3](xiao_c3/) | [xiao_c3_matter_intruder](xiao_c3/xiao_c3_matter_intruder/) | Wi-Fi CSI intruder detection exposed as a Matter Occupancy Sensor in Google Home | In development |
| [ESP32-S3-BOX-3](esp32_s3_box3/) | [box3_radar_presence](esp32_s3_box3/box3_radar_presence/) | Motion/presence detection with the BOX-3-SENSOR dock's AT581X 5.8 GHz radar, shown live on the LCD | Working |
| [ESP32 camera board](esp_cam/) | — | Camera projects | Planned |

## Layout
```
<board>/<project>/    one ESP-IDF project per folder, grouped by board
tools/                shared scripts (serial log capture, git guard tests)
.githooks/            pre-commit / commit-msg hooks that block secrets and generated files
```

## Tooling
- `tools/serial_capture.py <PORT> [-t SECONDS] [--reset] [-o FILE]`: a non-interactive,
  time-limited serial log capture (pyserial) that handles USB-Serial-JTAG re-enumeration.
- `tools/test_git_guards.sh`: a self-test proving that ignored files, secret strings, and
  MAC/private IP addresses can't be committed.

## Credentials
No credentials are stored in this repo. Each project reads its Wi-Fi settings from a local, gitignored
`sdkconfig.secrets` (template: `sdkconfig.secrets.example`). After cloning, enable the hooks:
```sh
git config core.hooksPath .githooks
```
