// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 Lemon4ksan

// tests/shim_concurrency_test.c - Concurrency and regression tests for
// shim/icu_bridge.c:
// 1. Concurrent generational handle alloc/get/take and double-close prevention.
// 2. Concurrent g_script_valid_cache population via regexp_prop_lookup.
// 3. Non-recursive WTF-8 surrogate decoding on long high-surrogate runs
//    plus Basic_Emoji surrogate-pair combining contract.

#include "icu_bridge_internal.h"
#include <stdio.h>

#ifdef _WIN32
typedef HANDLE TestThread;
static LONG volatile g_take_counts[512];
static LONG volatile g_start_flag = 0;

static void count_inc(size_t idx) {
    InterlockedIncrement(&g_take_counts[idx]);
}
static long count_load(size_t idx) {
    return (long)InterlockedCompareExchange(&g_take_counts[idx], 0, 0);
}
static void start_signal(void) {
    InterlockedExchange(&g_start_flag, 1);
}
static int start_ready(void) {
    return InterlockedCompareExchange(&g_start_flag, 0, 0) != 0;
}
#else
#include <pthread.h>
typedef pthread_t TestThread;
static atomic_long g_take_counts[512];
static atomic_int  g_start_flag = 0;

static void count_inc(size_t idx) {
    atomic_fetch_add(&g_take_counts[idx], 1);
}
static long count_load(size_t idx) {
    return atomic_load(&g_take_counts[idx]);
}
static void start_signal(void) {
    atomic_store(&g_start_flag, 1);
}
static int start_ready(void) {
    return atomic_load(&g_start_flag) != 0;
}
#endif

extern int32_t icu_bridge_is_available(void);
extern int32_t icu_bridge_regexp_prop_lookup(
    IcuBytesRo expr, int32_t allow_strings, uint8_t *out_kind, uint32_t *out_val);
extern int32_t icu_bridge_regexp_str_prop_contains(
    uint32_t sp_id, IcuBytesRo utf8_str, int32_t icase);
extern uint32_t icu_bridge_regexp_str_prop_lengths(
    uint32_t sp_id, IcuBytesRo input, int64_t pos, int32_t backward, int32_t icase);

enum {
    NUM_THREADS = 8,
    NUM_ALLOC_ITERS = 1000,
    NUM_RACE_HANDLES = 512,
    NUM_SCRIPT_ITERS = 200
};

static int      g_race_dummies[NUM_RACE_HANDLES];
static uint32_t g_race_handles[NUM_RACE_HANDLES];

typedef struct {
    int id;
    int failed;
} WorkerCtx;

static int fail_msg(WorkerCtx *ctx, const char *msg) {
    fprintf(stderr, "FAIL [worker %d]: %s\n", ctx->id, msg);
    ctx->failed = 1;
    return 0;
}

static void run_alloc_take_worker(WorkerCtx *ctx) {
    int local_dummy = ctx->id + 1;
    for (int i = 0; i < NUM_ALLOC_ITERS; i++) {
        uint32_t h = icu_internal_handle_alloc(ICU_KIND_COLLATOR, &local_dummy);
        if (h == 0u) {
            fail_msg(ctx, "handle_alloc returned 0");
            return;
        }
        if (icu_internal_handle_get(h, ICU_KIND_COLLATOR) != &local_dummy) {
            fail_msg(ctx, "handle_get returned wrong pointer");
            return;
        }
        if (icu_internal_handle_get(h, ICU_KIND_SEGMENTER) != NULL) {
            fail_msg(ctx, "handle_get accepted wrong kind");
            return;
        }
        if (icu_internal_handle_take(h, ICU_KIND_SEGMENTER) != NULL) {
            fail_msg(ctx, "handle_take accepted wrong kind");
            return;
        }
        void *p1 = icu_internal_handle_take(h, ICU_KIND_COLLATOR);
        if (p1 != &local_dummy) {
            fail_msg(ctx, "first handle_take returned wrong pointer");
            return;
        }
        if (icu_internal_handle_take(h, ICU_KIND_COLLATOR) != NULL) {
            fail_msg(ctx, "second handle_take succeeded on stale handle");
            return;
        }
        if (icu_internal_handle_get(h, ICU_KIND_COLLATOR) != NULL) {
            fail_msg(ctx, "handle_get succeeded on freed handle");
            return;
        }
    }
}

