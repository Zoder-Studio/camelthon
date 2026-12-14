#include "linker.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <sys/stat.h>

/* ---------------------------------------------------------------
 * Tool detection
 * --------------------------------------------------------------- */

static const CmltnLdTool TOOL_CLANG_LD = {
    .cmd = "clang",
    .args = NULL,
    .arg_count = 0,
};

static const CmltnLdTool TOOL_LLD = {
    .cmd = "ld.lld",
    .args = NULL,
    .arg_count = 0,
};

const CmltnLdTool *cmltn_ld_detect_tool(const char *target_arch,
                                        const char *obj_format) {
    (void)target_arch;
    (void)obj_format;

    if (access("/data/data/com.termux/files/usr/bin/clang", X_OK) == 0 ||
        access("/usr/bin/clang", X_OK) == 0) {
        return &TOOL_CLANG_LD;
    }

    if (access("/data/data/com.termux/files/usr/bin/ld.lld", X_OK) == 0 ||
        access("/usr/bin/ld.lld", X_OK) == 0) {
        return &TOOL_LLD;
    }

    return NULL;
}

/* ---------------------------------------------------------------
 * Result helpers
 * --------------------------------------------------------------- */

static void cmltn_ld_result_init(CmltnLdResult *r) {
    r->exit_code = -1;
    r->stdout_data = NULL;
    r->stderr_data = NULL;
    r->stdout_len = 0;
    r->stderr_len = 0;
}

void cmltn_ld_result_free(CmltnLdResult *result) {
    if (!result) return;
    free(result->stdout_data);
    free(result->stderr_data);
    result->stdout_data = NULL;
    result->stderr_data = NULL;
    result->stdout_len = 0;
    result->stderr_len = 0;
}

/* ---------------------------------------------------------------
 * Run a command with argv, capture stdout/stderr
 * --------------------------------------------------------------- */

static int run_capture(char *argv[], char **stdout_data, size_t *stdout_len,
                       char **stderr_data, size_t *stderr_len) {
    int out_pipe[2], err_pipe[2];
    if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0) {
        if (out_pipe[0] >= 0) close(out_pipe[0]);
        if (out_pipe[1] >= 0) close(out_pipe[1]);
        if (err_pipe[0] >= 0) close(err_pipe[0]);
        if (err_pipe[1] >= 0) close(err_pipe[1]);
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(out_pipe[0]); close(out_pipe[1]);
        close(err_pipe[0]); close(err_pipe[1]);
        return -1;
    }

    if (pid == 0) {
        dup2(out_pipe[1], STDOUT_FILENO);
        dup2(err_pipe[1], STDERR_FILENO);
        close(out_pipe[0]); close(out_pipe[1]);
        close(err_pipe[0]); close(err_pipe[1]);

        execvp(argv[0], argv);
        _exit(127);
    }

    close(out_pipe[1]);
    close(err_pipe[1]);

    size_t out_cap = 4096, out_total = 0;
    char *out_buf = malloc(out_cap);
    ssize_t n;
    while ((n = read(out_pipe[0], out_buf + out_total,
                      out_cap - out_total - 1)) > 0) {
        out_total += (size_t)n;
        if (out_total + 1 >= out_cap) {
            out_cap *= 2;
            out_buf = realloc(out_buf, out_cap);
        }
    }
    out_buf[out_total] = '\0';
    close(out_pipe[0]);

    size_t err_cap = 4096, err_total = 0;
    char *err_buf = malloc(err_cap);
    while ((n = read(err_pipe[0], err_buf + err_total,
                      err_cap - err_total - 1)) > 0) {
        err_total += (size_t)n;
        if (err_total + 1 >= err_cap) {
            err_cap *= 2;
            err_buf = realloc(err_buf, err_cap);
        }
    }
    err_buf[err_total] = '\0';
    close(err_pipe[0]);

    int status = 0;
    waitpid(pid, &status, 0);
    int exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;

    *stdout_data = out_buf;
    *stdout_len = out_total;
    *stderr_data = err_buf;
    *stderr_len = err_total;
    return exit_code;
}

int cmltn_ld_link(const CmltnLdTool *tool,
                  const char **inputs, size_t input_count,
                  const char *output_path,
                  bool is_executable,
                  const char **libs, size_t lib_count,
                  CmltnLdResult *result) {
    if (!tool || !inputs || !output_path || !result) return -1;
    cmltn_ld_result_init(result);

    char *argv[128];
    int argc = 0;
    argv[argc++] = (char *)tool->cmd;

    for (size_t i = 0; i < tool->arg_count; i++) {
        argv[argc++] = (char *)tool->args[i];
    }

    if (is_executable) {
        argv[argc++] = "-o";
        argv[argc++] = (char *)output_path;
    } else {
        argv[argc++] = "-shared";
        argv[argc++] = "-o";
        argv[argc++] = (char *)output_path;
    }

    for (size_t i = 0; i < input_count; i++) {
        argv[argc++] = (char *)inputs[i];
    }

    for (size_t i = 0; i < lib_count; i++) {
        char lib_arg[64];
        snprintf(lib_arg, sizeof(lib_arg), "-l%s", libs[i]);
        argv[argc++] = strdup(lib_arg);
    }

    argv[argc] = NULL;

    int rc = run_capture(argv,
                         &result->stdout_data, &result->stdout_len,
                         &result->stderr_data, &result->stderr_len);
    result->exit_code = rc;

    /* Free strdup'd lib args. They start after: cmd + tool_args +
     * (-o + output) or (-shared + -o + output) + inputs */
    size_t lib_start = 1 + tool->arg_count + (is_executable ? 2 : 3) + input_count;
    for (size_t i = lib_start; i < lib_start + lib_count; i++) {
        free(argv[i]);
    }

    return rc;
}

/* ---------------------------------------------------------------
 * Output validation
 * --------------------------------------------------------------- */

bool cmltn_ld_validate_output(const char *path) {
    if (!path) return false;
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return false;
    if (st.st_size == 0) return false;

    FILE *f = fopen(path, "rb");
    if (!f) return false;
    unsigned char magic[4];
    size_t got = fread(magic, 1, 4, f);
    fclose(f);
    if (got < 4) return false;
    return magic[0] == 0x7f && magic[1] == 'E' &&
           magic[2] == 'L' && magic[3] == 'F';
}
