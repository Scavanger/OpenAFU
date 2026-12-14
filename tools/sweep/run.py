#!/usr/bin/env python3
"""Run the game (openafu) headless under a hard time limit, in its own folder.

Each run gets a folder (exe copy + openafu.ini) so its openafu.log does not mix with others,
SDL dummy video/audio, and is killed if it has not exited after --limit seconds (a frozen run
ignores a polite stop). Prints a one-line summary and the log's UNHANDLED / CHECK / FREEZE lines.

  run.py NAME [--limit 60] [--exe PATH] [ENV=VALUE ...]

Env values are passed through as is (AFU_SAVE, AFU_GOTO, AFU_CLICK, AFU_SHOTS, AFU_SWEEP, ...).
Runs go to OpenAFU/_to_delete/sweep/runs/NAME. Exit code: 0 exited, 2 killed (timeout), 3 crashed.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve()
REPO = HERE.parents[2]                     # OpenAFU-Source Code
ROOT = REPO.parent                         # OpenAFU
DEFAULT_EXE = Path(os.environ.get("SWEEP_EXE", ROOT / "build-playtest" / "src" / "platform" / "Release" / "openafu.exe"))
RUNS = ROOT / "_to_delete" / "sweep" / "runs"
INI = ROOT / "OpenAFU-game" / "openafu.ini"
FLAGS = re.compile(r"^\s*[0-9.]+ s  (UNHANDLED|CHECK|FREEZE|FATAL)\b")


def prepare(name, exe):
    d = RUNS / name
    if d.exists():
        shutil.rmtree(d, ignore_errors=True)
    d.mkdir(parents=True, exist_ok=True)
    shutil.copy2(exe, d / "openafu.exe")
    if exe.with_suffix(".pdb").exists():  # (names in backtraces)
        shutil.copy2(exe.with_suffix(".pdb"), d / "openafu.pdb")
    # the game copy (game= or data= lines) only (no away_save or films): tests say what they want through the environment
    lines = [l for l in INI.read_text().splitlines() if l.startswith(("game=", "data=", "program=", "native"))]
    lines.append("startup=off")
    lines.append("launcher=off")  # (the launcher waits for a person on every start)
    lines.append("movies=off")
    (d / "openafu.ini").write_text("\n".join(lines) + "\n")
    (d / "save" / "savegame").mkdir(parents=True, exist_ok=True)
    return d


def run(name, env_pairs, limit=60, exe=DEFAULT_EXE, quiet=False):
    d = prepare(name, Path(exe))
    env = dict(os.environ)
    env.update(SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy")
    env["AFU_SAVEDIR"] = str(d / "save" / "savegame")
    env["AFU_FREEZE_EXIT"] = "1"  # the watchdog ends a frozen run (exit code 70) after logging FREEZE
    env.update(env_pairs)
    t0 = time.time()
    p = subprocess.Popen([str(d / "openafu.exe")], cwd=str(d), env=env,
                         stdout=open(d / "stdout.txt", "wb"), stderr=open(d / "stderr.txt", "wb"))
    status = "exit"
    try:
        rc = p.wait(timeout=limit)
        if rc == 70:
            status = "FREEZE"
        elif rc < 0 or rc >= 0xC0000000:  # Windows exception codes (access violation, abort)
            status = f"crash({rc & 0xffffffff:#x})"
    except subprocess.TimeoutExpired:
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(p.pid)], capture_output=True)
        p.wait()
        rc = None
        status = "TIMEOUT"
    dt = time.time() - t0
    log = d / "openafu.log"
    flagged = []
    if log.exists():
        for line in log.read_text(errors="replace").splitlines():
            if FLAGS.search(line):
                flagged.append(line)
    if not quiet:
        print(f"{name}: {status} rc={rc} {dt:.1f}s flagged={len(flagged)}")
        seen = set()
        for l in flagged:
            if l not in seen:
                seen.add(l)
                print("  " + l[:240])
    return status, rc, d, flagged


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("name")
    ap.add_argument("--limit", type=float, default=60)
    ap.add_argument("--exe", default=str(DEFAULT_EXE))
    ap.add_argument("env", nargs="*")
    a = ap.parse_intermixed_args()
    pairs = dict(e.split("=", 1) for e in a.env)
    status, rc, d, flagged = run(a.name, pairs, a.limit, a.exe)
    sys.exit({"exit": 0, "TIMEOUT": 2, "FREEZE": 4}.get(status, 3))


if __name__ == "__main__":
    main()
