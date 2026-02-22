#!/usr/bin/env python3
import argparse
import subprocess
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent
BIN_DIR = ROOT / "bin"


def run_cmd(name, cmd, expect_success=True):
    print(f"\n=== {name} ===")
    print("+ " + " ".join(cmd))
    completed = subprocess.run(
        cmd,
        cwd=ROOT,
        text=True,
        capture_output=True,
    )
    if completed.stdout:
        print(completed.stdout, end="")
    if completed.stderr:
        print(completed.stderr, end="", file=sys.stderr)

    ok = completed.returncode == 0
    if expect_success and not ok:
        print(f"[FAIL] {name} (exit={completed.returncode})")
    elif not expect_success and ok:
        print(f"[FAIL] {name} expected failure, but succeeded")
        ok = False
    else:
        print(f"[OK] {name} (exit={completed.returncode})")
    return ok, completed.returncode


def build_fork_binaries():
    BIN_DIR.mkdir(exist_ok=True)

    common_flags = [
        "gcc",
        "-fcommon",
        "-Wall",
        "-g",
        "-O0",
        "-std=gnu11",
        "-Wno-unused-but-set-variable",
        "-Wno-unused-variable",
        "-Wno-unused-function",
        "-Wno-format",
        "-include",
        "malloc.h",
        "-I",
        ".",
        "-I",
        "bcst_csapp-main/src",
        "-DDEBUG_INSTRUCTION_CYCLE",
        "-DUSE_PAGETABLE_VA2PA",
    ]

    naive_cmd = common_flags + [
        "-DUSE_FORK_NAIVE_COPY",
        "common/convert.c",
        "algorithm/hashtable.c",
        "algorithm/trie.c",
        "algorithm/array.c",
        "bcst_csapp-main/src/hardware/cpu/isa.c",
        "bcst_csapp-main/src/hardware/cpu/mmu.c",
        "bcst_csapp-main/src/hardware/cpu/inst.c",
        "bcst_csapp-main/src/hardware/cpu/interrupt.c",
        "bcst_csapp-main/src/hardware/memory/dram.c",
        "bcst_csapp-main/src/hardware/memory/swap.c",
        "fork/syscall.c",
        "fork/schedule.c",
        "fork/pagefault.c",
        "fork/process.c",
        "fork/fork.c",
        "test/test_fork.c",
        "-o",
        str(BIN_DIR / "frk_naive.exe"),
    ]

    cow_cmd = common_flags + [
        "-DUSE_FORK_COW",
        "-DVMA_DEBUG",
        "common/convert.c",
        "algorithm/hashtable.c",
        "algorithm/trie.c",
        "algorithm/array.c",
        "algorithm/linkedlist.c",
        "bcst_csapp-main/src/hardware/cpu/isa.c",
        "bcst_csapp-main/src/hardware/cpu/mmu.c",
        "bcst_csapp-main/src/hardware/cpu/inst.c",
        "bcst_csapp-main/src/hardware/cpu/interrupt.c",
        "bcst_csapp-main/src/hardware/memory/dram.c",
        "bcst_csapp-main/src/hardware/memory/swap.c",
        "fork/syscall.c",
        "fork/schedule.c",
        "fork/process.c",
        "fork/pagefault.c",
        "fork/fork.c",
        "fork/vmarea.c",
        "test/test_fork.c",
        "-o",
        str(BIN_DIR / "frk_cow.exe"),
    ]

    results = []
    results.append(run_cmd("build fork naive", naive_cmd)[0])
    results.append(run_cmd("build fork cow", cow_cmd)[0])
    return all(results)


def run_static_analysis():
    checks = []

    if sys.platform.startswith("win"):
        print("[INFO] skip static shell_lab/shell.c on Windows (POSIX signal API unavailable).")
    else:
        shell_cmd = [
            "gcc",
            "-std=gnu11",
            "-fsyntax-only",
            "-fanalyzer",
            "-Wno-unused-parameter",
            "-I",
            ".",
            "shell_lab/shell.c",
        ]
        checks.append(run_cmd("static shell_lab/shell.c", shell_cmd)[0])

    fork_sources = [
        "fork/schedule.c",
        "fork/process.c",
        "fork/pagefault.c",
        "fork/syscall.c",
        "fork/vmarea.c",
    ]
    for src in fork_sources:
        cmd = [
            "gcc",
            "-std=gnu11",
            "-fsyntax-only",
            "-fanalyzer",
            "-I",
            ".",
            src,
        ]
        checks.append(run_cmd(f"static {src}", cmd)[0])

    for macro in ["USE_FORK_NAIVE_COPY", "USE_FORK_COW"]:
        cmd = [
            "gcc",
            "-std=gnu11",
            "-fsyntax-only",
            "-fanalyzer",
            "-I",
            ".",
            "-include",
            "malloc.h",
            f"-D{macro}",
            "fork/fork.c",
        ]
        checks.append(run_cmd(f"static fork/fork.c ({macro})", cmd)[0])

    return all(checks)


def run_runtime_tests():
    results = []

    naive_exe = str(BIN_DIR / "frk_naive.exe")
    cow_exe = str(BIN_DIR / "frk_cow.exe")

    ok_naive, _ = run_cmd("run fork naive", [naive_exe])
    results.append(ok_naive)

    ok_cow, rc_cow = run_cmd("run fork cow", [cow_exe])
    results.append(ok_cow)

    if not ok_cow:
        gdb_cmd = [
            "gdb",
            "-q",
            "-batch",
            "-ex",
            "run",
            "-ex",
            "bt",
            "--args",
            cow_exe,
        ]
        run_cmd("gdb backtrace fork cow", gdb_cmd)
        print(f"[INFO] fork cow runtime failed with exit code {rc_cow}")

    print("[INFO] shell runtime skipped on Windows host (POSIX fork/signal headers unavailable).")
    return all(results)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--build", action="store_true", help="Build fork test binaries.")
    parser.add_argument("--test", action="store_true", help="Run runtime and static tests.")
    parser.add_argument("--all", action="store_true", help="Build and run all tests.")
    args = parser.parse_args()

    if not (args.build or args.test or args.all):
        args.all = True

    ok = True
    if args.build or args.all:
        ok = build_fork_binaries() and ok
    if args.test or args.all:
        ok = run_static_analysis() and ok
        ok = run_runtime_tests() and ok

    if ok:
        print("\nSummary: PASS")
        return 0

    print("\nSummary: FAIL")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
