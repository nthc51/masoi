#!/usr/bin/env python3
"""Test tich hop buoc 3 (Task 3): lenh phong co ban, roi phong khi mat phien, tiep quan.

Cach chay: python3 tests/test_room.py bin/server
Moi test co server rieng (id phong bat dau tu 1); tai khoan ann..eve seed 1 lan.
"""
import os
import re
import shutil
import sys
import tempfile
import time

from wwtest import SLOW, Bot, Server, expect, seed_accounts

ENV = {"WW_TIME_SCALE": "0.05"}
USERS = ("ann", "bob", "cid", "dan", "eve") + tuple("p%02d" % i for i in range(1, 13))
ROLES = "WOLFSEER,SEER,GUARD,WITCH,HUNTER,ELDER,IDIOT"


class Fresh:
    def __init__(self, path, seed):
        self.path, self.seed = path, seed

    def __enter__(self):
        self.tmp = tempfile.TemporaryDirectory()
        os.makedirs(os.path.join(self.tmp.name, "data"))
        shutil.copy(self.seed, os.path.join(self.tmp.name, "data", "accounts.txt"))
        self.srv = Server(self.path, self.tmp.name, ENV)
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


def cmd(bot, line, timeout=3.0):
    bot.send_raw((line + "\n").encode("utf-8"))
    return bot.line(timeout)


def login(srv, name):
    b = Bot(srv.port)
    got = cmd(b, "LOGIN|%s|secret1" % name)
    expect(got == "OK|LOGIN|%s" % name, got)
    return b


def drain(bot):
    out = []
    while True:
        l = bot.line(0.2)
        if l is None:
            return out
        out.append(l)


def eq(got, want):
    expect(got == want, "%r != %r" % (got, want))


def err(got, name, code):
    pre = "ERR|%s|%s|" % (name, code)
    expect(got is not None and got.startswith(pre), "%r khong bat dau bang %r" % (got, pre))


def list_rooms(bot):
    bot.send_raw(b"ROOM_LIST\n")
    first = bot.line()
    expect(first is not None and first.startswith("OK|ROOM_LIST|"), first)
    m = re.match(r"OK\|ROOM_LIST\|(\d+)/(\d+)", first)
    expect(m, first)
    n = int(m.group(2))
    rows = [first]
    for _ in range(max(0, n - 1)):
        rows.append(bot.line())
    return rows


def count_log(srv, pat):
    return sum(1 for l in srv.log_lines() if re.search(pat, l))


def expect_lines(bot, wanted, timeout=3.0):
    """Doc cho toi khi thay du cac dong trong wanted (khong phu thuoc thu tu OK/EVT).
    Dong ERR khong nam trong wanted -> loi."""
    pending = list(wanted)
    deadline = time.monotonic() + timeout * SLOW
    while pending:
        l = bot.line(max(0.05, (deadline - time.monotonic()) / SLOW))
        expect(l is not None, "thieu dong: %r" % pending)
        if l in pending:
            pending.remove(l)
        else:
            expect(not l.startswith("ERR|"), "ERR bat ngo: %r" % l)


def join(owner, bot, name, rid=1):
    """bot xin vao phong rid, owner duyet; don het dong con lai."""
    bot.send_raw(("JOIN_REQ|%d\n" % rid).encode())
    expect_lines(bot, ["OK|JOIN_REQ|%d" % rid])
    expect_lines(owner, ["EVT|JOIN_REQ|%s" % name])
    owner.send_raw(("JOIN_ACCEPT|%s\n" % name).encode())
    expect_lines(owner, ["OK|JOIN_ACCEPT|%s" % name, "EVT|ROOM_JOIN|%s" % name])
    drain(bot)


def room_of(srv, name, label="P"):
    b = login(srv, name)
    eq(cmd(b, "ROOM_CREATE|" + label), "OK|ROOM_CREATE|1|" + label)
    return b


