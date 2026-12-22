#!/usr/bin/env python3
"""Test tich hop buoc 5 (Task 3): START, pha theo gio, roi van bang moi duong, tiep quan.

Cach chay: python3 tests/test_game_flow.py bin/server
Moi test co server rieng (id phong/van bat dau tu 1); 12 tai khoan seed 1 lan.
"""
import math
import os
import re
import shutil
import sys
import tempfile
import time

from wwtest import SLOW, Bot, Server, expect, seed_accounts

SCALE = 0.05
ENV = {"WW_TIME_SCALE": str(SCALE)}
USERS = ("ann", "bob", "cid", "dan", "eve", "fay", "gus", "hal", "ivy", "jon", "kim", "lee")
T = {"ROLE_REVEAL": 10, "NIGHT": 60, "WITCH": 20, "DAY_ANNOUNCE": 5, "DISCUSS": 120,
     "NOMINATE": 30, "DEFENSE": 30, "FINAL_VOTE": 20, "HUNTER": 20}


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


# ---- doc dong: moi dong da doc luu vao bot.hist ----
def rd(bot, timeout):
    l = bot.line(timeout)
    if l is not None:
        bot.hist.append(l)
    return l


def until(bot, pred, timeout=3.0, what=None):
    """Doc toi dong dau tien thoa pred; tra dong do. Het gio -> loi."""
    deadline = time.monotonic() + timeout * SLOW
    while True:
        left = (deadline - time.monotonic()) / SLOW
        expect(left > 0, "het gio cho %s" % (what or pred))
        l = rd(bot, left)
        expect(l is not None, "het gio cho %s" % (what or pred))
        if pred(l):
            return l


def until_eq(bot, want, timeout=3.0):
    return until(bot, lambda l: l == want, timeout, repr(want))


def until_pre(bot, pre, timeout=3.0):
    return until(bot, lambda l: l.startswith(pre), timeout, repr(pre))


def expect_lines(bot, wanted, timeout=3.0):
    """Cho du cac dong trong wanted, khong phu thuoc thu tu. ERR la -> loi."""
    pending = list(wanted)
    deadline = time.monotonic() + timeout * SLOW
    while pending:
        l = rd(bot, max(0.05, (deadline - time.monotonic()) / SLOW))
        expect(l is not None, "thieu dong: %r" % pending)
        if l in pending:
            pending.remove(l)
        else:
            expect(not l.startswith("ERR|"), "ERR bat ngo: %r" % l)


def drain(bot, secs=0.3):
    out = []
    while True:
        l = rd(bot, secs)
        if l is None:
            return out
        out.append(l)


def send(bot, line):
    bot.send_raw((line + "\n").encode("utf-8"))


def cmd(bot, line, timeout=3.0):
    send(bot, line)
    return rd(bot, timeout)


def login(srv, name):
    b = Bot(srv.port)
    b.hist = []
    got = cmd(b, "LOGIN|%s|secret1" % name)
    expect(got == "OK|LOGIN|%s" % name, got)
    return b


def eq(got, want):
    expect(got == want, "%r != %r" % (got, want))


def err(got, name, code):
    pre = "ERR|%s|%s|" % (name, code)
    expect(got is not None and got.startswith(pre), "%r khong bat dau bang %r" % (got, pre))


def count_log(srv, pat):
    return sum(1 for l in srv.log_lines() if re.search(pat, l))


def room_with(srv, names):
    """names[0] tao phong 1, moi tung nguoi con lai vao. Tra dict ten -> Bot."""
    bots = {n: login(srv, n) for n in names}
    a = bots[names[0]]
    eq(cmd(a, "ROOM_CREATE|G"), "OK|ROOM_CREATE|1|G")
    for n in names[1:]:
        send(a, "INVITE|" + n)
        expect_lines(a, ["OK|INVITE|" + n])
        expect_lines(bots[n], ["EVT|INVITED|1|G|" + names[0]])
        send(bots[n], "INVITE_ACCEPT|1")
        expect_lines(bots[n], ["OK|INVITE_ACCEPT|1"])
        expect_lines(a, ["EVT|ROOM_JOIN|" + n])
    for b in bots.values():
        drain(b, 0.1)
    return bots


