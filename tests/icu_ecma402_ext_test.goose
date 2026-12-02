// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Verification suite for ECMA-402 extensions in goose-icu:
// - Locale -u- Unicode extension keywords & strict BCP-47 language tags
// - Intl.supportedValuesOf enumerators
// - NumberFormat v3 (unit, roundingMode/Increment, trailingZeroDisplay,
//   currencySign, compactDisplay, numberingSystem), BigInt decimal, parts & range
// - DateTimeFormat, RelativeTimeFormat, and ListFormat formatToParts & range
// - DisplayNames (languageDisplay, fallback:none, Calendar, DateTimeField)
// - PluralRules (plural_categories, select_formatted, select_range)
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

fn lines_contain(lines: const u8[:], target: const u8[:]) -> bool {
    var start: i64 = 0;
    for b, i in lines {
        if b == 10 as u8 {
            if bytes_eq(lines[start..i], target) {
                return true;
            }
            start = i + 1;
        }
    }
    return bytes_eq(lines[start..lines.len], target);
}

fn parts_cover_text(parts: const icu::FormatPart[:], text_len: i64) -> bool {
    var pos: u32 = 0;
    for &p in parts {
        if p.start != pos || p.end < p.start {
            return false;
        }
        pos = p.end;
    }
    return pos as i64 == text_len;
}

fn test_locale_keywords_and_bcp47(t: lit::T&) {
    t.run("Strict BCP-47 language tags and CLDR alias canonicalization") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        let n1, e1 = icu::locale_to_language_tag("art-lojban", buf[..]);
        sub.assert_true(e1 == icu::IcuError.Ok && bytes_eq(buf[..n1], "jbo"), "art-lojban -> jbo");

        let n2, e2 = icu::locale_to_language_tag("de-DD", buf[..]);
        sub.assert_true(e2 == icu::IcuError.Ok && bytes_eq(buf[..n2], "de-DE"), "de-DD -> de-DE");

        let n3, e3 = icu::locale_to_language_tag("ru-SU", buf[..]);
        sub.assert_true(e3 == icu::IcuError.Ok && bytes_eq(buf[..n3], "ru-RU"), "ru-SU -> ru-RU");

        let n4, e4 = icu::locale_to_language_tag("iw-IL", buf[..]);
        sub.assert_true(e4 == icu::IcuError.Ok && bytes_eq(buf[..n4], "he-IL"), "iw-IL -> he-IL");

        // Strict BCP-47 rejects underscores and duplicate variants.
        let _, bad_us = icu::locale_to_language_tag("en_US", buf[..]);
        sub.assert_true(bad_us == icu::IcuError.InvalidArg, "underscore rejected by strict tag");
        let _, bad_dup = icu::locale_to_language_tag("de-gregory-gregory", buf[..]);
        sub.assert_true(bad_dup == icu::IcuError.InvalidArg, "duplicate variant rejected");
        let _, bad_dup_ci = icu::locale_to_language_tag("de-tester-Tester", buf[..]);
        sub.assert_true(bad_dup_ci == icu::IcuError.InvalidArg, "case-insensitive dup variant rejected");
    };

    t.run("Locale -u- Unicode extension get/set/delete keywords") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];
        let tag = "en-US-u-ca-gregory-kn-true-hc-h23-nu-arab";

        let n_ca, e_ca = icu::locale_get_keyword(tag, "ca", buf[..]);
        sub.assert_true(e_ca == icu::IcuError.Ok && bytes_eq(buf[..n_ca], "gregory"), "ca=gregory");

        let n_kn, e_kn = icu::locale_get_keyword(tag, "kn", buf[..]);
        sub.assert_true(e_kn == icu::IcuError.Ok && bytes_eq(buf[..n_kn], "true"), "kn=true");

        let n_hc, e_hc = icu::locale_get_keyword(tag, "hc", buf[..]);
        sub.assert_true(e_hc == icu::IcuError.Ok && bytes_eq(buf[..n_hc], "h23"), "hc=h23");

        let n_nu, e_nu = icu::locale_get_keyword(tag, "nu", buf[..]);
        sub.assert_true(e_nu == icu::IcuError.Ok && bytes_eq(buf[..n_nu], "arab"), "nu=arab");

        // Absent keyword returns (0, Ok).
        let n_co, e_co = icu::locale_get_keyword(tag, "co", buf[..]);
        sub.assert_true(e_co == icu::IcuError.Ok && n_co == 0, "missing co returns 0");

        // Set a new keyword and remove an existing one.
        let n_set, e_set = icu::locale_set_keyword("en-US", "ca", "hebrew", buf[..]);
        sub.assert_true(
            e_set == icu::IcuError.Ok && bytes_eq(buf[..n_set], "en-US-u-ca-hebrew"),
            "set ca=hebrew",
        );

        var buf2: u8[128] = [0; 128];
        let n_del, e_del = icu::locale_set_keyword(buf[..n_set], "ca", "", buf2[..]);
        sub.assert_true(
            e_del == icu::IcuError.Ok && bytes_eq(buf2[..n_del], "en-US"),
            "empty val removes keyword",
        );
    };
}

