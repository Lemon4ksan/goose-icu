// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Flat zero-copy request/effect IR and caller-owned kernel state for goose-icu.
//
// === icu_kernel module layout ===
//
//   caller buffers (in_buf: const u8[:], out_buf: u8[:], parts: FormatPart[:])
//         |
//         v
//   +-------------------+     IcuInput      +------------------+
//   |   kernel/ir.goose | ----------------> | kernel/step.goose|
//   |  TextSpan, packed |                   | pure state machine|
//   |  specs, HandleSlot| <---------------- | 256-slot handles |
//   +-------------------+    IcuEffect      +--------+---------+
//                                                    |
//                     +------------------------------+--------------------+
//                     |                              |                    |
//                     v                              v                    v
//           +------------------+          +--------------------+  +---------------+
//           | kernel/utf8.goose|          | kernel/skeleton    |  | kernel/       |
//           | UTF-8/WTF-8 step |          | .goose (offline    |  | adapter_icu   |
//           | BCP-47 pre-check |          | skeleton builder)  |  | .goose -> icu |
//           | FormatPart check |          +--------------------+  +---------------+
//           +------------------+                    ^                     |
//                     ^                             |                     v
//                     +-----------------------------+             +---------------+
//                     |                                           | shim/icu_*.c  |
//           +-------------------+                                 | (System ICU)  |
//           |  kernel/sim.goose |                                 +---------------+
//           | SplitMix64 fuzzer |
//           +-------------------+
// ===

// Existing `namespace icu` APIs remain unchanged; `icu_kernel` adds a pure
// validation and dispatch boundary with zero mutable globals and zero heap use.

namespace icu_kernel;

import icu;

const MAX_KERNEL_HANDLES: i64 = 256;
const MAX_LOCALE_BYTES:   i64 = 256;
const MAX_UNIT_BYTES:     i64 = 64;
const MAX_NUMSYS_BYTES:   i64 = 16;

// Bit layout inside `NumberSpecPacked.flags` (21 bits used, 11 bits reserved).
const FLAG_STYLE_SHIFT:    u32 = 0;
const FLAG_STYLE_MASK:     u32 = 0x3;
const FLAG_CURDISP_SHIFT:  u32 = 2;
const FLAG_CURDISP_MASK:   u32 = 0x3;
const FLAG_CURSIGN_SHIFT:  u32 = 4;
const FLAG_CURSIGN_MASK:   u32 = 0x1;
const FLAG_UNITDISP_SHIFT: u32 = 5;
const FLAG_UNITDISP_MASK:  u32 = 0x3;
const FLAG_NOTATION_SHIFT: u32 = 7;
const FLAG_NOTATION_MASK:  u32 = 0x7;
const FLAG_COMPACT_SHIFT:  u32 = 10;
const FLAG_COMPACT_MASK:   u32 = 0x1;
const FLAG_GROUP_SHIFT:    u32 = 11;
const FLAG_GROUP_MASK:     u32 = 0x3;
const FLAG_SIGN_SHIFT:     u32 = 13;
const FLAG_SIGN_MASK:      u32 = 0x7;
const FLAG_ROUND_SHIFT:    u32 = 16;
const FLAG_ROUND_MASK:     u32 = 0xF;
const FLAG_TZDISP_SHIFT:   u32 = 20;
const FLAG_TZDISP_MASK:    u32 = 0x1;

// Byte span indexing caller-owned `in_buf` or `out_buf` (zero copy).
struct TextSpan {
    off: u32 = 0,
    len: u32 = 0,
}

// Compact POD replacing 20 scalar NumberFormatOptions parameters across FFI.
// `digits` order: [min_integer, min_fraction, max_fraction, min_sig, max_sig].
struct NumberSpecPacked {
    flags:              u32   = 0,
    rounding_increment: u16   = 1,
    digits:             i8[5] = [-1, -1, -1, -1, -1],
    currency:           u8[3] = [0; 3],
    unit_off:           u16   = 0,
    unit_len:           u8    = 0,
    numsys_off:         u16   = 0,
    numsys_len:         u8    = 0,
}

struct DateTimeSpecPacked {
    date_style:     u8       = 0,
    time_style:     u8       = 0,
    is_raw_pattern: u8       = 0,
    reserved:       u8       = 0,
    tz:             TextSpan = TextSpan { .. },
    spec:           TextSpan = TextSpan { .. },
}

struct CollateSpecPacked {
    sensitivity:        u8 = 0,
    numeric:            u8 = 0,
    case_first:         u8 = 0,
    ignore_punctuation: u8 = 0,
}

enum HandleKind {
    None,
    Collator,
    NumberFormat,
    DateTimeFormat,
    PluralRules,
    RelativeTime,
    ListFormat,
    DisplayNames,
    Segmenter,
}

enum KernelStatus {
    Ok,
    Unavailable,
    InvalidArg,
    InvalidHandle,
    BufferTooSmall,
    LimitExceeded,
    Internal,
    Unsupported,
}

enum OpKind {
    CanonicalizeLocale,
    LikelySubtags,
    MinimizeSubtags,
    NumberFormat { spec: NumberSpecPacked },
    DateTimeFormat { spec: DateTimeSpecPacked },
    Collate { opts: CollateSpecPacked },
    PluralSelect { is_ordinal: bool, value: f64 },
    Segment { gran: icu::SegmenterGranularity },
    Normalize { form: icu::NormalizationForm },
    CaseMap { upper: bool },
    BidiResolve { base_dir: u8 },
}

