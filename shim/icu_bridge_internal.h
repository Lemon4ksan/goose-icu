// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// shim/icu_bridge_internal.h - Shared ABI types, pinned ICU C API types and
// enum constants (zero link-time ICU headers), dynamic function dispatch table,
// generational handle pool, and UTF-8/UTF-16 conversion helpers for goose-icu.

#ifndef GOOSE_ICU_BRIDGE_INTERNAL_H
#define GOOSE_ICU_BRIDGE_INTERNAL_H

#ifndef _WIN32
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
typedef HMODULE IcuLibHandle;
#else
#include <dlfcn.h>
#include <stdatomic.h>
typedef void *IcuLibHandle;
#endif

// ============================================================================
// Goose <-> C ABI slice structs
// ============================================================================

typedef struct {
    const uint8_t *data;
    int64_t        len;
} IcuBytesRo;

typedef struct {
    uint8_t *data;
    int64_t  len;
} IcuBytesRw;

typedef struct {
    const int64_t *data;
    int64_t        len;
} IcuI64sRo;

typedef struct {
    uint8_t  kind;
    uint8_t  source;
    uint16_t pad;
    uint32_t start;
    uint32_t end;
} IcuFormatPart;

typedef struct {
    IcuFormatPart *data;
    int64_t        len;
} IcuFormatPartsRw;

// ============================================================================
// Shared error codes and hard safety caps (mirrored in icu/types.goose)
// ============================================================================

enum {
    ICU_ERR_OK               = 0,
    ICU_ERR_UNAVAILABLE      = 1,
    ICU_ERR_INVALID_ARG      = 2,
    ICU_ERR_INVALID_HANDLE   = 3,
    ICU_ERR_BUFFER_TOO_SMALL = 4,
    ICU_ERR_LIMIT_EXCEEDED   = 5,
    ICU_ERR_INTERNAL         = 6
};

enum {
    ICU_MAX_HANDLES      = 2048,
    ICU_MAX_LOCALE_BYTES = 256,
    ICU_MAX_TEXT_BYTES   = 16 * 1024 * 1024,
    ICU_MAX_LIST_ITEMS   = 1024
};

enum {
    ICU_KIND_NONE            = 0,
    ICU_KIND_COLLATOR        = 1,
    ICU_KIND_NUMBER_FORMAT   = 2,
    ICU_KIND_DATETIME_FORMAT = 3,
    ICU_KIND_PLURAL_RULES    = 4,
    ICU_KIND_RELATIVE_TIME   = 5,
    ICU_KIND_LIST_FORMAT     = 6,
    ICU_KIND_DISPLAY_NAMES   = 7,
    ICU_KIND_SEGMENTER       = 8
};

// ============================================================================
// Pinned ICU C ABI types and enum constants (zero SDK headers)
// ============================================================================

typedef uint16_t UChar;
typedef int32_t  UErrorCode;
typedef int8_t   UBool;
typedef double   UDate;
typedef uint8_t  UVersionInfo[4];

#define ICU_U_ZERO_ERROR            0
#define ICU_U_BUFFER_OVERFLOW_ERROR 15
#define ICU_U_SUCCESS(x)            ((x) <= 0)
#define ICU_U_FAILURE(x)            ((x) > 0)

// UColAttribute / UColAttributeValue (unicode/ucol.h)
enum {
    ICU_UCOL_ALTERNATE_HANDLING = 1,
    ICU_UCOL_CASE_FIRST         = 2,
    ICU_UCOL_CASE_LEVEL         = 3,
    ICU_UCOL_NORMALIZATION_MODE = 4,
    ICU_UCOL_STRENGTH           = 5,
    ICU_UCOL_NUMERIC_COLLATION  = 7
};

enum {
    ICU_UCOL_DEFAULT       = -1,
    ICU_UCOL_PRIMARY       = 0,
    ICU_UCOL_SECONDARY     = 1,
    ICU_UCOL_TERTIARY      = 2,
    ICU_UCOL_OFF           = 16,
    ICU_UCOL_ON            = 17,
    ICU_UCOL_SHIFTED       = 20,
    ICU_UCOL_NON_IGNORABLE = 21,
    ICU_UCOL_LOWER_FIRST   = 24,
    ICU_UCOL_UPPER_FIRST   = 25
};

// UDateFormatStyle (unicode/udat.h)
enum {
    ICU_UDAT_FULL    = 0,
    ICU_UDAT_LONG    = 1,
    ICU_UDAT_MEDIUM  = 2,
    ICU_UDAT_SHORT   = 3,
    ICU_UDAT_NONE    = -1,
    ICU_UDAT_PATTERN = -2
};

// UCalendarDateFields (unicode/ucal.h)
enum {
    ICU_UCAL_DEFAULT     = 0,
    ICU_UCAL_ZONE_OFFSET = 15,
    ICU_UCAL_DST_OFFSET  = 16
};

