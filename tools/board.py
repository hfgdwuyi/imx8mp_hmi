#!/usr/bin/env python3
"""Reliable board access over serial: chunked script upload + execution."""
import sys, time, re, base64, argparse, hashlib
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from console import Console, connect, MARK

class Board(Console):
    def clear_state(self):
        for _ in range(3):
            self.ser.write(b"\x03")  # Ctrl-C
            self.ser.flush()
            time.sleep(0.15)
        self.ser.write(b"\n")
        self.ser.flush()
        self.read_until([rb"DSH> "], timeout=4)

    def put(self, local_path, remote_path):
        data = open(local_path, "rb").read()
        b64 = base64.b64encode(data).decode()
        tmp = remote_path + ".b64"
        self.run("rm -f %s" % tmp)
        self.run("stty -echo")
        self.ser.write(("cat > %s <<'DSHEOF'\n" % tmp).encode())
        self.ser.flush()
        time.sleep(0.15)
        chunk = 96
        for i in range(0, len(b64), chunk):
            self.ser.write(b64[i:i+chunk].encode() + b"\n")
            self.ser.flush()
            time.sleep(0.02)
        self.ser.write(b"DSHEOF\n")
        self.ser.flush()
        time.sleep(0.3)
        self.run("stty echo")
        out, rc = self.run("base64 -d %s > %s && chmod +x %s && wc -c %s" % (tmp, remote_path, remote_path, remote_path), timeout=20)
        return out, rc


    def get(self, remote, local, timeout=180):
        """从板端下载文件（base64 分块），并校验 sha256。"""
        out, _ = self.run("sha256sum %s" % remote, timeout=15)
        found = re.search(r"\b([0-9a-f]{64})\b", out)
        expected = found.group(1) if found else None
        begin = "__DSH_B64_BEGIN__"
        end = "__DSH_B64_END__"
        self.run("stty -echo")
        self.ser.write(("echo %s\nbase64 %s\necho %s\n" % (begin, remote, end)).encode())
        self.ser.flush()
        data = b""
        match = None
        deadline = time.time() + timeout
        while time.time() < deadline:
            data = self._pump(data, 0.2)
            match = re.search(begin.encode() + b"(.*?)" + end.encode(), data, re.S)
            if match:
                break
        self.ser.write(b"stty echo\n")
        self.ser.flush()
        time.sleep(0.2)
        self.read_until([rb"DSH> "], timeout=3)
        if not match:
            raise RuntimeError("下载超时或标记缺失: %s" % remote)
        chunk = match.group(1).replace(b"DSH> ", b"").replace(b"\r", b"")
        b64 = re.sub(rb"[^A-Za-z0-9+/=]", b"", chunk)
        payload = base64.b64decode(b64)
        actual = hashlib.sha256(payload).hexdigest()
        if expected and actual != expected:
            raise RuntimeError("下载校验失败: %s != %s" % (actual, expected))
        with open(local, "wb") as fh:
            fh.write(payload)
        return len(payload)

    def run_script(self, script_text, timeout=120, name="dsh_task"):
        import tempfile, os
        p = "/tmp/%s.sh" % name
        tmp = tempfile.NamedTemporaryFile("w", suffix=".sh", delete=False)
        tmp.write(script_text)
        tmp.close()
        try:
            out, rc = self.put(tmp.name, p)
            if rc != 0:
                return "UPLOAD FAILED: " + out, rc
            out, rc = self.run("sh " + p, timeout=timeout)
            return out, rc
        finally:
            os.unlink(tmp.name)

if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("script", nargs="?", help="local script to run")
    ap.add_argument("--timeout", type=int, default=120)
    a = ap.parse_args()
    c = Board()
    ok, log = Board.login(c)
    if not ok:
        print("login failed:", log[-500:]); sys.exit(1)
    c.setup(); c.clear_state()
    if a.script:
        out, rc = c.run_script(open(a.script).read(), a.timeout)
        print(out); print("[rc=%s]" % rc)
    c.close()