enum IcuInput {
    OpenHandle { kind: HandleKind, locale: TextSpan, spec_id: u32 },
    CloseHandle { handle: u32 },
    Exec { handle: u32, op: OpKind, a: TextSpan, b: TextSpan },
    DecodeUtf8Step { src: TextSpan, pos: u32, backward: bool, wtf8_combine: bool },
    BackendAck { req_id: u32, status: KernelStatus, text_len: u32, part_count: u32 },
}

enum IcuEffect {
    CallNative { req_id: u32, handle: u32, op: OpKind, a: TextSpan, b: TextSpan },
    EmitCodepoint { cp: u32, next_pos: u32, malformed: bool },
    EmitPartsChecked { count: u32 },
    Reject { status: KernelStatus },
    NeedBiggerBuffer { required: u32 },
}

struct KernelHandleSlot {
    gen:     u16        = 0,
    kind:    HandleKind = HandleKind.None,
    in_use:  bool       = false,
    spec_id: u32        = 0,
}

struct IcuKernelState {
    slots:          KernelHandleSlot[MAX_KERNEL_HANDLES] = [KernelHandleSlot { .. }; MAX_KERNEL_HANDLES],
    next_req_id:    u32                                  = 1,
    pending_req_id: u32                                  = 0,
    pending_kind:   u8                                   = 0,
    open_count:     u32                                  = 0,
    closed_count:   u64                                  = 0,
    rejected_count: u64                                  = 0,
    last_status:    KernelStatus                         = KernelStatus.Ok,
}

fn kernel_status_name(st: KernelStatus) -> const u8[:] {
    return match st {
        Ok => "Ok",
        Unavailable => "Unavailable",
        InvalidArg => "InvalidArg",
        InvalidHandle => "InvalidHandle",
        BufferTooSmall => "BufferTooSmall",
        LimitExceeded => "LimitExceeded",
        Internal => "Internal",
        Unsupported => "Unsupported",
    };
}

fn span_in_bounds(sp: TextSpan, buf_len: i64) -> bool {
    let off = sp.off as i64;
    let len = sp.len as i64;
    // Invariant(overflow): subtract `off` from `buf_len` before comparing `len`.
    // Cost: large `off + len` wraps or panics on slice bounds check.
    return off >= 0 && len >= 0 && off <= buf_len && len <= buf_len - off;
}

fn pack_number_flags(
    style:                 u32,
    currency_display:      u32,
    currency_sign:         u32,
    unit_display:          u32,
    notation:              u32,
    compact_display:       u32,
    grouping:              u32,
    sign_display:          u32,
    rounding_mode:         u32,
    trailing_zero_display: u32,
) -> u32 {
    return ((style & FLAG_STYLE_MASK) << FLAG_STYLE_SHIFT)
        | ((currency_display & FLAG_CURDISP_MASK) << FLAG_CURDISP_SHIFT)
        | ((currency_sign & FLAG_CURSIGN_MASK) << FLAG_CURSIGN_SHIFT)
        | ((unit_display & FLAG_UNITDISP_MASK) << FLAG_UNITDISP_SHIFT)
        | ((notation & FLAG_NOTATION_MASK) << FLAG_NOTATION_SHIFT)
        | ((compact_display & FLAG_COMPACT_MASK) << FLAG_COMPACT_SHIFT)
        | ((grouping & FLAG_GROUP_MASK) << FLAG_GROUP_SHIFT)
        | ((sign_display & FLAG_SIGN_MASK) << FLAG_SIGN_SHIFT)
        | ((rounding_mode & FLAG_ROUND_MASK) << FLAG_ROUND_SHIFT)
        | ((trailing_zero_display & FLAG_TZDISP_MASK) << FLAG_TZDISP_SHIFT);
}

fn num_style(f: u32) -> u32 { return (f >> FLAG_STYLE_SHIFT) & FLAG_STYLE_MASK; }
fn num_currency_display(f: u32) -> u32 { return (f >> FLAG_CURDISP_SHIFT) & FLAG_CURDISP_MASK; }
fn num_currency_sign(f: u32) -> u32 { return (f >> FLAG_CURSIGN_SHIFT) & FLAG_CURSIGN_MASK; }
fn num_unit_display(f: u32) -> u32 { return (f >> FLAG_UNITDISP_SHIFT) & FLAG_UNITDISP_MASK; }
fn num_notation(f: u32) -> u32 { return (f >> FLAG_NOTATION_SHIFT) & FLAG_NOTATION_MASK; }
fn num_compact_display(f: u32) -> u32 { return (f >> FLAG_COMPACT_SHIFT) & FLAG_COMPACT_MASK; }
fn num_grouping(f: u32) -> u32 { return (f >> FLAG_GROUP_SHIFT) & FLAG_GROUP_MASK; }
fn num_sign_display(f: u32) -> u32 { return (f >> FLAG_SIGN_SHIFT) & FLAG_SIGN_MASK; }
fn num_rounding_mode(f: u32) -> u32 { return (f >> FLAG_ROUND_SHIFT) & FLAG_ROUND_MASK; }
fn num_trailing_zero(f: u32) -> u32 { return (f >> FLAG_TZDISP_SHIFT) & FLAG_TZDISP_MASK; }
