// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// shim/icu_bridge.c - Dynamic System ICU loader (`icu.dll` on Windows,
// `libicuuc`/`libicui18n` on Linux, `libicucore.dylib` on macOS), generational
// handle table, UTF-8/UTF-16 conversion, locale metadata, Collator, Segmenter,
// Unicode normalization, and locale-aware case folding.

#include "icu_bridge_internal.h"
#include <stdio.h>

// ============================================================================
// Dynamic loader and one-time initialization
// ============================================================================

static IcuApi g_api;

#ifdef _WIN32
static INIT_ONCE g_init_once = INIT_ONCE_STATIC_INIT;
#else
static atomic_int g_init_state = 0; // 0 = uninit, 1 = initializing, 2 = ready
#endif

static void *icu_raw_sym(IcuLibHandle lib, const char *name) {
    if (lib == NULL || name == NULL) {
        return NULL;
    }
#ifdef _WIN32
    FARPROC p = GetProcAddress(lib, name);
    void   *out = NULL;
    memcpy(&out, &p, sizeof(out));
    return out;
#else
    return dlsym(lib, name);
#endif
}

static void *icu_resolve_sym(IcuLibHandle lib, const char *base_name) {
    if (lib == NULL || base_name == NULL) {
        return NULL;
    }
    if (g_api.sym_suffix[0] != '\0') {
        char buf[128];
        int  n = snprintf(buf, sizeof(buf), "%s%s", base_name, g_api.sym_suffix);
        if (n > 0 && (size_t)n < sizeof(buf)) {
            void *p = icu_raw_sym(lib, buf);
            if (p != NULL) {
                return p;
            }
        }
    }
    return icu_raw_sym(lib, base_name);
}

#define ICU_LOAD_UC(field, name)                                     \
    do {                                                             \
        void *sym__ = icu_resolve_sym(g_api.lib_uc, name);           \
        if (sym__ != NULL) {                                         \
            memcpy(&g_api.field, &sym__, sizeof(g_api.field));       \
        }                                                            \
    } while (0)

#define ICU_LOAD_I18N(field, name)                                   \
    do {                                                             \
        void *sym__ = icu_resolve_sym(g_api.lib_i18n, name);         \
        if (sym__ == NULL && g_api.lib_uc != g_api.lib_i18n) {       \
            sym__ = icu_resolve_sym(g_api.lib_uc, name);             \
        }                                                            \
        if (sym__ != NULL) {                                         \
            memcpy(&g_api.field, &sym__, sizeof(g_api.field));       \
        }                                                            \
    } while (0)

static void icu_detect_suffix(void) {
    g_api.sym_suffix[0] = '\0';
    if (icu_raw_sym(g_api.lib_uc, "u_getVersion") != NULL) {
        return;
    }
    for (int ver = 90; ver >= 50; ver--) {
        char probe[64];
        snprintf(probe, sizeof(probe), "u_getVersion_%d", ver);
        if (icu_raw_sym(g_api.lib_uc, probe) != NULL) {
            snprintf(g_api.sym_suffix, sizeof(g_api.sym_suffix), "_%d", ver);
            return;
        }
    }
}

static void icu_open_libraries(void) {
#ifdef _WIN32
    HMODULE h = LoadLibraryW(L"icu.dll");
    if (h != NULL) {
        g_api.lib_uc   = h;
        g_api.lib_i18n = h;
    }
#elif defined(__APPLE__)
    void *h = dlopen("/usr/lib/libicucore.dylib", RTLD_LAZY | RTLD_LOCAL);
    if (h == NULL) {
        h = dlopen("libicucore.dylib", RTLD_LAZY | RTLD_LOCAL);
    }
    if (h != NULL) {
        g_api.lib_uc   = h;
        g_api.lib_i18n = h;
    }
#else
    void *uc = dlopen("libicuuc.so", RTLD_LAZY | RTLD_LOCAL);
    void *in = dlopen("libicui18n.so", RTLD_LAZY | RTLD_LOCAL);
    if (uc == NULL || in == NULL) {
        for (int ver = 90; ver >= 50; ver--) {
            char uc_name[64];
            char in_name[64];
            snprintf(uc_name, sizeof(uc_name), "libicuuc.so.%d", ver);
            snprintf(in_name, sizeof(in_name), "libicui18n.so.%d", ver);
            void *try_uc = dlopen(uc_name, RTLD_LAZY | RTLD_LOCAL);
            if (try_uc != NULL) {
                void *try_in = dlopen(in_name, RTLD_LAZY | RTLD_LOCAL);
                if (try_in != NULL) {
                    if (uc != NULL) {
                        dlclose(uc);
                    }
                    if (in != NULL) {
                        dlclose(in);
                    }
                    uc = try_uc;
                    in = try_in;
                    break;
                }
                dlclose(try_uc);
            }
        }
    }
    if (uc != NULL && in != NULL) {
        g_api.lib_uc   = uc;
        g_api.lib_i18n = in;
    } else {
        if (uc != NULL) {
            dlclose(uc);
        }
        if (in != NULL) {
            dlclose(in);
        }
    }
#endif
}