// UPluralType (unicode/upluralrules.h)
enum {
    ICU_UPLURAL_CARDINAL = 0,
    ICU_UPLURAL_ORDINAL  = 1
};

// UDateRelativeDateTimeFormatterStyle / UDisplayContext (unicode/ureldatefmt.h)
enum {
    ICU_UDAT_STYLE_LONG               = 0,
    ICU_UDAT_STYLE_SHORT              = 1,
    ICU_UDAT_STYLE_NARROW             = 2,
    ICU_UDISPCTX_CAPITALIZATION_NONE  = 256
};

// UListFormatterType / UListFormatterWidth (unicode/ulistformatter.h)
enum {
    ICU_ULISTFMT_TYPE_AND     = 0,
    ICU_ULISTFMT_TYPE_OR      = 1,
    ICU_ULISTFMT_TYPE_UNITS   = 2,
    ICU_ULISTFMT_WIDTH_WIDE   = 0,
    ICU_ULISTFMT_WIDTH_SHORT  = 1,
    ICU_ULISTFMT_WIDTH_NARROW = 2
};

// UDialectHandling / UDisplayContext / UCurrNameStyle / UCurrCurrencyType
enum {
    ICU_ULDN_STANDARD_NAMES         = 0,
    ICU_ULDN_DIALECT_NAMES          = 1,
    ICU_UDISPCTX_STANDARD_NAMES     = 0,
    ICU_UDISPCTX_DIALECT_NAMES      = 1,
    ICU_UDISPCTX_LENGTH_FULL        = 512,
    ICU_UDISPCTX_LENGTH_SHORT       = 513,
    ICU_UDISPCTX_SUBSTITUTE         = 768,
    ICU_UDISPCTX_NO_SUBSTITUTE      = 769,
    ICU_UCURR_SYMBOL_NAME           = 0,
    ICU_UCURR_LONG_NAME             = 1,
    ICU_UCURR_NARROW_SYMBOL         = 2,
    ICU_UCURR_COMMON                = 1,
    ICU_UCURR_NON_DEPRECATED        = 8,
    ICU_UCAL_ZONE_TYPE_CANONICAL    = 1
};

// UFieldCategory & UFormattedValue constants (unicode/uformattedvalue.h)
enum {
    ICU_UFIELD_CATEGORY_DATE                = 1,
    ICU_UFIELD_CATEGORY_NUMBER              = 2,
    ICU_UFIELD_CATEGORY_LIST                = 3,
    ICU_UFIELD_CATEGORY_RELATIVE_DATETIME   = 4,
    ICU_UFIELD_CATEGORY_DATE_INTERVAL       = 5,
    ICU_UFIELD_CATEGORY_NUMBER_RANGE_SPAN   = 0x1002,
    ICU_UFIELD_CATEGORY_LIST_SPAN           = 0x1003,
    ICU_UFIELD_CATEGORY_DATE_INTERVAL_SPAN  = 0x1005
};

// UNumberRangeCollapse / UNumberRangeIdentityFallback
enum {
    ICU_UNUM_RANGE_COLLAPSE_AUTO                 = 0,
    ICU_UNUM_IDENTITY_FALLBACK_APPROXIMATELY     = 2
};

// Normalized ECMA-402 FormatPart kind & source codes (mirrored in icu/types.goose)
enum {
    ICU_PART_LITERAL            = 0,
    ICU_PART_INTEGER            = 1,
    ICU_PART_FRACTION           = 2,
    ICU_PART_DECIMAL            = 3,
    ICU_PART_GROUP              = 4,
    ICU_PART_PLUS_SIGN          = 5,
    ICU_PART_MINUS_SIGN         = 6,
    ICU_PART_PERCENT_SIGN       = 7,
    ICU_PART_CURRENCY           = 8,
    ICU_PART_EXPONENT_SEPARATOR = 9,
    ICU_PART_EXPONENT_MINUS     = 10,
    ICU_PART_EXPONENT_INTEGER   = 11,
    ICU_PART_COMPACT            = 12,
    ICU_PART_UNIT               = 13,
    ICU_PART_NAN                = 14,
    ICU_PART_INFINITY           = 15,
    ICU_PART_APPROXIMATELY_SIGN = 16,
    ICU_PART_ERA                = 20,
    ICU_PART_YEAR               = 21,
    ICU_PART_MONTH              = 22,
    ICU_PART_DAY                = 23,
    ICU_PART_WEEKDAY            = 24,
    ICU_PART_DAY_PERIOD         = 25,
    ICU_PART_HOUR               = 26,
    ICU_PART_MINUTE             = 27,
    ICU_PART_SECOND             = 28,
    ICU_PART_FRACTIONAL_SECOND  = 29,
    ICU_PART_TIME_ZONE_NAME     = 30,
    ICU_PART_RELATED_YEAR       = 31,
    ICU_PART_YEAR_NAME          = 32,
    ICU_PART_ELEMENT            = 40,

