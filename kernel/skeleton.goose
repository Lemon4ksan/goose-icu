// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Pure-Goose ICU number skeleton builder mirroring `build_number_skeleton_v3`
// in `shim/icu_format.c:459-763` for deterministic offline testing without
// loading System ICU. Zero globals, zero heap allocations.
namespace icu_kernel;

import .ir;
import .utf8;
import .step;

struct SkelCursor {
    len:      i64  = 0,
    overflow: bool = false,
}

fn skel_push_byte(sc: SkelCursor&, dst: u8[:], b: u8) {
    if sc.overflow {
        return;
    }
    if sc.len >= dst.len {
        sc.overflow = true;
        return;
    }
    dst[sc.len] = b;
    sc.len += 1;
}

fn skel_append_raw(sc: SkelCursor&, dst: u8[:], s: const u8[:]) {
    if sc.overflow || s.len == 0 {
        return;
    }
    if s.len > dst.len - sc.len {
        sc.overflow = true;
        return;
    }
    for b, i in s {
        dst[sc.len + i] = b;
    }
    sc.len += s.len;
}

fn skel_append_tok(sc: SkelCursor&, dst: u8[:], s: const u8[:]) {
    if sc.overflow || s.len == 0 {
        return;
    }
    if sc.len > 0 {
        skel_push_byte(sc, dst, ' ');
    }
    skel_append_raw(sc, dst, s);
}

fn skel_append_repeat(sc: SkelCursor&, dst: u8[:], ch: u8, count: i32) {
    for _ in 0..count {
        skel_push_byte(sc, dst, ch);
    }
}

fn skel_append_style(
    sc:     SkelCursor&,
    dst:    u8[:],
    spec:   NumberSpecPacked,
    in_buf: const u8[:],
) -> KernelStatus {
    let f = spec.flags;
    let style = num_style(f);
    if style == 1 {
        let rc = validate_currency_code(spec.currency);
        guard rc == KernelStatus.Ok else { return rc; }
        skel_append_tok(sc, dst, "currency/");
        for c in spec.currency {
            let up = if c >= 'a' && c <= 'z' { c - 32 } else { c };
            skel_push_byte(sc, dst, up);
        }
        let cd = num_currency_display(f);
        if cd == 1 {
            skel_append_tok(sc, dst, "unit-width-narrow");
        } else if cd == 2 {
            skel_append_tok(sc, dst, "unit-width-iso-code");
        } else if cd == 3 {
            skel_append_tok(sc, dst, "unit-width-full-name");
        }
    } else if style == 2 {
        skel_append_tok(sc, dst, "percent scale/100");
    } else if style == 3 {
        let rc = validate_ascii_slice(in_buf, spec.unit_off, spec.unit_len, 1, MAX_UNIT_BYTES, true);
        guard rc == KernelStatus.Ok else { return rc; }
        skel_append_tok(sc, dst, "unit/");
        let uoff = spec.unit_off as i64;
        let ulen = spec.unit_len as i64;
        let s = in_buf[uoff..uoff + ulen];
        skel_append_raw(sc, dst, s);
        let ud = num_unit_display(f);
        if ud == 0 {
            skel_append_tok(sc, dst, "unit-width-short");
        } else if ud == 1 {
            skel_append_tok(sc, dst, "unit-width-full-name");
        } else if ud == 2 {
            skel_append_tok(sc, dst, "unit-width-narrow");
        } else {
            return KernelStatus.InvalidArg;
        }
    }
    return KernelStatus.Ok;
}

fn skel_append_notation_grouping(sc: SkelCursor&, dst: u8[:], flags: u32) -> KernelStatus {
    let notation = num_notation(flags);
    if notation == 1 {
        skel_append_tok(sc, dst, "scientific");
    } else if notation == 2 {
        skel_append_tok(sc, dst, "engineering");
    } else if notation == 3 {
        let cd = num_compact_display(flags);
        skel_append_tok(sc, dst, if cd == 1 { "compact-long" } else { "compact-short" });
    } else if notation == 4 {
        skel_append_tok(sc, dst, "compact-long");
    } else if notation != 0 {
        return KernelStatus.InvalidArg;
    }

    let grp = num_grouping(flags);
    if grp == 1 {
        skel_append_tok(sc, dst, "group-off");
    } else if grp == 2 {
        skel_append_tok(sc, dst, "group-on-aligned");
    } else if grp == 3 {
        skel_append_tok(sc, dst, "group-min2");
    }
    return KernelStatus.Ok;
}

fn format_u16_dec(val: u16, out: u8[8]&) -> i64 {
    var tmp: u8[8] = [0; 8];
    var v = val as u32;
    var n: i64 = 0;
    if v == 0 {
        out[0] = '0';
        return 1;
    }
    while v > 0 && n < 8 {
        tmp[n] = ('0' + (v % 10)) as u8;
        v /= 10;
        n += 1;
    }
    for i in 0..n {
        out[i] = tmp[n - 1 - i];
    }
    return n;
}