static void icu_do_init(void) {
    memset(&g_api, 0, sizeof(g_api));
    icu_open_libraries();
    if (g_api.lib_uc == NULL || g_api.lib_i18n == NULL) {
        return;
    }
    icu_detect_suffix();

    ICU_LOAD_UC(u_getVersion, "u_getVersion");
    ICU_LOAD_UC(u_versionToString, "u_versionToString");
    ICU_LOAD_UC(u_strToUpper, "u_strToUpper");
    ICU_LOAD_UC(u_strToLower, "u_strToLower");

    ICU_LOAD_UC(uloc_getDefault, "uloc_getDefault");
    ICU_LOAD_UC(uloc_forLanguageTag, "uloc_forLanguageTag");
    ICU_LOAD_UC(uloc_toLanguageTag, "uloc_toLanguageTag");
    ICU_LOAD_UC(uloc_canonicalize, "uloc_canonicalize");
    ICU_LOAD_UC(uloc_addLikelySubtags, "uloc_addLikelySubtags");
    ICU_LOAD_UC(uloc_minimizeSubtags, "uloc_minimizeSubtags");
    ICU_LOAD_UC(uloc_getLanguage, "uloc_getLanguage");
    ICU_LOAD_UC(uloc_getScript, "uloc_getScript");
    ICU_LOAD_UC(uloc_getCountry, "uloc_getCountry");
    ICU_LOAD_UC(uloc_getVariant, "uloc_getVariant");
    ICU_LOAD_UC(uloc_getKeywordValue, "uloc_getKeywordValue");
    ICU_LOAD_UC(uloc_setKeywordValue, "uloc_setKeywordValue");
    ICU_LOAD_UC(uloc_toLegacyKey, "uloc_toLegacyKey");
    ICU_LOAD_UC(uloc_toLegacyType, "uloc_toLegacyType");
    ICU_LOAD_UC(uloc_toUnicodeLocaleKey, "uloc_toUnicodeLocaleKey");
    ICU_LOAD_UC(uloc_toUnicodeLocaleType, "uloc_toUnicodeLocaleType");

    ICU_LOAD_UC(uenum_next, "uenum_next");
    ICU_LOAD_UC(uenum_close, "uenum_close");
    ICU_LOAD_I18N(ucal_getKeywordValuesForLocale, "ucal_getKeywordValuesForLocale");
    ICU_LOAD_I18N(ucol_getKeywordValues, "ucol_getKeywordValues");
    ICU_LOAD_UC(ucurr_openISOCurrencies, "ucurr_openISOCurrencies");
    ICU_LOAD_I18N(unumsys_openAvailableNames, "unumsys_openAvailableNames");
    ICU_LOAD_I18N(unumsys_openByName, "unumsys_openByName");
    ICU_LOAD_I18N(unumsys_isAlgorithmic, "unumsys_isAlgorithmic");
    ICU_LOAD_I18N(unumsys_close, "unumsys_close");
    ICU_LOAD_I18N(ucal_openTimeZones, "ucal_openTimeZones");
    ICU_LOAD_I18N(ucal_openTimeZoneIDEnumeration, "ucal_openTimeZoneIDEnumeration");

    ICU_LOAD_I18N(ucol_open, "ucol_open");
    ICU_LOAD_I18N(ucol_close, "ucol_close");
    ICU_LOAD_I18N(ucol_setAttribute, "ucol_setAttribute");
    ICU_LOAD_I18N(ucol_strcollUTF8, "ucol_strcollUTF8");
    ICU_LOAD_I18N(ucol_strcoll, "ucol_strcoll");

    ICU_LOAD_I18N(unumf_openForSkeletonAndLocale, "unumf_openForSkeletonAndLocale");
    ICU_LOAD_I18N(unumf_openResult, "unumf_openResult");
    ICU_LOAD_I18N(unumf_formatDouble, "unumf_formatDouble");
    ICU_LOAD_I18N(unumf_formatInt, "unumf_formatInt");
    ICU_LOAD_I18N(unumf_formatDecimal, "unumf_formatDecimal");
    ICU_LOAD_I18N(unumf_resultToString, "unumf_resultToString");
    ICU_LOAD_I18N(unumf_resultAsValue, "unumf_resultAsValue");
    ICU_LOAD_I18N(unumf_closeResult, "unumf_closeResult");
    ICU_LOAD_I18N(unumf_close, "unumf_close");

    ICU_LOAD_I18N(unumrf_open, "unumrf_openForSkeletonWithCollapseAndIdentityFallback");
    ICU_LOAD_I18N(unumrf_openResult, "unumrf_openResult");
    ICU_LOAD_I18N(unumrf_formatDoubleRange, "unumrf_formatDoubleRange");
    ICU_LOAD_I18N(unumrf_formatDecimalRange, "unumrf_formatDecimalRange");
    ICU_LOAD_I18N(unumrf_resultAsValue, "unumrf_resultAsValue");
    ICU_LOAD_I18N(unumrf_closeResult, "unumrf_closeResult");
    ICU_LOAD_I18N(unumrf_close, "unumrf_close");

    ICU_LOAD_I18N(ucfpos_open, "ucfpos_open");
    ICU_LOAD_I18N(ucfpos_close, "ucfpos_close");
    ICU_LOAD_I18N(ucfpos_getCategory, "ucfpos_getCategory");
    ICU_LOAD_I18N(ucfpos_getField, "ucfpos_getField");
    ICU_LOAD_I18N(ucfpos_getIndexes, "ucfpos_getIndexes");
    ICU_LOAD_I18N(ufmtval_getString, "ufmtval_getString");
    ICU_LOAD_I18N(ufmtval_nextPosition, "ufmtval_nextPosition");

    ICU_LOAD_I18N(udat_open, "udat_open");
    ICU_LOAD_I18N(udat_close, "udat_close");
    ICU_LOAD_I18N(udat_format, "udat_format");
    ICU_LOAD_I18N(udat_formatForFields, "udat_formatForFields");
    ICU_LOAD_I18N(udat_toPattern, "udat_toPattern");
    ICU_LOAD_I18N(ufieldpositer_open, "ufieldpositer_open");
    ICU_LOAD_I18N(ufieldpositer_close, "ufieldpositer_close");
    ICU_LOAD_I18N(ufieldpositer_next, "ufieldpositer_next");
    ICU_LOAD_I18N(udatpg_open, "udatpg_open");
    ICU_LOAD_I18N(udatpg_getBestPattern, "udatpg_getBestPattern");
    ICU_LOAD_I18N(udatpg_getSkeleton, "udatpg_getSkeleton");
    ICU_LOAD_I18N(udatpg_getFieldDisplayName, "udatpg_getFieldDisplayName");
    ICU_LOAD_I18N(udatpg_close, "udatpg_close");

    ICU_LOAD_I18N(udtitvfmt_open, "udtitvfmt_open");
    ICU_LOAD_I18N(udtitvfmt_close, "udtitvfmt_close");
    ICU_LOAD_I18N(udtitvfmt_openResult, "udtitvfmt_openResult");
    ICU_LOAD_I18N(udtitvfmt_closeResult, "udtitvfmt_closeResult");
    ICU_LOAD_I18N(udtitvfmt_formatToResult, "udtitvfmt_formatToResult");
    ICU_LOAD_I18N(udtitvfmt_resultAsValue, "udtitvfmt_resultAsValue");

    ICU_LOAD_I18N(ucal_getDefaultTimeZone, "ucal_getDefaultTimeZone");
    ICU_LOAD_I18N(ucal_getCanonicalTimeZoneID, "ucal_getCanonicalTimeZoneID");
    ICU_LOAD_I18N(ucal_open, "ucal_open");
    ICU_LOAD_I18N(ucal_close, "ucal_close");
    ICU_LOAD_I18N(ucal_setMillis, "ucal_setMillis");
    ICU_LOAD_I18N(ucal_get, "ucal_get");

    ICU_LOAD_I18N(uplrules_openForType, "uplrules_openForType");
    ICU_LOAD_I18N(uplrules_close, "uplrules_close");
    ICU_LOAD_I18N(uplrules_select, "uplrules_select");
    ICU_LOAD_I18N(uplrules_selectFormatted, "uplrules_selectFormatted");
    ICU_LOAD_I18N(uplrules_selectForRange, "uplrules_selectForRange");
    ICU_LOAD_I18N(uplrules_getKeywords, "uplrules_getKeywords");

    ICU_LOAD_I18N(ureldatefmt_open, "ureldatefmt_open");
    ICU_LOAD_I18N(ureldatefmt_close, "ureldatefmt_close");
    ICU_LOAD_I18N(ureldatefmt_format, "ureldatefmt_format");
    ICU_LOAD_I18N(ureldatefmt_formatNumeric, "ureldatefmt_formatNumeric");
    ICU_LOAD_I18N(ureldatefmt_openResult, "ureldatefmt_openResult");
    ICU_LOAD_I18N(ureldatefmt_closeResult, "ureldatefmt_closeResult");
    ICU_LOAD_I18N(ureldatefmt_formatToResult, "ureldatefmt_formatToResult");
    ICU_LOAD_I18N(ureldatefmt_formatNumericToResult, "ureldatefmt_formatNumericToResult");
    ICU_LOAD_I18N(ureldatefmt_resultAsValue, "ureldatefmt_resultAsValue");

    ICU_LOAD_I18N(ulistfmt_openForType, "ulistfmt_openForType");
    ICU_LOAD_I18N(ulistfmt_open, "ulistfmt_open");
    ICU_LOAD_I18N(ulistfmt_close, "ulistfmt_close");
    ICU_LOAD_I18N(ulistfmt_format, "ulistfmt_format");
    ICU_LOAD_I18N(ulistfmt_openResult, "ulistfmt_openResult");
    ICU_LOAD_I18N(ulistfmt_closeResult, "ulistfmt_closeResult");
    ICU_LOAD_I18N(ulistfmt_formatStringsToResult, "ulistfmt_formatStringsToResult");
    ICU_LOAD_I18N(ulistfmt_resultAsValue, "ulistfmt_resultAsValue");

    ICU_LOAD_UC(uldn_open, "uldn_open");
    ICU_LOAD_UC(uldn_openForContext, "uldn_openForContext");
    ICU_LOAD_UC(uldn_close, "uldn_close");
    ICU_LOAD_UC(uldn_languageDisplayName, "uldn_languageDisplayName");
    ICU_LOAD_UC(uldn_regionDisplayName, "uldn_regionDisplayName");
    ICU_LOAD_UC(uldn_scriptDisplayName, "uldn_scriptDisplayName");
    ICU_LOAD_UC(uldn_localeDisplayName, "uldn_localeDisplayName");
    ICU_LOAD_UC(uldn_keyValueDisplayName, "uldn_keyValueDisplayName");
    ICU_LOAD_UC(ucurr_getName, "ucurr_getName");

    ICU_LOAD_UC(ubrk_open, "ubrk_open");
    ICU_LOAD_UC(ubrk_close, "ubrk_close");
    ICU_LOAD_UC(ubrk_setText, "ubrk_setText");
    ICU_LOAD_UC(ubrk_first, "ubrk_first");
    ICU_LOAD_UC(ubrk_next, "ubrk_next");
    ICU_LOAD_UC(ubrk_getRuleStatus, "ubrk_getRuleStatus");

    ICU_LOAD_UC(unorm2_getNFCInstance, "unorm2_getNFCInstance");
    ICU_LOAD_UC(unorm2_getNFDInstance, "unorm2_getNFDInstance");
    ICU_LOAD_UC(unorm2_getNFKCInstance, "unorm2_getNFKCInstance");
    ICU_LOAD_UC(unorm2_getNFKDInstance, "unorm2_getNFKDInstance");
    ICU_LOAD_UC(unorm2_normalize, "unorm2_normalize");
    ICU_LOAD_UC(unorm2_isNormalized, "unorm2_isNormalized");

    if (g_api.u_getVersion != NULL && g_api.uloc_getDefault != NULL) {
        g_api.loaded = 1;
    }
}

#ifdef _WIN32
static BOOL CALLBACK icu_win32_init_cb(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    icu_do_init();
    return TRUE;
}
#endif

const IcuApi *icu_internal_api(void) {
#ifdef _WIN32
    InitOnceExecuteOnce(&g_init_once, icu_win32_init_cb, NULL, NULL);
#else
    int state = atomic_load_explicit(&g_init_state, memory_order_acquire);
    if (state != 2) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&g_init_state, &expected, 1)) {
            icu_do_init();
            atomic_store_explicit(&g_init_state, 2, memory_order_release);
        } else {
            while (atomic_load_explicit(&g_init_state, memory_order_acquire) != 2) {
            }
        }
    }
#endif
    return &g_api;
}

// ============================================================================
// Generational handle pool: handle = (gen << 16) | (slot + 1)
// ============================================================================

typedef struct {
    void    *ptr;
    uint16_t gen;
    uint8_t  kind;
    uint8_t  in_use;
} IcuHandleSlot;

static IcuHandleSlot g_handles[ICU_MAX_HANDLES];

