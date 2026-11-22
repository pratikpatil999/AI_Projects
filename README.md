# ESP-IDF Projects

Embedded firmware projects built with Espressif **ESP-IDF** (C), focused on Wi-Fi sensing and
smart-home integration via **Matter**.

| Project | Board | Summary | Status |
|---------|-------|---------|--------|
| [xiao_c3](xiao_c3/) | Seeed XIAO ESP32-C3 | Wi-Fi CSI intruder detection exposed as a Matter Occupancy Sensor in Google Home | In development |
| [esp_cam](esp_cam/) | ESP32 camera board | Camera project | Planned |

## Repository layout
```
xiao_c3/   esp_cam/   one ESP-IDF project per device
tools/                shared scripts (serial log capture, git guard tests)
.githooks/            pre-commit / commit-msg hooks that block secrets and generated files
```

## Tooling
- `tools/serial_capture.py <PORT> [-t SECONDS] [--reset] [-o FILE]` — non-interactive,
  time-limited serial log capture (pyserial); handles USB-Serial-JTAG re-enumeration.
- `tools/test_git_guards.sh` — self-test proving ignored files and secret strings can't be committed.

## Credentials
No credentials are stored in this repo. Each project reads Wi-Fi settings from a local, gitignored
`sdkconfig.secrets` (template: `sdkconfig.secrets.example`). After cloning, enable the hooks:
```sh
git config core.hooksPath .githooks
```
