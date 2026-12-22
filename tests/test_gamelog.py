#!/usr/bin/env python3
"""Test tich hop buoc 6: log tung van, gui file khi ket thuc, tat server giua van.

Cach chay: python3 tests/test_gamelog.py bin/server
Dung lai bot va helper cua test_game_flow.py; vai lay tu EVT|ROLE, khong gia dinh.
"""
import contextlib
import os
import re
import shutil
import subprocess
import sys

from test_game_flow import (ENV, FIVE, SEVEN, USERS, acc_rows, all_phase, check_no_leak,
                            close_all, count_log, drain, eq, five_roles, make_game,
                            reply, room_with, run_suite, send, seven_roles, start_game,
                            until_eq, until_pre, wait_phase, who, login)
from test_net import client_cmd, read_until
from wwtest import SLOW, Server, expect

DT = r"\d{4}-\d\d-\d\d \d\d:\d\d:\d\d"
SONG = " song (duoc bao ve hoac duoc cuu)"


# ---- doc log van ----
def log_path(srv, gid=1):
    return os.path.join(srv.cwd, "logs", "games", "game_%d.log" % gid)


def log_bytes(srv, gid=1):
    with open(log_path(srv, gid), "rb") as f:
        return f.read()


def raw_lines(srv, gid=1):
    data = log_bytes(srv, gid)
    expect(data.endswith(b"\n"), "log khong ket thuc bang xuong dong")
    return data.decode("ascii").split("\n")[:-1]


def events(srv, gid=1):
    """Phan than log (sau danh sach nguoi choi), moi dong bo '[HH:MM:SS] '."""
    out = []
    for l in raw_lines(srv, gid):
        m = re.match(r"\[\d\d:\d\d:\d\d\] (.*)$", l)
        if m:
            out.append(m.group(1))
    return out


def in_order(got, want):
    """Cac dong want co mat trong got, dung thu tu (co the xen dong khac)."""
    i = 0
    for w in want:
        expect(w in got[i:], "thieu hoac sai thu tu %r trong %r" % (w, got))
        i = got.index(w, i) + 1


@contextlib.contextmanager
def restarted(srv):
    """Dung srv roi chay server moi tren cung thu muc."""
    eq(srv.stop(), 0)
    new = Server(sys.argv[1], srv.cwd, ENV)
    try:
        yield new
        eq(new.stop(), 0)
    finally:
        new.kill()


# ---- kich ban ----
def night(bots, roles, bite, guard):
    """Dem 1 van 5 nguoi: Soi can bite, Bao ve chon guard, Tien tri soi Soi."""
    w, s, g, _, _ = five_roles(roles)
    all_phase(bots, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + bite), "OK|WOLF_VOTE|" + bite)
    eq(reply(bots[g], "GUARD|" + guard), "OK|GUARD|" + guard)
    eq(reply(bots[s], "SEE|" + w), "OK|SEE|%s|WOLF" % w)


def village_win(bots, roles):
    """v1 bi can, v2 roi van ban ngay, Soi bi treo -> VILLAGE. Doc toi ROOM_INFO."""
    w, s, g, v1, v2 = five_roles(roles)
    night(bots, roles, v1, s)
    all_phase(bots, "DISCUSS", 1)
    eq(reply(bots[v2], "QUIT_GAME"), "OK|QUIT_GAME")
    here = [n for n in FIVE if n != v2]
    all_phase(bots, "NOMINATE", 1, only=here)
    for a, t in ((w, s), (s, w), (g, w)):
        eq(reply(bots[a], "NOMINATE|" + t), "OK|NOMINATE|" + t)
    all_phase(bots, "FINAL_VOTE", 1, only=here)
    for n in (s, g):
        eq(reply(bots[n], "FINAL|HANG"), "OK|FINAL|HANG")
    for n in here:
        until_eq(bots[n], "EVT|GAME_END|VILLAGE")
        until_pre(bots[n], "EVT|ROOM_INFO|")
    return here


def wolf_quits(bots, roles):
    """Ket thuc van nhanh nhat: moi Soi roi van; tra nguoi con lai."""
    wolves = [n for n, (r, _) in roles.items() if r in ("WOLF", "WOLFSEER")]
    for w in wolves:
        eq(reply(bots[w], "QUIT_GAME"), "OK|QUIT_GAME")
    here = [n for n in bots if n not in wolves]
    for n in here:
        until_eq(bots[n], "EVT|GAME_END|VILLAGE")
        until_pre(bots[n], "EVT|ROOM_INFO|")
    return here


