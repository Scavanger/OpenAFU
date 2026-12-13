#!/usr/bin/env python3
"""Run the original game (afu-dos-run) from one of our savegame files, for checking a finding.

  emu.py NAME SAVE [--secs 20] [--events "ms:m:x:y:b,ms:k:code,ms:s,..."] [--probe addr,addr] [--call f:a:..]

SAVE (a savegame.N or F12 .sav, ours or the maintainer's) is put in the emulator's savegame.9 and loaded from
the pause menu on the bridge (state _to_delete/sweep/emu/m.93000.state: Esc on the bridge after the
intro, made on this PC 2026-12-13). Event times are ms after the load has finished (LOAD_MS after
the menu state); "ms:s" saves a picture NAME.<ms>.png. Output: _to_delete/sweep/emu/runs/NAME/.
Mouse events: "ms:c:x:y" is a full click (move, press, release), expanded here.
"""
import argparse
import os
import shutil
import subprocess
from pathlib import Path

import bmp
import run as runner

EMU = runner.ROOT / "_to_delete" / "sweep" / "emu"
DOSRUN = runner.ROOT / "build-playtest" / "tests" / "Release" / "afu-dos-run.exe"
MENU_STATE = EMU / "m.93000.state"
MENU_MS = 93000
LOAD_MS = 8000  # from the menu state to the loaded game (Load, row 9, Load, the game reads the save)
EXTR = runner.ROOT / "Extracted"


def expand(events, base):
    out = []
    for e in filter(None, events.split(",")):
        f = e.split(":")
        t = int(float(f[0])) + base
        if f[1] == "c":  # click
            x, y = f[2], f[3]
            out += [f"{t}:m:{x}:{y}:0", f"{t + 80}:m:{x}:{y}:1", f"{t + 200}:m:{x}:{y}:0"]
        elif f[1] == "r":  # right click
            x, y = f[2], f[3]
            out += [f"{t}:m:{x}:{y}:0", f"{t + 80}:m:{x}:{y}:2", f"{t + 200}:m:{x}:{y}:0"]
        elif f[1] == "x":  # AFU_CALL (the emulator's "c")
            out.append(":".join([str(t), "c"] + f[2:]))
        else:
            out.append(":".join([str(t)] + f[1:]))
    return out


def run(name, save, secs=20, events="", probe=None, call=None, extra_env=None):
    d = EMU / "runs" / name
    if d.exists():
        shutil.rmtree(d)
    (d / "w" / "savegame").mkdir(parents=True)
    for f in (EMU / "w" / "savegame").iterdir():
        shutil.copy2(f, d / "w" / "savegame" / f.name)
    shutil.copy2(save, d / "w" / "savegame" / "savegame.9")
    t0 = MENU_MS
    # Load, row 9 (y 68 + 21 * 8), Load
    ev = expand("300:c:205:265,1300:c:200:236,2300:c:205:265", t0)
    ev += expand(events, t0 + LOAD_MS)
    ev.sort(key=lambda s: float(s.split(":")[0]))
    env = dict(os.environ)
    env.update(AFU_GAME=str(EXTR / "Files"), AFU_LOAD=str(MENU_STATE), AFU_EVENTS=",".join(ev))
    if probe:
        env["AFU_PROBE"] = probe
    if call:
        env["AFU_CALL"] = call
    if extra_env:
        env.update(extra_env)
    total = LOAD_MS / 1000 + secs
    with open(d / "out.txt", "wb") as out:
        subprocess.run([str(DOSRUN), str(EXTR / "Install" / "STTNG.OVL"), str(d / "w"), f"+{total:.1f}", str(d / name),
                        str(EXTR / "Game"), str(EXTR / "Files"), str(EXTR / "Install")], env=env, stdout=out, stderr=subprocess.STDOUT,
                       timeout=900)
    for p in sorted(d.glob(f"{name}.*.ppm")):
        ms = int(p.name.split(".")[1]) - t0 - LOAD_MS
        w, h, rows = bmp.read(str(p))
        bmp.write_png(str(d / f"{name}.{ms}.png"), w, h, rows)
        p.unlink()
    return d


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("name")
    ap.add_argument("save")
    ap.add_argument("--secs", type=float, default=20)
    ap.add_argument("--events", default="")
    ap.add_argument("--probe")
    ap.add_argument("--call")
    a = ap.parse_args()
    d = run(a.name, a.save, a.secs, a.events, a.probe, a.call)
    print(d)
    for p in sorted(d.glob("*.png")):
        print(" ", p.name)
