// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// ECMA-402 Intl.Collator backed by ICU UCollator.
namespace icu;

import .types;
import .ffi;

fn sensitivity_code(s: CollatorSensitivity) -> i32 {
    return match s {
        Variant => 0,
        Base => 1,
        Accent => 2,
        Case => 3,
    };
}

fn case_first_code(c: CaseFirst) -> i32 {
    return match c {
        None => 0,
        Upper => 1,
        Lower => 2,
    };
}

// Opens a locale-aware Collator. Pair with `defer icu::collator_close(c)`.
fn collator_open(
    locale: const u8[:],
    opts:   CollatorOptions = CollatorOptions { .. },
) -> Collator, IcuError {
    var handle: u32 = 0;
    let rc = native_collator_open(
        locale,
        sensitivity_code(opts.sensitivity),
        if opts.numeric { 1 } else { 0 },
        case_first_code(opts.case_first),
        if opts.ignore_punctuation { 1 } else { 0 },
        handle,
    );
    return Collator { handle: handle }, error_from_code(rc);
}

// Closes a Collator handle. Safe to call on a zero or already-closed handle.
fn collator_close(coll: Collator&) {
    if coll.handle != 0 {
        native_collator_close(coll.handle);
        coll.handle = 0;
    }
}

// Compares two UTF-8 strings under the collator's locale and options.
// Returns `-1` (a < b), `0` (a == b), or `1` (a > b) alongside the error code.
fn collator_compare(coll: Collator, a: const u8[:], b: const u8[:]) -> i32, IcuError {
    var cmp: i32 = 0;
    let rc = native_collator_compare(coll.handle, a, b, cmp);
    return cmp, error_from_code(rc);
}
