// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// UAX #29 Segmenter (BreakIterator), Unicode normalization (NFC/NFD/NFKC/NFKD),
// and locale-aware case folding (`to_upper`, `to_lower`).
namespace icu;

import .types;
import .ffi;

fn granularity_code(g: SegmenterGranularity) -> i32 {
    return match g {
        Grapheme => 0,
        Word => 1,
        Sentence => 2,
    };
}

fn norm_form_code(f: NormalizationForm) -> i32 {
    return match f {
        Nfc => 0,
        Nfd => 1,
        Nfkc => 2,
        Nfkd => 3,
    };
}

// Opens a UAX #29 Segmenter handle. Pair with `defer icu::segmenter_close(seg)`.
fn segmenter_open(
    locale:      const u8[:],
    granularity: SegmenterGranularity = SegmenterGranularity.Grapheme,
) -> Segmenter, IcuError {
    var handle: u32 = 0;
    let rc = native_segmenter_open(locale, granularity_code(granularity), handle);
    return Segmenter { handle: handle }, error_from_code(rc);
}

// Closes a Segmenter handle.
fn segmenter_close(seg: Segmenter&) {
    if seg.handle != 0 {
        native_segmenter_close(seg.handle);
        seg.handle = 0;
    }
}

// Binds a UTF-8 text buffer to the Segmenter and resets iteration to byte 0.
fn segmenter_set_text(seg: Segmenter, text: const u8[:]) -> IcuError {
    return error_from_code(native_segmenter_set_text(seg.handle, text));
}

// Advances to the next segment, returning `(segment, has_next, err)`.
// `segment.start` and `segment.end` are exact UTF-8 byte offsets into the text
// passed to `segmenter_set_text`.
fn segmenter_next(seg: Segmenter) -> Segment, bool, IcuError {
    var start:        i64 = 0;
    var end:          i64 = 0;
    var is_word_like: i32 = 0;
    var has_next:     i32 = 0;
    let rc = native_segmenter_next(seg.handle, start, end, is_word_like, has_next);
    let err = error_from_code(rc);
    guard err == IcuError.Ok && has_next != 0 else {
        return Segment { .. }, false, err;
    }
    return Segment { start: start, end: end, is_word_like: is_word_like != 0 }, true, IcuError.Ok;
}

// ---- Normalization and case folding ----------------------------------------

// Normalizes `src` into `form` (NFC, NFD, NFKC, or NFKD) and writes UTF-8 into `dst`.
fn normalize(form: NormalizationForm, src: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_normalize(norm_form_code(form), src, dst, out_len);
    return out_len, error_from_code(rc);
}

// Returns true when `src` is already normalized in `form`.
fn is_normalized(form: NormalizationForm, src: const u8[:]) -> bool, IcuError {
    var res: i32 = 0;
    let rc = native_is_normalized(norm_form_code(form), src, res);
    return res != 0, error_from_code(rc);
}

// Maps `src` to uppercase using full Unicode and locale tailoring (for example,
// `"i"` -> `"İ"` in `"tr-TR"`).
fn to_upper(locale: const u8[:], src: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_to_upper(locale, src, dst, out_len);
    return out_len, error_from_code(rc);
}

// Maps `src` to lowercase using full Unicode and locale tailoring (for example,
// `"I"` -> `"ı"` in `"tr-TR"`).
fn to_lower(locale: const u8[:], src: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_to_lower(locale, src, dst, out_len);
    return out_len, error_from_code(rc);
}