    ICU_PART_SOURCE_SHARED      = 0,
    ICU_PART_SOURCE_START       = 1,
    ICU_PART_SOURCE_END         = 2
};

// UBreakIteratorType / UWordBreak (unicode/ubrk.h)
enum {
    ICU_UBRK_CHARACTER       = 0,
    ICU_UBRK_WORD            = 1,
    ICU_UBRK_LINE            = 2,
    ICU_UBRK_SENTENCE        = 3,
    ICU_UBRK_DONE            = -1,
    ICU_UBRK_WORD_NONE_LIMIT = 100
};

// RegExp Unicode property kinds returned by icu_bridge_regexp_prop_lookup.
enum {
    ICU_RE_PROP_NONE       = 0,
    ICU_RE_PROP_GC_MASK    = 1,
    ICU_RE_PROP_SCRIPT     = 2,
    ICU_RE_PROP_SCRIPT_EXT = 3,
    ICU_RE_PROP_SPECIAL    = 4,
    ICU_RE_PROP_BINARY     = 5,
    ICU_RE_PROP_STRINGS    = 6
};

// RegExp Unicode property match flags for icu_bridge_regexp_prop_match.
enum {
    ICU_RE_MATCH_NEG   = 0x01,
    ICU_RE_MATCH_ICASE = 0x02,
    ICU_RE_MATCH_VMODE = 0x04
};

// ============================================================================
// Dynamic System ICU function pointer table
// ============================================================================

typedef void (*Fn_u_getVersion)(UVersionInfo ver);
typedef void (*Fn_u_versionToString)(const UVersionInfo ver, char *out);
typedef int32_t (*Fn_u_strToUpper)(
    UChar *dest, int32_t destCap, const UChar *src, int32_t srcLen,
    const char *locale, UErrorCode *ec);
typedef int32_t (*Fn_u_strToLower)(
    UChar *dest, int32_t destCap, const UChar *src, int32_t srcLen,
    const char *locale, UErrorCode *ec);

typedef const char *(*Fn_uloc_getDefault)(void);
typedef int32_t (*Fn_uloc_forLanguageTag)(
    const char *langtag, char *localeID, int32_t cap, int32_t *parsedLen, UErrorCode *ec);
typedef int32_t (*Fn_uloc_toLanguageTag)(
    const char *localeID, char *langtag, int32_t cap, UBool strict, UErrorCode *ec);
typedef int32_t (*Fn_uloc_canonicalize)(
    const char *localeID, char *name, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uloc_addLikelySubtags)(
    const char *localeID, char *out, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uloc_minimizeSubtags)(
    const char *localeID, char *out, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uloc_getPart)(
    const char *localeID, char *out, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uloc_getKeywordValue)(
    const char *localeID, const char *keywordName, char *buf, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uloc_setKeywordValue)(
    const char *keywordName, const char *keywordValue, char *buf, int32_t cap, UErrorCode *ec);
typedef const char *(*Fn_uloc_toLegacyKey)(const char *keyword);
typedef const char *(*Fn_uloc_toLegacyType)(const char *keyword, const char *value);
typedef const char *(*Fn_uloc_toUnicodeLocaleKey)(const char *keyword);
typedef const char *(*Fn_uloc_toUnicodeLocaleType)(const char *keyword, const char *value);

typedef const char *(*Fn_uenum_next)(void *en, int32_t *resLen, UErrorCode *ec);
typedef void (*Fn_uenum_close)(void *en);
typedef void *(*Fn_ucal_getKeywordValuesForLocale)(
    const char *key, const char *locale, UBool commonlyUsed, UErrorCode *ec);
typedef void *(*Fn_ucol_getKeywordValues)(const char *keyword, UErrorCode *ec);
typedef void *(*Fn_ucurr_openISOCurrencies)(uint32_t currType, UErrorCode *ec);
typedef void *(*Fn_unumsys_openAvailableNames)(UErrorCode *ec);
typedef void *(*Fn_unumsys_openByName)(const char *name, UErrorCode *ec);
typedef UBool (*Fn_unumsys_isAlgorithmic)(const void *unumsys);
typedef void (*Fn_unumsys_close)(void *unumsys);
typedef void *(*Fn_ucal_openTimeZones)(UErrorCode *ec);
typedef void *(*Fn_ucal_openTimeZoneIDEnumeration)(
    int32_t zoneType, const char *region, const int32_t *rawOffset, UErrorCode *ec);

typedef void *(*Fn_ucol_open)(const char *loc, UErrorCode *ec);
typedef void (*Fn_ucol_close)(void *coll);
typedef void (*Fn_ucol_setAttribute)(
    void *coll, int32_t attr, int32_t val, UErrorCode *ec);
typedef int32_t (*Fn_ucol_strcollUTF8)(
    const void *coll, const char *s1, int32_t len1,
    const char *s2, int32_t len2, UErrorCode *ec);