def result_rows(bot):
    """Dong ket qua trong log tuong ung cac EVT|GAME_RESULT bot da nhan."""
    rows = [l.split("|")[2:] for l in bot.hist if l.startswith("EVT|GAME_RESULT|")]
    return ["  %s %s %s %s -> %s" % tuple(r) for r in rows]


# ---- test ----
def t_log_full_game(srv):
    """So ca file: dau, tung dong hanh dong/ket qua dung thu tu, ket qua va diem."""
    bots, roles = make_game(srv, FIVE)
    w, s, g, v1, v2 = five_roles(roles)
    ports = {n: b.sock.getsockname()[1] for n, b in bots.items()}
    all_phase(bots, "NIGHT", 1)
    for t in (v2, v2, v1, v1):      # doi phieu thi ghi, lap lai muc tieu cu thi khong
        eq(reply(bots[w], "WOLF_VOTE|" + t), "OK|WOLF_VOTE|" + t)
    eq(reply(bots[w], "CHAT|bi mat"), "OK|CHAT")
    eq(reply(bots[g], "GUARD|" + v1), "OK|GUARD|" + v1)
    eq(reply(bots[s], "SEE|" + w), "OK|SEE|%s|WOLF" % w)
    all_phase(bots, "NOMINATE", 1)
    tg = {n: (v1 if n == w else w) for n in FIVE}
    tg[v2] = "-"
    for n in FIVE:
        line = "NOMINATE_SKIP" if n == v2 else "NOMINATE|" + tg[n]
        eq(reply(bots[n], line), "OK|" + line)
    all_phase(bots, "FINAL_VOTE", 1)
    voters = [n for n in FIVE if n != w]
    fv = {n: "SPARE" if n == v2 else "HANG" for n in voters}
    for n in voters:
        eq(reply(bots[n], "FINAL|" + fv[n]), "OK|FINAL|" + fv[n])
    for b in bots.values():
        until_pre(b, "EVT|ROOM_INFO|")

    raw = raw_lines(srv)
    expect(re.match(r"=== VAN 1 \| phong 1 \| bat dau %s ===$" % DT, raw[0]), raw[0])
    eq(raw[1], "BO VAI: WOLFSEER=ON SEER=ON GUARD=ON WITCH=ON HUNTER=ON ELDER=ON IDIOT=ON")
    eq(raw[2], "NGUOI CHOI (5):")
    eq(raw[3:8], ["  %s 127.0.0.1:%d %s" % (n, ports[n], roles[n][0]) for n in FIVE])
    want = ["--- DEM 1: NIGHT ---", "%s (WOLF) chon can %s" % (w, v2),
            "%s (WOLF) chon can %s" % (w, v1), "%s (GUARD) bao ve %s" % (g, v1),
            "%s (SEER) soi %s: WOLF" % (s, w), "KET QUA CAN: " + v1, v1 + SONG,
            "--- NGAY 1: DAY_ANNOUNCE ---", "--- NGAY 1: DISCUSS ---",
            "--- NGAY 1: NOMINATE ---"]
    want += [n + (" bo phieu trang" if n == v2 else " de cu " + tg[n]) for n in FIVE]
    want += ["KET QUA DE CU: %s | %s" % (w, ",".join("%s:%s" % (n, tg[n]) for n in FIVE)),
             "--- NGAY 1: DEFENSE ---", "--- NGAY 1: FINAL_VOTE ---"]
    want += ["%s bo phieu %s" % (n, fv[n]) for n in voters]
    want += ["KET QUA TREO: %s | TREO 3 THA 1 | HANGED | %s"
             % (w, ",".join("%s:%s" % (n, fv[n]) for n in voters)), "CHET: %s (WOLF) HANGED" % w]
    eq(events(srv), want)
    tail = raw[8 + len(want):]
    expect(re.match(r"=== KET THUC %s \| THANG: VILLAGE ===$" % DT, tail[0]), tail[0])
    eq(tail[1:], result_rows(bots["ann"]))
    eq(len(tail), 6)
    expect("  %s SEER WIN +3 -> 3" % s in tail, tail)
    check_no_leak(bots, roles)
    close_all(bots)


