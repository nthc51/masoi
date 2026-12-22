#!/usr/bin/env python3
"""Test tich hop buoc 8: hanh trinh tron ven bang client that, nhieu van ngau nhien
dong nguoi, nguoi khong doc giua van, khoi dong lai server, PROTOCOL.md va README.md
khop code.

Cach chay: python3 tests/test_e2e.py bin/server
Van ngau nhien in seed ra dau; chay lai dung seed do: WW_E2E_SEED=<seed>.
Ket qua mong doi tinh tu dac ta muc 6, khong chep tu server.
"""
import os
import random
import re
import socket
import subprocess
import sys
import time
from collections import Counter
from types import SimpleNamespace

from test_game_flow import (FIVE, SCALE, T, USERS, WOLFISH, acc_rows, all_phase,
                            check_no_leak, close_all, count_log, eq, five_roles, invite_in,
                            login, make_game, phase_of, rd, reply, room_with, run_suite, send,
                            start_game, until, until_eq, until_pre, who)
from test_gamelog import events, log_bytes, raw_lines, restarted, wolf_quits
from test_net import client_cmd, read_until, strip_ansi
from test_resync import check_block_roles
from wwtest import SLOW, Bot, expect

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")


# ---- luat (muc 6), viet doc lap voi server ----
def spec_roles(n):
    """Bang 6.1 khi bat het vai: vai -> so nguoi."""
    wolves = {5: 1, 6: 1, 7: 2, 8: 2, 9: 2, 10: 3, 11: 3, 12: 3}[n]
    want = Counter({"WOLF": wolves})
    if wolves >= 2:
        want = Counter({"WOLF": wolves - 1, "WOLFSEER": 1})
    for least, role in ((5, "SEER"), (5, "GUARD"), (6, "WITCH"), (7, "HUNTER"), (8, "IDIOT"),
                        (9, "ELDER")):
        if n >= least:
            want[role] = 1
    want["VILLAGER"] = n - sum(want.values())
    return +want


def spec_winner(alive, role):
    """Muc 6.6 dieu kien 2 va 3; None = chua ai thang."""
    wolves = sum(role[n] in WOLFISH for n in alive)
    if wolves == 0:
        return "VILLAGE"
    return "WOLVES" if wolves >= len(alive) - wolves else None


def spec_wins(role, winner, quit_):
    """Muc 6.7, 6.8: nguoi roi van luon thua; Ke ngoc chi thang mot minh."""
    if quit_:
        return False
    if role == "IDIOT":
        return winner == "IDIOT"
    return winner == ("WOLVES" if role in WOLFISH else "VILLAGE")


def spec_row(row, won):
    """(diem, thang, thua, so van) sau 1 van."""
    score, wins, losses, games = row
    return (score + 3 if won else max(0, score - 1), wins + won, losses + (not won), games + 1)


def top(votes):
    """Nguoi nhieu phieu nhat; '-' neu hoa hoac khong co phieu."""
    cnt = Counter(votes).most_common(2)
    if not cnt or (len(cnt) == 2 and cnt[0][1] == cnt[1][1]):
        return "-"
    return cnt[0][0]


