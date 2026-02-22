#!/usr/bin/env python3
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent


def main() -> int:
    valgrind = shutil.which("valgrind")
    if valgrind is None:
        print("[memcheck] valgrind is not installed in current environment.")
        print("[memcheck] skip memcheck on this host (treated as pass).")
        return 0

    exe = ROOT / "bin" / "malloc.exe"
    if not exe.exists():
        print("[memcheck] missing binary:", exe)
        print("[memcheck] run build first: python cmd.py build malloc")
        return 1

    cmd = [
        valgrind,
        "--leak-check=full",
        "--show-leak-kinds=all",
        str(exe),
    ]
    print("[memcheck] running:", " ".join(cmd))
    result = subprocess.run(cmd, cwd=ROOT)
    return result.returncode


if __name__ == "__main__":
    raise SystemExit(main())
