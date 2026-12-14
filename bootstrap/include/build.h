#ifndef CAMELTHON_BUILD_H
#define CAMELTHON_BUILD_H

#include <stddef.h>
#include <stdbool.h>

/* Build configuration */
typedef struct {
    const char *source_file;
    const char *output_file;
    const char *target_arch;
    bool save_temps;
    int opt_level;
    bool verbose;
} CmltnBuildConfig;

/* Build result */
typedef struct {
    bool success;
    bool from_cache;       /* true if result was cached, false if rebuilt */
    unsigned long long build_ns;
    char error_msg[512];
} CmltnBuildResult;

/* Build cache entry */
typedef struct {
    char *source_path;
    char *output_path;
    unsigned long long source_mtime;
    unsigned long long output_mtime;
} CmltnBuildCacheEntry;

/* Build cache */
typedef struct {
    CmltnBuildCacheEntry *entries;
    size_t count;
    size_t cap;
} CmltnBuildCache;

/* Initialize build cache */
void cmltn_build_cache_init(CmltnBuildCache *cache);

/* Free build cache */
void cmltn_build_cache_cleanup(CmltnBuildCache *cache);

/* Check if a source file needs recompilation (based on mtime) */
bool cmltn_build_needs_rebuild(CmltnBuildCache *cache,
                                const char *source_path,
                                const char *output_path);

/* Record a successful build in the cache */
void cmltn_build_record(CmltnBuildCache *cache,
                         const char *source_path,
                         const char *output_path,
                         unsigned long long source_mtime,
                         unsigned long long output_mtime);

/* Get file modification time in nanoseconds (0 if not found) */
unsigned long long cmltn_build_file_mtime_ns(const char *path);

#endif
