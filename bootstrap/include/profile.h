#ifndef CAMELTHON_PROFILE_H
#define CAMELTHON_PROFILE_H

#include <stddef.h>
#include <stdbool.h>

/* Profiling mode */
typedef enum {
    CMLTN_PROFILE_NONE,     /* No profiling */
    CMLTN_PROFILE_TIME,     /* Wall-clock time measurement */
    CMLTN_PROFILE_CALLS     /* Function call counting */
} CmltnProfileMode;

/* Per-function profiling data */
typedef struct {
    const char *name;
    unsigned long long call_count;
    unsigned long long total_ns;   /* nanoseconds */
    unsigned long long min_ns;
    unsigned long long max_ns;
} CmltnProfileFunc;

/* Profiler context */
typedef struct {
    CmltnProfileMode mode;
    CmltnProfileFunc *funcs;
    size_t func_count;
    size_t func_cap;
    unsigned long long total_calls;
    unsigned long long total_ns;
    bool enabled;
} CmltnProfiler;

/* Initialize profiler */
void cmltn_profile_init(CmltnProfiler *prof, CmltnProfileMode mode);

/* Set profiling mode */
void cmltn_profile_set_mode(CmltnProfiler *prof, CmltnProfileMode mode);

/* Enable/disable profiling */
void cmltn_profile_set_enabled(CmltnProfiler *prof, bool enabled);

/* Record a function call */
void cmltn_profile_record_call(CmltnProfiler *prof,
                               const char *func_name,
                               unsigned long long start_ns,
                               unsigned long long end_ns);

/* Get profiling data for a function (returns NULL if not found) */
const CmltnProfileFunc *cmltn_profile_get_func(const CmltnProfiler *prof,
                                                const char *name);

/* Print profiling report to stdout */
void cmltn_profile_report(const CmltnProfiler *prof);

/* Clean up profiler */
void cmltn_profile_cleanup(CmltnProfiler *prof);

/* Get current time in nanoseconds (monotonic clock) */
unsigned long long cmltn_profile_now_ns(void);

#endif
