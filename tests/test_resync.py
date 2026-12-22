#!/usr/bin/env python3
"""Test tich hop buoc 7: mat ket noi giua van thi giu cho T_RECONNECT giay; vao lai
nhan khoi RESYNC.

Cach chay: python3 tests/test_resync.py bin/server
Dung lai bot va helper cua test_game_flow.py.
"""
import os
import re
import subprocess
import sys
import time

from test_game_flow import (FIVE, ROLE_NAMES, SCALE, SEVEN, T, acc_rows, all_phase, close_all,
                            count_log, drain, eq, five_roles, flood, login, make_game,
                            phase_of, phase_secs, rd, reply, room_with, run_suite, seven_roles,
                            until_eq, until_pre, wait_phase, who)
from test_net import client_cmd, read_until
from wwtest import SLOW, expect

HOLD = 90 * SCALE        # T_RECONNECT


def others(bots, *away):
    return {n: b for n, b in bots.items() if n not in away}


def drop(bots, name):
    """Dong socket cua name, cho moi nguoi con lai nhan PLAYER_DC. Tra luc dong."""
    t = time.monotonic()
    bots[name].close()
    for b in others(bots, name).values():
        until_eq(b, "EVT|PLAYER_DC|" + name)
    return t


def back(srv, bots, name):
    bots[name] = login(srv, name)
    for b in others(bots, name).values():
        until_eq(b, "EVT|PLAYER_BACK|" + name)


def block(bot):
    """Khoi RESYNC ngay sau OK|LOGIN + ROOM_INFO: moi dong toi het PHASE."""
    l = rd(bot, 3.0)
    expect(l is not None and l.startswith("EVT|ROOM_INFO|"), "can ROOM_INFO: %r" % l)
    out = []
    while not out or not out[-1].startswith("EVT|PHASE|"):
        l = rd(bot, 3.0)
        expect(l is not None, "khoi RESYNC cut: %r" % out)
        expect(out or l.startswith("EVT|RESYNC|"), "dong dau khong phai RESYNC: %r" % l)
        out.append(l)
    return out


def rejoin(srv, bots, name):
    """Rot roi vao lai; tra khoi RESYNC."""
    drop(bots, name)
    back(srv, bots, name)
    return block(bots[name])


def head(names, focus="-", dead=None, off=()):
    """Dong EVT|RESYNC mong doi; dead: ten -> vai."""
    dead = dead or {}
    rows = ["%s:%s:%s:%s" % (n, "DEAD" if n in dead else "ALIVE", dead.get(n, "-"),
                             "OFF" if n in off else "ON") for n in names]
    return "EVT|RESYNC|1|%d|%s|%s" % (len(names), focus, ",".join(rows))


def role_line(roles, name):
    return "EVT|ROLE|%s|%s" % roles[name]


def check_block(got, want, phase, day):
    """got = want + 1 dong PHASE dung pha, giay con lai trong [0, do dai pha]. Tra giay."""
    eq(got[:-1], want)
    p, d, secs = phase_of(got[-1])
    eq((p, d), (phase, day))
    expect(0 <= secs <= phase_secs(phase), got[-1])
    return secs


def read_until_time(bots, deadline):
    """Doc moi bot toi thoi diem deadline."""
    while time.monotonic() < deadline:
        for b in bots.values():
            rd(b, 0.02)


def seen(bot, pre):
    return [l for l in bot.hist if l.startswith(pre)]


def game_log(srv):
    with open(os.path.join(srv.cwd, "logs", "games", "game_1.log"), encoding="ascii") as f:
        return f.read()


# ---- test ----
def t_back_in_time(srv):
    bots, _ = make_game(srv, FIVE)
    all_phase(bots, "NIGHT", 1)
    t0 = drop(bots, "bob")
    back(srv, bots, "bob")
    all_phase(bots, "DISCUSS", 1)
    eq(reply(bots["bob"], "CHAT|minh ve roi"), "OK|CHAT")
    for b in bots.values():
        if b is not bots["bob"]:
            until_eq(b, "EVT|CHAT|PUBLIC|bob|minh ve roi")
    read_until_time(bots, t0 + HOLD + 0.5 * SLOW)
    for n, b in bots.items():
        eq(seen(b, "EVT|DEATH|"), [])
        if n != "bob":
            eq((len(seen(b, "EVT|PLAYER_DC|")), len(seen(b, "EVT|PLAYER_BACK|"))), (1, 1))
    eq(seen(bots["bob"], "EVT|PLAYER_BACK|"), [])
    eq(count_log(srv, r"\[127\.0\.0\.1:\d+\] \[bob\] PLAYER_DC room=1$"), 1)
    eq(count_log(srv, r"\[127\.0\.0\.1:\d+\] \[bob\] PLAYER_BACK room=1$"), 1)
    eq(count_log(srv, "QUIT_GAME"), 0)
    text = game_log(srv)
    expect(0 < text.find("] bob mat ket noi\n") < text.find("] bob ket noi lai\n"), text)
    close_all(bots)