typedef int32_t (*Fn_ucol_strcoll)(
    const void *coll, const UChar *s1, int32_t len1,
    const UChar *s2, int32_t len2);

typedef void *(*Fn_unumf_openForSkeletonAndLocale)(
    const UChar *skel, int32_t skelLen, const char *locale, UErrorCode *ec);
typedef void *(*Fn_unumf_openResult)(UErrorCode *ec);
typedef void (*Fn_unumf_formatDouble)(
    const void *ufmt, double val, void *ures, UErrorCode *ec);
typedef void (*Fn_unumf_formatInt)(
    const void *ufmt, int64_t val, void *ures, UErrorCode *ec);
typedef void (*Fn_unumf_formatDecimal)(
    const void *ufmt, const char *num, int32_t numLen, void *ures, UErrorCode *ec);
typedef int32_t (*Fn_unumf_resultToString)(
    const void *ures, UChar *buf, int32_t cap, UErrorCode *ec);
typedef const void *(*Fn_unumf_resultAsValue)(const void *ures, UErrorCode *ec);
typedef void (*Fn_unumf_closeResult)(void *ures);
typedef void (*Fn_unumf_close)(void *ufmt);

typedef void *(*Fn_unumrf_open)(
    const UChar *skel, int32_t skelLen, int32_t collapse, int32_t identityFallback,
    const char *locale, void *parseErr, UErrorCode *ec);
typedef void *(*Fn_unumrf_openResult)(UErrorCode *ec);
typedef void (*Fn_unumrf_formatDoubleRange)(
    const void *ufmt, double first, double second, void *ures, UErrorCode *ec);
typedef void (*Fn_unumrf_formatDecimalRange)(
    const void *ufmt, const char *first, int32_t firstLen,
    const char *second, int32_t secondLen, void *ures, UErrorCode *ec);
typedef const void *(*Fn_unumrf_resultAsValue)(const void *ures, UErrorCode *ec);
typedef void (*Fn_unumrf_closeResult)(void *ures);
typedef void (*Fn_unumrf_close)(void *ufmt);

typedef void *(*Fn_ucfpos_open)(UErrorCode *ec);
typedef void (*Fn_ucfpos_close)(void *cfpos);
typedef int32_t (*Fn_ucfpos_getCategory)(const void *cfpos, UErrorCode *ec);
typedef int32_t (*Fn_ucfpos_getField)(const void *cfpos, UErrorCode *ec);
typedef void (*Fn_ucfpos_getIndexes)(
    const void *cfpos, int32_t *start, int32_t *limit, UErrorCode *ec);
typedef const UChar *(*Fn_ufmtval_getString)(
    const void *fmtval, int32_t *len, UErrorCode *ec);
typedef UBool (*Fn_ufmtval_nextPosition)(
    const void *fmtval, void *cfpos, UErrorCode *ec);

typedef void *(*Fn_udat_open)(
    int32_t timeStyle, int32_t dateStyle, const char *locale,
    const UChar *tzID, int32_t tzLen, const UChar *pattern, int32_t patLen,
    UErrorCode *ec);
typedef void (*Fn_udat_close)(void *fmt);
typedef int32_t (*Fn_udat_format)(
    const void *fmt, UDate date, UChar *res, int32_t cap, void *pos, UErrorCode *ec);
typedef int32_t (*Fn_udat_formatForFields)(
    const void *fmt, UDate date, UChar *res, int32_t cap, void *fpositer, UErrorCode *ec);
typedef int32_t (*Fn_udat_toPattern)(
    const void *fmt, UBool localized, UChar *res, int32_t cap, UErrorCode *ec);
typedef void *(*Fn_ufieldpositer_open)(UErrorCode *ec);
typedef void (*Fn_ufieldpositer_close)(void *fpositer);
typedef int32_t (*Fn_ufieldpositer_next)(
    void *fpositer, int32_t *beginIndex, int32_t *endIndex);
typedef void *(*Fn_udatpg_open)(const char *locale, UErrorCode *ec);
typedef int32_t (*Fn_udatpg_getBestPattern)(
    void *dtpg, const UChar *skel, int32_t len, UChar *best, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_udatpg_getSkeleton)(
    void *dtpg, const UChar *pat, int32_t len, UChar *skel, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_udatpg_getFieldDisplayName)(
    const void *dtpg, int32_t field, int32_t width, UChar *res, int32_t cap, UErrorCode *ec);
typedef void (*Fn_udatpg_close)(void *dtpg);

typedef void *(*Fn_udtitvfmt_open)(
    const char *locale, const UChar *skel, int32_t skelLen,
    const UChar *tzID, int32_t tzLen, UErrorCode *ec);
typedef void (*Fn_udtitvfmt_close)(void *fmt);
typedef void *(*Fn_udtitvfmt_openResult)(UErrorCode *ec);
typedef void (*Fn_udtitvfmt_closeResult)(void *res);
typedef void (*Fn_udtitvfmt_formatToResult)(
    const void *fmt, UDate fromDate, UDate toDate, void *res, UErrorCode *ec);