def t_log_witch_hunter(srv):
    bots, roles = make_game(srv, SEVEN)
    w, ws, s, g, wi, h, v = seven_roles(roles)
    all_phase(bots, "NIGHT", 1)
    for n, line in ((w, "WOLF_VOTE|" + v), (ws, "WOLF_VOTE|" + v), (g, "GUARD|" + s),
                    (s, "SEE|" + g), (ws, "WOLFSEER|" + s)):
        expect(reply(bots[n], line).startswith("OK|" + line), line)
    wait_phase(bots[wi], "WITCH", 1, 3.0)
    eq(reply(bots[wi], "WITCH_SAVE"), "OK|WITCH_SAVE|" + v)
    eq(reply(bots[wi], "WITCH_POISON|" + h), "OK|WITCH_POISON|" + h)
    wait_phase(bots[h], "HUNTER", 1, 3.0)
    eq(reply(bots[h], "SHOOT|" + w), "OK|SHOOT|" + w)
    until_eq(bots[wi], "EVT|DEATH|%s|WOLF|SHOT" % w)
    eq(events(srv), [       # doc giua van: moi dong da fflush
        "--- DEM 1: NIGHT ---", "%s (WOLF) chon can %s" % (w, v),
        "%s (WOLFSEER) chon can %s" % (ws, v), "%s (GUARD) bao ve %s" % (g, s),
        "%s (SEER) soi %s: NOT_WOLF" % (s, g), "%s (WOLFSEER) soi %s: SEER" % (ws, s),
        "KET QUA CAN: " + v, "--- DEM 1: WITCH ---", "%s (WITCH) cuu %s" % (wi, v),
        "%s (WITCH) dau doc %s" % (wi, h), v + SONG, "CHET: %s (HUNTER) POISONED" % h,
        "--- NGAY 1: DAY_ANNOUNCE ---", "--- THO SAN: %s ---" % h,
        "%s (HUNTER) ban %s" % (h, w), "CHET: %s (WOLF) SHOT" % w,
        "--- NGAY 1: DISCUSS ---"])
    close_all(bots)


def t_log_elder_and_bitten(srv):
    """Van 9 nguoi: dem 1 Gia lang mat 1 mang; dem 2 bi can chet (BITTEN)."""
    nine = list(USERS[:9])
    bots, roles = make_game(srv, nine)
    one = {r: who(roles, r)[0] for r in ("WOLF", "WOLFSEER", "SEER", "GUARD", "WITCH", "ELDER")}
    w, ws, s, g, wi, e = (one[r] for r in ("WOLF", "WOLFSEER", "SEER", "GUARD", "WITCH", "ELDER"))
    for d in (1, 2):
        all_phase(bots, "NIGHT", d, 15.0)
        other = s if d == 1 else wi
        for n, line in ((w, "WOLF_VOTE|" + e), (ws, "WOLF_VOTE|" + e), (g, "GUARD|" + other),
                        (s, "SEE|" + w), (ws, "WOLFSEER|" + g)):
            expect(reply(bots[n], line).startswith("OK|" + line), line)
        wait_phase(bots[wi], "WITCH", d, 3.0)
        eq(reply(bots[wi], "WITCH_SKIP"), "OK|WITCH_SKIP")
        wait_phase(bots[wi], "DISCUSS", d, 3.0)
    ev = events(srv)
    in_order(ev, ["%s (WOLFSEER) soi %s: NOT_SEER" % (ws, g), "KET QUA CAN: " + e,
                  "--- DEM 1: WITCH ---", wi + " (WITCH) bo qua",
                  "Gia lang %s mat 1 mang" % e, "--- NGAY 1: DAY_ANNOUNCE ---",
                  "KET QUA DE CU: - | ", "--- DEM 2: NIGHT ---", "KET QUA CAN: " + e,
                  "CHET: %s (ELDER) BITTEN" % e, "--- NGAY 2: DAY_ANNOUNCE ---"])
    expect(e + SONG not in ev, "ghi hai ket qua cho Gia lang")
    # cung phieu nhu dem truoc van ghi o dem moi
    eq(ev.count("%s (WOLF) chon can %s" % (w, e)), 2)
    close_all(bots)