def t_flapping(srv):
    """Focus 1: hen gio cu khong duoc giet nguoi da quay lai (co lan ve sat han)."""
    bots, _ = make_game(srv, FIVE)
    t0 = 0
    for i in range(5):
        t0 = drop(bots, "bob")
        if i == 3:
            time.sleep(0.8 * HOLD)
        back(srv, bots, "bob")
    read_until_time(bots, t0 + HOLD + 0.5 * SLOW)
    for b in others(bots, "bob").values():
        eq(seen(b, "EVT|DEATH|"), [])
        eq(len(seen(b, "EVT|PLAYER_DC|bob")), 5)
        eq(len(seen(b, "EVT|PLAYER_BACK|bob")), 5)
    eq(reply(bots["bob"], "ROOM_INFO").split("|")[5:7], ["PLAYING", "5/12"])
    close_all(bots)


def t_everyone_gone(srv):
    """Focus 2: ca phong rot mang -> van tu ket thuc, phong bi xoa, server song."""
    bots, _ = make_game(srv, FIVE)
    close_all(bots)
    expect(srv.wait_log("GAME_END", HOLD + 2 * SLOW), "van khong ket thuc")
    eq(count_log(srv, "PLAYER_DC room=1"), 5)
    a = login(srv, "ann")
    eq(reply(a, "ROOM_LIST"), "OK|ROOM_LIST|0/0")
    eq(reply(a, "PING"), "OK|PING|PONG")
    eq([acc_rows(srv)[n][3] for n in FIVE], [1] * 5)
    a.close()


def t_end_while_away(srv):
    """Focus 3: van ket thuc khi co nguoi rot -> tinh diem theo phe, khong ket phong."""
    bots, roles = make_game(srv, FIVE)
    w, _, _, v, _ = five_roles(roles)
    drop(bots, v)
    eq(reply(bots[w], "QUIT_GAME"), "OK|QUIT_GAME")
    for b in others(bots, v, w).values():
        until_eq(b, "EVT|GAME_RESULT|%s|VILLAGER|WIN|+3|3" % v)
        until_pre(b, "EVT|FILE_END|")
        until_eq(b, "EVT|ROOM_LEAVE|%s|DISCONNECTED" % v)
        info = until_pre(b, "EVT|ROOM_INFO|")
        expect("|WAITING|3/12|" in info, info)
        eq(seen(b, "EVT|DEATH|" + v), [])
    eq(count_log(srv, r"\[%s\] QUIT_GAME" % v), 0)
    b = bots[v] = login(srv, v)
    eq(reply(b, "ROOM_CREATE|Moi"), "OK|ROOM_CREATE|2|Moi")
    eq(reply(b, "PROFILE"), "OK|PROFILE|%s|3|1|0|1" % v)
    close_all(bots)


def t_owner_away(srv):
    bots, _ = make_game(srv, FIVE)
    drop(bots, "ann")
    back(srv, bots, "ann")
    eq(reply(bots["ann"], "ROOM_INFO").split("|")[4:7], ["ann", "PLAYING", "5/12"])
    drop(bots, "ann")
    for b in others(bots, "ann").values():
        eq(seen(b, "EVT|ROOM_OWNER|"), [])
        until_eq(b, "EVT|ROOM_LEAVE|ann|DISCONNECTED", 8.0)
        until_eq(b, "EVT|ROOM_OWNER|bob")
    close_all(bots)


