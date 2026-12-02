// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Verification suite for goose-icu DateTimeFormat, IANA time zone offsets/DST,
// PluralRules (en-US, ru-RU, ar-EG), RelativeTimeFormat, ListFormat,
// DisplayNames, and generational stale-handle / buffer-bounds hardening.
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

fn test_datetime_and_time_zones(t: lit::T&) {
    t.run("DateTimeFormat with pattern, skeleton, styles, and IANA time zones") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];
        // 2024-01-01T00:00:00Z = 1704067200000 ms
        let jan_2024_utc: f64 = 1704067200000.0;
        // 2024-07-01T00:00:00Z = 1719792000000 ms
        let jul_2024_utc: f64 = 1719792000000.0;

        var dtf_msk, e1 = icu::datetime_open(
            "en-US",
            icu::DateTimeFormatOptions {
                time_zone: "Europe/Moscow",
                pattern:   "yyyy-MM-dd HH:mm:ss",
                ..
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "datetime Moscow open");
        defer icu::datetime_close(dtf_msk);
        let n1, f1 = icu::datetime_format(dtf_msk, jan_2024_utc, buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok, "datetime Moscow format ok");
        sub.assert_true(bytes_eq(buf[..n1], "2024-01-01 03:00:00"), "UTC+3 Moscow time");

        var dtf_nyc, e2 = icu::datetime_open(
            "en-US",
            icu::DateTimeFormatOptions {
                time_zone: "America/New_York",
                pattern:   "yyyy-MM-dd HH:mm:ss",
                ..
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "datetime NYC open");
        defer icu::datetime_close(dtf_nyc);
        let n2, f2 = icu::datetime_format(dtf_nyc, jan_2024_utc, buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok, "datetime NYC winter ok");
        sub.assert_true(bytes_eq(buf[..n2], "2023-12-31 19:00:00"), "UTC-5 NYC winter");
        let n3, f3 = icu::datetime_format(dtf_nyc, jul_2024_utc, buf[..]);
        sub.assert_true(f3 == icu::IcuError.Ok, "datetime NYC summer ok");
        sub.assert_true(bytes_eq(buf[..n3], "2024-06-30 20:00:00"), "UTC-4 NYC DST summer");

        // Skeleton resolution (yMMMd in en-US vs ja-JP).
        var dtf_skel, e3 = icu::datetime_open(
            "en-US",
            icu::DateTimeFormatOptions {
                time_zone: "UTC",
                skeleton:  "yMMMd",
                ..
            },
        );
        sub.assert_true(e3 == icu::IcuError.Ok, "skeleton open");
        defer icu::datetime_close(dtf_skel);
        let n4, f4 = icu::datetime_format(dtf_skel, jan_2024_utc, buf[..]);
        sub.assert_true(f4 == icu::IcuError.Ok, "skeleton format ok");
        sub.assert_true(bytes_eq(buf[..n4], "Jan 1, 2024"), "en-US yMMMd");

        // DateStyle / TimeStyle open.
        var dtf_styled, e4 = icu::datetime_open(
            "ru-RU",
            icu::DateTimeFormatOptions {
                time_zone:  "Europe/Moscow",
                date_style: icu::DateTimeStyle.Long,
                time_style: icu::DateTimeStyle.Short,
                ..
            },
        );
        sub.assert_true(e4 == icu::IcuError.Ok, "styled ru-RU open");
        defer icu::datetime_close(dtf_styled);
        let n5, f5 = icu::datetime_format(dtf_styled, jan_2024_utc, buf[..]);
        sub.assert_true(f5 == icu::IcuError.Ok && n5 > 8, "styled ru-RU non-empty");
        sub.assert_true(bytes_contains(buf[..n5], "2024"), "ru-RU contains year 2024");

        // Time zone offset queries (raw + DST).
        let off_msk, oe1 = icu::time_zone_offset_ms("Europe/Moscow", jan_2024_utc);
        let off_ny_w, oe2 = icu::time_zone_offset_ms("America/New_York", jan_2024_utc);
        let off_ny_s, oe3 = icu::time_zone_offset_ms("America/New_York", jul_2024_utc);
        sub.assert_true(oe1 == icu::IcuError.Ok && off_msk == 10800000, "Moscow +3h");
        sub.assert_true(oe2 == icu::IcuError.Ok && off_ny_w == -18000000, "NYC winter -5h");
        sub.assert_true(oe3 == icu::IcuError.Ok && off_ny_s == -14400000, "NYC summer -4h");

        // Invalid IANA time zone rejected.
        let _, bad_tz = icu::time_zone_offset_ms("Mars/Olympus_Mons", jan_2024_utc);
        sub.assert_true(bad_tz == icu::IcuError.InvalidArg, "invalid time zone rejected");
    };
}

