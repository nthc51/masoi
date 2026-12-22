#!/usr/bin/env python3
"""Test tich hop buoc 5: START, pha theo gio, roi van bang moi duong, tiep quan,
lenh trong van, chat theo kenh, van tron ven, khong lo vai, hai van song song.

Cach chay: python3 tests/test_game_flow.py bin/server
Moi test co server rieng (id phong/van bat dau tu 1); 12 tai khoan seed 1 lan.
"""
import os
import re
import select
import shutil
import sys
import tempfile
import threading
import time

from wwtest import SLOW, Bot, Server, expect, seed_accounts

# Thoi gian pha gian theo WW_TEST_SLOW: duoi valgrind bot + server cham nen cua so
# pha phai rong tuong ung. Moi nguong thoi gian trong file suy ra tu SCALE / SLOW.
SCALE = 0.05 * SLOW
ENV = {"WW_TIME_SCALE": str(SCALE)}
USERS = ("ann", "bob", "cid", "dan", "eve", "fay", "gus", "hal", "ivy", "jon", "kim", "lee")
T = {"ROLE_REVEAL": 10, "NIGHT": 60, "WITCH": 20, "DAY_ANNOUNCE": 5, "DISCUSS": 120,
     "NOMINATE": 30, "DEFENSE": 30, "FINAL_VOTE": 20, "HUNTER": 20}


def phase_secs(name):
    """So giay server ghi trong EVT|PHASE (lam tron len tu ms nhu server)."""
    return (int(T[name] * 1000 * SCALE + 0.5) + 999) // 1000


class Fresh:
    def __init__(self, path, seed, env=None):
        self.path, self.seed, self.env = path, seed, env or ENV

    def __enter__(self):
        self.tmp = tempfile.TemporaryDirectory()
        os.makedirs(os.path.join(self.tmp.name, "data"))
        shutil.copy(self.seed, os.path.join(self.tmp.name, "data", "accounts.txt"))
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


def until_seen(bot, want, timeout=3.0):
    """Nhu until_eq nhung chap nhan dong da doc truoc do (vd trong luc cho phan hoi)."""
    if want in bot.hist:
        return want
    return until_eq(bot, want, timeout)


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


def invite_in(a, owner, bot, name, rid, rname="G"):
    """Chu phong owner (bot a) moi name, name nhan loi."""
    send(a, "INVITE|" + name)
    expect_lines(a, ["OK|INVITE|" + name])
    expect_lines(bot, ["EVT|INVITED|%d|%s|%s" % (rid, rname, owner)])
    send(bot, "INVITE_ACCEPT|%d" % rid)
    expect_lines(bot, ["OK|INVITE_ACCEPT|%d" % rid])
    expect_lines(a, ["EVT|ROOM_JOIN|" + name])


def room_with(srv, names, rid=1, rname="G"):
    """names[0] tao phong rid, moi tung nguoi con lai vao. Tra dict ten -> Bot."""
    bots = {n: login(srv, n) for n in names}
    a = bots[names[0]]
    eq(cmd(a, "ROOM_CREATE|" + rname), "OK|ROOM_CREATE|%d|%s" % (rid, rname))
    for n in names[1:]:
        invite_in(a, names[0], bots[n], n, rid, rname)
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
SEVEN = list(USERS[:7])
ROLE_NAMES = {"WOLFSEER", "SEER", "GUARD", "WITCH", "HUNTER", "ELDER", "IDIOT", "WOLF",
              "VILLAGER"}
WOLFISH = ("WOLF", "WOLFSEER")


def who(roles, role):
    return [n for n, (r, _) in roles.items() if r == role]


def five_roles(roles):
    """Van 5 nguoi bat het vai: Soi, Tien tri, Bao ve, 2 Dan."""
    vs = who(roles, "VILLAGER")
    expect(len(vs) == 2 and len(who(roles, "WOLF")) == 1, "chia vai 5 nguoi: %r" % roles)
    return who(roles, "WOLF")[0], who(roles, "SEER")[0], who(roles, "GUARD")[0], vs[0], vs[1]


def seven_roles(roles):
    """Van 7 nguoi bat het vai: moi vai dung 1 nguoi (Soi, Soi tien tri, ..., 1 Dan)."""
    order = ("WOLF", "WOLFSEER", "SEER", "GUARD", "WITCH", "HUNTER", "VILLAGER")
    expect(sorted(r for r, _ in roles.values()) == sorted(order), "chia vai 7: %r" % roles)
    return [who(roles, r)[0] for r in order]


def wait_phase(bot, name, day=None, timeout=10.0):
    pre = "EVT|PHASE|%s|" % name + ("" if day is None else "%d|" % day)
    return until_pre(bot, pre, timeout)


def all_phase(bots, name, day=None, timeout=10.0, only=None):
    for n, b in bots.items():
        if only is None or n in only:
            wait_phase(b, name, day, timeout)


