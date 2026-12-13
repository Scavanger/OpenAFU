"""Sort a sweep tag's findings: objects a player can reach (a picture, an action square or a talk/look
square) first, set-up controllers (no picture, no square) after, then reload and other findings.

  triage.py TAG [--all]
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3] / "_to_delete" / "sweep" / "p1"
SKIP = ("advice ",)  # (not saved: the original loses it too, F11)


def objects(folder):
    info = {}
    for log in folder.glob("*.log"):
        for line in log.read_text(errors="replace").splitlines():
            m = re.search(r"SWEEP obj (0x[0-9a-f]+) \S+ kind=(\d) flags=\S+ x=\S+ y=\S+ lists=\S+ trans=(\S+) sprite=(\d) ?(.*)", line)
            if m and m.group(1) not in info:
                info[m.group(1)] = (int(m.group(2)), m.group(3), m.group(4) == "1", m.group(5))
        if info:
            break
    return info


def main():
    tag = sys.argv[1]
    show_all = "--all" in sys.argv
    reach, ctrl, other = [], [], []
    for folder in sorted((ROOT / tag).iterdir(), key=lambda p: [int(x) for x in re.findall(r"\d+", p.name)]):
        f = folder / "findings.txt"
        if not f.exists():
            continue
        info = objects(folder)
        for line in f.read_text(errors="replace").splitlines():
            if any(s in line for s in SKIP):
                continue
            if re.search(r"\d s  (?!UNHANDLED|CHECK|FREEZE|SWEEP stuck|SWEEP bad)", line):
                continue  # (an object named "... CHECK ..." flagged by the old match)
            m = re.match(r"o([0-9a-f]+): (.*)", line)
            if not m:
                other.append(f"{folder.name} {line}")
                continue
            oid = "0x" + m.group(1)
            kind, trans, sprite, name = info.get(oid, (0, "-1", False, "?"))
            entry = f"{folder.name} {oid} [{name[:24]}] {m.group(2)}"
            (reach if sprite or trans != "-1" or kind in (2, 3) else ctrl).append(entry)
    for title, rows in (("reachable", reach), ("controllers", ctrl), ("other", other)):
        print(f"== {title}: {len(rows)}")
        for r in rows if show_all or title != "controllers" else rows[:10]:
            print("  " + r[:220])


if __name__ == "__main__":
    main()
