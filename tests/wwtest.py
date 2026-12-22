"""Dung chung cho test tich hop: Bot, Server, expect, free_port.

Bien moi truong:
  WW_SERVER_WRAPPER  lenh boc server (vd "valgrind --leak-check=full")
  WW_CLIENT_WRAPPER  lenh boc bin/client (valgrind: dung --error-exitcode khac 1)
  WW_TEST_SLOW       he so nhan moi timeout (mac dinh 1)
"""
import os
import select
import shlex
import signal
import socket
import subprocess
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
        self.files = {}      # ten -> noi dung file da nhan (EVT|FILE_BEGIN)
        self.want = None     # (ten, so byte) file dang nhan, nam ngay sau FILE_BEGIN

    def send_raw(self, data):
        self.sock.sendall(data)

    def _fill(self, deadline):
        """Doc them vao buf; False neu het gio / EOF."""
        left = deadline - time.monotonic()
        if left <= 0:
            return False
        self.sock.settimeout(left)
        try:
            chunk = self.sock.recv(65536)
        except socket.timeout:
            return False
        self.buf += chunk
        return bool(chunk)

    def line(self, timeout=2.0):
        """Tra 1 dong (khong co '\\n'), hoac None neu het gio / EOF.
        Sau EVT|FILE_BEGIN|ten|n: lan goi ke tiep doc dung n byte vao files[ten]
        roi moi tra dong tiep theo (het gio giua chung thi lan sau doc tiep)."""
        deadline = time.monotonic() + timeout * SLOW
        if self.want:
            name, n = self.want
            while len(self.buf) < n:
                if not self._fill(deadline):
                    return None
            self.files[name], self.buf = self.buf[:n], self.buf[n:]
            self.want = None
        while b"\n" not in self.buf:
            if not self._fill(deadline):
                return None
        raw, self.buf = self.buf.split(b"\n", 1)
        text = raw.decode("utf-8", "replace")
        if text.startswith("EVT|FILE_BEGIN|"):
            p = text.split("|")
            self.want = (p[2], int(p[3]))
        return text

    def close(self):
        self.sock.close()


class Server:
    def __init__(self, path, cwd, env=None):
        self.cwd = cwd
        self.port = free_port()
        penv = dict(os.environ)
        if env:
            penv.update(env)
        wrapper = shlex.split(os.environ.get("WW_SERVER_WRAPPER", ""))
        cmd = wrapper + [os.path.abspath(path), str(self.port)]
        self.proc = subprocess.Popen(cmd, cwd=cwd, env=penv, stdout=subprocess.PIPE)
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

    def log_lines(self):
        """Cac dong cua <cwd>/logs/server.log (rong neu chua co)."""
        try:
            with open(os.path.join(self.cwd, "logs", "server.log"),
                      encoding="utf-8", errors="replace") as f:
                return [l for l in f.read().split("\n") if l]
        except OSError:
            return []

    def wait_log(self, substr, timeout):
        deadline = time.monotonic() + timeout
        while True:
            if any(substr in l for l in self.log_lines()):
                return True
            if time.monotonic() >= deadline:
                return False
            time.sleep(0.05)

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


def seed_accounts(cwd, rows, env=None):
    """Tao <cwd>/data/accounts.txt gom cac tai khoan (mat khau 'secret1').
    rows: [(name, score, wins, losses, games)]. Chi bam 1 lan: chay server tam,
    REGISTER 1 tai khoan de lay hash that, roi dung cho moi dong."""
    srv = Server(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                              "..", "bin", "server"), cwd, env)
    try:
        b = Bot(srv.port)
        b.send_raw(b"REGISTER|seed_tmp|secret1\n")
        if b.line(5.0) != "OK|REGISTER|seed_tmp":
            raise RuntimeError("seed REGISTER that bai")
        b.close()
        if srv.stop() != 0:
            raise RuntimeError("seed server thoat loi")
    finally:
        srv.kill()
    path = os.path.join(cwd, "data", "accounts.txt")
    with open(path, encoding="utf-8") as f:
        h = f.readline().split(":")[1]
    with open(path, "w", encoding="utf-8") as f:
        for name, score, wins, losses, games in rows:
            f.write("%s:%s:%d:%d:%d:%d:0\n" % (name, h, score, wins, losses, games))


def expect(cond, msg):
    if not cond:
        raise AssertionError(msg)


def run_tests(tests, server_path, env=None):
    """Chay cac test tren 1 server dung chung; tra so test PASS."""
    passed = 0
    with tempfile.TemporaryDirectory() as tmp:
        srv = Server(server_path, tmp, env)
        try:
            for t in tests:
                try:
                    t(srv)
                    passed += 1
                    print("PASS %s" % t.__name__)
                except Exception as e:  # noqa: BLE001
                    print("FAIL %s: %s" % (t.__name__, e))
        finally:
            srv.kill()
    return passed
