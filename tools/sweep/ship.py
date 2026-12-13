#!/usr/bin/env python3
"""Ship-side coverage sweep (docs/agent-notes/sweep-plan-2.md, coverage item 2).

  ship.py bridge SAVE [--tag T]        every bridge hotspot, crew talk, panel button; each bridge menu forked per option
  ship.py rooms SAVE [--tag T]         engineering pages / DELEGATE / bars / TACTICAL, holodeck films, library computer,
                                       astrogation buttons, the pause menu (save, load) from each room
  ship.py transporter SAVE [--tag T]   missions 1..9 x difficulty 0..2 through the transporter room; a save 30 s after
                                       the beam-down goes to _to_delete/sweep/saves/m<M>d<D>.sav
  ship.py warp SAVE [--tag T]          the 23 script autowarp codes (0x159f38) and every special place in astro.db
  ship.py summary [--tag T]

Each action is one run (AFU_SWEEP steps, AFU_SPEED=12, AFU_CHECK=1) from SAVE. Results go to
_to_delete/sweep/p2/<tag>/<group>-<save name>/: logs, pictures, findings.txt (UNHANDLED, CHECK, FREEZE, crash,
time-out, SWEEP stuck, a run that ended early, error lines in the log).
"""
import argparse
import concurrent.futures as cf
import glob
import json
import re
import shutil
import struct
from pathlib import Path

import run as runner

OUT = runner.ROOT / "_to_delete" / "sweep" / "p2"
SAVES_OUT = runner.ROOT / "_to_delete" / "sweep" / "saves"
SPEED = "12"
ERRORS = re.compile(r"not found|cannot |can't |could not|failed|missing|no such|fatal|exception|bad ", re.I)
QUIET = re.compile(r"voice .*\.vac$|SWEEP pick: no menu")

# bridge hotspots (table 0x160a94) and panel buttons, at their middles
HOT = {
    "riker": (139, 134), "troi": (380, 196), "data": (457, 173), "worf": (362, 115),
    "comms": (263, 166), "lounge": (25, 140), "lift": (604, 115), "replay": (84, 447),
    "tactical": (373, 166), "astro": (262, 229), "computer": (519, 229),
    "viewscreen": (544, 446), "pause": (25, 450), "up": (140, 442), "down": (140, 465),
    "row0": (300, 430), "row1": (300, 450), "row2": (300, 470),
}


def body_of(line):
    return re.sub(r"^\s*[0-9.]+ s  ", "", line).strip()


def interesting(line):
    if re.search(r"^\s*[0-9.]+ s  (UNHANDLED|CHECK|FREEZE|FATAL)\b|SWEEP stuck|SWEEP bad step", line):
        return True
    body = body_of(line)
    return bool(ERRORS.search(body)) and not QUIET.search(body) and not body.startswith(("line [", "SWEEP obj", "SWEEP choice", "SWEEP request", "SWEEP bmenu"))


def do_run(name, save, steps, folder, env=None, limit=180):
    folder.mkdir(parents=True, exist_ok=True)
    script = folder / f"{name}.steps"
    script.write_text("\n".join(steps) + "\n")
    e = {"AFU_SAVE": str(save), "AFU_SWEEP": str(script), "AFU_SPEED": SPEED, "AFU_CHECK": "1"}
    e.update(env or {})
    rn = f"p2-{folder.name}-{name}"
    status, rc, d, flagged = runner.run(rn, e, limit=limit, quiet=True)
    log = (d / "openafu-away.log").read_text(errors="replace") if (d / "openafu-away.log").exists() else ""
    (folder / f"{name}.log").write_text(log)
    for extra in list(d.glob("*.bmp")) + list(d.glob("*.sav")) + list(d.glob("*.state")):
        shutil.copy2(extra, folder / f"{name}.{extra.name}")
    shutil.rmtree(d, ignore_errors=True)
    found = sorted({body_of(l) for l in log.splitlines() if interesting(l)})
    if status == "TIMEOUT" and "combat begins" in log and "combat ends" not in log and not any("FREEZE" in f for f in found):
        pass  # (combat has its own loop and no driver: it runs on until the time limit; freezes only are looked for)
    elif status != "exit":
        found.append(f"RUN {status}")
    if "SWEEP done" not in log and status == "exit":
        found.append("RUN ended before its last step")
    return log, found


