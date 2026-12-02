// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Verification suite for goose-icu runtime metadata, BCP-47 locale operations,
// UAX #29 Segmenter (grapheme/word/sentence + emoji), Unicode normalization
// (NFC/NFD/NFKC/NFKD), and locale-aware case folding.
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

fn test_runtime_and_locale_metadata(t: lit::T&) {
    t.run("Availability, backend name, version, default locale & time zone") { sub: lit::T& =>
        sub.assert_true(icu::is_available(), "System ICU available");
        sub.assert_true(bytes_eq(icu::backend_name(), "system-icu"), "backend_name is system-icu");
        sub.assert_true(bytes_eq(icu::error_name(icu::IcuError.Ok), "Ok"), "error_name Ok");

        var buf: u8[128] = [0; 128];
        let vn, verr = icu::version(buf[..]);
        sub.assert_true(verr == icu::IcuError.Ok, "version ok");
        sub.assert_true(vn >= 3, "version non-empty");

        let ln, lerr = icu::default_locale(buf[..]);
        sub.assert_true(lerr == icu::IcuError.Ok, "default_locale ok");
        sub.assert_true(ln >= 2, "default_locale non-empty");

        let tn, terr = icu::default_time_zone(buf[..]);
        sub.assert_true(terr == icu::IcuError.Ok, "default_time_zone ok");
        sub.assert_true(tn >= 3, "default_time_zone non-empty");

        var tiny: u8[1] = [0; 1];
        let req, serr = icu::version(tiny[..]);
        sub.assert_true(serr == icu::IcuError.BufferTooSmall, "tiny buffer rejected");
        sub.assert_eq(req, vn, "required length matches exact version length");
    };

    t.run("Canonicalize, likely/minimize subtags, and locale_parts") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        let n1, e1 = icu::canonicalize_locale("en_us", buf[..]);
        sub.assert_true(e1 == icu::IcuError.Ok, "canonicalize en_us ok");
        sub.assert_true(bytes_eq(buf[..n1], "en-US"), "en_us -> en-US");

        let n2, e2 = icu::canonicalize_locale("iw-IL", buf[..]);
        sub.assert_true(e2 == icu::IcuError.Ok, "canonicalize iw-IL ok");
        sub.assert_true(bytes_eq(buf[..n2], "he-IL"), "iw-IL -> he-IL");

        let n3, e3 = icu::likely_subtags("zh", buf[..]);
        sub.assert_true(e3 == icu::IcuError.Ok, "likely_subtags zh ok");
        sub.assert_true(bytes_eq(buf[..n3], "zh-Hans-CN"), "zh -> zh-Hans-CN");

        let n4, e4 = icu::likely_subtags("ru", buf[..]);
        sub.assert_true(e4 == icu::IcuError.Ok, "likely_subtags ru ok");
        sub.assert_true(bytes_eq(buf[..n4], "ru-Cyrl-RU"), "ru -> ru-Cyrl-RU");

        let n5, e5 = icu::minimize_subtags("zh-Hans-CN", buf[..]);
        sub.assert_true(e5 == icu::IcuError.Ok, "minimize_subtags ok");
        sub.assert_true(bytes_eq(buf[..n5], "zh"), "zh-Hans-CN -> zh");

        let parts, pe = icu::locale_parts("sr-Latn-RS");
        sub.assert_true(pe == icu::IcuError.Ok, "locale_parts sr-Latn-RS ok");
        sub.assert_true(bytes_eq(parts.language_buf[..parts.language_len], "sr"), "lang sr");
        sub.assert_true(bytes_eq(parts.script_buf[..parts.script_len], "Latn"), "script Latn");
        sub.assert_true(bytes_eq(parts.region_buf[..parts.region_len], "RS"), "region RS");

        // Invalid locale tags fail closed.
        let _, bad1 = icu::canonicalize_locale("", buf[..]);
        sub.assert_true(bad1 == icu::IcuError.InvalidArg, "empty tag rejected");
        let _, bad2 = icu::canonicalize_locale("!!!", buf[..]);
        sub.assert_true(bad2 == icu::IcuError.InvalidArg, "punctuation tag rejected");
        let _, bad3 = icu::canonicalize_locale("en--US", buf[..]);
        sub.assert_true(bad3 == icu::IcuError.InvalidArg, "double-hyphen tag rejected");
    };
}