static void run_double_take_race_worker(WorkerCtx *ctx) {
    while (!start_ready()) {
    }
    for (size_t step = 0; step < NUM_RACE_HANDLES; step++) {
        size_t idx = (step + (size_t)ctx->id * 37u) % NUM_RACE_HANDLES;
        void  *p   = icu_internal_handle_take(g_race_handles[idx], ICU_KIND_NUMBER_FORMAT);
        if (p != NULL) {
            if (p != &g_race_dummies[idx]) {
                fail_msg(ctx, "handle_take returned mismatched pointer");
                return;
            }
            count_inc(idx);
        }
    }
}

static int check_prop_lookup(
    WorkerCtx *ctx, const char *expr, int32_t allow_strings, int32_t expected_ok,
    uint8_t expected_kind) {
    IcuBytesRo s = {(const uint8_t *)expr, (int64_t)strlen(expr)};
    uint8_t    kind = 0;
    uint32_t   val  = 0;
    int32_t    ok   = icu_bridge_regexp_prop_lookup(s, allow_strings, &kind, &val);
    if (ok != expected_ok) {
        fprintf(stderr, "FAIL [worker %d]: lookup '%s' got ok=%d want %d\n",
                ctx->id, expr, ok, expected_ok);
        ctx->failed = 1;
        return 0;
    }
    if (ok && kind != expected_kind) {
        fprintf(stderr, "FAIL [worker %d]: lookup '%s' got kind=%u want %u\n",
                ctx->id, expr, (unsigned)kind, (unsigned)expected_kind);
        ctx->failed = 1;
        return 0;
    }
    return 1;
}

static void run_script_cache_worker(WorkerCtx *ctx) {
    static const char *const k_valid_scripts[] = {
        "Script=Latin",
        "Script=Greek",
        "Script=Cyrillic",
        "Script=Han",
        "Script=Hiragana",
        "Script=Katakana",
        "Script=Arabic",
        "Script=Hebrew",
        "Script_Extensions=Common",
    };
    size_t n = sizeof(k_valid_scripts) / sizeof(k_valid_scripts[0]);
    for (int i = 0; i < NUM_SCRIPT_ITERS; i++) {
        const char *expr = k_valid_scripts[(size_t)(i + ctx->id) % n];
        uint8_t     want = (strncmp(expr, "Script_Extensions=", 18) == 0)
                               ? ICU_RE_PROP_SCRIPT_EXT
                               : ICU_RE_PROP_SCRIPT;
        if (!check_prop_lookup(ctx, expr, 0, 1, want)) {
            return;
        }
        if (!check_prop_lookup(ctx, "Script=latin", 0, 0, ICU_RE_PROP_NONE)) {
            return;
        }
        if (!check_prop_lookup(ctx, "Script=NotAScript", 0, 0, ICU_RE_PROP_NONE)) {
            return;
        }
    }
}

typedef void (*WorkerFn)(WorkerCtx *);
static WorkerFn g_worker_fn = NULL;

#ifdef _WIN32
static DWORD WINAPI thread_entry(LPVOID param) {
    g_worker_fn((WorkerCtx *)param);
    return 0;
}
static int run_workers(WorkerFn fn, WorkerCtx ctx[NUM_THREADS], int signal_after_spawn) {
    TestThread threads[NUM_THREADS];
    g_worker_fn = fn;
    for (int i = 0; i < NUM_THREADS; i++) {
        ctx[i].id     = i;
        ctx[i].failed = 0;
        threads[i]    = CreateThread(NULL, 0, thread_entry, &ctx[i], 0, NULL);
        if (threads[i] == NULL) {
            fprintf(stderr, "FAIL: CreateThread %d failed\n", i);
            return 1;
        }
    }
    if (signal_after_spawn) {
        start_signal();
    }
    WaitForMultipleObjects(NUM_THREADS, threads, TRUE, INFINITE);
    int failed = 0;
    for (int i = 0; i < NUM_THREADS; i++) {
        CloseHandle(threads[i]);
        if (ctx[i].failed) {
            failed = 1;
        }
    }
    return failed;
}
#else
static void *thread_entry(void *param) {
    g_worker_fn((WorkerCtx *)param);
    return NULL;
}
static int run_workers(WorkerFn fn, WorkerCtx ctx[NUM_THREADS], int signal_after_spawn) {
    TestThread threads[NUM_THREADS];
    g_worker_fn = fn;
    for (int i = 0; i < NUM_THREADS; i++) {
        ctx[i].id     = i;
        ctx[i].failed = 0;
        if (pthread_create(&threads[i], NULL, thread_entry, &ctx[i]) != 0) {
            fprintf(stderr, "FAIL: pthread_create %d failed\n", i);
            return 1;
        }
    }
    if (signal_after_spawn) {
        start_signal();
    }
    int failed = 0;
    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(threads[i], NULL);
        if (ctx[i].failed) {
            failed = 1;
        }
    }
    return failed;
}
#endif

