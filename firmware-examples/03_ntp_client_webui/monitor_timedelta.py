#!/usr/bin/env python3
"""Monitor time difference between ESP32 and host PC via serial.

Usage:
    python monitor_timedelta.py [PORT] [--baud BAUD]

    PORT defaults to auto-detected USB-serial device.
    BAUD defaults to 2000000.

Requires: pip install pyserial
"""

import sys
import time
import argparse
from datetime import datetime
import serial
import serial.tools.list_ports


def find_esp32_port():
    """Try to auto-detect a USB-serial adapter."""
    keywords = ("cp210", "ch340", "ch341", "ftdi", "silabs", "usb serial", "usb uart")
    for p in serial.tools.list_ports.comports():
        if any(kw in p.description.lower() for kw in keywords):
            return p.device
    ports = serial.tools.list_ports.comports()
    return ports[0].device if ports else None


def parse_esp32_timestamp(line: str):
    """Return (unix_float, iface) from '2026-06-16T12:34:56.123456Z [ETH]', or (None, None)."""
    parts = line.strip().split()
    if not parts:
        return None, None
    ts_part = parts[0]
    iface = parts[1].strip("[]") if len(parts) > 1 and parts[1].startswith("[") else ""
    if not ts_part.endswith("Z") or "T" not in ts_part:
        return None, None
    try:
        dt = datetime.fromisoformat(ts_part[:-1] + "+00:00")
        return dt.timestamp(), iface
    except ValueError:
        return None, None


def main():
    """Read ESP32 serial timestamps and report clock delta vs host."""
    parser = argparse.ArgumentParser(
        description="Monitor ESP32 vs PC clock difference over serial."
    )
    parser.add_argument("port", nargs="?", help="Serial port, e.g. /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=2000000, help="Baud rate (default 2000000)")
    args = parser.parse_args()

    port = args.port or find_esp32_port()
    if not port:
        print("ERROR: No serial port found. Pass one as an argument.", file=sys.stderr)
        sys.exit(1)

    print(f"Connecting to {port} @ {args.baud} baud …")

    diffs_ms: list[float] = []

    try:
        ser = serial.Serial(port, args.baud, timeout=2)
    except serial.SerialException as e:
        print(f"ERROR: {e}", file=sys.stderr)
        sys.exit(1)

    sep = f"{'timestamp (UTC)':27s} {'if':4s}  {'delta ms':>10s}  {'min':>10s}  {'max':>10s}  {'avg':>10s}"
    with ser:
        print("Connected. Ctrl+C to stop.\n")
        print(sep)
        print("-" * len(sep))

        while True:
            try:
                raw = ser.readline()
                # Capture PC time immediately after the line arrives.
                pc_ts = time.time()

                line = raw.decode("utf-8", errors="replace").strip()
                if not line:
                    continue

                esp_ts, iface = parse_esp32_timestamp(line)
                if esp_ts is None:
                    # Status / boot message — show as info.
                    print(f"  [info] {line}")
                    continue

                ts_display = line.split()[0]
                diff_ms = (esp_ts - pc_ts) * 1000
                diffs_ms.append(diff_ms)

                print(
                    f"{ts_display:27s} {iface:4s}  {diff_ms:+10.3f}"
                    f"  {min(diffs_ms):+10.3f}  {max(diffs_ms):+10.3f}"
                    f"  {sum(diffs_ms)/len(diffs_ms):+10.3f}"
                )

            except KeyboardInterrupt:
                break

    n = len(diffs_ms)
    print(f"\nStopped after {n} sample(s).")
    if n:
        print(
            f"Final stats — min: {min(diffs_ms):+.3f} ms  "
            f"max: {max(diffs_ms):+.3f} ms  "
            f"avg: {sum(diffs_ms)/n:+.3f} ms"
        )


if __name__ == "__main__":
    main()
