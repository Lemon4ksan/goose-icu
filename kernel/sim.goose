// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Deterministic seeded simulator for `namespace icu_kernel`.
// Drives boundary lengths, BCP-47 locales, UTF-8/WTF-8 surrogates, casing and
// BiDi inputs, handle lifecycle replay, FormatPart spans, and offline skeleton
// generation with zero globals, zero heap allocations, and no System ICU dependency.
namespace icu_kernel;

import icu;
import .ir;
import .utf8;
import .step;
import .skeleton;

const FNV_OFFSET: u64 = 0xcbf29ce484222325;
const FNV_PRIME:  u64 = 0x100000001b3;

struct SimRng {
    state: u64 = 0,
}

fn rng_next(rng: SimRng&) -> u64 {
    rng.state += 0x9e3779b97f4a7c15;
    var z = rng.state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return z ^ (z >> 31);
}

struct SimReport {
    steps:            u64 = 0,
    rejected:         u64 = 0,
    malformed_utf8:   u64 = 0,
    bidi_unsupported: u64 = 0,
    trace_hash:       u64 = FNV_OFFSET,
    failures:         u64 = 0,
}

fn hash_u64(rep: SimReport&, v: u64) {
    rep.trace_hash = (rep.trace_hash ^ v) * FNV_PRIME;
}

fn is_reject_status(fx: IcuEffect, want: KernelStatus) -> bool {
    return match fx {
        Reject r => r.status == want,
        _ => false,
    };
}

fn sim_utf8_case(rep: SimReport&, data: const u8[:], wtf8_combine: bool) {
    var pos: u32 = 0;
    let limit = data.len as u32;
    let max_iter = data.len + 1;
    var guard_n = 0;
    while pos < limit && guard_n <= max_iter {
        let cp, next_pos, bad = decode_utf8_fwd(data, pos, wtf8_combine);
        if next_pos <= pos || next_pos > limit {
            rep.failures += 1;
            return;
        }
        if bad {
            rep.malformed_utf8 += 1;
        } else {
            // Invariant(utf8-sym): valid forward step matches backward boundary.
            // Cost: bidirectional cursor APIs split inside multi-byte sequences.
            let bcp, prev_pos, bbad = decode_utf8_bwd(data, next_pos, wtf8_combine);
            if bbad || prev_pos != pos || bcp != cp {
                rep.failures += 1;
            }
        }
        let bad_bit: u64 = if bad { 1 } else { 0 };
        hash_u64(rep, ((cp as u64) << 17) ^ next_pos ^ bad_bit);
        rep.steps += 1;
        pos = next_pos;
        guard_n += 1;
    }
    if pos != limit {
        rep.failures += 1;
    }
}

fn sim_utf8_corpus(rng: SimRng&, rep: SimReport&) {
    let overlong2:  u8[2]  = [0xC0, 0xAF];
    let overlong3:  u8[3]  = [0xE0, 0x80, 0xAF];
    let overlong4:  u8[4]  = [0xF0, 0x80, 0x80, 0xAF];
    let lone_hi:    u8[3]  = [0xED, 0xA0, 0x80];
    let lone_lo:    u8[3]  = [0xED, 0xBF, 0xBF];
    let rev_pair:   u8[6]  = [0xED, 0xB0, 0x80, 0xED, 0xA0, 0x80];
    let wtf8_emoji: u8[6]  = [0xED, 0xA0, 0xBD, 0xED, 0xB8, 0x80];
    let max_scalar: u8[4]  = [0xF4, 0x8F, 0xBF, 0xBF];
    let above_max:  u8[4]  = [0xF4, 0x90, 0x80, 0x80];
    let trunc3:     u8[2]  = [0xE2, 0x82];
    let bidi_iso:   u8[12] = [0xE2, 0x81, 0xA6, 0xE2, 0x81, 0xA9, 0xE2, 0x80, 0xAA, 0xE2, 0x80, 0xAE];
    sim_utf8_case(rep, overlong2[..], false);
    sim_utf8_case(rep, overlong3[..], false);
    sim_utf8_case(rep, overlong4[..], false);
    sim_utf8_case(rep, lone_hi[..], true);
    sim_utf8_case(rep, lone_lo[..], true);
    sim_utf8_case(rep, rev_pair[..], true);
    sim_utf8_case(rep, wtf8_emoji[..], true);
    sim_utf8_case(rep, wtf8_emoji[..], false);
    sim_utf8_case(rep, max_scalar[..], false);
    sim_utf8_case(rep, above_max[..], false);
    sim_utf8_case(rep, trunc3[..], false);
    sim_utf8_case(rep, bidi_iso[..], false);
    let nfd_comb: u8[3] = ['e', 0xCC, 0x81];
    sim_utf8_case(rep, "iIİıßẞ()", false);
    sim_utf8_case(rep, nfd_comb[..], false);

    // Seeded random byte sequences to prove progress and no panics.
    var fuzz: u8[64] = [0; 64];
    for _ in 0..8 {
        let flen = (rng_next(rng) % 65) as i64;
        for j in 0..flen {
            fuzz[j] = (rng_next(rng) & 0xFF) as u8;
        }
        sim_utf8_case(rep, fuzz[..flen], (rng_next(rng) & 1) == 1);
    }
}

