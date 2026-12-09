#!/usr/bin/env python3
"""Enforces NOC (max characters per line) and LOC (max lines per file) limits."""

import argparse
import glob
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description="Check line length (NOC) and file line count (LOC) limits.")
    parser.add_argument("--max-chars", type=int, default=120, help="Maximum characters per line (default: 120)")
    parser.add_argument("--max-lines", type=int, default=500, help="Maximum lines per file (default: 500)")
    args = parser.parse_args()

    files = sorted(
        glob.glob("src/**/*.[ch]*", recursive=True)
        + glob.glob("tests/*.cpp")
        + ["main.cpp"]
    )

    violations = []
    for path in files:
        with open(path, "r", encoding="utf-8") as fh:
            lines = fh.readlines()

        if len(lines) > args.max_lines:
            violations.append(f"{path}: {len(lines)} lines exceeds max {args.max_lines} LOC")

        for lineno, raw in enumerate(lines, 1):
            text = raw.rstrip("\r\n")
            if len(text) > args.max_chars:
                violations.append(
                    f"{path}:{lineno}: {len(text)} chars exceeds max {args.max_chars} NOC"
                )

    if violations:
        print("Line limit check FAILED:", file=sys.stderr)
        for v in violations:
            print(f"  {v}", file=sys.stderr)
        return 1

    print(
        f"Line limit check PASSED: {len(files)} files checked "
        f"(<= {args.max_chars} chars/line, <= {args.max_lines} lines/file)."
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
