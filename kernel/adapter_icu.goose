// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Thin adapter bridging `icu_kernel::IcuEffect` to existing `namespace icu`
// wrappers without altering any public `icu` API. Zero mutable globals.
namespace icu_kernel;

import icu;
import .ir;
import .step;

fn from_icu_error(err: icu::IcuError) -> KernelStatus {
    return match err {
        Ok => KernelStatus.Ok,
        Unavailable => KernelStatus.Unavailable,
        InvalidArg => KernelStatus.InvalidArg,
        InvalidHandle => KernelStatus.InvalidHandle,
        BufferTooSmall => KernelStatus.BufferTooSmall,
        LimitExceeded => KernelStatus.LimitExceeded,
        Internal => KernelStatus.Internal,
    };
}

fn decode_number_style(code: u32) -> icu::NumberStyle {
    return match code {
        1 => icu::NumberStyle.Currency,
        2 => icu::NumberStyle.Percent,
        3 => icu::NumberStyle.Unit,
        _ => icu::NumberStyle.Decimal,
    };
}

fn decode_currency_display(code: u32) -> icu::CurrencyDisplay {
    return match code {
        1 => icu::CurrencyDisplay.NarrowSymbol,
        2 => icu::CurrencyDisplay.Code,
        3 => icu::CurrencyDisplay.Name,
        _ => icu::CurrencyDisplay.Symbol,
    };
}

fn decode_unit_display(code: u32) -> icu::UnitDisplay {
    return match code {
        1 => icu::UnitDisplay.Long,
        2 => icu::UnitDisplay.Narrow,
        _ => icu::UnitDisplay.Short,
    };
}

fn decode_notation(code: u32) -> icu::NumberNotation {
    return match code {
        1 => icu::NumberNotation.Scientific,
        2 => icu::NumberNotation.Engineering,
        3 => icu::NumberNotation.CompactShort,
        4 => icu::NumberNotation.CompactLong,
        _ => icu::NumberNotation.Standard,
    };
}

fn decode_grouping(code: u32) -> icu::NumberGrouping {
    return match code {
        1 => icu::NumberGrouping.Off,
        2 => icu::NumberGrouping.Always,
        3 => icu::NumberGrouping.Min2,
        _ => icu::NumberGrouping.Auto,
    };
}

fn decode_sign_display(code: u32) -> icu::SignDisplay {
    return match code {
        1 => icu::SignDisplay.Always,
        2 => icu::SignDisplay.ExceptZero,
        3 => icu::SignDisplay.Never,
        4 => icu::SignDisplay.Accounting,
        5 => icu::SignDisplay.Negative,
        _ => icu::SignDisplay.Auto,
    };
}

fn decode_rounding_mode(code: u32) -> icu::RoundingMode {
    return match code {
        1 => icu::RoundingMode.Ceil,
        2 => icu::RoundingMode.Floor,
        3 => icu::RoundingMode.Expand,
        4 => icu::RoundingMode.Trunc,
        5 => icu::RoundingMode.HalfCeil,
        6 => icu::RoundingMode.HalfFloor,
        7 => icu::RoundingMode.HalfTrunc,
        8 => icu::RoundingMode.HalfEven,
        _ => icu::RoundingMode.HalfExpand,
    };
}

