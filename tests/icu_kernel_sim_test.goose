// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Deterministic simulator and contract tests for `namespace icu_kernel`.
//
// RUN: goose build -o %t.exe %s
// RUN: %t.exe
import std;
import icu from "..";
import icu_kernel from "../kernel";
import lit from "github.com/Lemon4ksan/goose-lit@v0.1.0";

fn bytes_eq(a: const u8[:], b: const u8[:]) -> bool {
    guard a.len == b.len else { return false; }
    for x, i in a {
        if x != b[i] {
            return false;
        }
    }
    return true;
}

fn test_determinism_and_fuzzer(t: lit::T&) {
    t.run("Seeded simulator is deterministic with zero invariant failures") { sub: lit::T& =>
        let r1 = icu_kernel::run_sim(0x123456789ABCDEF0);
        let r2 = icu_kernel::run_sim(0x123456789ABCDEF0);
        let r3 = icu_kernel::run_sim(0x0FEDCBA987654321);
        sub.assert_true(r1.failures == 0, "seed 1 zero failures");
        sub.assert_true(r1.trace_hash == r2.trace_hash, "identical seed reproduces hash");
        sub.assert_true(r1.trace_hash != r3.trace_hash, "distinct seeds produce distinct hashes");
        sub.assert_true(r1.malformed_utf8 > 0, "malformed UTF-8 paths exercised");
        sub.assert_true(r1.bidi_unsupported == 1, "BidiResolve reported Unsupported");
        sub.assert_true(
            bytes_eq(icu_kernel::kernel_status_name(icu_kernel::KernelStatus.Unsupported), "Unsupported"),
            "kernel_status_name Unsupported",
        );
    };
}

fn test_utf8_and_parts(t: lit::T&) {
    t.run("WTF-8 combining pairs decode cleanly while lone surrogates flag malformed") { sub: lit::T& =>
        let pair: u8[6] = [0xED, 0xA0, 0xBD, 0xED, 0xB8, 0x80];
        let cp, next_p, bad = icu_kernel::decode_utf8_fwd(pair[..], 0, true);
        sub.assert_true(!bad && cp == 0x1F600 && next_p == 6, "fwd WTF-8 U+1F600");
        let bcp, prev_p, bbad = icu_kernel::decode_utf8_bwd(pair[..], 6, true);
        sub.assert_true(!bbad && bcp == 0x1F600 && prev_p == 0, "bwd WTF-8 U+1F600");

        let _, _, strict_bad = icu_kernel::decode_utf8_fwd(pair[..], 0, false);
        sub.assert_true(strict_bad, "strict UTF-8 rejects surrogate pair bytes");

        let lone: u8[3] = [0xED, 0xA0, 0x80];
        let _, lnext, lbad = icu_kernel::decode_utf8_fwd(lone[..], 0, true);
        sub.assert_true(lbad && lnext == 3, "lone high surrogate flagged malformed");
    };

    t.run("FormatPart verifier enforces contiguity, bounds, and UTF-8 boundaries") { sub: lit::T& =>
        let text = "$1,234";
        var ok_parts: icu::FormatPart[4] = [
            icu::FormatPart { kind: icu::PART_CURRENCY, start: 0, end: 1, .. },
            icu::FormatPart { kind: icu::PART_INTEGER, start: 1, end: 2, .. },
            icu::FormatPart { kind: icu::PART_GROUP, start: 2, end: 3, .. },
            icu::FormatPart { kind: icu::PART_INTEGER, start: 3, end: 6, .. },
        ];
        sub.assert_true(
            icu_kernel::verify_format_parts(text, 6, ok_parts[..], 4) == icu_kernel::KernelStatus.Ok,
            "valid contiguous parts pass",
        );
        var gap_parts: icu::FormatPart[2] = [
            icu::FormatPart { kind: icu::PART_CURRENCY, start: 0, end: 1, .. },
            icu::FormatPart { kind: icu::PART_INTEGER, start: 2, end: 6, .. },
        ];
        sub.assert_true(
            icu_kernel::verify_format_parts(text, 6, gap_parts[..], 2) == icu_kernel::KernelStatus.InvalidArg,
            "gap between parts rejected",
        );
    };
}

