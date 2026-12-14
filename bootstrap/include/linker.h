#ifndef CAMELTHON_LINKER_H
#define CAMELTHON_LINKER_H

#include <stddef.h>
#include <stdbool.h>

/* Linker tool selection result */
typedef struct {
    const char *cmd;      /* linker command (e.g. "clang", "ld.lld") */
    const char **args;    /* additional args */
    size_t arg_count;
} CmltnLdTool;

/* Linker invocation result */
typedef struct {
    int exit_code;
    char *stdout_data;
    char *stderr_data;
    size_t stdout_len;
    size_t stderr_len;
} CmltnLdResult;

/* Detect the best available linker for a given target.
 * Returns NULL if no suitable linker is found. */
const CmltnLdTool *cmltn_ld_detect_tool(const char *target_arch,
                                        const char *obj_format);

/* Link object files into an executable or shared library.
 * is_executable: true for executable, false for shared library.
 * Returns 0 on success, non-zero on failure. */
int cmltn_ld_link(const CmltnLdTool *tool,
                  const char **inputs, size_t input_count,
                  const char *output_path,
                  bool is_executable,
                  const char **libs, size_t lib_count,
                  CmltnLdResult *result);

/* Free a linker result */
void cmltn_ld_result_free(CmltnLdResult *result);

/* Check whether an output file appears valid (non-empty). */
bool cmltn_ld_validate_output(const char *path);

#endif
