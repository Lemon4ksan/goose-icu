# goose-icu

[![Goose Language](https://img.shields.io/badge/lang-goose-blue.svg?style=flat-square)](https://github.com/aardappel/goose)
[![License](https://img.shields.io/badge/license-Apache%202.0-lightgrey.svg?style=flat-square)](LICENSE)
[![CI](https://img.shields.io/github/actions/workflow/status/Lemon4ksan/goose-icu/ci.yml?branch=main&style=flat-square)](https://github.com/Lemon4ksan/goose-icu/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/Lemon4ksan/goose-icu?style=flat-square)](https://github.com/Lemon4ksan/goose-icu/releases)

Cross-platform Unicode and ECMA-402 internationalization runtime (`namespace icu;`)
for the [Goose programming language](https://github.com/aardappel/goose), backed
dynamically by System ICU with zero link-time SDK header dependencies.

## Architecture

`goose-icu` exposes an opaque-handle, UTF-8 Goose API (`icu/*.goose`) backed by
a strict C11 dynamic loader (`shim/icu_bridge.c` and `shim/icu_format.c`):

- **Windows**: loads `C:\Windows\System32\icu.dll` (built into Windows 10 1903+
  and Windows 11) via `LoadLibraryW` + `GetProcAddress` with zero extra SDK
  install.
- **Linux**: loads `libicuuc.so` / `libicui18n.so` (and versioned sonames) via
  `dlopen` and auto-detects ICU's versioned symbol suffix (such as `_72`, `_74`,
  or `_76`).
- **macOS**: loads `/usr/lib/libicucore.dylib` via `dlopen`.

Every stateful formatter (`Collator`, `NumberFormat`, `DateTimeFormat`,
`PluralRules`, `RelativeTimeFormat`, `ListFormat`, `DisplayNames`, `Segmenter`)
is represented by a backend-agnostic 32-bit generational handle encoded as
`(generation << 16) | (slot + 1)`. Closing a handle increments its generation so
stale or double-closed handles fail closed with `IcuError.InvalidHandle`. All
string-producing APIs write UTF-8 into caller-provided slices (`dst: u8[:]`) and
report the exact required byte length alongside `IcuError.BufferTooSmall` when
`dst` is too short.

## Subsystems

| Subsystem | Implementation scope |
| :--- | :--- |
| Types and FFI | [`icu/types.goose`](icu/types.goose) and [`icu/ffi.goose`](icu/ffi.goose): `IcuError`, ECMA-402 option structs, opaque generational handles, and C11 `extern fn` bindings. |
| Runtime and locale metadata | [`icu/locale.goose`](icu/locale.goose): `is_available`, `backend_name` (`"system-icu"`), `version`, `default_locale`, `default_time_zone`, `canonicalize_locale`, `likely_subtags`, `minimize_subtags`, and `locale_parts`. |
| Collation | [`icu/collator.goose`](icu/collator.goose): `Collator` with `sensitivity` (`Base`/`Accent`/`Case`/`Variant`), `numeric`, `case_first`, and `ignore_punctuation`. |
| Number formatting | [`icu/number_format.goose`](icu/number_format.goose): `NumberFormat` (`f64` and `i64`) with `Decimal`/`Currency`/`Percent`, currency display modes, `Standard`/`Scientific`/`Engineering`/`CompactShort`/`CompactLong`, grouping, fraction and significant digits, and sign display. |
| Date/time and time zones | [`icu/datetime.goose`](icu/datetime.goose): `DateTimeFormat` with IANA time zones, `date_style`/`time_style`, CLDR skeletons, verbatim patterns, and `time_zone_offset_ms` (raw + DST). |
| Plural rules and relative time | [`icu/plurals_reltime.goose`](icu/plurals_reltime.goose): `PluralRules` (cardinal and ordinal -> `"zero" | "one" | "two" | "few" | "many" | "other"`) and `RelativeTimeFormat` (`Long`/`Short`/`Narrow`, `Always`/`Auto`). |
| Lists and display names | [`icu/list_display.goose`](icu/list_display.goose): `ListFormat` (`Conjunction`/`Disjunction`/`Unit` x `Long`/`Short`/`Narrow`) and `DisplayNames` (`Language`/`Region`/`Script`/`Currency`/`Locale`). |
| Segmentation, normalization, case, Unicode properties | [`icu/text.goose`](icu/text.goose): UAX #29 `Segmenter` (`Grapheme`/`Word`/`Sentence` with UTF-8 byte offsets and `is_word_like`), `normalize`/`is_normalized` (`Nfc`/`Nfd`/`Nfkc`/`Nfkd`), locale-aware `to_upper`/`to_lower`, ECMA-262 RegExp Unicode property escapes (`regexp_prop_lookup`, `regexp_prop_match`), `/v` Properties of Strings (`regexp_str_prop_lengths`, `regexp_str_prop_contains`), simple case folding (`fold_case`), and `is_id_start`/`is_id_continue`. |

## Quick start

Import `icu` from the repository tag:

```goose
import icu from "github.com/Lemon4ksan/goose-icu@v0.1.0";
```

See the runnable standalone demo in
[`examples/ecma402_demo.goose`](examples/ecma402_demo.goose):

```goose
import std;
import icu from "github.com/Lemon4ksan/goose-icu@v0.1.0";

fn main() {
    guard icu::is_available() else { return; }

    var buf: u8[128] = [0; 128];
    var nf, err = icu::number_format_open(
        "en-US",
        icu::NumberFormatOptions {
            style:    icu::NumberStyle.Currency,
            currency: "USD",
            ..
        },
    );
    guard err == icu::IcuError.Ok else { return; }
    defer icu::number_format_close(nf);

    let n, ferr = icu::number_format_f64(nf, 12345.67, buf[..]);
    if ferr == icu::IcuError.Ok {
        print(buf[..n]); // $12,345.67
    }
}
```

## Development and testing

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

## License

`goose-icu` uses the Apache License, Version 2.0. See [LICENSE](LICENSE) for
details.

Copyright (c) 2026 Lemon4ksan (Komolov Arsenii).