class Referee:
    """Choi lai van tu cac dong hanh dong trong log theo muc 6, so moi ket qua server ghi
    (bi can, len gian, treo, nguoi chet, luc ket thuc). Sai o dau bao o do."""

    PHASE = re.compile(r"--- (?:DEM|NGAY) (\d+): ([A-Z_]+) ---$|--- THO SAN: (\w+) ---$")
    WON_BEFORE = ("NIGHT", "WITCH", "DISCUSS", "NOMINATE", "DEFENSE", "FINAL_VOTE")

    def __init__(self, role):
        self.role, self.alive, self.quit = role, set(role), set()
        self.elder_lives = 2
        self.day, self.phase = 0, "ROLE_REVEAL"
        self.trace = [(("ROLE_REVEAL", 0), frozenset())]    # (pha, ngay) -> da chet luc vao
        self.deaths = []            # (ten, nguyen nhan) theo thu tu
        self.died = {}              # chet trong lan doi pha dang xet
        self.winner = None
        self.hunter = None          # Tho san da chet, dang cho ban
        self.after_hunter = self.left_now = None    # left_now: co nguoi roi van trong pha nay
        self.new_votes()

    def new_votes(self):
        self.vote, self.guard, self.saved, self.poison, self.bite = {}, None, None, None, "-"
        self.nom, self.final, self.nominee, self.hanged, self.shot = {}, {}, "-", False, None

    def valid(self, votes):
        return [t for a, t in votes.items() if a in self.alive and t in self.alive]

    def expected_deaths(self, now):
        if now == "DAY_ANNOUNCE":
            out = {}
            b = self.bite
            if b in self.alive and b not in (self.guard, self.saved, self.poison):
                if self.role[b] == "ELDER" and self.elder_lives == 2:
                    self.elder_lives = 1
                else:
                    out[b] = "BITTEN"
            if self.poison in self.alive:
                out[self.poison] = "POISONED"
            return out
        if self.phase == "FINAL_VOTE" and self.hanged:
            return {self.nominee: "HANGED"}
        if self.phase == "HUNTER" and self.shot in self.alive:
            return {self.shot: "SHOT"}
        return {}

    def settle(self, now):
        """Het pha self.phase, sang pha now."""
        eq(self.died, self.expected_deaths(now))
        self.alive -= set(self.died)
        self.hunter = next((n for n in self.died if self.role[n] == "HUNTER"), self.hunter)
        if "HANGED" in self.died.values() and self.role[self.nominee] == "IDIOT":
            self.winner = "IDIOT"
        self.died = {}

    def next_phase(self):
        """Muc 6.2: pha phai toi sau self.phase neu van chua ket thuc."""
        witch = any(self.role[n] == "WITCH" for n in self.alive)
        return {"ROLE_REVEAL": "NIGHT",
                "NIGHT": "WITCH" if witch else "DAY_ANNOUNCE",
                "WITCH": "DAY_ANNOUNCE",
                "DAY_ANNOUNCE": "HUNTER" if self.hunter else "DISCUSS",
                "HUNTER": self.after_hunter,
                "DISCUSS": "NOMINATE",
                "NOMINATE": "NIGHT" if self.nominee == "-" else "DEFENSE",
                "DEFENSE": "FINAL_VOTE" if self.nominee in self.alive else "NIGHT",
                "FINAL_VOTE": "HUNTER" if self.hunter else "NIGHT"}[self.phase]

    def finish(self):
        """Van chi ket thuc sau khi co nguoi chet, va Tho san cho ban phai duoc ban truoc."""
        self.settle("ENDED")
        expect(self.phase in ("DAY_ANNOUNCE", "HUNTER", "FINAL_VOTE") or self.left_now,
               "van ket thuc ngay sau " + self.phase)
        expect(self.phase == "HUNTER" or not self.hunter, "ket thuc ma bo qua pha HUNTER")
        self.trace.append((("ENDED", self.day), frozenset(self.role) - self.alive))
        return self.winner or spec_winner(self.alive, self.role)

    def enter(self, now, day):
        self.settle(now)
        eq(("sau " + self.phase, now, day),
           ("sau " + self.phase, self.next_phase(), self.day + (now == "NIGHT")))
        if now == "HUNTER":
            self.after_hunter = "DISCUSS" if self.phase == "DAY_ANNOUNCE" else "NIGHT"
        elif self.phase == "HUNTER":
            self.hunter = None
        self.left_now = None
        expect(self.winner is None, "van chay tiep sau khi treo Ke ngoc")
        if now in self.WON_BEFORE:
            expect(spec_winner(self.alive, self.role) is None,
                   "ngay %d vao %s khi da co ben thang" % (day, now))
        if now == "NIGHT":
            self.new_votes()
        self.day, self.phase = day, now
        self.trace.append(((now, day), frozenset(self.role) - self.alive))

    def action(self, l):
        """Dong hanh dong; tra True neu dung la hanh dong."""
        for pat, name in ((r"(\w+) \(WOLF(?:SEER)?\) chon can (\w+)$", "vote"),
                          (r"(\w+) de cu (\w+)$", "nom"),
                          (r"(\w+) bo phieu (HANG|SPARE)$", "final")):
            m = re.match(pat, l)
            if m:
                getattr(self, name)[m.group(1)] = m.group(2)
                return True
        for pat, name in ((r"\w+ \(GUARD\) bao ve (\w+)$", "guard"),
                          (r"\w+ \(WITCH\) cuu (\w+)$", "saved"),
                          (r"\w+ \(WITCH\) dau doc (\w+)$", "poison"),
                          (r"\w+ \(HUNTER\) ban (\w+)$", "shot")):
            m = re.match(pat, l)
            if m:
                setattr(self, name, m.group(1))
                return True
        m = re.match(r"\w+ \((SEER|WOLFSEER)\) soi (\w+): (\w+)$", l)
        if m:
            hit = self.role[m.group(2)] in (WOLFISH if m.group(1) == "SEER" else ("SEER",))
            word = "WOLF" if m.group(1) == "SEER" else "SEER"
            eq(m.group(3), word if hit else "NOT_" + word)
        return bool(m) or l.endswith((" (WITCH) bo qua", " bo phieu trang"))

    def result(self, l):
        """Dong ket qua server tinh: so voi luat."""
        p = l.split(": ", 1)
        if l.startswith("KET QUA CAN: "):
            self.bite = top(self.valid(self.vote))
            eq(p[1], self.bite)
        elif l.startswith("KET QUA DE CU: "):
            self.nominee = top(self.valid(self.nom))
            eq(p[1].split(" | ")[0], self.nominee)
        elif l.startswith("KET QUA TREO: "):
            f = p[1].split(" | ")
            cnt = Counter(v for a, v in self.final.items() if a in self.alive)
            self.hanged = self.nominee in self.alive and cnt["HANG"] > cnt["SPARE"]
            eq(f[:3], [self.nominee, "TREO %d THA %d" % (cnt["HANG"], cnt["SPARE"]),
                       "HANGED" if self.hanged else "SPARED"])

    def run(self, lines):
        """Ca than log; tra ben thang theo luat."""
        for l in lines:
            m = self.PHASE.match(l)
            d = re.match(r"CHET: (\w+) \((\w+)\) (\w+)$", l)
            if m:
                self.enter(m.group(2) or "HUNTER", int(m.group(1) or self.day))
            elif d:
                name, role, cause = d.groups()
                expect(name in self.alive and name not in self.died, "chet hai lan: " + l)
                eq(role, self.role[name])
                self.deaths.append((name, cause))
                if cause == "QUIT":
                    self.alive.discard(name)
                else:
                    self.died[name] = cause
            elif re.match(r"\w+ roi van$", l):     # khac duoi "| da roi van" cua KET QUA TREO
                self.left_now = l.split(" ")[0]
                self.quit.add(self.left_now)
                if self.left_now == self.hunter:
                    self.hunter = None      # roi van thi khong duoc ban
            elif not self.action(l):
                self.result(l)
        return self.finish()


# ---- van ngau nhien ----
# Pha rat ngan: 6 van trong khoang mot phut. Moi lenh deu cho phan hoi nen bot van kip.
RAND_SCALE = 0.01 * SLOW
RAND_HOLD = 90 * RAND_SCALE
GAME_LIMIT = 90             # giay * SLOW
SIZES = (5, 7, 8, 9, 10, 12)
STATS = Counter()
# It nhat bay nhieu trong ca 6 van (thuc te gap vai lan); viec hiem hon chi in thong ke.
LEAST = {"SEE": 2, "GUARD": 2, "WOLF_VOTE": 8, "FINAL": 10, "DROP": 5, "BACK": 5}