uint32_t icu_internal_handle_alloc(int kind, void *ptr) {
    if (ptr == NULL || kind <= ICU_KIND_NONE) {
        return 0;
    }
    for (uint32_t i = 0; i < ICU_MAX_HANDLES; i++) {
        if (!g_handles[i].in_use) {
            uint16_t next_gen = (uint16_t)(g_handles[i].gen + 1u);
            if (next_gen == 0u) {
                next_gen = 1u;
            }
            g_handles[i].ptr    = ptr;
            g_handles[i].gen    = next_gen;
            g_handles[i].kind   = (uint8_t)kind;
            g_handles[i].in_use = 1;
            return ((uint32_t)next_gen << 16) | (i + 1u);
        }
    }
    return 0;
}

void *icu_internal_handle_get(uint32_t handle, int expected_kind) {
    if (handle == 0u) {
        return NULL;
    }
    uint32_t idx = (handle & 0xFFFFu);
    uint16_t gen = (uint16_t)(handle >> 16);
    if (idx == 0u || idx > ICU_MAX_HANDLES || gen == 0u) {
        return NULL;
    }
    IcuHandleSlot *slot = &g_handles[idx - 1u];
    if (!slot->in_use || slot->gen != gen || slot->kind != (uint8_t)expected_kind) {
        return NULL;
    }
    return slot->ptr;
}

void icu_internal_handle_free(uint32_t handle, int expected_kind) {
    if (handle == 0u) {
        return;
    }
    uint32_t idx = (handle & 0xFFFFu);
    uint16_t gen = (uint16_t)(handle >> 16);
    if (idx == 0u || idx > ICU_MAX_HANDLES || gen == 0u) {
        return;
    }
    IcuHandleSlot *slot = &g_handles[idx - 1u];
    if (!slot->in_use || slot->gen != gen || slot->kind != (uint8_t)expected_kind) {
        return;
    }
    slot->ptr    = NULL;
    slot->kind   = ICU_KIND_NONE;
    slot->in_use = 0;
    slot->gen    = (uint16_t)(slot->gen + 1u);
    if (slot->gen == 0u) {
        slot->gen = 1u;
    }
}

// ============================================================================
// Slice validation, locale parsing, and UTF-8 <-> UTF-16 helpers
// ============================================================================

int icu_internal_bytes_ro_valid(IcuBytesRo s) {
    if (s.len < 0) {
        return 0;
    }
    if (s.len > 0 && s.data == NULL) {
        return 0;
    }
    return 1;
}

int icu_internal_bytes_rw_valid(IcuBytesRw s) {
    if (s.len < 0) {
        return 0;
    }
    if (s.len > 0 && s.data == NULL) {
        return 0;
    }
    return 1;
}

int icu_internal_i64s_ro_valid(IcuI64sRo s) {
    if (s.len < 0) {
        return 0;
    }
    if (s.len > 0 && s.data == NULL) {
        return 0;
    }
    return 1;
}

int icu_internal_parts_rw_valid(IcuFormatPartsRw s) {
    if (s.len < 0) {
        return 0;
    }
    if (s.len > 0 && s.data == NULL) {
        return 0;
    }
    return 1;
}

int32_t icu_internal_copy_utf8(
    const char *src, int64_t src_len, IcuBytesRw dst, int64_t *out_len) {
    if (out_len == NULL || !icu_internal_bytes_rw_valid(dst) || src_len < 0) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = src_len;
    if (src_len > dst.len) {
        return ICU_ERR_BUFFER_TOO_SMALL;
    }
    if (src_len > 0 && src != NULL) {
        memcpy(dst.data, src, (size_t)src_len);
    }
    return ICU_ERR_OK;
}

static int is_ascii_alnum(uint8_t c) {
    return (c >= '0' && c <= '9') ||
           (c >= 'A' && c <= 'Z') ||
           (c >= 'a' && c <= 'z');
}

static int icu_parse_locale_impl(
    IcuBytesRo tag, char *out_loc, size_t cap, int allow_empty, int strict_bcp47) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->uloc_forLanguageTag == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (!icu_internal_bytes_ro_valid(tag) || out_loc == NULL || cap < 8) {
        return ICU_ERR_INVALID_ARG;
    }
    if (tag.len == 0) {
        if (!allow_empty) {
            return ICU_ERR_INVALID_ARG;
        }
        const char *def = api->uloc_getDefault != NULL ? api->uloc_getDefault() : "en_US";
        if (def == NULL) {
            def = "en_US";
        }
        size_t n = strlen(def);
        if (n >= cap) {
            n = cap - 1;
        }
        memcpy(out_loc, def, n);
        out_loc[n] = '\0';
        return ICU_ERR_OK;
    }
    if (tag.len >= (int64_t)ICU_MAX_LOCALE_BYTES) {
        return ICU_ERR_INVALID_ARG;
    }

    char normalized[ICU_MAX_LOCALE_BYTES];
    for (int64_t i = 0; i < tag.len; i++) {
        uint8_t c = tag.data[i];
        if (is_ascii_alnum(c) || c == '-') {
            normalized[i] = (char)c;
        } else if (c == '_' && !strict_bcp47) {
            normalized[i] = '-';
        } else {
            return ICU_ERR_INVALID_ARG;
        }
    }
    normalized[tag.len] = '\0';

    UErrorCode ec     = ICU_U_ZERO_ERROR;
    int32_t    parsed = 0;
    int32_t    n      = api->uloc_forLanguageTag(
        normalized, out_loc, (int32_t)(cap - 1), &parsed, &ec);
    if (ICU_U_FAILURE(ec) || parsed != (int32_t)tag.len || n < 0 || (size_t)n >= cap) {
        return ICU_ERR_INVALID_ARG;
    }
    out_loc[n] = '\0';
    return ICU_ERR_OK;
}

int32_t icu_internal_parse_locale(
    IcuBytesRo tag, char *out_loc, size_t cap, int allow_empty) {
    return icu_parse_locale_impl(tag, out_loc, cap, allow_empty, 0);
}

// Strict UTF-8 -> UTF-16 decoder (replacing invalid sequences with U+FFFD)
// that optionally emits an exact UTF-16 code-unit index -> UTF-8 byte offset
// map of length (u16_len + 1).
int32_t icu_internal_utf8_to_u16(
    IcuBytesRo src, UChar **out_buf, int32_t *out_len, int64_t **out_u16_to_u8) {
    if (!icu_internal_bytes_ro_valid(src) || out_buf == NULL || out_len == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    if (src.len > ICU_MAX_TEXT_BYTES) {
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_buf = NULL;
    *out_len = 0;
    if (out_u16_to_u8 != NULL) {
        *out_u16_to_u8 = NULL;
    }

    size_t max_u16 = (size_t)src.len + 1u;
    UChar *buf = (UChar *)malloc(max_u16 * sizeof(UChar));
    if (buf == NULL) {
        return ICU_ERR_INTERNAL;
    }
    int64_t *map = NULL;
    if (out_u16_to_u8 != NULL) {
        map = (int64_t *)malloc(max_u16 * sizeof(int64_t));
        if (map == NULL) {
            free(buf);
            return ICU_ERR_INTERNAL;
        }
    }

    int32_t u16_pos = 0;
    int64_t i       = 0;
    while (i < src.len) {
        int64_t  byte_start = i;
        uint8_t  b0         = src.data[i];
        uint32_t cp         = 0xFFFDu;

        if (b0 < 0x80u) {
            cp = b0;
            i += 1;
        } else if ((b0 & 0xE0u) == 0xC0u && i + 1 < src.len) {
            uint8_t b1 = src.data[i + 1];
            if ((b1 & 0xC0u) == 0x80u) {
                uint32_t v = ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)(b1 & 0x3Fu);
                if (v >= 0x80u) {
                    cp = v;
                    i += 2;
                } else {
                    i += 1;
                }
            } else {
                i += 1;
            }
        } else if ((b0 & 0xF0u) == 0xE0u && i + 2 < src.len) {
            uint8_t b1 = src.data[i + 1];
            uint8_t b2 = src.data[i + 2];
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
                uint32_t v = ((uint32_t)(b0 & 0x0Fu) << 12) |
                             ((uint32_t)(b1 & 0x3Fu) << 6) |
                             (uint32_t)(b2 & 0x3Fu);
                if (v >= 0x800u && !(v >= 0xD800u && v <= 0xDFFFu)) {
                    cp = v;
                    i += 3;
                } else {
                    i += 1;
                }
            } else {
                i += 1;
            }
        } else if ((b0 & 0xF8u) == 0xF0u && i + 3 < src.len) {
            uint8_t b1 = src.data[i + 1];
            uint8_t b2 = src.data[i + 2];
            uint8_t b3 = src.data[i + 3];
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
                uint32_t v = ((uint32_t)(b0 & 0x07u) << 18) |
                             ((uint32_t)(b1 & 0x3Fu) << 12) |
                             ((uint32_t)(b2 & 0x3Fu) << 6) |
                             (uint32_t)(b3 & 0x3Fu);
                if (v >= 0x10000u && v <= 0x10FFFFu) {
                    cp = v;
                    i += 4;
                } else {
                    i += 1;
                }
            } else {
                i += 1;
            }
        } else {
            i += 1;
        }

        if (cp <= 0xFFFFu) {
            if (map != NULL) {
                map[u16_pos] = byte_start;
            }
            buf[u16_pos++] = (UChar)cp;
        } else {
            uint32_t adj = cp - 0x10000u;
            if (map != NULL) {
                map[u16_pos]     = byte_start;
                map[u16_pos + 1] = byte_start;
            }
            buf[u16_pos++] = (UChar)(0xD800u | (adj >> 10));
            buf[u16_pos++] = (UChar)(0xDC00u | (adj & 0x3FFu));
        }
    }

    buf[u16_pos] = 0;
    if (map != NULL) {
        map[u16_pos] = src.len;
        *out_u16_to_u8 = map;
    }
    *out_buf = buf;
    *out_len = u16_pos;
    return ICU_ERR_OK;
}