def t_file_to_all(srv):
    bots, roles = make_game(srv, FIVE)
    here = village_win(bots, roles)
    disk = log_bytes(srv)
    for n in here:
        h = bots[n].hist
        i = h.index("EVT|GAME_END|VILLAGE")
        expect(all(l.startswith("EVT|GAME_RESULT|") for l in h[i + 1:i + 6]), h[i:])
        eq(h[i + 6:i + 8], ["EVT|FILE_BEGIN|game_1.log|%d" % len(disk), "EVT|FILE_END|game_1.log"])
        expect(h[i + 8].startswith("EVT|ROOM_INFO|"), h[i:])
        expect(bots[n].files == {"game_1.log": disk}, n + ": file khac file tren dia")
        eq(reply(bots[n], "PING"), "OK|PING|PONG")
    quitter = [n for n in FIVE if n not in here][0]
    drain(bots[quitter], 0.3)
    expect(not any("FILE_" in l or "GAME_RESULT" in l for l in bots[quitter].hist),
           "nguoi roi van nhan file: %r" % bots[quitter].hist)
    check_no_leak(bots, roles)
    close_all(bots)


def t_quit_winner_loses(srv):
    bots, roles = make_game(srv, FIVE)
    here = village_win(bots, roles)
    q = [n for n in FIVE if n not in here][0]
    expect("EVT|GAME_RESULT|%s|VILLAGER|LOSE|0|0" % q in bots[here[0]].hist, "GAME_RESULT")
    raw = raw_lines(srv)
    expect("  %s VILLAGER LOSE 0 -> 0" % q in raw, raw)
    in_order(events(srv), ["--- NGAY 1: DISCUSS ---", q + " roi van",
                           "CHET: %s (VILLAGER) QUIT" % q, "--- NGAY 1: NOMINATE ---"])
    eq(reply(bots[q], "PROFILE"), "OK|PROFILE|%s|0|0|1|1" % q)
    close_all(bots)


def t_void_vote(srv):
    bots, roles = make_game(srv, FIVE)
    w, s, g, v1, v2 = five_roles(roles)
    all_phase(bots, "NOMINATE", 1)          # dem 1 khong ai hanh dong
    eq(reply(bots[s], "NOMINATE|" + v2), "OK|NOMINATE|" + v2)
    eq(reply(bots[v2], "QUIT_GAME"), "OK|QUIT_GAME")
    left = [n for n in FIVE if n != v2]
    for n in left:
        if n != s:
            eq(reply(bots[n], "NOMINATE_SKIP"), "OK|NOMINATE_SKIP")
    votes = ",".join("%s:%s" % (n, v2 if n == s else "-") for n in left)
    until_eq(bots[w], "EVT|NOMINATE_RESULT|-|" + votes)     # EVT giu nguyen dinh dang
    in_order(events(srv), ["--- DEM 1: NIGHT ---", "KET QUA CAN: -", "%s de cu %s" % (s, v2),
                           v2 + " roi van", "KET QUA DE CU: - | "
                           + votes.replace("%s:%s" % (s, v2), "%s:%s(huy)" % (s, v2)),
                           "--- DEM 2: NIGHT ---"])
    close_all(bots)


def history(bot):
    """HISTORY cua bot -> list muc [id, end, winner, vai, WIN/LOSE, diem(int)]."""
    p = reply(bot, "HISTORY").split("|", 3)
    eq(p[:2], ["OK", "HISTORY"])
    rows = [e.split(":") for e in p[3].split(",")] if p[3] else []
    eq(int(p[2]), len(rows))
    for r in rows:
        eq(len(r), 6)
        expect(r[5] != "+0", "diem 0 in thanh +0: %r" % r)
        r[5] = int(r[5])
    return rows


def game_results(bot):
    """{ten: (vai, WIN/LOSE, diem)} tu cac EVT|GAME_RESULT bot da nhan."""
    out = {}
    for l in bot.hist:
        if l.startswith("EVT|GAME_RESULT|"):
            p = l.split("|")
            out[p[2]] = (p[3], p[4], int(p[5]))
    return out


def two_games(srv):
    """Van 1: Soi roi van; van 2 (phong 2): choi toi khi treo Soi. Tra 2 bang ket qua."""
    bots, roles = make_game(srv, FIVE)
    here = wolf_quits(bots, roles)
    first = game_results(bots[here[0]])
    close_all(bots)
    bots = room_with(srv, FIVE, 2)
    here = village_win(bots, start_game(srv, bots))
    second = game_results(bots[here[0]])
    close_all(bots)
    return first, second