fn test_supported_values_of(t: lit::T&) {
    t.run("supportedValuesOf calendars, collations, currencies, numberingSystems, timeZones") { sub: lit::T& =>
        var small: u8[4]     = [0; 4];
        var buf:   u8[16384] = [0; 16384];

        let req_cal, err_cal_sm = icu::supported_calendars(small[..]);
        sub.assert_true(err_cal_sm == icu::IcuError.BufferTooSmall && req_cal > 20, "cal BufferTooSmall");
        let n_cal, e_cal = icu::supported_calendars(buf[..]);
        sub.assert_true(e_cal == icu::IcuError.Ok && n_cal == req_cal, "supported_calendars ok");
        sub.assert_true(lines_contain(buf[..n_cal], "gregory"), "calendars has gregory");
        sub.assert_true(lines_contain(buf[..n_cal], "iso8601"), "calendars has iso8601");

        let n_col, e_col = icu::supported_collations(buf[..]);
        sub.assert_true(e_col == icu::IcuError.Ok && n_col > 20, "supported_collations ok");
        sub.assert_true(lines_contain(buf[..n_col], "phonebk"), "collations has phonebk");
        sub.assert_true(!lines_contain(buf[..n_col], "standard"), "collations excludes standard");
        sub.assert_true(!lines_contain(buf[..n_col], "search"), "collations excludes search");
        sub.assert_true(!lines_contain(buf[..n_col], "searchjl"), "collations excludes searchjl");

        let n_cur, e_cur = icu::supported_currencies(buf[..]);
        sub.assert_true(e_cur == icu::IcuError.Ok && n_cur > 400, "supported_currencies ok");
        sub.assert_true(lines_contain(buf[..n_cur], "USD"), "currencies has USD");
        sub.assert_true(lines_contain(buf[..n_cur], "EUR"), "currencies has EUR");
        sub.assert_true(lines_contain(buf[..n_cur], "JPY"), "currencies has JPY");
        sub.assert_true(lines_contain(buf[..n_cur], "ADP"), "currencies has ADP (matches DisplayNames)");

        let n_nu, e_nu = icu::supported_numbering_systems(buf[..]);
        sub.assert_true(e_nu == icu::IcuError.Ok && n_nu > 100, "supported_numbering_systems ok");
        sub.assert_true(lines_contain(buf[..n_nu], "latn"), "numsys has latn");
        sub.assert_true(lines_contain(buf[..n_nu], "arab"), "numsys has arab");
        sub.assert_true(!lines_contain(buf[..n_nu], "roman"), "numsys excludes algorithmic roman");

        let n_tz, e_tz = icu::supported_time_zones(buf[..]);
        sub.assert_true(e_tz == icu::IcuError.Ok && n_tz > 2000, "supported_time_zones ok");
        sub.assert_true(lines_contain(buf[..n_tz], "UTC"), "time_zones has UTC");
        sub.assert_true(lines_contain(buf[..n_tz], "America/New_York"), "time_zones has America/New_York");
        sub.assert_true(lines_contain(buf[..n_tz], "Etc/GMT+1"), "time_zones has Etc/GMT+1");
        sub.assert_true(!lines_contain(buf[..n_tz], "Etc/Unknown"), "time_zones excludes Etc/Unknown");
        sub.assert_true(!lines_contain(buf[..n_tz], "Etc/UTC"), "time_zones excludes Etc/UTC");
        sub.assert_true(!lines_contain(buf[..n_tz], "Etc/GMT"), "time_zones excludes Etc/GMT");
    };
}