def reply(bot, line, timeout=3.0):
    """Gui lenh, doc toi phan hoi OK|<CMD>... hoac ERR|<CMD>|... cua dung lenh do."""
    c = line.split("|")[0]
    send(bot, line)
    return until(bot, lambda l: l == "OK|" + c or l.startswith(("OK|%s|" % c, "ERR|%s|" % c)),
                 timeout, "phan hoi " + c)


def denied(srv, bot, user, line, code):
    """Lenh bi tu choi bang ERR|<CMD>|<code> va ghi dung 1 dong ACCESS_DENIED."""
    pat = r"\[%s\] ACCESS_DENIED" % user
    base = count_log(srv, pat)
    err(reply(bot, line), line.split("|")[0], code)
    n = count_log(srv, pat)
    expect(n == base + 1, "%s: ACCESS_DENIED %d -> %d" % (line, base, n))


def drain_all(bots, secs=0.2):
    for b in bots.values():
        drain(b, secs)


def check_no_leak(bots, roles):
    """Review Focus 3: chi cac dong duoc phep mang ten vai; kenh rieng toi dung nguoi."""
    for n, b in bots.items():
        role = roles[n][0]
        wolf = role in WOLFISH
        dead = ended = False
        for l in b.hist:
            p = l.split("|")
            kind = "|".join(p[:2])
            where = "%s (%s) nhan %r" % (n, role, l)
            if kind == "EVT|GAME_END":
                ended = True
                continue   # ben thang IDIOT trung ten vai
            if kind in ("EVT|FILE_BEGIN", "EVT|FILE_END"):   # log van co vai moi nguoi
                expect(ended, "gui log van truoc GAME_END: " + where)
                continue
            if kind == "EVT|CHAT":
                expect(p[2] != "WOLF" or wolf, "kenh Soi lo: " + where)
                expect(p[2] != "DEAD" or dead, "kenh nguoi chet lo: " + where)
                continue
            if kind in ("EVT|PHASE", "EVT|ROOM_INFO", "OK|ROOM_INFO", "EVT|ROLESET"):
                continue   # ten pha / bo vai cua phong, khong phai vai nguoi choi
            expect(kind != "EVT|WITCH_INFO" or role == "WITCH", "WITCH_INFO lo: " + where)
            expect(kind != "EVT|WOLF_VOTE" or wolf, "WOLF_VOTE lo: " + where)
            expect(kind != "OK|SEE" or role == "SEER", "OK|SEE sai nguoi: " + where)
            expect(kind != "OK|WOLFSEER" or role == "WOLFSEER", "OK|WOLFSEER sai: " + where)
            if kind == "EVT|DEATH" and p[2] == n:
                dead = True
            if not any(x in ROLE_NAMES for x in p[2:]):   # p[1] = ten lenh, vd OK|GUARD
                continue
            if kind == "EVT|ROLE":
                expect(p[2] == role and (p[3] == "-" or wolf), "ROLE sai: " + where)
            else:
                expect(kind in ("EVT|DEATH", "EVT|GAME_RESULT", "OK|SEE", "OK|WOLFSEER"),
                       "dong mang ten vai: " + where)


class Recorder(threading.Thread):
    """Doc 1 bot o thread rieng, ghi (dong, thoi diem) de do nhip pha chinh xac."""

    def __init__(self, bot):
        super().__init__(daemon=True)
        self.bot, self.recs, self.halt = bot, [], threading.Event()

    def run(self):
        while not self.halt.is_set():
            l = self.bot.line(0.05)
            if l is not None:
                self.bot.hist.append(l)
                self.recs.append((l, time.monotonic()))

    def stop(self):
        self.halt.set()
        self.join(5)

    def phases(self):
        return [(phase_of(l), t) for l, t in list(self.recs) if l.startswith("EVT|PHASE|")]

    def wait_phase(self, name, day, timeout):
        deadline = time.monotonic() + timeout * SLOW
        while time.monotonic() < deadline:
            for (ph, t) in self.phases():
                if ph[0] == name and ph[1] == day:
                    return t
            time.sleep(0.02)
        expect(False, "recorder: het gio cho PHASE %s %d" % (name, day))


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
    rr = phase_secs("ROLE_REVEAL")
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
        eq(secs, phase_secs(ph))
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
    """Mat ket noi: giu cho T_RECONNECT giay, qua han moi la roi van."""
    bots, roles = make_game(srv, FIVE)
    bots["cid"].close()
    t0 = time.monotonic()
    here = ("ann", "bob", "dan", "eve")
    for n in here:
        until_eq(bots[n], "EVT|PLAYER_DC|cid")
        expect(not any(l.startswith("EVT|DEATH|") for l in bots[n].hist), "chet ngay khi rot")
    want = 90 * SCALE
    for n in here:
        until_eq(bots[n], "EVT|DEATH|cid|%s|QUIT" % roles["cid"][0], 8.0)
        if n == here[0]:
            dt = time.monotonic() - t0
            expect(abs(dt - want) <= 0.5 * SLOW, "giu cho %.2fs (can %.2fs)" % (dt, want))
        until_eq(bots[n], "EVT|ROOM_LEAVE|cid|DISCONNECTED")
    expect(srv.wait_log("QUIT_GAME room=1 via=RECONNECT_TIMEOUT", 2 * SLOW), "thieu log QUIT_GAME")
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


