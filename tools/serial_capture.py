#!/usr/bin/env python3
"""Time-limited serial log capture for ESP32 boards (non-interactive replacement for `idf.py monitor`).

Examples:
    python tools/serial_capture.py COM5                 # 10 s at 115200
    python tools/serial_capture.py COM5 -t 30 --reset   # reset into app, capture 30 s
    python tools/serial_capture.py COM5 -o logs/run.log --until "Occupancy"

Exits 0 on success, 2 if the port can't be opened, 3 if --until text was not seen.
Survives USB re-enumeration (e.g. USB-Serial-JTAG on ESP32-C3 after reset) by reopening the port.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("pyserial not installed: pip install pyserial")


def open_port(port: str, baud: int) -> "serial.Serial":
    s = serial.Serial()
    s.port = port
    s.baudrate = baud
    s.timeout = 0.1
    # Keep DTR/RTS de-asserted on open so the chip isn't held in reset/bootloader.
    s.dtr = False
    s.rts = False
    s.open()
    return s


def esptool_watchdog_reset(port: str) -> bool:
    """Reset into the app via esptool's watchdog reset.

    On ESP32-C3/S3 USB-Serial-JTAG the RTS/DTR reset can leave the chip in download mode
    ("boot:0x0 (USB_BOOT) ... wait usb download"); a watchdog reset always boots from flash.
    """
    cmds = [[sys.executable, "-m", "esptool"]]
    for exe in ("esptool", "esptool.py"):
        path = shutil.which(exe)
        if path:
            cmds.append([path])
    for base in cmds:
        try:
            r = subprocess.run(base + ["-p", port, "--after", "watchdog-reset", "read-mac"],
                               capture_output=True, text=True, timeout=30)
        except (OSError, subprocess.TimeoutExpired):
            continue
        if r.returncode == 0:
            return True
    return False


def rts_reset(s: "serial.Serial") -> None:
    # Classic EN pulse via RTS; re-send DTR after each RTS change (Windows needs it to propagate).
    s.rts = True
    s.dtr = False
    time.sleep(0.1)
    s.rts = False
    s.dtr = False


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", help="serial port, e.g. COM5")
    ap.add_argument("-t", "--time", type=float, default=10.0, help="capture duration in seconds (default 10)")
    ap.add_argument("-b", "--baud", type=int, default=115200, help="baud rate (default 115200)")
    ap.add_argument("--reset", action="store_true",
                    help="reset the chip into the app before capturing (esptool watchdog reset)")
    ap.add_argument("--reset-method", choices=("watchdog", "rts"), default="watchdog",
                    help="watchdog (default, needs esptool) or rts (UART-bridge boards)")
    ap.add_argument("-o", "--out", help="also write the log to this file (put it under logs/)")
    ap.add_argument("--until", help="stop early once this text appears in the output")
    ap.add_argument("--timestamps", action="store_true", help="prefix each line with elapsed seconds")
    args = ap.parse_args()

    try:
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    except AttributeError:
        pass

    if args.reset and args.reset_method == "watchdog":
        if esptool_watchdog_reset(args.port):
            print("[serial_capture] chip reset (watchdog)", file=sys.stderr)
        else:
            print("[serial_capture] esptool watchdog reset failed - falling back to RTS reset", file=sys.stderr)
            args.reset_method = "rts"

    try:
        s = open_port(args.port, args.baud)
    except serial.SerialException as e:
        print(f"[serial_capture] cannot open {args.port}: {e}", file=sys.stderr)
        return 2

    out = None
    if args.out:
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        out = open(args.out, "w", encoding="utf-8", errors="replace", newline="\n")

    print(f"[serial_capture] {args.port} @ {args.baud}, {args.time:g} s", file=sys.stderr)
    if args.reset and args.reset_method == "rts":
        rts_reset(s)

    start = time.monotonic()
    deadline = start + args.time
    buf = b""
    found = False

    def emit(line: str) -> None:
        nonlocal found
        if args.timestamps:
            line = f"[{time.monotonic() - start:7.3f}] {line}"
        print(line, flush=True)
        if out:
            out.write(line + "\n")
        if args.until and args.until in line:
            found = True

    try:
        while time.monotonic() < deadline and not found:
            try:
                chunk = s.read(4096)
            except (serial.SerialException, OSError):
                # Port vanished (USB re-enumeration) — reopen until the deadline.
                try:
                    s.close()
                except Exception:
                    pass
                while time.monotonic() < deadline:
                    time.sleep(0.25)
                    try:
                        s = open_port(args.port, args.baud)
                        print("[serial_capture] port reopened", file=sys.stderr)
                        break
                    except serial.SerialException:
                        continue
                continue
            if not chunk:
                continue
            buf += chunk
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                emit(raw.rstrip(b"\r").decode("utf-8", errors="replace"))
                if found:
                    break
    except KeyboardInterrupt:
        pass
    finally:
        if buf and not found:
            emit(buf.rstrip(b"\r").decode("utf-8", errors="replace"))
        try:
            s.close()
        except Exception:
            pass
        if out:
            out.close()

    print(f"[serial_capture] done after {time.monotonic() - start:.1f} s", file=sys.stderr)
    if args.until and not found:
        print(f"[serial_capture] '{args.until}' not seen", file=sys.stderr)
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main())