typedef const void *(*Fn_udtitvfmt_resultAsValue)(const void *res, UErrorCode *ec);

typedef int32_t (*Fn_ucal_getDefaultTimeZone)(UChar *res, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_ucal_getCanonicalTimeZoneID)(
    const UChar *id, int32_t len, UChar *res, int32_t cap, UBool *isSys, UErrorCode *ec);
typedef void *(*Fn_ucal_open)(
    const UChar *zoneID, int32_t len, const char *locale, int32_t type, UErrorCode *ec);
typedef void (*Fn_ucal_close)(void *cal);
typedef void (*Fn_ucal_setMillis)(void *cal, UDate dt, UErrorCode *ec);
typedef int32_t (*Fn_ucal_get)(const void *cal, int32_t field, UErrorCode *ec);

typedef void *(*Fn_uplrules_openForType)(
    const char *locale, int32_t type, UErrorCode *ec);
typedef void (*Fn_uplrules_close)(void *pr);
typedef int32_t (*Fn_uplrules_select)(
    const void *pr, double num, UChar *kw, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uplrules_selectFormatted)(
    const void *pr, const void *numRes, UChar *kw, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uplrules_selectForRange)(
    const void *pr, const void *rangeRes, UChar *kw, int32_t cap, UErrorCode *ec);
typedef void *(*Fn_uplrules_getKeywords)(const void *pr, UErrorCode *ec);

typedef void *(*Fn_ureldatefmt_open)(
    const char *locale, void *nf, int32_t width, int32_t capCtx, UErrorCode *ec);
typedef void (*Fn_ureldatefmt_close)(void *rf);
typedef int32_t (*Fn_ureldatefmt_format)(
    const void *rf, double offset, int32_t unit, UChar *res, int32_t cap, UErrorCode *ec);
typedef void *(*Fn_ureldatefmt_openResult)(UErrorCode *ec);
typedef void (*Fn_ureldatefmt_closeResult)(void *res);
typedef void (*Fn_ureldatefmt_formatToResult)(
    const void *rf, double offset, int32_t unit, void *res, UErrorCode *ec);
typedef const void *(*Fn_ureldatefmt_resultAsValue)(const void *res, UErrorCode *ec);

typedef void *(*Fn_ulistfmt_openForType)(
    const char *locale, int32_t type, int32_t width, UErrorCode *ec);
typedef void *(*Fn_ulistfmt_open)(const char *locale, UErrorCode *ec);
typedef void (*Fn_ulistfmt_close)(void *lf);
typedef int32_t (*Fn_ulistfmt_format)(
    const void *lf, const UChar *const strings[], const int32_t *lens,
    int32_t count, UChar *res, int32_t cap, UErrorCode *ec);
typedef void *(*Fn_ulistfmt_openResult)(UErrorCode *ec);
typedef void (*Fn_ulistfmt_closeResult)(void *res);
typedef void (*Fn_ulistfmt_formatStringsToResult)(
    const void *lf, const UChar *const strings[], const int32_t *lens,
    int32_t count, void *res, UErrorCode *ec);
typedef const void *(*Fn_ulistfmt_resultAsValue)(const void *res, UErrorCode *ec);

typedef void *(*Fn_uldn_open)(const char *locale, int32_t dialect, UErrorCode *ec);
typedef void *(*Fn_uldn_openForContext)(
    const char *locale, const int32_t *contexts, int32_t length, UErrorCode *ec);
typedef void (*Fn_uldn_close)(void *ldn);
typedef int32_t (*Fn_uldn_name)(
    const void *ldn, const char *code, UChar *res, int32_t cap, UErrorCode *ec);
typedef int32_t (*Fn_uldn_keyValueDisplayName)(
    const void *ldn, const char *key, const char *value,
    UChar *res, int32_t cap, UErrorCode *ec);
typedef const UChar *(*Fn_ucurr_getName)(
    const UChar *curr, const char *locale, int32_t style,
    UBool *isChoice, int32_t *len, UErrorCode *ec);

typedef void *(*Fn_ubrk_open)(
    int32_t type, const char *locale, const UChar *text, int32_t textLen, UErrorCode *ec);
typedef void (*Fn_ubrk_close)(void *bi);
typedef void (*Fn_ubrk_setText)(
    void *bi, const UChar *text, int32_t textLen, UErrorCode *ec);
typedef int32_t (*Fn_ubrk_first)(void *bi);
typedef int32_t (*Fn_ubrk_next)(void *bi);
typedef int32_t (*Fn_ubrk_getRuleStatus)(void *bi);

typedef const void *(*Fn_unorm2_getInstance)(UErrorCode *ec);
typedef int32_t (*Fn_unorm2_normalize)(
    const void *norm2, const UChar *src, int32_t len,
    UChar *dst, int32_t cap, UErrorCode *ec);
