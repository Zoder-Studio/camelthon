#include "target.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* Parse a single dash-separated component from a triple string.
 * Advances *ptr past the component and the following dash. */
static char *triple_component(const char **ptr) {
    const char *start = *ptr;
    const char *dash = strchr(start, '-');
    if (!dash) {
        /* Last component */
        size_t len = strlen(start);
        char *comp = malloc(len + 1);
        memcpy(comp, start, len + 1);
        *ptr = start + len;
        return comp;
    }
    size_t len = (size_t)(dash - start);
    char *comp = malloc(len + 1);
    memcpy(comp, start, len);
    comp[len] = '\0';
    *ptr = dash + 1;
    return comp;
}

static CmltnObjFormat obj_format_for_os(const char *os) {
    if (!os) return CMLTN_OBJ_UNKNOWN;
    if (strcmp(os, "linux") == 0 || strcmp(os, "android") == 0)
        return CMLTN_OBJ_ELF;
    if (strcmp(os, "darwin") == 0 || strcmp(os, "ios") == 0)
        return CMLTN_OBJ_MACHO;
    if (strcmp(os, "windows") == 0 || strcmp(os, "mingw") == 0)
        return CMLTN_OBJ_PECOFF;
    return CMLTN_OBJ_UNKNOWN;
}

CmltnTargetConfig cmltn_host_target(void) {
    CmltnTargetConfig cfg;
    memset(&cfg, 0, sizeof(cfg));

#if defined(__aarch64__) || defined(__arm64__)
    cfg.triple.arch = strdup_safe("aarch64");
#elif defined(__x86_64__)
    cfg.triple.arch = strdup_safe("x86_64");
#elif defined(__i386__)
    cfg.triple.arch = strdup_safe("i386");
#elif defined(__arm__)
    cfg.triple.arch = strdup_safe("arm");
#else
    cfg.triple.arch = strdup_safe("unknown");
#endif

#if defined(__ANDROID__)
    cfg.triple.os = strdup_safe("android");
#elif defined(__linux__)
    cfg.triple.os = strdup_safe("linux");
#elif defined(__APPLE__) && defined(__MACH__)
    cfg.triple.os = strdup_safe("darwin");
#elif defined(_WIN32)
    cfg.triple.os = strdup_safe("windows");
#else
    cfg.triple.os = strdup_safe("unknown");
#endif

    cfg.triple.vendor = strdup_safe("unknown");
    cfg.triple.env = strdup_safe("gnu");

    cfg.obj_format = obj_format_for_os(cfg.triple.os);
    cfg.address_size = 8;
    cfg.pointer_size = 8;
    cfg.assembler = strdup_safe("clang");
    cfg.linker = strdup_safe("clang");
    cfg.runtime_obj_suffix = strdup_safe(".o");

    return cfg;
}

static bool arch_supported(const char *arch) {
    return strcmp(arch, "aarch64") == 0 ||
           strcmp(arch, "x86_64") == 0 ||
           strcmp(arch, "arm64") == 0;
}

static bool os_supported(const char *os) {
    return strcmp(os, "linux") == 0 ||
           strcmp(os, "android") == 0 ||
           strcmp(os, "darwin") == 0 ||
           strcmp(os, "windows") == 0;
}

CmltnTargetConfig *cmltn_target_parse(const char *triple) {
    if (!triple) return NULL;

    CmltnTargetConfig *cfg = calloc(1, sizeof(CmltnTargetConfig));
    if (!cfg) return NULL;

    const char *p = triple;
    cfg->triple.arch = triple_component(&p);
    cfg->triple.vendor = triple_component(&p);
    cfg->triple.os = triple_component(&p);
    cfg->triple.env = triple_component(&p);

    if (!arch_supported(cfg->triple.arch) || !os_supported(cfg->triple.os)) {
        cmltn_target_free(cfg);
        return NULL;
    }

    cfg->obj_format = obj_format_for_os(cfg->triple.os);

    /* Default sizes based on arch */
    if (strcmp(cfg->triple.arch, "x86_64") == 0 ||
        strcmp(cfg->triple.arch, "aarch64") == 0 ||
        strcmp(cfg->triple.arch, "arm64") == 0) {
        cfg->address_size = 8;
        cfg->pointer_size = 8;
    } else {
        cfg->address_size = 4;
        cfg->pointer_size = 4;
    }

    cfg->assembler = strdup_safe("clang");
    cfg->linker = strdup_safe("clang");
    cfg->runtime_obj_suffix = strdup_safe(".o");

    return cfg;
}

void cmltn_target_free(CmltnTargetConfig *cfg) {
    if (!cfg) return;
    free(cfg->triple.arch);
    free(cfg->triple.vendor);
    free(cfg->triple.os);
    free(cfg->triple.env);
    free(cfg->assembler);
    free(cfg->linker);
    free(cfg->runtime_obj_suffix);
    free(cfg);
}

bool cmltn_target_supported(const CmltnTargetConfig *cfg) {
    if (!cfg) return false;
    return arch_supported(cfg->triple.arch) && os_supported(cfg->triple.os);
}

const char *cmltn_target_describe(const CmltnTargetConfig *cfg) {
    static char buf[256];
    if (!cfg) return "unknown";
    snprintf(buf, sizeof(buf),
             "%s-%s-%s-%s (%s, %d-bit)",
             cfg->triple.arch, cfg->triple.vendor,
             cfg->triple.os, cfg->triple.env,
             cfg->obj_format == CMLTN_OBJ_ELF ? "ELF" :
             cfg->obj_format == CMLTN_OBJ_MACHO ? "Mach-O" :
             cfg->obj_format == CMLTN_OBJ_PECOFF ? "PE/COFF" : "unknown",
             cfg->address_size * 8);
    return buf;
}
