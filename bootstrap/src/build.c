#include "build.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <sys/stat.h>

void cmltn_build_cache_init(CmltnBuildCache *cache) {
    if (!cache) return;
    cache->entries = NULL;
    cache->count = 0;
    cache->cap = 0;
}

void cmltn_build_cache_cleanup(CmltnBuildCache *cache) {
    if (!cache) return;
    for (size_t i = 0; i < cache->count; i++) {
        free(cache->entries[i].source_path);
        free(cache->entries[i].output_path);
    }
    free(cache->entries);
    cache->entries = NULL;
    cache->count = 0;
    cache->cap = 0;
}

static CmltnBuildCacheEntry *cache_find(CmltnBuildCache *cache,
                                         const char *source_path) {
    for (size_t i = 0; i < cache->count; i++) {
        if (strcmp(cache->entries[i].source_path, source_path) == 0)
            return &cache->entries[i];
    }
    return NULL;
}

/* Check if a source file needs recompilation based on modification times.
 * Returns true if the output is missing, older than the source, or not cached. */
bool cmltn_build_needs_recompile(CmltnBuildCache *cache,
                                  const char *source_path,
                                  const char *output_path) {
    if (!cache || !source_path || !output_path) return true;

    CmltnBuildCacheEntry *entry = cache_find(cache, source_path);
    if (!entry) {
        fprintf(stderr, "[build] cache miss for '%s'\n", source_path);
        return true; /* not in cache, needs build */
    }

    unsigned long long src_mtime = cmltn_build_file_mtime_ns(source_path);
    unsigned long long out_mtime = cmltn_build_file_mtime_ns(output_path);

    fprintf(stderr, "[build] src=%llu out=%llu cached_src=%llu cached_out=%llu\n",
            src_mtime, out_mtime, entry->source_mtime, entry->output_mtime);

    if (src_mtime == 0) return true; /* source doesn't exist */
    if (out_mtime == 0) return true; /* output doesn't exist */
    if (src_mtime > out_mtime) return true; /* source is newer than output */

    /* Check if cached mtimes match current files */
    if (entry->source_mtime != src_mtime || entry->output_mtime != out_mtime)
        return true;

    return false; /* up to date */
}

void cmltn_build_cache_record(CmltnBuildCache *cache,
                               const char *source_path,
                               const char *output_path,
                               unsigned long long source_mtime,
                               unsigned long long output_mtime) {
    if (!cache) return;

    CmltnBuildCacheEntry *entry = cache_find(cache, source_path);
    if (entry) {
        free(entry->source_path);
        free(entry->output_path);
        entry->source_path = strdup_safe(source_path);
        entry->output_path = strdup_safe(output_path);
        entry->source_mtime = source_mtime;
        entry->output_mtime = output_mtime;
        return;
    }

    if (cache->count + 1 > cache->cap) {
        size_t new_cap = cache->cap ? cache->cap * 2 : 16;
        CmltnBuildCacheEntry *new_entries = realloc(cache->entries,
            sizeof(CmltnBuildCacheEntry) * new_cap);
        if (!new_entries) return;
        cache->entries = new_entries;
        cache->cap = new_cap;
    }

    CmltnBuildCacheEntry *e = &cache->entries[cache->count++];
    e->source_path = strdup_safe(source_path);
    e->output_path = strdup_safe(output_path);
    e->source_mtime = source_mtime;
    e->output_mtime = output_mtime;
}

unsigned long long cmltn_build_file_mtime_ns(const char *path) {
    if (!path) return 0;
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return (unsigned long long)st.st_mtime * 1000000000ULL +
           (unsigned long long)st.st_mtim.tv_nsec;
}

/* Check whether a build is needed. Returns true if recompilation is required.
 * Does NOT perform the build itself - the caller decides. */
bool cmltn_build_needs_rebuild(CmltnBuildCache *cache,
                                const char *source_path,
                                const char *output_path) {
    return cmltn_build_needs_recompile(cache, source_path, output_path);
}

/* Record a successful build in the cache */
void cmltn_build_record(CmltnBuildCache *cache,
                         const char *source_path,
                         const char *output_path,
                         unsigned long long source_mtime,
                         unsigned long long output_mtime) {
    cmltn_build_cache_record(cache, source_path, output_path,
                              source_mtime, output_mtime);
}
