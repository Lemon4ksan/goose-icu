// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// ECMA-402 Intl.NumberFormat v3 backed by ICU UNumberFormatter and
// UNumberRangeFormatter skeletons.
namespace icu;

import .types;
import .ffi;

fn number_style_code(s: NumberStyle) -> i32 {
    return match s {
        Decimal => 0,
        Currency => 1,
        Percent => 2,
        Unit => 3,
    };
}

fn currency_display_code(d: CurrencyDisplay) -> i32 {
    return match d {
        Symbol => 0,
        NarrowSymbol => 1,
        Code => 2,
        Name => 3,
    };
}

fn currency_sign_code(s: CurrencySign) -> i32 {
    return match s {
        Standard => 0,
        Accounting => 1,
    };
}

fn unit_display_code(d: UnitDisplay) -> i32 {
    return match d {
        Short => 0,
        Long => 1,
        Narrow => 2,
    };
}

fn number_notation_code(n: NumberNotation) -> i32 {
    return match n {
        Standard => 0,
        Scientific => 1,
        Engineering => 2,
        CompactShort => 3,
        CompactLong => 4,
    };
}

fn compact_display_code(d: CompactDisplay) -> i32 {
    return match d {
        Short => 0,
        Long => 1,
    };
}

fn number_grouping_code(g: NumberGrouping) -> i32 {
    return match g {
        Auto => 0,
        Off => 1,
        Always => 2,
        Min2 => 3,
    };
}

fn sign_display_code(s: SignDisplay) -> i32 {
    return match s {
        Auto => 0,
        Always => 1,
        ExceptZero => 2,
        Never => 3,
        Accounting => 4,
        Negative => 5,
    };
}

fn rounding_mode_code(m: RoundingMode) -> i32 {
    return match m {
        HalfExpand => 0,
        Ceil => 1,
        Floor => 2,
        Expand => 3,
        Trunc => 4,
        HalfCeil => 5,
        HalfFloor => 6,
        HalfTrunc => 7,
        HalfEven => 8,
    };
}

fn trailing_zero_display_code(t: TrailingZeroDisplay) -> i32 {
    return match t {
        Auto => 0,
        StripIfInteger => 1,
    };
}

// Opens a NumberFormat handle. Pair with `defer icu::number_format_close(nf)`.
fn number_format_open(
    locale: const u8[:],
    opts:   NumberFormatOptions = NumberFormatOptions { .. },
) -> NumberFormat, IcuError {
    var handle: u32 = 0;
    let rc = native_number_format_open_v3(
        locale,
        number_style_code(opts.style),
        opts.currency,
        currency_display_code(opts.currency_display),
        currency_sign_code(opts.currency_sign),
        opts.unit,
        unit_display_code(opts.unit_display),
        number_notation_code(opts.notation),
        compact_display_code(opts.compact_display),
        number_grouping_code(opts.grouping),
        opts.min_integer_digits,
        opts.min_fraction_digits,
        opts.max_fraction_digits,
        opts.min_significant_digits,
        opts.max_significant_digits,
        sign_display_code(opts.sign_display),
        rounding_mode_code(opts.rounding_mode),
        opts.rounding_increment,
        trailing_zero_display_code(opts.trailing_zero_display),
        opts.numbering_system,
        handle,
    );
    return NumberFormat { handle: handle }, error_from_code(rc);
}

// Closes a NumberFormat handle. Safe to call on a zero or closed handle.
fn number_format_close(nf: NumberFormat&) {
    if nf.handle != 0 {
        native_number_format_close(nf.handle);
        nf.handle = 0;
    }
}

// Formats an f64 value as UTF-8 into `dst`.
fn number_format_f64(nf: NumberFormat, value: f64, dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_number_format_f64(nf.handle, value, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats an i64 value as UTF-8 into `dst`.
fn number_format_i64(nf: NumberFormat, value: i64, dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_number_format_i64(nf.handle, value, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats an arbitrary-precision ASCII decimal string (for BigInt and exact
// decimals) as UTF-8 into `dst`.
fn number_format_decimal(
    nf:            NumberFormat,
    ascii_decimal: const u8[:],
    dst:           u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_number_format_decimal(nf.handle, ascii_decimal, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats an f64 value into UTF-8 text in `dst` and contiguous `FormatPart`
// spans in `parts`. Returns `(text_len, parts_len, err)`.
fn number_format_to_parts(
    nf:    NumberFormat,
    value: f64,
    dst:   u8[:],
    parts: FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_number_format_to_parts(
        nf.handle, value, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}

// Formats an ASCII decimal string into UTF-8 text and `FormatPart` spans.
fn number_format_decimal_to_parts(
    nf:            NumberFormat,
    ascii_decimal: const u8[:],
    dst:           u8[:],
    parts:         FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_number_format_decimal_to_parts(
        nf.handle, ascii_decimal, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}

// Formats a numeric range `[start, end]` as UTF-8 into `dst`.
fn number_format_range(
    nf:    NumberFormat,
    start: f64,
    end:   f64,
    dst:   u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_number_format_range(nf.handle, start, end, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats a numeric range `[start, end]` into UTF-8 text and `FormatPart` spans
// tagged with `PART_SOURCE_SHARED`, `PART_SOURCE_START`, or `PART_SOURCE_END`.
fn number_format_range_to_parts(
    nf:    NumberFormat,
    start: f64,
    end:   f64,
    dst:   u8[:],
    parts: FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_number_format_range_to_parts(
        nf.handle, start, end, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}

// Formats an ASCII decimal range `[start_dec, end_dec]` as UTF-8 into `dst`.
fn number_format_decimal_range(
    nf:        NumberFormat,
    start_dec: const u8[:],
    end_dec:   const u8[:],
    dst:       u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_number_format_decimal_range(nf.handle, start_dec, end_dec, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats an ASCII decimal range into UTF-8 text and source-tagged `FormatPart` spans.
fn number_format_decimal_range_to_parts(
    nf:        NumberFormat,
    start_dec: const u8[:],
    end_dec:   const u8[:],
    dst:       u8[:],
    parts:     FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_number_format_decimal_range_to_parts(
        nf.handle, start_dec, end_dec, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}