class RandomGame:
    """Mot van: moi pha doi moi bot co mat toi dung pha do, rut ke hoach theo thu tu ghe
    tu mot rng (nen quyet dinh khong phu thuoc thu tu goi tin), roi lam lan luot."""

    def __init__(self, srv, bots, names, owner, rng, gid):
        self.srv, self.bots, self.names, self.rng, self.gid = srv, bots, names, rng, gid
        self.here, self.away, self.quit = set(names), {}, set()
        self.dead, self.order = set(), []
        self.must_end = False       # dong PHASE ke tiep phai la ENDED
        self.over = False           # server da xong van, bot co the con vai pha chua doc
        self.nominee = self.bite = self.hunter = self.guard = self.guard_prev = None
        self.used = set()
        self.before = acc_rows(srv)
        self.timeouts = {n: self.timeout_count(n) for n in names}
        self.segs = []              # (ten, bot, vi tri dong dau trong hist)
        for n in names:
            b = bots[n]
            b.pos, b.key, b.dead, b.won = len(b.hist), None, set(), False
            self.segs.append((n, b, b.pos))
        self.roles = start_game(srv, {n: bots[n] for n in names}, owner)
        self.role = {n: r for n, (r, _) in self.roles.items()}

    def timeout_count(self, name):
        return count_log(self.srv, r"\[%s\] QUIT_GAME .*via=RECONNECT_TIMEOUT" % name)

    # -- doc --
    def note(self, b, l):
        """b.dead, b.won: theo dung thu tu dong cua bot do (self.dead gop moi bot)."""
        p = l.split("|")
        kind = p[1] if p[0] == "EVT" else ""
        if kind == "DEATH":
            b.dead.add(p[2])
            b.won = b.won or p[3:5] == ["IDIOT", "HANGED"]
        elif kind == "NOMINATE_RESULT":
            self.nominee = p[2]
        elif kind == "WITCH_INFO":
            self.bite = p[2]
        elif kind == "RESYNC_INFO" and p[3] == "WITCH_INFO":
            self.bite = p[4]        # dong moi nhat den sau cung
        elif kind == "HUNTER_TURN":
            self.hunter = p[2]
        elif kind == "RESYNC":
            b.dead |= {r.split(":")[0] for r in p[5].split(",") if ":DEAD:" in r}
        self.dead |= b.dead

    def scan(self, b, pre, timeout=5.0):
        """Dong ke tiep (ke ca dong da doc luc cho phan hoi) bat dau bang pre."""
        deadline = time.monotonic() + timeout * SLOW
        while True:
            while b.pos < len(b.hist):
                l = b.hist[b.pos]
                b.pos += 1
                self.note(b, l)
                if l.startswith(pre):
                    return l
            left = (deadline - time.monotonic()) / SLOW
            expect(left > 0 and rd(b, left) is not None, "het gio cho %r" % pre)

    def sync(self):
        """Moi bot co mat doc toi pha ke tiep. Bot vua vao lai co the da o pha sau."""
        prev = self.order[-1] if self.order else None
        got = []
        for n in self.names:
            b = self.bots[n]
            if n in self.here and b.key == prev:
                b.key = phase_of(self.scan(b, "EVT|PHASE|", 5 + T["DISCUSS"] * RAND_SCALE))[:2]
                got.append(b.key)
                alive = set(self.names) - b.dead
                expect(b.key[0] not in Referee.WON_BEFORE
                       or not (b.won or spec_winner(alive, self.role)),
                       "%s thay %r sau khi da co ben thang" % (n, b.key))
        expect(got and len(set(got)) == 1, "sau %r cac bot thay pha khac nhau: %r" % (prev, got))
        self.order.append(got[0])
        if self.must_end:
            eq(got[0][0], "ENDED")
        if got[0][0] == "NIGHT":
            self.guard_prev, self.guard = self.guard, None

    # -- gui --
    def do(self, name, line):
        """Gui 1 lenh hop le. Chi chap nhan ERR khi van vua doi trang thai."""
        b = self.bots[name]
        r = reply(b, line)
        cmd, code = line.split("|")[0], r.split("|")[2] if r.startswith("ERR|") else ""
        if not code:
            if cmd == "GUARD":
                self.guard = line.split("|")[1]
            if cmd in ("WITCH_SAVE", "WITCH_POISON"):
                self.used.add(cmd)
            STATS[cmd] += 1
            return True
        STATS["ERR"] += 1
        moved = any(l.startswith(("EVT|PHASE|", "EVT|DEATH|")) for l in b.hist[b.pos:])
        if not moved and code in ("NOT_IN_GAME", "WRONG_CHANNEL"):
            self.must_end = True    # nguoi khac vua roi lam van ENDED, PHASE con hoan lai
            moved = True
        expect(moved and code not in ("RATE_LIMIT", "WRONG_ROLE", "ALREADY_ACTED"),
               "%s (%s) %s o %r: %r" % (name, self.role[name], line, self.order[-1], r))
        return False

    def leave(self, name, ev):
        """QUIT / LATER / NOW; luon giu it nhat 2 nguoi co mat."""
        if ev is None or (ev != "NOW" and len(self.here) <= 2):
            return
        if ev == "QUIT":
            if self.do(name, "QUIT_GAME"):
                self.here.discard(name)
                self.quit.add(name)
                self.dead.add(name)
            return
        self.bots[name].close()
        self.here.discard(name)
        self.away[name] = time.monotonic()
        STATS["DROP"] += 1
        if ev == "NOW":
            self.come_back(name)

    def come_back(self, name):
        """Dang nhap lai: vao tiep van (RESYNC), hoac da qua han giu cho / van da het."""
        gone = time.monotonic() - self.away.pop(name)
        b = self.bots[name] = login(self.srv, name)
        eq(reply(b, "PING"), "OK|PING|PONG")
        b.pos, b.key, b.dead, b.won = 0, None, set(), False
        if any(l.startswith("EVT|RESYNC|") for l in b.hist):
            self.segs.append((name, b, 0))
            b.key = phase_of(self.scan(b, "EVT|PHASE|"))[:2]
            self.here.add(name)
            STATS["BACK"] += 1
        elif self.timeout_count(name) > self.timeouts[name]:
            expect(gone >= RAND_HOLD - 0.05, "%s bi tinh roi van sau %.2fs" % (name, gone))
            self.quit.add(name)
            self.dead.add(name)
            STATS["TIMEOUT"] += 1
        else:       # khong RESYNC, khong bi tinh roi van: van phai da ket thuc that
            expect(self.srv.wait_log("GAME_END room=1 game=%d " % self.gid, SLOW),
                   "%s vao lai khong co RESYNC ma van chua ket thuc" % name)
            self.over = True

    # -- ke hoach --
    def plan(self):
        """[(ten, cac lenh, su kien, su kien truoc lenh?)], rut het tu rng luc vao pha."""
        phase, day = self.order[-1]
        self.sure = day > 6         # ngay muon: ai cung quyet doan de van chac chan ket thuc
        self.alive = [n for n in self.names if n not in self.dead]
        r = self.rng
        prey = [n for n in self.alive if self.role[n] not in WOLFISH]
        self.lead = r.choice(prey if phase == "NIGHT" else self.alive)
        out = []
        for n in self.names:
            if n not in self.here:
                continue
            fn = getattr(self, "plan_" + phase.lower(), None)
            cmds = fn(n) if fn and (n in self.alive or phase == "HUNTER") else []
            if n in self.dead and r.random() < 0.05:
                cmds = cmds + ["CHAT|nguoi chet noi"]
            x, first = r.random(), r.random() < 0.5
            ev = "NOW" if x < 0.02 else "LATER" if x < 0.035 else "QUIT" if x < 0.043 else None
            out.append((n, cmds, ev, first))
        return out

    def chance(self, p):
        return self.rng.random() < p

    def other(self, name, pool=None):
        return self.rng.choice([n for n in pool or self.alive if n != name])

    def plan_night(self, n):
        role, skip = self.role[n], self.chance(0.12) and not self.sure
        if skip:
            return []
        if role == "SEER":
            return ["SEE|" + self.other(n)]
        if role == "GUARD":
            pool = [x for x in self.alive if x not in (n, self.guard_prev)]
            return ["GUARD|" + self.rng.choice(pool)] if pool and not self.sure else []
        if role not in WOLFISH:
            return []
        prey = [x for x in self.alive if self.role[x] not in WOLFISH]
        pick = self.lead if self.sure or self.chance(0.7) else self.rng.choice(prey)
        out = ["WOLF_VOTE|" + self.rng.choice(prey)] if self.chance(0.2) else []
        out += ["CHAT|soi noi rieng"] if self.chance(0.2) else []
        out += ["WOLFSEER|" + self.other(n)] if role == "WOLFSEER" else []
        return out + ["WOLF_VOTE|" + pick]

    def plan_witch(self, n):
        if self.role[n] != "WITCH":
            return []
        out = []
        if self.bite != "-" and "WITCH_SAVE" not in self.used and self.chance(0.35):
            out.append("WITCH_SAVE")
        if "WITCH_POISON" not in self.used and self.chance(0.25):
            out.append("WITCH_POISON|" + self.other(n))
        return out + (["WITCH_SKIP"] if self.chance(0.85) else [])

    def plan_hunter(self, n):
        if n != self.hunter or not self.chance(0.85):
            return []
        return ["SHOOT|" + self.other(n)]

    def plan_discuss(self, n):
        return ["CHAT|ngay noi | co gach"] if self.chance(0.25) else []

    def plan_nominate(self, n):
        x = self.rng.random()
        if x < 0.15 and not self.sure:
            return ["NOMINATE_SKIP"] if x < 0.1 else []
        lead = n != self.lead and (self.sure or self.chance(0.65))
        return ["NOMINATE|" + (self.lead if lead else self.other(n))]

    def plan_defense(self, n):
        return ["CHAT|toi vo toi"] if n == self.nominee and self.chance(0.5) else []

    def plan_final_vote(self, n):
        x = 0 if self.sure else self.rng.random()
        if n == self.nominee or x > 0.9:
            return []
        return ["FINAL|HANG" if x < 0.65 else "FINAL|SPARE"]

    def target_gone(self, line):
        """Doi tuong vua roi van trong pha nay: khong gui nua."""
        cmd, _, arg = line.partition("|")
        t = {"FINAL": self.nominee, "WITCH_SAVE": self.bite}.get(cmd, arg)
        return cmd != "CHAT" and t in self.dead

    def act(self):
        for n, cmds, ev, first in self.plan():
            if self.over:
                return
            if first and self.bots[n].key == self.order[-1]:
                self.leave(n, ev)
            if self.bots[n].key != self.order[-1]:
                continue            # vua vao lai, da thay pha sau
            for line in cmds:
                if n in self.here and not self.target_gone(line):
                    self.do(n, line)
            if not first and n in self.here:
                self.leave(n, ev)

    def play(self):
        """Choi toi het; tra {ten: cac dong tu GAME_END toi FILE_END} cua nguoi co mat."""
        deadline = time.monotonic() + GAME_LIMIT * SLOW
        self.sync()
        while self.order[-1][0] != "ENDED":
            expect(time.monotonic() < deadline, "van khong ket thuc: %r" % self.order[-3:])
            for n in [x for x in self.names if x in self.away]:
                if not self.over:
                    self.come_back(n)
            if not self.over:
                self.act()
            self.sync()
        ends = {}
        for n in self.names:
            if n in self.here:
                b = self.bots[n]
                start = b.pos
                self.scan(b, "EVT|FILE_END|")
                ends[n] = b.hist[start:b.pos]
                self.scan(b, "EVT|ROOM_INFO|")
        for n in [x for x in self.names if x in self.away]:
            self.come_back(n)
            expect(n not in self.here, n + " van trong van da ket thuc")
        # hoi lai sau cung: ROOM_INFO luc het van co the con nguoi vua rot ma server chua biet
        self.info = reply(self.bots[next(n for n in self.names if n in self.here)], "ROOM_INFO")
        for n in self.quit:
            eq(reply(self.bots[n], "PING"), "OK|PING|PONG")
        return ends


