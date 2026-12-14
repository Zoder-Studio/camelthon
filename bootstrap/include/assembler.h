#ifndef CAMELTHON_ASSEMBLER_H
#define CAMELTHON_ASSEMBLER_H

#include <stddef.h>
#include <stdbool.h>

/* Assembler tool selection result */
typedef struct {
    const char *cmd;      /* assembler command (e.g. "clang", "aarch64-linux-gnu-as") */
    const char **args;    /* additional args */
    size_t arg_count;
} CmltnAsmTool;

/* Assembler invocation result */
typedef struct {
    int exit_code;
    char *stdout_data;
    char *stderr_data;
    size_t stdout_len;
    size_t stderr_len;
} CmltnAsmResult;

/* Detect the best available assembler for a given target.
 * Returns NULL if no suitable assembler is found. */
const CmltnAsmTool *cmltn_as_detect_tool(const char *target_arch,
                                         const char *obj_format);

/* Assemble a source file into an object file.
 * Returns 0 on success, non-zero on failure. result is filled with
 * exit code and captured output (caller must free result.stdout_data
 * and result.stderr_data). */
int cmltn_as_assemble(const CmltnAsmTool *tool,
                      const char *target_arch,
                      const char *input_path,
                      const char *output_path,
                      CmltnAsmResult *result);

/* Free an assembler result */
void cmltn_as_result_free(CmltnAsmResult *result);

/* Check whether an object file appears valid (non-empty, magic bytes). */
bool cmltn_as_validate_object(const char *path);

#endif