def bmenu_count(log):
    m = re.search(r"SWEEP bmenu kind \d+, (\d+) options", log)
    return int(m[1]) if m else 0


def run_all(work, save, folder, jobs, env=None, limit=180):
    findings = []

    def go(w):
        name, steps = w[0], w[1]
        e = dict(env or {})
        e.update(w[2] if len(w) > 2 else {})
        log, found = do_run(name, save, steps, folder, e, limit)
        return name, log, found
    with cf.ThreadPoolExecutor(jobs) as ex:
        for name, log, found in ex.map(go, work):
            findings += [f"{name}: {f}" for f in found]
    return findings


def click(k):
    return f"click {HOT[k][0]} {HOT[k][1]}"


def bridge(save, folder, jobs):
    tail = ["wait 10", "shot end.bmp", "objects", "end"]
    work = []
    for k in ("riker", "troi", "data", "worf"):
        work.append((f"talk-{k}", ["limit 120", click(k), "wait 5", click(k), "wait 5", click(k)] + tail))
    work.append(("tactical", ["limit 120", click("tactical"), "wait 40"] + tail, {"AFU_COMBATSHOTS": "cb:5000,30000"}))
    work.append(("viewscreen", ["limit 60", click("viewscreen"), "wait 3", "shot v1.bmp", click("viewscreen")] + tail))
    work.append(("rows", ["limit 120", click("row0"), "wait 8", "shot r0.bmp", click("down"), click("down"), click("row1"),
                          "wait 8", click("up"), click("row2")] + tail))
    work.append(("pause", ["limit 60", click("pause"), "wait 2", "shot p1.bmp", "key 27"] + tail))
    findings = run_all(work, save, folder, jobs)
    # the menus: once with row 0, then once per other row and once clicked outside it
    menus = [("comms", ["limit 120", click("comms"), "wait 2", "pick {k}", "wait 30"]),
             ("lounge", ["limit 120", click("lounge"), "wait 2", "pick {k}", "wait 30"]),
             ("replay", ["limit 60", click("replay"), "wait 2", "pick {k}", "wait 3", "shot rp.bmp", "click 320 240", "wait 3"]),
             ("lift", ["limit 60", click("lift"), "wait 2", "pick {k}", "wait 8"])]
    first = [(f"{n}0", [s.format(k=0) for s in st] + tail) for n, st in menus]
    findings += run_all(first, save, folder, jobs)
    more = []
    for n, st in menus:
        log = (folder / f"{n}0.log").read_text(errors="replace")
        for k in range(1, bmenu_count(log) + 1):
            more.append((f"{n}{k}", [s.format(k=k) for s in st] + tail))
    findings += run_all(more, save, folder, jobs)
    return findings


