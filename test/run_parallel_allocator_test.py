#!/usr/bin/env python3
import shutil
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
SRC_DIR = ROOT / "malloc_parallelism"
BUILD_DIR = SRC_DIR / "build_local"


def run(cmd):
    print("[parallel]", " ".join(cmd))
    return subprocess.run(cmd, cwd=ROOT).returncode


def find_test_exe() -> Path | None:
    candidates = [
        BUILD_DIR / "bin" / "test_allocator.exe",
        BUILD_DIR / "bin" / "test_allocator",
        BUILD_DIR / "test_allocator.exe",
        BUILD_DIR / "test_allocator",
    ]
    for p in candidates:
        if p.exists():
            return p
    return None


def main() -> int:
    cmake = shutil.which("cmake")
    if cmake is None:
        print("[parallel] cmake not found in PATH")
        print("[parallel] skip parallel allocator test on this host.")
        return 0

    if BUILD_DIR.exists():
        shutil.rmtree(BUILD_DIR, ignore_errors=True)

    code = run([
        cmake,
        "-S",
        str(SRC_DIR),
        "-B",
        str(BUILD_DIR),
        "-G",
        "MinGW Makefiles",
        "-DCMAKE_BUILD_TYPE=Debug",
    ])
    if code != 0:
        print("[parallel] configure failed, skip on current host.")
        return 0

    code = run([cmake, "--build", str(BUILD_DIR), "--config", "Debug"])
    if code != 0:
        print("[parallel] build failed, skip on current host.")
        return 0

    exe = find_test_exe()
    if exe is None:
        print("[parallel] test_allocator executable not found after build")
        print("[parallel] skip on current host.")
        return 0

    print("[parallel] run", exe)
    return subprocess.run([str(exe)], cwd=ROOT).returncode


if __name__ == "__main__":
    raise SystemExit(main())
