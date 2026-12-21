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
import struct
import subprocess
import sys
import tempfile
import threading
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
        self.out = b""   # stdout server da doc (doc bang os.read, khong chan)
        try:
            self._wait_listening()
        except BaseException:
            self.kill()
            raise

    def wait_stdout(self, text, timeout):
        """Cho toi khi stdout server co dong bat dau bang 'text' (bytes).
        Doc bang select + os.read nen khong bao gio chan qua 'timeout' s."""
        deadline = time.monotonic() + timeout
        fd = self.proc.stdout.fileno()
        while True:
            if any(l.startswith(text) for l in self.out.split(b"\n")):
                return True
            left = deadline - time.monotonic()
            if left <= 0:
                return False
            r, _, _ = select.select([fd], [], [], left)
            if not r:
                return False
            chunk = os.read(fd, 65536)
            if not chunk:
                return False
            self.out += chunk

    def _wait_listening(self):
        if not self.wait_stdout(b"listening", 5 * SLOW):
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


def wait_eof(sock, timeout):
    """Doc xa den EOF hoac reset. True neu thay dong trong 'timeout' s."""
    deadline = time.monotonic() + timeout
    while True:
        left = deadline - time.monotonic()
        if left <= 0:
            return False
        sock.settimeout(left)
        try:
            if not sock.recv(65536):
                return True
        except socket.timeout:
            return False
        except OSError:   # ConnectionReset...
            return True


def test_half_close(srv):
    b = Bot(srv.port)
    b.send_raw(b"PING\n")
    b.sock.shutdown(socket.SHUT_WR)
    got = b.line()
    eof = wait_eof(b.sock, 2 * SLOW)
    b.close()
    expect(got == "OK|PING|PONG", got)
    expect(eof, "khong thay EOF sau khi nua dong")


SLOW_PINGS = 1000000


def _flood(sock, stop):
    """Gui PING x SLOW_PINGS; dung khi server ngat (BrokenPipe/Reset) hoac stop."""
    per = 10000
    chunk = b"PING\n" * per
    sent = 0
    try:
        while sent < SLOW_PINGS and not stop.is_set():
            sock.sendall(chunk)
            sent += per
    except OSError:
        pass


def test_slow_reader(srv):
    slow = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    slow.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
    slow.settimeout(5 * SLOW)
    slow.connect(("127.0.0.1", srv.port))
    fast = Bot(srv.port)
    stop = threading.Event()
    th = threading.Thread(target=_flood, args=(slow, stop), daemon=True)
    th.start()
    try:
        worst = 0.0
        for i in range(40):
            t0 = time.monotonic()
            fast.send_raw(b"PING\n")
            got = fast.line(0.5)
            worst = max(worst, time.monotonic() - t0)
            expect(got == "OK|PING|PONG", "fast lan %d: %r" % (i, got))
            time.sleep(0.05)
        expect(worst < 0.5 * SLOW, "fast cham: %.3f s" % worst)
        th.join(10 * SLOW)
        expect(not th.is_alive(), "server khong ngat client khong doc")
        expect(wait_eof(slow, 5 * SLOW), "socket slow khong bi server dong")
        expect(srv.wait_stdout(b"drop slow client", 2 * SLOW),
               "server khong in 'drop slow client'")
    finally:
        stop.set()
        try:
            slow.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        slow.close()
        th.join(5 * SLOW)
        fast.close()


def test_abrupt_close_server_survives(srv):
    b = Bot(srv.port)
    try:
        b.send_raw(b"PING\n" * 5000)   # tra loi 65 KB < OUTQ_LIMIT: khong bi drop
    except OSError:
        pass
    b.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    b.close()   # RST
    time.sleep(0.3 * SLOW)
    c = Bot(srv.port)
    c.send_raw(b"PING\n")
    got = c.line()
    c.close()
    expect(got == "OK|PING|PONG", got)
    expect(srv.proc.poll() is None, "server da chet")


def test_server_full(srv):
    time.sleep(0.2 * SLOW)   # cho server don ket noi cua cac test truoc
    bots = []
    try:
        for i in range(200):
            b = Bot(srv.port)
            bots.append(b)
            b.send_raw(b"PING\n")
            got = b.line()
            expect(got == "OK|PING|PONG", "bot %d: %r" % (i, got))
        extra = Bot(srv.port)
        bots.append(extra)
        got = extra.line()
        expect(got is not None and got.startswith("ERR|-|SERVER_FULL|"), got)
        expect(wait_eof(extra.sock, 2 * SLOW), "ket noi thu 201 khong bi dong")
        bots[0].close()
        time.sleep(0.2 * SLOW)
        again = Bot(srv.port)
        bots.append(again)
        again.send_raw(b"PING\n")
        got = again.line()
        expect(got == "OK|PING|PONG", "sau khi giai phong slot: %r" % got)
    finally:
        for b in bots:
            b.close()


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
    test_half_close,
    test_slow_reader,
    test_abrupt_close_server_survives,
    test_server_full,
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
