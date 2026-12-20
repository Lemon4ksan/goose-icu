// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Pure UTF-8 / WTF-8 boundary cursor, BCP-47 pre-validator, and FormatPart
// span verifier for `namespace icu_kernel`. Zero globals, zero heap use.
namespace icu_kernel;

import icu;
import .ir;

const UNICODE_REPLACEMENT: u32 = 0xFFFD;

fn is_cont_byte(b: u8) -> bool {
    return (b & 0xC0) == 0x80;
}

fn is_high_surrogate(cp: u32) -> bool {
    return cp >= 0xD800 && cp <= 0xDBFF;
}

fn is_low_surrogate(cp: u32) -> bool {
    return cp >= 0xDC00 && cp <= 0xDFFF;
}

fn decode_raw_seq(data: const u8[:], pos: i64) -> u32, i64, bool {
    let b0 = data[pos] as u32;
    if b0 < 0x80 {
        return b0, 1, false;
    }
    if (b0 & 0xE0) == 0xC0 && pos + 1 < data.len {
        let b1 = data[pos + 1] as u32;
        if (b1 & 0xC0) == 0x80 {
            let v = ((b0 & 0x1F) << 6) | (b1 & 0x3F);
            if v >= 0x80 {
                return v, 2, false;
            }
        }
        return UNICODE_REPLACEMENT, 1, true;
    }
    if (b0 & 0xF0) == 0xE0 && pos + 2 < data.len {
        let b1 = data[pos + 1] as u32;
        let b2 = data[pos + 2] as u32;
        if (b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 {
            let v = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);
            if v >= 0x800 {
                let is_sur = v >= 0xD800 && v <= 0xDFFF;
                return v, 3, is_sur;
            }
        }
        return UNICODE_REPLACEMENT, 1, true;
    }
    if (b0 & 0xF8) == 0xF0 && pos + 3 < data.len {
        let b1 = data[pos + 1] as u32;
        let b2 = data[pos + 2] as u32;
        let b3 = data[pos + 3] as u32;
        if (b1 & 0xC0) == 0x80 && (b2 & 0xC0) == 0x80 && (b3 & 0xC0) == 0x80 {
            let v = ((b0 & 0x07) << 18) | ((b1 & 0x3F) << 12)
                | ((b2 & 0x3F) << 6) | (b3 & 0x3F);
            if v >= 0x10000 && v <= 0x10FFFF {
                return v, 4, false;
            }
        }
        return UNICODE_REPLACEMENT, 1, true;
    }
    return UNICODE_REPLACEMENT, 1, true;
}

// Forward codepoint decode mirroring `shim/icu_bridge.c:2599-2651`, with an
// explicit `malformed` result for overlong encodings, truncated tails, and
// unpaired surrogates. Always advances at least 1 byte when `pos < data.len`.
fn decode_utf8_fwd(data: const u8[:], pos: u32, wtf8_combine: bool) -> u32, u32, bool {
    let p = pos as i64;
    guard p >= 0 && p < data.len else {
        return UNICODE_REPLACEMENT, pos, true;
    }
    let cp, step_len, raw_bad = decode_raw_seq(data, p);
    // Defense(utf8): keep lone surrogates flagged malformed even in WTF-8 mode.
    // Cost: unpaired UTF-8 surrogates leak silently into downstream ICU calls.
    if is_high_surrogate(cp) && p + step_len < data.len {
        if wtf8_combine {
            let lo, step2, _ = decode_raw_seq(data, p + step_len);
            if is_low_surrogate(lo) {
                let combined = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                return combined, (p + step_len + step2) as u32, false;
            }
        }
        return UNICODE_REPLACEMENT, (p + step_len) as u32, true;
    }
    if raw_bad {
        let next_step: i64 = if is_low_surrogate(cp) { 1 } else { step_len };
        return UNICODE_REPLACEMENT, (p + next_step) as u32, true;
    }
    return cp, (p + step_len) as u32, false;
}

fn rewind_lead(data: const u8[:], pos: i64) -> i64 {
    var p = pos - 1;
    while p > 0 && (pos - p) < 4 && is_cont_byte(data[p]) {
        p -= 1;
    }
    return p;
}

// Backward codepoint decode mirroring `shim/icu_bridge.c:2653-2683`. Always
// retreats at least 1 byte when `pos > 0`.
fn decode_utf8_bwd(data: const u8[:], pos: u32, wtf8_combine: bool) -> u32, u32, bool {
    let end_i = pos as i64;
    guard end_i > 0 && end_i <= data.len else {
        return UNICODE_REPLACEMENT, pos, true;
    }
    if data[end_i - 1] < 0x80 {
        return data[end_i - 1], (end_i - 1) as u32, false;
    }
    let p = rewind_lead(data, end_i);
    let cp, step_len, raw_bad = decode_raw_seq(data, p);
    if p + step_len != end_i {
        return UNICODE_REPLACEMENT, (end_i - 1) as u32, true;
    }
    if is_low_surrogate(cp) {
        if wtf8_combine && p > 0 {
            let p2 = rewind_lead(data, p);
            let hi, step2, _ = decode_raw_seq(data, p2);
            if p2 + step2 == p && is_high_surrogate(hi) {
                let combined = 0x10000 + ((hi - 0xD800) << 10) + (cp - 0xDC00);
                return combined, p2 as u32, false;
            }
        }
        return UNICODE_REPLACEMENT, (end_i - 1) as u32, true;
    }
    if raw_bad {
        return UNICODE_REPLACEMENT, (end_i - 1) as u32, true;
    }
    return cp, p as u32, false;
}

