// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Pure state-machine transition contract for `namespace icu_kernel`.
// Owns a caller-allocated 256-slot generational handle table and emits bounded
// `IcuEffect` records with zero mutable globals, zero heap use, and zero OS I/O.
namespace icu_kernel;

import icu;
import .ir;
import .utf8;

fn is_valid_rounding_inc(inc: u16) -> bool {
    return match inc {
        1, 2, 5, 10, 20, 25, 50, 100, 200, 250, 500, 1000, 2000, 2500, 5000 => true,
        _ => false,
    };
}

fn validate_currency_code(code: u8[3]) -> KernelStatus {
    for c in code {
        guard is_ascii_alpha(c) else { return KernelStatus.InvalidArg; }
    }
    return KernelStatus.Ok;
}

fn validate_ascii_slice(buf: const u8[:], off: u16, len: u8, min_len: i64, max_len: i64, allow_dash: bool) -> KernelStatus {
    let sp = TextSpan { off: off, len: len };
    guard span_in_bounds(sp, buf.len) else { return KernelStatus.InvalidArg; }
    let n = len as i64;
    guard n >= min_len && n <= max_len else { return KernelStatus.InvalidArg; }
    let start = off as i64;
    let s = buf[start..start + n];
    for c in s {
        let ok = if allow_dash { is_ascii_alnum_dash(c) } else { is_ascii_alnum(c) };
        guard ok else { return KernelStatus.InvalidArg; }
    }
    return KernelStatus.Ok;
}

fn validate_digit_bounds(digits: i8[5]) -> KernelStatus {
    let min_int = digits[0] as i32;
    let min_frac = digits[1] as i32;
    let max_frac = digits[2] as i32;
    let min_sig = digits[3] as i32;
    let max_sig = digits[4] as i32;
    guard min_int >= -1 && min_int <= 21 else { return KernelStatus.InvalidArg; }
    guard min_frac >= -1 && min_frac <= 20 else { return KernelStatus.InvalidArg; }
    guard max_frac >= -1 && max_frac <= 20 else { return KernelStatus.InvalidArg; }
    guard min_sig >= -1 && min_sig <= 21 else { return KernelStatus.InvalidArg; }
    guard max_sig >= -1 && max_sig <= 21 else { return KernelStatus.InvalidArg; }
    if min_frac >= 0 && max_frac >= 0 && max_frac < min_frac {
        return KernelStatus.InvalidArg;
    }
    if min_sig > 0 && max_sig > 0 && max_sig < min_sig {
        return KernelStatus.InvalidArg;
    }
    // Reject mixed explicit significant and fraction bounds before crossing FFI.
    let has_frac = min_frac >= 0 || max_frac >= 0;
    let has_sig = min_sig > 0 || max_sig > 0;
    if has_frac && has_sig {
        return KernelStatus.InvalidArg;
    }
    return KernelStatus.Ok;
}

// Mirrors `build_number_skeleton_v3` bounds (`shim/icu_format.c:533-762`) plus
// explicit rejection of conflicting significant + fraction digit constraints.
fn validate_number_spec(spec: NumberSpecPacked, in_buf: const u8[:]) -> KernelStatus {
    let f = spec.flags;
    let style = num_style(f);
    if style == 1 {
        let rc = validate_currency_code(spec.currency);
        guard rc == KernelStatus.Ok else { return rc; }
    } else if style == 3 {
        let rc = validate_ascii_slice(in_buf, spec.unit_off, spec.unit_len, 1, MAX_UNIT_BYTES, true);
        guard rc == KernelStatus.Ok else { return rc; }
        guard num_unit_display(f) <= 2 else { return KernelStatus.InvalidArg; }
    }
    guard num_notation(f) <= 4 else { return KernelStatus.InvalidArg; }
    guard num_sign_display(f) <= 5 else { return KernelStatus.InvalidArg; }
    guard num_rounding_mode(f) <= 8 else { return KernelStatus.InvalidArg; }
    guard is_valid_rounding_inc(spec.rounding_increment) else { return KernelStatus.InvalidArg; }
    let d_rc = validate_digit_bounds(spec.digits);
    guard d_rc == KernelStatus.Ok else { return d_rc; }
    if spec.numsys_len > 0 {
        return validate_ascii_slice(in_buf, spec.numsys_off, spec.numsys_len, 3, MAX_NUMSYS_BYTES, false);
    }
    return KernelStatus.Ok;
}

fn validate_datetime_spec(spec: DateTimeSpecPacked, in_buf: const u8[:]) -> KernelStatus {
    guard spec.date_style <= 4 && spec.time_style <= 4 else { return KernelStatus.InvalidArg; }
    guard spec.is_raw_pattern <= 1 else { return KernelStatus.InvalidArg; }
    guard span_in_bounds(spec.tz, in_buf.len) && (spec.tz.len as i64) <= 128 else {
        return KernelStatus.InvalidArg;
    }
    guard span_in_bounds(spec.spec, in_buf.len) else { return KernelStatus.InvalidArg; }
    return KernelStatus.Ok;
}