def start_game(srv, bots, owner="ann"):
    """START; tra map ten -> (vai, dong doi). Moi bot doc toi het EVT|ROLE."""
    send(bots[owner], "START")
    roles = {}
    for n, b in bots.items():
        until_pre(b, "EVT|GAME_START|")
        r = until_pre(b, "EVT|ROLE|").split("|")
        roles[n] = (r[2], r[3])
    if "OK|START" not in bots[owner].hist:
        until_eq(bots[owner], "OK|START")
    return roles


def make_game(srv, names):
    bots = room_with(srv, names)
    return bots, start_game(srv, bots, names[0])


def close_all(bots):
    for b in bots.values():
        b.close()


def phase_of(l):
    p = l.split("|")
    return p[2], int(p[3]), int(p[4])


def acc_rows(srv):
    rows = {}
    with open(os.path.join(srv.cwd, "data", "accounts.txt"), encoding="utf-8") as f:
        for line in f:
            p = line.strip().split(":")
            if len(p) >= 7:
                rows[p[0]] = tuple(int(x) for x in p[2:6])   # score, wins, losses, games
    return rows


FIVE = ["ann", "bob", "cid", "dan", "eve"]


# ---- test ----
def t_start_errors(srv):
    bots = room_with(srv, ["ann", "bob", "cid", "dan"])
    e = login(srv, "eve")
    err(cmd(bots["bob"], "START"), "START", "NOT_OWNER")
    expect(count_log(srv, r"\[bob\] ACCESS_DENIED") == 1, "thieu ACCESS_DENIED cua bob")
    err(cmd(bots["ann"], "START"), "START", "NOT_ENOUGH_PLAYERS")
    err(cmd(e, "START"), "START", "NOT_IN_ROOM")
    send(bots["ann"], "INVITE|eve")
    expect_lines(e, ["EVT|INVITED|1|G|ann"])
    send(e, "INVITE_ACCEPT|1")
    expect_lines(e, ["OK|INVITE_ACCEPT|1"])
    bots["eve"] = e
    drain(bots["ann"], 0.1)
    start_game(srv, bots)
    err(cmd(bots["ann"], "START"), "START", "ROOM_PLAYING")
    close_all(bots)


def t_start_events(srv):
    bots, roles = make_game(srv, FIVE)
    for n, b in bots.items():
        gs = [l for l in b.hist if l.startswith("EVT|GAME_START|")]
        eq(gs, ["EVT|GAME_START|1|5|ann,bob,cid,dan,eve"])
        expect(len([l for l in b.hist if l.startswith("EVT|ROLE|")]) == 1, "nhieu EVT|ROLE")
    wolves = [n for n, (r, _) in roles.items() if r == "WOLF"]
    expect(len(wolves) == 1, "so Soi = %r" % roles)
    for n, (r, mates) in roles.items():
        if r != "WOLF":
            eq(mates, "-")
    rr = math.ceil(T["ROLE_REVEAL"] * SCALE)
    for b in bots.values():   # chu phong co the da doc PHASE dau khi cho OK|START
        ph = [l for l in b.hist if l.startswith("EVT|PHASE|")]
        while len(ph) < 2:
            ph.append(until_pre(b, "EVT|PHASE|", 3.0))
        eq(ph[0], "EVT|PHASE|ROLE_REVEAL|0|%d" % rr)
        expect(ph[1].startswith("EVT|PHASE|NIGHT|1|"), ph[1])
    send(bots["bob"], "ROOM_INFO")
    info = until_pre(bots["bob"], "OK|ROOM_INFO|")
    expect("|PLAYING|5/12|" in info, info)
    f = login(srv, "fay")
    err(cmd(f, "JOIN_REQ|1"), "JOIN_REQ", "ROOM_PLAYING")
    expect(count_log(srv, r"\[ann\] GAME_START") == 1, "thieu log GAME_START")
    f.close()
    close_all(bots)


