#ifndef CAMELTHON_COMMAND_CORE_H
#define CAMELTHON_COMMAND_CORE_H

#include <stddef.h>

// Shared system-command execution used by the interpreter and native runtime.
// Runs a child process, capturing stdout and stderr separately, enforcing a
// timeout and cleaning up the whole process group.

typedef struct {
    int exit_status;   // exit code; -1 on launch failure or timeout
    int timed_out;     // 1 if the timeout fired
    int launched;      // 1 if the process was successfully started
    char *out;         // captured stdout (NUL-terminated, may contain NULs)
    size_t out_len;
    char *err;         // captured stderr (NUL-terminated)
    size_t err_len;
} CmdResult;

void cmd_result_init(CmdResult *r);
void cmd_result_free(CmdResult *r);

// Execute a command string through "/bin/sh -c". Returns 0 if the process ran
// (regardless of exit status), -1 on launch failure (r->err set).
int cmd_run_shell(const char *command, int timeout_ms, CmdResult *r);

// Execute an argument vector directly with execvp (no shell parsing). The
// argv array must be NULL-terminated. This is the future-facing API; the
// current "!command(uses: ...)" syntax uses cmd_run_shell.
int cmd_run_argv(char *const argv[], int timeout_ms, CmdResult *r);

#endif
