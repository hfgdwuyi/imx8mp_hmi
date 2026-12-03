#!/usr/bin/env python3
"""Qt HMI 控制客户端：/run/mr-hmi-qt.sock 行协议。"""
import socket
import sys

SOCK = "/run/mr-hmi-qt.sock"

def main():
    if len(sys.argv) < 2:
        print("usage: qt_ctl.py <status|screen NAME|select_patient N|start_exam|select N|install|rollback|shot PATH|quit>")
        return 1
    cmd = " ".join(sys.argv[1:])
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    s.settimeout(5)
    s.connect(SOCK)
    s.sendall((cmd + "\n").encode())
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(4096)
        if not chunk:
            break
        data += chunk
    s.close()
    print(data.decode("utf-8", "replace").strip())
    return 0

if __name__ == "__main__":
    sys.exit(main())