def t_logout_is_quit(srv):
    bots, roles = make_game(srv, FIVE)
    t0 = time.monotonic()
    eq(reply(bots["cid"], "LOGOUT"), "OK|LOGOUT")
    for b in others(bots, "cid").values():
        until_eq(b, "EVT|DEATH|cid|%s|QUIT" % roles["cid"][0])
        until_eq(b, "EVT|ROOM_LEAVE|cid|DISCONNECTED")
        eq(seen(b, "EVT|PLAYER_DC|"), [])
    expect(time.monotonic() - t0 < 0.5 * HOLD, "LOGOUT ma van giu cho")
    close_all(bots)


def t_phase_waits(srv):
    """Phu thuy rot mang: pha WITCH van keo dai du gio (khong lo ai la Phu thuy)."""
    bots, roles = make_game(srv, SEVEN)
    w, ws, s, g, wi, _, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    drop(bots, wi)
    for n, line in ((w, "WOLF_VOTE|" + v), (ws, "WOLF_VOTE|" + v), (g, "GUARD|" + s),
                    (s, "SEE|" + w), (ws, "WOLFSEER|" + s)):
        expect(reply(bots[n], line).startswith("OK|" + line), line)
    wait_phase(bots[ws], "WITCH", 1, 3.0)
    t0 = time.monotonic()
    wait_phase(bots[ws], "DAY_ANNOUNCE", 1, 3.0)
    dt, want = time.monotonic() - t0, T["WITCH"] * SCALE
    expect(abs(dt - want) <= 0.5 * SLOW, "WITCH %.2fs (can %.2fs)" % (dt, want))
    close_all(bots)


def t_vote_kept(srv):
    bots, _ = make_game(srv, FIVE)
    all_phase(bots, "NOMINATE", 1)
    eq(reply(bots["bob"], "NOMINATE|cid"), "OK|NOMINATE|cid")
    drop(bots, "bob")
    here = others(bots, "bob")
    for b in here.values():
        eq(reply(b, "NOMINATE_SKIP"), "OK|NOMINATE_SKIP")
    for b in here.values():
        until_eq(b, "EVT|NOMINATE_RESULT|cid|ann:-,bob:cid,cid:-,dan:-,eve:-")
    close_all(bots)


def t_reconnect_flood(srv):
    """Focus 4: ngat roi dang nhap lai khong lam day lai xo token."""
    bots, _ = make_game(srv, FIVE)
    all_phase(bots, "DISCUSS", 1)
    text = "rf " + "z" * 1000
    ok = rounds = 0
    log = DcLog(srv, "bob")
    t0 = time.monotonic()
    while rounds < 40 and time.monotonic() - t0 < T["DISCUSS"] * SCALE * 0.5:
        bots["bob"].close()
        log.wait_one()                                  # chac chan la ket noi lai
        bots["bob"] = login(srv, "bob")
        got, refused = flood(bots["bob"], "CHAT|" + text, 10)
        eq(got + refused, 10)
        ok += got
        rounds += 1
    elapsed = time.monotonic() - t0
    expect(rounds >= 3, "chi ket noi lai duoc %d lan" % rounds)
    expect(10 <= ok <= 10 + 5 * elapsed + 1,
           "OK = %d sau %d lan ket noi lai (%.2fs)" % (ok, rounds, elapsed))
    eq(count_log(srv, "KICK_OLD_SESSION"), 0)
    eq(count_log(srv, "ACCESS_DENIED"), 0)              # moi CHAT deu dung pha
    eq(reply(bots["ann"], "PING"), "OK|PING|PONG")
    eq(bots["ann"].hist.count("EVT|CHAT|PUBLIC|bob|" + text), ok)
    close_all(bots)


