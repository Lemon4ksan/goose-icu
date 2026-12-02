# Agent instructions for goose-icu

Compact architecture and workflow rules for working in `goose-icu`.

## Module map

- [`icu.goose`](icu.goose) and [`icu.build`](icu.build): package entry
  (`namespace icu`) and C11 sidecar build compiling `shim/icu_bridge.c` and
  `shim/icu_format.c` with `-std=c11 -Wall -Wextra -Werror`.
- [`icu/types.goose`](icu/types.goose): `IcuError`, ECMA-402 option structs,
  enums, `LocaleParts`, `Segment`, and backend-agnostic 32-bit opaque handles.
- [`icu/ffi.goose`](icu/ffi.goose): `extern fn` declarations into `shim/*.c`.
- [`icu/locale.goose`](icu/locale.goose): `is_available`, `backend_name`,
  `version`, `default_locale`, `default_time_zone`, `canonicalize_locale`,
  `likely_subtags`, `minimize_subtags`, and `locale_parts`.
- [`icu/collator.goose`](icu/collator.goose): `Collator` lifecycle and compare.
- [`icu/number_format.goose`](icu/number_format.goose): `NumberFormat` lifecycle
  and `f64`/`i64` formatting.
- [`icu/datetime.goose`](icu/datetime.goose): `DateTimeFormat` lifecycle,
  formatting, and `time_zone_offset_ms`.
- [`icu/plurals_reltime.goose`](icu/plurals_reltime.goose): `PluralRules` and
  `RelativeTimeFormat`.
- [`icu/list_display.goose`](icu/list_display.goose): `ListFormat` and
  `DisplayNames`.
- [`icu/text.goose`](icu/text.goose): UAX #29 `Segmenter`, Unicode
  normalization (`NFC`/`NFD`/`NFKC`/`NFKD`), and locale-aware `to_upper` /
  `to_lower`.
- [`shim/icu_bridge_internal.h`](shim/icu_bridge_internal.h),
  [`shim/icu_bridge.c`](shim/icu_bridge.c), and
  [`shim/icu_format.c`](shim/icu_format.c): dynamic System ICU loader
  (`LoadLibraryW(L"icu.dll")` on Windows, `dlopen` on Linux/macOS with
  automatic version-suffix detection), generational handle table, UTF-8/UTF-16
  conversion, and all ICU C API bridges with zero link-time ICU headers.
- `tests/`: native `goose-lit` suites (`just test`).
- `examples/ecma402_demo.goose`: standalone demo (`just example`).

## Key invariants

1. Keep System ICU as a zero-header dynamic runtime backend; never add link-time
   `#include <unicode/...>` dependencies in `shim/*.c`.
2. Keep the public Goose API backend-agnostic (opaque handles + UTF-8 slices +
   `backend_name()`) so alternative backends can be added without breaking
   callers.
3. Validate all slices (`len >= 0`, non-NULL when `len > 0`), locale tags,
   currency codes, IANA time zones, and generational handles before calling ICU.
4. Keep `shim/*.c` warning-free under `-std=c11 -O2 -Wall -Wextra -Werror` on
   both GCC and Clang.
5. In Goose LIT tests, always type `t.run("...") { sub: lit::T& =>` by
   reference.
6. Keep `goose-lit sloc . --smells --include-tests` at 0 smells,
   `goose-lit crap . --threshold 25.0` at 0 violations, and Apache-2.0 SPDX
   headers on all source files (`python tools/licensing.py --check`).

## Verification commands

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
