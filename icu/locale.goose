// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// Runtime probe and BCP-47 locale metadata helpers.
namespace icu;

import .types;
import .ffi;

// Returns true when System ICU shared libraries were loaded successfully.
fn is_available() -> bool {
    return native_is_available() != 0;
}

// Returns the active backend identifier ("system-icu" or "unavailable").
fn backend_name() -> const u8[:] {
    if native_is_available() != 0 {
        return "system-icu";
    }
    return "unavailable";
}

// Writes the ICU version string (for example "72.1.0.4") into `dst`.
// Returns `(written_or_required_len, err)`.
fn version(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_version(dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes the host default locale in BCP-47 form into `dst`.
fn default_locale(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_default_locale(dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes the host default IANA time zone ID into `dst`.
fn default_time_zone(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_default_time_zone(dst, out_len);
    return out_len, error_from_code(rc);
}

// Canonicalizes a BCP-47 (or underscore-separated) locale tag into `dst`.
//
// Example:
//   tag = "en_us" -> dst[..5] = "en-US", returns (5, IcuError.Ok)
fn canonicalize_locale(tag: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_canonicalize_locale(tag, dst, out_len);
    return out_len, error_from_code(rc);
}

// Expands a locale tag with CLDR likely subtags (language-Script-REGION).
//
// Example:
//   tag = "zh" -> dst[..10] = "zh-Hans-CN", returns (10, IcuError.Ok)
fn likely_subtags(tag: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_likely_subtags(tag, dst, out_len);
    return out_len, error_from_code(rc);
}

// Removes redundant likely subtags from a locale tag.
//
// Example:
//   tag = "zh-Hans-CN" -> dst[..2] = "zh", returns (2, IcuError.Ok)
fn minimize_subtags(tag: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_minimize_subtags(tag, dst, out_len);
    return out_len, error_from_code(rc);
}

// Parses a locale tag into its language, script, region, and variant subtags.
//
// Example:
//   tag = "zh-Hans-CN" -> language="zh", script="Hans", region="CN"
fn locale_parts(tag: const u8[:]) -> LocaleParts, IcuError {
    var parts = LocaleParts { .. };

    var n: i64 = 0;
    let rc_lang = native_locale_part(tag, 0, parts.language_buf[..], n);
    guard rc_lang == 0 else {
        return LocaleParts { .. }, error_from_code(rc_lang);
    }
    parts.language_len = n;

    n = 0;
    let rc_script = native_locale_part(tag, 1, parts.script_buf[..], n);
    guard rc_script == 0 else {
        return LocaleParts { .. }, error_from_code(rc_script);
    }
    parts.script_len = n;

    n = 0;
    let rc_region = native_locale_part(tag, 2, parts.region_buf[..], n);
    guard rc_region == 0 else {
        return LocaleParts { .. }, error_from_code(rc_region);
    }
    parts.region_len = n;

    n = 0;
    let rc_var = native_locale_part(tag, 3, parts.variant_buf[..], n);
    guard rc_var == 0 else {
        return LocaleParts { .. }, error_from_code(rc_var);
    }
    parts.variant_len = n;

    return parts, IcuError.Ok;
}

// Strictly validates and canonicalizes a BCP-47 language tag (rejects '_' and
// duplicate variants) into `dst`.
//
// Example:
//   tag = "art-lojban" -> dst[..3] = "jbo", returns (3, IcuError.Ok)
fn locale_to_language_tag(tag: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_locale_to_language_tag(tag, dst, out_len);
    return out_len, error_from_code(rc);
}

// Reads a `-u-` Unicode extension keyword value (for example "ca", "co", "hc",
// "kf", "kn", "nu", "fw") in canonical Unicode locale type form into `dst`.
// Returns `(0, IcuError.Ok)` when the keyword is not present on `locale`.
//
// Example:
//   locale = "en-US-u-ca-gregory", key = "ca" -> dst[..7] = "gregory"
fn locale_get_keyword(locale: const u8[:], key: const u8[:], dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_locale_get_keyword(locale, key, dst, out_len);
    return out_len, error_from_code(rc);
}

// Sets (or removes when `val` is empty) a `-u-` Unicode extension keyword on
// `locale` and writes the resulting BCP-47 tag into `dst`.
//
// Example:
//   locale = "en-US", key = "ca", val = "hebrew" -> "en-US-u-ca-hebrew"
fn locale_set_keyword(
    locale: const u8[:],
    key:    const u8[:],
    val:    const u8[:],
    dst:    u8[:],
) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_locale_set_keyword(locale, key, val, dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes sorted, newline-delimited canonical calendar IDs into `dst`.
fn supported_calendars(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_supported_calendars(dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes sorted, newline-delimited canonical collation IDs into `dst`.
fn supported_collations(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_supported_collations(dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes sorted, newline-delimited active ISO-4217 currency codes into `dst`.
fn supported_currencies(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_supported_currencies(dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes sorted, newline-delimited non-algorithmic numbering system IDs into `dst`.
fn supported_numbering_systems(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_supported_numbering_systems(dst, out_len);
    return out_len, error_from_code(rc);
}

// Writes sorted, newline-delimited canonical IANA time zone IDs into `dst`.
fn supported_time_zones(dst: u8[:]) -> i64, IcuError {
    var out_len: i64 = 0;
    let rc = native_supported_time_zones(dst, out_len);
    return out_len, error_from_code(rc);
}