def accepted_actions(g):
    """Dong log mong doi cho moi lenh server da tra OK, tu dong bot nhan duoc."""
    text = {"WOLF_VOTE": "%s (%s) chon can %s", "WOLFSEER": "%s (%s) soi %s: %s",
            "SEE": "%s (%s) soi %s: %s", "GUARD": "%s (%s) bao ve %s", "SHOOT": "%s (%s) ban %s",
            "WITCH_SAVE": "%s (%s) cuu %s", "WITCH_POISON": "%s (%s) dau doc %s",
            "WITCH_SKIP": "%s (%s) bo qua", "NOMINATE": "%s de cu %s",
            "NOMINATE_SKIP": "%s bo phieu trang", "FINAL": "%s bo phieu %s"}
    out = []
    for n, b, start in g.segs:
        for l in b.hist[start:]:
            p = l.split("|")
            if p[0] == "OK" and p[1] in text:
                who_ = [n] if p[1] in ("NOMINATE", "NOMINATE_SKIP", "FINAL") else [n, g.role[n]]
                out.append(text[p[1]] % tuple(who_ + p[2:]))
    return out


def check_actions(g, lines):
    """Log van co dung cac hanh dong da duoc chap nhan (phieu can lap lai chi ghi 1 lan)."""
    ref = Referee(g.role)
    logged = [l for l in lines if ref.action(l)]
    sent = accepted_actions(g)
    for keep, norm in ((lambda l: " chon can " in l, set), (lambda l: " chon can " not in l, Counter)):
        a, b = norm(filter(keep, logged)), norm(filter(keep, sent))
        expect(a == b, "log khac lenh da nhan: chi co trong log %r, thieu %r" % (a - b, b - a))