def t_start_cancels_invite(srv):
    bots = room_with(srv, FIVE)
    f = login(srv, "fay")
    send(bots["ann"], "INVITE|fay")
    expect_lines(f, ["EVT|INVITED|1|G|ann"])
    start_game(srv, bots)
    expect_lines(f, ["EVT|INVITE_END|1|CANCELLED"])
    f.close()
    close_all(bots)


def t_phases_on_timer(srv):
    bots, roles = make_game(srv, FIVE)
    b = bots["bob"]
    seq = []
    while True:
        l = until_pre(b, "EVT|PHASE|", 10.0)
        seq.append((phase_of(l), time.monotonic()))
        if len(seq) > 1 and seq[-1][0][0] == "NIGHT" and seq[-1][0][1] == 2:
            break
        expect(len(seq) < 10, "qua nhieu pha: %r" % [s[0] for s in seq])
    names = [s[0][0] for s in seq]
    days = [s[0][1] for s in seq]
    eq(names, ["ROLE_REVEAL", "NIGHT", "DAY_ANNOUNCE", "DISCUSS", "NOMINATE", "NIGHT"])
    eq(days, [0, 1, 1, 1, 1, 2])
    for i in range(len(seq) - 1):
        ph, _, secs = seq[i][0]
        eq(secs, math.ceil(T[ph] * SCALE))
        gap = seq[i + 1][1] - seq[i][1]
        want = T[ph] * SCALE
        expect(abs(gap - want) <= 0.5 * SLOW, "pha %s keo dai %.2fs (can %.2fs)" % (ph, gap, want))
    close_all(bots)


def game_end_checks(srv, bots, roles, quitter, winner):
    """Nguoi con lai nhan DEATH, PHASE ENDED, GAME_END, 5 GAME_RESULT, ROOM_INFO WAITING 4 nguoi."""
    for n, b in bots.items():
        if n == quitter:
            continue
        until_eq(b, "EVT|DEATH|%s|%s|QUIT" % (quitter, roles[quitter][0]))
        until_pre(b, "EVT|PHASE|ENDED|")
        until_eq(b, "EVT|GAME_END|" + winner)
        res = [until_pre(b, "EVT|GAME_RESULT|") for _ in range(5)]
        got = {l.split("|")[2]: l for l in res}
        eq(sorted(got), sorted(bots))
        q = got[quitter].split("|")
        eq(q[3:5], [roles[quitter][0], "LOSE"])
        expect(q[5] in ("-1", "0"), got[quitter])
        info = until_pre(b, "EVT|ROOM_INFO|")
        expect("|WAITING|4/12|" in info, info)


def t_quit_wolf(srv):
    bots, roles = make_game(srv, FIVE)
    wolf = [n for n, (r, _) in roles.items() if r == "WOLF"][0]
    before = acc_rows(srv)
    w = bots[wolf]
    send(w, "QUIT_GAME")
    until_eq(w, "OK|QUIT_GAME")
    game_end_checks(srv, bots, roles, wolf, "VILLAGE")
    later = drain(w, 0.3)
    expect(not any(l.startswith(("EVT|PHASE|", "EVT|GAME_END", "EVT|DEATH")) for l in later),
           "nguoi roi van van nhan tin van: %r" % later)
    eq(cmd(w, "PROFILE"), "OK|PROFILE|%s|0|0|1|1" % wolf)
    eq(cmd(w, "ROOM_CREATE|Moi"), "OK|ROOM_CREATE|2|Moi")
    after = acc_rows(srv)
    for n in FIVE:
        eq(after[n][3], before[n][3] + 1)
    for n in FIVE:
        if n != wolf:
            eq(after[n][:3], (3, 1, 0))
    expect(count_log(srv, r"\[%s\] QUIT_GAME" % wolf) == 1, "thieu log QUIT_GAME")
    expect(count_log(srv, "GAME_END") == 1, "thieu log GAME_END")
    close_all(bots)


