#include "../include/project.h"

#include <sys/stat.h>
#include <unistd.h>
#include <limits.h>
#include <libgen.h>

#define PJOIN_MAX 4096

static bool is_project_marker(const char *dir) {
    char path[PJOIN_MAX];
    struct stat st;
    snprintf(path, sizeof(path), "%s/.cmlcfg", dir);
    if (stat(path, &st) == 0) return true;
    snprintf(path, sizeof(path), "%s/.cmlroot", dir);
    if (stat(path, &st) == 0) return true;
    return false;
}

char *project_root_for_source(const char *source_path) {
    char resolved[PATH_MAX];
    const char *abs = realpath(source_path, resolved);
    char *full = strdup_safe(abs ? resolved : source_path);
    if (!full) return NULL;

    char *dir = strdup_safe(full);
    free(full);
    char *cur = strdup_safe(dirname(dir));
    free(dir);

    char *result = NULL;
    for (;;) {
        if (is_project_marker(cur)) {
            result = strdup_safe(cur);
            break;
        }
        char *copy = strdup_safe(cur);
        char *parent = dirname(copy);
        if (parent == NULL || strcmp(parent, cur) == 0 || strcmp(parent, ".") == 0) {
            free(copy);
            break;
        }
        char *next = strdup_safe(parent);
        free(copy);
        free(cur);
        cur = next;
    }
    if (!result) result = strdup_safe(cur);
    free(cur);

    // Prefer a canonical path for the fallback dir as well.
    if (result) {
        char canon[PATH_MAX];
        if (realpath(result, canon)) {
            free(result);
            result = strdup_safe(canon);
        }
    }
    return result;
}

// Validate import segments and build "<root>/<import>" without a trailing
// extension decision. Returns a newly allocated string or NULL with err set.
static char *build_import_path(const char *root, const char *import_path,
                               bool allow_extension, char *err, size_t errlen) {
    if (!import_path || import_path[0] != '/') {
        snprintf(err, errlen,
                 "relative import '%s' is not allowed; project import paths must start with '/'",
                 import_path ? import_path : "");
        return NULL;
    }
    if (strstr(import_path, "..")) {
        snprintf(err, errlen,
                 "import '%s' escapes the project root (path traversal is not allowed)",
                 import_path);
        return NULL;
    }

    // Validate each segment: reject empty-ish traversal segments, preserve
    // spaces and other characters verbatim.
    const char *p = import_path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        const char *start = p;
        while (*p && *p != '/') p++;
        size_t seglen = (size_t)(p - start);
        if (seglen == 1 && start[0] == '.') {
            snprintf(err, errlen, "import '%s' contains a '.' segment", import_path);
            return NULL;
        }
        if (seglen == 2 && start[0] == '.' && start[1] == '.') {
            snprintf(err, errlen,
                     "import '%s' escapes the project root (path traversal is not allowed)",
                     import_path);
            return NULL;
        }
    }

    if (!allow_extension) {
        const char *last = strrchr(import_path, '/');
        last = last ? last + 1 : import_path;
        if (strchr(last, '.')) {
            snprintf(err, errlen,
                     "invalid file extension in import '%s' (only .cmltn is supported)",
                     import_path);
            return NULL;
        }
    }

    char *full = malloc(strlen(root) + strlen(import_path) + 2);
    if (!full) {
        snprintf(err, errlen, "out of memory");
        return NULL;
    }
    sprintf(full, "%s%s", root, import_path);
    return full;
}

static bool inside_root(const char *root, const char *path) {
    char canon_root[PATH_MAX];
    char canon_path[PATH_MAX];
    if (!realpath(root, canon_root)) return false;
    if (!realpath(path, canon_path)) return false;
    size_t rlen = strlen(canon_root);
    if (strncmp(canon_path, canon_root, rlen) != 0) return false;
    if (canon_path[rlen] != '/' && canon_path[rlen] != '\0') return false;
    return true;
}

char *project_resolve_file(const char *root, const char *import_path,
                           char *err, size_t errlen) {
    if (err && errlen) err[0] = '\0';
    const char *last = strrchr(import_path ? import_path : "", '/');
    last = last ? last + 1 : import_path;
    const char *dot = last ? strrchr(last, '.') : NULL;
    bool has_ext = dot != NULL;
    bool is_cmltn = has_ext && strcmp(dot, ".cmltn") == 0;

    if (has_ext && !is_cmltn) {
        snprintf(err, errlen,
                 "invalid file extension in import '%s' (only .cmltn is supported)",
                 import_path);
        return NULL;
    }

    char *base = build_import_path(root, import_path, true, err, errlen);
    if (!base) return NULL;

    char candidate[PJOIN_MAX];
    if (is_cmltn) {
        snprintf(candidate, sizeof(candidate), "%s", base);
    } else {
        snprintf(candidate, sizeof(candidate), "%s.cmltn", base);
    }
    free(base);

    struct stat st;
    if (stat(candidate, &st) != 0 || !S_ISREG(st.st_mode)) {
        snprintf(err, errlen, "import not found: '%s'", import_path);
        return NULL;
    }
    if (!inside_root(root, candidate)) {
        snprintf(err, errlen,
                 "import '%s' escapes the project root (path traversal is not allowed)",
                 import_path);
        return NULL;
    }

    char canon[PATH_MAX];
    if (!realpath(candidate, canon)) {
        snprintf(err, errlen, "cannot resolve import '%s'", import_path);
        return NULL;
    }
    return strdup_safe(canon);
}

char *project_resolve_dir(const char *root, const char *import_path,
                          char *err, size_t errlen) {
    if (err && errlen) err[0] = '\0';
    if (!import_path || import_path[0] != '/') {
        snprintf(err, errlen,
                 "relative import '%s' is not allowed; project import paths must start with '/'",
                 import_path ? import_path : "");
        return NULL;
    }
    char *base = build_import_path(root, import_path, true, err, errlen);
    if (!base) return NULL;

    struct stat st;
    if (stat(base, &st) != 0 || !S_ISDIR(st.st_mode)) {
        snprintf(err, errlen, "import directory not found: '%s'", import_path);
        free(base);
        return NULL;
    }
    if (!inside_root(root, base)) {
        snprintf(err, errlen,
                 "import '%s' escapes the project root (path traversal is not allowed)",
                 import_path);
        free(base);
        return NULL;
    }
    char canon[PATH_MAX];
    if (!realpath(base, canon)) {
        snprintf(err, errlen, "cannot resolve import directory '%s'", import_path);
        free(base);
        return NULL;
    }
    free(base);
    return strdup_safe(canon);
}
