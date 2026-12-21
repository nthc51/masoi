#!/usr/bin/env python3
"""Test tich hop buoc 1: truyen dong qua server that.

Cach chay: python3 tests/test_net.py bin/server
Bien moi truong:
  WW_SERVER_WRAPPER  lenh boc server (vd "valgrind --leak-check=full")
  WW_CLIENT_WRAPPER  lenh boc bin/client (valgrind: dung --error-exitcode khac 1)
  WW_TEST_SLOW       he so nhan moi timeout (mac dinh 1)
"""
import os
import re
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


def test_client_smoke(srv):
    r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                       input=b"/ping\nhello\n/quit\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=3 * SLOW)
    out = re.sub(r"\x1b\[[0-9;]*m", "", r.stdout.decode("utf-8", "replace"))
    expect(r.returncode == 0, "client exit %r, out=%r" % (r.returncode, out))
    lines = out.splitlines()
    expect(any("OK|PING|PONG" in l for l in lines), "thieu PONG: %r" % out)
    expect(any("ERR|-|UNKNOWN_CMD" in l for l in lines),
           "thieu UNKNOWN_CMD: %r" % out)


def client_cmd():
    path = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "client")
    return shlex.split(os.environ.get("WW_CLIENT_WRAPPER", "")) + [path]


def strip_ansi(b):
    return re.sub(r"\x1b\[[0-9;]*m", "", b.decode("utf-8", "replace"))


def test_client_stdin_pipe_no_busy_loop(srv):
    """stdin la pipe de mo 1 s roi dong (EOF, khong /quit): client khong ton CPU
    khi cho, va thoat 0 ngay sau EOF."""
    import resource
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(srv.port)],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    p.stdin.write(b"/ping\n")
    p.stdin.flush()
    time.sleep(1.0)
    t0 = time.monotonic()
    try:
        raw, _ = p.communicate(timeout=3 * SLOW)   # dong stdin -> EOF
    except subprocess.TimeoutExpired:
        p.kill()
        p.communicate()
        raise AssertionError("client khong thoat sau EOF stdin")
    out = strip_ansi(raw)
    rc = p.returncode
    waited = time.monotonic() - t0
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    cpu = (after.ru_utime - before.ru_utime) + (after.ru_stime - before.ru_stime)
    expect(rc == 0, "exit %r, out=%r" % (rc, out))
    expect("OK|PING|PONG" in out, "thieu PONG: %r" % out)
    if not os.environ.get("WW_CLIENT_WRAPPER"):   # valgrind tu ton CPU
        expect(cpu < 0.3, "client ton %.2f s CPU (busy-loop?)" % cpu)
    expect(waited < 1.5 * SLOW, "thoat cham %.2f s sau EOF" % waited)


class FakeServer:
    """Server gia 1 ket noi: tra loi PING, roi dong sau close_after s
    (None = dong ngay khi accept)."""
    def __init__(self, close_after):
        self.ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.ls.bind(("127.0.0.1", 0))
        self.ls.listen(1)
        self.port = self.ls.getsockname()[1]
        self.close_after = close_after
        self.t = threading.Thread(target=self._run, daemon=True)
        self.t.start()

    def _run(self):
        c, _ = self.ls.accept()
        try:
            if self.close_after is None:
                return
            c.settimeout(3 * SLOW)
            buf = b""
            while b"PING\n" not in buf:
                chunk = c.recv(4096)
                if not chunk:
                    return
                buf += chunk
            c.sendall(b"OK|PING|PONG\n")
            time.sleep(self.close_after)
        finally:
            c.close()
            self.ls.close()


def _client_with_fake(fake, stdin_bytes):
    return subprocess.run(client_cmd() + ["127.0.0.1", str(fake.port)],
                          input=stdin_bytes, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, timeout=3 * SLOW)


def test_client_server_closes_after_quit(srv):
    """Server dong trong 500 ms sau /quit -> client van thoat 0."""
    fake = FakeServer(close_after=0.1)
    r = _client_with_fake(fake, b"/ping\n/quit\n")
    out = strip_ansi(r.stdout)
    expect(r.returncode == 0, "exit %r, out=%r" % (r.returncode, out))
    expect("OK|PING|PONG" in out, "thieu PONG: %r" % out)
    expect("Mat ket noi" not in out, "khong duoc bao mat ket noi: %r" % out)


def test_client_server_closes_after_eof(srv):
    """Server dong trong 500 ms sau stdin EOF -> client van thoat 0."""
    fake = FakeServer(close_after=0.1)
    r = _client_with_fake(fake, b"/ping\n")
    out = strip_ansi(r.stdout)
    expect(r.returncode == 0, "exit %r, out=%r" % (r.returncode, out))
    expect("OK|PING|PONG" in out, "thieu PONG: %r" % out)


def test_client_stdin_last_line_no_newline(srv):
    """Dong cuoi stdin khong co '\\n' van duoc gui truoc khi thoat."""
    r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                       input=b"/ping", stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=3 * SLOW)
    out = strip_ansi(r.stdout)
    expect(r.returncode == 0, "exit %r, out=%r" % (r.returncode, out))
    expect("OK|PING|PONG" in out, "dong cuoi bi mat: %r" % out)


def test_client_stdin_closed(srv):
    """Chay voi fd 0 da dong: khong quay vong, khong doc socket qua 'stdin',
    thoat 0 nhu gap EOF."""
    try:
        r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                           preexec_fn=lambda: os.close(0),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           timeout=3 * SLOW)
    except subprocess.TimeoutExpired:
        raise AssertionError("client treo khi stdin da dong")
    out = strip_ansi(r.stdout)
    expect(r.returncode == 0, "exit %r, out=%r" % (r.returncode, out))


def test_client_lost_connection(srv):
    """Server dong khi client chua /quit -> 'Mat ket noi toi server', exit 1."""
    fake = FakeServer(close_after=None)
    p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(fake.port)],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    try:
        rc = p.wait(timeout=3 * SLOW)   # stdin van mo: chi server dong
    except subprocess.TimeoutExpired:
        p.kill()
        p.communicate()
        raise AssertionError("client khong thoat khi server dong")
    raw, _ = p.communicate()
    out = strip_ansi(raw)
    expect(rc == 1, "exit %r, out=%r" % (rc, out))
    expect("Mat ket noi toi server" in out, "thieu thong bao: %r" % out)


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
    test_client_smoke,
    test_client_stdin_pipe_no_busy_loop,
    test_client_server_closes_after_quit,
    test_client_server_closes_after_eof,
    test_client_stdin_last_line_no_newline,
    test_client_stdin_closed,
    test_client_lost_connection,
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