def t_create_list_info(srv):
    a, b = login(srv, "ann"), login(srv, "bob")
    eq(cmd(a, "ROOM_LIST"), "OK|ROOM_LIST|0/0")
    eq(cmd(a, "ROOM_CREATE|  Phòng của Ân  "), "OK|ROOM_CREATE|1|Phòng của Ân")
    eq(list_rooms(b), ["OK|ROOM_LIST|1/1|1|Phòng của Ân|ann|1/12|WAITING"])
    eq(cmd(a, "ROOM_INFO"), "OK|ROOM_INFO|1|Phòng của Ân|ann|WAITING|1/12|ann|" + ROLES)
    err(cmd(b, "ROOM_INFO"), "ROOM_INFO", "NOT_IN_ROOM")
    err(cmd(b, "ROOM_CREATE|a|b"), "ROOM_CREATE", "BAD_ROOM_NAME")
    err(cmd(b, "ROOM_CREATE|a\x01b"), "ROOM_CREATE", "BAD_ROOM_NAME")
    err(cmd(b, "ROOM_CREATE|   "), "ROOM_CREATE", "BAD_ROOM_NAME")
    err(cmd(a, "ROOM_CREATE|Hai"), "ROOM_CREATE", "ALREADY_IN_ROOM")
    err(cmd(b, "ROOM_LIST|x"), "ROOM_LIST", "BAD_FIELDS")   # lenh khong tail: du truong -> BAD_FIELDS
    a.close()
    b.close()


def t_two_rooms_list(srv):
    a, b, c = login(srv, "ann"), login(srv, "bob"), login(srv, "cid")
    cmd(a, "ROOM_CREATE|Alpha")
    cmd(b, "ROOM_CREATE|Beta")
    eq(list_rooms(c), ["OK|ROOM_LIST|1/2|1|Alpha|ann|1/12|WAITING",
                       "OK|ROOM_LIST|2/2|2|Beta|bob|1/12|WAITING"])
    eq(cmd(c, "PING"), "OK|PING|PONG")   # khong con dong thua
    for x in (a, b, c):
        x.close()


def t_leave_and_delete(srv):
    a, b = login(srv, "ann"), login(srv, "bob")
    eq(cmd(a, "ROOM_CREATE|P1"), "OK|ROOM_CREATE|1|P1")
    eq(cmd(a, "ROOM_LEAVE"), "OK|ROOM_LEAVE")
    eq(cmd(b, "ROOM_LIST"), "OK|ROOM_LIST|0/0")
    eq(cmd(a, "ROOM_CREATE|P2"), "OK|ROOM_CREATE|2|P2")
    a.close()
    b.close()


def t_roleset(srv):
    a = login(srv, "ann")
    cmd(a, "ROOM_CREATE|P")
    a.send_raw(b"ROLESET|witch|off\n")
    got = sorted([a.line(), a.line()])
    eq(got, ["EVT|ROLESET|WITCH|OFF", "OK|ROLESET|WITCH|OFF"])
    err(cmd(a, "ROLESET|wolf|on"), "ROLESET", "BAD_ROLE")
    err(cmd(a, "ROLESET|witch|maybe"), "ROLESET", "BAD_VALUE")
    info = cmd(a, "ROOM_INFO")
    expect(info.endswith("|" + ROLES.replace("WITCH,", "")), info)
    a.close()


def t_roleset_owner_first(srv):
    a, b, e = room_of(srv, "ann"), login(srv, "bob"), login(srv, "eve")
    join(a, b, "bob")
    err(cmd(b, "ROLESET|seer|maybe"), "ROLESET", "NOT_OWNER")
    n = count_log(srv, r"\[bob\] ACCESS_DENIED")
    expect(n == 1, "ACCESS_DENIED cua bob = %d" % n)
    err(cmd(e, "ROLESET|seer|maybe"), "ROLESET", "NOT_IN_ROOM")
    err(cmd(a, "ROLESET|seer|maybe"), "ROLESET", "BAD_VALUE")
    for x in (a, b, e):
        x.close()


