// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// shim/icu_bridge.c - Dynamic System ICU loader (`icu.dll` on Windows,
// `libicuuc`/`libicui18n` on Linux, `libicucore.dylib` on macOS), generational
// handle table, UTF-8/UTF-16 conversion, locale metadata, Collator, Segmenter,
// Unicode normalization, and locale-aware case folding.

#include "icu_bridge_internal.h"
#include <stdio.h>
#ifndef _WIN32
#include <pthread.h>
#endif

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

// Quirk(Linux-ICU): distros ship versioned libicuuc.so.N and _N symbols without unversioned names.
// Cost: dlopen or dlsym fails on stock Linux systems without descending suffix probing.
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

    ICU_LOAD_UC(u_getPropertyEnum, "u_getPropertyEnum");
    ICU_LOAD_UC(u_getPropertyValueEnum, "u_getPropertyValueEnum");
    ICU_LOAD_UC(u_getPropertyValueName, "u_getPropertyValueName");
    ICU_LOAD_UC(u_hasBinaryProperty, "u_hasBinaryProperty");
    ICU_LOAD_UC(u_getIntPropertyValue, "u_getIntPropertyValue");
    ICU_LOAD_UC(u_charType, "u_charType");
    ICU_LOAD_UC(uscript_hasScript, "uscript_hasScript");
    ICU_LOAD_UC(u_foldCase, "u_foldCase");
    ICU_LOAD_UC(u_toupper, "u_toupper");
    ICU_LOAD_UC(u_tolower, "u_tolower");
    ICU_LOAD_UC(u_totitle, "u_totitle");
    ICU_LOAD_UC(uset_openEmpty, "uset_openEmpty");
    ICU_LOAD_UC(uset_openPattern, "uset_openPattern");
    ICU_LOAD_UC(uset_close, "uset_close");
    ICU_LOAD_UC(uset_freeze, "uset_freeze");
    ICU_LOAD_UC(uset_applyIntPropertyValue, "uset_applyIntPropertyValue");
    ICU_LOAD_UC(uset_size, "uset_size");
    ICU_LOAD_UC(uset_contains, "uset_contains");
    ICU_LOAD_UC(uset_containsString, "uset_containsString");

    g_api.prop_script      = -1;
    g_api.prop_id_start    = -1;
    g_api.prop_id_continue = -1;
    if (g_api.u_getPropertyEnum != NULL) {
        g_api.prop_script      = g_api.u_getPropertyEnum("Script");
        g_api.prop_id_start    = g_api.u_getPropertyEnum("ID_Start");
        g_api.prop_id_continue = g_api.u_getPropertyEnum("ID_Continue");
    }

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
// Cross-platform static mutex helper
// ============================================================================

#ifdef _WIN32
typedef SRWLOCK IcuMutex;
#define ICU_MUTEX_INIT SRWLOCK_INIT
static void icu_mutex_lock(IcuMutex *m) {
    AcquireSRWLockExclusive(m);
}
static void icu_mutex_unlock(IcuMutex *m) {
    ReleaseSRWLockExclusive(m);
}
#else
typedef pthread_mutex_t IcuMutex;
#define ICU_MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
static void icu_mutex_lock(IcuMutex *m) {
    pthread_mutex_lock(m);
}
static void icu_mutex_unlock(IcuMutex *m) {
    pthread_mutex_unlock(m);
}
#endif

// ============================================================================
// Generational handle pool: handle = (gen << 16) | (slot + 1)
// ============================================================================

typedef struct {
    void    *ptr;
    uint16_t gen;
    uint8_t  kind;
    uint8_t  in_use;
} IcuHandleSlot;

// Defense(handles-lock): g_handles alloc, get, and free are serialized by g_handles_lock.
// Cost: concurrent multi-threaded handle use causes data races and use-after-free.
static IcuHandleSlot g_handles[ICU_MAX_HANDLES];
static IcuMutex      g_handles_lock = ICU_MUTEX_INIT;

uint32_t icu_internal_handle_alloc(int kind, void *ptr) {
    if (ptr == NULL || kind <= ICU_KIND_NONE) {
        return 0;
    }
    uint32_t handle = 0;
    icu_mutex_lock(&g_handles_lock);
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
            handle              = ((uint32_t)next_gen << 16) | (i + 1u);
            break;
        }
    }
    icu_mutex_unlock(&g_handles_lock);
    return handle;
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
    icu_mutex_lock(&g_handles_lock);
    IcuHandleSlot *slot = &g_handles[idx - 1u];
    void          *ptr  = NULL;
    if (slot->in_use && slot->gen == gen && slot->kind == (uint8_t)expected_kind) {
        ptr = slot->ptr;
    }
    icu_mutex_unlock(&g_handles_lock);
    return ptr;
}

void *icu_internal_handle_take(uint32_t handle, int expected_kind) {
    if (handle == 0u) {
        return NULL;
    }
    uint32_t idx = (handle & 0xFFFFu);
    uint16_t gen = (uint16_t)(handle >> 16);
    if (idx == 0u || idx > ICU_MAX_HANDLES || gen == 0u) {
        return NULL;
    }
    icu_mutex_lock(&g_handles_lock);
    IcuHandleSlot *slot = &g_handles[idx - 1u];
    void          *ptr  = NULL;
    if (slot->in_use && slot->gen == gen && slot->kind == (uint8_t)expected_kind) {
        ptr          = slot->ptr;
        slot->ptr    = NULL;
        slot->kind   = ICU_KIND_NONE;
        slot->in_use = 0;
        slot->gen    = (uint16_t)(slot->gen + 1u);
        if (slot->gen == 0u) {
            slot->gen = 1u;
        }
    }
    icu_mutex_unlock(&g_handles_lock);
    return ptr;
}

