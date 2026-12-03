#!/usr/bin/env python3
"""Serial console for i.MX8MP: login (empty root pw), answer DSR, run commands."""
import sys, time, re, argparse
import serial

PORT = "/dev/cu.usbmodem53620080523"
BAUD = 115200
MARK = "__DSH_DONE__"

class Console:
    def __init__(self, port=PORT, baud=BAUD):
        self.ser = serial.Serial(port, baud, timeout=0.05)
        time.sleep(0.3)
        self.ser.reset_input_buffer()

    def _pump(self, data, seconds):
        end = time.time() + seconds
        while time.time() < end:
            chunk = self.ser.read(4096)
            if chunk:
                for _ in range(chunk.count(b"\x1b[6n")):
                    self.ser.write(b"\x1b[1;1R")
                self.ser.flush()
                data += chunk
            else:
                time.sleep(0.01)
        return data

    def read_until(self, patterns, timeout=10.0):
        pats = [re.compile(p, re.M) for p in patterns]
        data = b""
        end = time.time() + timeout
        while time.time() < end:
            data = self._pump(data, 0.15)
            for i, p in enumerate(pats):
                if p.search(data):
                    return i, data
        return -1, data

    def send_line(self, line):
        self.ser.write(line.encode() + b"\r")
        self.ser.flush()

    def login(self, user="root", password="", timeout=12):
        # Break out of any continuation prompt or stale state first
        for _ in range(3):
            self.ser.write(b"\x03")
            self.ser.flush()
            time.sleep(0.12)
        self.ser.write(b"\n")
        self.ser.flush()
        time.sleep(0.2)
        self.ser.reset_input_buffer()
        # look for prompt/login/password
        for attempt in range(3):
            self.send_line("")
            idx, data = self.read_until(
                [rb"login: ", rb"[Pp]assword: ", rb"DSH> ", rb"[#$] "], timeout=4)
            if idx in (2, 3):
                return True, data
            if idx == 1:
                self.send_line(password)
                idx, data = self.read_until([rb"DSH> ", rb"[#$] "], timeout=timeout)
                if idx >= 0:
                    return True, data
                continue
            if idx == 0:
                self.send_line(user)
                idx, data = self.read_until([rb"[Pp]assword: ", rb"DSH> ", rb"[#$] "], timeout=4)
                if idx == 0:
                    self.send_line(password)
                    idx, data = self.read_until([rb"DSH> ", rb"[#$] "], timeout=timeout)
                    if idx >= 0:
                        return True, data
                elif idx > 0:
                    return True, data
                continue
        return False, data

    def setup(self):
        self.send_line("export TERM=dumb; export PS1='DSH> '; unset PROMPT_COMMAND")
        _, data = self.read_until([rb"DSH> "], timeout=5)
        return data

    def run(self, cmd, timeout=30):
        self.ser.reset_input_buffer()
        self.ser.write(cmd.encode() + b"\n")
        self.ser.write(("echo %s$?" % MARK).encode() + b"\n")
        self.ser.flush()
        data = b""
        end = time.time() + timeout
        while time.time() < end:
            data = self._pump(data, 0.15)
            m = re.search((MARK + r"(\d+)\r?\n").encode(), data)
            if m:
                text = data[:m.start()].decode("utf-8", "replace")
                return text, int(m.group(1))
        return data.decode("utf-8", "replace"), -1

    def close(self):
        self.ser.close()

def connect():
    c = Console()
    ok, log = c.login()
    if not ok:
        print(log.decode("utf-8", "replace")[-1000:])
        raise SystemExit("login failed")
    c.setup()
    return c

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", nargs="*")
    ap.add_argument("--timeout", type=int, default=30)
    a = ap.parse_args()
    c = connect()
    for cmd in a.cmd:
        out, rc = c.run(cmd, a.timeout)
        print(f"$ {cmd}   [rc={rc}]")
        print(out)
    c.close()