def t_reconnect_log_cap(srv):
    """Rot/vao lai that nhieu: log van co tran, cuoi van moi nguoi van nhan du ket qua + file.
    Ten 20 ky tu (88 byte / lan) de can it lan nhat: 850 lan = 73 KB > tran 64 KB."""
    x = "x" * 20
    b = login(srv, "ann")
    eq(reply(b, "LOGOUT"), "OK|LOGOUT")
    eq(reply(b, "REGISTER|%s|secret1" % x), "OK|REGISTER|" + x)
    b.close()
    bots, roles = make_game(srv, ["ann", "cid", "dan", "eve", x])
    log = DcLog(srv, x)
    for _ in range(850):
        bots[x].close()
        log.wait_one()
        bots[x] = login(srv, x)
    eq(count_log(srv, r"\[%s\] PLAYER_BACK room=1$" % x), 850)
    w = who(roles, "WOLF")[0]
    eq(reply(bots[w], "QUIT_GAME"), "OK|QUIT_GAME")
    path = os.path.join(srv.cwd, "logs", "games", "game_1.log")
    for n, b in others(bots, w).items():
        until_pre(b, "EVT|FILE_END|", 10.0)
        eq(len(seen(b, "EVT|GAME_RESULT|")), 5)
        until_pre(b, "EVT|ROOM_INFO|")
        with open(path, "rb") as f:
            expect(b.files["game_1.log"] == f.read(), n + ": file khac tren dia")
    size = os.path.getsize(path)
    expect(64 * 1024 <= size < 68 * 1024, "log van %d byte" % size)
    eq(game_log(srv).count("luoc bo bot cac dong lap lai"), 1)
    eq(count_log(srv, "DROP_SLOW"), 0)
    close_all(bots)


def server_timers(port):
    """Cot timer (loai, 1/100 giay con lai) cua cac ket noi ESTABLISHED phia server."""
    out = []
    with open("/proc/net/tcp", encoding="ascii") as f:
        for l in f.readlines()[1:]:
            p = l.split()
            if int(p[1].split(":")[1], 16) == port and p[3] == "01":
                kind, left = p[5].split(":")
                out.append((kind, int(left, 16)))
    return out


def t_keepalive(srv):
    b = login(srv, "ann")
    deadline = time.monotonic() + 3 * SLOW
    while True:       # 02 = keepalive; con <= KEEPALIVE_IDLE 15 s (mac dinh cua he: 7200 s)
        got = server_timers(srv.port)
        if len(got) == 1 and got[0][0] == "02" and got[0][1] <= 1500:
            break
        expect(time.monotonic() < deadline, "timer = %r" % got)
        time.sleep(0.05)
    b.close()


# ---- gioi han thong bao rot/vao lai (DC_NOTICE_BURST, DC_NOTICE_SEC) ----
BURST, NOTICE_SEC = 5, 5     # giay that, khong nhan scale
LONG_HOLD = {"WW_TIME_SCALE": str(0.2 * SLOW)}     # giu cho 18 s * SLOW > NOTICE_SEC


class DcLog:
    """Cho server.log ghi them PLAYER_DC cua user (doc tiep tu cho da doc): cach biet
    server da xu ly lan rot ma khong can thong bao."""

    def __init__(self, srv, user):
        self.path = os.path.join(srv.cwd, "logs", "server.log")
        self.want = ("[%s] PLAYER_DC room=1\n" % user).encode()
        self.buf = b""
        self.pos = os.path.getsize(self.path)

    def wait_one(self):
        deadline = time.monotonic() + 3 * SLOW
        while self.want not in self.buf:
            expect(time.monotonic() < deadline, "server.log thieu PLAYER_DC")
            with open(self.path, "rb") as f:
                f.seek(self.pos)
                more = f.read()
            self.pos += len(more)
            self.buf += more
            if not more:
                time.sleep(0.001)
        self.buf = self.buf.split(self.want, 1)[1]


def drop_quiet(srv, bots, name):
    """Nhu drop nhung khong cho PLAYER_DC (co the bi hoan). Tra luc dong."""
    log = DcLog(srv, name)
    t = time.monotonic()
    bots[name].close()
    log.wait_one()
    return t


def spend_budget(srv, bots, name):
    """Dung het han muc bao rot cua name (name dang co mat). Tra luc rot dau tien:
    token ke tiep co sau do NOTICE_SEC giay."""
    t0 = time.monotonic()
    for _ in range(BURST):
        drop(bots, name)
        back(srv, bots, name)
    expect(time.monotonic() - t0 < NOTICE_SEC - 1.5, "may cham, het y nghia cua test")
    return t0


def notices(bot, name):
    """Chuoi thong bao ve name ma bot da nhan, vd ["DC", "BACK"]."""
    return [l.split("|")[1][len("PLAYER_"):] for l in bot.hist
            if l in ("EVT|PLAYER_DC|" + name, "EVT|PLAYER_BACK|" + name)]