// ============================================================================
// Slice validation, locale parsing, and UTF-8 <-> UTF-16 helpers
// ============================================================================

// Defense(slice-abi): reject negative len and NULL pointer with len > 0 across the C ABI boundary.
// Cost: malformed slices trigger undefined behavior or segfaults inside memcpy and ICU calls.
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
    void         *coll = icu_internal_handle_take(handle, ICU_KIND_COLLATOR);
    if (coll == NULL) {
        return;
    }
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
    IcuSegmenterState *st  = (IcuSegmenterState *)icu_internal_handle_take(
        handle, ICU_KIND_SEGMENTER);
    if (st == NULL) {
        return;
    }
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

// ============================================================================
// 5. ECMA-262 RegExp Unicode properties, /v string properties, and case folding
// ============================================================================

typedef struct {
    const char *name;
    uint32_t    mask;
} IcuGcEntry;

// Exact ECMA-262 Table 67 General_Category value names and aliases mapped to
// ICU UCharCategory bitmasks (`1u << u_charType(cp)`).
static const IcuGcEntry k_ecma_gc_table[] = {
    {"C",                     0x00078001u},
    {"Other",                 0x00078001u},
    {"Cc",                    0x00008000u},
    {"Control",               0x00008000u},
    {"cntrl",                 0x00008000u},
    {"Cf",                    0x00010000u},
    {"Format",                0x00010000u},
    {"Cn",                    0x00000001u},
    {"Unassigned",            0x00000001u},
    {"Co",                    0x00020000u},
    {"Private_Use",           0x00020000u},
    {"Cs",                    0x00040000u},
    {"Surrogate",             0x00040000u},
    {"L",                     0x0000003Eu},
    {"Letter",                0x0000003Eu},
    {"LC",                    0x0000000Eu},
    {"Cased_Letter",          0x0000000Eu},
    {"Ll",                    0x00000004u},
    {"Lowercase_Letter",      0x00000004u},
    {"Lm",                    0x00000010u},
    {"Modifier_Letter",       0x00000010u},
    {"Lo",                    0x00000020u},
    {"Other_Letter",          0x00000020u},
    {"Lt",                    0x00000008u},
    {"Titlecase_Letter",      0x00000008u},
    {"Lu",                    0x00000002u},
    {"Uppercase_Letter",      0x00000002u},
    {"M",                     0x000001C0u},
    {"Mark",                  0x000001C0u},
    {"Combining_Mark",        0x000001C0u},
    {"Mc",                    0x00000100u},
    {"Spacing_Mark",          0x00000100u},
    {"Me",                    0x00000080u},
    {"Enclosing_Mark",        0x00000080u},
    {"Mn",                    0x00000040u},
    {"Nonspacing_Mark",       0x00000040u},
    {"N",                     0x00000E00u},
    {"Number",                0x00000E00u},
    {"Nd",                    0x00000200u},
    {"Decimal_Number",        0x00000200u},
    {"digit",                 0x00000200u},
    {"Nl",                    0x00000400u},
    {"Letter_Number",         0x00000400u},
    {"No",                    0x00000800u},
    {"Other_Number",          0x00000800u},
    {"P",                     0x30F80000u},
    {"Punctuation",           0x30F80000u},
    {"punct",                 0x30F80000u},
    {"Pc",                    0x00400000u},
    {"Connector_Punctuation", 0x00400000u},
    {"Pd",                    0x00080000u},
    {"Dash_Punctuation",      0x00080000u},
    {"Pe",                    0x00200000u},
    {"Close_Punctuation",     0x00200000u},
    {"Pf",                    0x20000000u},
    {"Final_Punctuation",     0x20000000u},
    {"Pi",                    0x10000000u},
    {"Initial_Punctuation",   0x10000000u},
    {"Po",                    0x00800000u},
    {"Other_Punctuation",     0x00800000u},
    {"Ps",                    0x00100000u},
    {"Open_Punctuation",      0x00100000u},
    {"S",                     0x0F000000u},
    {"Symbol",                0x0F000000u},
    {"Sc",                    0x02000000u},
    {"Currency_Symbol",       0x02000000u},
    {"Sk",                    0x04000000u},
    {"Modifier_Symbol",       0x04000000u},
    {"Sm",                    0x01000000u},
    {"Math_Symbol",           0x01000000u},
    {"So",                    0x08000000u},
    {"Other_Symbol",          0x08000000u},
    {"Z",                     0x00007000u},
    {"Separator",             0x00007000u},
    {"Zl",                    0x00002000u},
    {"Line_Separator",        0x00002000u},
    {"Zp",                    0x00004000u},
    {"Paragraph_Separator",   0x00004000u},
    {"Zs",                    0x00001000u},
    {"Space_Separator",       0x00001000u}
};

typedef struct {
    const char *alias;
    const char *canonical;
} IcuBinPropEntry;

