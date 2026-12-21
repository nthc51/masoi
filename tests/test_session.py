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

from wwtest import SLOW, Bot, Server, expect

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


def test_password_not_logged(srv):
    text = "\n".join(srv.log_lines())
    for pw in ("secret1", "wrongpw", "12345", "newpass1"):
        expect(pw not in text, "log chua mat khau %r" % pw)


SHARED_TESTS = [
    test_auth_required,
    test_register_login_logout,
    test_register_bad_input,
    test_login_failed_same_message,
    test_lockout,
    test_kick_old_session,
    test_login_case,
    test_chpass,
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
