#!/usr/bin/env python3
"""Phase 1 coverage sweep of the away screens (docs/agent-notes/sweep-plan.md).

  sweep.py screen SAVE WORLD SCREEN [--entrance E] [--tag T]   one screen from a save of that world
  sweep.py world SAVE WORLD [--tag T] [--jobs 4]               every screen and entrance of the world
  sweep.py summary [--tag T]                                    every finding of the sweep so far

For a screen: an arrival run per entrance (AFU_GOTO=world,screen,entrance: objects listed, 30 s of
timers, a save, its state; then the save reloaded and its state compared), then from entrance 0 one
run per object on the screen: every active team member x look, talk, use, get, walk to, and every
carried item used on it, each followed by "home" (back to the screen if it went elsewhere); action
squares (kind 3) are walked onto. Runs go to _to_delete/sweep/p1/<tag>/w<W>s<S>/; every UNHANDLED,
CHECK, FREEZE, crash, time-out and "SWEEP stuck" goes to findings.txt there.
"""
import argparse
import concurrent.futures as cf
import glob
import json
import os
import re
import shutil
import struct
from pathlib import Path

import run as runner

EXTRACTED = runner.ROOT / "Extracted"
OUT = runner.ROOT / "_to_delete" / "sweep" / "p1"
SPEED = "12"
SKIP_NAMES = re.compile(r"^\[?mask|^-empty|^\*")


def game_file(name):
    for d in ("Game", "Files", "Install"):
        for n in (name, name.upper()):
            hits = glob.glob(str(EXTRACTED / d / "**" / n), recursive=True)
            if hits:
                return hits[0]
    return None


def world_screens(world):
    """{screen: number of entrances} from sl%03d.scr"""
    p = game_file("sl%03d.scr" % world)
    if not p:
        return {}
    b = open(p, "rb").read()
    n = struct.unpack_from("<h", b, 0)[0]
    out = {}
    for k in range(n):
        sc, off = struct.unpack_from("<ii", b, 2 + 8 * k)
        pic = b[off + 1:off + 15].split(b"\0")[0].decode("latin-1")
        if pic and not game_file(pic):  # (no picture in the game's files: the screen cannot be reached)
            continue
        out[sc] = b[off + 0x1c] if off + 0x1c < len(b) else 1
    return out


OBJ = re.compile(r"SWEEP obj (\S+) (\S+) kind=(\d+) flags=(\w+) x=(-?\d+) y=(-?\d+) lists=(\d+)/(\d+)/(\d+)/(\d+) trans=(\S+) sprite=(\d) (.*)$")


def parse_objects(log):
    objs = []
    for line in log.splitlines():
        m = OBJ.search(line)
        if m:
            objs.append(dict(id=m[1], where=m[2], kind=int(m[3]), flags=int(m[4], 16), x=int(m[5]), y=int(m[6]),
                             lists=[int(m[i]) for i in range(7, 11)], trans=m[11], sprite=int(m[12]), name=m[13].strip()))
    return objs


def interesting(line):
    # (the engine starts these words a line, after its time: an object named "TUNNEL CHECK 4" is not one)
    return re.search(r"^\s*[0-9.]+ s  (UNHANDLED|CHECK|FREEZE|FATAL)\b|SWEEP stuck|SWEEP bad step", line) is not None


def do_run(name, save, env, script_lines, folder, limit=240):
    folder.mkdir(parents=True, exist_ok=True)
    script = folder / f"{name}.steps"
    script.write_text("\n".join(script_lines) + "\n")
    e = {"AFU_SAVE": str(save), "AFU_SWEEP": str(script), "AFU_SPEED": SPEED, "AFU_CHECK": "1"}
    e.update(env)
    rn = f"{folder.parent.name}-{folder.name}-{name}"
    status, rc, d, flagged = runner.run(rn, e, limit=limit, quiet=True)
    log = (d / "openafu-away.log").read_text(errors="replace") if (d / "openafu-away.log").exists() else ""
    (folder / f"{name}.log").write_text(log)
    for extra in d.glob("*.state"):
        shutil.copy2(extra, folder / extra.name)
    for extra in d.glob("*.sav"):
        shutil.copy2(extra, folder / extra.name)
    shutil.rmtree(d, ignore_errors=True)
    found = [l.split("  ", 1)[-1].strip() for l in log.splitlines() if interesting(l)]
    if status != "exit":
        found.append(f"RUN {status}")
    if "SWEEP done" not in log and status == "exit":
        found.append("RUN ended before its last step")
    return log, found