// Defense(ecma262-allowlist): restrict lookups to ECMA-262 Table 66 binary properties only.
// Cost: ICU-only properties like Age or Block bypass RegExp SyntaxError checks.
static const IcuBinPropEntry k_ecma_bin_props[] = {
    {"ASCII_Hex_Digit",              "ASCII_Hex_Digit"},
    {"AHex",                         "ASCII_Hex_Digit"},
    {"Alphabetic",                   "Alphabetic"},
    {"Alpha",                        "Alphabetic"},
    {"Bidi_Control",                 "Bidi_Control"},
    {"Bidi_C",                       "Bidi_Control"},
    {"Bidi_Mirrored",                "Bidi_Mirrored"},
    {"Bidi_M",                       "Bidi_Mirrored"},
    {"Case_Ignorable",               "Case_Ignorable"},
    {"CI",                           "Case_Ignorable"},
    {"Cased",                        "Cased"},
    {"Changes_When_Casefolded",      "Changes_When_Casefolded"},
    {"CWCF",                         "Changes_When_Casefolded"},
    {"Changes_When_Casemapped",      "Changes_When_Casemapped"},
    {"CWCM",                         "Changes_When_Casemapped"},
    {"Changes_When_Lowercased",      "Changes_When_Lowercased"},
    {"CWL",                          "Changes_When_Lowercased"},
    {"Changes_When_NFKC_Casefolded", "Changes_When_NFKC_Casefolded"},
    {"CWKCF",                        "Changes_When_NFKC_Casefolded"},
    {"Changes_When_Titlecased",      "Changes_When_Titlecased"},
    {"CWT",                          "Changes_When_Titlecased"},
    {"Changes_When_Uppercased",      "Changes_When_Uppercased"},
    {"CWU",                          "Changes_When_Uppercased"},
    {"Dash",                         "Dash"},
    {"Default_Ignorable_Code_Point", "Default_Ignorable_Code_Point"},
    {"DI",                           "Default_Ignorable_Code_Point"},
    {"Deprecated",                   "Deprecated"},
    {"Dep",                          "Deprecated"},
    {"Diacritic",                    "Diacritic"},
    {"Dia",                          "Diacritic"},
    {"Emoji",                        "Emoji"},
    {"Emoji_Component",              "Emoji_Component"},
    {"EComp",                        "Emoji_Component"},
    {"Emoji_Modifier",               "Emoji_Modifier"},
    {"EMod",                         "Emoji_Modifier"},
    {"Emoji_Modifier_Base",          "Emoji_Modifier_Base"},
    {"EBase",                        "Emoji_Modifier_Base"},
    {"Emoji_Presentation",           "Emoji_Presentation"},
    {"EPres",                        "Emoji_Presentation"},
    {"Extended_Pictographic",        "Extended_Pictographic"},
    {"ExtPict",                      "Extended_Pictographic"},
    {"Extender",                     "Extender"},
    {"Ext",                          "Extender"},
    {"Grapheme_Base",                "Grapheme_Base"},
    {"Gr_Base",                      "Grapheme_Base"},
    {"Grapheme_Extend",              "Grapheme_Extend"},
    {"Gr_Ext",                       "Grapheme_Extend"},
    {"Hex_Digit",                    "Hex_Digit"},
    {"Hex",                          "Hex_Digit"},
    {"IDS_Binary_Operator",          "IDS_Binary_Operator"},
    {"IDSB",                         "IDS_Binary_Operator"},
    {"IDS_Trinary_Operator",         "IDS_Trinary_Operator"},
    {"IDST",                         "IDS_Trinary_Operator"},
    {"ID_Continue",                  "ID_Continue"},
    {"IDC",                          "ID_Continue"},
    {"ID_Start",                     "ID_Start"},
    {"IDS",                          "ID_Start"},
    {"Ideographic",                  "Ideographic"},
    {"Ideo",                         "Ideographic"},
    {"Join_Control",                 "Join_Control"},
    {"Join_C",                       "Join_Control"},
    {"Logical_Order_Exception",      "Logical_Order_Exception"},
    {"LOE",                          "Logical_Order_Exception"},
    {"Lowercase",                    "Lowercase"},
    {"Lower",                        "Lowercase"},
    {"Math",                         "Math"},
    {"Noncharacter_Code_Point",      "Noncharacter_Code_Point"},
    {"NChar",                        "Noncharacter_Code_Point"},
    {"Pattern_Syntax",               "Pattern_Syntax"},
    {"Pat_Syn",                      "Pattern_Syntax"},
    {"Pattern_White_Space",          "Pattern_White_Space"},
    {"Pat_WS",                       "Pattern_White_Space"},
    {"Quotation_Mark",               "Quotation_Mark"},
    {"QMark",                        "Quotation_Mark"},
    {"Radical",                      "Radical"},
    {"Regional_Indicator",           "Regional_Indicator"},
    {"RI",                           "Regional_Indicator"},
    {"Sentence_Terminal",            "Sentence_Terminal"},
    {"STerm",                        "Sentence_Terminal"},
    {"Soft_Dotted",                  "Soft_Dotted"},
    {"SD",                           "Soft_Dotted"},
    {"Terminal_Punctuation",         "Terminal_Punctuation"},
    {"Term",                         "Terminal_Punctuation"},
    {"Unified_Ideograph",            "Unified_Ideograph"},
    {"UIdeo",                        "Unified_Ideograph"},
    {"Uppercase",                    "Uppercase"},
    {"Upper",                        "Uppercase"},
    {"Variation_Selector",           "Variation_Selector"},
    {"VS",                           "Variation_Selector"},
    {"White_Space",                  "White_Space"},
    {"WSpace",                       "White_Space"},
    {"space",                        "White_Space"},
    {"XID_Continue",                 "XID_Continue"},
    {"XIDC",                         "XID_Continue"},
    {"XID_Start",                    "XID_Start"},
    {"XIDS",                         "XID_Start"}
};

// Exact ECMA-262 Table 68 Binary Unicode Properties of Strings (/v only).
enum {
    ICU_STR_PROP_COUNT = 7
};

static const char *const k_ecma_str_props[ICU_STR_PROP_COUNT] = {
    "Basic_Emoji",
    "Emoji_Keycap_Sequence",
    "RGI_Emoji_Modifier_Sequence",
    "RGI_Emoji_Flag_Sequence",
    "RGI_Emoji_Tag_Sequence",
    "RGI_Emoji_ZWJ_Sequence",
    "RGI_Emoji"
};

