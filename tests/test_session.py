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


TESTS = [
    test_log_connect_disconnect,
    test_log_dirs_created,
    test_bad_time_scale,
]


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
    print("test_session: %d/%d PASS" % (passed, len(TESTS)))
    return 0 if passed == len(TESTS) else 1


if __name__ == "__main__":
    sys.exit(main())