int32_t icu_internal_u16_to_utf8_dst(
    const UChar *src, int32_t src_len, IcuBytesRw dst, int64_t *out_len) {
    if (out_len == NULL || !icu_internal_bytes_rw_valid(dst) || src_len < 0) {
        return ICU_ERR_INVALID_ARG;
    }
    if (src_len > 0 && src == NULL) {
        return ICU_ERR_INVALID_ARG;
    }

    // Pass 1: compute exact UTF-8 byte length.
    int64_t req = 0;
    for (int32_t i = 0; i < src_len; i++) {
        uint32_t c = src[i];
        if (c < 0x80u) {
            req += 1;
        } else if (c < 0x800u) {
            req += 2;
        } else if (c >= 0xD800u && c <= 0xDBFFu && i + 1 < src_len &&
                   src[i + 1] >= 0xDC00u && src[i + 1] <= 0xDFFFu) {
            req += 4;
            i++;
        } else {
            req += 3;
        }
    }

    *out_len = req;
    if (req > dst.len) {
        return ICU_ERR_BUFFER_TOO_SMALL;
    }

    // Pass 2: encode UTF-8 into dst.
    int64_t pos = 0;
    for (int32_t i = 0; i < src_len; i++) {
        uint32_t cp = src[i];
        if (cp >= 0xD800u && cp <= 0xDBFFu && i + 1 < src_len &&
            src[i + 1] >= 0xDC00u && src[i + 1] <= 0xDFFFu) {
            uint32_t lo = src[++i];
            cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
        } else if (cp >= 0xD800u && cp <= 0xDFFFu) {
            cp = 0xFFFDu;
        }

        if (cp < 0x80u) {
            dst.data[pos++] = (uint8_t)cp;
        } else if (cp < 0x800u) {
            dst.data[pos++] = (uint8_t)(0xC0u | (cp >> 6));
            dst.data[pos++] = (uint8_t)(0x80u | (cp & 0x3Fu));
        } else if (cp < 0x10000u) {
            dst.data[pos++] = (uint8_t)(0xE0u | (cp >> 12));
            dst.data[pos++] = (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu));
            dst.data[pos++] = (uint8_t)(0x80u | (cp & 0x3Fu));
        } else {
            dst.data[pos++] = (uint8_t)(0xF0u | (cp >> 18));
            dst.data[pos++] = (uint8_t)(0x80u | ((cp >> 12) & 0x3Fu));
            dst.data[pos++] = (uint8_t)(0x80u | ((cp >> 6) & 0x3Fu));
            dst.data[pos++] = (uint8_t)(0x80u | (cp & 0x3Fu));
        }
    }
    return ICU_ERR_OK;
}