def t_quit_room_leave(srv):
    bots, roles = make_game(srv, FIVE)
    v = [n for n, (r, _) in roles.items() if r != "WOLF" and n != "ann"][0]
    send(bots[v], "ROOM_LEAVE")
    until_eq(bots[v], "OK|ROOM_LEAVE")
    for n, b in bots.items():
        if n != v:
            until_eq(b, "EVT|DEATH|%s|%s|QUIT" % (v, roles[v][0]))
    for n, b in bots.items():   # van tiep tuc: con pha moi
        if n != v:
            until_pre(b, "EVT|PHASE|", 5.0)
    later = drain(bots[v], 0.3)
    expect(not any(l.startswith("EVT|PHASE|") for l in later), "nguoi roi nhan PHASE: %r" % later)
    send(bots["ann"], "ROOM_INFO")
    info = until_pre(bots["ann"], "OK|ROOM_INFO|")
    expect("|PLAYING|4/12|" in info, info)
    close_all(bots)


def t_quit_owner_logout(srv):
    bots, roles = make_game(srv, FIVE)
    send(bots["ann"], "LOGOUT")
    until_eq(bots["ann"], "OK|LOGOUT")
    for n in ("bob", "cid", "dan", "eve"):
        until_eq(bots[n], "EVT|DEATH|ann|%s|QUIT" % roles["ann"][0])
    until_eq(bots["bob"], "EVT|ROOM_OWNER|bob")
    expect(count_log(srv, r"\[ann\] QUIT_GAME") == 1, "thieu log QUIT_GAME")
    close_all(bots)


def t_quit_disconnect(srv):
    bots, roles = make_game(srv, FIVE)
    bots["cid"].close()
    for n in ("ann", "bob", "dan", "eve"):
        until_eq(bots[n], "EVT|DEATH|cid|%s|QUIT" % roles["cid"][0])
    expect(srv.wait_log("QUIT_GAME", 2 * SLOW), "thieu log QUIT_GAME")
    del bots["cid"]
    close_all(bots)


def t_takeover_in_game(srv):
    bots, roles = make_game(srv, FIVE)
    nb = Bot(srv.port)
    nb.hist = []
    send(nb, "LOGIN|bob|secret1")
    until_eq(nb, "OK|LOGIN|bob")
    info = until_pre(nb, "EVT|ROOM_INFO|")
    expect("|PLAYING|5/12|" in info, info)
    until_pre(bots["bob"], "EVT|KICKED|")
    for n in ("ann", "cid", "dan", "eve"):
        got = drain(bots[n], 0.3)
        expect(not any(l.startswith("EVT|DEATH|bob|") for l in got), "DEATH khi tiep quan: %r" % got)
    send(nb, "QUIT_GAME")
    until_eq(nb, "OK|QUIT_GAME")
    for n in ("ann", "cid", "dan", "eve"):
        until_eq(bots[n], "EVT|DEATH|bob|%s|QUIT" % roles["bob"][0])
    nb.close()
    close_all(bots)


def t_quit_not_in_game(srv):
    d = login(srv, "dan")
    base = count_log(srv, r"\[dan\] ACCESS_DENIED")
    err(cmd(d, "QUIT_GAME"), "QUIT_GAME", "NOT_IN_GAME")
    eq(cmd(d, "ROOM_CREATE|P"), "OK|ROOM_CREATE|1|P")
    err(cmd(d, "QUIT_GAME"), "QUIT_GAME", "NOT_IN_GAME")
    n = count_log(srv, r"\[dan\] ACCESS_DENIED")
    expect(n == base + 2, "ACCESS_DENIED cua dan = %d (base %d)" % (n, base))
    d.close()


TESTS = [t_start_errors, t_start_events, t_start_cancels_invite, t_phases_on_timer,
         t_quit_wolf, t_quit_room_leave, t_quit_owner_logout, t_quit_disconnect,
         t_takeover_in_game, t_quit_not_in_game]
NAMES = {t: "test_" + t.__name__[2:] for t in TESTS}


def main():
    if len(sys.argv) != 2:
        print("usage: test_game_flow.py <server>")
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
    print("test_game_flow: %d/%d PASS" % (passed, len(TESTS)))
    return 0 if passed == len(TESTS) else 1


if __name__ == "__main__":
    sys.exit(main())