def t_not_in_room(srv):
    b = login(srv, "bob")
    err(cmd(b, "ROLESET|seer|off"), "ROLESET", "NOT_IN_ROOM")
    err(cmd(b, "ROOM_LEAVE"), "ROOM_LEAVE", "NOT_IN_ROOM")
    b.close()


def t_not_in_room_logged(srv):
    z = login(srv, "cid")
    base = count_log(srv, r"\[cid\] ACCESS_DENIED")
    for c, name in (("KICK|x", "KICK"), ("JOIN_ACCEPT|x", "JOIN_ACCEPT"),
                    ("INVITE|x", "INVITE"), ("ROLESET|seer|off", "ROLESET")):
        err(cmd(z, c), name, "NOT_IN_ROOM")
    n = count_log(srv, r"\[cid\] ACCESS_DENIED")
    expect(n == base + 4, "ACCESS_DENIED cua cid = %d (base %d)" % (n, base))
    err(cmd(z, "ROOM_LEAVE"), "ROOM_LEAVE", "NOT_IN_ROOM")
    err(cmd(z, "ROOM_INFO"), "ROOM_INFO", "NOT_IN_ROOM")
    n2 = count_log(srv, r"\[cid\] ACCESS_DENIED")
    expect(n2 == n, "ROOM_LEAVE/INFO bi log: %d" % n2)
    z.close()


def t_disconnect_leaves_room(srv):
    a, b = login(srv, "ann"), login(srv, "bob")
    cmd(a, "ROOM_CREATE|P")
    a.close()
    expect(srv.wait_log("ROOM_DELETE", 3 * SLOW), "thieu ROOM_DELETE")
    eq(cmd(b, "ROOM_LIST"), "OK|ROOM_LIST|0/0")
    b.close()


def t_cleanup_log_has_peer(srv):
    a = login(srv, "ann")
    cmd(a, "ROOM_CREATE|P")
    a.close()
    expect(srv.wait_log("ROOM_DELETE", 3 * SLOW), "thieu ROOM_DELETE")
    for act in ("ROOM_LEAVE", "ROOM_DELETE"):
        expect(count_log(srv, r"\[127\.0\.0\.1:\d+\] \[ann\] " + act) == 1, "log thieu peer: " + act)


def t_logout_leaves_room(srv):
    a, b = login(srv, "ann"), login(srv, "bob")
    cmd(a, "ROOM_CREATE|P")
    eq(cmd(a, "LOGOUT"), "OK|LOGOUT")
    eq(cmd(b, "ROOM_LIST"), "OK|ROOM_LIST|0/0")
    a.close()
    b.close()


def t_takeover_keeps_room(srv):
    a, b = login(srv, "ann"), Bot(srv.port)
    cmd(a, "ROOM_CREATE|P")
    b.send_raw(b"LOGIN|ann|secret1\n")
    eq(b.line(), "OK|LOGIN|ann")
    eq(b.line(), "EVT|ROOM_INFO|1|P|ann|WAITING|1/12|ann|" + ROLES)
    kicked = drain(a)
    expect(any(l.startswith("EVT|KICKED|") for l in kicked), "A khong nhan KICKED: %r" % kicked)
    c = login(srv, "bob")
    eq(list_rooms(c), ["OK|ROOM_LIST|1/1|1|P|ann|1/12|WAITING"])
    expect(count_log(srv, "ROOM_DELETE") == 0, "khong duoc xoa phong khi tiep quan")
    expect(count_log(srv, r"\[ann\] DISCONNECT") >= 1, "DISCONNECT phai ghi ten ann")
    a.close()
    b.close()
    c.close()


