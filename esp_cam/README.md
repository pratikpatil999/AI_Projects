# ESP32 Camera Project

> **Status:** planned — hardware and goals to be defined.

## Build & flash
```sh
cd esp_cam
cp sdkconfig.secrets.example sdkconfig.secrets   # fill in credentials (gitignored)
idf.py build
idf.py -p <PORT> flash
python ../tools/serial_capture.py <PORT> --reset
```