static const int32_t k_str_prop_max_cps[ICU_STR_PROP_COUNT] = {
    2, 3, 2, 2, 7, 16, 16
};

static void    *g_str_prop_sets[ICU_STR_PROP_COUNT];
// Defense(script-cache-lock): g_script_valid_cache reads and writes are serialized by g_script_cache_lock.
// Cost: concurrent property lookups race while populating cached script validity flags.
static uint8_t  g_script_valid_cache[512];
static IcuMutex g_script_cache_lock = ICU_MUTEX_INIT;

#ifdef _WIN32
static INIT_ONCE g_str_prop_once = INIT_ONCE_STATIC_INIT;
#else
static atomic_int g_str_prop_state = 0;
#endif

static void icu_init_str_prop_sets_do(void) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->uset_openPattern == NULL || api->uset_freeze == NULL) {
        return;
    }
    for (int i = 0; i < ICU_STR_PROP_COUNT; i++) {
        const char *name = k_ecma_str_props[i];
        UChar       pat[64];
        int32_t     pos = 0;
        pat[pos++] = (UChar)'[';
        pat[pos++] = (UChar)':';
        for (size_t k = 0; name[k] != '\0' && pos < 60; k++) {
            pat[pos++] = (UChar)(uint8_t)name[k];
        }
        pat[pos++] = (UChar)':';
        pat[pos++] = (UChar)']';
        UErrorCode ec = ICU_U_ZERO_ERROR;
        void      *s  = api->uset_openPattern(pat, pos, &ec);
        if (ICU_U_SUCCESS(ec) && s != NULL) {
            api->uset_freeze(s);
            g_str_prop_sets[i] = s;
        } else if (s != NULL && api->uset_close != NULL) {
            api->uset_close(s);
        }
    }
}

#ifdef _WIN32
static BOOL CALLBACK icu_win32_str_prop_cb(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    icu_init_str_prop_sets_do();
    return TRUE;
}
#endif

static const void *icu_get_str_prop_set(uint32_t sp_id) {
    if (sp_id >= (uint32_t)ICU_STR_PROP_COUNT) {
        return NULL;
    }
#ifdef _WIN32
    InitOnceExecuteOnce(&g_str_prop_once, icu_win32_str_prop_cb, NULL, NULL);
#else
    int state = atomic_load_explicit(&g_str_prop_state, memory_order_acquire);
    if (state != 2) {
        int expected = 0;
        if (atomic_compare_exchange_strong(&g_str_prop_state, &expected, 1)) {
            icu_init_str_prop_sets_do();
            atomic_store_explicit(&g_str_prop_state, 2, memory_order_release);
        } else {
            while (atomic_load_explicit(&g_str_prop_state, memory_order_acquire) != 2) {
            }
        }
    }
#endif
    return g_str_prop_sets[sp_id];
}

static int icu_lookup_gc_mask(const char *val, uint32_t *out_mask) {
    size_t n = sizeof(k_ecma_gc_table) / sizeof(k_ecma_gc_table[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(k_ecma_gc_table[i].name, val) == 0) {
            *out_mask = k_ecma_gc_table[i].mask;
            return 1;
        }
    }
    return 0;
}

static int icu_script_has_codepoints(const IcuApi *api, int32_t sc) {
    if (sc < 0) {
        return 0;
    }
    if (sc < 512) {
        icu_mutex_lock(&g_script_cache_lock);
        uint8_t cached = g_script_valid_cache[sc];
        icu_mutex_unlock(&g_script_cache_lock);
        if (cached != 0) {
            return cached == 2u;
        }
    }
    if (api->uset_openEmpty == NULL || api->uset_applyIntPropertyValue == NULL ||
        api->uset_size == NULL || api->uset_close == NULL || api->prop_script < 0) {
        return 0;
    }
    void *u = api->uset_openEmpty();
    if (u == NULL) {
        return 0;
    }
    UErrorCode ec = ICU_U_ZERO_ERROR;
    api->uset_applyIntPropertyValue(u, api->prop_script, sc, &ec);
    int valid = (ICU_U_SUCCESS(ec) && api->uset_size(u) > 0) ? 1 : 0;
    api->uset_close(u);
    if (sc < 512) {
        icu_mutex_lock(&g_script_cache_lock);
        g_script_valid_cache[sc] = valid ? 2u : 1u;
        icu_mutex_unlock(&g_script_cache_lock);
    }
    return valid;
}

static int icu_lookup_script_strict(const IcuApi *api, const char *val, uint32_t *out_sc) {
    if (api->prop_script < 0 || api->u_getPropertyValueEnum == NULL ||
        api->u_getPropertyValueName == NULL) {
        return 0;
    }
    int32_t sc = api->u_getPropertyValueEnum(api->prop_script, val);
    if (sc < 0) {
        return 0;
    }
    // Enforce exact case-sensitive ECMA-262 alias matching (no loose matching).
    int exact = 0;
    for (int32_t choice = 0; choice <= 3; choice++) {
        const char *nm = api->u_getPropertyValueName(api->prop_script, sc, choice);
        if (nm != NULL && strcmp(nm, val) == 0) {
            exact = 1;
            break;
        }
    }
    if (!exact) {
        return 0;
    }
    if (!icu_script_has_codepoints(api, sc)) {
        return 0;
    }
    *out_sc = (uint32_t)sc;
    return 1;
}