fn is_utf8_boundary(data: const u8[:], text_len: u32, pos: u32) -> bool {
    guard pos <= text_len && text_len <= data.len else { return false; }
    if pos == 0 || pos == text_len {
        return true;
    }
    return !is_cont_byte(data[pos as i64]);
}

// Verifies that `parts[..part_count]` partitions `[0..text_len)` contiguously,
// monotonically, and strictly on UTF-8 codepoint boundaries.
fn verify_format_parts(
    text:       const u8[:],
    text_len:   u32,
    parts:      const icu::FormatPart[:],
    part_count: u32,
) -> KernelStatus {
    guard text_len <= text.len && part_count <= parts.len else {
        return KernelStatus.InvalidArg;
    }
    if text_len == 0 {
        return if part_count == 0 { KernelStatus.Ok } else { KernelStatus.InvalidArg };
    }
    if part_count == 0 {
        return KernelStatus.InvalidArg;
    }
    var cursor: u32 = 0;
    for i in 0..(part_count as i64) {
        let p = parts[i];
        guard p.source <= 2 else { return KernelStatus.InvalidArg; }
        guard p.start == cursor else { return KernelStatus.InvalidArg; }
        guard p.start <= p.end && p.end <= text_len else { return KernelStatus.InvalidArg; }
        guard is_utf8_boundary(text, text_len, p.start) else { return KernelStatus.InvalidArg; }
        guard is_utf8_boundary(text, text_len, p.end) else { return KernelStatus.InvalidArg; }
        cursor = p.end;
    }
    return if cursor == text_len { KernelStatus.Ok } else { KernelStatus.InvalidArg };
}

fn is_ascii_alpha(c: u8) -> bool {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

fn is_ascii_digit(c: u8) -> bool {
    return c >= '0' && c <= '9';
}

fn is_ascii_alnum(c: u8) -> bool {
    return is_ascii_alpha(c) || is_ascii_digit(c);
}

fn is_ascii_alnum_dash(c: u8) -> bool {
    return is_ascii_alnum(c) || c == '-';
}

fn eq_ascii_ci(a: const u8[:], b: const u8[:]) -> bool {
    guard a.len == b.len else { return false; }
    for x, i in a {
        let y = b[i];
        let lx = if x >= 'A' && x <= 'Z' { x + 32 } else { x };
        let ly = if y >= 'A' && y <= 'Z' { y + 32 } else { y };
        if lx != ly {
            return false;
        }
    }
    return true;
}

fn check_dup_variant(
    tag:       const u8[:],
    v_starts:  const i64[:],
    v_lens:    const i64[:],
    v_count:   i64,
    cur_start: i64,
    cur_len:   i64,
) -> bool {
    let cur = tag[cur_start..cur_start + cur_len];
    for j in 0..v_count {
        let prev = tag[v_starts[j]..v_starts[j] + v_lens[j]];
        if eq_ascii_ci(prev, cur) {
            return true;
        }
    }
    return false;
}

// Fast BCP-47 pre-validator rejecting oversized tags, non-ASCII, empty subtags,
// NUL bytes, subtags > 8 bytes, and duplicate variant subtags before C FFI.
fn validate_bcp47_pre(tag: const u8[:], allow_empty: bool) -> KernelStatus {
    if tag.len == 0 {
        return if allow_empty { KernelStatus.Ok } else { KernelStatus.InvalidArg };
    }
    guard tag.len < MAX_LOCALE_BYTES else { return KernelStatus.InvalidArg; }
    let tag_len = tag.len;
    var v_starts: i64[16] = [0; 16];
    var v_lens:   i64[16] = [0; 16];
    var v_count:  i64     = 0;
    var in_ext = false;
    var sub_idx: i64 = 0;
    var pos:     i64 = 0;
    while pos <= tag_len {
        let start = pos;
        while pos < tag_len && tag[pos] != '-' && tag[pos] != '_' {
            guard is_ascii_alnum(tag[pos]) else { return KernelStatus.InvalidArg; }
            pos += 1;
        }
        let slen = pos - start;
        guard slen >= 1 && slen <= 8 else { return KernelStatus.InvalidArg; }
        if sub_idx > 0 && slen == 1 {
            in_ext = true;
        } else if !in_ext && sub_idx >= 1 && (slen >= 5 || (slen == 4 && is_ascii_digit(tag[start]))) {
            guard !check_dup_variant(tag, v_starts[..], v_lens[..], v_count, start, slen) else {
                return KernelStatus.InvalidArg;
            }
            if v_count < 16 {
                v_starts[v_count] = start;
                v_lens[v_count] = slen;
                v_count += 1;
            }
        }
        sub_idx += 1;
        if pos == tag_len {
            break;
        }
        guard pos + 1 < tag_len else { return KernelStatus.InvalidArg; }
        pos += 1;
    }
    return KernelStatus.Ok;
}
