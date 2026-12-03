#!/usr/bin/env python3
"""Probe CH342 ports: send CR and capture whatever the console echoes."""
import sys, time, argparse
import serial

def probe(port, baud, seconds):
    try:
        ser = serial.Serial(port, baud, timeout=0.2)
    except Exception as e:
        print(f"{port}: OPEN FAILED: {e}")
        return
    time.sleep(0.2)
    ser.reset_input_buffer()
    buf = b""
    deadline = time.time() + seconds
    # Nudge with carriage returns a few times
    for i in range(3):
        ser.write(b"\r")
        ser.flush()
        end = time.time() + seconds / 3
        while time.time() < end:
            chunk = ser.read(4096)
            if chunk:
                buf += chunk
        time.sleep(0.1)
    ser.close()
    text = buf.decode("utf-8", "replace")
    print(f"=== {port} ({len(buf)} bytes) ===")
    print(text[-3000:] if text else "(no data)")
    print("=== end ===\n")

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--seconds", type=float, default=3)
    ap.add_argument("ports", nargs="+")
    a = ap.parse_args()
    for p in a.ports:
        probe(p, a.baud, a.seconds)