int32_t icu_bridge_regexp_prop_lookup(
    IcuBytesRo expr, int32_t allow_strings, uint8_t *out_kind, uint32_t *out_val) {
    if (out_kind == NULL || out_val == NULL || !icu_internal_bytes_ro_valid(expr)) {
        return 0;
    }
    *out_kind = ICU_RE_PROP_NONE;
    *out_val  = 0u;
    if (expr.len <= 0 || expr.len > 127) {
        return 0;
    }
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->u_getPropertyEnum == NULL || api->u_charType == NULL) {
        return 0;
    }

    char    buf[128];
    int64_t eq_pos = -1;
    for (int64_t i = 0; i < expr.len; i++) {
        uint8_t c = expr.data[i];
        if (c == '=') {
            if (eq_pos >= 0) {
                return 0;
            }
            eq_pos = i;
            buf[i] = '\0';
        } else if (is_ascii_alnum(c) || c == '_') {
            buf[i] = (char)c;
        } else {
            return 0;
        }
    }
    buf[expr.len] = '\0';

    if (eq_pos >= 0) {
        if (eq_pos == 0 || eq_pos + 1 >= expr.len) {
            return 0;
        }
        const char *key = buf;
        const char *val = buf + eq_pos + 1;
        if (strcmp(key, "General_Category") == 0 || strcmp(key, "gc") == 0) {
            uint32_t mask = 0u;
            if (icu_lookup_gc_mask(val, &mask)) {
                *out_kind = ICU_RE_PROP_GC_MASK;
                *out_val  = mask;
                return 1;
            }
            return 0;
        }
        if (strcmp(key, "Script") == 0 || strcmp(key, "sc") == 0) {
            uint32_t sc = 0u;
            if (icu_lookup_script_strict(api, val, &sc)) {
                *out_kind = ICU_RE_PROP_SCRIPT;
                *out_val  = sc;
                return 1;
            }
            return 0;
        }
        if (strcmp(key, "Script_Extensions") == 0 || strcmp(key, "scx") == 0) {
            uint32_t sc = 0u;
            if (icu_lookup_script_strict(api, val, &sc)) {
                *out_kind = ICU_RE_PROP_SCRIPT_EXT;
                *out_val  = sc;
                return 1;
            }
            return 0;
        }
        return 0;
    }

    // Lone General_Category value.
    uint32_t gc_mask = 0u;
    if (icu_lookup_gc_mask(buf, &gc_mask)) {
        *out_kind = ICU_RE_PROP_GC_MASK;
        *out_val  = gc_mask;
        return 1;
    }

    // Special ECMA-262 binary properties (Any, ASCII, Assigned).
    if (strcmp(buf, "Any") == 0) {
        *out_kind = ICU_RE_PROP_SPECIAL;
        *out_val  = 0u;
        return 1;
    }
    if (strcmp(buf, "ASCII") == 0) {
        *out_kind = ICU_RE_PROP_SPECIAL;
        *out_val  = 1u;
        return 1;
    }
    if (strcmp(buf, "Assigned") == 0) {
        *out_kind = ICU_RE_PROP_SPECIAL;
        *out_val  = 2u;
        return 1;
    }

    // Normative ECMA-262 Table 66 binary properties.
    size_t bin_n = sizeof(k_ecma_bin_props) / sizeof(k_ecma_bin_props[0]);
    for (size_t i = 0; i < bin_n; i++) {
        if (strcmp(k_ecma_bin_props[i].alias, buf) == 0) {
            int32_t uprop = api->u_getPropertyEnum(k_ecma_bin_props[i].canonical);
            if (uprop >= 0) {
                *out_kind = ICU_RE_PROP_BINARY;
                *out_val  = (uint32_t)uprop;
                return 1;
            }
            return 0;
        }
    }

    // Normative ECMA-262 Table 68 binary properties of strings (/v only).
    if (allow_strings != 0) {
        for (uint32_t i = 0; i < (uint32_t)ICU_STR_PROP_COUNT; i++) {
            if (strcmp(k_ecma_str_props[i], buf) == 0) {
                if (icu_get_str_prop_set(i) != NULL) {
                    *out_kind = ICU_RE_PROP_STRINGS;
                    *out_val  = i;
                    return 1;
                }
                return 0;
            }
        }
    }
    return 0;
}

static int icu_raw_prop_match(
    const IcuApi *api, uint8_t kind, uint32_t val, uint32_t cp) {
    if (cp > 0x10FFFFu) {
        return 0;
    }
    if (kind == ICU_RE_PROP_GC_MASK) {
        int8_t cat = api->u_charType((int32_t)cp);
        return (cat >= 0 && cat < 32 && (((1u << (uint32_t)cat) & val) != 0u)) ? 1 : 0;
    }
    if (kind == ICU_RE_PROP_SCRIPT) {
        if (api->u_getIntPropertyValue == NULL || api->prop_script < 0) {
            return 0;
        }
        return api->u_getIntPropertyValue((int32_t)cp, api->prop_script) == (int32_t)val ? 1 : 0;
    }
    if (kind == ICU_RE_PROP_SCRIPT_EXT) {
        if (api->uscript_hasScript == NULL) {
            return 0;
        }
        return api->uscript_hasScript((int32_t)cp, (int32_t)val) ? 1 : 0;
    }
    if (kind == ICU_RE_PROP_SPECIAL) {
        if (val == 0u) {
            return 1;
        }
        if (val == 1u) {
            return cp <= 0x7Fu ? 1 : 0;
        }
        if (val == 2u) {
            return api->u_charType((int32_t)cp) != 0 ? 1 : 0;
        }
        return 0;
    }
    if (kind == ICU_RE_PROP_BINARY) {
        if (api->u_hasBinaryProperty == NULL) {
            return 0;
        }
        return api->u_hasBinaryProperty((int32_t)cp, (int32_t)val) ? 1 : 0;
    }
    if (kind == ICU_RE_PROP_STRINGS) {
        const void *s = icu_get_str_prop_set(val);
        if (s == NULL || api->uset_contains == NULL) {
            return 0;
        }
        return api->uset_contains(s, (int32_t)cp) ? 1 : 0;
    }
    return 0;
}