def sweep_screen(save, world, screen, entrances, tag, jobs=4):
    folder = OUT / tag / f"w{world}s{screen}"
    if (folder / "done.json").exists():
        return json.loads((folder / "done.json").read_text())
    folder.mkdir(parents=True, exist_ok=True)
    findings = []
    objs = []
    # arrival runs, one per entrance
    for ent in range(max(entrances, 1)):
        steps = ["objects", "wait 30", "objects", "save a.sav", "state a.state", "end"]  # (files in the run's folder)
        log, found = do_run(f"arrive{ent}", save, {"AFU_GOTO": f"{world},{screen},{ent}"}, steps, folder)
        findings += [f"arrive e{ent}: {f}" for f in found]
        if ent == 0:
            objs = parse_objects(log.split("SWEEP 2 ")[0]) or parse_objects(log)
        # the save reloaded: same state?
        if (folder / "a.sav").exists():
            (folder / f"arrive{ent}.sav").write_bytes((folder / "a.sav").read_bytes())
            (folder / f"arrive{ent}.state").write_bytes((folder / "a.state").read_bytes()) if (folder / "a.state").exists() else None
            log2, found2 = do_run(f"reload{ent}", folder / f"arrive{ent}.sav", {}, ["state b.state", "end"], folder)
            findings += [f"reload e{ent}: {f}" for f in found2]
            if (folder / "b.state").exists() and (folder / f"arrive{ent}.state").exists():
                a = (folder / f"arrive{ent}.state").read_text().splitlines()
                b = (folder / "b.state").read_text().splitlines()
                # an object loaded on one side only (a script looked it up) is not state: compare the
                # objects both have; the advice is not saved (the original loses it too)
                def oid(x):
                    return x.split()[1] if x.startswith("obj ") else None
                both = {oid(x) for x in a} & {oid(x) for x in b}
                a = [x for x in a if (oid(x) is None or oid(x) in both) and not x.startswith("advice ")]
                b = [x for x in b if (oid(x) is None or oid(x) in both) and not x.startswith("advice ")]
                if a != b:
                    diff = [f"- {x}" for x in a if x not in b][:6] + [f"+ {x}" for x in b if x not in a][:6]
                    findings.append(f"reload e{ent}: state differs after save and reload: " + " ; ".join(diff))
                (folder / "b.state").rename(folder / f"reload{ent}.state")
            for n in ("a.sav", "a.state"):
                (folder / n).unlink(missing_ok=True)
    team = [o for o in objs if o["where"] == "team"]
    crew = [o["id"] for o in team if o["flags"] & 0x20] or [o["id"] for o in team]
    # (the communicator on anything calls the ship and a beam-up ends the run: once, in its own run)
    items = [o["id"] for o in objs if o["where"] == "item" and o["id"] != "0x7002"]
    targets = [o for o in objs if o["where"] in ("screen", "team") and (o["flags"] & 0x20) and not SKIP_NAMES.search(o["name"])]
    # one run per object
    work = []
    for o in targets:
        steps = ["limit 90"]
        for c in crew:
            for ev in ("look", "talk", "use", "get", "walkto"):
                if o["where"] == "team" and ev in ("get", "walkto"):
                    continue
                steps += [f"{ev} {o['id'][2:] if o['id'].startswith('0x') else o['id']} {c[2:]}", "home"]
            for it in (items if c == crew[0] else []):  # (items by one member: who uses them seldom matters)
                steps += [f"useon {it[2:]} {o['id'][2:]} {c[2:]}", "home"]
        if o["kind"] == 3 and o["x"] >= 0:
            steps += [f"walk {o['x']} {o['y']}", "home"]
        steps += ["wait 5", "end"]
        work.append((f"o{o['id'][2:]}", steps))
    if crew:
        work.append(("comm", ["limit 90", f"useself 7002 {crew[0][2:]}", "wait 5", "end"]))

    def go(w):
        name, steps = w
        log, found = do_run(name, save, {"AFU_GOTO": f"{world},{screen},0"}, steps, folder, limit=400)
        return name, found
    with cf.ThreadPoolExecutor(jobs) as ex:
        for name, found in ex.map(go, work):
            findings += [f"{name}: {f}" for f in found]
    result = {"world": world, "screen": screen, "entrances": entrances, "objects": len(targets), "crew": crew, "items": items,
              "findings": sorted(set(findings))}
    (folder / "findings.txt").write_text("\n".join(result["findings"]) + "\n")
    (folder / "done.json").write_text(json.dumps(result, indent=1))
    return result


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd")
    ap.add_argument("args", nargs="*")
    ap.add_argument("--tag", default="p1")
    ap.add_argument("--entrances", type=int)
    ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    if a.cmd == "screen":
        save, world, screen = a.args[0], int(a.args[1]), int(a.args[2])
        ents = a.entrances or world_screens(world).get(screen, 1)
        r = sweep_screen(save, world, screen, ents, a.tag, a.jobs)
        print(json.dumps(r, indent=1))
    elif a.cmd == "world":
        save, world = a.args[0], int(a.args[1])
        for screen, ents in sorted(world_screens(world).items()):
            r = sweep_screen(save, world, screen, ents, a.tag, a.jobs)
            print(f"w{world}s{screen}: {r['objects']} objects, {len(r['findings'])} findings", flush=True)
    elif a.cmd == "summary":
        for f in sorted((OUT / a.tag).glob("w*s*/findings.txt")):
            lines = [l for l in f.read_text().splitlines() if l.strip()]
            if lines:
                print(f"== {f.parent.name}")
                for l in lines:
                    print("  " + l[:300])


if __name__ == "__main__":
    main()