fn test_normalization_and_case_folding(t: lit::T&) {
    t.run("NFC, NFD, NFKC, and NFKD normalization") { sub: lit::T& =>
        // Composed "é" (U+00E9) vs decomposed "e\u0301" (U+0065 U+0301).
        let composed:   u8[2] = [0xC3, 0xA9];
        let decomposed: u8[3] = [0x65, 0xCC, 0x81];
        var buf: u8[64] = [0; 64];

        let n1, e1 = icu::normalize(icu::NormalizationForm.Nfc, decomposed[..], buf[..]);
        sub.assert_true(e1 == icu::IcuError.Ok, "NFD -> NFC ok");
        sub.assert_true(bytes_eq(buf[..n1], composed[..]), "NFC produces U+00E9");

        let n2, e2 = icu::normalize(icu::NormalizationForm.Nfd, composed[..], buf[..]);
        sub.assert_true(e2 == icu::IcuError.Ok, "NFC -> NFD ok");
        sub.assert_true(bytes_eq(buf[..n2], decomposed[..]), "NFD produces e + U+0301");

        let is_nfc_yes, ie1 = icu::is_normalized(icu::NormalizationForm.Nfc, composed[..]);
        let is_nfc_no, ie2 = icu::is_normalized(icu::NormalizationForm.Nfc, decomposed[..]);
        sub.assert_true(ie1 == icu::IcuError.Ok && is_nfc_yes, "composed is NFC");
        sub.assert_true(ie2 == icu::IcuError.Ok && !is_nfc_no, "decomposed is not NFC");

        // Compatibility ligature "ﬁ" (U+FB01) -> "fi" under NFKC/NFKD.
        let fi_lig: u8[3] = [0xEF, 0xAC, 0x81];
        let n3, e3 = icu::normalize(icu::NormalizationForm.Nfkc, fi_lig[..], buf[..]);
        sub.assert_true(e3 == icu::IcuError.Ok, "NFKC ok");
        sub.assert_true(bytes_eq(buf[..n3], "fi"), "NFKC expands fi ligature");

        let n4, e4 = icu::normalize(icu::NormalizationForm.Nfkd, fi_lig[..], buf[..]);
        sub.assert_true(e4 == icu::IcuError.Ok, "NFKD ok");
        sub.assert_true(bytes_eq(buf[..n4], "fi"), "NFKD expands fi ligature");
    };

    t.run("Locale-aware to_upper and to_lower (tr-TR, de-DE, ru-RU)") { sub: lit::T& =>
        var buf: u8[128] = [0; 128];

        // Turkish dotted/dotless I tailoring.
        let n1, e1 = icu::to_upper("tr-TR", "istanbul", buf[..]);
        sub.assert_true(e1 == icu::IcuError.Ok, "tr-TR to_upper ok");
        sub.assert_true(bytes_eq(buf[..n1], "İSTANBUL"), "tr-TR i -> İ");

        let n2, e2 = icu::to_lower("tr-TR", "I", buf[..]);
        sub.assert_true(e2 == icu::IcuError.Ok, "tr-TR to_lower ok");
        sub.assert_true(bytes_eq(buf[..n2], "ı"), "tr-TR I -> ı");

        // German sharp s -> SS.
        let n3, e3 = icu::to_upper("de-DE", "straße", buf[..]);
        sub.assert_true(e3 == icu::IcuError.Ok, "de-DE to_upper ok");
        sub.assert_true(bytes_eq(buf[..n3], "STRASSE"), "de-DE ß -> SS");

        // Russian Cyrillic case folding.
        let n4, e4 = icu::to_upper("ru-RU", "привет", buf[..]);
        sub.assert_true(e4 == icu::IcuError.Ok, "ru-RU to_upper ok");
        sub.assert_true(bytes_eq(buf[..n4], "ПРИВЕТ"), "ru-RU upper");

        let n5, e5 = icu::to_lower("ru-RU", "ПРИВЕТ", buf[..]);
        sub.assert_true(e5 == icu::IcuError.Ok, "ru-RU to_lower ok");
        sub.assert_true(bytes_eq(buf[..n5], "привет"), "ru-RU lower");
    };
}