def rooms(save, folder, jobs):
    tail = ["wait 5", "shot end.bmp", "end"]
    lift = lambda k: [click("lift"), "wait 2", f"pick {k}", "wait 6"]
    work = []
    # engineering: the five pages, DELEGATE twice, a drag on the first bar, BRIDGE; TACTICAL in its own run
    eng = ["limit 120"] + lift(1)
    for y in (36, 70, 104, 140, 174):
        eng += [f"click 200 {y}", "wait 2", f"shot e{y}.bmp"]
    eng += ["click 400 422", "wait 3", "click 400 422", "wait 3", "click 200 36", "wait 1",
            "press 500 56", "move 520 56", "move 560 56", "release 560 56", "wait 3", "shot drag.bmp",
            "key 27", "wait 2", "shot pause.bmp", "key 27", "wait 1", "click 550 406", "wait 5"]
    work.append(("engineering", eng + tail))
    work.append(("eng-tactical", ["limit 120"] + lift(1) + ["click 550 441", "wait 40"] + tail, {"AFU_COMBATSHOTS": "cb:5000,30000"}))
    # holodeck: each film row (the list scrolls with its arrow), then BRIDGE
    for k in range(7):
        work.append((f"holo{k}", ["limit 200"] + lift(2) + ["wait 4", f"click 140 {80 + 32 * k}", "wait 60", "shot h.bmp",
                                                           "click 590 446", "wait 5"] + tail))
    work.append(("holo-scroll", ["limit 200"] + lift(2) + ["wait 4", "click 340 192", "click 340 192", "click 340 192", "wait 1",
                                                          "shot hs.bmp", "click 140 272", "wait 60", "click 590 446", "wait 5"] + tail))
    # the library computer: each topic, an entry inside, the buttons
    for k in range(10):
        y = 284 + 23 * k // 2
        work.append((f"comp{k}", ["limit 120", click("computer"), "wait 3", f"click 60 {y}", "wait 2", "shot c1.bmp",
                                  "click 60 300", "wait 2", "click 300 400", "wait 2", "shot c2.bmp", "click 536 392", "wait 4"] + tail))
    for n, (x, y) in {"comp-astro": (536, 422), "comp-tactical": (536, 450)}.items():
        work.append((n, ["limit 120", click("computer"), "wait 3", f"click {x} {y}", "wait 30"] + tail, {"AFU_COMBATSHOTS": "cb:5000,30000"}))
    # astrogation: its three ways out, the galaxy / sector / system views, the speed buttons, the pause menu
    for n, (x, y) in {"astro-bridge": (550, 392), "astro-computer": (550, 422), "astro-engineering": (550, 450)}.items():
        work.append((n, ["limit 120", click("astro"), "wait 6", "shot a.bmp", f"click {x} {y}", "wait 10"] + tail))
    # (from the panel: tabs SEE INFO / COURSE / DISPLAY at y 36; arrow pad round (56,420); the view buttons at x 150;
    # speed arrows at x 200/232/264, y 394 up and 444 down; the display boxes; the ship icon)
    clicks = [(440, 36), (536, 36), (610, 36), (440, 36), (56, 396), (56, 444), (32, 420), (80, 420), (56, 420),
              (150, 400), (150, 424), (150, 448), (150, 400), (200, 394), (232, 394), (264, 394), (200, 444), (232, 444),
              (264, 444), (330, 420), (430, 420), (480, 420), (400, 200), (300, 150)]
    steps = ["limit 120", click("astro"), "wait 6"]
    for x, y in clicks:
        steps += [f"click {x} {y}", "wait 1"]
    steps += ["shot a2.bmp", "key 27", "wait 2", "shot pause.bmp", "key 27", "wait 1", "click 550 392", "wait 5"]
    work.append(("astro-buttons", steps + tail))
    # the pause menu from each room (Esc): save to slot 9 of the run's own save folder (SAVE, the last row,
    # Enter), then LOAD that row; the run ends when the session reloads ("SWEEP done (the session was reloaded")
    saveload = ["key 27", "wait 3", "click 412 264", "wait 3", "click 220 236", "wait 2", "key 13", "wait 4", "shot s.bmp",
                "key 27", "wait 3", "click 190 262", "wait 3", "click 220 236", "wait 10"]
    into = {"bridge": [], "engineering": lift(1), "holodeck": lift(2) + ["wait 4"], "transporter": lift(0),
            "computer": [click("computer"), "wait 3"], "astro": [click("astro"), "wait 6"]}
    for n, steps in into.items():
        work.append((f"pause-{n}", ["limit 120"] + steps + saveload + tail))
    return run_all(work, save, folder, jobs)


def transporter(save, folder, jobs, missions=range(1, 10), levels=(0, 1, 2)):
    work = []
    for m in missions:
        for d in levels:
            steps = ["limit 150", click("lift"), "wait 2", "pick 0", "wait 6", "shot t0.bmp"]
            if d == 2:  # nobody is put on the pads: the first two in the crew list
                steps += ["click 28 325", "wait 1", "dclick 330 310", "wait 12", "dclick 330 310", "wait 12"]
            else:  # the mission's crew walk on one after another (and the map finds the place)
                steps += ["wait 25"]
            lever = ["press 480 390", "move 480 380", "move 480 360", "move 480 340", "release 480 340"]
            steps += ["shot t1.bmp"] + lever + ["wait 15"] + lever + ["wait 30", "shot t2.bmp", "end"]
            env = {"AFU_MISSION": f"{m},1", "AFU_DIFFICULTY": str(d), "AFU_SWEEP_AFTER": "30",
                   "AFU_SWEEP_AFTERSAVE": "after.sav"}
            work.append((f"m{m}d{d}", steps, env))
    findings = run_all(work, save, folder, jobs, limit=300)
    SAVES_OUT.mkdir(parents=True, exist_ok=True)
    for m in missions:
        for d in levels:
            f = folder / f"m{m}d{d}.after.sav"
            log = (folder / f"m{m}d{d}.log").read_text(errors="replace")
            arrived = re.search(r"SWEEP saved \S+ \(world (\d+) screen (\d+)\)", log)
            if f.exists():
                shutil.copy2(f, SAVES_OUT / f"m{m}d{d}.sav")
            findings.append(f"m{m}d{d}: " + (f"beamed down to world {arrived[1]} screen {arrived[2]}" if arrived else "no beam-down"))
    return findings