def t_full_game_village(srv):
    """Ban dem khong ai chet, ban ngay treo Soi -> VILLAGE; kiem tra lo vai (t_no_role_leak)."""
    bots, roles = make_game(srv, FIVE)
    w, s, g, v1, v2 = five_roles(roles)
    all_phase(bots, "NIGHT", 1)
    t0 = time.monotonic()
    eq(reply(bots[w], "WOLF_VOTE|" + v1), "OK|WOLF_VOTE|" + v1)
    eq(reply(bots[w], "CHAT|chi soi thay"), "OK|CHAT")
    expect("EVT|CHAT|WOLF|%s|chi soi thay" % w in bots[w].hist, "Soi khong nhan kenh Soi")
    eq(reply(bots[g], "GUARD|" + v1), "OK|GUARD|" + v1)
    eq(reply(bots[s], "SEE|" + w), "OK|SEE|%s|WOLF" % w)
    for b in bots.values():
        eq(phase_of(until_pre(b, "EVT|PHASE|", 3.0))[:2], ("DAY_ANNOUNCE", 1))
    el = time.monotonic() - t0
    expect(el < T["NIGHT"] * SCALE - 0.5 * SLOW, "dem khong ket thuc som (%.2fs)" % el)
    expect("EVT|WOLF_VOTE|%s|%s" % (w, v1) in bots[w].hist, "Soi khong thay phieu can")
    for b in bots.values():
        expect(not any(l.startswith("EVT|DEATH|") for l in b.hist), "co nguoi chet dem 1")
    all_phase(bots, "NOMINATE", 1)
    tg = {n: (v1 if n == w else w) for n in FIVE}
    for n in FIVE:
        eq(reply(bots[n], "NOMINATE|" + tg[n]), "OK|NOMINATE|" + tg[n])
    pairs = ",".join("%s:%s" % (n, tg[n]) for n in FIVE)
    for b in bots.values():
        until_eq(b, "EVT|NOMINATE_RESULT|%s|%s" % (w, pairs))
        wait_phase(b, "DEFENSE", 1, 3.0)
    all_phase(bots, "FINAL_VOTE", 1, 5.0)
    voters = [n for n in FIVE if n != w]
    for n in voters:
        eq(reply(bots[n], "FINAL|hang"), "OK|FINAL|HANG")
    fr = "EVT|FINAL_RESULT|%s|4|0|HANGED|%s" % (w, ",".join(n + ":HANG" for n in voters))
    want = {"EVT|GAME_RESULT|%s|%s|%s" % (n, roles[n][0],
                                          "LOSE|0|0" if n == w else "WIN|+3|3") for n in FIVE}
    for b in bots.values():
        until_eq(b, fr)
        until_eq(b, "EVT|DEATH|%s|WOLF|HANGED" % w)
        until_pre(b, "EVT|PHASE|ENDED|")
        until_eq(b, "EVT|GAME_END|VILLAGE")
        eq({until_pre(b, "EVT|GAME_RESULT|") for _ in FIVE}, want)
        until_pre(b, "EVT|ROOM_INFO|")
    for n in FIVE:
        prof = "OK|PROFILE|%s|0|0|1|1" % n if n == w else "OK|PROFILE|%s|3|1|0|1" % n
        eq(reply(bots[n], "PROFILE"), prof)
    late = drain(bots[w], T["NIGHT"] * SCALE / SLOW)   # khong con PHASE nao sau khi ket thuc
    expect(not any(l.startswith("EVT|PHASE|") for l in late), "PHASE thua: %r" % late)
    drain_all(bots, 0.1)
    check_no_leak(bots, roles)
    close_all(bots)


