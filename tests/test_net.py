#!/usr/bin/env python3
"""Test tich hop buoc 1: truyen dong qua server that.

Cach chay: python3 tests/test_net.py bin/server
(Bot/Server/expect nam trong tests/wwtest.py.)
"""
import os
import re
import select
import shlex
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

from wwtest import SLOW, Bot, expect, run_tests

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
        expect(srv.wait_log("DROP_SLOW", 2 * SLOW),
               "server khong ghi log DROP_SLOW")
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
                       input=b"/ping\nhello\n/exit\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=3 * SLOW)
    out = re.sub(r"\x1b\[[0-9;]*m", "", r.stdout.decode("utf-8", "replace"))
    expect(r.returncode == 0, "client exit %r, out=%r" % (r.returncode, out))
    lines = out.splitlines()
    expect(any("OK|PING|PONG" in l for l in lines), "thieu PONG: %r" % out)
    # "hello" la CHAT; chua dang nhap -> ERR|CHAT|AUTH_REQUIRED (khong phai UNKNOWN_CMD)
    expect(any("ERR|CHAT|AUTH_REQUIRED|" in l for l in lines),
           "thieu ERR|CHAT|AUTH_REQUIRED: %r" % out)


def client_cmd():
    path = os.path.join(os.path.dirname(os.path.abspath(sys.argv[1])), "client")
    return shlex.split(os.environ.get("WW_CLIENT_WRAPPER", "")) + [path]


def strip_ansi(b):
    return re.sub(r"\x1b\[[0-9;]*m", "", b.decode("utf-8", "replace"))


def test_client_account_smoke(srv):
    r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                       input=b"/register zed_c secret1\n/login zed_c secret1\n"
                             b"/profile\n/online\n/exit\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=5 * SLOW)
    out = strip_ansi(r.stdout)
    lines = out.splitlines()
    expect(r.returncode == 0, "client exit %r, out=%r" % (r.returncode, out))
    for want in ("OK|REGISTER|zed_c", "OK|LOGIN|zed_c", "OK|PROFILE|zed_c|0|0|0|0"):
        expect(any(want in l for l in lines), "thieu %s: %r" % (want, out))
    expect(any("Online (1): zed_c" in l for l in lines), "thieu Online: %r" % out)
    expect(not any(l.startswith("OK|ONLINE|") for l in lines),
           "in tho OK|ONLINE: %r" % out)


def test_client_room_smoke(srv):
    r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                       input=b"/register rm_c secret1\n/login rm_c secret1\n"
                             b"/create Phong thu\n/rooms\n/role witch off\n"
                             b"/info\n/leave\n/exit\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=5 * SLOW)
    out = strip_ansi(r.stdout)
    lines = out.splitlines()
    expect(r.returncode == 0, "client exit %r, out=%r" % (r.returncode, out))
    for want in ("OK|ROOM_CREATE|", "OK|ROOM_LIST|1/1|", "OK|ROLESET|WITCH|OFF",
                 "OK|ROOM_INFO|", "OK|ROOM_LEAVE"):
        expect(any(want in l for l in lines), "thieu %s: %r" % (want, out))


def test_client_history_smoke(srv):
    """Buoc 8: /history cua tai khoan moi in thanh chu, khong in dong tho."""
    r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                       input=b"/register hs_c secret1\n/login hs_c secret1\n"
                             b"/history\n/exit\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=5 * SLOW)
    out = strip_ansi(r.stdout)
    expect(r.returncode == 0, "client exit %r, out=%r" % (r.returncode, out))
    expect("Chua co van nao" in out.splitlines(), "thieu Chua co van nao: %r" % out)
    expect("OK|HISTORY|" not in out, "in tho OK|HISTORY: %r" % out)


def test_client_game_cmds_smoke(srv):
    """/quit ngoai van -> server tra ERR, client van chay; /exit -> thoat 0."""
    r = subprocess.run(client_cmd() + ["127.0.0.1", str(srv.port)],
                       input=b"/register gm_c secret1\n/login gm_c secret1\n"
                             b"/quit\n/ping\n/exit\n",
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       timeout=5 * SLOW)
    out = strip_ansi(r.stdout)
    lines = out.splitlines()
    expect(r.returncode == 0, "client exit %r, out=%r" % (r.returncode, out))
    expect(any(l.startswith("ERR|") for l in lines), "thieu ERR cho /quit: %r" % out)
    expect("OK|PING|PONG" in out, "/quit khong duoc thoat client: %r" % out)