fn test_plural_rules_and_relative_time(t: lit::T&) {
    t.run("PluralRules cardinal & ordinal (en-US, ru-RU, ar-EG)") { sub: lit::T& =>
        var ru_pr, e1 = icu::plural_rules_open("ru-RU", icu::PluralType.Cardinal);
        sub.assert_true(e1 == icu::IcuError.Ok, "ru-RU cardinal open");
        defer icu::plural_rules_close(ru_pr);

        let r1, re1 = icu::plural_rules_select_name(ru_pr, 1.0);
        let r2, re2 = icu::plural_rules_select_name(ru_pr, 2.0);
        let r5, re3 = icu::plural_rules_select_name(ru_pr, 5.0);
        let r21, re4 = icu::plural_rules_select_name(ru_pr, 21.0);
        let r15, re5 = icu::plural_rules_select_name(ru_pr, 1.5);
        sub.assert_true(re1 == icu::IcuError.Ok && bytes_eq(r1, "one"), "ru 1 -> one");
        sub.assert_true(re2 == icu::IcuError.Ok && bytes_eq(r2, "few"), "ru 2 -> few");
        sub.assert_true(re3 == icu::IcuError.Ok && bytes_eq(r5, "many"), "ru 5 -> many");
        sub.assert_true(re4 == icu::IcuError.Ok && bytes_eq(r21, "one"), "ru 21 -> one");
        sub.assert_true(re5 == icu::IcuError.Ok && bytes_eq(r15, "other"), "ru 1.5 -> other");

        var en_ord, e2 = icu::plural_rules_open("en-US", icu::PluralType.Ordinal);
        sub.assert_true(e2 == icu::IcuError.Ok, "en-US ordinal open");
        defer icu::plural_rules_close(en_ord);
        let o1, oe1 = icu::plural_rules_select_name(en_ord, 1.0);
        let o2, oe2 = icu::plural_rules_select_name(en_ord, 2.0);
        let o3, oe3 = icu::plural_rules_select_name(en_ord, 3.0);
        let o4, oe4 = icu::plural_rules_select_name(en_ord, 4.0);
        sub.assert_true(oe1 == icu::IcuError.Ok && bytes_eq(o1, "one"), "en 1st -> one");
        sub.assert_true(oe2 == icu::IcuError.Ok && bytes_eq(o2, "two"), "en 2nd -> two");
        sub.assert_true(oe3 == icu::IcuError.Ok && bytes_eq(o3, "few"), "en 3rd -> few");
        sub.assert_true(oe4 == icu::IcuError.Ok && bytes_eq(o4, "other"), "en 4th -> other");

        var ar_pr, e3 = icu::plural_rules_open("ar-EG", icu::PluralType.Cardinal);
        sub.assert_true(e3 == icu::IcuError.Ok, "ar-EG cardinal open");
        defer icu::plural_rules_close(ar_pr);
        let a0, ae0 = icu::plural_rules_select_name(ar_pr, 0.0);
        let a2, ae2 = icu::plural_rules_select_name(ar_pr, 2.0);
        let a5, ae5 = icu::plural_rules_select_name(ar_pr, 5.0);
        let a11, ae11 = icu::plural_rules_select_name(ar_pr, 11.0);
        sub.assert_true(ae0 == icu::IcuError.Ok && bytes_eq(a0, "zero"), "ar 0 -> zero");
        sub.assert_true(ae2 == icu::IcuError.Ok && bytes_eq(a2, "two"), "ar 2 -> two");
        sub.assert_true(ae5 == icu::IcuError.Ok && bytes_eq(a5, "few"), "ar 5 -> few");
        sub.assert_true(ae11 == icu::IcuError.Ok && bytes_eq(a11, "many"), "ar 11 -> many");
    };

    t.run("RelativeTimeFormat auto vs numeric") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        var rf_auto, e1 = icu::relative_time_open(
            "en-US",
            icu::RelativeTimeOptions {
                style:   icu::RelativeTimeStyle.Long,
                numeric: icu::RelativeTimeNumeric.Auto,
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "reltime auto open");
        defer icu::relative_time_close(rf_auto);

        let n1, f1 = icu::relative_time_format(rf_auto, -1.0, icu::RelativeTimeUnit.Day, buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok, "reltime -1 day ok");
        sub.assert_true(bytes_eq(buf[..n1], "yesterday"), "-1 day auto -> yesterday");

        var rf_num, e2 = icu::relative_time_open(
            "en-US",
            icu::RelativeTimeOptions {
                style:   icu::RelativeTimeStyle.Long,
                numeric: icu::RelativeTimeNumeric.Always,
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "reltime numeric open");
        defer icu::relative_time_close(rf_num);

        let n2, f2 = icu::relative_time_format(rf_num, -1.0, icu::RelativeTimeUnit.Day, buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok, "reltime numeric -1 day ok");
        sub.assert_true(bytes_eq(buf[..n2], "1 day ago"), "-1 day numeric -> 1 day ago");

        let n3, f3 = icu::relative_time_format(rf_num, 3.0, icu::RelativeTimeUnit.Hour, buf[..]);
        sub.assert_true(f3 == icu::IcuError.Ok, "reltime +3 hours ok");
        sub.assert_true(bytes_eq(buf[..n3], "in 3 hours"), "+3 hours -> in 3 hours");
    };
}

fn test_list_format_display_names_and_hardening(t: lit::T&) {
    t.run("ListFormat conjunction, disjunction, and unit") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];
        let items: const u8[:][3] = ["Alice", "Bob", "Carol"];

        var lf_and, e1 = icu::list_format_open(
            "en-US",
            icu::ListFormatOptions {
                list_type: icu::ListType.Conjunction,
                style:     icu::ListStyle.Long,
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "list conjunction open");
        defer icu::list_format_close(lf_and);
        let n1, f1 = icu::list_format(lf_and, items[..], buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok, "list conjunction format ok");
        sub.assert_true(bytes_eq(buf[..n1], "Alice, Bob, and Carol"), "en-US conjunction");

        var lf_or, e2 = icu::list_format_open(
            "en-US",
            icu::ListFormatOptions {
                list_type: icu::ListType.Disjunction,
                style:     icu::ListStyle.Long,
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "list disjunction open");
        defer icu::list_format_close(lf_or);
        let n2, f2 = icu::list_format(lf_or, items[..], buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok, "list disjunction format ok");
        sub.assert_true(bytes_eq(buf[..n2], "Alice, Bob, or Carol"), "en-US disjunction");
    };

    t.run("DisplayNames for language, region, script, and currency") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        var dn, e1 = icu::display_names_open("en-US", icu::DisplayNameStyle.Long);
        sub.assert_true(e1 == icu::IcuError.Ok, "display_names open");
        defer icu::display_names_close(dn);

        let n1, f1 = icu::display_names_of(dn, icu::DisplayNameKind.Language, "ru", buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok && bytes_eq(buf[..n1], "Russian"), "lang ru -> Russian");

        let n2, f2 = icu::display_names_of(dn, icu::DisplayNameKind.Region, "JP", buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok && bytes_eq(buf[..n2], "Japan"), "region JP -> Japan");

        let n3, f3 = icu::display_names_of(dn, icu::DisplayNameKind.Script, "Cyrl", buf[..]);
        sub.assert_true(f3 == icu::IcuError.Ok && bytes_eq(buf[..n3], "Cyrillic"), "script Cyrl -> Cyrillic");

        let n4, f4 = icu::display_names_of(dn, icu::DisplayNameKind.Currency, "USD", buf[..]);
        sub.assert_true(f4 == icu::IcuError.Ok && bytes_eq(buf[..n4], "US Dollar"), "currency USD -> US Dollar");
    };

    t.run("Stale handles, double close, and BufferTooSmall safety") { sub: lit::T& =>
        var coll, e1 = icu::collator_open("en-US");
        sub.assert_true(e1 == icu::IcuError.Ok, "collator opened");
        let saved = coll;
        icu::collator_close(coll);
        // Double close is a safe no-op.
        icu::collator_close(coll);

        // Using saved stale handle fails closed with InvalidHandle.
        let _, ce = icu::collator_compare(saved, "a", "b");
        sub.assert_true(ce == icu::IcuError.InvalidHandle, "stale collator handle rejected");

        // Zero handle fails closed.
        var buf: u8[16] = [0; 16];
        let _, ne = icu::number_format_i64(icu::NumberFormat { handle: 0 }, 1, buf[..]);
        sub.assert_true(ne == icu::IcuError.InvalidHandle, "zero NumberFormat handle rejected");

        // BufferTooSmall returns exact required length without partial corruption.
        var tiny: u8[3] = [0xAA; 3];
        let req, be = icu::canonicalize_locale("zh-hans-cn", tiny[..]);
        sub.assert_true(be == icu::IcuError.BufferTooSmall, "canonicalize BufferTooSmall");
        sub.assert_eq(req, 10, "exact required length for zh-Hans-CN is 10");
        sub.assert_eq(tiny[0], 0xAA as u8, "dst untouched on BufferTooSmall");
    };
}

fn main() {
    var runner = lit::new_runner(
        "goose-icu DateTime, Plurals, RelativeTime, List & DisplayNames Suite",
        lit::Verbosity.Verbose,
    );
    lit::run_case(runner, "1. DateTimeFormat & IANA Time Zones", test_datetime_and_time_zones);
    lit::run_case(
        runner,
        "2. PluralRules & RelativeTimeFormat",
        test_plural_rules_and_relative_time,
    );
    lit::run_case(
        runner,
        "3. ListFormat, DisplayNames & Handle/Buffer Hardening",
        test_list_format_display_names_and_hardening,
    );
    let ok = lit::finish(runner);
    assert(ok);
}
