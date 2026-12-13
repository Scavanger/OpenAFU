"""Scripted regression scenes (docs/agent-notes/sweep-plan.md, regression set).

  scenes.py TAG [--exe PATH] [--against OLDTAG]

disruptor: the maintainer's slot 9 backup savegame.9.before-unity-fix, sent to world 2 screen 10 (AFU_GOTO), clicks
2000:(123,319) 9000:(15,330) 14000:(630,330): the disruptor fall, the team out to screen 9 and back.
Pictures at 1.5, 8, 12.5 and 18 s go to _to_delete/sweep/scenes/TAG/<scene>_<ms>.bmp (and .png); with --against
each is compared with the same picture of OLDTAG.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import bmp  # noqa: E402
import run as runner  # noqa: E402

SAVES = runner.ROOT / "OpenAFU-game" / "save" / "savegame"
SCENES = {
    "disruptor": dict(save=SAVES / "savegame.9.before-unity-fix", limit=40,
                      env={"AFU_GOTO": "2,10", "AFU_CLICK": "2000,123,319;9000,15,330;14000,630,330"},
                      shots=[1500, 8000, 12500, 18000]),
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tag")
    ap.add_argument("--exe")
    ap.add_argument("--against")
    a = ap.parse_args()
    out = runner.ROOT / "_to_delete" / "sweep" / "scenes" / a.tag
    out.mkdir(parents=True, exist_ok=True)
    lines = []
    for name, sc in SCENES.items():
        env = dict(os.environ)
        if a.exe:
            env["SWEEP_EXE"] = str(Path(a.exe).resolve())
        args = [sys.executable, str(HERE / "run.py"), f"scene-{a.tag}-{name}", "--limit", str(sc["limit"]),
                f"AFU_SAVE={sc['save']}", "AFU_SHOTS=s:" + ",".join(map(str, sc["shots"]))]
        args += [f"{k}={v}" for k, v in sc["env"].items()]
        r = subprocess.run(args, env=env, capture_output=True, text=True)
        lines.append(f"{name}: {r.stdout.strip()}")
        rd = runner.ROOT / "_to_delete" / "sweep" / "runs" / f"scene-{a.tag}-{name}"
        for ms in sc["shots"]:
            src = rd / f"s_{ms}.bmp"
            dst = out / f"{name}_{ms}.bmp"
            if not src.exists():
                lines.append(f"  {ms}: no picture")
                continue
            shutil.copyfile(src, dst)
            bmp.write_png(dst.with_suffix(".png"), *bmp.read(dst))
            if a.against:
                old = runner.ROOT / "_to_delete" / "sweep" / "scenes" / a.against / dst.name
                n = bmp.diff(old, dst) if old.exists() else None
                lines.append(f"  {ms}: " + ("no old picture" if n is None else f"{n} pixels differ"))
    (out / "summary.txt").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
