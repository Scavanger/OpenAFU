#!/usr/bin/env python3
"""Conversation branches (docs/agent-notes/sweep-plan-2.md, coverage item 3): fork the game at every choice.

  fork.py one SAVE "STEP" [--goto W,S] [--name N] [--depth 6] [--runs 40] [--tag T]
  fork.py p4 [--tag T]      every distinct conversation with a choice that part 1's world sweep (tag p4) reached
  fork.py list FILE [--tag T]   lines "name|save|goto|step" (goto may be empty)
  fork.py summary [--tag T]

A run is: answer a1 .. ak, STEP, then the conversation runs to its end (choices after the given answers take the
driver's default: the first option, or the next one of a box seen before). Each run's log lists its choices
("SWEEP choice N options, picked k"); for every choice after the given prefix and every option not taken there, a
new run with that prefix is queued, breadth first, up to --depth choices deep and --runs runs. The tree is complete
when the queue empties within the limits. Results: _to_delete/sweep/p2/<tag>/fork/<name>/ (one log per run,
findings.txt, tree.json: every path run, the conversations and situations seen).
"""
import argparse
import collections
import concurrent.futures as cf
import json
import re
from pathlib import Path

import run as runner
import ship

OUT = runner.ROOT / "_to_delete" / "sweep" / "p2"
CHOICE = re.compile(r"SWEEP (choice|request) (\d+) options, picked (\d+):(.*)$")
CONV = re.compile(r"conversation (\d+,\d+,\d+)")
P4_SAVES = {2: "slot4", 3: "slot1", 4: "f12-119", 5: "slot2", 6: "slot8", 7: "f12-145"}


def save_path(name):
    g = runner.ROOT / "OpenAFU-game" / "save"
    return g / "savegame" / f"savegame.{name[4:]}" if name.startswith("slot") else g / f"{name}.sav"


def fork_one(name, save, step, goto, folder, depth=6, max_runs=40, jobs=6):
    folder.mkdir(parents=True, exist_ok=True)
    env = {"AFU_GOTO": goto} if goto else {}
    queue = collections.deque([()])
    done = {}
    findings, convs = [], set()
    truncated = False
    while queue:
        batch = []
        while queue and len(done) + len(batch) < max_runs and len(batch) < jobs:
            batch.append(queue.popleft())
        if not batch:
            truncated = True
            break

        def go(prefix):
            steps = ["limit 150"] + (["answer " + " ".join(map(str, prefix))] if prefix else []) + [step, "wait 10", "end"]
            rn = "r" + ("_".join(map(str, prefix)) or "root")
            log, found = ship.do_run(rn, save, steps, folder, env, limit=300)
            return prefix, rn, log, found
        with cf.ThreadPoolExecutor(jobs) as ex:
            results = list(ex.map(go, batch))
        for prefix, rn, log, found in results:
            choices = [(int(m[2]), int(m[3]), m[4].strip()) for m in map(CHOICE.search, log.splitlines()) if m]
            seen = sorted(set(CONV.findall(log)))
            convs.update(seen)
            done[prefix] = {"run": rn, "choices": choices, "conversations": seen, "found": found}
            findings += [f"{rn}: {f}" for f in found]
            for j in range(len(prefix), min(len(choices), depth)):
                n, k, _ = choices[j]
                base = tuple(c[1] for c in choices[:j])
                for o in range(n):
                    if o != k:
                        p = base + (o,)
                        if p not in done and p not in queue:
                            queue.append(p)
    if queue:
        truncated = True
    tree = {"name": name, "save": str(save), "step": step, "goto": goto, "runs": len(done), "complete": not truncated,
            "left": [list(p) for p in queue], "conversations": sorted(convs),
            "paths": {"/".join(map(str, p)) or "root": v for p, v in done.items()}}
    (folder / "tree.json").write_text(json.dumps(tree, indent=1))
    findings = sorted(set(findings))
    (folder / "findings.txt").write_text("\n".join(findings) + "\n")
    return tree, findings


def p4_list():
    """one start per distinct (screen, conversation) that reached a choice in the p4 world sweep"""
    out, seen = [], set()
    for f in sorted((runner.ROOT / "_to_delete" / "sweep" / "p1" / "p4").glob("w*s*/o*.log")):
        w, s = map(int, re.match(r"w(\d+)s(\d+)", f.parent.name).groups())
        step, conv = None, None
        for line in f.read_text(errors="replace").splitlines():
            body = ship.body_of(line)
            m = re.match(r"SWEEP \d+ (look|talk|use|get|walkto|useon) (.*)$", body)
            if m:
                step, conv = f"{m[1]} {m[2]}", None
            m = CONV.search(body)
            if m and conv is None:
                conv = m[1]
            if body.startswith("SWEEP choice") and step:
                key = (w, s, conv or step)
                if key not in seen:
                    seen.add(key)
                    out.append((f"w{w}s{s}-{(conv or 'x').replace(',', '_')}-{step.split()[0]}", save_path(P4_SAVES[w]), f"{w},{s},0", step))
                step = None
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd")
    ap.add_argument("args", nargs="*")
    ap.add_argument("--tag", default="s1")
    ap.add_argument("--goto", default="")
    ap.add_argument("--name")
    ap.add_argument("--depth", type=int, default=6)
    ap.add_argument("--runs", type=int, default=40)
    ap.add_argument("--jobs", type=int, default=6)
    a = ap.parse_args()
    base = OUT / a.tag / "fork"
    if a.cmd == "summary":
        for t in sorted(base.glob("*/tree.json")):
            j = json.loads(t.read_text())
            fs = [l for l in (t.parent / "findings.txt").read_text().splitlines() if l.strip()]
            print(f"{j['name']}: {j['runs']} runs, {'complete' if j['complete'] else 'NOT complete (%d left)' % len(j['left'])}, "
                  f"conversations {' '.join(j['conversations'])}, {len(fs)} findings")
            for l in fs:
                print("   " + l[:250])
        return
    if a.cmd == "one":
        starts = [(a.name or re.sub(r"\W+", "_", a.args[1]), Path(a.args[0]), a.goto, a.args[1])]
    elif a.cmd == "p4":
        starts = [(n, s, g, st) for n, s, g, st in p4_list()]
    elif a.cmd == "list":
        starts = []
        for line in Path(a.args[0]).read_text().splitlines():
            if line.strip() and not line.startswith("#"):
                n, s, g, st = line.split("|")
                starts.append((n, Path(s), g, st))
    else:
        raise SystemExit("unknown command")
    for n, s, g, st in starts:
        if (base / n / "tree.json").exists():
            continue
        tree, found = fork_one(n, s, st, g, base / n, a.depth, a.runs, a.jobs)
        print(f"{n}: {tree['runs']} runs, {'complete' if tree['complete'] else 'not complete'}, {len(found)} findings", flush=True)


if __name__ == "__main__":
    main()
