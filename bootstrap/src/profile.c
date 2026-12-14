#include "profile.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

void cmltn_profile_init(CmltnProfiler *prof, CmltnProfileMode mode) {
    if (!prof) return;
    prof->mode = mode;
    prof->funcs = NULL;
    prof->func_count = 0;
    prof->func_cap = 0;
    prof->total_calls = 0;
    prof->total_ns = 0;
    prof->enabled = (mode != CMLTN_PROFILE_NONE);
}

void cmltn_profile_set_mode(CmltnProfiler *prof, CmltnProfileMode mode) {
    if (!prof) return;
    prof->mode = mode;
    prof->enabled = (mode != CMLTN_PROFILE_NONE);
}

void cmltn_profile_set_enabled(CmltnProfiler *prof, bool enabled) {
    if (!prof) return;
    prof->enabled = enabled;
}

static CmltnProfileFunc *profile_find_func(CmltnProfiler *prof,
                                            const char *name) {
    for (size_t i = 0; i < prof->func_count; i++) {
        if (strcmp(prof->funcs[i].name, name) == 0)
            return &prof->funcs[i];
    }
    return NULL;
}

static CmltnProfileFunc *profile_add_func(CmltnProfiler *prof,
                                           const char *name) {
    if (prof->func_count + 1 > prof->func_cap) {
        size_t new_cap = prof->func_cap ? prof->func_cap * 2 : 16;
        CmltnProfileFunc *new_funcs = realloc(prof->funcs,
                                              sizeof(CmltnProfileFunc) * new_cap);
        if (!new_funcs) return NULL;
        prof->funcs = new_funcs;
        prof->func_cap = new_cap;
    }
    CmltnProfileFunc *f = &prof->funcs[prof->func_count++];
    f->name = name;
    f->call_count = 0;
    f->total_ns = 0;
    f->min_ns = 0;
    f->max_ns = 0;
    return f;
}

void cmltn_profile_record_call(CmltnProfiler *prof,
                               const char *func_name,
                               unsigned long long start_ns,
                               unsigned long long end_ns) {
    if (!prof || !prof->enabled || !func_name) return;

    unsigned long long elapsed = end_ns - start_ns;

    CmltnProfileFunc *f = profile_find_func(prof, func_name);
    if (!f) {
        f = profile_add_func(prof, func_name);
        if (!f) return;
        f->min_ns = elapsed;
        f->max_ns = elapsed;
    } else {
        if (prof->func_count == 1 || elapsed < f->min_ns)
            f->min_ns = elapsed;
        if (elapsed > f->max_ns)
            f->max_ns = elapsed;
    }

    f->call_count++;
    f->total_ns += elapsed;
    prof->total_calls++;
    prof->total_ns += elapsed;
}

const CmltnProfileFunc *cmltn_profile_get_func(const CmltnProfiler *prof,
                                                const char *name) {
    if (!prof || !name) return NULL;
    for (size_t i = 0; i < prof->func_count; i++) {
        if (strcmp(prof->funcs[i].name, name) == 0)
            return &prof->funcs[i];
    }
    return NULL;
}

static int profile_func_compare(const void *a, const void *b) {
    const CmltnProfileFunc *fa = (const CmltnProfileFunc *)a;
    const CmltnProfileFunc *fb = (const CmltnProfileFunc *)b;
    if (fa->total_ns < fb->total_ns) return 1;
    if (fa->total_ns > fb->total_ns) return -1;
    return 0;
}

void cmltn_profile_report(const CmltnProfiler *prof) {
    if (!prof) return;

    printf("\n=== Camelthon Profiling Report ===\n");
    printf("Mode: ");
    switch (prof->mode) {
        case CMLTN_PROFILE_NONE:    printf("none\n"); break;
        case CMLTN_PROFILE_TIME:    printf("time\n"); break;
        case CMLTN_PROFILE_CALLS:   printf("calls\n"); break;
    }
    printf("Enabled: %s\n", prof->enabled ? "yes" : "no");
    printf("Total calls: %llu\n", prof->total_calls);
    printf("Total time: %llu ns (%.3f ms)\n",
           prof->total_ns, prof->total_ns / 1000000.0);

    if (prof->func_count == 0) {
        printf("No functions profiled.\n");
        printf("================================\n");
        return;
    }

    /* Sort by total time descending */
    CmltnProfileFunc *sorted = malloc(sizeof(CmltnProfileFunc) * prof->func_count);
    if (!sorted) return;
    memcpy(sorted, prof->funcs, sizeof(CmltnProfileFunc) * prof->func_count);
    qsort(sorted, prof->func_count, sizeof(CmltnProfileFunc), profile_func_compare);

    printf("\n%-40s %12s %12s %12s %12s %12s\n",
           "Function", "Calls", "Total(ns)", "Min(ns)", "Max(ns)", "Avg(ns)");
    printf("%-40s %12s %12s %12s %12s %12s\n",
           "--------", "-----", "---------", "------", "------", "------");

    for (size_t i = 0; i < prof->func_count; i++) {
        const CmltnProfileFunc *f = &sorted[i];
        unsigned long long avg = f->call_count ? f->total_ns / f->call_count : 0;
        printf("%-40s %12llu %12llu %12llu %12llu %12llu\n",
               f->name, f->call_count, f->total_ns,
               f->min_ns, f->max_ns, avg);
    }

    printf("================================\n");
    free(sorted);
}

void cmltn_profile_cleanup(CmltnProfiler *prof) {
    if (!prof) return;
    free(prof->funcs);
    prof->funcs = NULL;
    prof->func_count = 0;
    prof->func_cap = 0;
}

unsigned long long cmltn_profile_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000000ULL +
           (unsigned long long)ts.tv_nsec;
}