def check_history(srv, first, second):
    bots = {n: login(srv, n) for n in FIVE + ["fay"]}
    eq(history(bots["fay"]), [])
    for n in FIVE:
        rows = history(bots[n])
        eq([r[0] for r in rows], ["2", "1"])
        for r, res in zip(rows, (second, first)):
            expect(r[1].isdigit() and int(r[1]) > 0, r)
            eq((r[2], tuple(r[3:6])), ("VILLAGE", res[n]))
    close_all(bots)


def t_history(srv):
    b = login(srv, "ann")
    eq(reply(b, "HISTORY"), "OK|HISTORY|0|")
    b.close()
    first, second = two_games(srv)
    eq(sorted(first), FIVE)
    with open(os.path.join(srv.cwd, "logs", "games", "index.txt"), encoding="ascii") as f:
        index = f.read()
    expect(":LOSE:0" in index and "+0" not in index, "index.txt: %r" % index)
    check_history(srv, first, second)
    with restarted(srv) as srv2:
        check_history(srv2, first, second)
        bots, roles = make_game(srv2, FIVE)      # van 3 bi huy: khong vao lich su
        all_phase(bots, "NIGHT", 1)
        eq(srv2.stop(), 0)
        close_all(bots)
        with restarted(srv2) as srv3:
            check_history(srv3, first, second)


def t_log_nominee_left(srv):
    """Nguoi len gian roi van giua FINAL_VOTE: dong KET QUA TREO ghi ro."""
    bots, roles = make_game(srv, FIVE)
    w, s, g, v1, v2 = five_roles(roles)
    all_phase(bots, "NOMINATE", 1)
    for n in FIVE:
        t = w if n == v2 else v2
        eq(reply(bots[n], "NOMINATE|" + t), "OK|NOMINATE|" + t)
    all_phase(bots, "FINAL_VOTE", 1)
    eq(reply(bots[w], "FINAL|HANG"), "OK|FINAL|HANG")
    eq(reply(bots[v2], "QUIT_GAME"), "OK|QUIT_GAME")
    wait_phase(bots[w], "NIGHT", 2)
    in_order(events(srv), ["--- NGAY 1: FINAL_VOTE ---", v2 + " roi van",
                           "CHET: %s (VILLAGER) QUIT" % v2,
                           "KET QUA TREO: %s | TREO 1 THA 0 | SPARED | %s:HANG | da roi van"
                           % (v2, w), "--- DEM 2: NIGHT ---"])
    close_all(bots)


def t_restart_keeps_logs(srv):
    bots, roles = make_game(srv, FIVE)
    wolf_quits(bots, roles)
    close_all(bots)
    old = log_bytes(srv)
    with restarted(srv) as srv2:
        bots, roles = make_game(srv2, FIVE)
        expect("EVT|GAME_START|2|5|" + ",".join(FIVE) in bots["ann"].hist, "ma van khong phai 2")
        here = wolf_quits(bots, roles)
        eq(list(bots[here[0]].files), ["game_2.log"])
        expect(raw_lines(srv2, 2)[0].startswith("=== VAN 2 | "), "dau log van 2")
        close_all(bots)
        expect(log_bytes(srv2) == old, "game_1.log bi doi")


def t_shutdown_mid_game(srv):
    bots, roles = make_game(srv, FIVE)
    w, _, _, v1, _ = five_roles(roles)
    all_phase(bots, "NIGHT", 1)
    eq(reply(bots[w], "WOLF_VOTE|" + v1), "OK|WOLF_VOTE|" + v1)
    before = acc_rows(srv)
    eq(srv.stop(), 0)
    eq(acc_rows(srv), before)
    for n, b in bots.items():
        drain(b, 0.5)
        expect(not any(l.startswith(("EVT|DEATH|", "EVT|GAME_END|", "EVT|FILE_"))
                       for l in b.hist), "%s nhan %r" % (n, b.hist))
    eq(events(srv)[-1], "VAN BI HUY: server dung")
    expect(not any("CHET" in l or "roi van" in l or "KET THUC" in l for l in raw_lines(srv)),
           raw_lines(srv))
    eq(count_log(srv, r"GAME_ABORT room=1 game=1"), 1)
    eq(count_log(srv, "QUIT_GAME|GAME_END"), 0)
    close_all(bots)