fn test_skeleton_and_bounds(t: lit::T&) {
    t.run("Pure skeleton builder matches ECMA-402 rules and rejects conflicts") { sub: lit::T& =>
        var dst: u8[128] = [0; 128];
        let spec_cur = icu_kernel::NumberSpecPacked {
            flags:    icu_kernel::pack_number_flags(1, 2, 1, 0, 0, 0, 0, 0, 0, 0),
            digits:   [2, 2, 2, -1, -1],
            currency: ['u', 's', 'd'],
            ..
        };
        let n1, s1 = icu_kernel::build_number_skeleton(spec_cur, "", dst[..]);
        sub.assert_true(s1 == icu_kernel::KernelStatus.Ok, "currency skeleton ok");
        sub.assert_true(
            bytes_eq(
                dst[..n1],
                "currency/USD unit-width-iso-code integer-width/+00 .00 rounding-mode-half-up sign-accounting",
            ),
            "currency skeleton exact match",
        );

        let spec_inc = icu_kernel::NumberSpecPacked {
            flags:              icu_kernel::pack_number_flags(0, 0, 0, 0, 0, 0, 1, 1, 8, 1),
            rounding_increment: 5,
            digits:             [-1, 2, 2, -1, -1],
            numsys_off:         0,
            numsys_len:         4,
            ..
        };
        let n2, s2 = icu_kernel::build_number_skeleton(spec_inc, "arab", dst[..]);
        sub.assert_true(s2 == icu_kernel::KernelStatus.Ok, "increment skeleton ok");
        sub.assert_true(
            bytes_eq(
                dst[..n2],
                "group-off precision-increment/0.05/w rounding-mode-half-even sign-always numbering-system/arab",
            ),
            "increment skeleton exact match",
        );

        let conflict = icu_kernel::NumberSpecPacked {
            digits: [-1, 0, 2, 1, 3],
            ..
        };
        let _, s3 = icu_kernel::build_number_skeleton(conflict, "", dst[..]);
        sub.assert_true(
            s3 == icu_kernel::KernelStatus.InvalidArg,
            "mixed fraction and significant digits rejected",
        );
    };
}

fn test_adapter_dispatch(t: lit::T&) {
    t.run("Kernel step dispatches stateless locale canonicalize through adapter_icu") { sub: lit::T& =>
        sub.assert_true(icu::is_available(), "system ICU available");
        var st = icu_kernel::IcuKernelState { .. };
        let in_buf = "en_us";
        var out_buf: u8[64]                   = [0; 64];
        var parts:   icu::FormatPart[4]       = [icu::FormatPart { .. }; 4];
        var fx:      icu_kernel::IcuEffect[2] = [icu_kernel::IcuEffect.EmitPartsChecked { count: 0 }; 2];
        var next_fx: icu_kernel::IcuEffect[2] = [icu_kernel::IcuEffect.EmitPartsChecked { count: 0 }; 2];

        let nfx = icu_kernel::step(
            st,
            icu_kernel::IcuInput.Exec {
                handle: 0,
                op:     icu_kernel::OpKind.CanonicalizeLocale,
                a:      icu_kernel::TextSpan { off: 0, len: in_buf.len as u32 },
                b:      icu_kernel::TextSpan { .. },
            },
            in_buf,
            out_buf[..],
            parts[..],
            fx[..],
        );
        sub.assert_true(nfx == 1, "emits one CallNative effect");
        let written, _, kst = icu_kernel::dispatch_effect(
            st, fx[0], in_buf, out_buf[..], parts[..], next_fx[..],
        );
        sub.assert_true(kst == icu_kernel::KernelStatus.Ok, "adapter canonicalize ok");
        sub.assert_true(bytes_eq(out_buf[..written], "en-US"), "canonicalized en_us -> en-US");
        sub.assert_true(st.pending_req_id == 0, "BackendAck cleared pending request");

        let spec = icu_kernel::NumberSpecPacked {
            flags:    icu_kernel::pack_number_flags(1, 0, 0, 0, 0, 0, 0, 0, 0, 0),
            digits:   [-1, 2, 2, -1, -1],
            currency: ['U', 'S', 'D'],
            ..
        };
        var nf, nst = icu_kernel::open_number_format_packed("en-US", spec, "");
        sub.assert_true(nst == icu_kernel::KernelStatus.Ok, "packed currency NumberFormat open ok");
        defer icu::number_format_close(nf);
        let fn_len, ferr = icu::number_format_f64(nf, 1234.5, out_buf[..]);
        sub.assert_true(ferr == icu::IcuError.Ok && bytes_eq(out_buf[..fn_len], "$1,234.50"), "packed format $1,234.50");
    };
}

fn main() {
    var runner = lit::new_runner(
        "goose-icu kernel simulator and contract tests",
        lit::Verbosity.Verbose,
    );
    lit::run_case(runner, "1. Determinism and Fuzzer", test_determinism_and_fuzzer);
    lit::run_case(runner, "2. UTF-8, WTF-8, and FormatParts", test_utf8_and_parts);
    lit::run_case(runner, "3. Pure Number Skeleton and Bounds", test_skeleton_and_bounds);
    lit::run_case(runner, "4. Adapter Dispatch and Packed Open", test_adapter_dispatch);
    let ok = lit::finish(runner);
    assert(ok);
}
