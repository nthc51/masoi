#!/usr/bin/env python3
"""Test tich hop buoc 1: truyen dong qua server that.

Cach chay: python3 tests/test_net.py bin/server
Bien moi truong:
  WW_SERVER_WRAPPER  lenh boc server (vd "valgrind --leak-check=full")
  WW_TEST_SLOW       he so nhan moi timeout (mac dinh 1)
"""
import os
import select
import shlex
import signal
import socket
import subprocess
import sys
import tempfile
import time

SLOW = float(os.environ.get("WW_TEST_SLOW", "1"))


def free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


class Bot:
    def __init__(self, port):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=5 * SLOW)
        self.buf = b""

    def send_raw(self, data):
        self.sock.sendall(data)

    def line(self, timeout=2.0):
        """Tra 1 dong (khong co '\\n'), hoac None neu het gio / EOF."""
        deadline = time.monotonic() + timeout * SLOW
        while b"\n" not in self.buf:
            left = deadline - time.monotonic()
            if left <= 0:
                return None
            self.sock.settimeout(left)
            try:
                chunk = self.sock.recv(65536)
            except socket.timeout:
                return None
            if not chunk:
                return None
            self.buf += chunk
        raw, self.buf = self.buf.split(b"\n", 1)
        return raw.decode("utf-8", "replace")

    def close(self):
        self.sock.close()


class Server:
    def __init__(self, path, cwd):
        self.port = free_port()
        wrapper = shlex.split(os.environ.get("WW_SERVER_WRAPPER", ""))
        cmd = wrapper + [os.path.abspath(path), str(self.port)]
        self.proc = subprocess.Popen(cmd, cwd=cwd, stdout=subprocess.PIPE)
        try:
            self._wait_listening()
        except BaseException:
            self.kill()
            raise

    def _wait_listening(self):
        deadline = time.monotonic() + 5 * SLOW
        while time.monotonic() < deadline:
            left = deadline - time.monotonic()
            r, _, _ = select.select([self.proc.stdout], [], [], max(left, 0))
            if not r:
                break
            out = self.proc.stdout.readline()
            if not out:
                break
            if out.startswith(b"listening"):
                return
        raise RuntimeError("server khong in 'listening'")

    def stop(self):
        """SIGTERM, cho thoat; tra ma thoat (None neu phai kill)."""
        if self.proc.poll() is None:
            self.proc.send_signal(signal.SIGTERM)
        try:
            return self.proc.wait(timeout=5 * SLOW)
        except subprocess.TimeoutExpired:
            return None

    def kill(self):
        if self.proc.poll() is None:
            self.proc.kill()
            self.proc.wait()
        if self.proc.stdout:
            self.proc.stdout.close()


def expect(cond, msg):
    if not cond:
        raise AssertionError(msg)


# ---- tests ----
def test_ping(srv):
    b = Bot(srv.port)
    b.send_raw(b"PING\n")
    got = b.line()
    b.close()
    expect(got == "OK|PING|PONG", got)


def test_two_in_one_packet(srv):
    b = Bot(srv.port)
    b.send_raw(b"PING\nPING\n")
    got = [b.line(), b.line()]
    b.close()
    expect(got == ["OK|PING|PONG"] * 2, got)


def test_split_three_packets(srv):
    b = Bot(srv.port)
    b.send_raw(b"PI")
    time.sleep(0.1 * SLOW)
    b.send_raw(b"N")
    time.sleep(0.1 * SLOW)
    early = b.line(0.2)
    b.send_raw(b"G\n")
    got = b.line()
    extra = b.line(0.2)
    b.close()
    expect(early is None, "co phan hoi truoc goi cuoi: %r" % early)
    expect(got == "OK|PING|PONG", got)
    expect(extra is None, "thua dong: %r" % extra)


def test_long_line(srv):
    b = Bot(srv.port)
    b.send_raw(b"a" * 5000 + b"\n" + b"PING\n")
    first = b.line()
    second = b.line()
    b.close()
    expect(first is not None and first.startswith("ERR|-|LINE_TOO_LONG|"), first)
    expect(second == "OK|PING|PONG", second)


def test_unknown_cmd(srv):
    b = Bot(srv.port)
    b.send_raw(b"FOO\n")
    got = b.line()
    b.close()
    expect(got is not None and got.startswith("ERR|-|UNKNOWN_CMD|"), got)


def test_bad_fields(srv):
    b = Bot(srv.port)
    b.send_raw(b"PING|x\n")
    got = b.line()
    b.close()
    expect(got is not None and got.startswith("ERR|PING|BAD_FIELDS|"), got)


def test_crlf(srv):
    b = Bot(srv.port)
    b.send_raw(b"PING\r\n")
    got = b.line()
    b.close()
    expect(got == "OK|PING|PONG", got)


def test_server_exit_code(srv):
    rc = srv.stop()
    expect(rc == 0, "ma thoat server = %r" % rc)


TESTS = [
    test_ping,
    test_two_in_one_packet,
    test_split_three_packets,
    test_long_line,
    test_unknown_cmd,
    test_bad_fields,
    test_crlf,
    test_server_exit_code,   # phai o cuoi: dung server
]


def main():
    if len(sys.argv) != 2:
        print("usage: test_net.py <server>")
        return 2
    passed = 0
    with tempfile.TemporaryDirectory() as tmp:
        srv = Server(sys.argv[1], tmp)
        try:
            for t in TESTS:
                try:
                    t(srv)
                    passed += 1
                    print("PASS %s" % t.__name__)
                except Exception as e:  # noqa: BLE001
                    print("FAIL %s: %s" % (t.__name__, e))
        finally:
            srv.kill()
    print("test_net: %d/%d PASS" % (passed, len(TESTS)))
    return 0 if passed == len(TESTS) else 1


if __name__ == "__main__":
    sys.exit(main())