def check_resync_line(g, name, l, key, ref):
    """Vai trong RESYNC chi cua nguoi da chet that luc do (trace cua trong tai)."""
    p = l.split("|")
    eq(p[2:4], [str(g.gid), str(len(g.names))])
    i = [k for k, _ in ref.trace].index(key)
    lo = ref.trace[i][1]
    hi = ref.trace[i + 1][1] if i + 1 < len(ref.trace) else lo
    rows = [r.split(":") for r in p[5].split(",")]
    eq([r[0] for r in rows], g.names)
    dead = {r[0] for r in rows if r[1] == "DEAD"}
    expect(lo <= dead <= hi, "%s o %r: DEAD %r, that %r" % (name, key, dead, lo))
    for n, state, role, _ in rows:
        eq(role, g.role[n] if state == "DEAD" else "-")
    return name in dead


def check_leak(g, ref):
    """Moi dong moi bot nhan trong van: khong vai nguoi khac truoc GAME_END, DEATH/PHASE
    dung nhu trong tai; mo rong check_no_leak cho khoi RESYNC."""
    wolves = [n for n in g.names if g.role[n] in WOLFISH]
    shown = {"BITTEN": "NIGHT", "POISONED": "NIGHT"}
    deaths = ["EVT|DEATH|%s|%s|%s" % (n, g.role[n], shown.get(c, c)) for n, c in ref.deaths]
    whole = Counter(n for n, _, _ in g.segs)
    for n, b, start in g.segs:
        lines, plain, ended = b.hist[start:], [], False
        mates = ",".join(w for w in wolves if w != n) if n in wolves else ""
        for i, l in enumerate(lines):
            kind = "|".join(l.split("|")[:2])
            ended = ended or kind == "EVT|GAME_END"
            if kind == "EVT|GAME_RESULT":
                expect(ended, "%s nhan GAME_RESULT truoc GAME_END" % n)
            elif kind == "EVT|ROLE":
                eq(l, "EVT|ROLE|%s|%s" % (g.role[n], mates or "-"))
            elif kind == "EVT|DEATH":
                expect(l in deaths, "%s nhan %r, that %r" % (n, l, deaths))
            elif kind == "EVT|RESYNC":
                key = phase_of([x for x in lines[i:] if x.startswith("EVT|PHASE|")][0])[:2]
                if check_resync_line(g, n, l, key, ref):
                    plain.append("EVT|DEATH|%s|%s|NIGHT" % (n, g.role[n]))
                continue
            elif kind == "EVT|RESYNC_INFO":
                check_block_roles([l], n, g.roles, {})
                expect(g.role[n] in ("SEER", "WOLFSEER", "WITCH"), "%s nhan %r" % (n, l))
                continue
            elif kind == "EVT|POTIONS":
                eq(g.role[n], "WITCH")
            plain.append(l)
        check_no_leak({n: SimpleNamespace(hist=plain)}, g.roles)
        if whole[n] == 1 and n not in g.quit and n in g.here:     # co mat tu dau toi cuoi
            eq([l for l in lines if l.startswith("EVT|DEATH|")], deaths)
            eq([phase_of(l)[:2] for l in lines if l.startswith("EVT|PHASE|")],
               [k for k, _ in ref.trace])


def index_rows(srv):
    """Cac dong index.txt, da tach truong: [id, giay ket thuc, ben thang, nguoi choi]."""
    with open(os.path.join(srv.cwd, "logs", "games", "index.txt"), encoding="ascii") as f:
        return [l.split("|") for l in f.read().splitlines()]


def check_random_game(srv, g, ends):
    """Doi chieu 4 noi: dong bot nhan, log van, index.txt, accounts.txt voi luat."""
    lines = raw_lines(srv, g.gid)
    n = len(g.names)
    eq(lines[2], "NGUOI CHOI (%d):" % n)
    table = [l.split() for l in lines[3:3 + n]]
    eq({r[0]: r[2] for r in table}, g.role)
    eq([r[0] for r in table], g.names)
    eq(Counter(g.role.values()), spec_roles(n))

    body = events(srv, g.gid)
    ref = Referee(g.role)
    winner = ref.run(body)
    eq(ref.quit, g.quit)
    check_actions(g, body)
    check_leak(g, ref)

    after, results, tail, index = acc_rows(srv), [], [], []
    for u in g.names:
        won = spec_wins(g.role[u], winner, u in g.quit)
        row = spec_row(g.before[u], won)
        eq((u, after[u]), (u, row))
        d = row[0] - g.before[u][0]
        f = (u, g.role[u], "WIN" if won else "LOSE", "%+d" % d if d else "0")
        results.append("EVT|GAME_RESULT|%s|%s|%s|%s|%d" % (f + (row[0],)))
        tail.append("  %s %s %s %s -> %d" % (f + (row[0],)))
        index.append(":".join(f))
    for u in set(USERS) - set(g.names):
        eq((u, after[u]), (u, g.before[u]))
    expect(lines[-n - 1].endswith("| THANG: %s ===" % winner), lines[-n - 1])
    eq(lines[-n:], tail)
    p = index_rows(srv)[-1]
    eq([p[0]] + p[2:], [str(g.gid), winner, ",".join(index)])
    name, data = "game_%d.log" % g.gid, log_bytes(srv, g.gid)
    for u, got in ends.items():
        eq(got, ["EVT|GAME_END|" + winner] + results
           + ["EVT|FILE_BEGIN|%s|%d" % (name, len(data)), "EVT|FILE_END|" + name])
        expect(g.bots[u].files[name] == data, u + ": file nhan duoc khac file tren server")
    STATS[winner] += 1
    STATS["ELDER_HIT"] += ref.elder_lives == 1