def special_places():
    p = [f for f in glob.glob(str(runner.ROOT / "Extracted" / "**" / "*"), recursive=True) if f.lower().endswith("astro.db")][0]
    d = open(p, "rb").read()
    i32 = lambda a: struct.unpack_from("<i", d, a)[0]
    i16 = lambda a: struct.unpack_from("<h", d, a)[0]
    st = sum(max(0, i32(k * 0x24 + 4)) for k in range(0x200))
    th = sum(max(0, i32(k * 0x24 + 8)) for k in range(0x200))
    la = 0x4800 + st * 0x44 + th * 0x28
    ca, cb = i32(la), i32(la + 4)
    a, b = la + 8, la + 8 + ca * 0x24
    out, per_sector = [], {}
    for k in range(ca):  # list A: (sector, -1, -1, kind, its index among its sector's places)
        x = a + k * 0x24
        sec = i32(x + 0x20)
        idx = per_sector.get(sec, 0)
        per_sector[sec] = idx + 1
        out.append((f"A{k}", (sec, -1, -1, d[x + 6], idx)))
    for k in range(cb):  # list B: in a system, on a planet
        x = b + k * 0x24
        out.append((f"B{k}", (i16(x + 0x20), d[x + 0x22], d[x + 0x23], d[x + 6], 0)))
    return out


CODES = [92076056, 106084099, 55050101, 88045105, 31067130, 51069131, 43128052, 69034076, 139074145, 153099136, 152098134,
         100085061, 111090065, 115083076, 70091075, 103098073, 97073051, 77094066, 90090090, 131074086, 89090094, 0, 1]


def warp(save, folder, jobs):
    tail = ["wait 60", "shot w.bmp", "wait 30", "end"]
    work = [(f"code{k}", ["limit 200"] + tail, {"AFU_AUTOWARP": f"{c},900"}) for k, c in enumerate(CODES)]
    work += [(f"place-{n}", ["limit 200", "autowarp " + " ".join(map(str, t))] + tail) for n, t in special_places()]
    findings = run_all(work, save, folder, jobs, limit=300)
    for name, *_ in work:  # where each one ended
        log = (folder / f"{name}.log").read_text(errors="replace")
        eng = re.findall(r"engage: .*", log)
        findings.append(f"{name}: " + (eng[-1] if eng else "no engage"))
    return findings


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd")
    ap.add_argument("args", nargs="*")
    ap.add_argument("--tag", default="s1")
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--missions")
    a = ap.parse_args()
    if a.cmd == "summary":
        for f in sorted((OUT / a.tag).glob("*/findings.txt")):
            print(f"== {f.parent.name}")
            for l in f.read_text().splitlines():
                if l.strip():
                    print("  " + l[:300])
        return
    save = Path(a.args[0])
    folder = OUT / a.tag / f"{a.cmd}-{save.name.replace('.', '_')}"
    if a.cmd == "bridge":
        f = bridge(save, folder, a.jobs)
    elif a.cmd == "rooms":
        f = rooms(save, folder, a.jobs)
    elif a.cmd == "transporter":
        ms = [int(x) for x in a.missions.split(",")] if a.missions else range(1, 10)
        f = transporter(save, folder, a.jobs, ms)
    elif a.cmd == "warp":
        f = warp(save, folder, a.jobs)
    else:
        raise SystemExit("unknown command " + a.cmd)
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "findings.txt").write_text("\n".join(sorted(set(f))) + "\n")
    print("\n".join(sorted(set(f))))


if __name__ == "__main__":
    main()
