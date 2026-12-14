#include "assembler.h"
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

static const CmltnAsmTool TOOL_CLANG = {
    .cmd = "clang",
    .args = (const char *[]) { "-c", "-x", "assembler" },
    .arg_count = 3,
};

static const CmltnAsmTool TOOL_GNU_AS = {
    .cmd = "as",
    .args = NULL,
    .arg_count = 0,
};

const CmltnAsmTool *cmltn_as_detect_tool(const char *target_arch,
                                         const char *obj_format) {
    (void)target_arch;
    (void)obj_format;

    if (access("/data/data/com.termux/files/usr/bin/clang", X_OK) == 0 ||
        access("/usr/bin/clang", X_OK) == 0 ||
        access("/bin/clang", X_OK) == 0) {
        return &TOOL_CLANG;
    }

    if (access("/data/data/com.termux/files/usr/bin/as", X_OK) == 0 ||
        access("/usr/bin/as", X_OK) == 0) {
        return &TOOL_GNU_AS;
    }

    return NULL;
}

/* ---------------------------------------------------------------
 * Result helpers
 * --------------------------------------------------------------- */

static void cmltn_as_result_init(CmltnAsmResult *r) {
    r->exit_code = -1;
    r->stdout_data = NULL;
    r->stderr_data = NULL;
    r->stdout_len = 0;
    r->stderr_len = 0;
}

void cmltn_as_result_free(CmltnAsmResult *result) {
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

int cmltn_as_assemble(const CmltnAsmTool *tool,
                      const char *target_arch,
                      const char *input_path,
                      const char *output_path,
                      CmltnAsmResult *result) {
    if (!tool || !input_path || !output_path || !result) return -1;
    cmltn_as_result_init(result);

    /* Build argv array */
    char *argv[32];
    int argc = 0;
    argv[argc++] = (char *)tool->cmd;

    for (size_t i = 0; i < tool->arg_count; i++) {
        argv[argc++] = (char *)tool->args[i];
    }

    if (target_arch && *target_arch) {
        argv[argc++] = "-target";
        argv[argc++] = (char *)target_arch;
    }

    argv[argc++] = "-c";
    argv[argc++] = "-x";
    argv[argc++] = "assembler";
    argv[argc++] = "-o";
    argv[argc++] = (char *)output_path;
    argv[argc++] = (char *)input_path;
    argv[argc] = NULL;

    int rc = run_capture(argv,
                         &result->stdout_data, &result->stdout_len,
                         &result->stderr_data, &result->stderr_len);
    result->exit_code = rc;
    return rc;
}

/* ---------------------------------------------------------------
 * Object validation
 * --------------------------------------------------------------- */

bool cmltn_as_validate_object(const char *path) {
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