def t_room_log(srv):
    a = login(srv, "ann")
    cmd(a, "ROOM_CREATE|P")
    a.send_raw(b"ROLESET|seer|off\n")
    drain(a)
    cmd(a, "ROOM_LEAVE")
    for act in ("ROOM_CREATE", "ROLESET", "ROOM_LEAVE"):
        expect(count_log(srv, r"\[127\.0\.0\.1:\d+\] \[ann\] " + act) == 1, "log " + act)
    a.close()


def t_join_accept(srv):
    a, b = room_of(srv, "ann"), login(srv, "bob")
    b.send_raw(b"JOIN_REQ|1\n")
    expect_lines(b, ["OK|JOIN_REQ|1"])
    expect_lines(a, ["EVT|JOIN_REQ|bob"])
    a.send_raw(b"JOIN_ACCEPT|BOB\n")
    expect_lines(a, ["OK|JOIN_ACCEPT|bob", "EVT|ROOM_JOIN|bob"])
    expect_lines(b, ["EVT|ROOM_INFO|1|P|ann|WAITING|2/12|ann,bob|" + ROLES])
    a.close()
    b.close()


def t_join_bad_id(srv):
    b = login(srv, "bob")
    for bad in ("abc", "0", "99", "-1", "+1", "1 ", "99999999999999999999"):
        err(cmd(b, "JOIN_REQ|" + bad), "JOIN_REQ", "NO_SUCH_ROOM")
    err(cmd(b, "INVITE_ACCEPT|abc"), "INVITE_ACCEPT", "NO_INVITE")
    err(cmd(b, "INVITE_REJECT|1"), "INVITE_REJECT", "NO_INVITE")
    err(cmd(b, "JOIN_CANCEL"), "JOIN_CANCEL", "NO_REQUEST")
    b.close()


def t_join_reject_cancel(srv):
    a, b = room_of(srv, "ann"), login(srv, "bob")
    b.send_raw(b"JOIN_REQ|1\n")
    expect_lines(b, ["OK|JOIN_REQ|1"])
    expect_lines(a, ["EVT|JOIN_REQ|bob"])
    err(cmd(b, "JOIN_REQ|1"), "JOIN_REQ", "REQUEST_PENDING")
    a.send_raw(b"JOIN_REJECT|Bob\n")
    expect_lines(a, ["OK|JOIN_REJECT|bob"])
    expect_lines(b, ["EVT|JOIN_RESULT|1|REJECTED"])
    b.send_raw(b"JOIN_REQ|1\n")
    expect_lines(b, ["OK|JOIN_REQ|1"])
    expect_lines(a, ["EVT|JOIN_REQ|bob"])
    b.send_raw(b"JOIN_CANCEL\n")
    expect_lines(b, ["OK|JOIN_CANCEL"])
    expect_lines(a, ["EVT|JOIN_REQ_END|bob|CANCELLED"])
    a.close()
    b.close()


def t_access_denied(srv):
    a, b, c = room_of(srv, "ann"), login(srv, "bob"), login(srv, "cid")
    join(a, b, "bob")
    err(cmd(b, "ROLESET|seer|off"), "ROLESET", "NOT_OWNER")
    err(cmd(b, "KICK|ann"), "KICK", "NOT_OWNER")
    err(cmd(b, "INVITE|cid"), "INVITE", "NOT_OWNER")
    err(cmd(b, "JOIN_ACCEPT|dan"), "JOIN_ACCEPT", "NOT_OWNER")
    n = count_log(srv, r"\[bob\] ACCESS_DENIED")
    expect(n == 4, "ACCESS_DENIED cua bob = %d" % n)
    for x in (a, b, c):
        x.close()


