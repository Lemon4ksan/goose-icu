// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// ECMA-402 Intl.ListFormat and Intl.DisplayNames bindings.
namespace icu;

import .types;
import .ffi;

const MAX_INLINE_LIST_ITEMS: i64 = 128;
const MAX_INLINE_LIST_BYTES: i64 = 4096;

fn list_type_code(t: ListType) -> i32 {
    return match t {
        Conjunction => 0,
        Disjunction => 1,
        Unit => 2,
    };
}

fn list_style_code(s: ListStyle) -> i32 {
    return match s {
        Long => 0,
        Short => 1,
        Narrow => 2,
    };
}

// Opens a ListFormat handle. Pair with `defer icu::list_format_close(lf)`.
fn list_format_open(
    locale: const u8[:],
    opts:   ListFormatOptions = ListFormatOptions { .. },
) -> ListFormat, IcuError {
    var handle: u32 = 0;
    let rc = native_list_format_open(
        locale,
        list_type_code(opts.list_type),
        list_style_code(opts.style),
        handle,
    );
    return ListFormat { handle: handle }, error_from_code(rc);
}

// Closes a ListFormat handle.
fn list_format_close(lf: ListFormat&) {
    if lf.handle != 0 {
        native_list_format_close(lf.handle);
        lf.handle = 0;
    }
}

// Formats a list of items packed contiguously in `packed_items` with byte
// lengths given by `item_lengths`. Supports up to 1024 items without stack cap.
fn list_format_packed(
    lf:           ListFormat,
    packed_items: const u8[:],
    item_lengths: const i64[:],
    dst:          u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_list_format_packed(lf.handle, packed_items, item_lengths, dst, out_len);
    return out_len, error_from_code(rc);
}

fn copy_slice_bytes(dst: u8[:], src: const u8[:]) {
    guard src.len <= dst.len else { return; }
    for b, i in src {
        dst[i] = b;
    }
}

// Formats a slice of UTF-8 strings using a fixed stack staging buffer
// (up to 128 items and 4096 combined UTF-8 bytes; use `list_format_packed` for
// larger inputs).
fn list_format(lf: ListFormat, items: const u8[:][:], dst: u8[:]) -> i64, IcuError {
    guard items.len <= MAX_INLINE_LIST_ITEMS else {
        return 0, IcuError.LimitExceeded;
    }
    var buf:  u8[MAX_INLINE_LIST_BYTES]  = [0; MAX_INLINE_LIST_BYTES];
    var lens: i64[MAX_INLINE_LIST_ITEMS] = [0; MAX_INLINE_LIST_ITEMS];
    var pos:  i64                        = 0;

    for &item, idx in items {
        guard item.len <= MAX_INLINE_LIST_BYTES - pos else {
            return 0, IcuError.LimitExceeded;
        }
        lens[idx] = item.len;
        copy_slice_bytes(buf[pos..pos + item.len], item);
        pos += item.len;
    }

    return list_format_packed(lf, buf[..pos], lens[..items.len], dst);
}

// Formats packed items into UTF-8 text and `PART_ELEMENT`/`PART_LITERAL` spans.
fn list_format_packed_to_parts(
    lf:           ListFormat,
    packed_items: const u8[:],
    item_lengths: const i64[:],
    dst:          u8[:],
    parts:        FormatPart[:],
) -> i64, i64, IcuError {
    var text_len:  i64 = 0;
    var parts_len: i64 = 0;
    let rc = native_list_format_packed_to_parts(
        lf.handle, packed_items, item_lengths, dst, text_len, parts, parts_len,
    );
    return text_len, parts_len, error_from_code(rc);
}

// Formats a slice of UTF-8 strings into UTF-8 text and `FormatPart` spans.
fn list_format_to_parts(
    lf:    ListFormat,
    items: const u8[:][:],
    dst:   u8[:],
    parts: FormatPart[:],
) -> i64, i64, IcuError {
    guard items.len <= MAX_INLINE_LIST_ITEMS else {
        return 0, 0, IcuError.LimitExceeded;
    }
    var buf:  u8[MAX_INLINE_LIST_BYTES]  = [0; MAX_INLINE_LIST_BYTES];
    var lens: i64[MAX_INLINE_LIST_ITEMS] = [0; MAX_INLINE_LIST_ITEMS];
    var pos:  i64                        = 0;

    for &item, idx in items {
        guard item.len <= MAX_INLINE_LIST_BYTES - pos else {
            return 0, 0, IcuError.LimitExceeded;
        }
        lens[idx] = item.len;
        copy_slice_bytes(buf[pos..pos + item.len], item);
        pos += item.len;
    }

    return list_format_packed_to_parts(lf, buf[..pos], lens[..items.len], dst, parts);
}

// ---- DisplayNames ----------------------------------------------------------

fn display_name_style_code(s: DisplayNameStyle) -> i32 {
    return match s {
        Long => 0,
        Short => 1,
        Narrow => 2,
    };
}

fn display_name_kind_code(k: DisplayNameKind) -> i32 {
    return match k {
        Language => 0,
        Region => 1,
        Script => 2,
        Currency => 3,
        Locale => 4,
        Calendar => 5,
        DateTimeField => 6,
    };
}

fn language_display_code(d: LanguageDisplay) -> i32 {
    return match d {
        Dialect => 0,
        Standard => 1,
    };
}

// Opens a DisplayNames handle. Pair with `defer icu::display_names_close(dn)`.
fn display_names_open(
    locale: const u8[:],
    style:  DisplayNameStyle = DisplayNameStyle.Long,
) -> DisplayNames, IcuError {
    var handle: u32 = 0;
    let rc = native_display_names_open(locale, display_name_style_code(style), handle);
    return DisplayNames { handle: handle }, error_from_code(rc);
}

// Opens a DisplayNames handle with full ECMA-402 options (`style`,
// `language_display`, and `fallback`). When `fallback == DisplayNameFallback.None`,
// `display_names_of` returns `(0, IcuError.Ok)` if no localized name exists.
fn display_names_open_with_options(
    locale: const u8[:],
    opts:   DisplayNamesOptions = DisplayNamesOptions { .. },
) -> DisplayNames, IcuError {
    var handle: u32 = 0;
    let fb_none: i32 = if opts.fallback == DisplayNameFallback.None { 1 } else { 0 };
    let rc = native_display_names_open_ext(
        locale,
        display_name_style_code(opts.style),
        language_display_code(opts.language_display),
        fb_none,
        handle,
    );
    return DisplayNames { handle: handle }, error_from_code(rc);
}

// Closes a DisplayNames handle.
fn display_names_close(dn: DisplayNames&) {
    if dn.handle != 0 {
        native_display_names_close(dn.handle);
        dn.handle = 0;
    }
}

// Looks up the localized display name for a language, region, script, currency,
// or locale code.
fn display_names_of(
    dn:   DisplayNames,
    kind: DisplayNameKind,
    code: const u8[:],
    dst:  u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_display_names_of(dn.handle, display_name_kind_code(kind), code, dst, out_len);
    return out_len, error_from_code(rc);
}