static int icu_check_raw_cand(
    const IcuApi *api, uint8_t kind, uint32_t val, uint32_t c, int invert_raw) {
    int m = icu_raw_prop_match(api, kind, val, c);
    return invert_raw ? !m : m;
}

static int icu_any_in_fold_closure(
    const IcuApi *api, uint8_t kind, uint32_t val, uint32_t cp, int invert_raw) {
    if (icu_check_raw_cand(api, kind, val, cp, invert_raw)) {
        return 1;
    }
    if (api->u_foldCase == NULL) {
        return 0;
    }
    uint32_t fc = (uint32_t)api->u_foldCase((int32_t)cp, 0u);
    if (fc != cp && icu_check_raw_cand(api, kind, val, fc, invert_raw)) {
        return 1;
    }
    if (api->u_toupper != NULL) {
        uint32_t uc = (uint32_t)api->u_toupper((int32_t)fc);
        if (uc != cp && uc != fc && icu_check_raw_cand(api, kind, val, uc, invert_raw)) {
            return 1;
        }
    }
    if (api->u_tolower != NULL) {
        uint32_t lc = (uint32_t)api->u_tolower((int32_t)cp);
        if (lc != cp && lc != fc && icu_check_raw_cand(api, kind, val, lc, invert_raw)) {
            return 1;
        }
    }
    if (api->u_totitle != NULL) {
        uint32_t tc = (uint32_t)api->u_totitle((int32_t)fc);
        if (tc != cp && tc != fc && icu_check_raw_cand(api, kind, val, tc, invert_raw)) {
            return 1;
        }
    }
    // Check extra siblings in the 23 multi-member (>2) Unicode simple case-folding classes.
    uint32_t ex1 = 0u;
    uint32_t ex2 = 0u;
    switch (fc) {
        case 0x006Bu: ex1 = 0x212Au; break;
        case 0x0073u: ex1 = 0x017Fu; break;
        case 0x00E5u: ex1 = 0x212Bu; break;
        case 0x03B2u: ex1 = 0x03D0u; break;
        case 0x03B5u: ex1 = 0x03F5u; break;
        case 0x03B8u: ex1 = 0x03D1u; ex2 = 0x03F4u; break;
        case 0x03B9u: ex1 = 0x0345u; ex2 = 0x1FBEu; break;
        case 0x03BAu: ex1 = 0x03F0u; break;
        case 0x03BCu: ex1 = 0x00B5u; break;
        case 0x03C0u: ex1 = 0x03D6u; break;
        case 0x03C1u: ex1 = 0x03F1u; break;
        case 0x03C3u: ex1 = 0x03C2u; break;
        case 0x03C6u: ex1 = 0x03D5u; break;
        case 0x03C9u: ex1 = 0x2126u; break;
        case 0x0432u: ex1 = 0x1C80u; break;
        case 0x0434u: ex1 = 0x1C81u; break;
        case 0x043Eu: ex1 = 0x1C82u; break;
        case 0x0441u: ex1 = 0x1C83u; break;
        case 0x0442u: ex1 = 0x1C84u; ex2 = 0x1C85u; break;
        case 0x044Au: ex1 = 0x1C86u; break;
        case 0x0463u: ex1 = 0x1C87u; break;
        case 0x1E61u: ex1 = 0x1E9Bu; break;
        case 0xA64Bu: ex1 = 0x1C88u; break;
        default: break;
    }
    if (ex1 != 0u && ex1 != cp && icu_check_raw_cand(api, kind, val, ex1, invert_raw)) {
        return 1;
    }
    if (ex2 != 0u && ex2 != cp && icu_check_raw_cand(api, kind, val, ex2, invert_raw)) {
        return 1;
    }
    return 0;
}

int32_t icu_bridge_regexp_prop_match(
    uint8_t kind, uint32_t val, uint32_t cp, uint8_t match_flags) {
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->u_charType == NULL) {
        return 0;
    }
    int neg    = (match_flags & ICU_RE_MATCH_NEG) != 0;
    int icase  = (match_flags & ICU_RE_MATCH_ICASE) != 0;
    int v_mode = (match_flags & ICU_RE_MATCH_VMODE) != 0;
    if (!icase) {
        int m = icu_raw_prop_match(api, kind, val, cp);
        return neg ? !m : m;
    }
    if (!neg) {
        return icu_any_in_fold_closure(api, kind, val, cp, 0);
    }
    if (v_mode) {
        return !icu_any_in_fold_closure(api, kind, val, cp, 0);
    }
    return icu_any_in_fold_closure(api, kind, val, cp, 1);
}

static int icu_str_prop_contains_u16(
    const IcuApi *api, const void *set, const UChar *u16, int32_t len, int32_t icase) {
    if (set == NULL || api->uset_containsString == NULL || len <= 0 || len > 32) {
        return 0;
    }
    if (api->uset_containsString(set, u16, len)) {
        return 1;
    }
    if (!icase || api->u_toupper == NULL) {
        return 0;
    }
    UChar up[32];
    int   changed = 0;
    for (int32_t i = 0; i < len; i++) {
        UChar c = u16[i];
        if (c < 0xD800u || c > 0xDFFFu) {
            int32_t u = api->u_toupper((int32_t)c);
            if (u >= 0 && u <= 0xFFFF && (UChar)u != c) {
                up[i]   = (UChar)u;
                changed = 1;
                continue;
            }
        }
        up[i] = c;
    }
    if (!changed) {
        return 0;
    }
    return api->uset_containsString(set, up, len) ? 1 : 0;
}

