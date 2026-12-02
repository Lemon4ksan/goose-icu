// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// shim/icu_format.c - System ICU formatting and internationalization bridges:
// NumberFormat (unumf), DateTimeFormat & TimeZone (udat/udatpg/ucal),
// PluralRules (uplrules), RelativeTimeFormat (ureldatefmt),
// ListFormat (ulistfmt), and DisplayNames (uldn/ucurr).

#include "icu_bridge_internal.h"
#include <stdio.h>

// ============================================================================
// Small ASCII buffer builder for ICU Number Skeleton construction
// ============================================================================

typedef struct {
    char   buf[256];
    size_t len;
    int    overflow;
} SkelBuilder;

static void skel_append_cstr(SkelBuilder *sb, const char *s) {
    if (sb->overflow || s == NULL) {
        return;
    }
    size_t n = strlen(s);
    if (sb->len > 0 && n > 0) {
        if (sb->len + 1 >= sizeof(sb->buf)) {
            sb->overflow = 1;
            return;
        }
        sb->buf[sb->len++] = ' ';
    }
    if (sb->len + n >= sizeof(sb->buf)) {
        sb->overflow = 1;
        return;
    }
    memcpy(sb->buf + sb->len, s, n);
    sb->len += n;
    sb->buf[sb->len] = '\0';
}

static void skel_append_raw_char(SkelBuilder *sb, char c) {
    if (sb->overflow) {
        return;
    }
    if (sb->len + 1 >= sizeof(sb->buf)) {
        sb->overflow = 1;
        return;
    }
    sb->buf[sb->len++] = c;
    sb->buf[sb->len]   = '\0';
}

static int is_ascii_upper_alpha(uint8_t c) {
    return c >= 'A' && c <= 'Z';
}