// Opens an `icu::NumberFormat` from a packed spec without copying strings.
fn open_number_format_packed(
    locale: const u8[:],
    spec:   const NumberSpecPacked&,
    in_buf: const u8[:],
) -> icu::NumberFormat, KernelStatus {
    let vrc = validate_number_spec(spec, in_buf);
    guard vrc == KernelStatus.Ok else { return icu::NumberFormat { .. }, vrc; }

    let f = spec.flags;
    let cur_view = if num_style(f) == 1 { spec.currency[..] } else { "" };
    let uoff = spec.unit_off as i64;
    let ulen = spec.unit_len as i64;
    let unit_view = if num_style(f) == 3 {
        in_buf[uoff..uoff + ulen]
    } else {
        ""
    };
    let noff = spec.numsys_off as i64;
    let nlen = spec.numsys_len as i64;
    let ns_view = if spec.numsys_len > 0 {
        in_buf[noff..noff + nlen]
    } else {
        ""
    };
    let opts = icu::NumberFormatOptions {
        style:            decode_number_style(num_style(f)),
        currency:         cur_view,
        currency_display: decode_currency_display(num_currency_display(f)),
        currency_sign: if num_currency_sign(f) == 1 {
            icu::CurrencySign.Accounting
        } else {
            icu::CurrencySign.Standard
        },
        unit:         unit_view,
        unit_display: decode_unit_display(num_unit_display(f)),
        notation:     decode_notation(num_notation(f)),
        compact_display: if num_compact_display(f) == 1 {
            icu::CompactDisplay.Long
        } else {
            icu::CompactDisplay.Short
        },
        grouping:               decode_grouping(num_grouping(f)),
        min_integer_digits:     spec.digits[0],
        min_fraction_digits:    spec.digits[1],
        max_fraction_digits:    spec.digits[2],
        min_significant_digits: spec.digits[3],
        max_significant_digits: spec.digits[4],
        sign_display:           decode_sign_display(num_sign_display(f)),
        rounding_mode:          decode_rounding_mode(num_rounding_mode(f)),
        rounding_increment:     spec.rounding_increment,
        trailing_zero_display: if num_trailing_zero(f) == 1 {
            icu::TrailingZeroDisplay.StripIfInteger
        } else {
            icu::TrailingZeroDisplay.Auto
        },
        numbering_system: ns_view,
    };
    let nf, err = icu::number_format_open(locale, opts);
    return nf, from_icu_error(err);
}

fn dispatch_stateless_text(
    op:      OpKind,
    a:       const u8[:],
    b:       const u8[:],
    out_buf: u8[:],
) -> i64, KernelStatus {
    match op {
        CanonicalizeLocale => {
            let n, e = icu::canonicalize_locale(a, out_buf);
            return n, from_icu_error(e);
        },
        LikelySubtags => {
            let n, e = icu::likely_subtags(a, out_buf);
            return n, from_icu_error(e);
        },
        MinimizeSubtags => {
            let n, e = icu::minimize_subtags(a, out_buf);
            return n, from_icu_error(e);
        },
        Normalize nm => {
            let n, e = icu::normalize(nm.form, a, out_buf);
            return n, from_icu_error(e);
        },
        CaseMap cm => {
            if cm.upper {
                let n, e = icu::to_upper(a, b, out_buf);
                return n, from_icu_error(e);
            } else {
                let n, e = icu::to_lower(a, b, out_buf);
                return n, from_icu_error(e);
            }
        },
        BidiResolve => {
            return 0, KernelStatus.Unsupported;
        },
        _ => {
            return 0, KernelStatus.Unsupported;
        },
    }
}

// Executes a stateless `IcuEffect.CallNative` against `namespace icu` and feeds
// the matching `IcuInput.BackendAck` back through `step`.
fn dispatch_effect(
    st:      IcuKernelState&,
    fx:      IcuEffect,
    in_buf:  const u8[:],
    out_buf: u8[:],
    parts:   icu::FormatPart[:],
    next_fx: IcuEffect[:],
) -> i64, i64, KernelStatus {
    match fx {
        CallNative call => {
            guard span_in_bounds(call.a, in_buf.len) && span_in_bounds(call.b, in_buf.len) else {
                return 0, 0, KernelStatus.InvalidArg;
            }
            let a_off = call.a.off as i64;
            let a_len = call.a.len as i64;
            let b_off = call.b.off as i64;
            let b_len = call.b.len as i64;
            let a_slice = in_buf[a_off..a_off + a_len];
            let b_slice = in_buf[b_off..b_off + b_len];
            let written, kst = dispatch_stateless_text(call.op, a_slice, b_slice, out_buf);
            let ack = IcuInput.BackendAck {
                req_id:     call.req_id,
                status:     kst,
                text_len:   if written > 0 { written as u32 } else { 0 },
                part_count: 0,
            };
            let nfx = step(st, ack, in_buf, out_buf, parts, next_fx);
            return written, nfx, kst;
        },
        _ => {
            return 0, 0, KernelStatus.InvalidArg;
        },
    }
}