fn test_number_format_v3_and_parts(t: lit::T&) {
    t.run("NumberFormat v3 unit, rounding, trailingZeroDisplay, currencySign, compact, numsys") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        var nf_km, e1 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                style:        icu::NumberStyle.Unit,
                unit:         "kilometer-per-hour",
                unit_display: icu::UnitDisplay.Short,
                ..
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "unit km/h open");
        defer icu::number_format_close(nf_km);
        let n1, f1 = icu::number_format_f64(nf_km, 88.5, buf[..]);
        sub.assert_true(f1 == icu::IcuError.Ok && bytes_eq(buf[..n1], "88.5 km/h"), "88.5 km/h");

        var nf_inc, e2 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                max_fraction_digits:   2,
                rounding_increment:    5,
                rounding_mode:         icu::RoundingMode.Ceil,
                trailing_zero_display: icu::TrailingZeroDisplay.StripIfInteger,
                ..
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "rounding increment open");
        defer icu::number_format_close(nf_inc);
        let n2, f2 = icu::number_format_f64(nf_inc, 1.01, buf[..]);
        sub.assert_true(f2 == icu::IcuError.Ok && bytes_eq(buf[..n2], "1.05"), "ceil 1.01 -> 1.05");
        let n2b, f2b = icu::number_format_f64(nf_inc, 2.0, buf[..]);
        sub.assert_true(f2b == icu::IcuError.Ok && bytes_eq(buf[..n2b], "2"), "stripIfInteger 2.0 -> 2");

        var nf_acct, e3 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                style:         icu::NumberStyle.Currency,
                currency:      "USD",
                currency_sign: icu::CurrencySign.Accounting,
                ..
            },
        );
        sub.assert_true(e3 == icu::IcuError.Ok, "accounting open");
        defer icu::number_format_close(nf_acct);
        let n3, f3 = icu::number_format_f64(nf_acct, -42.5, buf[..]);
        sub.assert_true(f3 == icu::IcuError.Ok && bytes_eq(buf[..n3], "($42.50)"), "accounting ($42.50)");

        var nf_cl, e4 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                notation:        icu::NumberNotation.CompactShort,
                compact_display: icu::CompactDisplay.Long,
                ..
            },
        );
        sub.assert_true(e4 == icu::IcuError.Ok, "compact long open");
        defer icu::number_format_close(nf_cl);
        let n4, f4 = icu::number_format_i64(nf_cl, 2000000, buf[..]);
        sub.assert_true(f4 == icu::IcuError.Ok && bytes_eq(buf[..n4], "2 million"), "2 million");

        var nf_arab, e5 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions { numbering_system: "arab", .. },
        );
        sub.assert_true(e5 == icu::IcuError.Ok, "arab numsys open");
        defer icu::number_format_close(nf_arab);
        let n5, f5 = icu::number_format_i64(nf_arab, 123, buf[..]);
        sub.assert_true(f5 == icu::IcuError.Ok && bytes_eq(buf[..n5], "١٢٣"), "arab digits 123");

        // HalfExpand default (not HalfEven) + maxSignificantDigits=2: 1.25 -> 1.3.
        var nf_he, e6 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                max_significant_digits: 2,
                rounding_mode:          icu::RoundingMode.HalfExpand,
                ..
            },
        );
        sub.assert_true(e6 == icu::IcuError.Ok, "halfExpand maxSig=2 open");
        defer icu::number_format_close(nf_he);
        let n6, f6 = icu::number_format_f64(nf_he, 1.25, buf[..]);
        sub.assert_true(f6 == icu::IcuError.Ok && bytes_eq(buf[..n6], "1.3"), "HalfExpand 1.25 -> 1.3");

        // SignDisplay.Negative suppresses '-' on negative values rounding to 0.
        var nf_neg, e7 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                max_fraction_digits: 2,
                sign_display:        icu::SignDisplay.Negative,
                ..
            },
        );
        sub.assert_true(e7 == icu::IcuError.Ok, "signDisplay Negative open");
        defer icu::number_format_close(nf_neg);
        let n7a, f7a = icu::number_format_f64(nf_neg, -0.0001, buf[..]);
        sub.assert_true(f7a == icu::IcuError.Ok && bytes_eq(buf[..n7a], "0"), "Negative -0.0001 -> 0");
        let n7b, f7b = icu::number_format_f64(nf_neg, -5.0, buf[..]);
        sub.assert_true(f7b == icu::IcuError.Ok && bytes_eq(buf[..n7b], "-5"), "Negative -5 -> -5");
    };

    t.run("NumberFormat BigInt decimal, formatToParts, and formatRangeToParts") { sub: lit::T& =>
        var buf:   u8[128]             = [0; 128];
        var parts: icu::FormatPart[32] = [icu::FormatPart { .. }; 32];

        // Exact 24-digit BigInt formatting without f64 precision loss.
        var nf_big, e1 = icu::number_format_open("en-US");
        sub.assert_true(e1 == icu::IcuError.Ok, "bigint open");
        defer icu::number_format_close(nf_big);
        let nb, eb = icu::number_format_decimal(nf_big, "123456789012345678901234", buf[..]);
        sub.assert_true(
            eb == icu::IcuError.Ok && bytes_eq(buf[..nb], "123,456,789,012,345,678,901,234"),
            "exact 24-digit BigInt decimal",
        );

        // formatToParts splits 1,234.50 into integer, group, integer, decimal, fraction.
        var nf_usd, e2 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                style:    icu::NumberStyle.Currency,
                currency: "USD",
                ..
            },
        );
        sub.assert_true(e2 == icu::IcuError.Ok, "USD open");
        defer icu::number_format_close(nf_usd);

        let tl, pl, pe = icu::number_format_to_parts(nf_usd, 1234.5, buf[..], parts[..]);
        sub.assert_true(pe == icu::IcuError.Ok, "number_format_to_parts ok");
        sub.assert_true(bytes_eq(buf[..tl], "$1,234.50"), "formatted text $1,234.50");
        sub.assert_true(parts_cover_text(parts[..pl], tl), "parts cover text contiguously");
        sub.assert_eq(pl, 6, "6 parts: currency, int, group, int, decimal, fraction");
        sub.assert_eq(parts[0].kind, icu::PART_CURRENCY, "part 0 currency");
        sub.assert_eq(parts[1].kind, icu::PART_INTEGER, "part 1 integer");
        sub.assert_eq(parts[2].kind, icu::PART_GROUP, "part 2 group");
        sub.assert_eq(parts[3].kind, icu::PART_INTEGER, "part 3 integer");
        sub.assert_eq(parts[4].kind, icu::PART_DECIMAL, "part 4 decimal");
        sub.assert_eq(parts[5].kind, icu::PART_FRACTION, "part 5 fraction");
        sub.assert_true(bytes_eq(buf[parts[3].start..parts[3].end], "234"), "part 3 slice is 234");

        // Decimal to parts + range + range_to_parts.
        let r_len, r_err = icu::number_format_range(nf_usd, 3.0, 5.0, buf[..]);
        sub.assert_true(r_err == icu::IcuError.Ok && bytes_contains(buf[..r_len], "$3.00"), "range start");
        sub.assert_true(bytes_contains(buf[..r_len], "$5.00"), "range end");

        let rtl, rpl, rpe = icu::number_format_range_to_parts(nf_usd, 3.0, 5.0, buf[..], parts[..]);
        sub.assert_true(rpe == icu::IcuError.Ok && parts_cover_text(parts[..rpl], rtl), "range parts contiguous");
        var has_start = false;
        var has_end = false;
        var has_shared = false;
        for &p in parts[..rpl] {
            if p.source == icu::PART_SOURCE_START {
                has_start = true;
            } else if p.source == icu::PART_SOURCE_END {
                has_end = true;
            } else {
                has_shared = true;
            }
        }
        sub.assert_true(has_start && has_end && has_shared, "range has start/shared/end sources");

        // Equal range emits approximatelySign (~3).
        let atl, apl, ape = icu::number_format_range_to_parts(nf_big, 3.0, 3.0, buf[..], parts[..]);
        sub.assert_true(ape == icu::IcuError.Ok && parts_cover_text(parts[..apl], atl), "approx range ok");
        sub.assert_eq(parts[0].kind, icu::PART_APPROXIMATELY_SIGN, "approx range starts with ~");

        // Decimal range for BigInt + decimal_to_parts + decimal_range_to_parts.
        let dtl, dpl, dpe = icu::number_format_decimal_to_parts(
            nf_big, "987654321098765432109876", buf[..], parts[..],
        );
        sub.assert_true(dpe == icu::IcuError.Ok && parts_cover_text(parts[..dpl], dtl), "dec parts ok");
        sub.assert_true(
            bytes_eq(icu::format_part_name(parts[0].kind), "integer"),
            "format_part_name integer",
        );
        sub.assert_true(
            bytes_eq(icu::format_part_source_name(parts[0].source), "shared"),
            "format_part_source_name shared",
        );

        let drl, dre = icu::number_format_decimal_range(nf_big, "1000", "2000", buf[..]);
        sub.assert_true(dre == icu::IcuError.Ok && bytes_contains(buf[..drl], "1,000"), "decimal range");

        let drtl, drpl, drpe = icu::number_format_decimal_range_to_parts(
            nf_big, "1000", "2000", buf[..], parts[..],
        );
        sub.assert_true(
            drpe == icu::IcuError.Ok && parts_cover_text(parts[..drpl], drtl),
            "decimal range to parts ok",
        );
        sub.assert_true(
            bytes_eq(icu::format_part_source_name(icu::PART_SOURCE_START), "startRange"),
            "source startRange",
        );
        sub.assert_true(
            bytes_eq(icu::format_part_source_name(icu::PART_SOURCE_END), "endRange"),
            "source endRange",
        );

        // BufferTooSmall on tiny parts slice returns exact required counts.
        var tiny_parts: icu::FormatPart[2] = [icu::FormatPart { .. }; 2];
        let req_t, req_p, tiny_e = icu::number_format_to_parts(nf_usd, 1234.5, buf[..], tiny_parts[..]);
        sub.assert_true(tiny_e == icu::IcuError.BufferTooSmall, "tiny parts rejected");
        sub.assert_eq(req_t, tl, "required text len exact");
        sub.assert_eq(req_p, pl, "required parts len exact");
    };
}