def set_members(bots, info, count, rng):
    """Phong con dung count nguoi: nguoi thua roi phong, thieu thi chu phong moi vao.
    Tra (ten theo ghe, chu phong)."""
    inside = info.split("|")[7].split(",")
    for n in rng.sample(inside, max(0, len(inside) - count)):
        eq(reply(bots[n], "ROOM_LEAVE"), "OK|ROOM_LEAVE")
        inside.remove(n)
    owner = reply(bots[inside[0]], "ROOM_INFO").split("|")[4]
    outside = [n for n in USERS if n not in inside]
    for n in rng.sample(outside, count - len(inside)):
        invite_in(bots[owner], owner, bots[n], n, 1)
    info = reply(bots[owner], "ROOM_INFO").split("|")
    return info[7].split(","), owner


def t_random_games(srv):
    """Focus 2: 6 van ngau nhien, du vai, co nguoi rot / vao lai / roi van."""
    seed = int(os.environ.get("WW_E2E_SEED") or random.SystemRandom().randrange(1 << 32))
    print("random_games: seed %d (chay lai: WW_E2E_SEED=%d)" % (seed, seed), flush=True)
    bots = room_with(srv, list(USERS))
    info = reply(bots[USERS[0]], "ROOM_INFO")
    STATS.clear()
    for gid, count in enumerate(SIZES, 1):
        rng = random.Random(seed * len(SIZES) + gid)
        try:
            names, owner = set_members(bots, info, count, rng)
            g = RandomGame(srv, bots, names, owner, rng, gid)
            ends = g.play()
            check_random_game(srv, g, ends)
            info = g.info
        except Exception as e:
            raise AssertionError("seed %d, van %d (%d nguoi): %s: %s"
                                 % (seed, gid, count, type(e).__name__, e)) from e
    print("random_games: %s" % ", ".join("%s %d" % kv for kv in sorted(STATS.items())), flush=True)
    few = {k: STATS[k] for k, n in LEAST.items() if STATS[k] < n}
    expect(not few, "seed %d: van ngau nhien thu qua it viec: %r" % (seed, few))
    eq(count_log(srv, "DROP_SLOW"), 0)
    close_all(bots)


t_random_games.env = {"WW_TIME_SCALE": str(RAND_SCALE)}


# ---- hanh trinh bang client that ----
class Cli:
    """Mot tien trinh bin/client trong thu muc rieng."""

    def __init__(self, srv, name):
        self.name, self.cwd = name, os.path.join(srv.cwd, "client_" + name)
        os.mkdir(self.cwd)
        self.p = subprocess.Popen(client_cmd() + ["127.0.0.1", str(srv.port)], cwd=self.cwd,
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT)
        self.buf = bytearray()

    def type(self, text):
        self.p.stdin.write(text.encode() + b"\n")
        self.p.stdin.flush()

    def see(self, pat, timeout=5):
        """Cho pat hien ra sau cho da doc; bo phan da doc."""
        m = read_until(self.p, self.buf, pat, timeout)
        self.buf = bytearray(strip_ansi(bytes(self.buf))[m.end():].encode())
        return m

    def ask(self, text, pat):
        self.type(text)
        return self.see(pat)

    def kill(self):
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()
        self.p.stdin.close()
        self.p.stdout.close()


def cli_room(cl):
    """Dang ky, dang nhap, lap phong: 2 nguoi xin vao, 2 nguoi duoc moi; tat Phu thuy."""
    for n, c in cl.items():
        c.ask("/register %s matkhau1" % n, r"OK\|REGISTER\|%s\n" % n)
        c.ask("/login %s matkhau1" % n, r"OK\|LOGIN\|%s\n" % n)
    ann = cl["ann"]
    ann.ask("/create Phong choi thu", r"OK\|ROOM_CREATE\|1\|Phong choi thu\n")
    cl["bob"].ask("/rooms", r"OK\|ROOM_LIST\|1/1\|1\|Phong choi thu\|ann\|1/12\|WAITING\n")
    for n in ("bob", "cid"):
        cl[n].ask("/join 1", r"OK\|JOIN_REQ\|1\n")
        ann.see(r"EVT\|JOIN_REQ\|%s\n" % n)
        ann.ask("/accept " + n, r"OK\|JOIN_ACCEPT\|%s\n" % n)
        cl[n].see(r"EVT\|ROOM_INFO\|1\|")
    for n in ("dan", "eve"):
        ann.ask("/invite " + n, r"OK\|INVITE\|%s\n" % n)
        cl[n].see(r"EVT\|INVITED\|1\|Phong choi thu\|ann\n")
        cl[n].ask("/agree 1", r"OK\|INVITE_ACCEPT\|1\n")
        ann.see(r"EVT\|ROOM_JOIN\|%s\n" % n)
    ann.type("/role witch off")
    for c in cl.values():
        c.see(r"EVT\|ROLESET\|WITCH\|OFF\n")


def cli_play(cl, roles):
    """Dem: moi vai dung lenh cua minh, Bao ve cuu nguoi bi can. Ngay: treo Soi."""
    w, s, g, v1, _ = five_roles(roles)
    for c in cl.values():
        c.see(r"EVT\|PHASE\|NIGHT\|1\|")
    cl[w].ask("/bite " + v1, r"OK\|WOLF_VOTE\|%s\n" % v1)
    cl[g].ask("/guard " + v1, r"OK\|GUARD\|%s\n" % v1)
    cl[s].ask("/see " + w, r"OK\|SEE\|%s\|WOLF\n" % w)
    for c in cl.values():
        c.see(r"EVT\|PHASE\|DISCUSS\|1\|")
    cl[s].type("%s la Soi" % w)
    for c in cl.values():
        c.see(r"EVT\|CHAT\|PUBLIC\|%s\|%s la Soi\n" % (s, w))
        c.see(r"EVT\|PHASE\|NOMINATE\|1\|", 10)
    for n, c in cl.items():
        t = v1 if n == w else w
        c.ask("/vote " + t, r"OK\|NOMINATE\|%s\n" % t)
    for c in cl.values():
        c.see(r"EVT\|PHASE\|DEFENSE\|1\|")
        c.ask("/status", r"Pha DEFENSE \(ngay 1\).* Tren gian: %s\. "
                         r"Song: ann, bob, cid, dan, eve\. Chet: -" % w)
    for c in cl.values():
        c.see(r"EVT\|PHASE\|FINAL_VOTE\|1\|")
    for n, c in cl.items():
        if n != w:
            c.ask("/hang", r"OK\|FINAL\|HANG\n")
    for c in cl.values():
        c.see(r"EVT\|DEATH\|%s\|WOLF\|HANGED\n" % w)
        c.see(r"EVT\|GAME_END\|VILLAGE\n")