fn sim_locales(rep: SimReport&) {
    let valid_tags: const u8[:][8] = [
        "", "en_us", "tr-TR", "az", "lt", "zh-Hans-CN", "sr-Cyrl-RS", "ar-EG-u-nu-arab",
    ];
    for &tag in valid_tags {
        let st = validate_bcp47_pre(tag, true);
        if st != KernelStatus.Ok {
            rep.failures += 1;
        }
        hash_u64(rep, (tag.len as u64) ^ 0xA1);
        rep.steps += 1;
    }
    let bad_tags: const u8[:][6] = [
        "en--US", "-en", "en-", "abcdefghi", "en-variant1-variant1", "en\0US",
    ];
    for &tag in bad_tags {
        let st = validate_bcp47_pre(tag, false);
        if st == KernelStatus.Ok {
            rep.failures += 1;
        } else {
            rep.rejected += 1;
        }
        hash_u64(rep, (tag.len as u64) ^ 0xB2);
        rep.steps += 1;
    }
    var long_tag: u8[260] = ['a'; 260];
    if validate_bcp47_pre(long_tag[..], true) == KernelStatus.Ok {
        rep.failures += 1;
    } else {
        rep.rejected += 1;
    }
    rep.steps += 1;
}

fn sim_boundary_and_lifecycle(st: IcuKernelState&, rep: SimReport&) {
    let lens: i64[8] = [0, 1, 2, 3, 4, 127, 128, 4096];
    var big_in:  u8[4096]           = ['x'; 4096];
    var out_buf: u8[16]             = [0; 16];
    var parts:   icu::FormatPart[4] = [icu::FormatPart { .. }; 4];
    var fx:      IcuEffect[2]       = [IcuEffect.EmitPartsChecked { count: 0 }; 2];

    for blen in lens {
        let sp = TextSpan { off: 0, len: blen as u32 };
        let nf = step(
            st,
            IcuInput.Exec {
                handle: 0,
                op:     OpKind.Normalize { form: icu::NormalizationForm.Nfc },
                a:      sp,
                b:      TextSpan { .. },
            },
            big_in[..],
            out_buf[..],
            parts[..],
            fx[..],
        );
        if nf != 1 {
            rep.failures += 1;
        }
        let ack_req = st.pending_req_id;
        let afx = step(
            st,
            IcuInput.BackendAck {
                req_id:     ack_req,
                status:     if blen > 16 { KernelStatus.BufferTooSmall } else { KernelStatus.Ok },
                text_len:   blen as u32,
                part_count: 0,
            },
            big_in[..],
            out_buf[..],
            parts[..],
            fx[..],
        );
        if blen > 16 {
            let need_ok = if afx == 1 {
                match fx[0] {
                    NeedBiggerBuffer nb => nb.required == (blen as u32),
                    _ => false,
                }
            } else {
                false
            };
            if !need_ok {
                rep.failures += 1;
            }
        }
        hash_u64(rep, (blen as u64) ^ ack_req);
        rep.steps += 1;
    }

    // BiDiResolve must always reject with Unsupported.
    let bfx = step(
        st,
        IcuInput.Exec {
            handle: 0,
            op:     OpKind.BidiResolve { base_dir: 0 },
            a:      TextSpan { off: 0, len: 4 },
            b:      TextSpan { .. },
        },
        big_in[..],
        out_buf[..],
        parts[..],
        fx[..],
    );
    if bfx == 1 && is_reject_status(fx[0], KernelStatus.Unsupported) {
        rep.bidi_unsupported += 1;
    } else {
        rep.failures += 1;
    }

    // Open -> Close -> stale handle replay -> double close.
    let loc_txt = "en-US";
    let ofx = step(
        st,
        IcuInput.OpenHandle {
            kind:    HandleKind.NumberFormat,
            locale:  TextSpan { off: 0, len: loc_txt.len as u32 },
            spec_id: 7,
        },
        loc_txt,
        out_buf[..],
        parts[..],
        fx[..],
    );
    var opened_h: u32 = 0;
    if ofx == 1 {
        opened_h = match fx[0] {
            CallNative cn => cn.handle,
            _ => 0,
        };
    }
    let _ = step(
        st,
        IcuInput.BackendAck { req_id: st.pending_req_id, status: KernelStatus.Ok, text_len: 0, part_count: 0 },
        loc_txt,
        out_buf[..],
        parts[..],
        fx[..],
    );
    let _ = step(st, IcuInput.CloseHandle { handle: opened_h }, loc_txt, out_buf[..], parts[..], fx[..]);
    let sfx = step(
        st,
        IcuInput.Exec {
            handle: opened_h,
            op:     OpKind.NumberFormat { spec: NumberSpecPacked { .. } },
            a:      TextSpan { .. },
            b:      TextSpan { .. },
        },
        loc_txt,
        out_buf[..],
        parts[..],
        fx[..],
    );
    if sfx != 1 || !is_reject_status(fx[0], KernelStatus.InvalidHandle) {
        rep.failures += 1;
    } else {
        rep.rejected += 1;
    }
    let dfx = step(st, IcuInput.CloseHandle { handle: opened_h }, loc_txt, out_buf[..], parts[..], fx[..]);
    if dfx != 1 || !is_reject_status(fx[0], KernelStatus.InvalidHandle) {
        rep.failures += 1;
    } else {
        rep.rejected += 1;
    }
    rep.steps += 4;
}

