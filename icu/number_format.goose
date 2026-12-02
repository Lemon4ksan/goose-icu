// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// ECMA-402 Intl.NumberFormat backed by ICU UNumberFormatter skeletons.
namespace icu;

import .types;
import .ffi;

fn number_style_code(s: NumberStyle) -> i32 {
    return match s {
        Decimal => 0,
        Currency => 1,
        Percent => 2,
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

fn number_notation_code(n: NumberNotation) -> i32 {
    return match n {
        Standard => 0,
        Scientific => 1,
        Engineering => 2,
        CompactShort => 3,
        CompactLong => 4,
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
    };
}

// Opens a NumberFormat handle. Pair with `defer icu::number_format_close(nf)`.
fn number_format_open(
    locale: const u8[:],
    opts:   NumberFormatOptions = NumberFormatOptions { .. },
) -> NumberFormat, IcuError {
    var handle: u32 = 0;
    let rc = native_number_format_open(
        locale,
        number_style_code(opts.style),
        opts.currency,
        currency_display_code(opts.currency_display),
        number_notation_code(opts.notation),
        number_grouping_code(opts.grouping),
        opts.min_integer_digits,
        opts.min_fraction_digits,
        opts.max_fraction_digits,
        opts.min_significant_digits,
        opts.max_significant_digits,
        sign_display_code(opts.sign_display),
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