typedef UBool (*Fn_unorm2_isNormalized)(
    const void *norm2, const UChar *src, int32_t len, UErrorCode *ec);

typedef int32_t (*Fn_u_getPropertyEnum)(const char *alias);
typedef int32_t (*Fn_u_getPropertyValueEnum)(int32_t property, const char *alias);
typedef const char *(*Fn_u_getPropertyValueName)(
    int32_t property, int32_t value, int32_t nameChoice);
typedef UBool (*Fn_u_hasBinaryProperty)(int32_t c, int32_t which);
typedef int32_t (*Fn_u_getIntPropertyValue)(int32_t c, int32_t which);
typedef int8_t (*Fn_u_charType)(int32_t c);
typedef UBool (*Fn_uscript_hasScript)(int32_t c, int32_t sc);
typedef int32_t (*Fn_u_foldCase)(int32_t c, uint32_t options);
typedef int32_t (*Fn_u_toupper)(int32_t c);
typedef int32_t (*Fn_u_tolower)(int32_t c);
typedef int32_t (*Fn_u_totitle)(int32_t c);
typedef void *(*Fn_uset_openEmpty)(void);
typedef void *(*Fn_uset_openPattern)(
    const UChar *pattern, int32_t patternLength, UErrorCode *ec);
typedef void (*Fn_uset_close)(void *set);
typedef void (*Fn_uset_freeze)(void *set);
typedef void (*Fn_uset_applyIntPropertyValue)(
    void *set, int32_t prop, int32_t value, UErrorCode *ec);
typedef int32_t (*Fn_uset_size)(const void *set);
typedef UBool (*Fn_uset_contains)(const void *set, int32_t c);
typedef UBool (*Fn_uset_containsString)(
    const void *set, const UChar *str, int32_t strLen);

