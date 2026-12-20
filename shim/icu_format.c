// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// shim/icu_format.c - System ICU formatting and internationalization bridges:
// NumberFormat (unumf/unumrf), DateTimeFormat & TimeZone (udat/udatpg/udtitvfmt/ucal),
// PluralRules (uplrules), RelativeTimeFormat (ureldatefmt),
// ListFormat (ulistfmt), and DisplayNames (uldn/ucurr/udatpg).

#include "icu_bridge_internal.h"
#include <math.h>
#include <stdio.h>

// ============================================================================
// Small ASCII buffer builder for ICU Number Skeleton construction
// ============================================================================

typedef struct {
    char   buf[512];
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

static void skel_append_raw_str(SkelBuilder *sb, const char *s) {
    if (sb->overflow || s == NULL) {
        return;
    }
    size_t n = strlen(s);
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

static int is_ascii_alnum_or_dash(uint8_t c) {
    return is_ascii_alpha(c) || (c >= '0' && c <= '9') || c == '-';
}

static int is_valid_ascii_decimal(IcuBytesRo dec) {
    if (!icu_internal_bytes_ro_valid(dec) || dec.len <= 0 || dec.len > 4096) {
        return 0;
    }
    for (int64_t i = 0; i < dec.len; i++) {
        uint8_t c = dec.data[i];
        if (!((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' ||
              c == 'e' || c == 'E' || c == 'N' || c == 'a' || c == 'I' ||
              c == 'n' || c == 'f' || c == 'i' || c == 't' || c == 'y')) {
            return 0;
        }
    }
    return 1;
}

static int classify_decimal_special(IcuBytesRo dec) {
    if (dec.len == 3 && dec.data[0] == 'N' && dec.data[1] == 'a' && dec.data[2] == 'N') {
        return 1;
    }
    if (dec.len >= 3) {
        int64_t off = (dec.data[0] == '-' || dec.data[0] == '+') ? 1 : 0;
        if (dec.len - off == 8 && memcmp(dec.data + off, "Infinity", 8) == 0) {
            return 2;
        }
        if (dec.len - off == 3 && memcmp(dec.data + off, "Inf", 3) == 0) {
            return 2;
        }
    }
    return 0;
}

static int classify_f64_special(double v) {
    if (isnan(v)) {
        return 1;
    }
    if (isinf(v)) {
        return 2;
    }
    return 0;
}

// ============================================================================
// Shared UFormattedValue / UFieldPositionIterator -> FormatPart normalizer
// ============================================================================

typedef struct {
    int32_t category;
    int32_t field;
    int32_t start;
    int32_t end;
} RawSpan;

static uint8_t map_number_field(int32_t field, UChar first_ch, int special) {
    switch (field) {
        case 0: // UNUM_INTEGER_FIELD
            if (special == 1) {
                return ICU_PART_NAN;
            }
            if (special == 2) {
                return ICU_PART_INFINITY;
            }
            return ICU_PART_INTEGER;
        case 1: return ICU_PART_FRACTION;
        case 2: return ICU_PART_DECIMAL;
        case 3: return ICU_PART_EXPONENT_SEPARATOR;
        case 4: return first_ch == '+' ? ICU_PART_PLUS_SIGN : ICU_PART_EXPONENT_MINUS;
        case 5: return ICU_PART_EXPONENT_INTEGER;
        case 6: return ICU_PART_GROUP;
        case 7: return ICU_PART_CURRENCY;
        case 8: return ICU_PART_PERCENT_SIGN;
        case 9: return ICU_PART_PERCENT_SIGN;
        case 10: return first_ch == '+' ? ICU_PART_PLUS_SIGN : ICU_PART_MINUS_SIGN;
        case 11: return ICU_PART_UNIT;
        case 12: return ICU_PART_COMPACT;
        case 13: return ICU_PART_APPROXIMATELY_SIGN;
        default: return ICU_PART_LITERAL;
    }
}

static uint8_t map_date_field(int32_t field) {
    switch (field) {
        case 0: return ICU_PART_ERA;
        case 1:
        case 18:
        case 20: return ICU_PART_YEAR;
        case 2:
        case 26: return ICU_PART_MONTH;
        case 3: return ICU_PART_DAY;
        case 4:
        case 5:
        case 15:
        case 16: return ICU_PART_HOUR;
        case 6: return ICU_PART_MINUTE;
        case 7: return ICU_PART_SECOND;
        case 8: return ICU_PART_FRACTIONAL_SECOND;
        case 9:
        case 19:
        case 25: return ICU_PART_WEEKDAY;
        case 14:
        case 35:
        case 36: return ICU_PART_DAY_PERIOD;
        case 17:
        case 23:
        case 29:
        case 31:
        case 32:
        case 33: return ICU_PART_TIME_ZONE_NAME;
        case 30: return ICU_PART_YEAR_NAME;
        case 34: return ICU_PART_RELATED_YEAR;
        default: return ICU_PART_LITERAL;
    }
}

static int32_t emit_normalized_parts(
    const UChar     *u16,
    int32_t          u16_len,
    const RawSpan   *spans,
    size_t           span_count,
    int              mode, // 0=number, 1=date, 2=reltime, 3=list
    int              start_special,
    int              end_special,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    if (out_text_len == NULL || out_parts_len == NULL ||
        !icu_internal_bytes_rw_valid(dst) || !icu_internal_parts_rw_valid(parts_dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_text_len  = 0;
    *out_parts_len = 0;

    if (u16_len == 0) {
        return ICU_ERR_OK;
    }

    uint32_t *u16_map  = NULL;
    int64_t   utf8_len = 0;
    int32_t   err      = icu_internal_u16_to_utf8_map(u16, u16_len, &u16_map, &utf8_len);
    if (err != ICU_ERR_OK) {
        return err;
    }

    uint8_t  *kinds   = (uint8_t *)calloc((size_t)u16_len, sizeof(uint8_t));
    uint8_t  *sources = (uint8_t *)calloc((size_t)u16_len, sizeof(uint8_t));
    uint16_t *ids     = (uint16_t *)calloc((size_t)u16_len, sizeof(uint16_t));
    if (kinds == NULL || sources == NULL || ids == NULL) {
        free(u16_map);
        free(kinds);
        free(sources);
        free(ids);
        return ICU_ERR_INTERNAL;
    }

    // Pass 1: paint source spans (range start/end, relative-time numeric wrapper).
    for (size_t s = 0; s < span_count; s++) {
        int32_t st = spans[s].start < 0 ? 0 : spans[s].start;
        int32_t en = spans[s].end > u16_len ? u16_len : spans[s].end;
        if (st >= en) {
            continue;
        }
        uint8_t src = 255;
        if (spans[s].category == ICU_UFIELD_CATEGORY_NUMBER_RANGE_SPAN ||
            spans[s].category == ICU_UFIELD_CATEGORY_DATE_INTERVAL_SPAN) {
            src = spans[s].field == 0 ? ICU_PART_SOURCE_START : ICU_PART_SOURCE_END;
        } else if (mode == 2 && spans[s].category == ICU_UFIELD_CATEGORY_RELATIVE_DATETIME &&
                   spans[s].field == 1) {
            src = ICU_PART_SOURCE_START;
        }
        if (src != 255) {
            for (int32_t i = st; i < en; i++) {
                sources[i] = src;
            }
        }
    }

    // Pass 2: paint coarse fields (all except grouping separator).
    uint16_t next_id = 1;
    for (size_t s = 0; s < span_count; s++) {
        int32_t st = spans[s].start < 0 ? 0 : spans[s].start;
        int32_t en = spans[s].end > u16_len ? u16_len : spans[s].end;
        if (st >= en) {
            continue;
        }
        uint8_t k = ICU_PART_LITERAL;
        if ((mode == 0 || mode == 2) && spans[s].category == ICU_UFIELD_CATEGORY_NUMBER) {
            if (spans[s].field == 6) {
                continue; // paint grouping separators in pass 3 over integer spans
            }
            int sp = (sources[st] == ICU_PART_SOURCE_END) ? end_special : start_special;
            k = map_number_field(spans[s].field, u16[st], sp);
        } else if (mode == 1 && spans[s].category == ICU_UFIELD_CATEGORY_DATE) {
            k = map_date_field(spans[s].field);
        } else if (mode == 3 && spans[s].category == ICU_UFIELD_CATEGORY_LIST &&
                   spans[s].field == 1) {
            k = ICU_PART_ELEMENT;
        } else {
            continue;
        }
        if (k == ICU_PART_LITERAL) {
            continue;
        }
        uint16_t cur_id = next_id++;
        for (int32_t i = st; i < en; i++) {
            kinds[i] = k;
            ids[i]   = cur_id;
        }
    }

    // Pass 3: paint fine fields (UNUM_GROUPING_SEPARATOR_FIELD overrides UNUM_INTEGER_FIELD).
    // Invariant(file:shim/icu_format.c#L291): grouping separator field 6 must run after coarse integer spans.
    // Cost: integer spans overwrite group separators in normalized FormatPart output.
    if (mode == 0 || mode == 2) {
        for (size_t s = 0; s < span_count; s++) {
            if (spans[s].category != ICU_UFIELD_CATEGORY_NUMBER || spans[s].field != 6) {
                continue;
            }
            int32_t st = spans[s].start < 0 ? 0 : spans[s].start;
            int32_t en = spans[s].end > u16_len ? u16_len : spans[s].end;
            if (st >= en) {
                continue;
            }
            uint16_t cur_id = next_id++;
            for (int32_t i = st; i < en; i++) {
                kinds[i] = ICU_PART_GROUP;
                ids[i]   = cur_id;
            }
        }
    }

    // Count run-length-encoded parts.
    int64_t part_count = 0;
    int32_t i          = 0;
    while (i < u16_len) {
        uint8_t  k  = kinds[i];
        uint8_t  sr = sources[i];
        uint16_t id = ids[i];
        int32_t  j  = i + 1;
        while (j < u16_len && kinds[j] == k && sources[j] == sr &&
               (k == ICU_PART_LITERAL || ids[j] == id)) {
            j++;
        }
        part_count++;
        i = j;
    }

    *out_text_len  = utf8_len;
    *out_parts_len = part_count;

    if (utf8_len > dst.len || part_count > parts_dst.len) {
        free(u16_map);
        free(kinds);
        free(sources);
        free(ids);
        return ICU_ERR_BUFFER_TOO_SMALL;
    }

    int64_t written_text = 0;
    err = icu_internal_u16_to_utf8_dst(u16, u16_len, dst, &written_text);
    if (err != ICU_ERR_OK) {
        free(u16_map);
        free(kinds);
        free(sources);
        free(ids);
        return err;
    }

    int64_t p_idx = 0;
    i = 0;
    while (i < u16_len) {
        uint8_t  k  = kinds[i];
        uint8_t  sr = sources[i];
        uint16_t id = ids[i];
        int32_t  j  = i + 1;
        while (j < u16_len && kinds[j] == k && sources[j] == sr &&
               (k == ICU_PART_LITERAL || ids[j] == id)) {
            j++;
        }
        parts_dst.data[p_idx].kind   = k;
        parts_dst.data[p_idx].source = sr;
        parts_dst.data[p_idx].pad    = 0;
        parts_dst.data[p_idx].start  = u16_map[i];
        parts_dst.data[p_idx].end    = u16_map[j];
        p_idx++;
        i = j;
    }

    free(u16_map);
    free(kinds);
    free(sources);
    free(ids);
    return ICU_ERR_OK;
}

static int32_t collect_fmtval_parts(
    const IcuApi    *api,
    const void      *fmtval,
    int              mode,
    int              start_special,
    int              end_special,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    if (api->ufmtval_getString == NULL || api->ufmtval_nextPosition == NULL ||
        api->ucfpos_open == NULL || api->ucfpos_close == NULL ||
        api->ucfpos_getCategory == NULL || api->ucfpos_getField == NULL ||
        api->ucfpos_getIndexes == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UErrorCode   ec      = ICU_U_ZERO_ERROR;
    int32_t      u16_len = 0;
    const UChar *u16     = api->ufmtval_getString(fmtval, &u16_len, &ec);
    if (ICU_U_FAILURE(ec) || u16_len < 0) {
        return ICU_ERR_INTERNAL;
    }

    void *cf = api->ucfpos_open(&ec);
    if (ICU_U_FAILURE(ec) || cf == NULL) {
        return ICU_ERR_INTERNAL;
    }

    RawSpan  stack_spans[64];
    RawSpan *spans = stack_spans;
    size_t   cap   = 64;
    size_t   cnt   = 0;

    for (;;) {
        ec = ICU_U_ZERO_ERROR;
        if (!api->ufmtval_nextPosition(fmtval, cf, &ec) || ICU_U_FAILURE(ec)) {
            break;
        }
        int32_t cat = api->ucfpos_getCategory(cf, &ec);
        int32_t fld = api->ucfpos_getField(cf, &ec);
        int32_t st  = 0;
        int32_t en  = 0;
        api->ucfpos_getIndexes(cf, &st, &en, &ec);
        if (ICU_U_FAILURE(ec)) {
            break;
        }
        if (cnt == cap) {
            size_t   next_cap = cap * 2u;
            RawSpan *grown    = (RawSpan *)malloc(next_cap * sizeof(RawSpan));
            if (grown == NULL) {
                api->ucfpos_close(cf);
                if (spans != stack_spans) {
                    free(spans);
                }
                return ICU_ERR_INTERNAL;
            }
            memcpy(grown, spans, cnt * sizeof(RawSpan));
            if (spans != stack_spans) {
                free(spans);
            }
            spans = grown;
            cap   = next_cap;
        }
        spans[cnt].category = cat;
        spans[cnt].field    = fld;
        spans[cnt].start    = st;
        spans[cnt].end      = en;
        cnt++;
    }
    api->ucfpos_close(cf);

    int32_t rc = emit_normalized_parts(
        u16, u16_len, spans, cnt, mode, start_special, end_special,
        dst, out_text_len, parts_dst, out_parts_len);
    if (spans != stack_spans) {
        free(spans);
    }
    return rc;
}

// ============================================================================
// 3. NumberFormat (unumf_*, unumrf_*) exports
// ============================================================================

static int is_valid_rounding_increment(int32_t inc) {
    switch (inc) {
        case 1:
        case 2:
        case 5:
        case 10:
        case 20:
        case 25:
        case 50:
        case 100:
        case 200:
        case 250:
        case 500:
        case 1000:
        case 2000:
        case 2500:
        case 5000: return 1;
        default: return 0;
    }
}

static void append_precision_increment(SkelBuilder *sb, int32_t inc, int32_t frac_digits) {
    char digits[32];
    int  dlen = snprintf(digits, sizeof(digits), "%d", inc);
    if (dlen <= 0 || (size_t)dlen >= sizeof(digits)) {
        sb->overflow = 1;
        return;
    }
    skel_append_cstr(sb, "precision-increment/");
    if (frac_digits <= 0) {
        skel_append_raw_str(sb, digits);
        return;
    }
    if (dlen <= frac_digits) {
        skel_append_raw_str(sb, "0.");
        for (int i = 0; i < frac_digits - dlen; i++) {
            skel_append_raw_char(sb, '0');
        }
        skel_append_raw_str(sb, digits);
    } else {
        int split = dlen - frac_digits;
        for (int i = 0; i < split; i++) {
            skel_append_raw_char(sb, digits[i]);
        }
        skel_append_raw_char(sb, '.');
        for (int i = split; i < dlen; i++) {
            skel_append_raw_char(sb, digits[i]);
        }
    }
}

static int32_t build_number_skeleton_v3(
    int32_t      style,
    IcuBytesRo   currency,
    int32_t      currency_display,
    int32_t      currency_sign,
    IcuBytesRo   unit,
    int32_t      unit_display,
    int32_t      notation,
    int32_t      compact_display,
    int32_t      grouping,
    int32_t      min_integer_digits,
    int32_t      min_fraction_digits,
    int32_t      max_fraction_digits,
    int32_t      min_significant_digits,
    int32_t      max_significant_digits,
    int32_t      sign_display,
    int32_t      rounding_mode,
    int32_t      rounding_increment,
    int32_t      trailing_zero_display,
    IcuBytesRo   numbering_system,
    SkelBuilder *sb) {
    memset(sb, 0, sizeof(*sb));

    // Style: 0=Decimal, 1=Currency, 2=Percent, 3=Unit
    // Defense(skeleton-injection): reject non-alpha currency, non-alnum unit, and non-alnum numsys bytes.
    // Cost: whitespace or slashes inject unintended ICU number skeleton directives.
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
    } else if (style == 3) {
        if (!icu_internal_bytes_ro_valid(unit) || unit.len <= 0 || unit.len > 64) {
            return ICU_ERR_INVALID_ARG;
        }
        char unit_tok[96];
        memcpy(unit_tok, "unit/", 5);
        for (int64_t i = 0; i < unit.len; i++) {
            uint8_t c = unit.data[i];
            if (!is_ascii_alnum_or_dash(c)) {
                return ICU_ERR_INVALID_ARG;
            }
            unit_tok[5 + i] = (char)c;
        }
        unit_tok[5 + unit.len] = '\0';
        skel_append_cstr(sb, unit_tok);

        if (unit_display == 0) {
            skel_append_cstr(sb, "unit-width-short");
        } else if (unit_display == 1) {
            skel_append_cstr(sb, "unit-width-full-name");
        } else if (unit_display == 2) {
            skel_append_cstr(sb, "unit-width-narrow");
        } else {
            return ICU_ERR_INVALID_ARG;
        }
    } else if (style != 0) {
        return ICU_ERR_INVALID_ARG;
    }

    // Notation: 0=Standard, 1=Scientific, 2=Engineering, 3=CompactShort, 4=CompactLong
    if (notation == 1) {
        skel_append_cstr(sb, "scientific");
    } else if (notation == 2) {
        skel_append_cstr(sb, "engineering");
    } else if (notation == 3) {
        if (compact_display == 1) {
            skel_append_cstr(sb, "compact-long");
        } else if (compact_display == 0) {
            skel_append_cstr(sb, "compact-short");
        } else {
            return ICU_ERR_INVALID_ARG;
        }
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

    if (trailing_zero_display != 0 && trailing_zero_display != 1) {
        return ICU_ERR_INVALID_ARG;
    }
    if (!is_valid_rounding_increment(rounding_increment)) {
        return ICU_ERR_INVALID_ARG;
    }

    // Precision: significant digits > rounding_increment > fraction digits
    int wrote_precision = 0;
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
        wrote_precision = 1;
    } else if (rounding_increment > 1) {
        if (min_fraction_digits > 20 || max_fraction_digits > 20 ||
            min_fraction_digits < -1 || max_fraction_digits < -1) {
            return ICU_ERR_INVALID_ARG;
        }
        int32_t fd = max_fraction_digits >= 0
            ? max_fraction_digits
            : (min_fraction_digits >= 0 ? min_fraction_digits : 0);
        append_precision_increment(sb, rounding_increment, fd);
        wrote_precision = 1;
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
        wrote_precision = 1;
    }

    if (trailing_zero_display == 1) {
        if (!wrote_precision) {
            skel_append_cstr(sb, "precision-unlimited");
        }
        skel_append_raw_str(sb, "/w");
    }

    // Rounding mode: 0=HalfExpand(default), 1=Ceil, 2=Floor, 3=Expand,
    // 4=Trunc, 5=HalfCeil, 6=HalfFloor, 7=HalfTrunc, 8=HalfEven
    static const char *const k_rmodes[] = {
        "rounding-mode-half-up",
        "rounding-mode-ceiling",
        "rounding-mode-floor",
        "rounding-mode-up",
        "rounding-mode-down",
        "rounding-mode-half-ceiling",
        "rounding-mode-half-floor",
        "rounding-mode-half-down",
        "rounding-mode-half-even"
    };
    if (rounding_mode < 0 || rounding_mode > 8) {
        return ICU_ERR_INVALID_ARG;
    }
    // Quirk(ICU): always emit rounding mode because ICU defaults to half-even, not ECMA-402 halfExpand.
    // Cost: omitting the token causes silent rounding drift on exact .5 ties.
    skel_append_cstr(sb, k_rmodes[rounding_mode]);

    // Sign display + currency_sign (0=Standard, 1=Accounting)
    // sign_display: 0=Auto, 1=Always, 2=ExceptZero, 3=Never, 4=Accounting, 5=Negative
    if (currency_sign != 0 && currency_sign != 1) {
        return ICU_ERR_INVALID_ARG;
    }
    int use_acct = (currency_sign == 1) || (sign_display == 4);
    if (sign_display == 1) {
        skel_append_cstr(sb, use_acct ? "sign-accounting-always" : "sign-always");
    } else if (sign_display == 2) {
        skel_append_cstr(sb, use_acct ? "sign-accounting-except-zero" : "sign-except-zero");
    } else if (sign_display == 3) {
        skel_append_cstr(sb, "sign-never");
    } else if (sign_display == 5) {
        skel_append_cstr(sb, use_acct ? "sign-accounting-negative" : "sign-negative");
    } else if (sign_display == 4 || (sign_display == 0 && use_acct)) {
        skel_append_cstr(sb, "sign-accounting");
    } else if (sign_display != 0) {
        return ICU_ERR_INVALID_ARG;
    }

    // Optional numbering system (e.g. "arab", "latn", "deva")
    if (!icu_internal_bytes_ro_valid(numbering_system)) {
        return ICU_ERR_INVALID_ARG;
    }
    if (numbering_system.len > 0) {
        if (numbering_system.len < 3 || numbering_system.len > 16) {
            return ICU_ERR_INVALID_ARG;
        }
        char ns_tok[40];
        memcpy(ns_tok, "numbering-system/", 17);
        for (int64_t i = 0; i < numbering_system.len; i++) {
            uint8_t c = numbering_system.data[i];
            if (!is_ascii_alpha(c) && !(c >= '0' && c <= '9')) {
                return ICU_ERR_INVALID_ARG;
            }
            ns_tok[17 + i] = (char)c;
        }
        ns_tok[17 + numbering_system.len] = '\0';
        skel_append_cstr(sb, ns_tok);
    }

    if (sb->overflow) {
        return ICU_ERR_INVALID_ARG;
    }
    return ICU_ERR_OK;
}

int32_t icu_bridge_number_format_open_v3(
    IcuBytesRo locale,
    int32_t    style,
    IcuBytesRo currency,
    int32_t    currency_display,
    int32_t    currency_sign,
    IcuBytesRo unit,
    int32_t    unit_display,
    int32_t    notation,
    int32_t    compact_display,
    int32_t    grouping,
    int32_t    min_integer_digits,
    int32_t    min_fraction_digits,
    int32_t    max_fraction_digits,
    int32_t    min_significant_digits,
    int32_t    max_significant_digits,
    int32_t    sign_display,
    int32_t    rounding_mode,
    int32_t    rounding_increment,
    int32_t    trailing_zero_display,
    IcuBytesRo numbering_system,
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
    err = build_number_skeleton_v3(
        style, currency, currency_display, currency_sign, unit, unit_display,
        notation, compact_display, grouping, min_integer_digits,
        min_fraction_digits, max_fraction_digits, min_significant_digits,
        max_significant_digits, sign_display, rounding_mode,
        rounding_increment, trailing_zero_display, numbering_system, &sb);
    if (err != ICU_ERR_OK) {
        return err;
    }

    IcuNumberFormatState *st =
        (IcuNumberFormatState *)calloc(1, sizeof(IcuNumberFormatState));
    if (st == NULL) {
        return ICU_ERR_INTERNAL;
    }
    for (size_t i = 0; i < sb.len; i++) {
        st->skel_u16[i] = (UChar)(uint8_t)sb.buf[i];
    }
    st->skel_u16[sb.len] = 0;
    st->skel_len         = (int32_t)sb.len;
    memcpy(st->locale, loc, sizeof(st->locale));

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *fmt = api->unumf_openForSkeletonAndLocale(
        st->skel_u16, st->skel_len, st->locale, &ec);
    if (ICU_U_FAILURE(ec) || fmt == NULL) {
        free(st);
        return ICU_ERR_INVALID_ARG;
    }
    st->ufmt = fmt;

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_NUMBER_FORMAT, st);
    if (h == 0u) {
        api->unumf_close(fmt);
        free(st);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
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
    IcuBytesRo empty = {NULL, 0};
    return icu_bridge_number_format_open_v3(
        locale, style, currency, currency_display, 0, empty, 0,
        notation, 0, grouping, min_integer_digits, min_fraction_digits,
        max_fraction_digits, min_significant_digits, max_significant_digits,
        sign_display, 0, 1, 0, empty, out_handle);
}

void icu_bridge_number_format_close(uint32_t handle) {
    const IcuApi         *api = icu_internal_api();
    IcuNumberFormatState *st  = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_NUMBER_FORMAT);
    if (st->urnf != NULL && api->unumrf_close != NULL) {
        api->unumrf_close(st->urnf);
    }
    if (st->ufmt != NULL && api->unumf_close != NULL) {
        api->unumf_close(st->ufmt);
    }
    free(st);
}

static int32_t icu_number_result_to_utf8(
    const IcuApi *api, void *res, IcuBytesRw dst, int64_t *out_len) {
    UChar      stack_u16[128];
    UChar     *u16 = stack_u16;
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = api->unumf_resultToString(res, u16, 128, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = api->unumf_resultToString(res, u16, req + 1, &ec);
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

int32_t icu_bridge_number_format_f64(
    uint32_t handle, double value, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi         *api = icu_internal_api();
    IcuNumberFormatState *st  = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatDouble(st->ufmt, value, res, &ec);
    int32_t err = ICU_U_FAILURE(ec) ? ICU_ERR_INTERNAL
                                    : icu_number_result_to_utf8(api, res, dst, out_len);
    api->unumf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_i64(
    uint32_t handle, int64_t value, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi         *api = icu_internal_api();
    IcuNumberFormatState *st  = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatInt(st->ufmt, value, res, &ec);
    int32_t err = ICU_U_FAILURE(ec) ? ICU_ERR_INTERNAL
                                    : icu_number_result_to_utf8(api, res, dst, out_len);
    api->unumf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_decimal(
    uint32_t handle, IcuBytesRo dec, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!is_valid_ascii_decimal(dec)) {
        return ICU_ERR_INVALID_ARG;
    }
    IcuNumberFormatState *st = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumf_formatDecimal == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatDecimal(st->ufmt, (const char *)dec.data, (int32_t)dec.len, res, &ec);
    int32_t err = ICU_U_FAILURE(ec) ? ICU_ERR_INVALID_ARG
                                    : icu_number_result_to_utf8(api, res, dst, out_len);
    api->unumf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_to_parts(
    uint32_t         handle,
    double           value,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi         *api = icu_internal_api();
    IcuNumberFormatState *st  = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumf_resultAsValue == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatDouble(st->ufmt, value, res, &ec);
    int32_t err = ICU_ERR_INTERNAL;
    if (ICU_U_SUCCESS(ec)) {
        const void *fv = api->unumf_resultAsValue(res, &ec);
        if (ICU_U_SUCCESS(ec) && fv != NULL) {
            int sp = classify_f64_special(value);
            err    = collect_fmtval_parts(
                api, fv, 0, sp, sp, dst, out_text_len, parts_dst, out_parts_len);
        }
    }
    api->unumf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_decimal_to_parts(
    uint32_t         handle,
    IcuBytesRo       dec,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi *api = icu_internal_api();
    if (!is_valid_ascii_decimal(dec)) {
        return ICU_ERR_INVALID_ARG;
    }
    IcuNumberFormatState *st = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumf_formatDecimal == NULL || api->unumf_resultAsValue == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatDecimal(st->ufmt, (const char *)dec.data, (int32_t)dec.len, res, &ec);
    int32_t err = ICU_ERR_INVALID_ARG;
    if (ICU_U_SUCCESS(ec)) {
        const void *fv = api->unumf_resultAsValue(res, &ec);
        if (ICU_U_SUCCESS(ec) && fv != NULL) {
            int sp = classify_decimal_special(dec);
            err    = collect_fmtval_parts(
                api, fv, 0, sp, sp, dst, out_text_len, parts_dst, out_parts_len);
        }
    }
    api->unumf_closeResult(res);
    return err;
}

static int32_t ensure_number_range_formatter(const IcuApi *api, IcuNumberFormatState *st) {
    if (st->urnf != NULL) {
        return ICU_ERR_OK;
    }
    if (api->unumrf_open == NULL || api->unumrf_openResult == NULL ||
        api->unumrf_closeResult == NULL || api->unumrf_resultAsValue == NULL ||
        api->ufmtval_getString == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec   = ICU_U_ZERO_ERROR;
    void      *urnf = api->unumrf_open(
        st->skel_u16,
        st->skel_len,
        ICU_UNUM_RANGE_COLLAPSE_AUTO,
        ICU_UNUM_IDENTITY_FALLBACK_APPROXIMATELY,
        st->locale,
        NULL,
        &ec);
    if (ICU_U_FAILURE(ec) || urnf == NULL) {
        return ICU_ERR_INTERNAL;
    }
    st->urnf = urnf;
    return ICU_ERR_OK;
}

int32_t icu_bridge_number_format_range(
    uint32_t handle, double start, double end, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi         *api = icu_internal_api();
    IcuNumberFormatState *st  = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumrf_formatDoubleRange == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    int32_t err = ensure_number_range_formatter(api, st);
    if (err != ICU_ERR_OK) {
        return err;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumrf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumrf_formatDoubleRange(st->urnf, start, end, res, &ec);
    if (ICU_U_FAILURE(ec)) {
        api->unumrf_closeResult(res);
        return ICU_ERR_INTERNAL;
    }
    const void *fv = api->unumrf_resultAsValue(res, &ec);
    if (ICU_U_FAILURE(ec) || fv == NULL) {
        api->unumrf_closeResult(res);
        return ICU_ERR_INTERNAL;
    }
    int32_t      u16_len = 0;
    const UChar *u16     = api->ufmtval_getString(fv, &u16_len, &ec);
    err = (ICU_U_FAILURE(ec) || u16_len < 0)
        ? ICU_ERR_INTERNAL
        : icu_internal_u16_to_utf8_dst(u16, u16_len, dst, out_len);
    api->unumrf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_range_to_parts(
    uint32_t         handle,
    double           start,
    double           end,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi         *api = icu_internal_api();
    IcuNumberFormatState *st  = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumrf_formatDoubleRange == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    int32_t err = ensure_number_range_formatter(api, st);
    if (err != ICU_ERR_OK) {
        return err;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumrf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumrf_formatDoubleRange(st->urnf, start, end, res, &ec);
    err = ICU_ERR_INTERNAL;
    if (ICU_U_SUCCESS(ec)) {
        const void *fv = api->unumrf_resultAsValue(res, &ec);
        if (ICU_U_SUCCESS(ec) && fv != NULL) {
            err = collect_fmtval_parts(
                api, fv, 0, classify_f64_special(start), classify_f64_special(end),
                dst, out_text_len, parts_dst, out_parts_len);
        }
    }
    api->unumrf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_decimal_range(
    uint32_t handle, IcuBytesRo start_dec, IcuBytesRo end_dec,
    IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!is_valid_ascii_decimal(start_dec) || !is_valid_ascii_decimal(end_dec)) {
        return ICU_ERR_INVALID_ARG;
    }
    IcuNumberFormatState *st = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumrf_formatDecimalRange == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    int32_t err = ensure_number_range_formatter(api, st);
    if (err != ICU_ERR_OK) {
        return err;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumrf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumrf_formatDecimalRange(
        st->urnf,
        (const char *)start_dec.data, (int32_t)start_dec.len,
        (const char *)end_dec.data, (int32_t)end_dec.len,
        res, &ec);
    if (ICU_U_FAILURE(ec)) {
        api->unumrf_closeResult(res);
        return ICU_ERR_INVALID_ARG;
    }
    const void *fv = api->unumrf_resultAsValue(res, &ec);
    if (ICU_U_FAILURE(ec) || fv == NULL) {
        api->unumrf_closeResult(res);
        return ICU_ERR_INTERNAL;
    }
    int32_t      u16_len = 0;
    const UChar *u16     = api->ufmtval_getString(fv, &u16_len, &ec);
    err = (ICU_U_FAILURE(ec) || u16_len < 0)
        ? ICU_ERR_INTERNAL
        : icu_internal_u16_to_utf8_dst(u16, u16_len, dst, out_len);
    api->unumrf_closeResult(res);
    return err;
}

int32_t icu_bridge_number_format_decimal_range_to_parts(
    uint32_t         handle,
    IcuBytesRo       start_dec,
    IcuBytesRo       end_dec,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi *api = icu_internal_api();
    if (!is_valid_ascii_decimal(start_dec) || !is_valid_ascii_decimal(end_dec)) {
        return ICU_ERR_INVALID_ARG;
    }
    IcuNumberFormatState *st = (IcuNumberFormatState *)icu_internal_handle_get(
        handle, ICU_KIND_NUMBER_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->unumrf_formatDecimalRange == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    int32_t err = ensure_number_range_formatter(api, st);
    if (err != ICU_ERR_OK) {
        return err;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumrf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumrf_formatDecimalRange(
        st->urnf,
        (const char *)start_dec.data, (int32_t)start_dec.len,
        (const char *)end_dec.data, (int32_t)end_dec.len,
        res, &ec);
    err = ICU_ERR_INVALID_ARG;
    if (ICU_U_SUCCESS(ec)) {
        const void *fv = api->unumrf_resultAsValue(res, &ec);
        if (ICU_U_SUCCESS(ec) && fv != NULL) {
            err = collect_fmtval_parts(
                api, fv, 0,
                classify_decimal_special(start_dec),
                classify_decimal_special(end_dec),
                dst, out_text_len, parts_dst, out_parts_len);
        }
    }
    api->unumrf_closeResult(res);
    return err;
}

// ============================================================================
// 4. DateTimeFormat & TimeZone (udat_*, udatpg_*, udtitvfmt_*, ucal_*) exports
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

    UChar  *saved_skel = NULL;
    int32_t saved_slen = 0;
    void   *fmt        = NULL;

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
            UChar *best = (UChar *)malloc(256 * sizeof(UChar));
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
            if (ICU_U_FAILURE(ec) || req <= 0) {
                free(in_u16);
                free(best);
                free(tz_u16);
                return ICU_ERR_INTERNAL;
            }
            saved_skel = in_u16;
            saved_slen = in_len;
            pat_u16    = best;
            pat_len    = req;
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
        if (ICU_U_FAILURE(ec) || fmt == NULL) {
            free(saved_skel);
            free(tz_u16);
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
        if (ICU_U_FAILURE(ec) || fmt == NULL) {
            free(tz_u16);
            return ICU_ERR_INTERNAL;
        }
    }

    IcuDateTimeState *st = (IcuDateTimeState *)calloc(1, sizeof(IcuDateTimeState));
    if (st == NULL) {
        api->udat_close(fmt);
        free(saved_skel);
        free(tz_u16);
        return ICU_ERR_INTERNAL;
    }
    st->udat     = fmt;
    st->tz_u16   = tz_u16;
    st->tz_len   = tz_len;
    st->skel_u16 = saved_skel;
    st->skel_len = saved_slen;
    memcpy(st->locale, loc, sizeof(st->locale));

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_DATETIME_FORMAT, st);
    if (h == 0u) {
        api->udat_close(fmt);
        free(saved_skel);
        free(tz_u16);
        free(st);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_datetime_close(uint32_t handle) {
    const IcuApi     *api = icu_internal_api();
    IcuDateTimeState *st  = (IcuDateTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_DATETIME_FORMAT);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_DATETIME_FORMAT);
    if (st->udtitv != NULL && api->udtitvfmt_close != NULL) {
        api->udtitvfmt_close(st->udtitv);
    }
    if (st->udat != NULL && api->udat_close != NULL) {
        api->udat_close(st->udat);
    }
    free(st->tz_u16);
    free(st->skel_u16);
    free(st);
}

int32_t icu_bridge_datetime_format(
    uint32_t handle, double epoch_ms, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi     *api = icu_internal_api();
    IcuDateTimeState *st  = (IcuDateTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_DATETIME_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    UChar      stack_u16[128];
    UChar     *u16 = stack_u16;
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = api->udat_format(st->udat, epoch_ms, u16, 128, NULL, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = api->udat_format(st->udat, epoch_ms, u16, req + 1, NULL, &ec);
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

int32_t icu_bridge_datetime_format_to_parts(
    uint32_t         handle,
    double           epoch_ms,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi     *api = icu_internal_api();
    IcuDateTimeState *st  = (IcuDateTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_DATETIME_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->udat_formatForFields == NULL || api->ufieldpositer_open == NULL ||
        api->ufieldpositer_next == NULL || api->ufieldpositer_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *fpi = api->ufieldpositer_open(&ec);
    if (ICU_U_FAILURE(ec) || fpi == NULL) {
        return ICU_ERR_INTERNAL;
    }

    UChar  stack_u16[128];
    UChar *u16 = stack_u16;
    ec         = ICU_U_ZERO_ERROR;
    int32_t req = api->udat_formatForFields(st->udat, epoch_ms, u16, 128, fpi, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
        if (u16 == NULL) {
            api->ufieldpositer_close(fpi);
            return ICU_ERR_INTERNAL;
        }
        ec  = ICU_U_ZERO_ERROR;
        req = api->udat_formatForFields(st->udat, epoch_ms, u16, req + 1, fpi, &ec);
    }
    if (ICU_U_FAILURE(ec) || req < 0) {
        api->ufieldpositer_close(fpi);
        if (u16 != stack_u16) {
            free(u16);
        }
        return ICU_ERR_INTERNAL;
    }

    RawSpan  stack_spans[64];
    RawSpan *spans = stack_spans;
    size_t   cap   = 64;
    size_t   cnt   = 0;
    for (;;) {
        int32_t bg  = 0;
        int32_t en  = 0;
        int32_t fld = api->ufieldpositer_next(fpi, &bg, &en);
        if (fld < 0) {
            break;
        }
        if (cnt == cap) {
            size_t   next_cap = cap * 2u;
            RawSpan *grown    = (RawSpan *)malloc(next_cap * sizeof(RawSpan));
            if (grown == NULL) {
                api->ufieldpositer_close(fpi);
                if (spans != stack_spans) {
                    free(spans);
                }
                if (u16 != stack_u16) {
                    free(u16);
                }
                return ICU_ERR_INTERNAL;
            }
            memcpy(grown, spans, cnt * sizeof(RawSpan));
            if (spans != stack_spans) {
                free(spans);
            }
            spans = grown;
            cap   = next_cap;
        }
        spans[cnt].category = ICU_UFIELD_CATEGORY_DATE;
        spans[cnt].field    = fld;
        spans[cnt].start    = bg;
        spans[cnt].end      = en;
        cnt++;
    }
    api->ufieldpositer_close(fpi);

    int32_t err = emit_normalized_parts(
        u16, req, spans, cnt, 1, 0, 0, dst, out_text_len, parts_dst, out_parts_len);
    if (spans != stack_spans) {
        free(spans);
    }
    if (u16 != stack_u16) {
        free(u16);
    }
    return err;
}

static int32_t ensure_datetime_interval_fmt(const IcuApi *api, IcuDateTimeState *st) {
    if (st->udtitv != NULL) {
        return ICU_ERR_OK;
    }
    if (api->udtitvfmt_open == NULL || api->udtitvfmt_openResult == NULL ||
        api->udtitvfmt_closeResult == NULL || api->udtitvfmt_formatToResult == NULL ||
        api->udtitvfmt_resultAsValue == NULL || api->ufmtval_getString == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    if (st->skel_u16 == NULL) {
        if (api->udat_toPattern == NULL || api->udatpg_getSkeleton == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        UChar      pat[256];
        UErrorCode ec = ICU_U_ZERO_ERROR;
        int32_t    pn = api->udat_toPattern(st->udat, 0, pat, 256, &ec);
        if (ICU_U_FAILURE(ec) || pn <= 0) {
            return ICU_ERR_INTERNAL;
        }
        UChar *sk = (UChar *)malloc(256 * sizeof(UChar));
        if (sk == NULL) {
            return ICU_ERR_INTERNAL;
        }
        ec = ICU_U_ZERO_ERROR;
        int32_t sn = api->udatpg_getSkeleton(NULL, pat, pn, sk, 256, &ec);
        if (ICU_U_FAILURE(ec) || sn <= 0) {
            free(sk);
            return ICU_ERR_INTERNAL;
        }
        st->skel_u16 = sk;
        st->skel_len = sn;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *iv = api->udtitvfmt_open(
        st->locale,
        st->skel_u16,
        st->skel_len,
        st->tz_u16,
        st->tz_len > 0 ? st->tz_len : -1,
        &ec);
    if (ICU_U_FAILURE(ec) || iv == NULL) {
        return ICU_ERR_INTERNAL;
    }
    st->udtitv = iv;
    return ICU_ERR_OK;
}

int32_t icu_bridge_datetime_format_range(
    uint32_t handle, double start_ms, double end_ms, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi     *api = icu_internal_api();
    IcuDateTimeState *st  = (IcuDateTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_DATETIME_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    int32_t err = ensure_datetime_interval_fmt(api, st);
    if (err != ICU_ERR_OK) {
        return err;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->udtitvfmt_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->udtitvfmt_formatToResult(st->udtitv, start_ms, end_ms, res, &ec);
    if (ICU_U_FAILURE(ec)) {
        api->udtitvfmt_closeResult(res);
        return ICU_ERR_INTERNAL;
    }
    const void *fv = api->udtitvfmt_resultAsValue(res, &ec);
    if (ICU_U_FAILURE(ec) || fv == NULL) {
        api->udtitvfmt_closeResult(res);
        return ICU_ERR_INTERNAL;
    }
    int32_t      u16_len = 0;
    const UChar *u16     = api->ufmtval_getString(fv, &u16_len, &ec);
    err = (ICU_U_FAILURE(ec) || u16_len < 0)
        ? ICU_ERR_INTERNAL
        : icu_internal_u16_to_utf8_dst(u16, u16_len, dst, out_len);
    api->udtitvfmt_closeResult(res);
    return err;
}

int32_t icu_bridge_datetime_format_range_to_parts(
    uint32_t         handle,
    double           start_ms,
    double           end_ms,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi     *api = icu_internal_api();
    IcuDateTimeState *st  = (IcuDateTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_DATETIME_FORMAT);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    int32_t err = ensure_datetime_interval_fmt(api, st);
    if (err != ICU_ERR_OK) {
        return err;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->udtitvfmt_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->udtitvfmt_formatToResult(st->udtitv, start_ms, end_ms, res, &ec);
    err = ICU_ERR_INTERNAL;
    if (ICU_U_SUCCESS(ec)) {
        const void *fv = api->udtitvfmt_resultAsValue(res, &ec);
        if (ICU_U_SUCCESS(ec) && fv != NULL) {
            err = collect_fmtval_parts(
                api, fv, 1, 0, 0, dst, out_text_len, parts_dst, out_parts_len);
        }
    }
    api->udtitvfmt_closeResult(res);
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

static int32_t plural_keyword_to_code(const UChar *kw, int32_t n) {
    if (n <= 0 || n >= 16) {
        return 5;
    }
    char ascii[16];
    for (int32_t i = 0; i < n; i++) {
        ascii[i] = (char)(kw[i] & 0x7Fu);
    }
    ascii[n] = '\0';
    if (strcmp(ascii, "zero") == 0) {
        return 0;
    }
    if (strcmp(ascii, "one") == 0) {
        return 1;
    }
    if (strcmp(ascii, "two") == 0) {
        return 2;
    }
    if (strcmp(ascii, "few") == 0) {
        return 3;
    }
    if (strcmp(ascii, "many") == 0) {
        return 4;
    }
    return 5;
}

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

    IcuPluralRulesState *st =
        (IcuPluralRulesState *)calloc(1, sizeof(IcuPluralRulesState));
    if (st == NULL) {
        api->uplrules_close(pr);
        return ICU_ERR_INTERNAL;
    }
    st->pr         = pr;
    st->is_ordinal = is_ordinal ? 1 : 0;
    memcpy(st->locale, loc, sizeof(st->locale));

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_PLURAL_RULES, st);
    if (h == 0u) {
        api->uplrules_close(pr);
        free(st);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_plural_rules_close(uint32_t handle) {
    const IcuApi        *api = icu_internal_api();
    IcuPluralRulesState *st  = (IcuPluralRulesState *)icu_internal_handle_get(
        handle, ICU_KIND_PLURAL_RULES);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_PLURAL_RULES);
    if (st->pr != NULL && api->uplrules_close != NULL) {
        api->uplrules_close(st->pr);
    }
    free(st);
}

int32_t icu_bridge_plural_rules_select(
    uint32_t handle, double value, int32_t *out_category) {
    const IcuApi *api = icu_internal_api();
    if (out_category == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_category = 5;
    IcuPluralRulesState *st = (IcuPluralRulesState *)icu_internal_handle_get(
        handle, ICU_KIND_PLURAL_RULES);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    UChar      kw[16];
    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = api->uplrules_select(st->pr, value, kw, 16, &ec);
    if (ICU_U_FAILURE(ec) || n <= 0 || n >= 16) {
        return ICU_ERR_INTERNAL;
    }
    *out_category = plural_keyword_to_code(kw, n);
    return ICU_ERR_OK;
}

int32_t icu_bridge_plural_rules_categories(
    uint32_t handle, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (out_len == NULL || !icu_internal_bytes_rw_valid(dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = 0;
    IcuPluralRulesState *st = (IcuPluralRulesState *)icu_internal_handle_get(
        handle, ICU_KIND_PLURAL_RULES);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->uplrules_getKeywords == NULL || api->uenum_next == NULL ||
        api->uenum_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *en = api->uplrules_getKeywords(st->pr, &ec);
    if (ICU_U_FAILURE(ec) || en == NULL) {
        return ICU_ERR_INTERNAL;
    }
    // Emit in canonical ECMA-402 / CLDR order: zero, one, two, few, many, other.
    static const char *const k_names[6] = {
        "zero", "one", "two", "few", "many", "other"
    };
    int present[6] = {0, 0, 0, 0, 0, 0};
    for (;;) {
        int32_t     len = 0;
        const char *s   = api->uenum_next(en, &len, &ec);
        if (ICU_U_FAILURE(ec) || s == NULL) {
            break;
        }
        for (int i = 0; i < 6; i++) {
            if (strcmp(s, k_names[i]) == 0) {
                present[i] = 1;
                break;
            }
        }
    }
    api->uenum_close(en);

    char   buf[64];
    size_t pos = 0;
    for (int i = 0; i < 6; i++) {
        if (!present[i]) {
            continue;
        }
        if (pos > 0) {
            buf[pos++] = '\n';
        }
        size_t n = strlen(k_names[i]);
        memcpy(buf + pos, k_names[i], n);
        pos += n;
    }
    return icu_internal_copy_utf8(buf, (int64_t)pos, dst, out_len);
}

int32_t icu_bridge_plural_rules_select_formatted(
    uint32_t pr_handle, uint32_t nf_handle, double value, int32_t *out_category) {
    const IcuApi *api = icu_internal_api();
    if (out_category == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_category = 5;
    IcuPluralRulesState *pr_st = (IcuPluralRulesState *)icu_internal_handle_get(
        pr_handle, ICU_KIND_PLURAL_RULES);
    IcuNumberFormatState *nf_st = (IcuNumberFormatState *)icu_internal_handle_get(
        nf_handle, ICU_KIND_NUMBER_FORMAT);
    if (pr_st == NULL || nf_st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->uplrules_selectFormatted == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatDouble(nf_st->ufmt, value, res, &ec);
    if (ICU_U_FAILURE(ec)) {
        api->unumf_closeResult(res);
        return ICU_ERR_INTERNAL;
    }
    UChar   kw[16];
    int32_t n = api->uplrules_selectFormatted(pr_st->pr, res, kw, 16, &ec);
    api->unumf_closeResult(res);
    if (ICU_U_FAILURE(ec) || n <= 0 || n >= 16) {
        return ICU_ERR_INTERNAL;
    }
    *out_category = plural_keyword_to_code(kw, n);
    return ICU_ERR_OK;
}

int32_t icu_bridge_plural_rules_select_formatted_decimal(
    uint32_t pr_handle, uint32_t nf_handle, IcuBytesRo dec, int32_t *out_category) {
    const IcuApi *api = icu_internal_api();
    if (out_category == NULL || !is_valid_ascii_decimal(dec)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_category = 5;
    IcuPluralRulesState *pr_st = (IcuPluralRulesState *)icu_internal_handle_get(
        pr_handle, ICU_KIND_PLURAL_RULES);
    IcuNumberFormatState *nf_st = (IcuNumberFormatState *)icu_internal_handle_get(
        nf_handle, ICU_KIND_NUMBER_FORMAT);
    if (pr_st == NULL || nf_st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->uplrules_selectFormatted == NULL || api->unumf_formatDecimal == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->unumf_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    api->unumf_formatDecimal(nf_st->ufmt, (const char *)dec.data, (int32_t)dec.len, res, &ec);
    if (ICU_U_FAILURE(ec)) {
        api->unumf_closeResult(res);
        return ICU_ERR_INVALID_ARG;
    }
    UChar   kw[16];
    int32_t n = api->uplrules_selectFormatted(pr_st->pr, res, kw, 16, &ec);
    api->unumf_closeResult(res);
    if (ICU_U_FAILURE(ec) || n <= 0 || n >= 16) {
        return ICU_ERR_INTERNAL;
    }
    *out_category = plural_keyword_to_code(kw, n);
    return ICU_ERR_OK;
}

static int locale_lang_is(const char *loc, const char *lang) {
    size_t n = strlen(lang);
    if (strncmp(loc, lang, n) != 0) {
        return 0;
    }
    return loc[n] == '\0' || loc[n] == '_' || loc[n] == '-' || loc[n] == '@';
}

// Quirk(ICU<73): Windows ICU 72.1 lacks uplrules_selectForRange, requiring CLDR pluralRanges fallback.
// Cost: range plurals such as 0-1 items return the wrong category on Windows.
static int32_t cldr_plural_range_fallback(
    const char *loc, int32_t start_cat, int32_t end_cat) {
    // Languages where (other, one) -> other per CLDR pluralRanges.xml:
    if (start_cat == 5 && end_cat == 1) {
        if (locale_lang_is(loc, "en") || locale_lang_is(loc, "fr") ||
            locale_lang_is(loc, "es") || locale_lang_is(loc, "pt") ||
            locale_lang_is(loc, "it") || locale_lang_is(loc, "nl") ||
            locale_lang_is(loc, "sv") || locale_lang_is(loc, "da") ||
            locale_lang_is(loc, "nb") || locale_lang_is(loc, "no") ||
            locale_lang_is(loc, "fi") || locale_lang_is(loc, "ca") ||
            locale_lang_is(loc, "el") || locale_lang_is(loc, "hu") ||
            locale_lang_is(loc, "tr") || locale_lang_is(loc, "he") ||
            locale_lang_is(loc, "iw") || locale_lang_is(loc, "fa")) {
            return 5; // other
        }
    }
    // Arabic: (one, two) -> other, (other, one/two) -> other
    if (locale_lang_is(loc, "ar") && end_cat <= 2 && start_cat != end_cat) {
        return 5;
    }
    return end_cat;
}

int32_t icu_bridge_plural_rules_select_range(
    uint32_t pr_handle, uint32_t nf_handle, double start, double end, int32_t *out_category) {
    const IcuApi *api = icu_internal_api();
    if (out_category == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_category = 5;
    IcuPluralRulesState *pr_st = (IcuPluralRulesState *)icu_internal_handle_get(
        pr_handle, ICU_KIND_PLURAL_RULES);
    if (pr_st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    IcuNumberFormatState *nf_st = NULL;
    if (nf_handle != 0u) {
        nf_st = (IcuNumberFormatState *)icu_internal_handle_get(
            nf_handle, ICU_KIND_NUMBER_FORMAT);
        if (nf_st == NULL) {
            return ICU_ERR_INVALID_HANDLE;
        }
    }

    // Fast native path when ICU 73+ exports uplrules_selectForRange.
    if (api->uplrules_selectForRange != NULL && nf_st != NULL &&
        api->unumrf_formatDoubleRange != NULL &&
        ensure_number_range_formatter(api, nf_st) == ICU_ERR_OK) {
        UErrorCode ec  = ICU_U_ZERO_ERROR;
        void      *res = api->unumrf_openResult(&ec);
        if (ICU_U_SUCCESS(ec) && res != NULL) {
            api->unumrf_formatDoubleRange(nf_st->urnf, start, end, res, &ec);
            if (ICU_U_SUCCESS(ec)) {
                UChar   kw[16];
                int32_t n = api->uplrules_selectForRange(pr_st->pr, res, kw, 16, &ec);
                if (ICU_U_SUCCESS(ec) && n > 0 && n < 16) {
                    api->unumrf_closeResult(res);
                    *out_category = plural_keyword_to_code(kw, n);
                    return ICU_ERR_OK;
                }
            }
            api->unumrf_closeResult(res);
        }
    }

    // Fallback: evaluate start and end categories and combine via CLDR pluralRanges.
    int32_t c_start = 5;
    int32_t c_end   = 5;
    int32_t e1      = nf_st != NULL
        ? icu_bridge_plural_rules_select_formatted(pr_handle, nf_handle, start, &c_start)
        : icu_bridge_plural_rules_select(pr_handle, start, &c_start);
    if (e1 != ICU_ERR_OK) {
        return e1;
    }
    int32_t e2 = nf_st != NULL
        ? icu_bridge_plural_rules_select_formatted(pr_handle, nf_handle, end, &c_end)
        : icu_bridge_plural_rules_select(pr_handle, end, &c_end);
    if (e2 != ICU_ERR_OK) {
        return e2;
    }
    *out_category = cldr_plural_range_fallback(pr_st->locale, c_start, c_end);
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

int32_t icu_bridge_relative_time_format_to_parts(
    uint32_t         handle,
    double           value,
    int32_t          unit,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi *api = icu_internal_api();
    if (unit < 0 || unit > 7) {
        return ICU_ERR_INVALID_ARG;
    }
    IcuRelativeTimeState *st = (IcuRelativeTimeState *)icu_internal_handle_get(
        handle, ICU_KIND_RELATIVE_TIME);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    Fn_ureldatefmt_formatToResult fn = st->numeric_mode == 1
        ? api->ureldatefmt_formatToResult
        : api->ureldatefmt_formatNumericToResult;
    if (fn == NULL || api->ureldatefmt_openResult == NULL ||
        api->ureldatefmt_closeResult == NULL || api->ureldatefmt_resultAsValue == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->ureldatefmt_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        return ICU_ERR_INTERNAL;
    }
    ec = ICU_U_ZERO_ERROR;
    fn(st->rf, value, unit, res, &ec);
    int32_t err = ICU_ERR_INTERNAL;
    if (ICU_U_SUCCESS(ec)) {
        const void *fv = api->ureldatefmt_resultAsValue(res, &ec);
        if (ICU_U_SUCCESS(ec) && fv != NULL) {
            int sp = classify_f64_special(value);
            err    = collect_fmtval_parts(
                api, fv, 2, sp, sp, dst, out_text_len, parts_dst, out_parts_len);
        }
    }
    api->ureldatefmt_closeResult(res);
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

static int32_t unpack_list_items_u16(
    IcuBytesRo packed_items,
    IcuI64sRo  item_lengths,
    UChar   ***out_ptrs,
    int32_t  **out_lens) {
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
            for (size_t j = 0; j < count; j++) {
                free(ptrs[j]);
            }
            free(ptrs);
            free(lens);
            return err;
        }
    }
    *out_ptrs = ptrs;
    *out_lens = lens;
    return ICU_ERR_OK;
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

    UChar  **ptrs = NULL;
    int32_t *lens = NULL;
    int32_t  err  = unpack_list_items_u16(packed_items, item_lengths, &ptrs, &lens);
    if (err != ICU_ERR_OK) {
        return err;
    }
    size_t count = (size_t)item_lengths.len;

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
    for (size_t i = 0; i < count; i++) {
        free(ptrs[i]);
    }
    free(ptrs);
    free(lens);
    return err;
}

int32_t icu_bridge_list_format_packed_to_parts(
    uint32_t         handle,
    IcuBytesRo       packed_items,
    IcuI64sRo        item_lengths,
    IcuBytesRw       dst,
    int64_t         *out_text_len,
    IcuFormatPartsRw parts_dst,
    int64_t         *out_parts_len) {
    const IcuApi *api = icu_internal_api();
    if (out_text_len == NULL || out_parts_len == NULL ||
        !icu_internal_bytes_ro_valid(packed_items) ||
        !icu_internal_i64s_ro_valid(item_lengths) ||
        !icu_internal_bytes_rw_valid(dst) ||
        !icu_internal_parts_rw_valid(parts_dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_text_len  = 0;
    *out_parts_len = 0;

    void *lf = icu_internal_handle_get(handle, ICU_KIND_LIST_FORMAT);
    if (lf == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (api->ulistfmt_openResult == NULL || api->ulistfmt_closeResult == NULL ||
        api->ulistfmt_formatStringsToResult == NULL ||
        api->ulistfmt_resultAsValue == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (item_lengths.len < 0 || item_lengths.len > ICU_MAX_LIST_ITEMS) {
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    if (item_lengths.len == 0) {
        return ICU_ERR_OK;
    }

    UChar  **ptrs = NULL;
    int32_t *lens = NULL;
    int32_t  err  = unpack_list_items_u16(packed_items, item_lengths, &ptrs, &lens);
    if (err != ICU_ERR_OK) {
        return err;
    }
    size_t count = (size_t)item_lengths.len;

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *res = api->ulistfmt_openResult(&ec);
    if (ICU_U_FAILURE(ec) || res == NULL) {
        err = ICU_ERR_INTERNAL;
    } else {
        ec = ICU_U_ZERO_ERROR;
        api->ulistfmt_formatStringsToResult(
            lf, (const UChar *const *)ptrs, lens, (int32_t)count, res, &ec);
        err = ICU_ERR_INTERNAL;
        if (ICU_U_SUCCESS(ec)) {
            const void *fv = api->ulistfmt_resultAsValue(res, &ec);
            if (ICU_U_SUCCESS(ec) && fv != NULL) {
                err = collect_fmtval_parts(
                    api, fv, 3, 0, 0, dst, out_text_len, parts_dst, out_parts_len);
            }
        }
        api->ulistfmt_closeResult(res);
    }

    for (size_t i = 0; i < count; i++) {
        free(ptrs[i]);
    }
    free(ptrs);
    free(lens);
    return err;
}

// ============================================================================
// 8. DisplayNames (uldn_*, ucurr_getName, udatpg_getFieldDisplayName) exports
// ============================================================================

int32_t icu_bridge_display_names_open_ext(
    IcuBytesRo locale,
    int32_t    style,
    int32_t    language_display,
    int32_t    fallback_none,
    uint32_t  *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->uldn_close == NULL ||
        (api->uldn_openForContext == NULL && api->uldn_open == NULL)) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (style < 0 || style > 2 ||
        (language_display != 0 && language_display != 1) ||
        (fallback_none != 0 && fallback_none != 1)) {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    void      *ldn = NULL;
    if (api->uldn_openForContext != NULL) {
        int32_t ctx[3];
        ctx[0] = language_display == 1 ? ICU_UDISPCTX_STANDARD_NAMES
                                       : ICU_UDISPCTX_DIALECT_NAMES;
        ctx[1] = style == 0 ? ICU_UDISPCTX_LENGTH_FULL : ICU_UDISPCTX_LENGTH_SHORT;
        ctx[2] = fallback_none ? ICU_UDISPCTX_NO_SUBSTITUTE : ICU_UDISPCTX_SUBSTITUTE;
        ldn    = api->uldn_openForContext(loc, ctx, 3, &ec);
    } else {
        ldn = api->uldn_open(
            loc,
            language_display == 1 ? ICU_ULDN_STANDARD_NAMES : ICU_ULDN_DIALECT_NAMES,
            &ec);
    }
    if (ICU_U_FAILURE(ec) || ldn == NULL) {
        return ICU_ERR_INTERNAL;
    }

    IcuDisplayNamesState *st =
        (IcuDisplayNamesState *)calloc(1, sizeof(IcuDisplayNamesState));
    if (st == NULL) {
        api->uldn_close(ldn);
        return ICU_ERR_INTERNAL;
    }
    st->ldn              = ldn;
    st->style            = style;
    st->language_display = language_display;
    st->fallback_none    = fallback_none;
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

int32_t icu_bridge_display_names_open(
    IcuBytesRo locale, int32_t style, uint32_t *out_handle) {
    return icu_bridge_display_names_open_ext(locale, style, 0, 0, out_handle);
}

void icu_bridge_display_names_close(uint32_t handle) {
    const IcuApi         *api = icu_internal_api();
    IcuDisplayNamesState *st  = (IcuDisplayNamesState *)icu_internal_handle_get(
        handle, ICU_KIND_DISPLAY_NAMES);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_DISPLAY_NAMES);
    if (st->dtpg != NULL && api->udatpg_close != NULL) {
        api->udatpg_close(st->dtpg);
    }
    if (st->ldn != NULL && api->uldn_close != NULL) {
        api->uldn_close(st->ldn);
    }
    free(st);
}

static int map_ecma_datetime_field(const char *code) {
    if (strcmp(code, "era") == 0) {
        return 0;
    }
    if (strcmp(code, "year") == 0) {
        return 1;
    }
    if (strcmp(code, "quarter") == 0) {
        return 2;
    }
    if (strcmp(code, "month") == 0) {
        return 3;
    }
    if (strcmp(code, "weekOfYear") == 0) {
        return 4;
    }
    if (strcmp(code, "weekday") == 0) {
        return 6;
    }
    if (strcmp(code, "day") == 0) {
        return 9;
    }
    if (strcmp(code, "dayPeriod") == 0) {
        return 10;
    }
    if (strcmp(code, "hour") == 0) {
        return 11;
    }
    if (strcmp(code, "minute") == 0) {
        return 12;
    }
    if (strcmp(code, "second") == 0) {
        return 13;
    }
    if (strcmp(code, "timeZoneName") == 0) {
        return 15;
    }
    return -1;
}

static int u16_equals_ascii_ci(const UChar *u16, int32_t u16_len, const char *ascii) {
    size_t n = strlen(ascii);
    if ((size_t)u16_len != n) {
        return 0;
    }
    for (size_t i = 0; i < n; i++) {
        UChar   a = u16[i];
        uint8_t b = (uint8_t)ascii[i];
        if (a >= 'A' && a <= 'Z') {
            a = (UChar)(a - 'A' + 'a');
        }
        if (b >= 'A' && b <= 'Z') {
            b = (uint8_t)(b - 'A' + 'a');
        }
        if (a != (UChar)b) {
            return 0;
        }
    }
    return 1;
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

    // kind: 0=Language, 1=Region, 2=Script, 3=Currency, 4=Locale, 5=Calendar, 6=DateTimeField
    if (kind == 3) {
        if (api->ucurr_getName == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        if (code.len != 3) {
            return ICU_ERR_INVALID_ARG;
        }
        UChar curr_u16[4];
        char  curr_cstr[4];
        for (int i = 0; i < 3; i++) {
            uint8_t c = code.data[i];
            if (!is_ascii_alpha(c)) {
                return ICU_ERR_INVALID_ARG;
            }
            uint8_t up  = (uint8_t)(is_ascii_upper_alpha(c) ? c : (c - 'a' + 'A'));
            curr_u16[i] = (UChar)up;
            curr_cstr[i] = (char)up;
        }
        curr_u16[3]  = 0;
        curr_cstr[3] = '\0';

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
        if (st->fallback_none && u16_equals_ascii_ci(res, res_len, curr_cstr)) {
            // Confirm via LONG_NAME that ICU has no localized display name for this code.
            UBool        ic2  = 0;
            int32_t      len2 = 0;
            UErrorCode   ec2  = ICU_U_ZERO_ERROR;
            const UChar *r2   = api->ucurr_getName(
                curr_u16, st->locale, ICU_UCURR_LONG_NAME, &ic2, &len2, &ec2);
            if (r2 == NULL || ICU_U_FAILURE(ec2) ||
                u16_equals_ascii_ci(r2, len2, curr_cstr)) {
                *out_len = 0;
                return ICU_ERR_OK;
            }
        }
        return icu_internal_u16_to_utf8_dst(res, res_len, dst, out_len);
    }

    char code_cstr[64];
    int  has_sep = 0;
    for (int64_t i = 0; i < code.len; i++) {
        uint8_t c = code.data[i];
        if (c == 0 || c > 0x7Fu) {
            return ICU_ERR_INVALID_ARG;
        }
        if (c == '-' || c == '_') {
            has_sep = 1;
        }
        code_cstr[i] = (char)c;
    }
    code_cstr[code.len] = '\0';

    if (kind == 6) {
        int fld = map_ecma_datetime_field(code_cstr);
        if (fld < 0) {
            return ICU_ERR_INVALID_ARG;
        }
        if (api->udatpg_open == NULL || api->udatpg_getFieldDisplayName == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        if (st->dtpg == NULL) {
            UErrorCode ec = ICU_U_ZERO_ERROR;
            st->dtpg      = api->udatpg_open(st->locale, &ec);
            if (ICU_U_FAILURE(ec) || st->dtpg == NULL) {
                st->dtpg = NULL;
                return ICU_ERR_INTERNAL;
            }
        }
        UChar      u16[128];
        UErrorCode ec  = ICU_U_ZERO_ERROR;
        int32_t    req = api->udatpg_getFieldDisplayName(
            st->dtpg, fld, st->style, u16, 128, &ec);
        if (ICU_U_FAILURE(ec) || req < 0) {
            return ICU_ERR_INTERNAL;
        }
        return icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
    }

    UChar      stack_u16[128];
    UChar     *u16 = stack_u16;
    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = 0;

    if (kind == 5) {
        if (api->uldn_keyValueDisplayName == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        const char *cal_val = code_cstr;
        if (api->uloc_toLegacyType != NULL) {
            const char *m = api->uloc_toLegacyType("ca", code_cstr);
            if (m != NULL && m[0] != '\0') {
                cal_val = m;
            }
        }
        req = api->uldn_keyValueDisplayName(st->ldn, "calendar", cal_val, u16, 128, &ec);
        if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
            u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
            if (u16 == NULL) {
                return ICU_ERR_INTERNAL;
            }
            ec  = ICU_U_ZERO_ERROR;
            req = api->uldn_keyValueDisplayName(st->ldn, "calendar", cal_val, u16, req + 1, &ec);
        }
    } else {
        Fn_uldn_name fn = NULL;
        if (kind == 0) {
            fn = has_sep ? api->uldn_localeDisplayName : api->uldn_languageDisplayName;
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
        req = fn(st->ldn, code_cstr, u16, 128, &ec);
        if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
            u16 = (UChar *)malloc((size_t)(req + 1) * sizeof(UChar));
            if (u16 == NULL) {
                return ICU_ERR_INTERNAL;
            }
            ec  = ICU_U_ZERO_ERROR;
            req = fn(st->ldn, code_cstr, u16, req + 1, &ec);
        }
    }

    if (ICU_U_FAILURE(ec) || req < 0) {
        if (u16 != stack_u16) {
            free(u16);
        }
        // Quirk(ICU): UDISPCTX_NO_SUBSTITUTE returns U_ILLEGAL_ARGUMENT_ERROR (1) for missing names.
        // Cost: fallback "none" queries fail with Internal instead of returning empty output.
        if (st->fallback_none && ec == 1) {
            *out_len = 0;
            return ICU_ERR_OK;
        }
        return ICU_ERR_INTERNAL;
    }

    if (st->fallback_none && (req == 0 || u16_equals_ascii_ci(u16, req, code_cstr))) {
        if (u16 != stack_u16) {
            free(u16);
        }
        *out_len = 0;
        return ICU_ERR_OK;
    }

    int32_t err = icu_internal_u16_to_utf8_dst(u16, req, dst, out_len);
    if (u16 != stack_u16) {
        free(u16);
    }
    return err;
}