def cli_after(srv, cl, roles):
    """File log, /history, /profile khop du lieu tren server; /exit thoat 0."""
    data, rows = log_bytes(srv), acc_rows(srv)
    end = time.strftime("%Y-%m-%d %H:%M", time.localtime(int(index_rows(srv)[0][1])))
    for n, c in cl.items():
        role = roles[n][0]
        won = spec_wins(role, "VILLAGE", False)
        eq(rows[n], spec_row((0, 0, 0, 0), won))
        c.see(r"Da luu log van vao downloads/game_1\.log \(%d byte\)" % len(data))
        eq(os.listdir(os.path.join(c.cwd, "downloads")), ["game_1.log"])
        with open(os.path.join(c.cwd, "downloads", "game_1.log"), "rb") as f:
            expect(f.read() == data, n + ": file khac file cua server")
        c.ask("/history", r"Lich su 1 van gan nhat:\n  #1  %s  thang: VILLAGE  vai: %s  %s\n"
              % (end, role, r"WIN  \+3" if won else "LOSE  0"))
        c.ask("/profile", r"OK\|PROFILE\|%s\|%d\|%d\|%d\|%d\n" % ((n,) + rows[n]))
        c.type("/exit")
        eq((n, c.p.wait(timeout=5 * SLOW)), (n, 0))


def t_five_real_clients(srv):
    """Tu server trong toi nhan log van, chi bang bin/client."""
    os.remove(os.path.join(srv.cwd, "data", "accounts.txt"))
    eq(srv.stop(), 0)
    with restarted(srv) as fresh:       # chay lai khong co tai khoan nao
        cl = {}
        try:
            for n in FIVE:
                cl[n] = Cli(fresh, n)
            cli_room(cl)
            cl["ann"].type("/start")
            roles = {}
            for n, c in cl.items():
                roles[n] = c.see(r"EVT\|ROLE\|([A-Z]+)\|(\S+)\n").groups()
            cli_play(cl, roles)
            cli_after(fresh, cl, roles)
        finally:
            for c in cl.values():
                c.kill()


# ---- nguoi khong doc ----
def deaf_bot(srv, name):
    """Bot voi cua so nhan va goi tin nho, de du lieu un lai o server that nhanh."""
    b = Bot.__new__(Bot)
    b.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    b.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
    b.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_MAXSEG, 536)
    b.sock.settimeout(5 * SLOW)
    b.sock.connect(("127.0.0.1", srv.port))
    b.buf, b.files, b.want, b.hist = b"", {}, None, []
    eq(reply(b, "LOGIN|%s|secret1" % name), "OK|LOGIN|" + name)
    return b


LONG_CHAT = "x" * 2000
QUEUED_MIN = 64 * 1024      # it nhat bay nhieu byte phai nam trong hang doi cua server


def flood_discuss(here):
    """Moi nguoi chat dong dai sat han muc va PING toi khi thay NOMINATE.
    Tra (PING cham nhat, luc thay NOMINATE, so CHAT duoc nhan)."""
    worst = ok = rounds = 0
    while True:
        t0 = time.monotonic()
        for b in here.values():
            for _ in range(8 if rounds == 0 else 1):
                send(b, "CHAT|" + LONG_CHAT)
        for b in here.values():
            t = time.monotonic()
            eq(reply(b, "PING", 5.0), "OK|PING|PONG")
            worst = max(worst, time.monotonic() - t)
            if any(l.startswith("EVT|PHASE|NOMINATE|1|") for l in b.hist):
                done = time.monotonic()
                for x in here.values():
                    reply(x, "PING", 5.0)
                    ok += x.hist.count("OK|CHAT")
                return worst, done, ok
        rounds += 1
        time.sleep(max(0, 0.21 - (time.monotonic() - t0)))     # xo hoi 5 token / giay that


def kernel_backlog(srv, bot):
    """So byte server da giao cho kernel ma bot chua nhan (cot tx_queue)."""
    peer = bot.sock.getsockname()[1]
    with open("/proc/net/tcp", encoding="ascii") as f:
        for l in f.readlines()[1:]:
            p = l.split()
            if int(p[1].split(":")[1], 16) == srv.port and int(p[2].split(":")[1], 16) == peer:
                return int(p[4].split(":")[0], 16)
    return 0


def t_slow_reader_in_game(srv):
    """Focus 3: mot nguoi trong van ngung doc, nguoi khac khong bi cham."""
    bots = room_with(srv, FIVE)
    bots["eve"].close()
    until_eq(bots["ann"], "EVT|ROOM_LEAVE|eve|DISCONNECTED")
    deaf = deaf_bot(srv, "eve")
    invite_in(bots["ann"], "ann", deaf, "eve", 1)
    bots["eve"] = deaf
    roles = start_game(srv, bots)
    here = {n: b for n, b in bots.items() if n != "eve"}      # tu day eve khong doc nua
    all_phase(here, "DISCUSS", 1)
    t0 = time.monotonic()
    worst, done, ok = flood_discuss(here)
    expect(worst <= SLOW, "PING cham nhat %.2fs" % worst)
    want = T["DISCUSS"] * SCALE
    expect(abs(done - t0 - want) <= SLOW, "DISCUSS %.2fs (can %.2fs)" % (done - t0, want))
    # chung cu: du lieu cho eve nhieu hon han cho chua trong kernel hai dau, tuc la da un
    # trong hang doi cua server (hoac eve da bi ngat vi hang doi qua 256 KB)
    owed = ok * len("EVT|CHAT|PUBLIC|ann|%s\n" % LONG_CHAT)
    kernel = kernel_backlog(srv, deaf) + deaf.sock.getsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF)
    expect(count_log(srv, "DROP_SLOW") or owed > kernel + QUEUED_MIN,
           "chi %d byte cho eve (%d CHAT), kernel giu duoc %d" % (owed, ok, kernel))
    # eve co the bi ngat, het han giu cho va roi van: khi do van co the xong som hon
    w = who(roles, "WOLF")[0]
    end = "EVT|GAME_END|VILLAGE"
    for phase, line in (("NOMINATE", "NOMINATE|" + w), ("FINAL_VOTE", "FINAL|HANG")):
        for n, b in here.items():
            if end not in b.hist and not any("|%s|1|" % phase in l for l in b.hist):
                until(b, lambda l: l == end or l.startswith("EVT|PHASE|%s|1|" % phase), 10.0)
            if n != w:
                send(b, line)
    for b in here.values():
        if end not in b.hist:
            until_eq(b, end, 10.0)
        until_pre(b, "EVT|ROOM_INFO|")
        eq(reply(b, "PING"), "OK|PING|PONG")
        eq(sum(l.startswith("EVT|CHAT|PUBLIC|") for l in b.hist), ok)
    close_all(bots)