def t_notice_flood(srv):
    """Rot/vao lai lien tuc: nguoi khac chi nhan it thong bao, DC/BACK luon xen ke."""
    bots, _ = make_game(srv, FIVE)
    log = DcLog(srv, "bob")
    t0 = time.monotonic()
    for _ in range(120):
        bots["bob"].close()
        log.wait_one()
        bots["bob"] = login(srv, "bob")
    for b in others(bots, "bob").values():
        drain(b, 0.2)
    elapsed = time.monotonic() - t0
    for n, b in others(bots, "bob").items():
        got = notices(b, "bob")
        expect(BURST <= got.count("DC") <= BURST + elapsed / NOTICE_SEC + 1,
               "%s nhan %d PLAYER_DC trong %.2fs" % (n, got.count("DC"), elapsed))
        eq(got, ["DC", "BACK"] * (len(got) // 2))       # dong cuoi la BACK: bob dang co mat
    eq(count_log(srv, r"\[bob\] PLAYER_DC room=1$"), 120)
    eq(count_log(srv, r"\[bob\] PLAYER_BACK room=1$"), 120)
    close_all(bots)


def t_notice_late(srv):
    """Het han muc roi rot luon: PLAYER_DC toi muon, tu no toi, va chi 1 lan."""
    bots, _ = make_game(srv, FIVE)
    t0 = spend_budget(srv, bots, "bob")
    drop_quiet(srv, bots, "bob")            # hen gio cua lan rot nay phai bi huy khi quay lai
    bots["bob"] = login(srv, "bob")
    t1 = drop_quiet(srv, bots, "bob")
    here = others(bots, "bob")
    for b in here.values():
        drain(b, 0.1)
        eq(notices(b, "bob"), ["DC", "BACK"] * BURST)
    for b in here.values():
        until_eq(b, "EVT|PLAYER_DC|bob", NOTICE_SEC + 1)
    now = time.monotonic()
    expect(now - t0 >= NOTICE_SEC - 0.05 and now - t1 <= NOTICE_SEC + SLOW,
           "PLAYER_DC sau %.2fs" % (now - t1))
    read_until_time(here, t0 + 2 * NOTICE_SEC + 0.5 * SLOW)     # van vang: khong bao lai
    back(srv, bots, "bob")
    for b in here.values():
        drain(b, 0.1)
        eq(notices(b, "bob"), ["DC", "BACK"] * (BURST + 1))
        eq(seen(b, "EVT|DEATH|"), [])
    close_all(bots)


def t_notice_cancel(srv):
    """Quay lai khi PLAYER_DC con bi hoan: khong DC, khong BACK, ke ca ve sau."""
    bots, _ = make_game(srv, FIVE)
    t0 = spend_budget(srv, bots, "bob")
    drop_quiet(srv, bots, "bob")
    bots["bob"] = login(srv, "bob")
    read_until_time(bots, t0 + NOTICE_SEC + 0.5 * SLOW)
    for b in others(bots, "bob").values():
        eq(notices(b, "bob"), ["DC", "BACK"] * BURST)
    drop(bots, "bob")                                   # da co lai 1 token: bao ngay
    close_all(bots)


def t_notice_resync(srv):
    """ON/OFF trong RESYNC = dieu nguoi khac da duoc bao, khop voi cac dong DC sau do."""
    bots, _ = make_game(srv, FIVE)
    spend_budget(srv, bots, "bob")
    drop_quiet(srv, bots, "bob")
    here = others(bots, "bob")
    eq(rejoin(srv, here, "cid")[0], head(FIVE))
    until_eq(here["cid"], "EVT|PLAYER_DC|bob", NOTICE_SEC + 1)
    eq(rejoin(srv, here, "cid")[0], head(FIVE, off=("bob",)))
    close_all(here)


def t_notice_game_end(srv):
    """Van ket thuc khi PLAYER_DC con bi hoan: hen gio bi huy, server khong dung vao van cu."""
    bots, roles = make_game(srv, FIVE)
    w, _, _, v, _ = five_roles(roles)
    t0 = spend_budget(srv, bots, v)
    drop_quiet(srv, bots, v)
    eq(reply(bots[w], "QUIT_GAME"), "OK|QUIT_GAME")
    here = others(bots, v, w)
    for b in here.values():
        until_eq(b, "EVT|ROOM_LEAVE|%s|DISCONNECTED" % v)
    read_until_time(here, t0 + NOTICE_SEC + 0.5 * SLOW)
    for b in here.values():
        eq(notices(b, v), ["DC", "BACK"] * BURST)
        eq(reply(b, "PING"), "OK|PING|PONG")
    close_all(bots)


for _t in (t_notice_late, t_notice_cancel, t_notice_resync, t_notice_game_end):
    _t.env = LONG_HOLD


# ---- RESYNC ----
def t_resync_seer(srv):
    bots, roles = make_game(srv, FIVE)
    w, s, _, v, _ = five_roles(roles)
    all_phase(bots, "NIGHT", 1)
    t0 = time.monotonic()
    saw = reply(bots[s], "SEE|" + w)
    eq(saw, "OK|SEE|%s|WOLF" % w)
    want = [head(FIVE), "EVT|ROLE|SEER|-", "EVT|RESYNC_INFO|1|" + saw[len("OK|"):]]
    first = check_block(rejoin(srv, bots, s), want, "NIGHT", 1)
    # nguoi khac dang rot thi la OFF; vao lai muon thi con it giay hon
    drop(bots, v)
    time.sleep(max(0, t0 + 0.6 * T["NIGHT"] * SCALE - time.monotonic()))
    want[0] = head(FIVE, off=(v,))
    late = check_block(rejoin(srv, others(bots, v), s), want, "NIGHT", 1)
    expect(late < first and late <= 0.4 * T["NIGHT"] * SCALE + 1, "giay %d -> %d" % (first, late))
    close_all(bots)


def t_resync_wolves(srv):
    bots, roles = make_game(srv, SEVEN)
    w, ws, s, _, _, _, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
    want = [head(SEVEN), "EVT|ROLE|WOLF|" + ws, "EVT|WOLF_VOTE|%s|%s" % (w, v)]
    check_block(rejoin(srv, bots, w), want, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + s), "OK|WOLF_VOTE|" + s)         # doi phieu
    eq(reply(bots[ws], "WOLF_VOTE|" + v), "OK|WOLF_VOTE|" + v)
    votes = {w: s, ws: v}
    want = [head(SEVEN), "EVT|ROLE|WOLFSEER|" + w]
    want += ["EVT|WOLF_VOTE|%s|%s" % (n, votes[n]) for n in SEVEN if n in votes]
    check_block(rejoin(srv, bots, ws), want, "NIGHT", 1)
    check_block(rejoin(srv, bots, v), [head(SEVEN), "EVT|ROLE|VILLAGER|-"], "NIGHT", 1)
    close_all(bots)


def night_done(bots, roles, victim):
    """Moi vai lam xong viec dem 1: can victim, bao ve Tien tri, soi."""
    w, ws, s, g, _, _, _ = seven_roles(roles)
    for n, line in ((w, "WOLF_VOTE|" + victim), (ws, "WOLF_VOTE|" + victim),
                    (g, "GUARD|" + s), (s, "SEE|" + victim), (ws, "WOLFSEER|" + s)):
        expect(reply(bots[n], line).startswith("OK|" + line), line)


def t_resync_witch(srv):
    bots, roles = make_game(srv, SEVEN)
    _, _, _, _, wi, _, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    night_done(bots, roles, v)
    info = until_pre(bots[wi], "EVT|WITCH_INFO|")
    eq(info, "EVT|WITCH_INFO|%s|1|1" % v)
    want = [head(SEVEN), "EVT|ROLE|WITCH|-", "EVT|RESYNC_INFO|1|" + info[len("EVT|"):],
            "EVT|POTIONS|1|1"]
    check_block(rejoin(srv, bots, wi), want, "WITCH", 1)
    eq(reply(bots[wi], "WITCH_SAVE"), "OK|WITCH_SAVE|" + v)     # van dung duoc binh
    want[-1] = "EVT|POTIONS|0|1"
    check_block(rejoin(srv, bots, wi), want, "WITCH", 1)
    all_phase(bots, "DISCUSS", 1)
    for b in bots.values():
        eq(seen(b, "EVT|DEATH|"), [])
    close_all(bots)


def t_resync_dead_focus(srv):
    bots, roles = make_game(srv, SEVEN)
    _, _, s, g, wi, h, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    night_done(bots, roles, v)
    until_pre(bots[wi], "EVT|WITCH_INFO|")
    eq(reply(bots[wi], "WITCH_SAVE"), "OK|WITCH_SAVE|" + v)
    eq(reply(bots[wi], "WITCH_POISON|" + h), "OK|WITCH_POISON|" + h)
    all_phase(bots, "HUNTER", 1)
    dead = {h: "HUNTER"}
    check_block(rejoin(srv, bots, h), [head(SEVEN, h, dead), "EVT|ROLE|HUNTER|-"], "HUNTER", 1)
    eq(reply(bots[h], "SHOOT|" + v), "OK|SHOOT|" + v)           # van ban duoc
    dead[v] = "VILLAGER"
    all_phase(bots, "DISCUSS", 1)
    check_block(rejoin(srv, bots, v), [head(SEVEN, "-", dead), "EVT|ROLE|VILLAGER|-"],
                "DISCUSS", 1)
    # Phu thuy het binh: van co dong POTIONS
    check_block(rejoin(srv, bots, wi), [head(SEVEN, "-", dead), "EVT|ROLE|WITCH|-",
                                        "EVT|RESYNC_INFO|1|WITCH_INFO|%s|1|1" % v,
                                        "EVT|POTIONS|0|0"], "DISCUSS", 1)
    all_phase(bots, "NOMINATE", 1)
    for n in SEVEN:
        if n not in dead:
            line = "NOMINATE_SKIP" if n == g else "NOMINATE|" + g   # khong tu bau minh
            eq(reply(bots[n], line), "OK|" + line)
    want = [head(SEVEN, g, dead), "EVT|ROLE|SEER|-",
            "EVT|RESYNC_INFO|1|SEE|%s|NOT_WOLF" % v]
    all_phase(bots, "DEFENSE", 1)
    check_block(rejoin(srv, bots, s), want, "DEFENSE", 1)
    all_phase(bots, "FINAL_VOTE", 1)
    check_block(rejoin(srv, bots, s), want, "FINAL_VOTE", 1)
    close_all(bots)


def check_block_roles(lines, me, roles, dead):
    """Moi ten vai trong khoi phai la vai cua minh, vai nguoi chet, hoac ket qua soi."""
    for l in lines:
        kind = l.split("|")[1]
        if kind == "PHASE":
            continue
        ok = {"RESYNC": set(dead.values()), "ROLE": {roles[me][0]},
              "RESYNC_INFO": {"SEER": {"WOLF"}, "WOLFSEER": {"WOLFSEER", "SEER"}}.get(
                  roles[me][0], set())}.get(kind, set())
        got = set(re.split(r"[|:,]", l)) & ROLE_NAMES
        expect(got <= ok, "%s (%s) thay vai trong %r" % (me, roles[me][0], l))


def t_resync_no_leak(srv):
    """Focus 5: dem 2, da co nguoi chet va tin rieng -> moi nguoi chi thay phan cua minh."""
    bots, roles = make_game(srv, SEVEN)
    w, ws, s, g, wi, _, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    night_done(bots, roles, v)
    until_pre(bots[wi], "EVT|WITCH_INFO|")
    eq(reply(bots[wi], "WITCH_SKIP"), "OK|WITCH_SKIP")
    all_phase(bots, "NOMINATE", 1)
    for n in SEVEN:
        if n != v:
            eq(reply(bots[n], "NOMINATE_SKIP"), "OK|NOMINATE_SKIP")
    all_phase(bots, "NIGHT", 2)
    eq(reply(bots[w], "WOLF_VOTE|" + g), "OK|WOLF_VOTE|" + g)
    eq(reply(bots[s], "SEE|" + ws), "OK|SEE|%s|WOLF" % ws)
    dead = {v: "VILLAGER"}
    vote = "EVT|WOLF_VOTE|%s|%s" % (w, g)
    extra = {w: [vote], ws: ["EVT|RESYNC_INFO|1|WOLFSEER|%s|SEER" % s, vote],
             s: ["EVT|RESYNC_INFO|1|SEE|%s|NOT_WOLF" % v, "EVT|RESYNC_INFO|2|SEE|%s|WOLF" % ws],
             wi: ["EVT|RESYNC_INFO|1|WITCH_INFO|%s|1|1" % v, "EVT|POTIONS|1|1"]}
    for n in SEVEN:
        got = rejoin(srv, bots, n)
        check_block(got, [head(SEVEN, "-", dead), role_line(roles, n)] + extra.get(n, []),
                    "NIGHT", 2)
        check_block_roles(got, n, roles, dead)
        eq(drain(bots[n], 0.03), [])
    close_all(bots)


def t_resync_old_votes(srv):
    """Phieu can dem truoc (muc tieu con song nho duoc cuu) khong duoc hien lai dem sau."""
    bots, roles = make_game(srv, SEVEN)
    w, ws, _, _, wi, _, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    night_done(bots, roles, v)
    until_pre(bots[wi], "EVT|WITCH_INFO|")
    eq(reply(bots[wi], "WITCH_SAVE"), "OK|WITCH_SAVE|" + v)
    all_phase(bots, "NOMINATE", 1)
    for n in SEVEN:
        eq(reply(bots[n], "NOMINATE_SKIP"), "OK|NOMINATE_SKIP")
    all_phase(bots, "NIGHT", 2)
    check_block(rejoin(srv, bots, w), [head(SEVEN), "EVT|ROLE|WOLF|" + ws], "NIGHT", 2)
    close_all(bots)


def t_resync_takeover(srv):
    bots, roles = make_game(srv, FIVE)
    all_phase(bots, "NIGHT", 1)
    old, bots["bob"] = bots["bob"], login(srv, "bob")
    check_block(block(bots["bob"]), [head(FIVE), role_line(roles, "bob")], "NIGHT", 1)
    until_pre(old, "EVT|KICKED|")
    for b in bots.values():
        drain(b, 0.1)
        eq(seen(b, "EVT|PLAYER_"), [])
        if b is not bots["bob"]:
            eq(seen(b, "EVT|RESYNC"), [])
    old.close()
    close_all(bots)


def t_no_resync(srv):
    def check(name):
        b = login(srv, name)
        drain(b, 0.2)
        eq(seen(b, "EVT|RESYNC"), [])
        return b
    check("ann").close()
    bots = room_with(srv, FIVE)
    old, bots["bob"] = bots["bob"], check("bob")               # phong WAITING
    eq(len(seen(bots["bob"], "EVT|ROOM_INFO|")), 1)
    old.close()
    eq(reply(bots["ann"], "START"), "OK|START")
    eq(reply(bots["bob"], "QUIT_GAME"), "OK|QUIT_GAME")
    bots["bob"].close()
    bots["bob"] = check("bob")
    close_all(bots)


def client_plays(srv, bots, p, role):
    """eve vao lai bang client that; bob dang rot."""
    buf = bytearray()

    def type_in(text):
        p.stdin.write(text.encode() + b"\n")
        p.stdin.flush()

    type_in("/login eve secret1")
    read_until(p, buf, r"EVT\|PHASE\|NIGHT\|1\|", 5)
    type_in("/status")
    read_until(p, buf, r"Pha NIGHT \(ngay 1\), con \d+ s\. Vai: %s\b.*"
                       r"Song: ann, bob \(mat ket noi\), cid, dan, eve\. Chet: -" % role, 5)
    back(srv, bots, "bob")
    read_until(p, buf, r"EVT\|PLAYER_BACK\|bob", 5)
    type_in("/status")
    read_until(p, buf, r"Song: ann, bob, cid, dan, eve\. Chet: -", 5)
    type_in("/exit")
    eq(p.wait(timeout=5 * SLOW), 0)


def t_client_resync(srv):
    bots, roles = make_game(srv, FIVE)
    all_phase(bots, "NIGHT", 1)
    drop(bots, "eve")
    del bots["eve"]
    drop(bots, "bob")
    p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(srv.port)], cwd=srv.cwd,
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    try:
        client_plays(srv, bots, p, roles["eve"][0])
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        p.stdin.close()
        p.stdout.close()
    close_all(bots)


TESTS = [t_back_in_time, t_flapping, t_everyone_gone, t_end_while_away, t_owner_away,
         t_logout_is_quit, t_phase_waits, t_vote_kept, t_reconnect_flood,
         t_reconnect_log_cap, t_notice_flood, t_notice_late, t_notice_cancel,
         t_notice_resync, t_notice_game_end, t_keepalive, t_resync_seer, t_resync_wolves,
         t_resync_witch, t_resync_dead_focus, t_resync_no_leak, t_resync_old_votes, t_resync_takeover,
         t_no_resync, t_client_resync]

if __name__ == "__main__":
    sys.exit(run_suite("test_resync", TESTS))
