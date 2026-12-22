#!/usr/bin/env python3
"""Test tich hop buoc 7: mat ket noi giua van thi giu cho T_RECONNECT giay.

Cach chay: python3 tests/test_resync.py bin/server
Dung lai bot va helper cua test_game_flow.py.
"""
import os
import sys
import time

from test_game_flow import (FIVE, SCALE, SEVEN, T, acc_rows, all_phase, close_all, count_log,
                            eq, five_roles, flood, login, make_game, rd, reply, run_suite,
                            seven_roles, until_eq, until_pre, wait_phase, who)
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
    t0 = time.monotonic()
    while rounds < 40 and time.monotonic() - t0 < T["DISCUSS"] * SCALE * 0.5:
        bots["bob"].close()
        until_eq(bots["ann"], "EVT|PLAYER_DC|bob")      # chac chan la ket noi lai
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
    for _ in range(850):
        bots[x].close()
        until_eq(bots["ann"], "EVT|PLAYER_DC|" + x)
        bots[x] = login(srv, x)
        until_eq(bots["ann"], "EVT|PLAYER_BACK|" + x)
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


TESTS = [t_back_in_time, t_flapping, t_everyone_gone, t_end_while_away, t_owner_away,
         t_logout_is_quit, t_phase_waits, t_vote_kept, t_reconnect_flood,
         t_reconnect_log_cap, t_keepalive]

if __name__ == "__main__":
    sys.exit(run_suite("test_resync", TESTS))