def t_full_game_wolves(srv):
    """Soi can moi dem, ban ngay khong ai de cu -> WOLVES sau dem 3; DEATH dem = NIGHT."""
    bots, roles = make_game(srv, FIVE)
    w = who(roles, "WOLF")[0]
    alive = [n for n in FIVE]
    for night in (1, 2, 3):
        all_phase(bots, "NIGHT", night)
        v = [n for n in alive if n != w][0]
        eq(reply(bots[w], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
        for b in bots.values():
            until_eq(b, "EVT|DEATH|%s|%s|NIGHT" % (v, roles[v][0]), 6.0)
        alive.remove(v)
        if night == 3:
            break
        all_phase(bots, "NOMINATE", night, only=alive)
        for n in alive:
            eq(reply(bots[n], "NOMINATE_SKIP"), "OK|NOMINATE_SKIP")
        pairs = ",".join(n + ":-" for n in FIVE if n in alive)
        for b in bots.values():
            until_eq(b, "EVT|NOMINATE_RESULT|-|" + pairs)
    for b in bots.values():
        until_eq(b, "EVT|GAME_END|WOLVES", 6.0)
        deaths = [l for l in b.hist if l.startswith("EVT|DEATH|")]
        eq(len(deaths), 3)
        expect(all(l.endswith("|NIGHT") for l in deaths), deaths)
    close_all(bots)


def t_early_end_no_skip(srv):
    """Review Focus 1: nhieu pha xong som -> khong pha nao bi bo qua so voi trinh tu
    game.c (Buoc 4), day khong nhay, hen gio cu khong chay muon. Nguoi len gian roi van
    o DEFENSE -> DEFENSE xong ngay va game.c sang thang NIGHT (khong co FINAL_VOTE)."""
    bots, roles = make_game(srv, FIVE)
    w, s, g, v1, v2 = five_roles(roles)
    rec = Recorder(bots[v1])
    rec.start()
    act = {n: b for n, b in bots.items() if n != v1}
    all_phase(act, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + v1), "OK|WOLF_VOTE|" + v1)
    eq(reply(bots[g], "GUARD|" + v1), "OK|GUARD|" + v1)
    eq(reply(bots[s], "SEE|" + w), "OK|SEE|%s|WOLF" % w)
    all_phase(act, "NOMINATE", 1)
    for n in (w, s, g):
        eq(reply(bots[n], "NOMINATE|" + v2), "OK|NOMINATE|" + v2)
    eq(reply(bots[v2], "NOMINATE|" + w), "OK|NOMINATE|" + w)
    send(bots[v1], "NOMINATE|" + v2)   # v1 do recorder doc
    wait_phase(bots[v2], "DEFENSE", 1, 3.0)
    eq(reply(bots[v2], "QUIT_GAME"), "OK|QUIT_GAME")
    left = {n: bots[n] for n in (w, s, g)}
    all_phase(left, "NIGHT", 2, 3.0)
    eq(reply(bots[w], "WOLF_VOTE|" + s), "OK|WOLF_VOTE|" + s)
    eq(reply(bots[g], "GUARD|" + w), "OK|GUARD|" + w)
    eq(reply(bots[s], "SEE|" + g), "OK|SEE|%s|NOT_WOLF" % g)
    for b in left.values():
        until_eq(b, "EVT|DEATH|%s|SEER|NIGHT" % s)
    n2 = rec.wait_phase("NIGHT", 2, 3.0)
    while time.monotonic() < n2 + T["NIGHT"] * SCALE + 0.5 * SLOW:   # qua han cu cua dem 2
        time.sleep(0.05)
    rec.stop()
    expect("OK|NOMINATE|" + v2 in bots[v1].hist, "v1 khong de cu duoc")
    seq = [(ph[0], ph[1], t) for ph, t in rec.phases() if ph[0] != "ROLE_REVEAL"]
    eq([(a, d) for a, d, _ in seq],
       [("NIGHT", 1), ("DAY_ANNOUNCE", 1), ("DISCUSS", 1), ("NOMINATE", 1), ("DEFENSE", 1),
        ("NIGHT", 2), ("DAY_ANNOUNCE", 2), ("DISCUSS", 2)])
    gap = [seq[i + 1][2] - seq[i][2] for i in range(len(seq) - 1)]
    expect(gap[0] < T["NIGHT"] * SCALE - 0.5 * SLOW, "dem 1 khong xong som: %.2f" % gap[0])
    want = T["DISCUSS"] * SCALE
    expect(abs(gap[2] - want) <= 0.5 * SLOW, "DISCUSS %.2fs (can %.2fs)" % (gap[2], want))
    expect(gap[3] < T["NOMINATE"] * SCALE - 0.5 * SLOW, "NOMINATE khong xong som: %.2f" % gap[3])
    expect(gap[4] < T["DEFENSE"] * SCALE - 0.5 * SLOW, "DEFENSE khong xong ngay: %.2f" % gap[4])
    expect(gap[5] < T["NIGHT"] * SCALE - 0.5 * SLOW, "dem 2 khong xong som: %.2f" % gap[5])
    close_all(bots)


def t_access_denied(srv):
    """Muc 7: moi truong hop -> ERR|<CMD>|<ma> + 1 dong ACCESS_DENIED (van 7 nguoi, 2 Soi)."""
    bots, roles = make_game(srv, SEVEN)
    w, ws, s, g, wi, h, v = seven_roles(roles)
    out = login(srv, "hal")
    all_phase(bots, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
    eq(reply(bots[ws], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
    denied(srv, bots[w], w, "WOLF_VOTE|" + ws, "BAD_TARGET")
    denied(srv, bots[v], v, "WOLF_VOTE|" + s, "WRONG_ROLE")
    denied(srv, bots[g], g, "GUARD|" + g, "BAD_TARGET")
    eq(reply(bots[g], "GUARD|" + wi), "OK|GUARD|" + wi)
    denied(srv, bots[v], v, "FINAL|maybe", "BAD_VALUE")
    denied(srv, bots[v], v, "NOMINATE|zzz", "BAD_TARGET")
    denied(srv, out, "hal", "GUARD|ann", "NOT_IN_GAME")
    eq(reply(bots[s], "SEE|" + w), "OK|SEE|%s|WOLF" % w)
    denied(srv, bots[s], s, "SEE|" + g, "ALREADY_ACTED")
    eq(reply(bots[ws], "WOLFSEER|" + s), "OK|WOLFSEER|%s|SEER" % s)
    wait_phase(bots[wi], "WITCH", 1, 3.0)
    eq(reply(bots[wi], "WITCH_SKIP"), "OK|WITCH_SKIP")
    for b in bots.values():
        until_eq(b, "EVT|DEATH|%s|VILLAGER|NIGHT" % v, 3.0)
    all_phase(bots, "DISCUSS", 1, 3.0)
    denied(srv, bots[s], s, "SEE|" + w, "WRONG_PHASE")
    all_phase(bots, "NOMINATE", 1)
    denied(srv, bots[v], v, "NOMINATE|" + w, "DEAD")
    out.close()
    close_all(bots)


def t_chat_channels(srv):
    """Quyet dinh 4, 9: ROOM / WOLF / DEAD / PUBLIC, DEFENSE, BAD_VALUE, NOT_IN_ROOM."""
    bots = room_with(srv, FIVE)
    out = login(srv, "fay")
    send(bots["ann"], "CHAT|xin chao|co gach")
    room_line = "EVT|CHAT|ROOM|ann|xin chao|co gach"
    expect_lines(bots["ann"], [room_line, "OK|CHAT"])
    for n in FIVE[1:]:
        until_eq(bots[n], room_line)
    err(reply(out, "CHAT|hi"), "CHAT", "NOT_IN_ROOM")
    err(reply(bots["bob"], "CHAT|   "), "CHAT", "BAD_VALUE")
    roles = start_game(srv, bots)
    w, s, g, v1, v2 = five_roles(roles)
    all_phase(bots, "NIGHT", 1)
    denied(srv, bots[v1], v1, "CHAT|toi la dan", "WRONG_CHANNEL")
    send(bots[w], "CHAT|tin soi")
    expect_lines(bots[w], ["EVT|CHAT|WOLF|%s|tin soi" % w, "OK|CHAT"])
    eq(reply(bots[w], "WOLF_VOTE|" + v1), "OK|WOLF_VOTE|" + v1)   # het gio dem -> v1 chet
    for b in bots.values():
        until_eq(b, "EVT|DEATH|%s|VILLAGER|NIGHT" % v1, 6.0)
    all_phase(bots, "DISCUSS", 1, 3.0)
    send(bots[v1], "CHAT|nguoi chet noi")
    expect_lines(bots[v1], ["EVT|CHAT|DEAD|%s|nguoi chet noi" % v1, "OK|CHAT"])
    send(bots[s], "CHAT|ban ngay")
    expect_lines(bots[s], ["EVT|CHAT|PUBLIC|%s|ban ngay" % s, "OK|CHAT"])
    for n, b in bots.items():
        if n != s:
            until_eq(b, "EVT|CHAT|PUBLIC|%s|ban ngay" % s)
    alive = (w, s, g, v2)
    all_phase(bots, "NOMINATE", 1, only=alive)
    for n in alive:
        t = w if n == v2 else v2
        eq(reply(bots[n], "NOMINATE|" + t), "OK|NOMINATE|" + t)
    all_phase(bots, "DEFENSE", 1, 3.0)
    send(bots[v2], "CHAT|toi vo toi")
    for b in bots.values():
        until_eq(b, "EVT|CHAT|PUBLIC|%s|toi vo toi" % v2)
    denied(srv, bots[s], s, "CHAT|xen vao", "WRONG_CHANNEL")
    drain_all(bots, 0.2)
    for n, b in bots.items():
        if n != v1:
            expect(not any(l.startswith("EVT|CHAT|DEAD|") for l in b.hist), n + " nhan DEAD")
        if n != w:
            expect(not any(l.startswith("EVT|CHAT|WOLF|") for l in b.hist), n + " nhan WOLF")
    check_no_leak(bots, roles)
    out.close()
    close_all(bots)


def t_witch_hunter_7(srv):
    """Phu thuy cuu + doc Tho san -> HUNTER, ban Soi; WOLF_VOTE chi toi Soi; khong lo vai."""
    bots, roles = make_game(srv, SEVEN)
    w, ws, s, g, wi, h, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
    eq(reply(bots[ws], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
    until_seen(bots[w], "EVT|WOLF_VOTE|%s|%s" % (ws, v))
    until_seen(bots[ws], "EVT|WOLF_VOTE|%s|%s" % (w, v))
    eq(reply(bots[g], "GUARD|" + s), "OK|GUARD|" + s)
    eq(reply(bots[s], "SEE|" + ws), "OK|SEE|%s|WOLF" % ws)
    eq(reply(bots[ws], "WOLFSEER|" + s), "OK|WOLFSEER|%s|SEER" % s)
    until_eq(bots[wi], "EVT|WITCH_INFO|%s|1|1" % v)
    eq(reply(bots[wi], "WITCH_SAVE"), "OK|WITCH_SAVE|" + v)
    eq(reply(bots[wi], "WITCH_POISON|" + h), "OK|WITCH_POISON|" + h)
    order = [h] + [n for n in SEVEN if n != h]
    for n in order:
        until_eq(bots[n], "EVT|DEATH|%s|HUNTER|NIGHT" % h)
        until_eq(bots[n], "EVT|HUNTER_TURN|" + h)
        wait_phase(bots[n], "HUNTER", 1, 3.0)
    t0 = time.monotonic()
    eq(reply(bots[h], "SHOOT|" + w), "OK|SHOOT|" + w)
    for n in order:
        until_eq(bots[n], "EVT|DEATH|%s|WOLF|SHOT" % w)
        eq(phase_of(until_pre(bots[n], "EVT|PHASE|"))[:2], ("DISCUSS", 1))
        if n == h:
            el = time.monotonic() - t0
            expect(el < T["HUNTER"] * SCALE - 0.3 * SLOW, "HUNTER khong xong som (%.2fs)" % el)
    drain_all(bots, 0.2)
    for n, b in bots.items():
        if n != wi:
            expect(not any(l.startswith("EVT|WITCH_INFO|") for l in b.hist), n + " WITCH_INFO")
    check_no_leak(bots, roles)
    close_all(bots)


def t_two_games(srv):
    """Review Focus 4: hai van song song khong lan chat/su kien/hen gio."""
    ga, gb = list(USERS[:5]), list(USERS[5:10])
    ba = room_with(srv, ga, 1, "G")
    bb = room_with(srv, gb, 2, "H")
    ra = start_game(srv, ba, ga[0])
    rb = start_game(srv, bb, gb[0])
    rec = Recorder(bb[gb[1]])
    rec.start()
    all_phase(ba, "DISCUSS", 1)
    send(ba["ann"], "CHAT|chi phong mot")
    for b in ba.values():
        until_eq(b, "EVT|CHAT|PUBLIC|ann|chi phong mot")
    wa = who(ra, "WOLF")[0]
    eq(reply(ba[wa], "QUIT_GAME"), "OK|QUIT_GAME")
    for n, b in ba.items():
        if n != wa:
            until_eq(b, "EVT|GAME_END|VILLAGE")
    rec.wait_phase("NIGHT", 2, 15.0)
    rec.stop()
    seq = [(ph[0], ph[1], t) for ph, t in rec.phases() if ph[0] != "ROLE_REVEAL"]
    eq([(a, d) for a, d, _ in seq],
       [("NIGHT", 1), ("DAY_ANNOUNCE", 1), ("DISCUSS", 1), ("NOMINATE", 1), ("NIGHT", 2)])
    for i in range(len(seq) - 1):
        want = T[seq[i][0]] * SCALE
        gap = seq[i + 1][2] - seq[i][2]
        expect(abs(gap - want) <= 0.5 * SLOW, "phong 2: %s %.2fs (can %.2fs)" % (seq[i][0], gap, want))
    wb = who(rb, "WOLF")[0]
    eq(reply(bb[wb], "QUIT_GAME"), "OK|QUIT_GAME")
    for n, b in bb.items():
        if n != wb:
            until_eq(b, "EVT|GAME_END|VILLAGE")
    drain_all(bb, 0.2)
    for n, b in bb.items():
        expect("EVT|GAME_START|2|5|" + ",".join(gb) in b.hist, n + ": GAME_START phong 2")
        expect(not any(l.startswith("EVT|CHAT|") for l in b.hist), n + " nhan chat phong 1")
        expect(not any(l.startswith("EVT|DEATH|%s|" % wa) for l in b.hist), n + " DEATH phong 1")
        expect(sum(l.startswith("EVT|GAME_END|") for l in b.hist) == (0 if n == wb else 1),
               n + ": so GAME_END")
    close_all(ba)
    close_all(bb)


def t_quit_after_end(srv):
    """Phan quyet R7: Soi roi van -> van ENDED; nguoi roi ngay sau do (cung luot poll) chi
    roi phong, khong ghi QUIT_GAME, tinh diem theo phe. Bat bien: co log QUIT_GAME <=> LOSE."""
    bots, roles = make_game(srv, FIVE)
    w = who(roles, "WOLF")[0]
    after = [n for n in FIVE[FIVE.index(w) + 1:]]   # socket sau Soi -> xu ly sau trong 1 luot
    v = after[0] if after else [n for n in FIVE if n != w][0]
    obs = [n for n in FIVE if n not in (w, v)][0]
    bots[w].send_raw(b"ROOM_LEAVE\n")
    bots[v].send_raw(b"ROOM_LEAVE\n")
    until_eq(bots[obs], "EVT|GAME_END|VILLAGE", 5.0)
    res = {}
    for _ in FIVE:
        p = until_pre(bots[obs], "EVT|GAME_RESULT|").split("|")
        res[p[2]] = p[4]
    logged = count_log(srv, r"\[%s\] QUIT_GAME" % v)
    expect(logged in (0, 1), "QUIT_GAME cua %s = %d" % (v, logged))
    expect((res[v] == "LOSE") == (logged == 1), "%s: ket qua %s, log QUIT_GAME %d"
           % (v, res[v], logged))
    eq(res[w], "LOSE")
    close_all(bots)


def flood(bot, line, n):
    """Gui n dong 'line' lien mot mach, VUA GUI VUA DOC (hang doi cua chinh bot khong
    day), toi khi du n phan hoi. Tra (so OK, so RATE_LIMIT)."""
    data = memoryview((line + "\n").encode("ascii") * n)
    sock, buf, sent, ok, refused = bot.sock, bot.buf, 0, 0, 0
    sock.setblocking(False)
    deadline = time.monotonic() + 30 * SLOW
    while ok + refused < n:
        expect(time.monotonic() < deadline, "flood het gio: %d + %d" % (ok, refused))
        r, w, _ = select.select([sock], [sock] if sent < len(data) else [], [], 1.0)
        if w:
            sent += sock.send(data[sent:sent + 65536])
        if not r:
            continue
        chunk = sock.recv(65536)
        expect(chunk, "server ngat nguoi gui: %d + %d" % (ok, refused))
        *lines, buf = (buf + chunk).split(b"\n")
        for raw in lines:
            text = raw.decode("ascii")
            bot.hist.append(text)
            ok += text == "OK|CHAT"
            refused += text.startswith("ERR|CHAT|RATE_LIMIT|")
    bot.buf = buf
    sock.setblocking(True)
    return ok, refused


def t_chat_flood(srv):
    """Review Focus 5: spam chat khong lam nguoi khac bi ngat; sau 1 giay chat lai duoc."""
    bots, roles = make_game(srv, FIVE)
    all_phase(bots, "DISCUSS", 1)
    x = bots["bob"]
    text = "flood " + "x" * 1894       # du lon: khong gioi han thi day hang doi 256 KB
    t0 = time.monotonic()
    try:
        ok, refused = flood(x, "CHAT|" + text, 10000)
        elapsed = time.monotonic() - t0
    finally:   # nguyen nhan can bao truoc: co nguoi bi ngat vi hang doi day
        dropped = count_log(srv, "DROP_SLOW")
        expect(dropped == 0, "DROP_SLOW %d ket noi" % dropped)
    limit = 10 + 5 * elapsed + 1
    expect(10 <= ok <= limit, "OK = %d (%.2fs)" % (ok, elapsed))
    time.sleep(1.0)          # token tinh theo giay that, khong nhan SCALE / SLOW
    eq(reply(x, "CHAT|het"), "OK|CHAT")
    for n, b in bots.items():
        until_seen(b, "EVT|CHAT|PUBLIC|bob|het", 5.0)
        got = b.hist.count("EVT|CHAT|PUBLIC|bob|" + text)
        expect(got == ok, "%s nhan %d dong, server chap nhan %d" % (n, got, ok))
        eq(reply(b, "PING"), "OK|PING|PONG")
    logged = count_log(srv, r"\[bob\] RATE_LIMIT CHAT")
    expect(1 <= logged < refused / 10, "RATE_LIMIT %d dong / %d lan tu choi" % (logged, refused))
    eq(count_log(srv, "ACCESS_DENIED"), 0)
    close_all(bots)


def t_takeover_flood(srv):
    """Lap: ket noi moi, LOGIN tiep quan, 10 CHAT -> van chung 1 han muc."""
    bots, roles = make_game(srv, FIVE)
    all_phase(bots, "DISCUSS", 1)
    text = "tk " + "y" * 1897
    ok = rounds = 0
    t0 = time.monotonic()
    while rounds < 40 and time.monotonic() - t0 < T["DISCUSS"] * SCALE * 0.5:
        nb = login(srv, "bob")
        bots["bob"].close()
        bots["bob"] = nb
        ok += flood(nb, "CHAT|" + text, 10)[0]
        rounds += 1
    elapsed = time.monotonic() - t0
    expect(rounds >= 3, "chi tiep quan duoc %d lan" % rounds)
    expect(10 <= ok <= 10 + 5 * elapsed + 1,
           "OK = %d sau %d lan tiep quan (%.2fs)" % (ok, rounds, elapsed))
    for n, b in bots.items():
        if n != "bob":
            eq(reply(b, "PING"), "OK|PING|PONG")
            eq(b.hist.count("EVT|CHAT|PUBLIC|bob|" + text), ok)
    eq(count_log(srv, "DROP_SLOW"), 0)
    close_all(bots)


def t_history_rate_limit(srv):
    """HISTORY dung chung xo token: 11 lenh trong 1 goi -> lenh cuoi bi tu choi."""
    b = login(srv, "ann")
    eq(cmd(b, "HISTORY"), "OK|HISTORY|0|")
    time.sleep(2.5)          # day lai xo (giay that)
    b.send_raw(b"HISTORY\n" * 11)
    for _ in range(10):
        eq(rd(b, 3.0), "OK|HISTORY|0|")
    err(rd(b, 3.0), "HISTORY", "RATE_LIMIT")
    eq(count_log(srv, r"\[ann\] RATE_LIMIT HISTORY"), 1)
    eq(count_log(srv, "ACCESS_DENIED"), 0)
    b.close()


def t_vote_rate_limit(srv):
    """Phieu can dung chung xo voi CHAT; lan bi tu choi khong doi phieu, khong EVT, khong log."""
    bots, roles = make_game(srv, FIVE)
    w, _, _, v1, v2 = five_roles(roles)
    all_phase(bots, "NIGHT", 1)
    b = bots[w]
    b.send_raw(("WOLF_VOTE|%s\n" % v1 + "CHAT|x\n" * 40 + "WOLF_VOTE|%s\n" % v2).encode())
    until_eq(b, "OK|WOLF_VOTE|" + v1)
    until_pre(b, "ERR|WOLF_VOTE|RATE_LIMIT|")
    for n, bot in bots.items():
        until_eq(bot, "EVT|DEATH|%s|VILLAGER|NIGHT" % v1, 6.0)   # phieu van la v1
    expect("OK|WOLF_VOTE|" + v2 not in b.hist, "phieu bi tu choi van OK")
    expect("EVT|WOLF_VOTE|%s|%s" % (w, v2) not in b.hist, "phieu bi tu choi van co EVT")
    with open(os.path.join(srv.cwd, "logs", "games", "game_1.log"), encoding="ascii") as f:
        expect("chon can " + v2 not in f.read(), "phieu bi tu choi vao log van")
    n = count_log(srv, r"\[%s\] RATE_LIMIT" % w)
    expect(1 <= n <= 3, "so dong RATE_LIMIT = %d" % n)
    eq(count_log(srv, "ACCESS_DENIED"), 0)
    close_all(bots)


TESTS = [t_start_errors, t_start_events, t_start_cancels_invite, t_phases_on_timer,
         t_quit_wolf, t_quit_room_leave, t_quit_owner_logout, t_quit_disconnect,
         t_takeover_in_game, t_quit_not_in_game, t_full_game_village, t_full_game_wolves,
         t_early_end_no_skip, t_access_denied, t_chat_channels, t_witch_hunter_7,
         t_two_games, t_quit_after_end, t_chat_flood, t_vote_rate_limit,
         t_takeover_flood, t_history_rate_limit]


def run_suite(title, tests):
    """Moi test 1 server rieng, 12 tai khoan seed 1 lan. Tra ma thoat.
    Test co thuoc tinh env thi server cua no chay voi env do."""
    if len(sys.argv) != 2:
        print("usage: %s.py <server>" % title)
        return 2
    path = sys.argv[1]
    passed = 0
    with tempfile.TemporaryDirectory() as seeddir:
        seed_accounts(seeddir, [(u, 0, 0, 0, 0) for u in USERS], ENV)
        seed = os.path.join(seeddir, "data", "accounts.txt")
        for t in tests:
            name = "test_" + t.__name__[2:]
            try:
                with Fresh(path, seed, getattr(t, "env", None)) as srv:
                    t(srv)
                passed += 1
                print("PASS %s" % name)
            except Exception as e:  # noqa: BLE001
                print("FAIL %s: %s" % (name, e))
    print("%s: %d/%d PASS" % (title, passed, len(tests)))
    return 0 if passed == len(tests) else 1


if __name__ == "__main__":
    sys.exit(run_suite("test_game_flow", TESTS))
