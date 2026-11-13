#!/usr/bin/env python3
"""Non-interactive serial log capture (AGENTS.md §2). Requires pyserial only."""
import argparse
import os
import sys
import time

import serial
from serial.tools import list_ports

UART_BRIDGE_VIDS = (0x10C4, 0x1A86)  # CP210x, WCH: the UART USB-C port


def find_port():
    ports = list(list_ports.comports())
    for p in ports:
        if p.vid in UART_BRIDGE_VIDS:
            return p.device
    return ports[0].device if ports else None


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--port", default=None)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--seconds", type=float, default=15)
    ap.add_argument("--out", default="logs/serial.log")
    ap.add_argument("--reset", action="store_true", help="pulse EN via RTS before capture")
    a = ap.parse_args()

    port = a.port or find_port()
    if not port:
        print("serial_capture: no serial port found", file=sys.stderr)
        return 0

    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = port, a.baud, 0.1
    ser.dtr = False  # set before open() so the board is not held in reset/bootloader
    ser.rts = False
    ser.open()

    if a.reset:
        ser.rts = True
        time.sleep(0.1)
        ser.rts = False

    os.makedirs(os.path.dirname(a.out) or ".", exist_ok=True)
    deadline = time.monotonic() + a.seconds
    with open(a.out, "wb") as f:
        while time.monotonic() < deadline:
            data = ser.read(1024)
            if data:
                f.write(data)
                sys.stdout.write(data.decode("utf-8", errors="replace"))
                sys.stdout.flush()
    ser.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
