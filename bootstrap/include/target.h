#ifndef CAMELTHON_TARGET_H
#define CAMELTHON_TARGET_H

#include <stddef.h>
#include <stdbool.h>

/* Target triple: <arch>-<vendor>-<os>-<environment> */
typedef struct {
    char *arch;      /* e.g. "aarch64", "x86_64", "arm" */
    char *vendor;    /* e.g. "pc", "unknown", "apple" */
    char *os;        /* e.g. "linux", "android", "darwin", "windows" */
    char *env;       /* e.g. "gnu", "eabi", "msvc" */
} CmltnTarget;

/* Object file format */
typedef enum {
    CMLTN_OBJ_UNKNOWN,
    CMLTN_OBJ_ELF,
    CMLTN_OBJ_MACHO,
    CMLTN_OBJ_PECOFF
} CmltnObjFormat;

/* Target configuration: arch, ABI, object format, assembler, linker */
typedef struct {
    CmltnTarget triple;
    CmltnObjFormat obj_format;
    int address_size;      /* 4 or 8 */
    int pointer_size;      /* 4 or 8 */
    const char *assembler; /* e.g. "clang", "aarch64-linux-gnu-as" */
    const char *linker;    /* e.g. "clang", "ld.lld" */
    const char *runtime_obj_suffix;
} CmltnTargetConfig;

/* Host target detection */
CmltnTargetConfig cmltn_host_target(void);

/* Parse a target triple string into a CmltnTargetConfig.
 * Returns NULL on failure (unsupported target). */
CmltnTargetConfig *cmltn_target_parse(const char *triple);

/* Free a target config */
void cmltn_target_free(CmltnTargetConfig *cfg);

/* Check whether a target is supported for native codegen */
bool cmltn_target_supported(const CmltnTargetConfig *cfg);

/* Return a human-readable description of a target */
const char *cmltn_target_describe(const CmltnTargetConfig *cfg);

#endif
