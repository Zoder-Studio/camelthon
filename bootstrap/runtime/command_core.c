#define _GNU_SOURCE
#include "command_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} CmdBuf;

static void buf_init(CmdBuf *b) { b->data = NULL; b->len = 0; b->cap = 0; }

static void buf_append(CmdBuf *b, const char *data, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 256;
        while (cap < b->len + n + 1) cap *= 2;
        char *nb = realloc(b->data, cap);
        if (!nb) return;
        b->data = nb;
        b->cap = cap;
    }
    memcpy(b->data + b->len, data, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void buf_finish(CmdBuf *b) {
    if (!b->data) {
        b->data = malloc(1);
        if (b->data) b->data[0] = '\0';
    }
}

void cmd_result_init(CmdResult *r) {
    if (!r) return;
    memset(r, 0, sizeof(*r));
    r->exit_status = -1;
}

void cmd_result_free(CmdResult *r) {
    if (!r) return;
    free(r->out);
    free(r->err);
    memset(r, 0, sizeof(*r));
    r->exit_status = -1;
}

static void set_result_err(CmdResult *r, const char *msg) {
    free(r->err);
    r->err = strdup(msg ? msg : "");
    r->err_len = r->err ? strlen(r->err) : 0;
}

static int make_pipe(int fds[2]) {
    if (pipe(fds) != 0) return -1;
    fcntl(fds[0], F_SETFL, fcntl(fds[0], F_GETFL, 0) | O_NONBLOCK);
    return 0;
}

// Core runner. If argv is NULL, runs "/bin/sh -c command".
static int cmd_run(const char *command, char *const argv[], int timeout_ms, CmdResult *r) {
    cmd_result_init(r);
    r->out = strdup("");
    r->err = strdup("");
    r->out_len = 0;
    r->err_len = 0;

    if ((!argv && (!command || command[0] == '\0')) || (argv && !argv[0])) {
        set_result_err(r, "empty command");
        return -1;
    }

    int outp[2], errp[2];
    if (make_pipe(outp) != 0) {
        set_result_err(r, "failed to create stdout pipe");
        return -1;
    }
    if (make_pipe(errp) != 0) {
        close(outp[0]); close(outp[1]);
        set_result_err(r, "failed to create stderr pipe");
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(outp[0]); close(outp[1]);
        close(errp[0]); close(errp[1]);
        set_result_err(r, "failed to fork child process");
        return -1;
    }

    if (pid == 0) {
        // Child: own process group so the parent can kill the whole tree.
        setsid();
        dup2(outp[1], STDOUT_FILENO);
        dup2(errp[1], STDERR_FILENO);
        close(outp[0]); close(outp[1]);
        close(errp[0]); close(errp[1]);
        if (argv) {
            execvp(argv[0], argv);
        } else {
            execl("/bin/sh", "sh", "-c", command, (char *)NULL);
        }
        dprintf(STDERR_FILENO, "camelthon: failed to launch command: %s\n", strerror(errno));
        _exit(127);
    }

    // Parent.
    close(outp[1]);
    close(errp[1]);
    CmdBuf outb, errb;
    buf_init(&outb);
    buf_init(&errb);

    long long deadline = 0;
    if (timeout_ms > 0) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        deadline = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 + timeout_ms;
    }
    int out_open = 1, err_open = 1;
    int timed_out = 0;
    struct pollfd fds[2];
    fds[0].fd = outp[0];
    fds[0].events = POLLIN;
    fds[1].fd = errp[0];
    fds[1].events = POLLIN;

    while (out_open || err_open) {
        int wait_ms = -1;
        if (timeout_ms > 0) {
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            long long now = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
            long long remaining = deadline - now;
            if (remaining <= 0) { timed_out = 1; break; }
            wait_ms = (int)remaining;
        }
        int pr = poll(fds, 2, wait_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (pr == 0) {
            timed_out = 1;
            break;
        }
        char tmp[4096];
        for (int i = 0; i < 2; i++) {
            if (fds[i].fd < 0) continue;
            if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            for (;;) {
                ssize_t n = read(fds[i].fd, tmp, sizeof(tmp));
                if (n > 0) {
                    if (i == 0) buf_append(&outb, tmp, (size_t)n);
                    else buf_append(&errb, tmp, (size_t)n);
                } else if (n == 0) {
                    close(fds[i].fd);
                    fds[i].fd = -1;
                    if (i == 0) out_open = 0; else err_open = 0;
                    break;
                } else {
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    close(fds[i].fd);
                    fds[i].fd = -1;
                    if (i == 0) out_open = 0; else err_open = 0;
                    break;
                }
            }
        }
    }

    if (timed_out) {
        kill(-pid, SIGKILL);
        kill(pid, SIGKILL);
    }
    if (fds[0].fd >= 0) close(fds[0].fd);
    if (fds[1].fd >= 0) close(fds[1].fd);

    int status = 0;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);

    buf_finish(&outb);
    buf_finish(&errb);
    free(r->out);
    free(r->err);
    r->out = outb.data ? outb.data : strdup("");
    r->err = errb.data ? errb.data : strdup("");
    r->out_len = outb.len;
    r->err_len = errb.len;
    r->timed_out = timed_out;
    r->launched = 1;

    if (timed_out) {
        r->exit_status = -1;
        size_t old = r->err_len;
        const char *msg = "camelthon: command timed out\n";
        char *nb = realloc(r->err, old + strlen(msg) + 1);
        if (nb) {
            memcpy(nb + old, msg, strlen(msg) + 1);
            r->err = nb;
            r->err_len = old + strlen(msg);
        }
    } else if (WIFEXITED(status)) {
        r->exit_status = WEXITSTATUS(status);
    } else if (WIFSIGNALED(status)) {
        r->exit_status = -1;
    } else {
        r->exit_status = -1;
    }
    return 0;
}

int cmd_run_shell(const char *command, int timeout_ms, CmdResult *r) {
    return cmd_run(command, NULL, timeout_ms, r);
}

int cmd_run_argv(char *const argv[], int timeout_ms, CmdResult *r) {
    return cmd_run(NULL, argv, timeout_ms, r);
}