fn validate_collate_spec(opts: CollateSpecPacked) -> KernelStatus {
    guard opts.sensitivity <= 3 && opts.case_first <= 2 else { return KernelStatus.InvalidArg; }
    guard opts.numeric <= 1 && opts.ignore_punctuation <= 1 else { return KernelStatus.InvalidArg; }
    return KernelStatus.Ok;
}

fn required_handle_kind(op: OpKind) -> HandleKind {
    return match op {
        NumberFormat => HandleKind.NumberFormat,
        DateTimeFormat => HandleKind.DateTimeFormat,
        Collate => HandleKind.Collator,
        PluralSelect => HandleKind.PluralRules,
        Segment => HandleKind.Segmenter,
        _ => HandleKind.None,
    };
}

fn alloc_handle(st: IcuKernelState&, kind: HandleKind, spec_id: u32) -> u32 {
    guard kind != HandleKind.None else { return 0; }
    for i in 0..MAX_KERNEL_HANDLES {
        if !st.slots[i].in_use {
            var next_gen = st.slots[i].gen + 1;
            if next_gen == 0 {
                next_gen = 1;
            }
            st.slots[i].gen = next_gen;
            st.slots[i].kind = kind;
            st.slots[i].in_use = true;
            st.slots[i].spec_id = spec_id;
            st.open_count += 1;
            return ((next_gen as u32) << 16) | ((i + 1) as u32);
        }
    }
    return 0;
}

fn lookup_handle(st: const IcuKernelState&, handle: u32, expected_kind: HandleKind) -> bool {
    guard handle != 0 else { return false; }
    let idx = (handle & 0xFFFF) as i64;
    let gen = (handle >> 16) as u16;
    guard idx >= 1 && idx <= MAX_KERNEL_HANDLES && gen != 0 else { return false; }
    let slot = st.slots[idx - 1];
    return slot.in_use && slot.gen == gen && slot.kind == expected_kind;
}

fn close_handle(st: IcuKernelState&, handle: u32) -> KernelStatus {
    guard handle != 0 else { return KernelStatus.InvalidHandle; }
    let idx = (handle & 0xFFFF) as i64;
    let gen = (handle >> 16) as u16;
    guard idx >= 1 && idx <= MAX_KERNEL_HANDLES && gen != 0 else {
        return KernelStatus.InvalidHandle;
    }
    guard st.slots[idx - 1].in_use && st.slots[idx - 1].gen == gen else {
        return KernelStatus.InvalidHandle;
    }
    var next_gen = st.slots[idx - 1].gen + 1;
    if next_gen == 0 {
        next_gen = 1;
    }
    st.slots[idx - 1].in_use = false;
    st.slots[idx - 1].kind = HandleKind.None;
    st.slots[idx - 1].gen = next_gen;
    st.slots[idx - 1].spec_id = 0;
    if st.open_count > 0 {
        st.open_count -= 1;
    }
    st.closed_count += 1;
    return KernelStatus.Ok;
}

fn emit_fx(out_fx: IcuEffect[:], fx: IcuEffect) -> i64 {
    guard out_fx.len > 0 else { return 0; }
    out_fx[0] = fx;
    return 1;
}

fn reject(st: IcuKernelState&, out_fx: IcuEffect[:], status: KernelStatus) -> i64 {
    st.last_status = status;
    st.rejected_count += 1;
    return emit_fx(out_fx, IcuEffect.Reject { status: status });
}

fn next_req_id(st: IcuKernelState&) -> u32 {
    let id = st.next_req_id;
    st.next_req_id = if id == 0xFFFFFFFF { 1 } else { id + 1 };
    return id;
}

fn step_open(
    st:      IcuKernelState&,
    kind:    HandleKind,
    locale:  TextSpan,
    spec_id: u32,
    in_buf:  const u8[:],
    out_fx:  IcuEffect[:],
) -> i64 {
    guard kind != HandleKind.None else { return reject(st, out_fx, KernelStatus.InvalidArg); }
    guard span_in_bounds(locale, in_buf.len) else {
        return reject(st, out_fx, KernelStatus.InvalidArg);
    }
    let loff = locale.off as i64;
    let llen = locale.len as i64;
    let lrc = validate_bcp47_pre(in_buf[loff..loff + llen], true);
    guard lrc == KernelStatus.Ok else { return reject(st, out_fx, lrc); }
    let h = alloc_handle(st, kind, spec_id);
    guard h != 0 else { return reject(st, out_fx, KernelStatus.LimitExceeded); }
    let req = next_req_id(st);
    st.pending_req_id = req;
    st.pending_kind = 1;
    st.last_status = KernelStatus.Ok;
    return emit_fx(
        out_fx,
        IcuEffect.CallNative {
            req_id: req,
            handle: h,
            op:     OpKind.CanonicalizeLocale,
            a:      locale,
            b:      TextSpan { .. },
        },
    );
}