def t_invite(srv):
    a, b, c = room_of(srv, "ann"), login(srv, "bob"), login(srv, "cid")
    a.send_raw(b"INVITE|BOB\n")
    expect_lines(a, ["OK|INVITE|bob"])
    expect_lines(b, ["EVT|INVITED|1|P|ann"])
    b.send_raw(b"INVITE_ACCEPT|1\n")
    expect_lines(b, ["OK|INVITE_ACCEPT|1", "EVT|ROOM_INFO|1|P|ann|WAITING|2/12|ann,bob|" + ROLES])
    expect_lines(a, ["EVT|INVITE_RESULT|bob|ACCEPTED", "EVT|ROOM_JOIN|bob"])
    err(cmd(a, "INVITE|zzz_nobody"), "INVITE", "USER_OFFLINE")
    err(cmd(a, "INVITE|bob"), "INVITE", "TARGET_IN_ROOM")
    err(cmd(a, "INVITE|ANN"), "INVITE", "BAD_TARGET")
    a.send_raw(b"INVITE|cid\n")
    expect_lines(a, ["OK|INVITE|cid"])
    expect_lines(c, ["EVT|INVITED|1|P|ann"])
    c.send_raw(b"INVITE_REJECT|1\n")
    expect_lines(c, ["OK|INVITE_REJECT|1"])
    expect_lines(a, ["EVT|INVITE_RESULT|cid|REJECTED"])
    for x in (a, b, c):
        x.close()


def t_invite_cancels_request(srv):
    a, c, b = room_of(srv, "ann"), login(srv, "cid"), login(srv, "bob")
    eq(cmd(c, "ROOM_CREATE|Q"), "OK|ROOM_CREATE|2|Q")
    b.send_raw(b"JOIN_REQ|1\n")
    expect_lines(b, ["OK|JOIN_REQ|1"])
    expect_lines(a, ["EVT|JOIN_REQ|bob"])
    c.send_raw(b"INVITE|bob\n")
    expect_lines(c, ["OK|INVITE|bob"])
    expect_lines(b, ["EVT|INVITED|2|Q|cid"])
    b.send_raw(b"INVITE_ACCEPT|2\n")
    expect_lines(b, ["OK|INVITE_ACCEPT|2", "EVT|ROOM_INFO|2|Q|cid|WAITING|2/12|cid,bob|" + ROLES])
    expect_lines(a, ["EVT|JOIN_REQ_END|bob|CANCELLED"])
    err(cmd(a, "JOIN_ACCEPT|bob"), "JOIN_ACCEPT", "NO_REQUEST")
    expect_lines(c, ["EVT|INVITE_RESULT|bob|ACCEPTED", "EVT|ROOM_JOIN|bob"])
    eq(cmd(a, "ROOM_INFO"), "OK|ROOM_INFO|1|P|ann|WAITING|1/12|ann|" + ROLES)
    eq(list_rooms(a), ["OK|ROOM_LIST|1/2|1|P|ann|1/12|WAITING",
                       "OK|ROOM_LIST|2/2|2|Q|cid|2/12|WAITING"])
    for x in (a, b, c):
        x.close()


def t_invite_owner_first(srv):
    a, b, e = room_of(srv, "ann"), login(srv, "bob"), login(srv, "eve")
    join(a, b, "bob")
    err(cmd(b, "INVITE|zzz_offline"), "INVITE", "NOT_OWNER")
    n = count_log(srv, r"\[bob\] ACCESS_DENIED")
    expect(n == 1, "ACCESS_DENIED cua bob = %d" % n)
    err(cmd(e, "INVITE|zzz_offline"), "INVITE", "NOT_IN_ROOM")
    err(cmd(a, "INVITE|zzz_offline"), "INVITE", "USER_OFFLINE")
    for x in (a, b, e):
        x.close()


def t_kick(srv):
    a, b = room_of(srv, "ann"), login(srv, "bob")
    join(a, b, "bob")
    a.send_raw(b"KICK|BOB\n")
    expect_lines(a, ["OK|KICK|bob"])
    expect_lines(b, ["EVT|KICKED_FROM_ROOM|1"])
    err(cmd(b, "ROOM_INFO"), "ROOM_INFO", "NOT_IN_ROOM")
    err(cmd(a, "KICK|bob"), "KICK", "NOT_IN_THIS_ROOM")
    a.close()
    b.close()


