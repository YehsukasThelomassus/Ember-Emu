# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later

"""Runs a Catch2 program in groups of test cases, each group in a process of its own.

A case that crashes takes only its group down; the group's cases then run one by one, so the report names
the one that crashed. Usage: run_tests.py <program> [--groups N] [--timeout seconds]
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile


def quoted(name: str) -> str:
    """The name as a filter. Catch2 also reads commas and brackets inside the quotes."""
    return '"' + re.sub(r'([\\",\[\]])', r"\\\1", name) + '"'


def run(command: list[str], timeout: int) -> tuple[int | str, str]:
    try:
        done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        return done.returncode, done.stdout.decode("utf-8", "replace")
    except subprocess.TimeoutExpired as error:
        return "timeout", (error.stdout or b"").decode("utf-8", "replace")


def crashed(code: int | str) -> bool:
    """Catch2 itself answers with 0, or up to 255; Windows' exception codes are far above, signals below 0."""
    return code == "timeout" or not 0 <= code <= 255


def show(code: int | str) -> str:
    return code if isinstance(code, str) else f"exit code {code & 0xFFFFFFFF:#x}"


def main() -> int:
    options = argparse.ArgumentParser()
    options.add_argument("program")
    options.add_argument("--groups", type=int, default=24)
    options.add_argument("--timeout", type=int, default=300)
    args = options.parse_args()

    program = os.path.abspath(args.program)
    code, listing = run([program, "--list-tests", "--verbosity", "quiet"], args.timeout)
    names = [line for line in listing.splitlines() if line.strip()]
    if code != 0 or not names:
        print(listing, f"The list of tests could not be read: {show(code)}")
        return 1

    bad: list[str] = []
    size = -(-len(names) // args.groups)
    with tempfile.TemporaryDirectory() as folder:
        def cases(chosen: list[str]) -> tuple[int | str, str]:
            path = os.path.join(folder, "cases.txt")
            with open(path, "w", encoding="utf-8", newline="\n") as file:
                file.writelines(quoted(name) + "\n" for name in chosen)
            # 4: every case was skipped, for example without a Vulkan driver.
            code, text = run([program, "--input-file", path, "--order", "decl"], args.timeout)
            return (0 if code == 4 and "skipped" in text and "failed" not in text else code), text

        for start in range(0, len(names), size):
            group = names[start:start + size]
            code, text = cases(group)
            print(f"{start + 1}-{start + len(group)}: {'passed' if code == 0 else show(code)}", flush=True)
            if code == 0:
                continue
            if not crashed(code):
                print(text, flush=True)
                bad.append(f"cases {start + 1}-{start + len(group)}: see above")
                continue
            alone = 0
            for name in group:
                code, text = cases([name])
                if code != 0:
                    alone += 1
                    bad.append(f"{name}: {show(code)}")
                    print(f"--- {name}: {show(code)}\n{text}", flush=True)
            if not alone:
                bad.append(f"cases {start + 1}-{start + len(group)}: crash together, not one by one")

    print(f"{len(names)} test cases, {len(bad)} problems")
    for line in bad:
        print("  " + line)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
