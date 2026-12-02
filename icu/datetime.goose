// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// ECMA-402 Intl.DateTimeFormat and IANA time zone offset queries.
namespace icu;

import .types;
import .ffi;

fn datetime_style_code(s: DateTimeStyle) -> i32 {
    return match s {
        None => 0,
        Full => 1,
        Long => 2,
        Medium => 3,
        Short => 4,
    };
}

// Opens a DateTimeFormat handle. Pair with `defer icu::datetime_close(dtf)`.
// When `opts.pattern` is non-empty, it is applied verbatim as an ICU pattern.
// Otherwise when `opts.skeleton` is non-empty, ICU selects the best localized
// pattern for that skeleton. Otherwise `opts.date_style`/`opts.time_style` apply.
fn datetime_open(
    locale: const u8[:],
    opts:   DateTimeFormatOptions = DateTimeFormatOptions { .. },
) -> DateTimeFormat, IcuError {
    var handle: u32 = 0;
    let is_raw: i32 = if opts.pattern.len > 0 { 1 } else { 0 };
    let spec = if opts.pattern.len > 0 { opts.pattern } else { opts.skeleton };
    let rc = native_datetime_open(
        locale,
        opts.time_zone,
        datetime_style_code(opts.date_style),
        datetime_style_code(opts.time_style),
        spec,
        is_raw,
        handle,
    );
    return DateTimeFormat { handle: handle }, error_from_code(rc);
}

// Closes a DateTimeFormat handle. Safe to call on a zero or closed handle.
fn datetime_close(dtf: DateTimeFormat&) {
    if dtf.handle != 0 {
        native_datetime_close(dtf.handle);
        dtf.handle = 0;
    }
}

// Formats epoch milliseconds (UTC) as UTF-8 into `dst`.
fn datetime_format(dtf: DateTimeFormat, epoch_ms: f64, dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_datetime_format(dtf.handle, epoch_ms, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats epoch milliseconds (UTC) into UTF-8 text and contiguous `FormatPart` spans.
fn datetime_format_to_parts(
    dtf:      DateTimeFormat,
    epoch_ms: f64,
    dst:      u8[:],
    parts:    FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_datetime_format_to_parts(
        dtf.handle, epoch_ms, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}

// Formats a UTC epoch-millisecond interval `[start_ms, end_ms]` into `dst`.
fn datetime_format_range(
    dtf:      DateTimeFormat,
    start_ms: f64,
    end_ms:   f64,
    dst:      u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_datetime_format_range(dtf.handle, start_ms, end_ms, dst, out_len);
    return out_len, error_from_code(rc);
}

// Formats a UTC epoch-millisecond interval into UTF-8 text and source-tagged
// `FormatPart` spans.
fn datetime_format_range_to_parts(
    dtf:      DateTimeFormat,
    start_ms: f64,
    end_ms:   f64,
    dst:      u8[:],
    parts:    FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_datetime_format_range_to_parts(
        dtf.handle, start_ms, end_ms, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}

// Returns the total UTC offset in milliseconds (raw + DST) for an IANA time
// zone ID at `epoch_ms` (for example +10_800_000 for "Europe/Moscow").
fn time_zone_offset_ms(time_zone: const u8[:], epoch_ms: f64) -> i64, IcuError {
    var offset_ms: i64 = 0;
    let rc = native_time_zone_offset_ms(time_zone, epoch_ms, offset_ms);
    return offset_ms, error_from_code(rc);
}