def t_owner_disconnect(srv):
    a, b, c, d = room_of(srv, "ann"), login(srv, "bob"), login(srv, "cid"), login(srv, "dan")
    join(a, b, "bob")
    join(a, c, "cid")
    drain(b)
    d.send_raw(b"JOIN_REQ|1\n")
    expect_lines(d, ["OK|JOIN_REQ|1"])
    expect_lines(a, ["EVT|JOIN_REQ|dan"])
    a.close()
    expect_lines(b, ["EVT|ROOM_LEAVE|ann|DISCONNECTED", "EVT|ROOM_OWNER|bob", "EVT|JOIN_REQ|dan"])
    expect_lines(c, ["EVT|ROOM_LEAVE|ann|DISCONNECTED", "EVT|ROOM_OWNER|bob"])
    for x in (b, c, d):
        x.close()


def cpu_ticks(pid):
    with open("/proc/%d/stat" % pid) as f:
        rest = f.read().rsplit(")", 1)[1].split()
    return int(rest[11]) + int(rest[12])   # utime + stime


def t_expire(srv):
    a, b = room_of(srv, "ann"), login(srv, "bob")
    b.send_raw(b"JOIN_REQ|1\n")
    expect_lines(b, ["OK|JOIN_REQ|1"])
    t0 = time.monotonic()
    cpu0 = cpu_ticks(srv.proc.pid)
    expect_lines(b, ["EVT|JOIN_RESULT|1|EXPIRED"], 6.0)
    dt = time.monotonic() - t0
    expect(dt >= 2.5, "het han qua som: %.2fs" % dt)
    expect_lines(a, ["EVT|JOIN_REQ|bob", "EVT|JOIN_REQ_END|bob|EXPIRED"])
    expect(srv.wait_log("JOIN_EXPIRE", 2 * SLOW), "thieu JOIN_EXPIRE")
    if not os.environ.get("WW_SERVER_WRAPPER"):
        used = cpu_ticks(srv.proc.pid) - cpu0
        expect(used < 50, "server ban: %d tick CPU" % used)
    a.close()
    b.close()


def t_full_room(srv):
    a = room_of(srv, "ann")
    bots = []
    for i in range(1, 12):
        n = "p%02d" % i
        bots.append(login(srv, n))
        join(a, bots[-1], n)
        drain(a)
    last = login(srv, "p12")
    err(cmd(last, "JOIN_REQ|1"), "JOIN_REQ", "ROOM_FULL")
    for x in bots + [a, last]:
        x.close()


TESTS = [t_create_list_info, t_two_rooms_list, t_cleanup_log_has_peer, t_leave_and_delete, t_roleset, t_roleset_owner_first, t_not_in_room, t_not_in_room_logged,
         t_disconnect_leaves_room, t_logout_leaves_room, t_takeover_keeps_room, t_room_log,
         t_join_accept, t_join_bad_id, t_join_reject_cancel, t_access_denied, t_invite,
         t_invite_cancels_request, t_invite_owner_first, t_kick, t_owner_disconnect, t_expire, t_full_room]
NAMES = {t: "test_" + t.__name__[2:] for t in TESTS}


def main():
    if len(sys.argv) != 2:
        print("usage: test_room.py <server>")
        return 2
    path = sys.argv[1]
    passed = 0
    with tempfile.TemporaryDirectory() as seeddir:
        seed_accounts(seeddir, [(u, 0, 0, 0, 0) for u in USERS], ENV)
        seed = os.path.join(seeddir, "data", "accounts.txt")
        for t in TESTS:
            try:
                with Fresh(path, seed) as srv:
                    t(srv)
                passed += 1
                print("PASS %s" % NAMES[t])
            except Exception as e:  # noqa: BLE001
                print("FAIL %s: %s" % (NAMES[t], e))
    print("test_room: %d/%d PASS" % (passed, len(TESTS)))
    return 0 if passed == len(TESTS) else 1


if __name__ == "__main__":
    sys.exit(main())