int32_t icu_internal_u16_to_utf8_map(
    const UChar *src, int32_t src_len, uint32_t **out_map, int64_t *out_utf8_len) {
    if (out_map == NULL || out_utf8_len == NULL || src_len < 0) {
        return ICU_ERR_INVALID_ARG;
    }
    if (src_len > 0 && src == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    uint32_t *map = (uint32_t *)malloc((size_t)(src_len + 1) * sizeof(uint32_t));
    if (map == NULL) {
        return ICU_ERR_INTERNAL;
    }
    int64_t pos = 0;
    for (int32_t i = 0; i < src_len; i++) {
        map[i]     = (uint32_t)pos;
        uint32_t c = src[i];
        if (c < 0x80u) {
            pos += 1;
        } else if (c < 0x800u) {
            pos += 2;
        } else if (c >= 0xD800u && c <= 0xDBFFu && i + 1 < src_len &&
                   src[i + 1] >= 0xDC00u && src[i + 1] <= 0xDFFFu) {
            map[i + 1] = (uint32_t)pos;
            pos += 4;
            i++;
        } else {
            pos += 3;
        }
    }
    map[src_len]  = (uint32_t)pos;
    *out_map      = map;
    *out_utf8_len = pos;
    return ICU_ERR_OK;
}

// ============================================================================
// 1. Runtime & Locale metadata exports
// ============================================================================

int32_t icu_bridge_is_available(void) {
    return icu_internal_api()->loaded ? 1 : 0;
}

int32_t icu_bridge_version(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->u_getVersion == NULL || api->u_versionToString == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UVersionInfo ver;
    char         buf[32];
    memset(ver, 0, sizeof(ver));
    memset(buf, 0, sizeof(buf));
    api->u_getVersion(ver);
    api->u_versionToString(ver, buf);
    return icu_internal_copy_utf8(buf, (int64_t)strlen(buf), dst, out_len);
}

int32_t icu_bridge_default_locale(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->uloc_getDefault == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    const char *def = api->uloc_getDefault();
    if (def == NULL) {
        return ICU_ERR_INTERNAL;
    }
    if (api->uloc_toLanguageTag != NULL) {
        char       tag[ICU_MAX_LOCALE_BYTES];
        UErrorCode ec = ICU_U_ZERO_ERROR;
        int32_t    n  = api->uloc_toLanguageTag(def, tag, (int32_t)(sizeof(tag) - 1), 0, &ec);
        if (ICU_U_SUCCESS(ec) && n > 0 && (size_t)n < sizeof(tag)) {
            tag[n] = '\0';
            return icu_internal_copy_utf8(tag, (int64_t)n, dst, out_len);
        }
    }
    return icu_internal_copy_utf8(def, (int64_t)strlen(def), dst, out_len);
}

int32_t icu_bridge_default_time_zone(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->ucal_getDefaultTimeZone == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UChar      tz_u16[128];
    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = api->ucal_getDefaultTimeZone(tz_u16, 128, &ec);
    if (ICU_U_FAILURE(ec) || n < 0) {
        return ICU_ERR_INTERNAL;
    }
    return icu_internal_u16_to_utf8_dst(tz_u16, n, dst, out_len);
}

// Applies CLDR multi-territory alias replacement when ICU leaves deprecated
// region codes (e.g. "-SU" -> "-RU" / language-matched successor per UTS #35).
static void icu_fixup_bcp47_region_aliases(const IcuApi *api, char *bcp47, size_t cap) {
    char *p = strstr(bcp47, "-SU");
    if (p == NULL) {
        return;
    }
    char after = p[3];
    if (after != '\0' && after != '-') {
        return;
    }
    const char *repl = "RU";
    if (api->uloc_addLikelySubtags != NULL && api->uloc_getCountry != NULL) {
        char base[ICU_MAX_LOCALE_BYTES];
        size_t prefix_len = (size_t)(p - bcp47);
        if (prefix_len > 0 && prefix_len < sizeof(base)) {
            memcpy(base, bcp47, prefix_len);
            base[prefix_len] = '\0';
            char       likely[ICU_MAX_LOCALE_BYTES];
            char       ctry[16];
            UErrorCode ec = ICU_U_ZERO_ERROR;
            int32_t    ln = api->uloc_addLikelySubtags(base, likely, (int32_t)(sizeof(likely) - 1), &ec);
            if (ICU_U_SUCCESS(ec) && ln > 0 && (size_t)ln < sizeof(likely)) {
                likely[ln] = '\0';
                ec = ICU_U_ZERO_ERROR;
                int32_t cn = api->uloc_getCountry(likely, ctry, (int32_t)(sizeof(ctry) - 1), &ec);
                if (ICU_U_SUCCESS(ec) && cn == 2) {
                    ctry[2] = '\0';
                    static const char *const k_su[] = {
                        "RU", "AM", "AZ", "BY", "EE", "GE", "KZ",
                        "KG", "LV", "LT", "MD", "TJ", "TM", "UA", "UZ"
                    };
                    for (size_t i = 0; i < sizeof(k_su) / sizeof(k_su[0]); i++) {
                        if (strcmp(ctry, k_su[i]) == 0) {
                            repl = k_su[i];
                            break;
                        }
                    }
                }
            }
        }
    }
    (void)cap;
    p[1] = repl[0];
    p[2] = repl[1];
}

static int32_t icu_locale_transform(
    IcuBytesRo tag, int mode, int strict_bcp47, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->uloc_toLanguageTag == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_parse_locale_impl(tag, loc, sizeof(loc), 0, strict_bcp47);
    if (err != ICU_ERR_OK) {
        return err;
    }

    char       mid[ICU_MAX_LOCALE_BYTES];
    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = 0;

    if (mode == 0) {
        if (api->uloc_canonicalize == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        n = api->uloc_canonicalize(loc, mid, (int32_t)(sizeof(mid) - 1), &ec);
    } else if (mode == 1) {
        if (api->uloc_addLikelySubtags == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        n = api->uloc_addLikelySubtags(loc, mid, (int32_t)(sizeof(mid) - 1), &ec);
    } else {
        if (api->uloc_minimizeSubtags == NULL) {
            return ICU_ERR_UNAVAILABLE;
        }
        n = api->uloc_minimizeSubtags(loc, mid, (int32_t)(sizeof(mid) - 1), &ec);
    }
    if (ICU_U_FAILURE(ec) || n < 0 || (size_t)n >= sizeof(mid)) {
        return ICU_ERR_INTERNAL;
    }
    mid[n] = '\0';

    char bcp47[ICU_MAX_LOCALE_BYTES];
    ec = ICU_U_ZERO_ERROR;
    int32_t m = api->uloc_toLanguageTag(
        mid, bcp47, (int32_t)(sizeof(bcp47) - 1), strict_bcp47 ? 1 : 0, &ec);
    if (ICU_U_FAILURE(ec) || m < 0 || (size_t)m >= sizeof(bcp47)) {
        return strict_bcp47 ? ICU_ERR_INVALID_ARG : ICU_ERR_INTERNAL;
    }
    bcp47[m] = '\0';
    if (mode == 0) {
        icu_fixup_bcp47_region_aliases(api, bcp47, sizeof(bcp47));
    }
    return icu_internal_copy_utf8(bcp47, (int64_t)strlen(bcp47), dst, out_len);
}

int32_t icu_bridge_canonicalize_locale(IcuBytesRo tag, IcuBytesRw dst, int64_t *out_len) {
    return icu_locale_transform(tag, 0, 0, dst, out_len);
}

int32_t icu_bridge_locale_to_language_tag(IcuBytesRo tag, IcuBytesRw dst, int64_t *out_len) {
    return icu_locale_transform(tag, 0, 1, dst, out_len);
}

int32_t icu_bridge_likely_subtags(IcuBytesRo tag, IcuBytesRw dst, int64_t *out_len) {
    return icu_locale_transform(tag, 1, 0, dst, out_len);
}

int32_t icu_bridge_minimize_subtags(IcuBytesRo tag, IcuBytesRw dst, int64_t *out_len) {
    return icu_locale_transform(tag, 2, 0, dst, out_len);
}

static int icu_copy_ascii_token(IcuBytesRo src, char *dst, size_t cap, int allow_hyphen) {
    if (!icu_internal_bytes_ro_valid(src) || src.len <= 0 || (size_t)src.len >= cap) {
        return 0;
    }
    for (int64_t i = 0; i < src.len; i++) {
        uint8_t c = src.data[i];
        if (is_ascii_alnum(c) || (allow_hyphen && (c == '-' || c == '_'))) {
            dst[i] = (char)c;
        } else {
            return 0;
        }
    }
    dst[src.len] = '\0';
    return 1;
}

int32_t icu_bridge_locale_get_keyword(
    IcuBytesRo locale, IcuBytesRo key, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (out_len == NULL || !icu_internal_bytes_rw_valid(dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = 0;
    if (!api->loaded || api->uloc_getKeywordValue == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char key_buf[64];
    if (!icu_copy_ascii_token(key, key_buf, sizeof(key_buf), 0)) {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 0);
    if (err != ICU_ERR_OK) {
        return err;
    }

    const char *legacy_key = key_buf;
    if (api->uloc_toLegacyKey != NULL) {
        const char *mapped = api->uloc_toLegacyKey(key_buf);
        if (mapped != NULL && mapped[0] != '\0') {
            legacy_key = mapped;
        }
    }

    char       raw_val[128];
    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = api->uloc_getKeywordValue(
        loc, legacy_key, raw_val, (int32_t)(sizeof(raw_val) - 1), &ec);
    if (ICU_U_FAILURE(ec) || n < 0 || (size_t)n >= sizeof(raw_val)) {
        return ICU_ERR_INTERNAL;
    }
    raw_val[n] = '\0';
    if (n == 0) {
        return ICU_ERR_OK;
    }

    const char *result = raw_val;
    if (api->uloc_toUnicodeLocaleType != NULL) {
        const char *ukey = key_buf;
        if (api->uloc_toUnicodeLocaleKey != NULL) {
            const char *mk = api->uloc_toUnicodeLocaleKey(legacy_key);
            if (mk != NULL && mk[0] != '\0') {
                ukey = mk;
            }
        }
        const char *utype = api->uloc_toUnicodeLocaleType(ukey, raw_val);
        if (utype != NULL && utype[0] != '\0') {
            result = utype;
        }
    }
    return icu_internal_copy_utf8(result, (int64_t)strlen(result), dst, out_len);
}

int32_t icu_bridge_locale_set_keyword(
    IcuBytesRo locale, IcuBytesRo key, IcuBytesRo val, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (out_len == NULL || !icu_internal_bytes_rw_valid(dst) ||
        !icu_internal_bytes_ro_valid(val)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = 0;
    if (!api->loaded || api->uloc_setKeywordValue == NULL ||
        api->uloc_toLanguageTag == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char key_buf[64];
    if (!icu_copy_ascii_token(key, key_buf, sizeof(key_buf), 0)) {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 0);
    if (err != ICU_ERR_OK) {
        return err;
    }

    const char *legacy_key = key_buf;
    if (api->uloc_toLegacyKey != NULL) {
        const char *mapped = api->uloc_toLegacyKey(key_buf);
        if (mapped != NULL && mapped[0] != '\0') {
            legacy_key = mapped;
        }
    }

    char        val_buf[128];
    const char *legacy_val = "";
    if (val.len > 0) {
        if (!icu_copy_ascii_token(val, val_buf, sizeof(val_buf), 1)) {
            return ICU_ERR_INVALID_ARG;
        }
        legacy_val = val_buf;
        if (api->uloc_toLegacyType != NULL) {
            const char *ukey = key_buf;
            if (api->uloc_toUnicodeLocaleKey != NULL) {
                const char *mk = api->uloc_toUnicodeLocaleKey(legacy_key);
                if (mk != NULL && mk[0] != '\0') {
                    ukey = mk;
                }
            }
            const char *lt = api->uloc_toLegacyType(ukey, val_buf);
            if (lt != NULL && lt[0] != '\0') {
                legacy_val = lt;
            }
        }
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = api->uloc_setKeywordValue(
        legacy_key, legacy_val, loc, (int32_t)(sizeof(loc) - 1), &ec);
    if (ICU_U_FAILURE(ec) || n < 0 || (size_t)n >= sizeof(loc)) {
        return ICU_ERR_INVALID_ARG;
    }
    loc[n] = '\0';

    char bcp47[ICU_MAX_LOCALE_BYTES];
    ec = ICU_U_ZERO_ERROR;
    int32_t m = api->uloc_toLanguageTag(loc, bcp47, (int32_t)(sizeof(bcp47) - 1), 0, &ec);
    if (ICU_U_FAILURE(ec) || m < 0 || (size_t)m >= sizeof(bcp47)) {
        return ICU_ERR_INTERNAL;
    }
    bcp47[m] = '\0';
    return icu_internal_copy_utf8(bcp47, (int64_t)m, dst, out_len);
}

// ============================================================================
// 1b. Intl.supportedValuesOf enumerators (newline-delimited sorted UTF-8)
// ============================================================================

typedef struct {
    char **items;
    size_t len;
    size_t cap;
} IcuStrList;

static void strlist_free(IcuStrList *sl) {
    if (sl->items != NULL) {
        for (size_t i = 0; i < sl->len; i++) {
            free(sl->items[i]);
        }
        free(sl->items);
    }
    sl->items = NULL;
    sl->len   = 0;
    sl->cap   = 0;
}

static int strlist_push(IcuStrList *sl, const char *s, size_t n) {
    if (sl->len == sl->cap) {
        size_t next_cap = sl->cap == 0 ? 64u : sl->cap * 2u;
        char **grown = (char **)realloc(sl->items, next_cap * sizeof(char *));
        if (grown == NULL) {
            return 0;
        }
        sl->items = grown;
        sl->cap   = next_cap;
    }
    char *dup = (char *)malloc(n + 1u);
    if (dup == NULL) {
        return 0;
    }
    memcpy(dup, s, n);
    dup[n] = '\0';
    sl->items[sl->len++] = dup;
    return 1;
}

static int strlist_cmp(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static int32_t strlist_emit_sorted_unique(
    IcuStrList *sl, IcuBytesRw dst, int64_t *out_len) {
    if (out_len == NULL || !icu_internal_bytes_rw_valid(dst)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_len = 0;
    if (sl->len == 0) {
        return ICU_ERR_OK;
    }
    qsort(sl->items, sl->len, sizeof(char *), strlist_cmp);

    size_t unique_count = 0;
    int64_t total_bytes = 0;
    for (size_t i = 0; i < sl->len; i++) {
        if (unique_count > 0 && strcmp(sl->items[i], sl->items[unique_count - 1]) == 0) {
            free(sl->items[i]);
            sl->items[i] = NULL;
            continue;
        }
        if (unique_count > 0) {
            total_bytes += 1; // '\n'
        }
        total_bytes += (int64_t)strlen(sl->items[i]);
        sl->items[unique_count++] = sl->items[i];
    }
    sl->len = unique_count;
    *out_len = total_bytes;
    if (total_bytes > dst.len) {
        return ICU_ERR_BUFFER_TOO_SMALL;
    }
    int64_t pos = 0;
    for (size_t i = 0; i < unique_count; i++) {
        if (i > 0) {
            dst.data[pos++] = (uint8_t)'\n';
        }
        size_t n = strlen(sl->items[i]);
        memcpy(dst.data + pos, sl->items[i], n);
        pos += (int64_t)n;
    }
    return ICU_ERR_OK;
}

int32_t icu_bridge_supported_calendars(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->ucal_getKeywordValuesForLocale == NULL ||
        api->uenum_next == NULL || api->uenum_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *en = api->ucal_getKeywordValuesForLocale("calendar", "", 0, &ec);
    if (ICU_U_FAILURE(ec) || en == NULL) {
        return ICU_ERR_INTERNAL;
    }
    IcuStrList sl = {0};
    for (;;) {
        int32_t     len = 0;
        const char *s   = api->uenum_next(en, &len, &ec);
        if (ICU_U_FAILURE(ec) || s == NULL) {
            break;
        }
        if (len <= 0) {
            continue;
        }
        const char *canon = s;
        if (api->uloc_toUnicodeLocaleType != NULL) {
            const char *m = api->uloc_toUnicodeLocaleType("ca", s);
            if (m != NULL && m[0] != '\0') {
                canon = m;
            }
        }
        if (!strlist_push(&sl, canon, strlen(canon))) {
            api->uenum_close(en);
            strlist_free(&sl);
            return ICU_ERR_INTERNAL;
        }
    }
    api->uenum_close(en);
    int32_t rc = strlist_emit_sorted_unique(&sl, dst, out_len);
    strlist_free(&sl);
    return rc;
}

int32_t icu_bridge_supported_collations(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->ucol_getKeywordValues == NULL ||
        api->uenum_next == NULL || api->uenum_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *en = api->ucol_getKeywordValues("collation", &ec);
    if (ICU_U_FAILURE(ec) || en == NULL) {
        return ICU_ERR_INTERNAL;
    }
    IcuStrList sl = {0};
    for (;;) {
        int32_t     len = 0;
        const char *s   = api->uenum_next(en, &len, &ec);
        if (ICU_U_FAILURE(ec) || s == NULL) {
            break;
        }
        if (len <= 0 || strcmp(s, "standard") == 0 || strncmp(s, "search", 6) == 0) {
            continue;
        }
        const char *canon = s;
        if (api->uloc_toUnicodeLocaleType != NULL) {
            const char *m = api->uloc_toUnicodeLocaleType("co", s);
            if (m != NULL && m[0] != '\0') {
                canon = m;
            }
        }
        if (strcmp(canon, "standard") == 0 || strncmp(canon, "search", 6) == 0) {
            continue;
        }
        if (!strlist_push(&sl, canon, strlen(canon))) {
            api->uenum_close(en);
            strlist_free(&sl);
            return ICU_ERR_INTERNAL;
        }
    }
    api->uenum_close(en);
    int32_t rc = strlist_emit_sorted_unique(&sl, dst, out_len);
    strlist_free(&sl);
    return rc;
}

int32_t icu_bridge_supported_currencies(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->ucurr_openISOCurrencies == NULL ||
        api->uenum_next == NULL || api->uenum_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *en = api->ucurr_openISOCurrencies(0x7FFFFFFFu, &ec);
    if (ICU_U_FAILURE(ec) || en == NULL) {
        return ICU_ERR_INTERNAL;
    }
    IcuStrList sl = {0};
    for (;;) {
        int32_t     len = 0;
        const char *s   = api->uenum_next(en, &len, &ec);
        if (ICU_U_FAILURE(ec) || s == NULL) {
            break;
        }
        if (len != 3) {
            continue;
        }
        // Only include currencies that have an actual localized display name
        // so Intl.supportedValuesOf("currency") matches DisplayNames(fallback:"none").
        if (api->ucurr_getName != NULL) {
            UChar        cu[4] = {(UChar)(uint8_t)s[0], (UChar)(uint8_t)s[1], (UChar)(uint8_t)s[2], 0};
            UBool        ic    = 0;
            int32_t      rlen  = 0;
            UErrorCode   ec2   = ICU_U_ZERO_ERROR;
            const UChar *rn    = api->ucurr_getName(cu, "en_US", ICU_UCURR_LONG_NAME, &ic, &rlen, &ec2);
            if (ICU_U_FAILURE(ec2) || rn == NULL ||
                (rlen == 3 && rn[0] == cu[0] && rn[1] == cu[1] && rn[2] == cu[2])) {
                continue;
            }
        }
        if (!strlist_push(&sl, s, 3)) {
            api->uenum_close(en);
            strlist_free(&sl);
            return ICU_ERR_INTERNAL;
        }
    }
    api->uenum_close(en);
    int32_t rc = strlist_emit_sorted_unique(&sl, dst, out_len);
    strlist_free(&sl);
    return rc;
}

int32_t icu_bridge_supported_numbering_systems(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->unumsys_openAvailableNames == NULL ||
        api->uenum_next == NULL || api->uenum_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *en = api->unumsys_openAvailableNames(&ec);
    if (ICU_U_FAILURE(ec) || en == NULL) {
        return ICU_ERR_INTERNAL;
    }
    IcuStrList sl = {0};
    for (;;) {
        int32_t     len = 0;
        const char *s   = api->uenum_next(en, &len, &ec);
        if (ICU_U_FAILURE(ec) || s == NULL) {
            break;
        }
        if (len <= 0) {
            continue;
        }
        if (api->unumsys_openByName != NULL && api->unumsys_isAlgorithmic != NULL &&
            api->unumsys_close != NULL) {
            UErrorCode ec2 = ICU_U_ZERO_ERROR;
            void      *ns  = api->unumsys_openByName(s, &ec2);
            if (ns != NULL) {
                UBool is_alg = api->unumsys_isAlgorithmic(ns);
                api->unumsys_close(ns);
                if (is_alg) {
                    continue;
                }
            }
        }
        if (!strlist_push(&sl, s, (size_t)len)) {
            api->uenum_close(en);
            strlist_free(&sl);
            return ICU_ERR_INTERNAL;
        }
    }
    api->uenum_close(en);
    int32_t rc = strlist_emit_sorted_unique(&sl, dst, out_len);
    strlist_free(&sl);
    return rc;
}

static int is_excluded_ecma_timezone(const char *s) {
    return strcmp(s, "Etc/Unknown") == 0 ||
           strcmp(s, "Etc/UTC") == 0 ||
           strcmp(s, "Etc/GMT") == 0 ||
           strcmp(s, "Factory") == 0;
}

int32_t icu_bridge_supported_time_zones(IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->uenum_next == NULL || api->uenum_close == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *en = NULL;
    int        is_precanon = 0;
    if (api->ucal_openTimeZoneIDEnumeration != NULL) {
        en = api->ucal_openTimeZoneIDEnumeration(
            ICU_UCAL_ZONE_TYPE_CANONICAL, NULL, NULL, &ec);
        is_precanon = 1;
    } else if (api->ucal_openTimeZones != NULL) {
        en = api->ucal_openTimeZones(&ec);
    } else {
        return ICU_ERR_UNAVAILABLE;
    }
    if (ICU_U_FAILURE(ec) || en == NULL) {
        return ICU_ERR_INTERNAL;
    }

    IcuStrList sl = {0};
    if (!strlist_push(&sl, "UTC", 3)) {
        api->uenum_close(en);
        return ICU_ERR_INTERNAL;
    }
    for (;;) {
        int32_t     len = 0;
        const char *s   = api->uenum_next(en, &len, &ec);
        if (ICU_U_FAILURE(ec) || s == NULL) {
            break;
        }
        if (len <= 0 || is_excluded_ecma_timezone(s)) {
            continue;
        }
        if (!is_precanon && api->ucal_getCanonicalTimeZoneID != NULL) {
            UChar  in_u16[128];
            UChar  out_u16[128];
            if (len >= 128) {
                continue;
            }
            for (int32_t i = 0; i < len; i++) {
                in_u16[i] = (UChar)(uint8_t)s[i];
            }
            UBool      is_sys = 0;
            UErrorCode ec2    = ICU_U_ZERO_ERROR;
            int32_t    cn     = api->ucal_getCanonicalTimeZoneID(
                in_u16, len, out_u16, 128, &is_sys, &ec2);
            if (ICU_U_FAILURE(ec2) || cn <= 0 || cn >= 128) {
                continue;
            }
            char cbuf[128];
            for (int32_t i = 0; i < cn; i++) {
                cbuf[i] = (char)(out_u16[i] & 0x7Fu);
            }
            cbuf[cn] = '\0';
            if (is_excluded_ecma_timezone(cbuf)) {
                continue;
            }
            if (!strlist_push(&sl, cbuf, (size_t)cn)) {
                api->uenum_close(en);
                strlist_free(&sl);
                return ICU_ERR_INTERNAL;
            }
        } else {
            if (!strlist_push(&sl, s, (size_t)len)) {
                api->uenum_close(en);
                strlist_free(&sl);
                return ICU_ERR_INTERNAL;
            }
        }
    }
    api->uenum_close(en);
    int32_t rc = strlist_emit_sorted_unique(&sl, dst, out_len);
    strlist_free(&sl);
    return rc;
}

int32_t icu_bridge_locale_part(
    IcuBytesRo tag, int32_t part_kind, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded) {
        return ICU_ERR_UNAVAILABLE;
    }
    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(tag, loc, sizeof(loc), 0);
    if (err != ICU_ERR_OK) {
        return err;
    }

    Fn_uloc_getPart fn = NULL;
    if (part_kind == 0) {
        fn = api->uloc_getLanguage;
    } else if (part_kind == 1) {
        fn = api->uloc_getScript;
    } else if (part_kind == 2) {
        fn = api->uloc_getCountry;
    } else if (part_kind == 3) {
        fn = api->uloc_getVariant;
    } else {
        return ICU_ERR_INVALID_ARG;
    }
    if (fn == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char       buf[128];
    UErrorCode ec = ICU_U_ZERO_ERROR;
    int32_t    n  = fn(loc, buf, (int32_t)(sizeof(buf) - 1), &ec);
    if (ICU_U_FAILURE(ec) || n < 0 || (size_t)n >= sizeof(buf)) {
        return ICU_ERR_INTERNAL;
    }
    buf[n] = '\0';
    return icu_internal_copy_utf8(buf, (int64_t)n, dst, out_len);
}

// ============================================================================
// 2. Collator exports
// ============================================================================

int32_t icu_bridge_collator_open(
    IcuBytesRo locale,
    int32_t    sensitivity,
    int32_t    numeric,
    int32_t    case_first,
    int32_t    ignore_punctuation,
    uint32_t  *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->ucol_open == NULL || api->ucol_close == NULL ||
        api->ucol_setAttribute == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec   = ICU_U_ZERO_ERROR;
    void      *coll = api->ucol_open(loc, &ec);
    if (ICU_U_FAILURE(ec) || coll == NULL) {
        return ICU_ERR_INTERNAL;
    }

    // Sensitivity: 0=Variant, 1=Base, 2=Accent, 3=Case
    int32_t strength   = ICU_UCOL_TERTIARY;
    int32_t case_level = ICU_UCOL_OFF;
    if (sensitivity == 1) {
        strength = ICU_UCOL_PRIMARY;
    } else if (sensitivity == 2) {
        strength = ICU_UCOL_SECONDARY;
    } else if (sensitivity == 3) {
        strength   = ICU_UCOL_PRIMARY;
        case_level = ICU_UCOL_ON;
    } else if (sensitivity != 0) {
        api->ucol_close(coll);
        return ICU_ERR_INVALID_ARG;
    }

    ec = ICU_U_ZERO_ERROR;
    api->ucol_setAttribute(coll, ICU_UCOL_NORMALIZATION_MODE, ICU_UCOL_ON, &ec);
    api->ucol_setAttribute(coll, ICU_UCOL_STRENGTH, strength, &ec);
    api->ucol_setAttribute(coll, ICU_UCOL_CASE_LEVEL, case_level, &ec);
    api->ucol_setAttribute(
        coll, ICU_UCOL_NUMERIC_COLLATION, numeric ? ICU_UCOL_ON : ICU_UCOL_OFF, &ec);

    // case_first: 0=None, 1=Upper, 2=Lower
    int32_t cf_val = ICU_UCOL_OFF;
    if (case_first == 1) {
        cf_val = ICU_UCOL_UPPER_FIRST;
    } else if (case_first == 2) {
        cf_val = ICU_UCOL_LOWER_FIRST;
    } else if (case_first != 0) {
        api->ucol_close(coll);
        return ICU_ERR_INVALID_ARG;
    }
    api->ucol_setAttribute(coll, ICU_UCOL_CASE_FIRST, cf_val, &ec);
    api->ucol_setAttribute(
        coll,
        ICU_UCOL_ALTERNATE_HANDLING,
        ignore_punctuation ? ICU_UCOL_SHIFTED : ICU_UCOL_NON_IGNORABLE,
        &ec);

    if (ICU_U_FAILURE(ec)) {
        api->ucol_close(coll);
        return ICU_ERR_INTERNAL;
    }

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_COLLATOR, coll);
    if (h == 0u) {
        api->ucol_close(coll);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_collator_close(uint32_t handle) {
    const IcuApi *api  = icu_internal_api();
    void         *coll = icu_internal_handle_get(handle, ICU_KIND_COLLATOR);
    if (coll == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_COLLATOR);
    if (api->ucol_close != NULL) {
        api->ucol_close(coll);
    }
}

int32_t icu_bridge_collator_compare(
    uint32_t handle, IcuBytesRo a, IcuBytesRo b, int32_t *out_cmp) {
    const IcuApi *api = icu_internal_api();
    if (out_cmp == NULL || !icu_internal_bytes_ro_valid(a) || !icu_internal_bytes_ro_valid(b)) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_cmp = 0;
    if (a.len > ICU_MAX_TEXT_BYTES || b.len > ICU_MAX_TEXT_BYTES) {
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    void *coll = icu_internal_handle_get(handle, ICU_KIND_COLLATOR);
    if (coll == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    if (api->ucol_strcollUTF8 != NULL) {
        const char *pa = a.len > 0 ? (const char *)a.data : "";
        const char *pb = b.len > 0 ? (const char *)b.data : "";
        UErrorCode  ec = ICU_U_ZERO_ERROR;
        int32_t     r  = api->ucol_strcollUTF8(
            coll, pa, (int32_t)a.len, pb, (int32_t)b.len, &ec);
        if (ICU_U_FAILURE(ec)) {
            return ICU_ERR_INTERNAL;
        }
        *out_cmp = r < 0 ? -1 : (r > 0 ? 1 : 0);
        return ICU_ERR_OK;
    }

    if (api->ucol_strcoll == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    UChar  *ua  = NULL;
    UChar  *ub  = NULL;
    int32_t la  = 0;
    int32_t lb  = 0;
    int32_t err = icu_internal_utf8_to_u16(a, &ua, &la, NULL);
    if (err != ICU_ERR_OK) {
        return err;
    }
    err = icu_internal_utf8_to_u16(b, &ub, &lb, NULL);
    if (err != ICU_ERR_OK) {
        free(ua);
        return err;
    }
    int32_t r = api->ucol_strcoll(coll, ua, la, ub, lb);
    free(ua);
    free(ub);
    *out_cmp = r < 0 ? -1 : (r > 0 ? 1 : 0);
    return ICU_ERR_OK;
}

// ============================================================================
// 9. Segmenter (BreakIterator UAX #29) exports
// ============================================================================

int32_t icu_bridge_segmenter_open(
    IcuBytesRo locale, int32_t granularity, uint32_t *out_handle) {
    const IcuApi *api = icu_internal_api();
    if (out_handle == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_handle = 0;
    if (!api->loaded || api->ubrk_open == NULL || api->ubrk_close == NULL ||
        api->ubrk_setText == NULL || api->ubrk_first == NULL || api->ubrk_next == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    int32_t brk_type = ICU_UBRK_CHARACTER;
    if (granularity == 0) {
        brk_type = ICU_UBRK_CHARACTER;
    } else if (granularity == 1) {
        brk_type = ICU_UBRK_WORD;
    } else if (granularity == 2) {
        brk_type = ICU_UBRK_SENTENCE;
    } else {
        return ICU_ERR_INVALID_ARG;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    void      *bi = api->ubrk_open(brk_type, loc, NULL, 0, &ec);
    if (ICU_U_FAILURE(ec) || bi == NULL) {
        return ICU_ERR_INTERNAL;
    }

    IcuSegmenterState *st = (IcuSegmenterState *)calloc(1, sizeof(IcuSegmenterState));
    if (st == NULL) {
        api->ubrk_close(bi);
        return ICU_ERR_INTERNAL;
    }
    st->bi          = bi;
    st->granularity = granularity;

    uint32_t h = icu_internal_handle_alloc(ICU_KIND_SEGMENTER, st);
    if (h == 0u) {
        api->ubrk_close(bi);
        free(st);
        return ICU_ERR_LIMIT_EXCEEDED;
    }
    *out_handle = h;
    return ICU_ERR_OK;
}

void icu_bridge_segmenter_close(uint32_t handle) {
    const IcuApi      *api = icu_internal_api();
    IcuSegmenterState *st  = (IcuSegmenterState *)icu_internal_handle_get(
        handle, ICU_KIND_SEGMENTER);
    if (st == NULL) {
        return;
    }
    icu_internal_handle_free(handle, ICU_KIND_SEGMENTER);
    if (st->bi != NULL && api->ubrk_close != NULL) {
        api->ubrk_close(st->bi);
    }
    free(st->u16_buf);
    free(st->u16_to_u8);
    free(st);
}

int32_t icu_bridge_segmenter_set_text(uint32_t handle, IcuBytesRo text) {
    const IcuApi      *api = icu_internal_api();
    IcuSegmenterState *st  = (IcuSegmenterState *)icu_internal_handle_get(
        handle, ICU_KIND_SEGMENTER);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }

    UChar   *u16     = NULL;
    int64_t *map     = NULL;
    int32_t  u16_len = 0;
    int32_t  err     = icu_internal_utf8_to_u16(text, &u16, &u16_len, &map);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UErrorCode ec = ICU_U_ZERO_ERROR;
    api->ubrk_setText(st->bi, u16, u16_len, &ec);
    if (ICU_U_FAILURE(ec)) {
        free(u16);
        free(map);
        return ICU_ERR_INTERNAL;
    }

    free(st->u16_buf);
    free(st->u16_to_u8);
    st->u16_buf   = u16;
    st->u16_len   = u16_len;
    st->u16_to_u8 = map;
    st->prev_u16  = api->ubrk_first(st->bi);
    st->has_text  = 1;
    return ICU_ERR_OK;
}

int32_t icu_bridge_segmenter_next(
    uint32_t handle,
    int64_t *out_start,
    int64_t *out_end,
    int32_t *out_is_word_like,
    int32_t *out_has_next) {
    const IcuApi *api = icu_internal_api();
    if (out_start == NULL || out_end == NULL || out_is_word_like == NULL ||
        out_has_next == NULL) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_start        = 0;
    *out_end          = 0;
    *out_is_word_like = 0;
    *out_has_next     = 0;

    IcuSegmenterState *st = (IcuSegmenterState *)icu_internal_handle_get(
        handle, ICU_KIND_SEGMENTER);
    if (st == NULL) {
        return ICU_ERR_INVALID_HANDLE;
    }
    if (!st->has_text || st->prev_u16 == ICU_UBRK_DONE) {
        return ICU_ERR_OK;
    }

    int32_t next_u16 = api->ubrk_next(st->bi);
    if (next_u16 == ICU_UBRK_DONE || next_u16 < st->prev_u16 || next_u16 > st->u16_len) {
        st->prev_u16 = ICU_UBRK_DONE;
        return ICU_ERR_OK;
    }

    *out_start = st->u16_to_u8[st->prev_u16];
    *out_end   = st->u16_to_u8[next_u16];
    if (st->granularity == 1 && api->ubrk_getRuleStatus != NULL) {
        int32_t status = api->ubrk_getRuleStatus(st->bi);
        *out_is_word_like = status >= ICU_UBRK_WORD_NONE_LIMIT ? 1 : 0;
    }
    *out_has_next = 1;
    st->prev_u16  = next_u16;
    return ICU_ERR_OK;
}

// ============================================================================
// 10. Unicode normalization (NFC/NFD/NFKC/NFKD) & locale-aware case folding
// ============================================================================

static const void *icu_get_normalizer(const IcuApi *api, int32_t form, UErrorCode *ec) {
    if (form == 0 && api->unorm2_getNFCInstance != NULL) {
        return api->unorm2_getNFCInstance(ec);
    }
    if (form == 1 && api->unorm2_getNFDInstance != NULL) {
        return api->unorm2_getNFDInstance(ec);
    }
    if (form == 2 && api->unorm2_getNFKCInstance != NULL) {
        return api->unorm2_getNFKCInstance(ec);
    }
    if (form == 3 && api->unorm2_getNFKDInstance != NULL) {
        return api->unorm2_getNFKDInstance(ec);
    }
    return NULL;
}

int32_t icu_bridge_normalize(
    int32_t form, IcuBytesRo src, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->unorm2_normalize == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }
    if (form < 0 || form > 3) {
        return ICU_ERR_INVALID_ARG;
    }

    UErrorCode  ec    = ICU_U_ZERO_ERROR;
    const void *norm2 = icu_get_normalizer(api, form, &ec);
    if (ICU_U_FAILURE(ec) || norm2 == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UChar  *u16     = NULL;
    int32_t u16_len = 0;
    int32_t err     = icu_internal_utf8_to_u16(src, &u16, &u16_len, NULL);
    if (err != ICU_ERR_OK) {
        return err;
    }

    int32_t cap = u16_len + 64;
    UChar  *out = (UChar *)malloc((size_t)(cap + 1) * sizeof(UChar));
    if (out == NULL) {
        free(u16);
        return ICU_ERR_INTERNAL;
    }

    ec = ICU_U_ZERO_ERROR;
    int32_t req = api->unorm2_normalize(norm2, u16, u16_len, out, cap, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        UChar *grown = (UChar *)realloc(out, (size_t)(req + 1) * sizeof(UChar));
        if (grown == NULL) {
            free(out);
            free(u16);
            return ICU_ERR_INTERNAL;
        }
        out = grown;
        ec  = ICU_U_ZERO_ERROR;
        req = api->unorm2_normalize(norm2, u16, u16_len, out, req + 1, &ec);
    }
    free(u16);

    if (ICU_U_FAILURE(ec) || req < 0) {
        free(out);
        return ICU_ERR_INTERNAL;
    }

    err = icu_internal_u16_to_utf8_dst(out, req, dst, out_len);
    free(out);
    return err;
}

int32_t icu_bridge_is_normalized(int32_t form, IcuBytesRo src, int32_t *out_res) {
    const IcuApi *api = icu_internal_api();
    if (out_res == NULL || form < 0 || form > 3) {
        return ICU_ERR_INVALID_ARG;
    }
    *out_res = 0;
    if (!api->loaded || api->unorm2_isNormalized == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UErrorCode  ec    = ICU_U_ZERO_ERROR;
    const void *norm2 = icu_get_normalizer(api, form, &ec);
    if (ICU_U_FAILURE(ec) || norm2 == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    UChar  *u16     = NULL;
    int32_t u16_len = 0;
    int32_t err     = icu_internal_utf8_to_u16(src, &u16, &u16_len, NULL);
    if (err != ICU_ERR_OK) {
        return err;
    }

    ec = ICU_U_ZERO_ERROR;
    UBool ok = api->unorm2_isNormalized(norm2, u16, u16_len, &ec);
    free(u16);
    if (ICU_U_FAILURE(ec)) {
        return ICU_ERR_INTERNAL;
    }
    *out_res = ok ? 1 : 0;
    return ICU_ERR_OK;
}

static int32_t icu_case_map(
    int is_upper, IcuBytesRo locale, IcuBytesRo src, IcuBytesRw dst, int64_t *out_len) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded) {
        return ICU_ERR_UNAVAILABLE;
    }
    Fn_u_strToUpper fn = is_upper ? api->u_strToUpper : api->u_strToLower;
    if (fn == NULL) {
        return ICU_ERR_UNAVAILABLE;
    }

    char    loc[ICU_MAX_LOCALE_BYTES];
    int32_t err = icu_internal_parse_locale(locale, loc, sizeof(loc), 1);
    if (err != ICU_ERR_OK) {
        return err;
    }

    UChar  *u16     = NULL;
    int32_t u16_len = 0;
    err = icu_internal_utf8_to_u16(src, &u16, &u16_len, NULL);
    if (err != ICU_ERR_OK) {
        return err;
    }

    int32_t cap = u16_len + 64;
    UChar  *out = (UChar *)malloc((size_t)(cap + 1) * sizeof(UChar));
    if (out == NULL) {
        free(u16);
        return ICU_ERR_INTERNAL;
    }

    UErrorCode ec  = ICU_U_ZERO_ERROR;
    int32_t    req = fn(out, cap, u16, u16_len, loc, &ec);
    if (ec == ICU_U_BUFFER_OVERFLOW_ERROR && req >= 0) {
        UChar *grown = (UChar *)realloc(out, (size_t)(req + 1) * sizeof(UChar));
        if (grown == NULL) {
            free(out);
            free(u16);
            return ICU_ERR_INTERNAL;
        }
        out = grown;
        ec  = ICU_U_ZERO_ERROR;
        req = fn(out, req + 1, u16, u16_len, loc, &ec);
    }
    free(u16);

    if (ICU_U_FAILURE(ec) || req < 0) {
        free(out);
        return ICU_ERR_INTERNAL;
    }

    err = icu_internal_u16_to_utf8_dst(out, req, dst, out_len);
    free(out);
    return err;
}

int32_t icu_bridge_to_upper(
    IcuBytesRo locale, IcuBytesRo src, IcuBytesRw dst, int64_t *out_len) {
    return icu_case_map(1, locale, src, dst, out_len);
}

int32_t icu_bridge_to_lower(
    IcuBytesRo locale, IcuBytesRo src, IcuBytesRw dst, int64_t *out_len) {
    return icu_case_map(0, locale, src, dst, out_len);
}
