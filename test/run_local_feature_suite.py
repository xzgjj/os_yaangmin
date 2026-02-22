#!/usr/bin/env python3
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent


def run_step(name: str, cmd: list[str]) -> tuple[str, int]:
    print(f"\n=== {name} ===")
    print("+", " ".join(cmd))
    rc = subprocess.run(cmd, cwd=ROOT).returncode
    print(f"[{name}] exit={rc}")
    return name, rc


def main() -> int:
    results: list[tuple[str, int]] = []

    # Available tests from local cmd+test setup (excluding bcst_csapp-main)
    results.append(run_step("build_malloc", ["python", "cmd.py", "build", "malloc"]))
    results.append(run_step("test_malloc", ["python", "cmd.py", "test", "malloc"]))
    results.append(run_step("build_bst", ["python", "cmd.py", "build", "bst"]))
    results.append(run_step("test_bst", ["python", "cmd.py", "test", "bst"]))
    results.append(run_step("build_rbt", ["python", "cmd.py", "build", "rbt"]))
    results.append(run_step("test_rbt", ["python", "cmd.py", "test", "rbt"]))
    results.append(run_step("build_shell_unit", ["python", "cmd.py", "build", "shell_unit"]))
    results.append(run_step("test_shell_unit", ["python", "cmd.py", "test", "shell_unit"]))
    results.append(run_step("build_fork_syntax", ["python", "cmd.py", "build", "fork_syntax"]))
    results.append(run_step("build_link_syntax", ["python", "cmd.py", "build", "link_syntax"]))
    results.append(run_step("build_cache_syntax", ["python", "cmd.py", "build", "cache_syntax"]))
    results.append(run_step("test_parallel_allocator", ["python", "cmd.py", "test", "parallel_allocator"]))

    print("\n=== summary ===")
    fail = 0
    for name, rc in results:
        status = "PASS" if rc == 0 else "FAIL"
        print(f"{name}: {status}")
        if rc != 0:
            fail += 1

    if fail != 0:
        print(f"Suite failed: {fail} step(s) failed.")
        return 1

    print("Suite passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