fn validate_exec_op(op: OpKind, in_buf: const u8[:]) -> KernelStatus {
    return match op {
        NumberFormat n => validate_number_spec(n.spec, in_buf),
        DateTimeFormat d => validate_datetime_spec(d.spec, in_buf),
        Collate c => validate_collate_spec(c.opts),
        BidiResolve => KernelStatus.Unsupported,
        _ => KernelStatus.Ok,
    };
}

fn step_exec(
    st:     IcuKernelState&,
    handle: u32,
    op:     OpKind,
    a:      TextSpan,
    b:      TextSpan,
    in_buf: const u8[:],
    out_fx: IcuEffect[:],
) -> i64 {
    guard span_in_bounds(a, in_buf.len) && span_in_bounds(b, in_buf.len) else {
        return reject(st, out_fx, KernelStatus.InvalidArg);
    }
    let op_rc = validate_exec_op(op, in_buf);
    guard op_rc == KernelStatus.Ok else { return reject(st, out_fx, op_rc); }
    let need = required_handle_kind(op);
    if need != HandleKind.None {
        guard lookup_handle(st, handle, need) else {
            return reject(st, out_fx, KernelStatus.InvalidHandle);
        }
    }
    let req = next_req_id(st);
    st.pending_req_id = req;
    st.pending_kind = 2;
    st.last_status = KernelStatus.Ok;
    return emit_fx(
        out_fx,
        IcuEffect.CallNative { req_id: req, handle: handle, op: op, a: a, b: b },
    );
}

fn step_ack(
    st:         IcuKernelState&,
    req_id:     u32,
    status:     KernelStatus,
    text_len:   u32,
    part_count: u32,
    out_buf:    const u8[:],
    parts:      const icu::FormatPart[:],
    out_fx:     IcuEffect[:],
) -> i64 {
    guard st.pending_req_id != 0 && req_id == st.pending_req_id else {
        return reject(st, out_fx, KernelStatus.InvalidHandle);
    }
    st.pending_req_id = 0;
    st.pending_kind = 0;
    if status == KernelStatus.BufferTooSmall {
        st.last_status = status;
        return emit_fx(out_fx, IcuEffect.NeedBiggerBuffer { required: text_len });
    }
    if status != KernelStatus.Ok {
        return reject(st, out_fx, status);
    }
    if part_count > 0 {
        let pv = verify_format_parts(out_buf, text_len, parts, part_count);
        guard pv == KernelStatus.Ok else { return reject(st, out_fx, pv); }
        st.last_status = KernelStatus.Ok;
        return emit_fx(out_fx, IcuEffect.EmitPartsChecked { count: part_count });
    }
    st.last_status = KernelStatus.Ok;
    return 0;
}

fn step_close(st: IcuKernelState&, handle: u32, out_fx: IcuEffect[:]) -> i64 {
    let rc = close_handle(st, handle);
    if rc != KernelStatus.Ok {
        return reject(st, out_fx, rc);
    }
    st.last_status = KernelStatus.Ok;
    return 0;
}

fn step_decode(
    st:           IcuKernelState&,
    src:          TextSpan,
    pos:          u32,
    backward:     bool,
    wtf8_combine: bool,
    in_buf:       const u8[:],
    out_fx:       IcuEffect[:],
) -> i64 {
    guard span_in_bounds(src, in_buf.len) && pos <= src.len else {
        return reject(st, out_fx, KernelStatus.InvalidArg);
    }
    let soff = src.off as i64;
    let slen = src.len as i64;
    let slice = in_buf[soff..soff + slen];
    var cp:       u32 = 0;
    var next_pos: u32 = 0;
    var bad = false;
    if backward {
        cp, next_pos, bad = decode_utf8_bwd(slice, pos, wtf8_combine);
    } else {
        cp, next_pos, bad = decode_utf8_fwd(slice, pos, wtf8_combine);
    }
    st.last_status = KernelStatus.Ok;
    return emit_fx(
        out_fx,
        IcuEffect.EmitCodepoint { cp: cp, next_pos: next_pos, malformed: bad },
    );
}

// Pure transition function: validates inputs, advances caller-owned handle and
// request state, and writes at most one effect record into `out_fx`.
fn step(
    st:      IcuKernelState&,
    input:   IcuInput,
    in_buf:  const u8[:],
    out_buf: u8[:],
    parts:   icu::FormatPart[:],
    out_fx:  IcuEffect[:],
) -> i64 {
    return match input {
        OpenHandle o => step_open(st, o.kind, o.locale, o.spec_id, in_buf, out_fx),
        CloseHandle c => step_close(st, c.handle, out_fx),
        Exec e => step_exec(st, e.handle, e.op, e.a, e.b, in_buf, out_fx),
        DecodeUtf8Step d => step_decode(st, d.src, d.pos, d.backward, d.wtf8_combine, in_buf, out_fx),
        BackendAck a => step_ack(
            st,
            a.req_id,
            a.status,
            a.text_len,
            a.part_count,
            out_buf,
            parts,
            out_fx,
        ),
    };
}
