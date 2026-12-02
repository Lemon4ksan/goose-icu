# Contributing to goose-icu

This document covers architectural invariants, repository layout, and testing
workflows for `goose-icu`.

## Architectural invariants

1. Keep the C11 bridge free of link-time ICU SDK header dependencies. Load
   System ICU dynamically (`icu.dll` on Windows, `libicuuc` + `libicui18n` on
   Linux, `libicucore.dylib` on macOS) and fail closed with
   `IcuError.Unavailable` when ICU or a symbol is absent.
2. Validate every incoming slice, locale tag, currency code, time zone ID, and
   generational handle at the boundary before calling into ICU.
3. Keep all string-producing APIs UTF-8 based with explicit `dst: u8[:]` output
   slices and exact required-length reporting on `IcuError.BufferTooSmall`.
4. Keep every C translation unit in `shim/` compiling with zero warnings under
   `-std=c11 -O2 -Wall -Wextra -Werror` on both GCC and Clang.

## Prerequisites

- Goose compiler `v2026.4+` on `PATH`.
- GCC 14+ (MinGW-w64 on Windows, native GCC on Linux) or Clang 18+.
- `goose-lit v0.1.0+` on `PATH`.
- Python 3.10+ for `tools/licensing.py`.
- `just` (optional) for running recipes from [`justfile`](justfile).

## Local pre-commit hook

Enable the repository pre-commit hook once per clone:

```bash
git config core.hooksPath .githooks
```

## Verification checklist

```bash
just license-check
just fmt-check
just check
just shims
just sloc
just crap
just test
just example
```