static int test_wtf8_surrogates(void) {
    // 100,000 consecutive UTF-8-encoded high surrogates (U+D800 = ED A0 80)
    // must decode iteratively without overflowing the call stack.
    const size_t n_surr = 100000u;
    const size_t n_bytes = n_surr * 3u;
    uint8_t     *buf = (uint8_t *)malloc(n_bytes);
    if (buf == NULL) {
        fprintf(stderr, "FAIL: malloc failed for surrogate stress buffer\n");
        return 1;
    }
    for (size_t i = 0; i < n_surr; i++) {
        buf[i * 3u]      = 0xEDu;
        buf[i * 3u + 1u] = 0xA0u;
        buf[i * 3u + 2u] = 0x80u;
    }
    IcuBytesRo long_hi = {buf, (int64_t)n_bytes};
    uint32_t   fwd_m   = icu_bridge_regexp_str_prop_lengths(0u, long_hi, 0, 0, 0);
    uint32_t   bwd_m   = icu_bridge_regexp_str_prop_lengths(0u, long_hi, (int64_t)n_bytes, 1, 0);
    free(buf);
    if (fwd_m != 0u || bwd_m != 0u) {
        fprintf(stderr, "FAIL: long high-surrogate run matched fwd=%u bwd=%u\n", fwd_m, bwd_m);
        return 1;
    }

    // WTF-8 surrogate pair for U+1F600 (D83D DE00 = ED A0 BD ED B8 80)
    // must combine and match Basic_Emoji (sp_id = 0).
    static const uint8_t k_pair_grinning[] = {0xEDu, 0xA0u, 0xBDu, 0xEDu, 0xB8u, 0x80u};
    IcuBytesRo pair_ro = {k_pair_grinning, (int64_t)sizeof(k_pair_grinning)};
    if (icu_bridge_regexp_str_prop_contains(0u, pair_ro, 0) != 1) {
        fprintf(stderr, "FAIL: WTF-8 surrogate pair for U+1F600 did not match Basic_Emoji\n");
        return 1;
    }

    // Lone high surrogate followed by a valid surrogate pair:
    // at offset 0 there is no match; at offset 3 U+1F600 matches length 1.
    static const uint8_t k_hi_then_pair[] = {
        0xEDu, 0xA0u, 0x80u,
        0xEDu, 0xA0u, 0xBDu, 0xEDu, 0xB8u, 0x80u,
    };
    IcuBytesRo htp_ro = {k_hi_then_pair, (int64_t)sizeof(k_hi_then_pair)};
    if (icu_bridge_regexp_str_prop_lengths(0u, htp_ro, 0, 0, 0) != 0u) {
        fprintf(stderr, "FAIL: lone high surrogate prefix unexpectedly matched\n");
        return 1;
    }
    if ((icu_bridge_regexp_str_prop_lengths(0u, htp_ro, 3, 0, 0) & (1u << 1)) == 0u) {
        fprintf(stderr, "FAIL: surrogate pair at offset 3 did not match len 1\n");
        return 1;
    }
    return 0;
}

int main(void) {
    WorkerCtx ctx[NUM_THREADS];

    if (run_workers(run_alloc_take_worker, ctx, 0) != 0) {
        return 1;
    }

    for (size_t i = 0; i < NUM_RACE_HANDLES; i++) {
        g_race_dummies[i] = (int)(i + 1u);
        g_race_handles[i] = icu_internal_handle_alloc(ICU_KIND_NUMBER_FORMAT, &g_race_dummies[i]);
        if (g_race_handles[i] == 0u) {
            fprintf(stderr, "FAIL: setup handle_alloc %zu failed\n", i);
            return 1;
        }
    }
    if (run_workers(run_double_take_race_worker, ctx, 1) != 0) {
        return 1;
    }
    for (size_t i = 0; i < NUM_RACE_HANDLES; i++) {
        long c = count_load(i);
        if (c != 1) {
            fprintf(stderr, "FAIL: race handle %zu taken %ld times (expected 1)\n", i, c);
            return 1;
        }
    }

    if (!icu_bridge_is_available()) {
        fprintf(stderr, "SKIP: System ICU unavailable; skipping script cache and WTF-8 ICU tests\n");
        printf("PASS (handle pool concurrency)\n");
        return 0;
    }

    if (run_workers(run_script_cache_worker, ctx, 0) != 0) {
        return 1;
    }
    if (test_wtf8_surrogates() != 0) {
        return 1;
    }

    printf("PASS (handles, double-take race, script cache, WTF-8 surrogates)\n");
    return 0;
}
