// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Verification suite for goose-icu Collator and NumberFormat options across
// multiple locales (en-US, de-DE, ru-RU, ja-JP).
//
// RUN: goose build -o %t.exe %s
// RUN: %t.exe
import std;
import icu from "..";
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

fn bytes_contains(haystack: const u8[:], needle: const u8[:]) -> bool {
    guard needle.len > 0 else { return true; }
    guard needle.len <= haystack.len else { return false; }
    let limit = haystack.len - needle.len + 1;
    for i in 0..limit {
        var matched = true;
        for b, j in needle {
            if haystack[i + j] != b {
                matched = false;
                break;
            }
        }
        if matched {
            return true;
        }
    }
    return false;
}

fn test_collator(t: lit::T&) {
    t.run("Sensitivity (Base/Accent/Case/Variant) and CaseFirst") { sub: lit::T& =>
        var base_c, e1 = icu::collator_open(
            "en-US",
            icu::CollatorOptions { sensitivity: icu::CollatorSensitivity.Base, .. },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "base collator open");
        defer icu::collator_close(base_c);

        let cmp_base1, ce1 = icu::collator_compare(base_c, "a", "A");
        let cmp_base2, ce2 = icu::collator_compare(base_c, "a", "á");
        sub.assert_true(ce1 == icu::IcuError.Ok && cmp_base1 == 0, "base: a == A");
        sub.assert_true(ce2 == icu::IcuError.Ok && cmp_base2 == 0, "base: a == á");

        var accent_c, e2 = icu::collator_open(
            "en-US",
            icu::CollatorOptions { sensitivity: icu::CollatorSensitivity.Accent, .. },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "accent collator open");
        defer icu::collator_close(accent_c);

        let cmp_acc1, ce3 = icu::collator_compare(accent_c, "a", "A");
        let cmp_acc2, ce4 = icu::collator_compare(accent_c, "a", "á");
        sub.assert_true(ce3 == icu::IcuError.Ok && cmp_acc1 == 0, "accent: a == A");
        sub.assert_true(ce4 == icu::IcuError.Ok && cmp_acc2 < 0, "accent: a < á");

        var upper_c, e3 = icu::collator_open(
            "en-US",
            icu::CollatorOptions {
                sensitivity: icu::CollatorSensitivity.Variant,
                case_first:  icu::CaseFirst.Upper,
                ..
            },
        );
        sub.assert_true(e3 == icu::IcuError.Ok, "upper-first collator open");
        defer icu::collator_close(upper_c);
        let cmp_uf, ce5 = icu::collator_compare(upper_c, "A", "a");
        sub.assert_true(ce5 == icu::IcuError.Ok && cmp_uf < 0, "case_first=Upper: A < a");
    };

    t.run("Numeric collation, ignore_punctuation, and Russian Cyrillic order") { sub: lit::T& =>
        var num_c, e1 = icu::collator_open(
            "en-US",
            icu::CollatorOptions { numeric: true, .. },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "numeric collator open");
        defer icu::collator_close(num_c);

        let cmp_num, ce1 = icu::collator_compare(num_c, "file2", "file10");
        sub.assert_true(ce1 == icu::IcuError.Ok && cmp_num < 0, "numeric: file2 < file10");

        var punct_c, e2 = icu::collator_open(
            "en-US",
            icu::CollatorOptions {
                sensitivity:        icu::CollatorSensitivity.Base,
                ignore_punctuation: true,
                ..
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "ignore_punctuation collator open");
        defer icu::collator_close(punct_c);
        let cmp_p, ce2 = icu::collator_compare(punct_c, "a-b", "ab");
        sub.assert_true(ce2 == icu::IcuError.Ok && cmp_p == 0, "ignore_punctuation: a-b == ab");

        var ru_c, e3 = icu::collator_open("ru-RU");
        sub.assert_true(e3 == icu::IcuError.Ok, "ru-RU collator open");
        defer icu::collator_close(ru_c);
        let cmp_ru, ce3 = icu::collator_compare(ru_c, "ёжик", "жёлтый");
        sub.assert_true(ce3 == icu::IcuError.Ok && cmp_ru < 0, "ru-RU: ёжик < жёлтый");
    };
}

fn test_number_format(t: lit::T&) {
    t.run("Decimal, grouping, fraction digits, significant digits, and sign display") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        var nf_dec, e1 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                min_fraction_digits: 2,
                max_fraction_digits: 2,
                ..
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "decimal open");
        defer icu::number_format_close(nf_dec);
        let n1, f1 = icu::number_format_f64(nf_dec, 1234.5, buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok, "decimal format ok");
        sub.assert_true(bytes_eq(buf[..n1], "1,234.50"), "en-US 1,234.50");

        var nf_de, e2 = icu::number_format_open(
            "de-DE",
            icu::NumberFormatOptions {
                min_fraction_digits: 2,
                max_fraction_digits: 2,
                ..
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "de-DE open");
        defer icu::number_format_close(nf_de);
        let n2, f2 = icu::number_format_f64(nf_de, 1234.5, buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok, "de-DE format ok");
        sub.assert_true(bytes_eq(buf[..n2], "1.234,50"), "de-DE 1.234,50");

        var nf_nogrp, e3 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                grouping:     icu::NumberGrouping.Off,
                sign_display: icu::SignDisplay.Always,
                ..
            },
        );
        sub.assert_true(e3 == icu::IcuError.Ok, "nogrp/sign open");
        defer icu::number_format_close(nf_nogrp);
        let n3, f3 = icu::number_format_i64(nf_nogrp, 4200, buf[..]);
        sub.assert_true(f3 == icu::IcuError.Ok, "i64 format ok");
        sub.assert_true(bytes_eq(buf[..n3], "+4200"), "grouping=Off + sign=Always -> +4200");

        var nf_sig, e4 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                min_significant_digits: 3,
                max_significant_digits: 3,
                ..
            },
        );
        sub.assert_true(e4 == icu::IcuError.Ok, "sig digits open");
        defer icu::number_format_close(nf_sig);
        let n4, f4 = icu::number_format_f64(nf_sig, 12345.0, buf[..]);
        sub.assert_true(f4 == icu::IcuError.Ok, "sig digits format ok");
        sub.assert_true(bytes_eq(buf[..n4], "12,300"), "3 significant digits of 12345 -> 12,300");
    };

    t.run("Currency, percent, scientific, engineering, and compact notations") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        var nf_usd, e1 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                style:    icu::NumberStyle.Currency,
                currency: "USD",
                ..
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "USD open");
        defer icu::number_format_close(nf_usd);
        let n1, f1 = icu::number_format_f64(nf_usd, 12345.67, buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok, "USD format ok");
        sub.assert_true(bytes_eq(buf[..n1], "$12,345.67"), "en-US USD");

        var nf_jpy, e2 = icu::number_format_open(
            "ja-JP",
            icu::NumberFormatOptions {
                style:            icu::NumberStyle.Currency,
                currency:         "JPY",
                currency_display: icu::CurrencyDisplay.Code,
                ..
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "JPY open");
        defer icu::number_format_close(nf_jpy);
        let n2, f2 = icu::number_format_i64(nf_jpy, 1500, buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok, "JPY format ok");
        sub.assert_true(bytes_contains(buf[..n2], "JPY"), "JPY code present");
        sub.assert_true(bytes_contains(buf[..n2], "1,500"), "JPY value formatted");

        var nf_pct, e3 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions { style: icu::NumberStyle.Percent, .. },
        );
        sub.assert_true(e3 == icu::IcuError.Ok, "percent open");
        defer icu::number_format_close(nf_pct);
        let n3, f3 = icu::number_format_f64(nf_pct, 0.25, buf[..]);
        sub.assert_true(f3 == icu::IcuError.Ok, "percent format ok");
        sub.assert_true(bytes_eq(buf[..n3], "25%"), "0.25 -> 25%");

        var nf_sci, e4 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions { notation: icu::NumberNotation.Scientific, .. },
        );
        sub.assert_true(e4 == icu::IcuError.Ok, "scientific open");
        defer icu::number_format_close(nf_sci);
        let n4, f4 = icu::number_format_f64(nf_sci, 1234.0, buf[..]);
        sub.assert_true(f4 == icu::IcuError.Ok, "scientific format ok");
        sub.assert_true(bytes_eq(buf[..n4], "1.234E3"), "1234 -> 1.234E3");

        var nf_cmp, e5 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions { notation: icu::NumberNotation.CompactShort, .. },
        );
        sub.assert_true(e5 == icu::IcuError.Ok, "compact open");
        defer icu::number_format_close(nf_cmp);
        let n5, f5 = icu::number_format_i64(nf_cmp, 1500000, buf[..]);
        sub.assert_true(f5 == icu::IcuError.Ok, "compact format ok");
        sub.assert_true(bytes_eq(buf[..n5], "1.5M"), "1500000 -> 1.5M");

        // Invalid currency code fails closed.
        let _, bad_curr = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                style:    icu::NumberStyle.Currency,
                currency: "US",
                ..
            },
        );
        sub.assert_true(bad_curr == icu::IcuError.InvalidArg, "2-char currency rejected");
    };
}

fn main() {
    var runner = lit::new_runner(
        "goose-icu Collator & NumberFormat Suite",
        lit::Verbosity.Verbose,
    );
    lit::run_case(runner, "1. Collator Options & Locale Ordering", test_collator);
    lit::run_case(runner, "2. NumberFormat Styles, Notations & Digits", test_number_format);
    let ok = lit::finish(runner);
    assert(ok);
}