# ---- khoi dong lai ----
def t_restart_after_game(srv):
    """Focus 4: diem, bang xep hang, lich su con nguyen; id van tang, log cu khong doi."""
    def ask(bots):
        return {n: [reply(b, c) for c in ("PROFILE", "LEADERBOARD", "HISTORY")]
                for n, b in bots.items()}
    bots, roles = make_game(srv, FIVE)
    w = who(roles, "WOLF")[0]
    wolf_quits(bots, roles)
    before, log1 = ask(bots), log_bytes(srv, 1)
    for n in FIVE:
        eq(before[n][0], "OK|PROFILE|%s|%s" % (n, "0|0|1|1" if n == w else "3|1|0|1"))
        expect(re.match(r"OK\|HISTORY\|1\|1:\d+:VILLAGE:%s:%s$" % (
            roles[n][0], "LOSE:0" if n == w else r"WIN:\+3"), before[n][2]), before[n][2])
    close_all(bots)
    with restarted(srv) as new:
        bots = room_with(new, FIVE)
        eq(ask(bots), before)
        roles = start_game(new, bots)
        ids = {int(l.split("|")[2]) for b in bots.values() for l in b.hist
               if l.startswith("EVT|GAME_START|")}
        expect(len(ids) == 1 and min(ids) > 1, "id van moi: %r" % ids)
        wolf_quits(bots, roles)
        expect(log_bytes(new, 1) == log1, "log van 1 bi doi")
        for n, b in bots.items():
            got = reply(b, "HISTORY").split("|")
            eq(got[2], "2")
            eq(got[3].split(",")[1], before[n][2].split("|")[3])
            eq(int(got[3].split(":")[0]), min(ids))
        close_all(bots)


# ---- tai lieu ----
def read_repo(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8") as f:
        return f.read()


def t_docs_in_sync(_srv):
    """Moi ten trong common/protocol.h va protocol.c co trong PROTOCOL.md."""
    head, code = read_repo("common", "protocol.h"), read_repo("common", "protocol.c")
    doc = read_repo("PROTOCOL.md").replace("\\|", "|")
    cmds = re.findall(r"^\s*X\((\w+),\s*\d", head, re.M)
    names = dict(re.findall(r'^#define\s+(\w+)\s+"([A-Z][A-Z_]*)"', head, re.M))
    xmacro = re.findall(r"\bX\(([A-Z_]+)\)", head)          # ten vai, ten pha
    literals = re.findall(r'"([A-Z][A-Z_]+)"', code)
    expect(len(cmds) > 30 and len(names) > 80 and len(xmacro) == 17,
           "khong doc duoc protocol.h: %d %d %d" % (len(cmds), len(names), len(xmacro)))
    cells = "\n".join(l.split(" | ")[0] for l in doc.split("\n") if l.startswith("| `EVT|"))
    missing = ["lenh " + c for c in cmds if "| `%s` | " % c not in doc]
    for macro, text in names.items():
        # su kien: o dau cua 1 dong bang; ma loi: `TEN`; gia tri khac: `TEN` hoac truong |TEN|
        pat = {"EV": r"`EVT\|%s[|`]", "E_": r"`%s`"}.get(macro[:2], r"[|`]%s[|`]")
        if not re.search(pat % text, cells if macro.startswith("EV_") else doc):
            missing.append("%s = %s" % (macro, text))
    missing += [x for x in xmacro + literals if not re.search(r"`%s`|\|%s\|" % (x, x), doc)]
    eq(missing, [])


def code_lines(doc):
    """Cac dong trong khoi ``` va cac doan `...` cua mot file markdown."""
    parts = doc.split("```")
    return "\n".join(parts[1::2]).split("\n") + re.findall(r"`([^`\n]+)`", "\n".join(parts[::2]))


def phony_targets():
    """Moi target make that su co, ke ca run-<bo test>, vg-<bo test>."""
    env = {k: v for k, v in os.environ.items() if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL")}
    out = subprocess.run(["make", "-npq", "-C", ROOT], env=env, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, check=False).stdout.decode()
    return set(" ".join(re.findall(r"^\.PHONY: (.*)$", out, re.M)).split())


def t_readme_in_sync(_srv):
    """Moi lenh gach cheo cua client nam o cot dau cua 1 bang trong README.md; moi target
    make README nhac toi deu co that."""
    src = read_repo("client", "commands.c")
    cmds = re.findall(r'^    \{ "(\w+)",\s*"[A-Z]', src, re.M)
    cmds += re.findall(r'is_cmd\(word, wlen, "(\w+)"\)', src)
    expect(len(cmds) > 40 and len(set(cmds)) == len(cmds), "khong doc duoc commands.c: %r" % cmds)
    path = os.path.join(ROOT, "README.md")
    expect(os.path.exists(path), "chua co README.md")
    doc = read_repo("README.md")
    rows = "\n".join(l.split(" | ")[0] for l in doc.split("\n") if l.startswith("|"))
    eq(["/" + c for c in cmds if not re.search(r"`/%s[ `]" % c, rows)], [])
    used = set()
    for l in code_lines(doc):
        for args in re.findall(r"(?:^|[;&]\s*|\s)make((?:\s+[\w.=-]+)*)", l):
            used |= {a for a in args.split() if not a.startswith("-") and "=" not in a}
    expect({"test", "valgrind"} <= used, "README khong nhac make test / valgrind: %r" % used)
    eq(sorted(used - phony_targets()), [])


TESTS = [t_five_real_clients, t_random_games, t_slow_reader_in_game, t_restart_after_game,
         t_docs_in_sync, t_readme_in_sync]

if __name__ == "__main__":
    sys.exit(run_suite("test_e2e", TESTS))