fn sim_parts_and_skeletons(rng: SimRng&, rep: SimReport&) {
    let utf8_sample = "€1,234"; // € is 3 bytes [0..3), digits follow.
    let slen = utf8_sample.len as u32;
    var good: icu::FormatPart[2] = [
        icu::FormatPart { kind: icu::PART_CURRENCY, start: 0, end: 3, .. },
        icu::FormatPart { kind: icu::PART_INTEGER, start: 3, end: slen, .. },
    ];
    if verify_format_parts(utf8_sample, slen, good[..], 2) != KernelStatus.Ok {
        rep.failures += 1;
    }
    // Split directly inside € UTF-8 sequence must be rejected.
    var bad_mid: icu::FormatPart[2] = [
        icu::FormatPart { kind: icu::PART_CURRENCY, start: 0, end: 1, .. },
        icu::FormatPart { kind: icu::PART_INTEGER, start: 1, end: slen, .. },
    ];
    if verify_format_parts(utf8_sample, slen, bad_mid[..], 2) == KernelStatus.Ok {
        rep.failures += 1;
    } else {
        rep.rejected += 1;
    }

    var skel_out: u8[128] = [0; 128];
    let in_buf = "meterarab";
    for _ in 0..32 {
        let style = (rng_next(rng) % 5) as u32; // includes invalid 4
        let rm = (rng_next(rng) % 10) as u32; // includes invalid 9
        let spec = NumberSpecPacked {
            flags: pack_number_flags(
                style,
                (rng_next(rng) % 4) as u32,
                (rng_next(rng) % 2) as u32,
                (rng_next(rng) % 3) as u32,
                (rng_next(rng) % 5) as u32,
                (rng_next(rng) % 2) as u32,
                (rng_next(rng) % 4) as u32,
                (rng_next(rng) % 6) as u32,
                rm,
                (rng_next(rng) % 2) as u32,
            ),
            currency: ['u', 's', 'd'],
            unit_off: 0,
            unit_len: if style == 3 { 5 } else { 0 },
            ..
        };
        let n, s = build_number_skeleton(spec, in_buf, skel_out[..]);
        if s == KernelStatus.Ok && n <= 0 {
            rep.failures += 1;
        }
        hash_u64(rep, (n as u64) ^ ((style as u64) << 8) ^ rm);
        rep.steps += 1;
    }
}

fn run_sim(seed: u64) -> SimReport {
    var rng = SimRng { state: seed };
    var st = IcuKernelState { .. };
    var rep = SimReport { .. };
    sim_utf8_corpus(rng, rep);
    sim_locales(rep);
    sim_boundary_and_lifecycle(st, rep);
    sim_parts_and_skeletons(rng, rep);
    return rep;
}