fn skel_append_increment(sc: SkelCursor&, dst: u8[:], inc: u16, frac_digits: i32) {
    var digits: u8[8] = [0; 8];
    let dlen = format_u16_dec(inc, digits) as i32;
    skel_append_tok(sc, dst, "precision-increment/");
    if frac_digits <= 0 {
        skel_append_raw(sc, dst, digits[..(dlen as i64)]);
        return;
    }
    if dlen <= frac_digits {
        skel_append_raw(sc, dst, "0.");
        skel_append_repeat(sc, dst, '0', frac_digits - dlen);
        skel_append_raw(sc, dst, digits[..(dlen as i64)]);
        return;
    }
    let split = (dlen - frac_digits) as i64;
    skel_append_raw(sc, dst, digits[..split]);
    skel_push_byte(sc, dst, '.');
    skel_append_raw(sc, dst, digits[split..(dlen as i64)]);
}

fn skel_append_precision(sc: SkelCursor&, dst: u8[:], spec: NumberSpecPacked) -> bool {
    let min_int = spec.digits[0] as i32;
    let min_frac = spec.digits[1] as i32;
    let max_frac = spec.digits[2] as i32;
    let min_sig = spec.digits[3] as i32;
    let max_sig = spec.digits[4] as i32;
    if min_int > 1 {
        skel_append_tok(sc, dst, "integer-width/+");
        skel_append_repeat(sc, dst, '0', min_int);
    }
    if min_sig > 0 || max_sig > 0 {
        let mn = if min_sig > 0 { min_sig } else { 1 };
        let mx = if max_sig > 0 { max_sig } else { mn };
        skel_append_tok(sc, dst, "@");
        skel_append_repeat(sc, dst, '@', mn - 1);
        skel_append_repeat(sc, dst, '#', mx - mn);
        return true;
    }
    if spec.rounding_increment > 1 {
        let fd = if max_frac >= 0 {
            max_frac
        } else if min_frac >= 0 {
            min_frac
        } else {
            0
        };
        skel_append_increment(sc, dst, spec.rounding_increment, fd);
        return true;
    }
    if min_frac >= 0 || max_frac >= 0 {
        let mn = if min_frac >= 0 { min_frac } else { 0 };
        skel_append_tok(sc, dst, ".");
        skel_append_repeat(sc, dst, '0', mn);
        if max_frac < 0 {
            skel_push_byte(sc, dst, '*');
        } else {
            skel_append_repeat(sc, dst, '#', max_frac - mn);
        }
        return true;
    }
    return false;
}

fn rounding_mode_token(rm: u32) -> const u8[:] {
    return match rm {
        0 => "rounding-mode-half-up",
        1 => "rounding-mode-ceiling",
        2 => "rounding-mode-floor",
        3 => "rounding-mode-up",
        4 => "rounding-mode-down",
        5 => "rounding-mode-half-ceiling",
        6 => "rounding-mode-half-floor",
        7 => "rounding-mode-half-down",
        _ => "rounding-mode-half-even",
    };
}

fn skel_append_sign_display(sc: SkelCursor&, dst: u8[:], flags: u32) {
    let sd = num_sign_display(flags);
    let use_acct = num_currency_sign(flags) == 1 || sd == 4;
    if sd == 1 {
        skel_append_tok(sc, dst, if use_acct { "sign-accounting-always" } else { "sign-always" });
    } else if sd == 2 {
        skel_append_tok(
            sc,
            dst,
            if use_acct { "sign-accounting-except-zero" } else { "sign-except-zero" },
        );
    } else if sd == 3 {
        skel_append_tok(sc, dst, "sign-never");
    } else if sd == 5 {
        skel_append_tok(
            sc,
            dst,
            if use_acct { "sign-accounting-negative" } else { "sign-negative" },
        );
    } else if sd == 4 || (sd == 0 && use_acct) {
        skel_append_tok(sc, dst, "sign-accounting");
    }
}

// Writes the ICU number skeleton for `spec` into caller-owned `dst`.
// Always emits the rounding mode token because ICU defaults to half-even
// whereas ECMA-402 defaults to halfExpand (`rounding-mode-half-up`).
fn build_number_skeleton(
    spec:   NumberSpecPacked,
    in_buf: const u8[:],
    dst:    u8[:],
) -> i64, KernelStatus {
    let vrc = validate_number_spec(spec, in_buf);
    guard vrc == KernelStatus.Ok else { return 0, vrc; }

    var sc = SkelCursor { .. };
    let sr = skel_append_style(sc, dst, spec, in_buf);
    guard sr == KernelStatus.Ok else { return 0, sr; }

    let nr = skel_append_notation_grouping(sc, dst, spec.flags);
    guard nr == KernelStatus.Ok else { return 0, nr; }

    let wrote_prec = skel_append_precision(sc, dst, spec);
    if num_trailing_zero(spec.flags) == 1 {
        if !wrote_prec {
            skel_append_tok(sc, dst, "precision-unlimited");
        }
        skel_append_raw(sc, dst, "/w");
    }

    skel_append_tok(sc, dst, rounding_mode_token(num_rounding_mode(spec.flags)));
    skel_append_sign_display(sc, dst, spec.flags);

    if spec.numsys_len > 0 {
        skel_append_tok(sc, dst, "numbering-system/");
        let noff = spec.numsys_off as i64;
        let nlen = spec.numsys_len as i64;
        let ns = in_buf[noff..noff + nlen];
        skel_append_raw(sc, dst, ns);
    }
    if sc.overflow {
        return 0, KernelStatus.BufferTooSmall;
    }
    return sc.len, KernelStatus.Ok;
}