static int is_ascii_alpha(uint8_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// ============================================================================
// 3. NumberFormat (unumf_*) exports
// ============================================================================

static int32_t build_number_skeleton(
    int32_t    style,
    IcuBytesRo currency,
    int32_t    currency_display,
    int32_t    notation,
    int32_t    grouping,
    int32_t    min_integer_digits,
    int32_t    min_fraction_digits,
    int32_t    max_fraction_digits,
    int32_t    min_significant_digits,
    int32_t    max_significant_digits,
    int32_t    sign_display,
    SkelBuilder *sb) {
    memset(sb, 0, sizeof(*sb));

    // Style: 0=Decimal, 1=Currency, 2=Percent
    if (style == 1) {
        if (!icu_internal_bytes_ro_valid(currency) || currency.len != 3) {
            return ICU_ERR_INVALID_ARG;
        }
        char curr_tok[16];
        memcpy(curr_tok, "currency/", 9);
        for (int i = 0; i < 3; i++) {
            uint8_t c = currency.data[i];
            if (!is_ascii_alpha(c)) {
                return ICU_ERR_INVALID_ARG;
            }
            curr_tok[9 + i] = (char)(c >= 'a' ? (c - 'a' + 'A') : c);
        }
        curr_tok[12] = '\0';
        skel_append_cstr(sb, curr_tok);

        if (currency_display == 1) {
            skel_append_cstr(sb, "unit-width-narrow");
        } else if (currency_display == 2) {
            skel_append_cstr(sb, "unit-width-iso-code");
        } else if (currency_display == 3) {
            skel_append_cstr(sb, "unit-width-full-name");
        } else if (currency_display != 0) {
            return ICU_ERR_INVALID_ARG;
        }
    } else if (style == 2) {
        skel_append_cstr(sb, "percent scale/100");
    } else if (style != 0) {
        return ICU_ERR_INVALID_ARG;
    }

    // Notation: 0=Standard, 1=Scientific, 2=Engineering, 3=CompactShort, 4=CompactLong
    if (notation == 1) {
        skel_append_cstr(sb, "scientific");
    } else if (notation == 2) {
        skel_append_cstr(sb, "engineering");
    } else if (notation == 3) {
        skel_append_cstr(sb, "compact-short");
    } else if (notation == 4) {
        skel_append_cstr(sb, "compact-long");
    } else if (notation != 0) {
        return ICU_ERR_INVALID_ARG;
    }

    // Grouping: 0=Auto, 1=Off, 2=Always, 3=Min2
    if (grouping == 1) {
        skel_append_cstr(sb, "group-off");
    } else if (grouping == 2) {
        skel_append_cstr(sb, "group-on-aligned");
    } else if (grouping == 3) {
        skel_append_cstr(sb, "group-min2");
    } else if (grouping != 0) {
        return ICU_ERR_INVALID_ARG;
    }

    // Minimum integer digits (1..21)
    if (min_integer_digits > 21 || min_integer_digits < -1) {
        return ICU_ERR_INVALID_ARG;
    }
    if (min_integer_digits > 1) {
        skel_append_cstr(sb, "integer-width/+");
        for (int32_t i = 0; i < min_integer_digits; i++) {
            skel_append_raw_char(sb, '0');
        }
    }

    // Significant digits take precedence over fraction digits (per ECMA-402)
    if (min_significant_digits > 21 || max_significant_digits > 21 ||
        min_significant_digits < -1 || max_significant_digits < -1) {
        return ICU_ERR_INVALID_ARG;
    }
    if (min_significant_digits > 0 || max_significant_digits > 0) {
        int32_t mn = min_significant_digits > 0 ? min_significant_digits : 1;
        int32_t mx = max_significant_digits > 0 ? max_significant_digits : mn;
        if (mx < mn) {
            return ICU_ERR_INVALID_ARG;
        }
        skel_append_cstr(sb, "@");
        for (int32_t i = 1; i < mn; i++) {
            skel_append_raw_char(sb, '@');
        }
        for (int32_t i = mn; i < mx; i++) {
            skel_append_raw_char(sb, '#');
        }
    } else if (min_fraction_digits >= 0 || max_fraction_digits >= 0) {
        if (min_fraction_digits > 20 || max_fraction_digits > 20) {
            return ICU_ERR_INVALID_ARG;
        }
        int32_t mn = min_fraction_digits >= 0 ? min_fraction_digits : 0;
        int32_t mx = max_fraction_digits >= 0 ? max_fraction_digits : -1;
        if (mx >= 0 && mx < mn) {
            return ICU_ERR_INVALID_ARG;
        }
        skel_append_cstr(sb, ".");
        for (int32_t i = 0; i < mn; i++) {
            skel_append_raw_char(sb, '0');
        }
        if (mx < 0) {
            skel_append_raw_char(sb, '*');
        } else {
            for (int32_t i = mn; i < mx; i++) {
                skel_append_raw_char(sb, '#');
            }
        }
    }

    // Sign display: 0=Auto, 1=Always, 2=ExceptZero, 3=Never, 4=Accounting
    if (sign_display == 1) {
        skel_append_cstr(sb, "sign-always");
    } else if (sign_display == 2) {
        skel_append_cstr(sb, "sign-except-zero");
    } else if (sign_display == 3) {
        skel_append_cstr(sb, "sign-never");
    } else if (sign_display == 4) {
        skel_append_cstr(sb, "sign-accounting");
    } else if (sign_display != 0) {
        return ICU_ERR_INVALID_ARG;
    }

    if (sb->overflow) {
        return ICU_ERR_INVALID_ARG;
    }
    return ICU_ERR_OK;
}

int32_t icu_bridge_number_format_open(
    IcuBytesRo locale,
    int32_t    style,
    IcuBytesRo currency,
    int32_t    currency_display,
    int32_t    notation,
    int32_t    grouping,
    int32_t    min_integer_digits,
    int32_t    min_fraction_digits,
    int32_t    max_fraction_digits,
    int32_t    min_significant_digits,
    int32_t    max_significant_digits,
    int32_t    sign_display,
    uint32_t  *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->unumf_openForSkeletonAndLocale == NULL ||
        api->unumf_openResult == NULL || api->unumf_formatDouble == NULL ||
        api->unumf_formatInt == NULL || api->unumf_resultToString == NULL ||
        api->unumf_closeResult == NULL || api->unumf_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    SkelBuilder sb;
    err = build_number_skeleton(
        style,
        currency,
        currency_display,
        notation,
        grouping,
        min_integer_digits,
        min_fraction_digits,
        max_fraction_digits,
        min_significant_digits,
        max_significant_digits,
        sign_display,
        &sb);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UChar skel_u16[256];
    for (size_t i = 0; i < sb.len; i++) {
        skel_u16[i] = (UChar)(uint8_t)sb.buf[i];
    }
    skel_u16[sb.len] = 0;

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *fmt = api->unumf_openForSkeletonAndLocale(
        skel_u16, (int32_t)sb.len, loc, &ec);
    if (ICU_U_FAILURE(ec) || fmt == NULL) {
        return ICU_ERR_INTERNAL;
    }

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_NUMBER_FORMAT, fmt);
    if (h == 0u) {
        api->unumf_close(fmt);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_number_format_close(uint32_t handle) {
    const IcuApi *api = icu_internal_api();
    void         *fmt = icu_internal_handle_get(handle, ICU_KIND_NUMBER_FORMAT);
    if (fmt == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_NUMBER_FORMAT);
    if (api->unumf_close != NULL) {
        api->unumf_close(fmt);
    }
}

static int32_t icu_number_format_emit(
    void *fmt, int is_int, double fval, int64_t ival, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    UErrorCode    ec  = ICU_U_ZERO_ERROR;
    void         *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }

    ec = ICU_U_ZERO_ERROR;
    if (is_int) {
        api->unumf_formatInt(fmt, ival, res, &ec);
    } else {
        api->unumf_formatDouble(fmt, fval, res, &ec);
    }
    if (ICU_U_FAILURE(ec)) {
        api->unumf_closeResult(res);
        return ICU_ERR_INTERNAL;
    }

    UChar   stack_u16[128];
    UChar  *u16 = stack_u16;
    ec          = ICU_U_ZERO_ERROR;
    int32_t req = api->unumf_resultToString(res, u16, 128, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            api->unumf_closeResult(res);
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = api->unumf_resultToString(res, u16, req + 1, &ec);
    }
    api->unumf_closeResult(res);

    if (ICU_U_FAILURE(ec) || req < 0) {
        if (u16 != stack_u16) {
            free(u16);
        }
        return ICU_ERR_INTERNAL;
    }

    int32_t err = icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
    if (u16 != stack_u16) {
        free(u16);
    }
    return err;
}

int32_t icu_bridge_number_format_f64(
    uint32_t handle, double value, IcuBytesRw dst, int64_t *out_len) {
    void *fmt = icu_internal_handle_get(handle, ICU_KIND_NUMBER_FORMAT);
    if (fmt == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    return icu_number_format_emit(fmt, 0, value, 0, dst, out_len);
}

int32_t icu_bridge_number_format_i64(
    uint32_t handle, int64_t value, IcuBytesRw dst, int64_t *out_len) {
    void *fmt = icu_internal_handle_get(handle, ICU_KIND_NUMBER_FORMAT);
    if (fmt == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    return icu_number_format_emit(fmt, 1, 0.0, value, dst, out_len);
}

// ============================================================================
// 4. DateTimeFormat & TimeZone (udat_*, udatpg_*, ucal_*) exports
// ============================================================================

static int32_t icu_validate_timezone_u16(
    IcuBytesRo tz, UChar **out_tz, int32_t *out_tz_len) {
    const IcuApi *api = icu_internal_api();
    *out_tz     = NULL;
    *out_tz_len = 0;
    if (!icu_internal_bytes_ro_valid(tz)) {
        return ICU_ERR_INVALID_ARG;
    }
    if (tz.len == 0) {
        return ICU_ERR_OK;
    }
    if (tz.len > 128) {
        return ICU_ERR_INVALID_ARG;
    }

    UChar  *tz_u16 = NULL;
    int32_t tz_len = 0;
    int32_t err    = icu_internal_utf8_to_u16(tz, &tz_u16, &tz_len, NULL);
    if (err != ICU_ERR_OK) {
        return err;
    }

    if (api->ucal_getCanonicalTimeZoneID != NULL) {
        UChar      canon[128];
        UBool      is_sys = 0;
        UErrorCode ec     = ICU_U_ZERO_ERROR;
        int32_t    n      = api->ucal_getCanonicalTimeZoneID(
            tz_u16, tz_len, canon, 128, &is_sys, &ec);
        if (ICU_U_FAILURE(ec) || n <= 0) {
            free(tz_u16);
            return ICU_ERR_INVALID_ARG;
        }
    }

    *out_tz     = tz_u16;
    *out_tz_len = tz_len;
    return ICU_ERR_OK;
}

static int map_date_style(int32_t s, int32_t *out_icu) {
    if (s == 0) {
        *out_icu = ICU_UDAT_NONE;
        return 1;
    }
    if (s == 1) {
        *out_icu = ICU_UDAT_FULL;
        return 1;
    }
    if (s == 2) {
        *out_icu = ICU_UDAT_LONG;
        return 1;
    }
    if (s == 3) {
        *out_icu = ICU_UDAT_MEDIUM;
        return 1;
    }
    if (s == 4) {
        *out_icu = ICU_UDAT_SHORT;
        return 1;
    }
    return 0;
}

int32_t icu_bridge_datetime_open(
    IcuBytesRo locale,
    IcuBytesRo time_zone,
    int32_t    date_style,
    int32_t    time_style,
    IcuBytesRo skeleton_or_pattern,
    int32_t    is_raw_pattern,
    uint32_t  *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL || !icu_internal_bytes_ro_valid(skeleton_or_pattern)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->udat_open == NULL || api->udat_close == NULL ||
        api->udat_format == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UChar  *tz_u16 = NULL;
    int32_t tz_len = 0;
    err = icu_validate_timezone_u16(time_zone, &tz_u16, &tz_len);
    if (err != ICU_ERR_OK) {
        return err;
    }

    void *fmt = NULL;
    if (skeleton_or_pattern.len > 0) {
        UChar  *in_u16 = NULL;
        int32_t in_len = 0;
        err = icu_internal_utf8_to_u16(skeleton_or_pattern, &in_u16, &in_len, NULL);
        if (err != ICU_ERR_OK) {
            free(tz_u16);
            return err;
        }

        UChar  *pat_u16 = in_u16;
        int32_t pat_len = in_len;
        if (!is_raw_pattern) {
            if (api->udatpg_open == NULL || api->udatpg_getBestPattern == NULL ||
                api->udatpg_close == NULL) {
                free(in_u16);
                free(tz_u16);
                return ICU_ERR_UNAVAILABLE;
            }
            UErrorCode ec   = ICU_U_ZERO_ERROR;
            void      *dtpg = api->udatpg_open(loc, &ec);
            if (ICU_U_FAILURE(ec) || dtpg == NULL) {
                free(in_u16);
                free(tz_u16);
                return ICU_ERR_INTERNAL;
            }
            UChar  *best = (UChar *)malloc(256 * sizeof(UChar));
            if (best == NULL) {
                api->udatpg_close(dtpg);
                free(in_u16);
                free(tz_u16);
                return ICU_ERR_INTERNAL;
            }
            ec = ICU_U_ZERO_ERROR;
            int32_t req = api->udatpg_getBestPattern(dtpg, in_u16, in_len, best, 256, &ec);
            if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req > 0) {
                UChar *grown = (UChar *)realloc(best, (size_t)(req + 1) * sizeof(UChar));
                if (grown == NULL) {
                    free(best);
                    api->udatpg_close(dtpg);
                    free(in_u16);
                    free(tz_u16);
                    return ICU_ERR_INTERNAL;
                }
                best = grown;
                ec   = ICU_U_ZERO_ERROR;
                req  = api->udatpg_getBestPattern(dtpg, in_u16, in_len, best, req + 1, &ec);
            }
            api->udatpg_close(dtpg);
            free(in_u16);
            if (ICU_U_FAILURE(ec) || req <= 0) {
                free(best);
                free(tz_u16);
                return ICU_ERR_INTERNAL;
            }
            pat_u16 = best;
            pat_len = req;
        }

        UErrorCode ec = ICU_U_ZERO_ERROR;
        fmt = api->udat_open(
            ICU_UDAT_PATTERN,
            ICU_UDAT_PATTERN,
            loc,
            tz_u16,
            tz_len > 0 ? tz_len : -1,
            pat_u16,
            pat_len,
            &ec);
        free(pat_u16);
        free(tz_u16);
        if (ICU_U_FAILURE(ec) || fmt == NULL) {
            return ICU_ERR_INTERNAL;
        }
    } else {
        int32_t icu_ds = ICU_UDAT_NONE;
        int32_t icu_ts = ICU_UDAT_NONE;
        if (!map_date_style(date_style, &icu_ds) || !map_date_style(time_style, &icu_ts)) {
            free(tz_u16);
            return ICU_ERR_INVALID_ARG;
        }
        if (icu_ds == ICU_UDAT_NONE && icu_ts == ICU_UDAT_NONE) {
            icu_ds = ICU_UDAT_MEDIUM;
        }
        UErrorCode ec = ICU_U_ZERO_ERROR;
        fmt = api->udat_open(
            icu_ts,
            icu_ds,
            loc,
            tz_u16,
            tz_len > 0 ? tz_len : -1,
            NULL,
            0,
            &ec);
        free(tz_u16);
        if (ICU_U_FAILURE(ec) || fmt == NULL) {
            return ICU_ERR_INTERNAL;
        }
    }

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_DATETIME_FORMAT, fmt);
    if (h == 0u) {
        api->udat_close(fmt);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_datetime_close(uint32_t handle) {
    const IcuApi *api = icu_internal_api();
    void         *fmt = icu_internal_handle_get(handle, ICU_KIND_DATETIME_FORMAT);
    if (fmt == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_DATETIME_FORMAT);
    if (api->udat_close != NULL) {
        api->udat_close(fmt);
    }
}

int32_t icu_bridge_datetime_format(
    uint32_t handle, double epoch_ms, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    void         *fmt = icu_internal_handle_get(handle, ICU_KIND_DATETIME_FORMAT);
    if (fmt == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    UChar      stack_u16[128];
    UChar     *u16 = stack_u16;
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = api->udat_format(fmt, epoch_ms, u16, 128, NULL, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = api->udat_format(fmt, epoch_ms, u16, req + 1, NULL, &ec);
    }
    if (ICU_U_FAILURE(ec) || req < 0) {
        if (u16 != stack_u16) {
            free(u16);
        }
        return ICU_ERR_INTERNAL;
    }

    int32_t err = icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
    if (u16 != stack_u16) {
        free(u16);
    }
    return err;
}

int32_t icu_bridge_time_zone_offset_ms(
    IcuBytesRo time_zone, double epoch_ms, int64_t *out_offset_ms) {
    const IcuApi *api = icu_internal_api();
    if (out_offset_ms == NULL || time_zone.len == 0) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_offset_ms = 0;
    if (!api->loaded || api->ucal_open == NULL || api->ucal_close == NULL ||
        api->ucal_setMillis == NULL || api->ucal_get == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UChar  *tz_u16 = NULL;
    int32_t tz_len = 0;
    int32_t err    = icu_validate_timezone_u16(time_zone, &tz_u16, &tz_len);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *cal = api->ucal_open(tz_u16, tz_len, "en_US", ICU_UCAL_DEFAULT, &ec);
    free(tz_u16);
    if (ICU_U_FAILURE(ec) || cal == NULL) {
        return ICU_ERR_INTERNAL;
    }

    ec = ICU_U_ZERO_ERROR;
    api->ucal_setMillis(cal, epoch_ms, &ec);
    int32_t raw_off = api->ucal_get(cal, ICU_UCAL_ZONE_OFFSET, &ec);
    int32_t dst_off = api->ucal_get(cal, ICU_UCAL_DST_OFFSET, &ec);
    api->ucal_close(cal);

    if (ICU_U_FAILURE(ec)) {
        return ICU_ERR_INTERNAL;
    }
    *out_offset_ms = (int64_t)raw_off + (int64_t)dst_off;
    return ICU_ERR_OK;
}

// ============================================================================
// 5. PluralRules (uplrules_*) exports
// ============================================================================

int32_t icu_bridge_plural_rules_open(
    IcuBytesRo locale, int32_t is_ordinal, uint32_t *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->uplrules_openForType == NULL ||
        api->uplrules_close == NULL || api->uplrules_select == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *pr = api->uplrules_openForType(
        loc, is_ordinal ? ICU_UPLURAL_ORDINAL : ICU_UPLURAL_CARDINAL, &ec);
    if (ICU_U_FAILURE(ec) || pr == NULL) {
        return ICU_ERR_INTERNAL;
    }

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_PLURAL_RULES, pr);
    if (h == 0u) {
        api->uplrules_close(pr);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_plural_rules_close(uint32_t handle) {
    const IcuApi *api = icu_internal_api();
    void         *pr  = icu_internal_handle_get(handle, ICU_KIND_PLURAL_RULES);
    if (pr == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_PLURAL_RULES);
    if (api->uplrules_close != NULL) {
        api->uplrules_close(pr);
    }
}

int32_t icu_bridge_plural_rules_select(
    uint32_t handle, double value, int32_t *out_category) {
    const IcuApi *api = icu_internal_api();
    if (out_category == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_category = 5; // Other
    void *pr      = icu_internal_handle_get(handle, ICU_KIND_PLURAL_RULES);
    if (pr == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    UChar      kw[16];
    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = api->uplrules_select(pr, value, kw, 16, &ec);
    if (ICU_U_FAILURE(ec) || n <= 0 || n >= 16) {
        return ICU_ERR_INTERNAL;
    }

    char ascii[16];
    for (int32_t i = 0; i < n; i++) {
        ascii[i] = (char)(kw[i] & 0x7Fu);
    }
    ascii[n] = '\0';

    if (strcmp(ascii, "zero") == 0) {
        *out_category = 0;
    } else if (strcmp(ascii, "one") == 0) {
        *out_category = 1;
    } else if (strcmp(ascii, "two") == 0) {
        *out_category = 2;
    } else if (strcmp(ascii, "few") == 0) {
        *out_category = 3;
    } else if (strcmp(ascii, "many") == 0) {
        *out_category = 4;
    } else {
        *out_category = 5;
    }
    return ICU_ERR_OK;
}

// ============================================================================
// 6. RelativeTimeFormat (ureldatefmt_*) exports
// ============================================================================

int32_t icu_bridge_relative_time_open(
    IcuBytesRo locale, int32_t style, int32_t numeric_mode, uint32_t *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->ureldatefmt_open == NULL || api->ureldatefmt_close == NULL ||
        api->ureldatefmt_format == NULL || api->ureldatefmt_formatNumeric == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (style < 0 || style > 2 || (numeric_mode != 0 && numeric_mode != 1)) {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *rf = api->ureldatefmt_open(
        loc, NULL, style, ICU_UDISPCTX_CAPITALIZATION_NONE, &ec);
    if (ICU_U_FAILURE(ec) || rf == NULL) {
        return ICU_ERR_INTERNAL;
    }

    IcuRelativeTimeState *st = (IcuRelativeTimeState *)calloc(1, sizeof(IcuRelativeTimeState));
    if (st == NULL) {
        api->ureldatefmt_close(rf);
        return ICU_ERR_INTERNAL;
    }
    st->rf           = rf;
    st->numeric_mode = numeric_mode;

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_RELATIVE_TIME, st);
    if (h == 0u) {
        api->ureldatefmt_close(rf);
        free(st);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_relative_time_close(uint32_t handle) {
    const IcuApi         *api = icu_internal_api();
    IcuRelativeTimeState *st  = (IcuRelativeTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_RELATIVE_TIME);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_RELATIVE_TIME);
    if (st->rf != NULL && api->ureldatefmt_close != NULL) {
        api->ureldatefmt_close(st->rf);
    }
    free(st);
}

int32_t icu_bridge_relative_time_format(
    uint32_t handle, double value, int32_t unit, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (unit < 0 || unit > 7) {
        return ICU_ERR_INVALID_ARG;
    }
    IcuRelativeTimeState *st = (IcuRelativeTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_RELATIVE_TIME);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    Fn_ureldatefmt_format fn = st->numeric_mode == 1
        ? api->ureldatefmt_format
        : api->ureldatefmt_formatNumeric;

    UChar      stack_u16[128];
    UChar     *u16 = stack_u16;
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = fn(st->rf, value, unit, u16, 128, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = fn(st->rf, value, unit, u16, req + 1, &ec);
    }
    if (ICU_U_FAILURE(ec) || req < 0) {
        if (u16 != stack_u16) {
            free(u16);
        }
        return ICU_ERR_INTERNAL;
    }

    int32_t err = icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
    if (u16 != stack_u16) {
        free(u16);
    }
    return err;
}

// ============================================================================
// 7. ListFormat (ulistfmt_*) exports
// ============================================================================

int32_t icu_bridge_list_format_open(
    IcuBytesRo locale, int32_t list_type, int32_t style, uint32_t *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->ulistfmt_close == NULL || api->ulistfmt_format == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (list_type < 0 || list_type > 2 || style < 0 || style > 2) {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *lf = NULL;
    if (api->ulistfmt_openForType != NULL) {
        lf = api->ulistfmt_openForType(loc, list_type, style, &ec);
    } else if (api->ulistfmt_open != NULL && list_type == 0 && style == 0) {
        lf = api->ulistfmt_open(loc, &ec);
    } else {
        return ICU_ERR_UNAVAILABLE;
    }
    if (ICU_U_FAILURE(ec) || lf == NULL) {
        return ICU_ERR_INTERNAL;
    }

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_LIST_FORMAT, lf);
    if (h == 0u) {
        api->ulistfmt_close(lf);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_list_format_close(uint32_t handle) {
    const IcuApi *api = icu_internal_api();
    void         *lf  = icu_internal_handle_get(handle, ICU_KIND_LIST_FORMAT);
    if (lf == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_LIST_FORMAT);
    if (api->ulistfmt_close != NULL) {
        api->ulistfmt_close(lf);
    }
}

int32_t icu_bridge_list_format_packed(
    uint32_t   handle,
    IcuBytesRo packed_items,
    IcuI64sRo  item_lengths,
    IcuBytesRw dst,
    int64_t   *out_len) {
    const IcuApi *api = icu_internal_api();
    if (out_len == NULL || !icu_internal_bytes_ro_valid(packed_items) ||
        !icu_internal_i64s_ro_valid(item_lengths) || !icu_internal_bytes_rw_valid(dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = 0;

    void *lf = icu_internal_handle_get(handle, ICU_KIND_LIST_FORMAT);
    if (lf == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (item_lengths.len < 0 || item_lengths.len > ICU_MAX_LIST_ITEMS) {
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    if (item_lengths.len == 0) {
        return ICU_ERR_OK;
    }

    size_t  count = (size_t)item_lengths.len;
    int64_t total = 0;
    for (size_t i = 0; i < count; i++) {
        if (item_lengths.data[i] < 0 || item_lengths.data[i] > packed_items.len - total) {
            return ICU_ERR_INVALID_ARG;
        }
        total += item_lengths.data[i];
    }

    UChar  **ptrs = (UChar **)calloc(count, sizeof(UChar *));
    int32_t *lens = (int32_t *)calloc(count, sizeof(int32_t));
    if (ptrs == NULL || lens == NULL) {
        free(ptrs);
        free(lens);
        return ICU_ERR_INTERNAL;
    }

    int64_t off = 0;
    int32_t err = ICU_ERR_OK;
    for (size_t i = 0; i < count; i++) {
        IcuBytesRo slice;
        slice.data = packed_items.data + off;
        slice.len  = item_lengths.data[i];
        off += slice.len;
        err = icu_internal_utf8_to_u16(slice, &ptrs[i], &lens[i], NULL);
        if (err != ICU_ERR_OK) {
            break;
        }
    }

    if (err == ICU_ERR_OK) {
        UChar      stack_u16[256];
        UChar     *u16 = stack_u16;
        UErrorCode ec  = ICU_U_ZERO_ERROR;
        int32_t    req = api->ulistfmt_format(
            lf, (const UChar *const *)ptrs, lens, (int32_t)count, u16, 256, &ec);
        if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
            u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
            if (u16 == NULL) {
                err = ICU_ERR_INTERNAL;
            } else {
                ec  = ICU_U_ZERO_ERROR;
                req = api->ulistfmt_format(
                    lf, (const UChar *const *)ptrs, lens, (int32_t)count, u16, req + 1, &ec);
            }
        }
        if (err == ICU_ERR_OK) {
            if (ICU_U_FAILURE(ec) || req < 0) {
                err = ICU_ERR_INTERNAL;
            } else {
                err = icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
            }
        }
        if (u16 != stack_u16) {
            free(u16);
        }
    }

    for (size_t i = 0; i < count; i++) {
        free(ptrs[i]);
    }
    free(ptrs);
    free(lens);
    return err;
}

// ============================================================================
// 8. DisplayNames (uldn_*, ucurr_getName) exports
// ============================================================================

int32_t icu_bridge_display_names_open(
    IcuBytesRo locale, int32_t style, uint32_t *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->uldn_open == NULL || api->uldn_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (style < 0 || style > 2) {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *ldn = api->uldn_open(loc, ICU_ULDN_DIALECT_NAMES, &ec);
    if (ICU_U_FAILURE(ec) || ldn == NULL) {
        return ICU_ERR_INTERNAL;
    }

    IcuDisplayNamesState *st = (IcuDisplayNamesState *)calloc(1, sizeof(IcuDisplayNamesState));
    if (st == NULL) {
        api->uldn_close(ldn);
        return ICU_ERR_INTERNAL;
    }
    st->ldn   = ldn;
    st->style = style;
    memcpy(st->locale, loc, sizeof(st->locale));

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_DISPLAY_NAMES, st);
    if (h == 0u) {
        api->uldn_close(ldn);
        free(st);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_display_names_close(uint32_t handle) {
    const IcuApi         *api = icu_internal_api();
    IcuDisplayNamesState *st  = (IcuDisplayNamesState *)icu_internal_handle_get(
        handle, ICU_KIND_DISPLAY_NAMES);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_DISPLAY_NAMES);
    if (st->ldn != NULL && api->uldn_close != NULL) {
        api->uldn_close(st->ldn);
    }
    free(st);
}

int32_t icu_bridge_display_names_of(
    uint32_t handle, int32_t kind, IcuBytesRo code, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (out_len == NULL || !icu_internal_bytes_ro_valid(code) ||
        !icu_internal_bytes_rw_valid(dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = 0;
    if (code.len == 0 || code.len >= 64) {
        return ICU_ERR_INVALID_ARG;
    }

    IcuDisplayNamesState *st = (IcuDisplayNamesState *)icu_internal_handle_get(
        handle, ICU_KIND_DISPLAY_NAMES);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    // kind: 0=Language, 1=Region, 2=Script, 3=Currency, 4=Locale
    if (kind == 3) {
        if (api->ucurr_getName == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        if (code.len != 3) {
            return ICU_ERR_INVALID_ARG;
        }
        UChar curr_u16[4];
        for (int i = 0; i < 3; i++) {
            uint8_t c = code.data[i];
            if (!is_ascii_alpha(c)) {
                return ICU_ERR_INVALID_ARG;
            }
            curr_u16[i] = (UChar)(is_ascii_upper_alpha(c) ? c : (c - 'a' + 'A'));
        }
        curr_u16[3] = 0;

        int32_t cstyle = ICU_UCURR_LONG_NAME;
        if (st->style == 1) {
            cstyle = ICU_UCURR_SYMBOL_NAME;
        } else if (st->style == 2) {
            cstyle = ICU_UCURR_NARROW_SYMBOL;
        }

        UBool        is_choice = 0;
        int32_t      res_len   = 0;
        UErrorCode   ec        = ICU_U_ZERO_ERROR;
        const UChar *res       = api->ucurr_getName(
            curr_u16, st->locale, cstyle, &is_choice, &res_len, &ec);
        if (ICU_U_FAILURE(ec) || res == NULL || res_len < 0) {
            return ICU_ERR_INTERNAL;
        }
        return icu_internal_u16_to_utf8_dst(res, res_len, dst, out_len);
    }

    Fn_uldn_name fn = NULL;
    if (kind == 0) {
        fn = api->uldn_languageDisplayName;
    } else if (kind == 1) {
        fn = api->uldn_regionDisplayName;
    } else if (kind == 2) {
        fn = api->uldn_scriptDisplayName;
    } else if (kind == 4) {
        fn = api->uldn_localeDisplayName;
    } else {
        return ICU_ERR_INVALID_ARG;
    }
    if (fn == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char code_cstr[64];
    for (int64_t i = 0; i < code.len; i++) {
        uint8_t c = code.data[i];
        if (c == 0 || c > 0x7Fu) {
            return ICU_ERR_INVALID_ARG;
        }
        code_cstr[i] = (char)c;
    }
    code_cstr[code.len] = '\0';

    UChar      stack_u16[128];
    UChar     *u16 = stack_u16;
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = fn(st->ldn, code_cstr, u16, 128, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = fn(st->ldn, code_cstr, u16, req + 1, &ec);
    }
    if (ICU_U_FAILURE(ec) || req < 0) {
        if (u16 != stack_u16) {
            free(u16);
        }
        return ICU_ERR_INTERNAL;
    }

    int32_t err = icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
    if (u16 != stack_u16) {
        free(u16);
    }
    return err;
}
