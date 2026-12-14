#ifndef CAMELTHON_DEBUG_H
#define CAMELTHON_DEBUG_H

#include "ast.h"
#include <stddef.h>
#include <stdbool.h>

/* Debug info kind */
typedef enum {
    CMLTN_DEBUG_NONE,       /* No debug info */
    CMLTN_DEBUG_LINE_NUMBERS, /* .file / .loc directives only */
    CMLTN_DEBUG_DWARF,      /* Full DWARF debug sections */
} CmltnDebugKind;

/* Debug context */
typedef struct {
    CmltnDebugKind kind;
    int file_id;
    int last_line;
    int last_column;
    bool has_dwarf;
} CmltnDebug;

void cmltn_debug_init(CmltnDebug *dbg, CmltnDebugKind kind);
void cmltn_debug_set_kind(CmltnDebug *dbg, CmltnDebugKind kind);

/* Emit .file directive for assembly output */
void cmltn_debug_emit_file(FILE *out, int file_id, const char *path);

/* Emit .loc directive for assembly output */
void cmltn_debug_emit_loc(FILE *out, CmltnDebug *dbg, int line, int col);

/* Emit DWARF debug sections for a compiled program */
bool cmltn_debug_emit_dwarf(FILE *out,
                            const char *output_path,
                            const char **source_files,
                            size_t source_count,
                            const char **function_names,
                            size_t function_count,
                            int *function_line_numbers);

/* Get the current debug kind */
CmltnDebugKind cmltn_debug_get_kind(const CmltnDebug *dbg);

#endif
