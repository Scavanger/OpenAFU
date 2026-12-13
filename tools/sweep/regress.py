#!/usr/bin/env python3
"""The sweep's regression set: load every one of the maintainer's slots (0..9) and every F12 snapshot, 4 s each,
with AFU_CHECK=1, keep a screenshot, and compare with an earlier run of the set.

  regress.py TAG [--exe PATH] [--against OLDTAG] [--jobs 4] [--only NAME,NAME]

Results: OpenAFU/_to_delete/sweep/regress/TAG/<name>.bmp and summary.txt (status, flagged lines).
With --against: pixel differences per picture (diff pictures as <name>.diff.png).
"""
import argparse
import concurrent.futures as cf
import shutil
from pathlib import Path

import run as runner
import bmp

SAVES = runner.ROOT / "OpenAFU-game" / "save"
OUT = runner.ROOT / "_to_delete" / "sweep" / "regress"


def cases():
    out = [(f"slot{n}", SAVES / "savegame" / f"savegame.{n}") for n in range(10)]
    out += [(p.stem, p) for p in sorted(SAVES.glob("f12-*.sav"))]
    return out


def one(tag, name, path, exe):
    rn = f"rg-{tag}-{name}"
    status, rc, d, flagged = runner.run(rn, {"AFU_SAVE": str(path), "AFU_SHOTS": "s:4000", "AFU_CHECK": "1"},
                                        limit=45, exe=exe, quiet=True)
    dst = OUT / tag
    shot = d / "s_4000.bmp"
    if shot.exists():
        shutil.copy2(shot, dst / f"{name}.bmp")
    shutil.copy2(d / "openafu-away.log", dst / f"{name}.log") if (d / "openafu-away.log").exists() else None
    shutil.rmtree(d, ignore_errors=True)
    return name, status, flagged


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tag")
    ap.add_argument("--exe", default=str(runner.DEFAULT_EXE))
    ap.add_argument("--against")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--only")
    a = ap.parse_args()
    (OUT / a.tag).mkdir(parents=True, exist_ok=True)
    todo = cases()
    if a.only:
        keep = set(a.only.split(","))
        todo = [c for c in todo if c[0] in keep]
    lines = []
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        for name, status, flagged in ex.map(lambda c: one(a.tag, c[0], c[1], a.exe), todo):
            uniq = list(dict.fromkeys(l.split("  ", 1)[-1].strip() for l in flagged))
            lines.append(f"{name}: {status}" + "".join(f"\n    {u[:300]}" for u in uniq))
    if a.against:
        lines.append("--- pictures against " + a.against)
        for name, _ in todo:
            new, old = OUT / a.tag / f"{name}.bmp", OUT / a.against / f"{name}.bmp"
            if not new.exists() or not old.exists():
                lines.append(f"{name}: missing picture")
                continue
            n = bmp.diff(str(old), str(new), str(OUT / a.tag / f"{name}.diff.png"))
            if n == 0:
                (OUT / a.tag / f"{name}.diff.png").unlink(missing_ok=True)
            lines.append(f"{name}: {n} pixels differ")
    text = "\n".join(lines)
    (OUT / a.tag / "summary.txt").write_text(text + "\n")
    print(text)


if __name__ == "__main__":
    main()