def test_client_stdin_pipe_no_busy_loop(srv):
    """stdin la pipe de mo 1 s roi dong (EOF, khong /exit): client khong ton CPU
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
    """Server dong trong 500 ms sau /exit -> client van thoat 0."""
    fake = FakeServer(close_after=0.1)
    r = _client_with_fake(fake, b"/ping\n/exit\n")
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
    """Server dong khi client chua /exit -> 'Mat ket noi toi server', exit 1."""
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


def read_until(p, buf, pat, timeout):
    """Doc stdout client (khong chan qua timeout) den khi khop regex pat."""
    deadline = time.monotonic() + timeout * SLOW
    while True:
        m = re.search(pat, strip_ansi(bytes(buf)))
        if m:
            return m
        left = deadline - time.monotonic()
        expect(left > 0, "het gio cho %r: %r" % (pat, strip_ansi(bytes(buf))))
        if select.select([p.stdout], [], [], left)[0]:
            chunk = os.read(p.stdout.fileno(), 65536)
            expect(chunk, "client dong stdout, cho %r: %r" % (pat, bytes(buf)))
            buf += chunk


def bot_wait(bot, prefix):
    for _ in range(100):
        line = bot.line(5.0)
        expect(line is not None, "bot het gio cho %r" % prefix)
        if line.startswith(prefix):
            return line
    raise AssertionError("bot khong thay %r" % prefix)


def test_client_game_view(srv):
    """4 bot + client that: sau START, /status co pha + vai; dong nhac 5 s tu in
    ra (poll timeout cua client) khi khong co du lieu nao toi."""
    names = ["gv_a", "gv_b", "gv_c", "gv_d"]
    bots = []
    p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(srv.port)],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    buf = bytearray()

    def type_in(text):
        p.stdin.write(text.encode() + b"\n")
        p.stdin.flush()

    try:
        for name in names:
            b = Bot(srv.port)
            bots.append(b)
            b.send_raw(("REGISTER|%s|secret1\nLOGIN|%s|secret1\n" % (name, name)).encode())
            bot_wait(b, "OK|LOGIN|")
        owner = bots[0]
        owner.send_raw(b"ROOM_CREATE|gv\n")
        rid = bot_wait(owner, "OK|ROOM_CREATE|").split("|")[2]
        for name, b in zip(names[1:] + ["gv_cli"], bots[1:] + [None]):
            if b is None:
                type_in("/register gv_cli secret1\n/login gv_cli secret1\n/join %s" % rid)
            else:
                b.send_raw(("JOIN_REQ|%s\n" % rid).encode())
            bot_wait(owner, "EVT|JOIN_REQ|%s" % name)
            owner.send_raw(("JOIN_ACCEPT|%s\n" % name).encode())
            bot_wait(owner, "OK|JOIN_ACCEPT|")
        owner.send_raw(b"START\n")
        role = read_until(p, buf, r"EVT\|ROLE\|([A-Z]+)\|", 5).group(1)
        read_until(p, buf, r"EVT\|PHASE\|ROLE_REVEAL\|", 5)
        type_in("/status")
        read_until(p, buf, r"Pha ROLE_REVEAL .*Vai: %s\b.*Song: .*gv_cli" % role, 5)
        read_until(p, buf, r"Con 5 giay", 9)
        type_in("/exit")
        expect(p.wait(timeout=5 * SLOW) == 0, "client exit %r" % p.returncode)
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        p.stdin.close()
        p.stdout.close()
        for b in bots:
            b.close()


FILE_BODY = (b"NOIDUNGBIMAT\x00 1\r\nEVT|FILE_END|x\n\n"
             b"EVT|FILE_END|game_7.log\n" + b"NOIDUNGBIMAT dong\n" * 600)
FILE_HEAD = b"EVT|FILE_BEGIN|game_7.log|%d\n" % len(FILE_BODY)


class FileServer:
    """Server gia: doi PING, gui data thanh nhieu goi nho, roi dong sau hold s
    hoac khi client dong."""
    def __init__(self, data, hold):
        self.ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.ls.bind(("127.0.0.1", 0))
        self.ls.listen(1)
        self.port = self.ls.getsockname()[1]
        self.data = data
        self.hold = hold
        self.t = threading.Thread(target=self._run, daemon=True)
        self.t.start()

    def _run(self):
        c, _ = self.ls.accept()
        try:
            c.settimeout(10 * SLOW)
            buf = b""
            while b"PING\n" not in buf:
                chunk = c.recv(4096)
                if not chunk:
                    return
                buf += chunk
            step = 7
            for i in range(0, len(self.data), step):
                c.sendall(self.data[i:i + step])
                if i < 200 or i % 700 == 0:
                    time.sleep(0.002)
            c.settimeout(self.hold)
            while c.recv(4096):
                pass
        except OSError:
            pass
        finally:
            c.close()
            self.ls.close()


def run_file_client(data, hold, want):
    """Chay client trong thu muc tam voi server gia. want: regex cho truoc khi
    go /exit (None = cho client tu thoat). Tra (rc, stdout, {ten: noi dung})."""
    fake = FileServer(data, hold)
    with tempfile.TemporaryDirectory() as cwd:
        p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(fake.port)], cwd=cwd,
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT)
        buf = bytearray()
        try:
            p.stdin.write(b"/ping\n")
            p.stdin.flush()
            if want:
                read_until(p, buf, want, 10)
                p.stdin.write(b"/exit\n")
                p.stdin.flush()
            rc = p.wait(timeout=10 * SLOW)
            buf += p.stdout.read()
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
            p.stdin.close()
            p.stdout.close()
        files = {}
        dl = os.path.join(cwd, "downloads")
        if os.path.isdir(dl):
            for name in os.listdir(dl):
                with open(os.path.join(dl, name), "rb") as f:
                    files[name] = f.read()
    return rc, strip_ansi(bytes(buf)), files


def test_client_recv_file(srv):
    data = FILE_HEAD + FILE_BODY + b"EVT|FILE_END|game_7.log\nEVT|SAU_FILE|ok\n"
    rc, out, files = run_file_client(data, 10 * SLOW, r"EVT\|SAU_FILE\|ok")
    expect(rc == 0, "exit %r, out=%r" % (rc, out[-500:]))
    expect(files == {"game_7.log": FILE_BODY}, "file sai: %r" % sorted(files))
    want = "Da luu log van vao downloads/game_7.log (%d byte)" % len(FILE_BODY)
    expect(want in out, "thieu dong Da luu: %r" % out[-500:])
    expect("NOIDUNGBIMAT" not in out, "noi dung file lot ra stdout")
    expect("FILE_BEGIN" not in out and "FILE_END" not in out,
           "in tho dong FILE: %r" % out[-500:])


def test_client_recv_file_lost(srv):
    """Mat ket noi giua file, hoac du byte nhung FILE_END cut: khong .part,
    khong bao thanh cong, khong in byte cua file."""
    for data in (FILE_HEAD + FILE_BODY[:300],
                 FILE_HEAD + FILE_BODY + b"EVT|FILE_END|game_7"):
        rc, out, files = run_file_client(data, 0.2, None)
        expect(rc == 1, "exit %r, out=%r" % (rc, out[-500:]))
        expect(files == {}, "con sot file: %r" % sorted(files))
        expect("Da luu" not in out and "NOIDUNGBIMAT" not in out
               and "FILE_END" not in out, out[-500:])
        expect("chua nhan du file" in out, "thieu bao loi: %r" % out[-500:])


def test_client_recv_bad_size(srv):
    """So byte sai: khong biet ranh gioi dong -> client tu ngat."""
    data = b"EVT|FILE_BEGIN|g.log|12x\nNOIDUNGBIMAT\n"
    rc, out, files = run_file_client(data, 10 * SLOW, None)
    expect(rc == 1, "exit %r, out=%r" % (rc, out))
    expect(files == {}, "con sot file: %r" % sorted(files))
    expect("FILE_BEGIN sai" in out and "NOIDUNGBIMAT" not in out, out)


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
    test_client_account_smoke,
    test_client_room_smoke,
    test_client_game_cmds_smoke,
    test_client_history_smoke,
    test_client_game_view,
    test_client_recv_file,
    test_client_recv_file_lost,
    test_client_recv_bad_size,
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
    passed = run_tests(TESTS, sys.argv[1])
    print("test_net: %d/%d PASS" % (passed, len(TESTS)))
    return 0 if passed == len(TESTS) else 1


if __name__ == "__main__":
    sys.exit(main())