def t_no_log_dir(srv):
    """logs/games la file thuong: van van choi binh thuong, chi khong co log."""
    path = os.path.join(srv.cwd, "logs", "games")
    eq(srv.stop(), 0)
    shutil.rmtree(path, ignore_errors=True)
    with open(path, "w", encoding="ascii") as f:
        f.write("x")
    with restarted(srv) as srv2:
        bots, roles = make_game(srv2, FIVE)
        here = wolf_quits(bots, roles)
        for n in here:
            eq(sum(l.startswith("EVT|GAME_RESULT|") for l in bots[n].hist), 5)
            expect(not any(l.startswith("EVT|FILE_") for l in bots[n].hist), n + " nhan FILE_")
        expect(count_log(srv2, r"ERROR .*log van 1\b") == 1, "can 1 dong ERROR log van 1")
        expect(count_log(srv2, r"ERROR .*lich su van 1\b") == 1, "can 1 dong ERROR lich su")
        close_all(bots)


def client_game(srv, bots, p, buf):
    """eve choi bang client that; ket thuc van sao cho eve khong phai roi van."""
    def type_in(text):
        p.stdin.write(text.encode() + b"\n")
        p.stdin.flush()

    type_in("/login eve secret1")
    read_until(p, buf, r"OK\|LOGIN\|eve", 5)
    type_in("/join 1")
    until_eq(bots["ann"], "EVT|JOIN_REQ|eve")
    eq(reply(bots["ann"], "JOIN_ACCEPT|eve"), "OK|JOIN_ACCEPT|eve")
    roles = start_game(srv, bots)
    wolf = who(roles, "WOLF")
    # client la Soi: 3 bot roi van -> 1 Soi / 1 nguoi -> WOLVES
    for n in wolf or ["ann", "bob", "cid"]:
        eq(reply(bots[n], "QUIT_GAME"), "OK|QUIT_GAME")
    read_until(p, buf, r"Da luu log van vao \S*game_1\.log", 5)
    read_until(p, buf, r"EVT\|ROOM_INFO\|.*WAITING", 5)
    type_in("/exit")
    eq(p.wait(timeout=5 * SLOW), 0)


def t_client_saves(srv):
    bots = room_with(srv, FIVE[:4])
    cwd = os.path.join(srv.cwd, "client")
    os.mkdir(cwd)
    p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(srv.port)], cwd=cwd,
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT)
    try:
        client_game(srv, bots, p, bytearray())
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
        p.stdin.close()
        p.stdout.close()
    eq(os.listdir(os.path.join(cwd, "downloads")), ["game_1.log"])
    with open(os.path.join(cwd, "downloads", "game_1.log"), "rb") as f:
        expect(f.read() == log_bytes(srv), "file client luu khac file cua server")
    close_all(bots)


def t_log_too_big(srv):
    """Log khong vua hang doi ra: khong gui file, nhung khong ai bi ngat, van du ket qua."""
    bots, roles = make_game(srv, FIVE)
    all_phase(bots, "NIGHT", 1)
    with open(log_path(srv), "r+b") as f:    # server ghi o vi tri cua no, kich thuoc van giu
        f.truncate(300 * 1024)
    here = wolf_quits(bots, roles)
    for n in here:
        eq(sum(l.startswith("EVT|GAME_RESULT|") for l in bots[n].hist), 5)
        expect(not any(l.startswith("EVT|FILE_") for l in bots[n].hist), n + " nhan FILE_")
        eq(reply(bots[n], "PING"), "OK|PING|PONG")
    eq(count_log(srv, r"ERROR log van 1 qua dai"), 1)
    eq(count_log(srv, "ERROR"), 1)
    eq(count_log(srv, "DROP_SLOW"), 0)
    close_all(bots)


TESTS = [t_log_full_game, t_log_witch_hunter, t_log_elder_and_bitten, t_file_to_all,
         t_quit_winner_loses, t_void_vote, t_restart_keeps_logs, t_shutdown_mid_game,
         t_no_log_dir, t_client_saves, t_history, t_log_nominee_left, t_log_too_big]

if __name__ == "__main__":
    sys.exit(run_suite("test_gamelog", TESTS))