static uint32_t icu_decode_utf8_unit_fwd(
    const uint8_t *data, int64_t len, int64_t pos, int64_t *out_next) {
    uint32_t b0 = data[pos];
    if (b0 < 0x80u) {
        *out_next = pos + 1;
        return b0;
    }
    uint32_t cp   = b0;
    int64_t  step = 1;
    if ((b0 & 0xE0u) == 0xC0u && pos + 1 < len) {
        uint32_t b1 = data[pos + 1];
        if ((b1 & 0xC0u) == 0x80u) {
            uint32_t v = ((b0 & 0x1Fu) << 6) | (b1 & 0x3Fu);
            if (v >= 0x80u) {
                cp   = v;
                step = 2;
            }
        }
    } else if ((b0 & 0xF0u) == 0xE0u && pos + 2 < len) {
        uint32_t b1 = data[pos + 1];
        uint32_t b2 = data[pos + 2];
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
            uint32_t v = ((b0 & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
            if (v >= 0x800u) {
                cp   = v;
                step = 3;
            }
        }
    } else if ((b0 & 0xF8u) == 0xF0u && pos + 3 < len) {
        uint32_t b1 = data[pos + 1];
        uint32_t b2 = data[pos + 2];
        uint32_t b3 = data[pos + 3];
        if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
            uint32_t v = ((b0 & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) |
                         ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
            if (v >= 0x10000u && v <= 0x10FFFFu) {
                cp   = v;
                step = 4;
            }
        }
    }
    *out_next = pos + step;
    return cp;
}

// Quirk(WTF-8): permits encoded surrogates 0xD800..0xDFFF so adjacent pairs combine non-recursively, leaving lone surrogates passable.
// Cost: callers expecting strict UTF-8 may receive unpaired surrogate code points.
static uint32_t icu_decode_utf8_cp_fwd(
    const uint8_t *data, int64_t len, int64_t pos, int64_t *out_next) {
    int64_t  next1 = pos;
    uint32_t cp    = icu_decode_utf8_unit_fwd(data, len, pos, &next1);
    // Combine WTF-8 surrogate pairs in Unicode mode without recursion: a
    // following combined pair yields >= 0x10000, never a trailing surrogate.
    if (cp >= 0xD800u && cp <= 0xDBFFu && next1 < len) {
        int64_t  next2 = next1;
        uint32_t lo    = icu_decode_utf8_unit_fwd(data, len, next1, &next2);
        if (lo >= 0xDC00u && lo <= 0xDFFFu) {
            *out_next = next2;
            return 0x10000u + ((cp - 0xD800u) << 10) + (lo - 0xDC00u);
        }
    }
    *out_next = next1;
    return cp;
}

static uint32_t icu_decode_utf8_cp_bwd(
    const uint8_t *data, int64_t len, int64_t pos, int64_t *out_prev) {
    int64_t p = pos - 1;
    if (data[p] < 0x80u) {
        *out_prev = p;
        return data[p];
    }
    while (p > 0 && (pos - p) < 4 && (data[p] & 0xC0u) == 0x80u) {
        p -= 1;
    }
    int64_t  end_p = p;
    uint32_t cp    = icu_decode_utf8_cp_fwd(data, len, p, &end_p);
    if (end_p != pos) {
        *out_prev = pos - 1;
        return data[pos - 1];
    }
    if (cp >= 0xDC00u && cp <= 0xDFFFu && p > 0) {
        int64_t  p2 = p - 1;
        while (p2 > 0 && (p - p2) < 4 && (data[p2] & 0xC0u) == 0x80u) {
            p2 -= 1;
        }
        int64_t  end_p2 = p2;
        uint32_t hi     = icu_decode_utf8_cp_fwd(data, len, p2, &end_p2);
        if (end_p2 == p && hi >= 0xD800u && hi <= 0xDBFFu) {
            *out_prev = p2;
            return 0x10000u + ((hi - 0xD800u) << 10) + (cp - 0xDC00u);
        }
    }
    *out_prev = p;
    return cp;
}

static int32_t icu_append_cp_u16(UChar *dst, int32_t pos, int32_t cap, uint32_t cp) {
    if (cp <= 0xFFFFu) {
        if (pos + 1 > cap) {
            return -1;
        }
        dst[pos] = (UChar)cp;
        return pos + 1;
    }
    if (pos + 2 > cap) {
        return -1;
    }
    uint32_t adj = cp - 0x10000u;
    dst[pos]     = (UChar)(0xD800u | (adj >> 10));
    dst[pos + 1] = (UChar)(0xDC00u | (adj & 0x3FFu));
    return pos + 2;
}

int32_t icu_bridge_regexp_str_prop_contains(
    uint32_t sp_id, IcuBytesRo utf8_str, int32_t icase) {
    if (!icu_internal_bytes_ro_valid(utf8_str) || utf8_str.len <= 0 || utf8_str.len > 64) {
        return 0;
    }
    const IcuApi *api = icu_internal_api();
    const void   *set = icu_get_str_prop_set(sp_id);
    if (!api->loaded || set == NULL) {
        return 0;
    }
    UChar   u16[32];
    int32_t u16_len = 0;
    int64_t pos     = 0;
    while (pos < utf8_str.len) {
        int64_t  next_p = pos;
        uint32_t cp     = icu_decode_utf8_cp_fwd(utf8_str.data, utf8_str.len, pos, &next_p);
        u16_len         = icu_append_cp_u16(u16, u16_len, 32, cp);
        if (u16_len < 0) {
            return 0;
        }
        pos = next_p;
    }
    return icu_str_prop_contains_u16(api, set, u16, u16_len, icase);
}

uint32_t icu_bridge_regexp_str_prop_lengths(
    uint32_t sp_id, IcuBytesRo input, int64_t pos, int32_t backward, int32_t icase) {
    if (!icu_internal_bytes_ro_valid(input) || sp_id >= (uint32_t)ICU_STR_PROP_COUNT) {
        return 0u;
    }
    if (pos < 0 || pos > input.len) {
        return 0u;
    }
    const IcuApi *api = icu_internal_api();
    const void   *set = icu_get_str_prop_set(sp_id);
    if (!api->loaded || set == NULL || api->uset_contains == NULL) {
        return 0u;
    }
    int32_t max_cps = k_str_prop_max_cps[sp_id];
    uint32_t mask   = 0u;

    if (backward == 0) {
        if (pos >= input.len) {
            return 0u;
        }
        // Invariant(file:shim/icu_bridge.c#L2195): Table 68 Emoji string properties only start with '#', '*', digits, or non-ASCII.
        // Cost: adding an ASCII-led property without updating this filter causes missed matches.

        // Fast reject plain ASCII bytes that can never start any Emoji sequence.
        uint8_t b0 = input.data[pos];
        if (b0 < 0x80u && b0 != '#' && b0 != '*' && !(b0 >= '0' && b0 <= '9')) {
            return 0u;
        }
        UChar   u16[32];
        int32_t u16_len = 0;
        int64_t cur     = pos;
        for (int32_t k = 1; k <= max_cps && cur < input.len; k++) {
            int64_t  next_p = cur;
            uint32_t cp     = icu_decode_utf8_cp_fwd(input.data, input.len, cur, &next_p);
            int32_t  nlen   = icu_append_cp_u16(u16, u16_len, 32, cp);
            if (nlen < 0) {
                break;
            }
            u16_len = nlen;
            cur     = next_p;
            int hit = 0;
            if (k == 1) {
                hit = api->uset_contains(set, (int32_t)cp) ? 1 : 0;
                if (!hit && icase && api->u_toupper != NULL) {
                    int32_t uc = api->u_toupper((int32_t)cp);
                    if (uc != (int32_t)cp) {
                        hit = api->uset_contains(set, uc) ? 1 : 0;
                    }
                }
            } else {
                hit = icu_str_prop_contains_u16(api, set, u16, u16_len, icase);
            }
            if (hit) {
                mask |= (1u << (uint32_t)k);
            }
        }
        return mask;
    }

    if (pos <= 0) {
        return 0u;
    }
    uint32_t rev_cps[16];
    int32_t  n_cps = 0;
    int64_t  cur   = pos;
    while (n_cps < max_cps && n_cps < 16 && cur > 0) {
        int64_t prev_p = cur;
        rev_cps[n_cps] = icu_decode_utf8_cp_bwd(input.data, input.len, cur, &prev_p);
        n_cps += 1;
        cur = prev_p;
    }
    UChar   u16[32];
    int32_t cp_u16_start[16];
    int32_t total_u16 = 0;
    for (int32_t i = 0; i < n_cps; i++) {
        cp_u16_start[i] = total_u16;
        uint32_t cp     = rev_cps[n_cps - 1 - i];
        int32_t  nlen   = icu_append_cp_u16(u16, total_u16, 32, cp);
        if (nlen < 0) {
            // Trim oldest code points so suffixes still fit.
            n_cps = i;
            break;
        }
        total_u16 = nlen;
    }
    // Re-encode from the rightmost code points if trimmed, or directly test suffixes.
    for (int32_t k = 1; k <= n_cps; k++) {
        int hit = 0;
        if (k == 1) {
            uint32_t cp = rev_cps[0];
            hit         = api->uset_contains(set, (int32_t)cp) ? 1 : 0;
            if (!hit && icase && api->u_toupper != NULL) {
                int32_t uc = api->u_toupper((int32_t)cp);
                if (uc != (int32_t)cp) {
                    hit = api->uset_contains(set, uc) ? 1 : 0;
                }
            }
        } else {
            int32_t off = cp_u16_start[n_cps - k];
            hit         = icu_str_prop_contains_u16(api, set, u16 + off, total_u16 - off, icase);
        }
        if (hit) {
            mask |= (1u << (uint32_t)k);
        }
    }
    return mask;
}

uint32_t icu_bridge_fold_case(uint32_t cp) {
    if (cp < 0x80u) {
        return (cp >= 'A' && cp <= 'Z') ? (cp + 32u) : cp;
    }
    if (cp > 0x10FFFFu) {
        return cp;
    }
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->u_foldCase == NULL) {
        return cp;
    }
    return (uint32_t)api->u_foldCase((int32_t)cp, 0u);
}

int32_t icu_bridge_is_id_start(uint32_t cp) {
    if (cp < 0x80u) {
        return ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
                cp == '_' || cp == '$') ? 1 : 0;
    }
    if (cp > 0x10FFFFu) {
        return 0;
    }
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->u_hasBinaryProperty == NULL || api->prop_id_start < 0) {
        return 0;
    }
    return api->u_hasBinaryProperty((int32_t)cp, api->prop_id_start) ? 1 : 0;
}

int32_t icu_bridge_is_id_continue(uint32_t cp) {
    if (cp < 0x80u) {
        return ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
                (cp >= '0' && cp <= '9') || cp == '_' || cp == '$') ? 1 : 0;
    }
    if (cp == 0x200Cu || cp == 0x200Du) {
        return 1;
    }
    if (cp > 0x10FFFFu) {
        return 0;
    }
    const IcuApi *api = icu_internal_api();
    if (!api->loaded || api->u_hasBinaryProperty == NULL || api->prop_id_continue < 0) {
        return 0;
    }
    return api->u_hasBinaryProperty((int32_t)cp, api->prop_id_continue) ? 1 : 0;
}
