#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Ember contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Counts how well a PGO profile fits a build, from clang's warnings in the build log.

    pgo_summary.py <build log> <list of Fritchii-only sources>   prints Markdown

Functions are counted once each: one with external linkage by its name, any other (static, in an
anonymous namespace, C) by source file and name. A missing profile in a file that only Fritchii has
is reported apart: Lichii's profile cannot cover it, however fresh it is.
"""
import re
import sys

MISMATCH = re.compile(r"warning: (.*?): function control flow change detected \(hash mismatch\) (\S+)"
                      r"(?:.*? up to (\d+) count discarded)?")
MISSING = re.compile(r"warning: (.*?): no profile data available for function (\S+)")


def source(path):
    path = path.replace("\\", "/")
    at = path.find("/src/")  # the first: dynarmic has a src/ of its own
    return path[at + 1:] if at >= 0 else path


def key(path, name):
    if name.startswith("?") and "?A0x" not in name:
        return name
    return f"{path}:{name}"


def count(lines, only_fritchii):
    mismatch, with_counts, shared, own = set(), set(), set(), set()
    for line in lines:
        if found := MISMATCH.search(line):
            k = key(source(found[1]), found[2])
            mismatch.add(k)
            if int(found[3] or 0) > 0:
                with_counts.add(k)
        elif found := MISSING.search(line):
            path = source(found[1])
            (own if path in only_fritchii else shared).add(key(path, found[2]))
    return {"mismatch": len(mismatch), "with_counts": len(with_counts), "shared": len(shared - own),
            "own": len(own)}


def main():
    with open(sys.argv[2], encoding="utf-8") as f:
        only = {line.strip() for line in f if line.strip()}
    with open(sys.argv[1], encoding="utf-8", errors="replace") as f:
        c = count(f, only)
    print("### PGO profile match\n")
    print("The profile was trained on Lichii, not on this tree. Functions without a match are compiled "
          "as in a build without PGO.\n")
    print("| Functions | Count |\n| --- | ---: |")
    print(f"| Profile discarded, code changed since training | {c['mismatch']} |")
    print(f"| Of them, with nonzero counts (hot code losing its profile) | {c['with_counts']} |")
    print(f"| No profile, in source files Lichii also has | {c['shared']} |")
    print(f"| No profile, in source files only Fritchii has | {c['own']} |")
    if c["shared"] + c["own"] == 0:
        print("\n**No missing-profile warnings at all: the reporting flags did not reach the build, "
              "so these numbers mean nothing.**")


if __name__ == "__main__":
    main()
