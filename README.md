# goose-icu

<p>
  <a href="https://github.com/Lemon4ksan/goose-icu/actions/workflows/ci.yml"><img src="https://img.shields.io/github/actions/workflow/status/Lemon4ksan/goose-icu/ci.yml?branch=main&style=flat-square" alt="CI"></a>
  <a href="https://github.com/Lemon4ksan/goose-icu/releases"><img src="https://img.shields.io/github/v/release/Lemon4ksan/goose-icu?style=flat-square" alt="Release"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-Apache%202.0-lightgrey.svg?style=flat-square" alt="License"></a>
  <a href="https://github.com/aardappel/goose"><img src="https://img.shields.io/badge/goose-v2026.5+-1f2328.svg?style=flat-square" alt="Goose"></a>
</p>

Cross-platform Unicode and ECMA-402 internationalization runtime (`namespace icu;`) for [Goose](https://github.com/aardappel/goose), backed dynamically by System ICU with zero link-time SDK headers.

Loads `C:\Windows\System32\icu.dll` on Windows 10 1903+/11, `libicuuc.so`/`libicui18n.so` (auto-detecting versioned symbol suffixes) on Linux, and `/usr/lib/libicucore.dylib` on macOS.

## Quick start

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

See [`examples/ecma402_demo.goose`](examples/ecma402_demo.goose).

## Subsystems

All stateful formatters use 32-bit generational handles `(generation << 16) | (slot + 1)` and write UTF-8 into caller-provided `dst: u8[:]` slices, returning exact byte counts alongside `IcuError.BufferTooSmall`.

| Subsystem | Files | Scope |
| :--- | :--- | :--- |
| Types & FFI | `icu/types.goose`, `icu/ffi.goose` | `IcuError`, option structs, generational handles, C11 `extern fn` bindings. |
| Locale metadata | `icu/locale.goose` | `is_available`, `version`, canonicalize, likely/minimize subtags, `locale_parts`. |
| Collation | `icu/collator.goose` | `Collator` sensitivity, numeric sorting, `case_first`, punctuation rules. |
| Numbers | `icu/number_format.goose` | Decimal, currency, percent, scientific, engineering, compact notation. |
| Dates & zones | `icu/datetime.goose` | IANA zones, CLDR skeletons, patterns, `time_zone_offset_ms` (raw + DST). |
| Plurals & relative | `icu/plurals_reltime.goose` | Cardinal/ordinal `PluralRules` and `RelativeTimeFormat`. |
| Lists & names | `icu/list_display.goose` | `ListFormat` and `DisplayNames` (language, region, script, currency, locale). |
| Text & Unicode | `icu/text.goose` | UAX #29 `Segmenter`, NFC/NFD/NFKC/NFKD, case mapping, RegExp `\p{...}` / `/v` sets. |

## Verification

```bash
just license-check
just fmt-check
just check
just shims
just test
just example
```

## License

Apache License 2.0. See [LICENSE](LICENSE).

Copyright (c) 2026 Lemon4ksan (Komolov Arsenii).