typedef struct {
    int          loaded;
    IcuLibHandle lib_uc;
    IcuLibHandle lib_i18n;
    char         sym_suffix[16];

    Fn_u_getVersion               u_getVersion;
    Fn_u_versionToString          u_versionToString;
    Fn_u_strToUpper               u_strToUpper;
    Fn_u_strToLower               u_strToLower;

    Fn_uloc_getDefault            uloc_getDefault;
    Fn_uloc_forLanguageTag        uloc_forLanguageTag;
    Fn_uloc_toLanguageTag         uloc_toLanguageTag;
    Fn_uloc_canonicalize          uloc_canonicalize;
    Fn_uloc_addLikelySubtags      uloc_addLikelySubtags;
    Fn_uloc_minimizeSubtags       uloc_minimizeSubtags;
    Fn_uloc_getPart               uloc_getLanguage;
    Fn_uloc_getPart               uloc_getScript;
    Fn_uloc_getPart               uloc_getCountry;
    Fn_uloc_getPart               uloc_getVariant;
    Fn_uloc_getKeywordValue       uloc_getKeywordValue;
    Fn_uloc_setKeywordValue       uloc_setKeywordValue;
    Fn_uloc_toLegacyKey           uloc_toLegacyKey;
    Fn_uloc_toLegacyType          uloc_toLegacyType;
    Fn_uloc_toUnicodeLocaleKey    uloc_toUnicodeLocaleKey;
    Fn_uloc_toUnicodeLocaleType   uloc_toUnicodeLocaleType;

    Fn_uenum_next                 uenum_next;
    Fn_uenum_close                uenum_close;
    Fn_ucal_getKeywordValuesForLocale ucal_getKeywordValuesForLocale;
    Fn_ucol_getKeywordValues      ucol_getKeywordValues;
    Fn_ucurr_openISOCurrencies    ucurr_openISOCurrencies;
    Fn_unumsys_openAvailableNames unumsys_openAvailableNames;
    Fn_unumsys_openByName         unumsys_openByName;
    Fn_unumsys_isAlgorithmic      unumsys_isAlgorithmic;
    Fn_unumsys_close              unumsys_close;
    Fn_ucal_openTimeZones         ucal_openTimeZones;
    Fn_ucal_openTimeZoneIDEnumeration ucal_openTimeZoneIDEnumeration;

    Fn_ucol_open                  ucol_open;
    Fn_ucol_close                 ucol_close;
    Fn_ucol_setAttribute          ucol_setAttribute;
    Fn_ucol_strcollUTF8           ucol_strcollUTF8;
    Fn_ucol_strcoll               ucol_strcoll;

    Fn_unumf_openForSkeletonAndLocale unumf_openForSkeletonAndLocale;
    Fn_unumf_openResult           unumf_openResult;
    Fn_unumf_formatDouble         unumf_formatDouble;
    Fn_unumf_formatInt            unumf_formatInt;
    Fn_unumf_formatDecimal        unumf_formatDecimal;
    Fn_unumf_resultToString       unumf_resultToString;
    Fn_unumf_resultAsValue        unumf_resultAsValue;
    Fn_unumf_closeResult          unumf_closeResult;
    Fn_unumf_close                unumf_close;

    Fn_unumrf_open                unumrf_open;
    Fn_unumrf_openResult          unumrf_openResult;
    Fn_unumrf_formatDoubleRange   unumrf_formatDoubleRange;
    Fn_unumrf_formatDecimalRange  unumrf_formatDecimalRange;
    Fn_unumrf_resultAsValue       unumrf_resultAsValue;
    Fn_unumrf_closeResult         unumrf_closeResult;
    Fn_unumrf_close               unumrf_close;

    Fn_ucfpos_open                ucfpos_open;
    Fn_ucfpos_close               ucfpos_close;
    Fn_ucfpos_getCategory         ucfpos_getCategory;
    Fn_ucfpos_getField            ucfpos_getField;
    Fn_ucfpos_getIndexes          ucfpos_getIndexes;
    Fn_ufmtval_getString          ufmtval_getString;
    Fn_ufmtval_nextPosition       ufmtval_nextPosition;

    Fn_udat_open                  udat_open;
    Fn_udat_close                 udat_close;
    Fn_udat_format                udat_format;
    Fn_udat_formatForFields       udat_formatForFields;
    Fn_udat_toPattern             udat_toPattern;
    Fn_ufieldpositer_open         ufieldpositer_open;
    Fn_ufieldpositer_close        ufieldpositer_close;
    Fn_ufieldpositer_next         ufieldpositer_next;
    Fn_udatpg_open                udatpg_open;
    Fn_udatpg_getBestPattern      udatpg_getBestPattern;
    Fn_udatpg_getSkeleton         udatpg_getSkeleton;
    Fn_udatpg_getFieldDisplayName udatpg_getFieldDisplayName;
    Fn_udatpg_close               udatpg_close;

    Fn_udtitvfmt_open             udtitvfmt_open;
    Fn_udtitvfmt_close            udtitvfmt_close;
    Fn_udtitvfmt_openResult       udtitvfmt_openResult;
    Fn_udtitvfmt_closeResult      udtitvfmt_closeResult;
    Fn_udtitvfmt_formatToResult   udtitvfmt_formatToResult;
    Fn_udtitvfmt_resultAsValue    udtitvfmt_resultAsValue;

    Fn_ucal_getDefaultTimeZone    ucal_getDefaultTimeZone;
    Fn_ucal_getCanonicalTimeZoneID ucal_getCanonicalTimeZoneID;
    Fn_ucal_open                  ucal_open;
    Fn_ucal_close                 ucal_close;
    Fn_ucal_setMillis             ucal_setMillis;
    Fn_ucal_get                   ucal_get;

    Fn_uplrules_openForType       uplrules_openForType;
    Fn_uplrules_close             uplrules_close;
    Fn_uplrules_select            uplrules_select;
    Fn_uplrules_selectFormatted   uplrules_selectFormatted;
    Fn_uplrules_selectForRange    uplrules_selectForRange;
    Fn_uplrules_getKeywords       uplrules_getKeywords;

    Fn_ureldatefmt_open           ureldatefmt_open;
    Fn_ureldatefmt_close          ureldatefmt_close;
    Fn_ureldatefmt_format         ureldatefmt_format;
    Fn_ureldatefmt_format         ureldatefmt_formatNumeric;
    Fn_ureldatefmt_openResult     ureldatefmt_openResult;
    Fn_ureldatefmt_closeResult    ureldatefmt_closeResult;
    Fn_ureldatefmt_formatToResult ureldatefmt_formatToResult;
    Fn_ureldatefmt_formatToResult ureldatefmt_formatNumericToResult;
    Fn_ureldatefmt_resultAsValue  ureldatefmt_resultAsValue;

    Fn_ulistfmt_openForType       ulistfmt_openForType;
    Fn_ulistfmt_open              ulistfmt_open;
    Fn_ulistfmt_close             ulistfmt_close;
    Fn_ulistfmt_format            ulistfmt_format;
    Fn_ulistfmt_openResult        ulistfmt_openResult;
    Fn_ulistfmt_closeResult       ulistfmt_closeResult;
    Fn_ulistfmt_formatStringsToResult ulistfmt_formatStringsToResult;
    Fn_ulistfmt_resultAsValue     ulistfmt_resultAsValue;

    Fn_uldn_open                  uldn_open;
    Fn_uldn_openForContext        uldn_openForContext;
    Fn_uldn_close                 uldn_close;
    Fn_uldn_name                  uldn_languageDisplayName;
    Fn_uldn_name                  uldn_regionDisplayName;
    Fn_uldn_name                  uldn_scriptDisplayName;
    Fn_uldn_name                  uldn_localeDisplayName;
    Fn_uldn_keyValueDisplayName   uldn_keyValueDisplayName;
    Fn_ucurr_getName              ucurr_getName;

    Fn_ubrk_open                  ubrk_open;
    Fn_ubrk_close                 ubrk_close;
    Fn_ubrk_setText               ubrk_setText;
    Fn_ubrk_first                 ubrk_first;
    Fn_ubrk_next                  ubrk_next;
    Fn_ubrk_getRuleStatus         ubrk_getRuleStatus;

    Fn_unorm2_getInstance         unorm2_getNFCInstance;
    Fn_unorm2_getInstance         unorm2_getNFDInstance;
    Fn_unorm2_getInstance         unorm2_getNFKCInstance;
    Fn_unorm2_getInstance         unorm2_getNFKDInstance;
    Fn_unorm2_normalize           unorm2_normalize;
    Fn_unorm2_isNormalized        unorm2_isNormalized;

    Fn_u_getPropertyEnum          u_getPropertyEnum;
    Fn_u_getPropertyValueEnum     u_getPropertyValueEnum;
    Fn_u_getPropertyValueName     u_getPropertyValueName;
    Fn_u_hasBinaryProperty        u_hasBinaryProperty;
    Fn_u_getIntPropertyValue      u_getIntPropertyValue;
    Fn_u_charType                 u_charType;
    Fn_uscript_hasScript          uscript_hasScript;
    Fn_u_foldCase                 u_foldCase;
    Fn_u_toupper                  u_toupper;
    Fn_u_tolower                  u_tolower;
    Fn_u_totitle                  u_totitle;
    Fn_uset_openEmpty             uset_openEmpty;
    Fn_uset_openPattern           uset_openPattern;
    Fn_uset_close                 uset_close;
    Fn_uset_freeze                uset_freeze;
    Fn_uset_applyIntPropertyValue uset_applyIntPropertyValue;
    Fn_uset_size                  uset_size;
    Fn_uset_contains              uset_contains;
    Fn_uset_containsString        uset_containsString;

    int32_t                       prop_script;
    int32_t                       prop_id_start;
    int32_t                       prop_id_continue;
} IcuApi;

