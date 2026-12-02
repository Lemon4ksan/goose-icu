// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// ECMA-402 Intl.PluralRules and Intl.RelativeTimeFormat bindings.
namespace icu;

import .types;
import .ffi;

fn plural_category_from_code(code: i32) -> PluralCategory {
    return match code {
        0 => PluralCategory.Zero,
        1 => PluralCategory.One,
        2 => PluralCategory.Two,
        3 => PluralCategory.Few,
        4 => PluralCategory.Many,
        _ => PluralCategory.Other,
    };
}

// Opens a PluralRules handle for cardinal or ordinal selection.
fn plural_rules_open(
    locale:      const u8[:],
    plural_type: PluralType = PluralType.Cardinal,
) -> PluralRules, IcuError {
    var handle: u32 = 0;
    let is_ord: i32 = if plural_type == PluralType.Ordinal { 1 } else { 0 };
    let rc = native_plural_rules_open(locale, is_ord, handle);
    return PluralRules { handle: handle }, error_from_code(rc);
}

// Closes a PluralRules handle. Safe to call on a zero or closed handle.
fn plural_rules_close(pr: PluralRules&) {
    if pr.handle != 0 {
        native_plural_rules_close(pr.handle);
        pr.handle = 0;
    }
}

// Selects the CLDR plural category for `value`.
fn plural_rules_select(pr: PluralRules, value: f64) -> PluralCategory, IcuError {
    var cat: i32 = 5;
    let rc = native_plural_rules_select(pr.handle, value, cat);
    return plural_category_from_code(cat), error_from_code(rc);
}

// Selects the CLDR plural category name ("zero", "one", "two", "few", "many",
// or "other") directly as a static UTF-8 slice.
fn plural_rules_select_name(pr: PluralRules, value: f64) -> const u8[:], IcuError {
    let cat, err = plural_rules_select(pr, value);
    guard err == IcuError.Ok else {
        return "", err;
    }
    return plural_category_name(cat), IcuError.Ok;
}

// Writes newline-delimited plural category names supported by `pr` in canonical
// CLDR order ("zero", "one", "two", "few", "many", "other") into `dst`.
fn plural_categories(pr: PluralRules, dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_plural_rules_categories(pr.handle, dst, out_len);
    return out_len, error_from_code(rc);
}

// Selects the CLDR plural category for `value` formatted with `nf` (so options
// such as `min_fraction_digits` and compact notation affect the category).
fn plural_select_formatted(
    pr:    PluralRules,
    nf:    NumberFormat,
    value: f64,
) -> PluralCategory, IcuError {
    var cat: i32 = 5;
    let rc = native_plural_rules_select_formatted(pr.handle, nf.handle, value, cat);
    return plural_category_from_code(cat), error_from_code(rc);
}

// Selects the CLDR plural category for an ASCII decimal string formatted with `nf`.
fn plural_select_formatted_decimal(
    pr:            PluralRules,
    nf:            NumberFormat,
    ascii_decimal: const u8[:],
) -> PluralCategory, IcuError {
    var cat: i32 = 5;
    let rc = native_plural_rules_select_formatted_decimal(
        pr.handle, nf.handle, ascii_decimal, cat,
    );
    return plural_category_from_code(cat), error_from_code(rc);
}

// Selects the CLDR plural category for the range `[start, end]`, optionally
// formatted with `nf` (pass `NumberFormat { handle: 0 }` for raw values).
fn plural_select_range(
    pr:    PluralRules,
    nf:    NumberFormat,
    start: f64,
    end:   f64,
) -> PluralCategory, IcuError {
    var cat: i32 = 5;
    let rc = native_plural_rules_select_range(pr.handle, nf.handle, start, end, cat);
    return plural_category_from_code(cat), error_from_code(rc);
}

// ---- RelativeTimeFormat ----------------------------------------------------

fn relative_time_style_code(s: RelativeTimeStyle) -> i32 {
    return match s {
        Long => 0,
        Short => 1,
        Narrow => 2,
    };
}

fn relative_time_unit_code(u: RelativeTimeUnit) -> i32 {
    return match u {
        Year => 0,
        Quarter => 1,
        Month => 2,
        Week => 3,
        Day => 4,
        Hour => 5,
        Minute => 6,
        Second => 7,
    };
}

// Opens a RelativeTimeFormat handle. Pair with `defer icu::relative_time_close(rf)`.
fn relative_time_open(
    locale: const u8[:],
    opts:   RelativeTimeOptions = RelativeTimeOptions { .. },
) -> RelativeTimeFormat, IcuError {
    var handle: u32 = 0;
    let num_mode: i32 = if opts.numeric == RelativeTimeNumeric.Auto { 1 } else { 0 };
    let rc = native_relative_time_open(
        locale,
        relative_time_style_code(opts.style),
        num_mode,
        handle,
    );
    return RelativeTimeFormat { handle: handle }, error_from_code(rc);
}

// Closes a RelativeTimeFormat handle.
fn relative_time_close(rf: RelativeTimeFormat&) {
    if rf.handle != 0 {
        native_relative_time_close(rf.handle);
        rf.handle = 0;
    }
}

// Formats a relative time delta (negative for past, positive for future).
fn relative_time_format(
    rf:    RelativeTimeFormat,
    value: f64,
    unit:  RelativeTimeUnit,
    dst:   u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_relative_time_format(rf.handle, value, relative_time_unit_code(unit), dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats a relative time delta into UTF-8 text and `FormatPart` spans.
// Number sub-parts have `source == PART_SOURCE_START` (indicating an attached
// unit in ECMA-402); literal spans have `source == PART_SOURCE_SHARED`.
fn reltime_format_to_parts(
    rf:    RelativeTimeFormat,
    value: f64,
    unit:  RelativeTimeUnit,
    dst:   u8[:],
    parts: FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_relative_time_format_to_parts(
        rf.handle, value, relative_time_unit_code(unit), dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}
