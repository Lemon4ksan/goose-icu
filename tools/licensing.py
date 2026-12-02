#!/usr/bin/env python3

# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026 Lemon4ksan

"""
tools/licensing.py
Automated Apache-2.0 SPDX license header validation and formatting for goose-icu.

Usage:
    python tools/licensing.py              # Apply license headers to all source files
    python tools/licensing.py --check      # Verify that all files have valid headers (CI mode)
    python tools/licensing.py --dry-run    # Preview changes without modifying files
    python tools/licensing.py --ext .goose # Process only .goose files
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

COMMENT_STYLES: dict[str, str] = {
    ".goose": "//",
    ".c": "//",
    ".h": "//",
    ".mjs": "//",
    ".js": "//",
    ".build": "//",
    ".py": "#",
    ".sh": "#",
    ".ps1": "#",
    ".bat": "::",
    ".cmd": "::",
}

HEADER_LINES = [
    "SPDX-License-Identifier: Apache-2.0",
    "Copyright (c) 2026 Lemon4ksan",
]

IGNORED_DIRS = {
    "vendor",
    "bin",
    ".lit",
    ".git",
    "scratch",
    "node_modules",
    "target",
    "__pycache__",
}

COMMENT_MARKERS = ("//", "#", "::")


def is_ignored_path(file_path: Path, repo_root: Path) -> bool:
    """Returns True if any path component under repo_root is ignored."""
    rel = file_path.relative_to(repo_root) if file_path.is_relative_to(repo_root) else file_path
    return any(part in IGNORED_DIRS for part in rel.parts)


def is_header_comment(line: str) -> bool:
    """Checks whether a line is a license header comment."""
    s = line.strip()
    s_lower = s.lower()
    return (
        s_lower.startswith(("rem ", "rem\t")) or any(s.startswith(m) for m in COMMENT_MARKERS)
    ) and any(h in s for h in HEADER_LINES)


def get_repo_files(repo_root: Path) -> list[Path]:
    """Lists tracked and non-ignored untracked files via git, falling back to os.walk."""
    try:
        out = subprocess.check_output(
            ["git", "ls-files", "--cached", "--others", "--exclude-standard"],
            cwd=str(repo_root),
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        seen: set[Path] = set()
        files: list[Path] = []
        for line in out.splitlines():
            raw = line.strip()
            if not raw:
                continue
            fp = (repo_root / raw).resolve()
            if fp in seen or not fp.is_file() or is_ignored_path(fp, repo_root):
                continue
            seen.add(fp)
            files.append(fp)
        return sorted(files)
    except Exception:
        res: list[Path] = []
        for root, dirs, filenames in os.walk(repo_root):
            dirs[:] = [d for d in dirs if d not in IGNORED_DIRS and not d.startswith(".")]
            for fn in filenames:
                fp = (Path(root) / fn).resolve()
                if not is_ignored_path(fp, repo_root):
                    res.append(fp)
        return sorted(res)


def has_license_header(file_path: Path, content: str, prefix: str) -> bool:
    """Checks whether the file has a valid SPDX and Copyright header at the top."""
    lines = content.splitlines()
    if not lines:
        return False

    expected = [f"{prefix} {h}" for h in HEADER_LINES]
    n_hdr = len(expected)
    is_licensing_tool = file_path.name == "licensing.py"

    start = 0
    if lines[0].startswith("#!"):
        start = 1
        if len(lines) > start and lines[start].strip() == "":
            start += 1

    if len(lines) < start + n_hdr:
        return False

    for idx, exp in enumerate(expected):
        if lines[start + idx].rstrip() != exp:
            return False

    header_end = start + n_hdr
    if len(lines) > header_end:
        next_line = lines[header_end].strip()
        if next_line != "" and not next_line.startswith(prefix):
            return False

    if not is_licensing_tool:
        for line in lines[header_end:]:
            if is_header_comment(line):
                return False

    return True


def format_file_content(content: str, prefix: str, newline: str) -> str:
    """Formats file content with canonical license header placement."""
    raw_lines = content.splitlines()
    shebang = ""
    if raw_lines and raw_lines[0].startswith("#!"):
        shebang = raw_lines[0]
        raw_lines = raw_lines[1:]

    filtered: list[str] = []
    i = 0
    n = len(raw_lines)
    while i < n:
        line = raw_lines[i]
        if is_header_comment(line):
            i += 1
            while i < n and is_header_comment(raw_lines[i]):
                i += 1
            if i < n and raw_lines[i].strip() == "":
                i += 1
            continue
        filtered.append(line)
        i += 1

    while filtered and filtered[0].strip() == "":
        filtered.pop(0)
    while filtered and filtered[-1].strip() == "":
        filtered.pop()

    header_block = [f"{prefix} {h}" for h in HEADER_LINES]

    result_lines: list[str] = []
    if shebang:
        result_lines.append(shebang)
        result_lines.append("")

    result_lines.extend(header_block)

    if filtered:
        result_lines.append("")
        result_lines.extend(filtered)

    return newline.join(result_lines) + newline


def detect_newline(content: str) -> str:
    """Detects primary newline style in file, defaulting to LF."""
    crlf_count = content.count("\r\n")
    lf_count = content.count("\n") - crlf_count
    return "\r\n" if crlf_count > lf_count else "\n"


def process_file(file_path: Path, check_only: bool, dry_run: bool) -> tuple[bool, str]:
    """Processes a single file and returns (ok, status_message)."""
    ext = file_path.suffix.lower()
    prefix = COMMENT_STYLES.get(ext)
    if not prefix:
        return True, "skipped (unsupported extension)"

    try:
        with open(file_path, encoding="utf-8", errors="replace") as f:
            content = f.read()
    except Exception as e:
        return False, f"error reading file: {e}"

    if has_license_header(file_path, content, prefix):
        return True, "already licensed"

    if check_only:
        return False, "missing or malformed license header"

    newline = detect_newline(content)
    new_content = format_file_content(content, prefix, newline)

    if dry_run:
        return True, "would update license header"

    try:
        with open(file_path, "w", encoding="utf-8", newline="") as f:
            f.write(new_content)
        return True, "updated license header"
    except Exception as e:
        return False, f"error writing file: {e}"


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Enforce Apache-2.0 SPDX license headers across goose-icu."
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Check headers without modifying files (returns 1 on violation).",
    )
    parser.add_argument(
        "--fix",
        action="store_true",
        help="Apply or fix license headers across target files (default behavior).",
    )
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="Preview file modifications without writing to disk.",
    )
    parser.add_argument("--verbose", "-v", action="store_true", help="Show all files scanned.")
    parser.add_argument(
        "--ext",
        action="append",
        help="Filter by specific extension (e.g. --ext .goose). Repeatable.",
    )
    parser.add_argument(
        "paths",
        nargs="*",
        help="Optional specific paths/files to process (default: all repository files).",
    )

    args = parser.parse_args()
    repo_root = Path(__file__).resolve().parent.parent

    target_files: list[Path] = []
    if args.paths:
        for p in args.paths:
            path_obj = Path(p).resolve()
            if path_obj.is_file():
                target_files.append(path_obj)
            elif path_obj.is_dir():
                for root, dirs, filenames in os.walk(path_obj):
                    dirs[:] = [d for d in dirs if d not in IGNORED_DIRS]
                    for fn in filenames:
                        fp = (Path(root) / fn).resolve()
                        if not is_ignored_path(fp, repo_root):
                            target_files.append(fp)
    else:
        target_files = get_repo_files(repo_root)

    allowed_exts = {e.lower() for e in args.ext} if args.ext else None

    processed_count = 0
    updated_count = 0
    already_licensed_count = 0
    violation_count = 0
    skipped_count = 0

    for file_path in target_files:
        ext = file_path.suffix.lower()
        if ext not in COMMENT_STYLES:
            skipped_count += 1
            continue

        if allowed_exts and ext not in allowed_exts:
            skipped_count += 1
            continue

        processed_count += 1
        ok, msg = process_file(file_path, check_only=args.check, dry_run=args.dry_run)

        rel_path = (
            file_path.relative_to(repo_root) if file_path.is_relative_to(repo_root) else file_path
        )

        if not ok:
            violation_count += 1
            print(f"[FAIL] {rel_path}: {msg}")
        elif msg == "already licensed":
            already_licensed_count += 1
            if args.verbose:
                print(f"[OK]   {rel_path}: {msg}")
        elif "updated" in msg or "would update" in msg:
            updated_count += 1
            print(f"[APPLY] {rel_path}: {msg}")
        elif args.verbose:
            print(f"[SKIP] {rel_path}: {msg}")

    print("\n" + "=" * 60)
    print(" goose-icu Licensing Tool Summary")
    print("=" * 60)
    print(f" Total files examined : {processed_count}")
    print(f" Already licensed     : {already_licensed_count}")
    print(f" Updated / Added      : {updated_count}")
    print(f" Violations (missing) : {violation_count}")
    print(f" Skipped non-source   : {skipped_count}")
    print("=" * 60)

    if args.check and violation_count > 0:
        print(f"\nERROR: {violation_count} file(s) are missing required license headers.")
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