// ============================================================================
// Handle wrapper structures for objects needing extra per-handle state
// ============================================================================

typedef struct {
    void    *bi;
    int32_t  granularity;
    UChar   *u16_buf;
    int32_t  u16_len;
    int64_t *u16_to_u8;
    int32_t  prev_u16;
    int      has_text;
} IcuSegmenterState;

typedef struct {
    void    *ldn;
    void    *dtpg;
    char     locale[ICU_MAX_LOCALE_BYTES];
    int32_t  style;
    int32_t  language_display; // 0 = dialect, 1 = standard
    int32_t  fallback_none;    // 0 = code, 1 = none
} IcuDisplayNamesState;

typedef struct {
    void    *rf;
    int32_t  numeric_mode; // 0 = always, 1 = auto
} IcuRelativeTimeState;

typedef struct {
    void    *ufmt;
    void    *urnf;
    char     locale[ICU_MAX_LOCALE_BYTES];
    UChar    skel_u16[512];
    int32_t  skel_len;
} IcuNumberFormatState;

typedef struct {
    void    *udat;
    void    *udtitv;
    char     locale[ICU_MAX_LOCALE_BYTES];
    UChar   *tz_u16;
    int32_t  tz_len;
    UChar   *skel_u16;
    int32_t  skel_len;
} IcuDateTimeState;

typedef struct {
    void    *pr;
    char     locale[ICU_MAX_LOCALE_BYTES];
    int32_t  is_ordinal;
} IcuPluralRulesState;

// ============================================================================
// Internal helpers shared between icu_bridge.c and icu_format.c
// ============================================================================

const IcuApi *icu_internal_api(void);
int           icu_internal_bytes_ro_valid(IcuBytesRo s);
int           icu_internal_bytes_rw_valid(IcuBytesRw s);
int           icu_internal_i64s_ro_valid(IcuI64sRo s);
int           icu_internal_parts_rw_valid(IcuFormatPartsRw s);

uint32_t icu_internal_handle_alloc(int kind, void *ptr);
void    *icu_internal_handle_get(uint32_t handle, int expected_kind);
void     icu_internal_handle_free(uint32_t handle, int expected_kind);

int32_t icu_internal_parse_locale(
    IcuBytesRo tag, char *out_loc, size_t cap, int allow_empty);
int32_t icu_internal_copy_utf8(
    const char *src, int64_t src_len, IcuBytesRw dst, int64_t *out_len);
int32_t icu_internal_utf8_to_u16(
    IcuBytesRo src, UChar **out_buf, int32_t *out_len, int64_t **out_u16_to_u8);
int32_t icu_internal_u16_to_utf8_dst(
    const UChar *src, int32_t src_len, IcuBytesRw dst, int64_t *out_len);
int32_t icu_internal_u16_to_utf8_map(
    const UChar *src, int32_t src_len, uint32_t **out_map, int64_t *out_utf8_len);

#endif // GOOSE_ICU_BRIDGE_INTERNAL_H
