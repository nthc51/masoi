#!/usr/bin/env python3
"""Test tich hop buoc 2: log server, tai khoan, phien.

Cach chay: python3 tests/test_session.py bin/server
Moi test tu khoi dong server rieng trong thu muc tam sach; cuoi test kiem tra
server thoat bang SIGTERM voi ma 0 (valgrind dung ma nay).
"""
import os
import re
import sys
import tempfile
import time

import socket
import struct

import socket
import struct

from wwtest import SLOW, Bot, Server, expect, seed_accounts, seed_accounts

TS = r"^\[\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\] "


class Fresh:
    """Server rieng trong cwd tam; dung with de dam bao dung va kiem tra ma thoat."""

    def __init__(self, path, env=None):
        self.path, self.env = path, env

    def __enter__(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.srv = Server(self.path, self.tmp.name, self.env)
        return self.srv

    def __exit__(self, et, ev, tb):
        try:
            if et is None:
                rc = self.srv.stop()
                expect(rc == 0, "ma thoat server = %r" % rc)
        finally:
            self.srv.kill()
            self.tmp.cleanup()
        return False


def test_log_connect_disconnect(path):
    with Fresh(path) as srv:
        b = Bot(srv.port)
        b.send_raw(b"PING\n")
        expect(b.line() == "OK|PING|PONG", "khong co PONG")
        b.close()
        expect(srv.wait_log("DISCONNECT", 3 * SLOW), "thieu DISCONNECT")
        lines = srv.log_lines()
        expect(lines and "SERVER_START" in lines[0], "dong dau: %r" % lines[:1])
        con = [l for l in lines if re.match(TS + r"\[127\.0\.0\.1:\d+\] \[-\] CONNECT", l)]
        dis = [l for l in lines if re.match(TS + r"\[127\.0\.0\.1:\d+\] \[-\] DISCONNECT", l)]
        expect(len(con) == 1 and len(dis) == 1, "CONNECT/DISCONNECT: %r" % lines)
        expect(con[0].split("] [")[1] == dis[0].split("] [")[1], "ip:port khac nhau")


def test_log_dirs_created(path):
    with Fresh(path) as srv:
        expect(os.path.isdir(os.path.join(srv.cwd, "data")), "thieu data/")
        expect(os.path.isdir(os.path.join(srv.cwd, "logs")), "thieu logs/")


def test_bad_time_scale(path):
    with Fresh(path, {"WW_TIME_SCALE": "abc"}) as srv:
        b = Bot(srv.port)
        b.send_raw(b"PING\n")
        got = b.line()
        b.close()
        expect(got == "OK|PING|PONG", got)


# ---- tai khoan / phien: chay tren 1 server chung (WW_TIME_SCALE=0.05) ----
SCALE_ENV = {"WW_TIME_SCALE": "0.05"}


def cmd(bot, line, timeout=3.0):
    bot.send_raw((line + "\n").encode())
    return bot.line(timeout)


def expect_eq(got, want):
    expect(got == want, "%r != %r" % (got, want))


def expect_err(got, cmd_name, code):
    pre = "ERR|%s|%s|" % (cmd_name, code)
    expect(got is not None and got.startswith(pre), "%r khong bat dau bang %r" % (got, pre))


def wait_eof(bot, timeout):
    """Doc toi EOF; tra danh sach dong nhan duoc, None neu het gio."""
    lines = []
    while True:
        l = bot.line(timeout)
        if l is None:
            break
        lines.append(l)
    try:
        bot.sock.settimeout(0.2 * SLOW)
        rest = bot.sock.recv(1)
    except OSError:
        return None
    return lines if rest == b"" else None


def count_log(srv, pat):
    return sum(1 for l in srv.log_lines() if re.search(pat, l))


def test_auth_required(srv):
    b = Bot(srv.port)
    before = count_log(srv, r"\[-\] ACCESS_DENIED")
    for line, name in (("LOGOUT", "LOGOUT"), ("CHPASS|a|b", "CHPASS"),
                       ("PROFILE", "PROFILE"), ("ONLINE", "ONLINE")):
        expect_err(cmd(b, line), name, "AUTH_REQUIRED")
    expect_eq(cmd(b, "PING"), "OK|PING|PONG")
    b.close()
    expect(count_log(srv, r"\[-\] ACCESS_DENIED") - before == 4, "can 4 dong ACCESS_DENIED")


def test_register_login_logout(srv):
    b = Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|alice|secret1"), "OK|REGISTER|alice")
    expect_err(cmd(b, "LOGOUT"), "LOGOUT", "AUTH_REQUIRED")
    expect_eq(cmd(b, "LOGIN|alice|secret1"), "OK|LOGIN|alice")
    expect_err(cmd(b, "LOGIN|alice|secret1"), "LOGIN", "ALREADY_LOGGED_IN")
    expect_eq(cmd(b, "LOGOUT"), "OK|LOGOUT")
    expect_err(cmd(b, "LOGOUT"), "LOGOUT", "AUTH_REQUIRED")
    expect_eq(cmd(b, "PING"), "OK|PING|PONG")
    b.close()
    expect(count_log(srv, r"\[alice\] LOGIN") >= 1, "thieu [alice] LOGIN")
    expect(count_log(srv, r"\[alice\] LOGOUT") >= 1, "thieu [alice] LOGOUT")


def test_register_bad_input(srv):
    b = Bot(srv.port)
    expect_err(cmd(b, "REGISTER|ab|secret1"), "REGISTER", "BAD_USERNAME")
    expect_err(cmd(b, "REGISTER|a:b_c|secret1"), "REGISTER", "BAD_USERNAME")
    expect_err(cmd(b, "REGISTER|carol|12345"), "REGISTER", "BAD_PASSWORD")
    expect_err(cmd(b, "REGISTER|carol|pass word"), "REGISTER", "BAD_PASSWORD")
    expect_err(cmd(b, "REGISTER|carol|a|b"), "REGISTER", "BAD_FIELDS")
    expect_err(cmd(b, "REGISTER|alice|secret1"), "REGISTER", "USER_EXISTS")
    b.close()
    with open(os.path.join(srv.cwd, "data", "accounts.txt"), encoding="utf-8") as f:
        data = f.read()
    for bad in ("a:b_c", "12345", "pass word"):
        expect(bad not in data, "accounts.txt chua %r" % bad)


def test_login_failed_same_message(srv):
    b = Bot(srv.port)
    r1 = cmd(b, "LOGIN|alice|wrongpw")
    r2 = cmd(b, "LOGIN|nobody_x|wrongpw")
    b.close()
    expect_err(r1, "LOGIN", "LOGIN_FAILED")
    expect_eq(r1, r2)


def test_lockout(srv):
    b = Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|dave|secret1"), "OK|REGISTER|dave")
    for _ in range(5):
        expect_err(cmd(b, "LOGIN|dave|wrongpw"), "LOGIN", "LOGIN_FAILED")
    expect_err(cmd(b, "LOGIN|dave|secret1"), "LOGIN", "LOCKED")
    time.sleep(3.2 * SLOW)
    expect_eq(cmd(b, "LOGIN|dave|secret1"), "OK|LOGIN|dave")
    b.close()
    expect(count_log(srv, r"LOGIN_LOCKED dave") >= 1, "thieu LOGIN_LOCKED")


def test_kick_old_session(srv):
    a, b = Bot(srv.port), Bot(srv.port)
    expect_eq(cmd(a, "REGISTER|erin|secret1"), "OK|REGISTER|erin")
    expect_eq(cmd(a, "LOGIN|erin|secret1"), "OK|LOGIN|erin")
    expect_eq(cmd(b, "LOGIN|erin|secret1"), "OK|LOGIN|erin")
    got = wait_eof(a, 2)
    expect(got is not None, "phien cu khong bi dong")
    expect(len(got) == 1 and got[0].startswith("EVT|KICKED|"), "phien cu nhan %r" % got)
    expect(srv.wait_log("KICK_OLD_SESSION", 2 * SLOW), "thieu KICK_OLD_SESSION")
    expect_eq(cmd(b, "LOGOUT"), "OK|LOGOUT")
    a.close()
    b.close()


def test_login_case(srv):
    a, b = Bot(srv.port), Bot(srv.port)
    expect_eq(cmd(a, "REGISTER|Grace|secret1"), "OK|REGISTER|Grace")
    expect_err(cmd(a, "REGISTER|grace|secret1"), "REGISTER", "USER_EXISTS")
    expect_eq(cmd(a, "LOGIN|GRACE|secret1"), "OK|LOGIN|Grace")
    expect_eq(cmd(b, "LOGIN|grace|secret1"), "OK|LOGIN|Grace")
    got = wait_eof(a, 2)
    expect(got is not None and len(got) == 1 and got[0].startswith("EVT|KICKED|"),
           "Bot dau nhan %r" % got)
    a.close()
    b.close()


def test_chpass(srv):
    b = Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|heidi|secret1"), "OK|REGISTER|heidi")
    expect_eq(cmd(b, "LOGIN|heidi|secret1"), "OK|LOGIN|heidi")
    expect_err(cmd(b, "CHPASS|wrongpw|newpass1"), "CHPASS", "WRONG_PASSWORD")
    expect_err(cmd(b, "CHPASS|secret1|short"), "CHPASS", "BAD_PASSWORD")
    expect_eq(cmd(b, "CHPASS|secret1|newpass1"), "OK|CHPASS")
    expect_eq(cmd(b, "LOGOUT"), "OK|LOGOUT")
    expect_err(cmd(b, "LOGIN|heidi|secret1"), "LOGIN", "LOGIN_FAILED")
    expect_eq(cmd(b, "LOGIN|heidi|newpass1"), "OK|LOGIN|heidi")
    b.close()


def test_profile(srv):
    b = Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|judy|secret1"), "OK|REGISTER|judy")
    expect_eq(cmd(b, "LOGIN|judy|secret1"), "OK|LOGIN|judy")
    expect_eq(cmd(b, "PROFILE"), "OK|PROFILE|judy|0|0|0|0")
    expect_eq(cmd(b, "PROFILE|JUDY"), "OK|PROFILE|judy|0|0|0|0")
    expect_err(cmd(b, "PROFILE|nobody_y"), "PROFILE", "NO_SUCH_USER")
    expect_err(cmd(b, "PROFILE|a|b"), "PROFILE", "BAD_FIELDS")
    b.close()


def test_kick_while_sending(srv):
    a, b = Bot(srv.port), Bot(srv.port)
    expect_eq(cmd(a, "REGISTER|frank|secret1"), "OK|REGISTER|frank")
    expect_eq(cmd(a, "LOGIN|frank|secret1"), "OK|LOGIN|frank")
    a.send_raw(b"PROFILE\n" * 2000)          # khong doc phan hoi
    expect_eq(cmd(b, "LOGIN|frank|secret1"), "OK|LOGIN|frank")
    try:
        a.send_raw(b"PROFILE\n" * 100)       # sau khi bi kick
    except OSError:
        pass
    lines = []
    deadline = time.monotonic() + 5 * SLOW
    while time.monotonic() < deadline:        # doc toi EOF/RST
        try:
            l = a.line(2.0)
        except OSError:
            break
        if l is None:
            break
        lines.append(l)
    kicked = [i for i, l in enumerate(lines) if l.startswith("EVT|KICKED|")]
    expect(len(kicked) == 1, "KICKED x%d" % len(kicked))
    after = lines[kicked[0] + 1:]
    expect(not any(l.startswith("OK|") for l in after), "lenh chay sau khi bi kick")
    c = Bot(srv.port)
    expect_eq(cmd(c, "PING"), "OK|PING|PONG")
    expect(srv.wait_log("KICK_OLD_SESSION", 2 * SLOW), "thieu KICK_OLD_SESSION")
    a.close()
    b.close()
    c.close()


def test_profile(srv):
    b = Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|judy|secret1"), "OK|REGISTER|judy")
    expect_eq(cmd(b, "LOGIN|judy|secret1"), "OK|LOGIN|judy")
    expect_eq(cmd(b, "PROFILE"), "OK|PROFILE|judy|0|0|0|0")
    expect_eq(cmd(b, "PROFILE|JUDY"), "OK|PROFILE|judy|0|0|0|0")
    expect_err(cmd(b, "PROFILE|nobody_y"), "PROFILE", "NO_SUCH_USER")
    expect_err(cmd(b, "PROFILE|a|b"), "PROFILE", "BAD_FIELDS")
    b.close()


def test_kick_while_sending(srv):
    a, b = Bot(srv.port), Bot(srv.port)
    expect_eq(cmd(a, "REGISTER|frank|secret1"), "OK|REGISTER|frank")
    expect_eq(cmd(a, "LOGIN|frank|secret1"), "OK|LOGIN|frank")
    a.send_raw(b"PROFILE\n" * 2000)          # khong doc phan hoi
    expect_eq(cmd(b, "LOGIN|frank|secret1"), "OK|LOGIN|frank")
    try:
        a.send_raw(b"PROFILE\n" * 100)       # sau khi bi kick
    except OSError:
        pass
    lines = []
    deadline = time.monotonic() + 5 * SLOW
    while time.monotonic() < deadline:        # doc toi EOF/RST
        try:
            l = a.line(2.0)
        except OSError:
            break
        if l is None:
            break
        lines.append(l)
    kicked = [i for i, l in enumerate(lines) if l.startswith("EVT|KICKED|")]
    expect(len(kicked) == 1, "KICKED x%d" % len(kicked))
    after = lines[kicked[0] + 1:]
    expect(not any(l.startswith("OK|") for l in after), "lenh chay sau khi bi kick")
    c = Bot(srv.port)
    expect_eq(cmd(c, "PING"), "OK|PING|PONG")
    expect(srv.wait_log("KICK_OLD_SESSION", 2 * SLOW), "thieu KICK_OLD_SESSION")
    a.close()
    b.close()
    c.close()


def test_password_not_logged(srv):
    text = "\n".join(srv.log_lines())
    for pw in ("secret1", "wrongpw", "12345", "newpass1"):
        expect(pw not in text, "log chua mat khau %r" % pw)


def seeded_server(path, rows):
    """Tra (tmp, srv): server chay tren accounts.txt da gieo."""
    tmp = tempfile.TemporaryDirectory()
    seed_accounts(tmp.name, rows)
    return tmp, Server(path, tmp.name, SCALE_ENV)


def finish(tmp, srv):
    try:
        rc = srv.stop()
        expect(rc == 0, "ma thoat server = %r" % rc)
    finally:
        srv.kill()
        tmp.cleanup()


def test_leaderboard(path):
    # (ten, score, wins, losses, games): hoa score khac wins; hoa ca hai khac ten
    rows = [("zed", 5, 1, 0, 1), ("amy", 5, 1, 0, 1), ("bob", 5, 2, 0, 2),
            ("cat", 9, 3, 0, 3), ("dan", 0, 0, 0, 0), ("eve", 7, 2, 1, 3),
            ("fay", 1, 0, 0, 0), ("gus", 2, 0, 0, 0), ("hal", 3, 0, 0, 0),
            ("ian", 4, 0, 0, 0), ("jon", 6, 0, 0, 0), ("kat", 8, 0, 0, 0)]
    tmp, srv = seeded_server(path, rows)
    try:
        b = Bot(srv.port)
        expect_eq(cmd(b, "LOGIN|dan|secret1"), "OK|LOGIN|dan")
        got = cmd(b, "LEADERBOARD")
        want = ("OK|LEADERBOARD|10|cat:9:3:3,kat:8:0:0,eve:7:2:3,jon:6:0:0,"
                "bob:5:2:2,amy:5:1:1,zed:5:1:1,ian:4:0:0,hal:3:0:0,gus:2:0:0")
        expect_eq(got, want)
        b.close()
    finally:
        finish(tmp, srv)


def test_online_multiline(path):
    names = ["u_%03d_%s" % (i, "x" * 14) for i in range(110)]
    tmp, srv = seeded_server(path, [(n, 0, 0, 0, 0) for n in names])
    bots = []
    try:
        for n in names:
            b = Bot(srv.port)
            expect_eq(cmd(b, "LOGIN|%s|secret1" % n), "OK|LOGIN|%s" % n)
            bots.append(b)
        b = bots[0]
        b.send_raw(b"ONLINE\n")
        got, n = [], None
        while n is None or len(got) < n:
            l = b.line(5.0)
            expect(l is not None, "thieu dong ONLINE (da co %d)" % len(got))
            m = re.match(r"^OK\|ONLINE\|(\d+)/(\d+)\|(.*)$", l)
            expect(m is not None, "dong la: %r" % l)
            expect(len(l.encode()) <= 2048, "dong dai %d" % len(l))
            expect(int(m.group(1)) == len(got) + 1, "i sai: %r" % l[:20])
            n = int(m.group(2))
            got.append(m.group(3))
        expect(n >= 2, "n = %d" % n)
        allnames = [x for g in got for x in g.split(",")]
        expect_eq(allnames, sorted(names))
    finally:
        for b in bots:
            b.close()
        finish(tmp, srv)


def test_disconnect_clears_session(srv):
    a = Bot(srv.port)
    expect_eq(cmd(a, "REGISTER|kim|secret1"), "OK|REGISTER|kim")
    expect_eq(cmd(a, "LOGIN|kim|secret1"), "OK|LOGIN|kim")
    a.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    a.close()                                  # RST
    time.sleep(0.3 * SLOW)
    b, c = Bot(srv.port), Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|lee|secret1"), "OK|REGISTER|lee")
    expect_eq(cmd(b, "LOGIN|lee|secret1"), "OK|LOGIN|lee")
    r = cmd(b, "ONLINE")
    expect(r is not None and r.startswith("OK|ONLINE|1/1|") and "kim" not in r, r)
    expect_eq(cmd(c, "LOGIN|kim|secret1"), "OK|LOGIN|kim")
    expect(b.line(0.3) is None and c.line(0.3) is None, "co EVT|KICKED sai")
    b.close()
    c.close()


def seeded_server(path, rows):
    """Tra (tmp, srv): server chay tren accounts.txt da gieo."""
    tmp = tempfile.TemporaryDirectory()
    seed_accounts(tmp.name, rows)
    return tmp, Server(path, tmp.name, SCALE_ENV)


def finish(tmp, srv):
    try:
        rc = srv.stop()
        expect(rc == 0, "ma thoat server = %r" % rc)
    finally:
        srv.kill()
        tmp.cleanup()


def test_leaderboard(path):
    # (ten, score, wins, losses, games): hoa score khac wins; hoa ca hai khac ten
    rows = [("zed", 5, 1, 0, 1), ("amy", 5, 1, 0, 1), ("bob", 5, 2, 0, 2),
            ("cat", 9, 3, 0, 3), ("dan", 0, 0, 0, 0), ("eve", 7, 2, 1, 3),
            ("fay", 1, 0, 0, 0), ("gus", 2, 0, 0, 0), ("hal", 3, 0, 0, 0),
            ("ian", 4, 0, 0, 0), ("jon", 6, 0, 0, 0), ("kat", 8, 0, 0, 0)]
    tmp, srv = seeded_server(path, rows)
    try:
        b = Bot(srv.port)
        expect_eq(cmd(b, "LOGIN|dan|secret1"), "OK|LOGIN|dan")
        got = cmd(b, "LEADERBOARD")
        want = ("OK|LEADERBOARD|10|cat:9:3:3,kat:8:0:0,eve:7:2:3,jon:6:0:0,"
                "bob:5:2:2,amy:5:1:1,zed:5:1:1,ian:4:0:0,hal:3:0:0,gus:2:0:0")
        expect_eq(got, want)
        b.close()
    finally:
        finish(tmp, srv)


def test_online_multiline(path):
    names = ["u_%03d_%s" % (i, "x" * 14) for i in range(110)]
    tmp, srv = seeded_server(path, [(n, 0, 0, 0, 0) for n in names])
    bots = []
    try:
        for n in names:
            b = Bot(srv.port)
            expect_eq(cmd(b, "LOGIN|%s|secret1" % n), "OK|LOGIN|%s" % n)
            bots.append(b)
        b = bots[0]
        b.send_raw(b"ONLINE\n")
        got, n = [], None
        while n is None or len(got) < n:
            l = b.line(5.0)
            expect(l is not None, "thieu dong ONLINE (da co %d)" % len(got))
            m = re.match(r"^OK\|ONLINE\|(\d+)/(\d+)\|(.*)$", l)
            expect(m is not None, "dong la: %r" % l)
            expect(len(l.encode()) <= 2048, "dong dai %d" % len(l))
            expect(int(m.group(1)) == len(got) + 1, "i sai: %r" % l[:20])
            n = int(m.group(2))
            got.append(m.group(3))
        expect(n >= 2, "n = %d" % n)
        allnames = [x for g in got for x in g.split(",")]
        expect_eq(allnames, sorted(names))
    finally:
        for b in bots:
            b.close()
        finish(tmp, srv)


def test_disconnect_clears_session(srv):
    a = Bot(srv.port)
    expect_eq(cmd(a, "REGISTER|kim|secret1"), "OK|REGISTER|kim")
    expect_eq(cmd(a, "LOGIN|kim|secret1"), "OK|LOGIN|kim")
    a.sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    a.close()                                  # RST
    time.sleep(0.3 * SLOW)
    b, c = Bot(srv.port), Bot(srv.port)
    expect_eq(cmd(b, "REGISTER|lee|secret1"), "OK|REGISTER|lee")
    expect_eq(cmd(b, "LOGIN|lee|secret1"), "OK|LOGIN|lee")
    r = cmd(b, "ONLINE")
    expect(r is not None and r.startswith("OK|ONLINE|1/1|") and "kim" not in r, r)
    expect_eq(cmd(c, "LOGIN|kim|secret1"), "OK|LOGIN|kim")
    expect(b.line(0.3) is None and c.line(0.3) is None, "co EVT|KICKED sai")
    b.close()
    c.close()


SHARED_TESTS = [
    test_auth_required,
    test_register_login_logout,
    test_register_bad_input,
    test_login_failed_same_message,
    test_lockout,
    test_kick_old_session,
    test_login_case,
    test_chpass,
    test_profile,
    test_kick_while_sending,
    test_disconnect_clears_session,
    test_password_not_logged,
]


def test_restart_persists(path):
    with tempfile.TemporaryDirectory() as tmp:
        srv = Server(path, tmp)
        try:
            b = Bot(srv.port)
            expect_eq(cmd(b, "REGISTER|ivan|secret1"), "OK|REGISTER|ivan")
            expect_eq(cmd(b, "LOGIN|ivan|secret1"), "OK|LOGIN|ivan")
            expect_eq(cmd(b, "CHPASS|secret1|newpass1"), "OK|CHPASS")
            b.close()
            rc = srv.stop()
            expect(rc == 0, "ma thoat server = %r" % rc)
        finally:
            srv.kill()
        srv = Server(path, tmp)
        try:
            b = Bot(srv.port)
            expect_eq(cmd(b, "LOGIN|ivan|newpass1"), "OK|LOGIN|ivan")
            b.close()
            rc = srv.stop()
            expect(rc == 0, "ma thoat server = %r" % rc)
        finally:
            srv.kill()


TESTS = [
    test_log_connect_disconnect,
    test_log_dirs_created,
    test_bad_time_scale,
    test_restart_persists,
    test_leaderboard,
    test_online_multiline,
]


def run_shared(path):
    """Chay SHARED_TESTS tren 1 server; tra so PASS."""
    passed = 0
    with Fresh(path, SCALE_ENV) as srv:
        for t in SHARED_TESTS:
            try:
                t(srv)
                passed += 1
                print("PASS %s" % t.__name__)
            except Exception as e:  # noqa: BLE001
                print("FAIL %s: %s" % (t.__name__, e))
    return passed


def main():
    if len(sys.argv) != 2:
        print("usage: test_session.py <server>")
        return 2
    passed = 0
    for t in TESTS:
        try:
            t(sys.argv[1])
            passed += 1
            print("PASS %s" % t.__name__)
        except Exception as e:  # noqa: BLE001
            print("FAIL %s: %s" % (t.__name__, e))
    total = len(TESTS) + len(SHARED_TESTS)
    try:
        passed += run_shared(sys.argv[1])
    except Exception as e:  # noqa: BLE001
        print("FAIL shared server: %s" % e)
    print("test_session: %d/%d PASS" % (passed, total))
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())