fn test_datetime_reltime_list_parts(t: lit::T&) {
    t.run("DateTimeFormat formatToParts & formatRange / formatRangeToParts") { sub: lit::T& =>
        var buf:   u8[128]             = [0; 128];
        var parts: icu::FormatPart[32] = [icu::FormatPart { .. }; 32];
        let jan1: f64 = 1704067200000.0;
        let jan5: f64 = 1704412800000.0;

        var dtf, e1 = icu::datetime_open(
            "en-US",
            icu::DateTimeFormatOptions {
                time_zone: "UTC",
                skeleton:  "yMMMd",
                ..
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "datetime open");
        defer icu::datetime_close(dtf);

        let tl, pl, pe = icu::datetime_format_to_parts(dtf, jan1, buf[..], parts[..]);
        sub.assert_true(pe == icu::IcuError.Ok && bytes_eq(buf[..tl], "Jan 1, 2024"), "Jan 1, 2024");
        sub.assert_true(parts_cover_text(parts[..pl], tl), "datetime parts contiguous");
        sub.assert_eq(pl, 5, "month, lit, day, lit, year");
        sub.assert_eq(parts[0].kind, icu::PART_MONTH, "month");
        sub.assert_eq(parts[2].kind, icu::PART_DAY, "day");
        sub.assert_eq(parts[4].kind, icu::PART_YEAR, "year");

        let rl, re = icu::datetime_format_range(dtf, jan1, jan5, buf[..]);
        sub.assert_true(re == icu::IcuError.Ok && bytes_contains(buf[..rl], "Jan"), "range has Jan");
        sub.assert_true(bytes_contains(buf[..rl], "2024"), "range has 2024");

        let rtl, rpl, rpe = icu::datetime_format_range_to_parts(dtf, jan1, jan5, buf[..], parts[..]);
        sub.assert_true(rpe == icu::IcuError.Ok && parts_cover_text(parts[..rpl], rtl), "dt range parts");
        var saw_start = false;
        var saw_end = false;
        for &p in parts[..rpl] {
            if p.source == icu::PART_SOURCE_START {
                saw_start = true;
            } else if p.source == icu::PART_SOURCE_END {
                saw_end = true;
            }
        }
        sub.assert_true(saw_start && saw_end, "datetime range has startRange and endRange");

        // Chinese calendar emits PART_YEAR_NAME (not PART_TIME_ZONE_NAME) for cyclic year name.
        var dtf_zh, e_zh = icu::datetime_open(
            "zh-u-ca-chinese",
            icu::DateTimeFormatOptions {
                time_zone:  "UTC",
                date_style: icu::DateTimeStyle.Full,
                ..
            },
        );
        sub.assert_true(e_zh == icu::IcuError.Ok, "zh chinese datetime open");
        defer icu::datetime_close(dtf_zh);
        let ztl, zpl, zpe = icu::datetime_format_to_parts(dtf_zh, jan1, buf[..], parts[..]);
        sub.assert_true(zpe == icu::IcuError.Ok && parts_cover_text(parts[..zpl], ztl), "zh parts ok");
        var saw_year_name = false;
        var saw_related_year = false;
        for &p in parts[..zpl] {
            if p.kind == icu::PART_YEAR_NAME {
                saw_year_name = true;
            } else if p.kind == icu::PART_RELATED_YEAR {
                saw_related_year = true;
            }
        }
        sub.assert_true(saw_year_name && saw_related_year, "zh chinese has relatedYear + yearName");

        // Collator canonical equivalence (UCOL_NORMALIZATION_MODE = ON):
        // "\u00e4\u0323" (C3 A4 CC A3) == "a\u0323\u0308" (61 CC A3 CC 88).
        var col_eq, e_col = icu::collator_open("en-US");
        sub.assert_true(e_col == icu::IcuError.Ok, "collator canon open");
        defer icu::collator_close(col_eq);
        let eq_a: u8[4] = [0xC3, 0xA4, 0xCC, 0xA3];
        let eq_b: u8[5] = [0x61, 0xCC, 0xA3, 0xCC, 0x88];
        let cmp_eq, ec_eq = icu::collator_compare(col_eq, eq_a[..], eq_b[..]);
        sub.assert_true(ec_eq == icu::IcuError.Ok && cmp_eq == 0, "canonical equivalent strings == 0");
    };

    t.run("RelativeTimeFormat and ListFormat formatToParts") { sub: lit::T& =>
        var buf:   u8[128]             = [0; 128];
        var parts: icu::FormatPart[32] = [icu::FormatPart { .. }; 32];

        var rf, e1 = icu::relative_time_open(
            "en-US",
            icu::RelativeTimeOptions {
                style:   icu::RelativeTimeStyle.Long,
                numeric: icu::RelativeTimeNumeric.Always,
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "reltime open");
        defer icu::relative_time_close(rf);

        let tl, pl, pe = icu::reltime_format_to_parts(
            rf, -3.0, icu::RelativeTimeUnit.Day, buf[..], parts[..],
        );
        sub.assert_true(pe == icu::IcuError.Ok && bytes_eq(buf[..tl], "3 days ago"), "3 days ago");
        sub.assert_true(parts_cover_text(parts[..pl], tl), "reltime parts contiguous");
        sub.assert_eq(parts[0].kind, icu::PART_INTEGER, "part 0 is integer");
        sub.assert_eq(parts[0].source, icu::PART_SOURCE_START, "numeric part marked with source=1");
        sub.assert_true(bytes_eq(buf[parts[0].start..parts[0].end], "3"), "part 0 text is 3");
        sub.assert_eq(parts[1].kind, icu::PART_LITERAL, "part 1 is literal");

        var lf, e2 = icu::list_format_open("ru-RU");
        sub.assert_true(e2 == icu::IcuError.Ok, "ru-RU list open");
        defer icu::list_format_close(lf);

        let items: const u8[:][3] = ["яблоко", "груша", "слива"];
        let ltl, lpl, lpe = icu::list_format_to_parts(lf, items[..], buf[..], parts[..]);
        sub.assert_true(lpe == icu::IcuError.Ok && parts_cover_text(parts[..lpl], ltl), "list parts ok");
        sub.assert_eq(lpl, 5, "3 elements + 2 literals");
        sub.assert_eq(parts[0].kind, icu::PART_ELEMENT, "elem 0");
        sub.assert_true(bytes_eq(buf[parts[0].start..parts[0].end], "яблоко"), "elem 0 UTF-8 exact");
        sub.assert_eq(parts[2].kind, icu::PART_ELEMENT, "elem 1");
        sub.assert_true(bytes_eq(buf[parts[2].start..parts[2].end], "груша"), "elem 1 UTF-8 exact");
        sub.assert_eq(parts[4].kind, icu::PART_ELEMENT, "elem 2");
        sub.assert_true(bytes_eq(buf[parts[4].start..parts[4].end], "слива"), "elem 2 UTF-8 exact");
    };
}

fn test_display_names_and_plural_extras(t: lit::T&) {
    t.run("DisplayNames languageDisplay, fallback:none, Calendar & DateTimeField") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        var dn, e1 = icu::display_names_open_with_options(
            "en-US",
            icu::DisplayNamesOptions {
                style:            icu::DisplayNameStyle.Long,
                language_display: icu::LanguageDisplay.Standard,
                fallback:         icu::DisplayNameFallback.None,
            },
        );
        sub.assert_true(e1 == icu::IcuError.Ok, "display_names_open_with_options ok");
        defer icu::display_names_close(dn);

        let n_gb, e_gb = icu::display_names_of(dn, icu::DisplayNameKind.Language, "en-GB", buf[..]);
        let gb_ok = e_gb == icu::IcuError.Ok && (
            bytes_eq(buf[..n_gb], "English (United Kingdom)") ||
            bytes_eq(buf[..n_gb], "English (UK)")
        );
        if !gb_ok {
            print("unexpected en-GB display name: ", buf[..n_gb]);
        }
        sub.assert_true(gb_ok, "standard languageDisplay en-GB");

        let n_ca, e_ca = icu::display_names_of(dn, icu::DisplayNameKind.Language, "fr-CA", buf[..]);
        let ca_ok = e_ca == icu::IcuError.Ok && bytes_eq(buf[..n_ca], "French (Canada)");
        if !ca_ok {
            print("unexpected fr-CA display name: ", buf[..n_ca]);
        }
        sub.assert_true(ca_ok, "standard languageDisplay fr-CA -> French (Canada)");

        let n_qq, e_qq = icu::display_names_of(dn, icu::DisplayNameKind.Region, "QQ", buf[..]);
        sub.assert_true(e_qq == icu::IcuError.Ok && n_qq == 0, "fallback:none unknown region -> 0");

        let n_zzz, e_zzz = icu::display_names_of(dn, icu::DisplayNameKind.Currency, "ZZZ", buf[..]);
        sub.assert_true(e_zzz == icu::IcuError.Ok && n_zzz == 0, "fallback:none unknown currency -> 0");

        let n_cal, e_cal = icu::display_names_of(dn, icu::DisplayNameKind.Calendar, "gregory", buf[..]);
        sub.assert_true(
            e_cal == icu::IcuError.Ok && bytes_eq(buf[..n_cal], "Gregorian Calendar"),
            "calendar gregory -> Gregorian Calendar",
        );

        let n_dtf, e_dtf = icu::display_names_of(dn, icu::DisplayNameKind.DateTimeField, "year", buf[..]);
        sub.assert_true(
            e_dtf == icu::IcuError.Ok && bytes_eq(buf[..n_dtf], "year"),
            "dateTimeField year -> year",
        );
        let n_tz, e_tz = icu::display_names_of(
            dn, icu::DisplayNameKind.DateTimeField, "timeZoneName", buf[..],
        );
        sub.assert_true(
            e_tz == icu::IcuError.Ok && bytes_eq(buf[..n_tz], "time zone"),
            "dateTimeField timeZoneName -> time zone",
        );
    };

    t.run("PluralRules plural_categories, plural_select_formatted & plural_select_range") { sub: lit::T& =>
        var buf: u8[64] = [0; 64];

        var pr_ru, e1 = icu::plural_rules_open("ru-RU", icu::PluralType.Cardinal);
        sub.assert_true(e1 == icu::IcuError.Ok, "ru-RU plural open");
        defer icu::plural_rules_close(pr_ru);

        let nc, ec = icu::plural_categories(pr_ru, buf[..]);
        sub.assert_true(ec == icu::IcuError.Ok && bytes_eq(buf[..nc], "one\nfew\nmany\nother"), "ru categories");

        var pr_en, e2 = icu::plural_rules_open("en-US", icu::PluralType.Cardinal);
        sub.assert_true(e2 == icu::IcuError.Ok, "en-US plural open");
        defer icu::plural_rules_close(pr_en);

        var nf_frac, e3 = icu::number_format_open(
            "en-US",
            icu::NumberFormatOptions {
                min_fraction_digits: 2,
                max_fraction_digits: 2,
                ..
            },
        );
        sub.assert_true(e3 == icu::IcuError.Ok, "frac nf open");
        defer icu::number_format_close(nf_frac);

        // 1.0 formatted as "1.00" has plural category "other" in en-US!
        let cat_f, ef = icu::plural_select_formatted(pr_en, nf_frac, 1.0);
        sub.assert_true(ef == icu::IcuError.Ok && cat_f == icu::PluralCategory.Other, "1.00 -> other");

        let cat_d, ed = icu::plural_select_formatted_decimal(pr_en, nf_frac, "1.00");
        sub.assert_true(ed == icu::IcuError.Ok && cat_d == icu::PluralCategory.Other, "dec 1.00 -> other");

        // plural_select_range: en-US 0..1 -> other, ru-RU 1..2 -> few.
        let cat_r1, er1 = icu::plural_select_range(pr_en, icu::NumberFormat { handle: 0 }, 0.0, 1.0);
        sub.assert_true(er1 == icu::IcuError.Ok && cat_r1 == icu::PluralCategory.Other, "en 0..1 -> other");

        let cat_r2, er2 = icu::plural_select_range(pr_ru, icu::NumberFormat { handle: 0 }, 1.0, 2.0);
        sub.assert_true(er2 == icu::IcuError.Ok && cat_r2 == icu::PluralCategory.Few, "ru 1..2 -> few");
    };
}

fn main() {
    var runner = lit::new_runner(
        "goose-icu ECMA-402 Extensions Suite",
        lit::Verbosity.Verbose,
    );
    lit::run_case(runner, "1. Locale Keywords & Strict BCP-47", test_locale_keywords_and_bcp47);
    lit::run_case(runner, "2. Intl.supportedValuesOf Enumerators", test_supported_values_of);
    lit::run_case(runner, "3. NumberFormat v3, BigInt, Parts & Range", test_number_format_v3_and_parts);
    lit::run_case(runner, "4. DateTime, RelativeTime & ListFormat Parts/Range", test_datetime_reltime_list_parts);
    lit::run_case(runner, "5. DisplayNames & PluralRules Extras", test_display_names_and_plural_extras);
    let ok = lit::finish(runner);
    assert(ok);
}