fn test_segmenter(t: lit::T&) {
    t.run("Grapheme segmentation preserves multi-codepoint emoji clusters") { sub: lit::T& =>
        var seg, err = icu::segmenter_open("en-US", icu::SegmenterGranularity.Grapheme);
        sub.assert_true(err == icu::IcuError.Ok, "grapheme segmenter open");
        defer icu::segmenter_close(seg);

        // "A" + family ZWJ emoji (4 codepoints + 3 ZWJs = 25 UTF-8 bytes) + flag US (8 bytes) + "!"
        let text = "A👨‍👩‍👧‍👦🇺🇸!";
        sub.assert_true(icu::segmenter_set_text(seg, text) == icu::IcuError.Ok, "set_text ok");

        var count: i64             = 0;
        var spans: icu::Segment[8] = [icu::Segment { .. }; 8];
        for _ in 0..8 {
            let s, has_next, ne = icu::segmenter_next(seg);
            sub.assert_true(ne == icu::IcuError.Ok, "next ok");
            if !has_next {
                break;
            }
            spans[count] = s;
            count += 1;
        }
        sub.assert_eq(count, 4, "4 grapheme clusters total");
        sub.assert_true(bytes_eq(text[spans[0].start..spans[0].end], "A"), "cluster 0 is A");
        sub.assert_true(
            bytes_eq(text[spans[1].start..spans[1].end], "👨‍👩‍👧‍👦"),
            "cluster 1 is full ZWJ family emoji",
        );
        sub.assert_true(bytes_eq(text[spans[2].start..spans[2].end], "🇺🇸"), "cluster 2 is US flag");
        sub.assert_true(bytes_eq(text[spans[3].start..spans[3].end], "!"), "cluster 3 is !");
    };

    t.run("Word and sentence segmentation with is_word_like") { sub: lit::T& =>
        var wseg, werr = icu::segmenter_open("en-US", icu::SegmenterGranularity.Word);
        sub.assert_true(werr == icu::IcuError.Ok, "word segmenter open");
        defer icu::segmenter_close(wseg);

        let line = "Hello, world!";
        sub.assert_true(icu::segmenter_set_text(wseg, line) == icu::IcuError.Ok, "set_text ok");

        var word_count: i64 = 0;
        var total:      i64 = 0;
        for _ in 0..16 {
            let s, has_next, ne = icu::segmenter_next(wseg);
            sub.assert_true(ne == icu::IcuError.Ok, "word next ok");
            if !has_next {
                break;
            }
            total += 1;
            if s.is_word_like {
                word_count += 1;
            }
        }
        sub.assert_eq(word_count, 2, "two word-like tokens (Hello, world)");
        sub.assert_true(total >= 4, "punctuation and spaces segmented separately");

        var sseg, serr = icu::segmenter_open("en-US", icu::SegmenterGranularity.Sentence);
        sub.assert_true(serr == icu::IcuError.Ok, "sentence segmenter open");
        defer icu::segmenter_close(sseg);

        let para = "First sentence. Second sentence!";
        sub.assert_true(icu::segmenter_set_text(sseg, para) == icu::IcuError.Ok, "set_text ok");
        var scount: i64 = 0;
        for _ in 0..8 {
            let _, has_next, ne = icu::segmenter_next(sseg);
            sub.assert_true(ne == icu::IcuError.Ok, "sentence next ok");
            if !has_next {
                break;
            }
            scount += 1;
        }
        sub.assert_eq(scount, 2, "two sentences detected");
    };
}

fn main() {
    var runner = lit::new_runner(
        "goose-icu Locale, Normalization, Case, and Segmenter Suite",
        lit::Verbosity.Verbose,
    );
    lit::run_case(runner, "1. Runtime & BCP-47 Locale Metadata", test_runtime_and_locale_metadata);
    lit::run_case(
        runner,
        "2. Unicode Normalization & Locale-Aware Case Folding",
        test_normalization_and_case_folding,
    );
    lit::run_case(runner, "3. UAX #29 Segmenter (Grapheme/Word/Sentence)", test_segmenter);
    let ok = lit::finish(runner);
    assert(ok);
}
