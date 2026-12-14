#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include "command_core.h"
#include "../include/permissions.h"
#include "net_core.h"
#include "json_core.h"
#include "net_core.c"
#include "json_core.c"
#include "graphics_core.c"
#include "command_core.c"
#include <sys/stat.h>

// Camelthon native runtime used by compiler-generated machine code.
// All values are heap-allocated RtValue* and are passed/returned in x0 on ARM64.
// (Bootstrap stage: memory is reclaimed by process exit.)

typedef enum {
    RT_NULL,
    RT_INT,
    RT_FLOAT,
    RT_BOOL,
    RT_STRING,
    RT_LIST
} RtType;

typedef struct RtValue RtValue;

struct RtValue {
    RtType type;
    union {
        long long i;
        double f;
        int b;
        char *s;
        struct {
            RtValue **items;
            long count;
            long capacity;
        } list;
    };
};

static RtValue *rt_alloc(RtType t) {
    RtValue *v = calloc(1, sizeof(RtValue));
    if (!v) { fprintf(stderr, "Out of memory\n"); exit(70); }
    v->type = t;
    return v;
}

RtValue *rt_null(void) { return rt_alloc(RT_NULL); }

RtValue *rt_int(long long x) {
    RtValue *v = rt_alloc(RT_INT);
    v->i = x;
    return v;
}

RtValue *rt_float(double x) {
    RtValue *v = rt_alloc(RT_FLOAT);
    v->f = x;
    return v;
}

RtValue *rt_bool(int x) {
    RtValue *v = rt_alloc(RT_BOOL);
    v->b = x ? 1 : 0;
    return v;
}

RtValue *rt_string(const char *s) {
    RtValue *v = rt_alloc(RT_STRING);
    v->s = strdup(s ? s : "");
    return v;
}

static RtValue *rt_list_new(void) {
    RtValue *v = rt_alloc(RT_LIST);
    v->list.items = NULL;
    v->list.count = 0;
    v->list.capacity = 0;
    return v;
}

RtValue *rt_list_append(RtValue *lst, RtValue *item) {
    if (!lst || lst->type != RT_LIST) return rt_null();
    if (lst->list.count + 1 > lst->list.capacity) {
        lst->list.capacity = lst->list.capacity < 4 ? 4 : lst->list.capacity * 2;
        lst->list.items = realloc(lst->list.items, sizeof(RtValue*) * lst->list.capacity);
    }
    lst->list.items[lst->list.count++] = item;
    return lst;
}

// Build a list from a buffer of item pointers. Items passed via array.
RtValue *rt_list_from(RtValue **items, long count) {
    RtValue *v = rt_list_new();
    for (long i = 0; i < count; i++) rt_list_append(v, items[i]);
    return v;
}

int rt_truthy(RtValue *v) {
    if (!v) return 0;
    switch (v->type) {
        case RT_NULL: return 0;
        case RT_INT: return v->i != 0;
        case RT_FLOAT: return v->f != 0.0;
        case RT_BOOL: return v->b != 0;
        default: return 1;
    }
}

long long rt_as_int(RtValue *v) {
    if (!v) return 0;
    if (v->type == RT_INT) return v->i;
    if (v->type == RT_BOOL) return v->b;
    if (v->type == RT_FLOAT) return (long long)v->f;
    return 0;
}

static char *rt_stringify(RtValue *v) {
    if (!v) return strdup("null");
    char buf[128];
    switch (v->type) {
        case RT_NULL: return strdup("null");
        case RT_INT: snprintf(buf, sizeof(buf), "%lld", v->i); return strdup(buf);
        case RT_FLOAT: snprintf(buf, sizeof(buf), "%g", v->f); return strdup(buf);
        case RT_BOOL: return strdup(v->b ? "true" : "false");
        case RT_STRING: return strdup(v->s);
        case RT_LIST: {
            size_t cap = 128, len = 0;
            char *res = malloc(cap);
            res[len++] = '[';
            res[len] = '\0';
            for (long i = 0; i < v->list.count; i++) {
                char *s = rt_stringify(v->list.items[i]);
                size_t slen = strlen(s);
                if (i > 0) { s = realloc(s, slen + 2); memmove(s + 2, s, slen + 1); s[0]=','; s[1]=' '; slen += 2; }
                if (len + slen + 2 >= cap) { cap = cap * 2 + slen; res = realloc(res, cap); }
                memcpy(res + len, s, slen); len += slen; res[len] = '\0';
                free(s);
            }
            if (len + 2 >= cap) { cap += 2; res = realloc(res, cap); }
            res[len++] = ']'; res[len] = '\0';
            return res;
        }
    }
    return strdup("null");
}

static int rt_equal(RtValue *a, RtValue *b) {
    if (!a || !b) return a == b;
    if (a->type == RT_INT && b->type == RT_FLOAT) return (double)a->i == b->f;
    if (a->type == RT_FLOAT && b->type == RT_INT) return a->f == (double)b->i;
    if (a->type != b->type) return 0;
    switch (a->type) {
        case RT_NULL: return 1;
        case RT_INT: return a->i == b->i;
        case RT_FLOAT: return a->f == b->f;
        case RT_BOOL: return a->b == b->b;
        case RT_STRING: return strcmp(a->s, b->s) == 0;
        default: return a == b;
    }
}

static double rt_as_double(RtValue *v) {
    if (!v) return 0.0;
    if (v->type == RT_INT) return (double)v->i;
    if (v->type == RT_FLOAT) return v->f;
    if (v->type == RT_BOOL) return (double)v->b;
    return 0.0;
}

RtValue *rt_add(RtValue *a, RtValue *b) {
    if (!a) a = rt_null(); if (!b) b = rt_null();
    if (a->type == RT_STRING || b->type == RT_STRING) {
        char *sa = rt_stringify(a), *sb = rt_stringify(b);
        size_t n = strlen(sa) + strlen(sb) + 1;
        char *cat = malloc(n);
        strcpy(cat, sa); strcat(cat, sb);
        RtValue *v = rt_string(cat);
        free(sa); free(sb); free(cat);
        return v;
    }
    if (a->type == RT_FLOAT || b->type == RT_FLOAT) return rt_float(rt_as_double(a) + rt_as_double(b));
    return rt_int(rt_as_int(a) + rt_as_int(b));
}

RtValue *rt_sub(RtValue *a, RtValue *b) {
    if (a && b && (a->type == RT_FLOAT || b->type == RT_FLOAT)) return rt_float(rt_as_double(a) - rt_as_double(b));
    return rt_int(rt_as_int(a) - rt_as_int(b));
}

RtValue *rt_mul(RtValue *a, RtValue *b) {
    if (a && b && (a->type == RT_FLOAT || b->type == RT_FLOAT)) return rt_float(rt_as_double(a) * rt_as_double(b));
    return rt_int(rt_as_int(a) * rt_as_int(b));
}

RtValue *rt_div(RtValue *a, RtValue *b) {
    if (a && b && (a->type == RT_FLOAT || b->type == RT_FLOAT)) {
        double d = rt_as_double(b);
        if (d == 0.0) { fprintf(stderr, "Runtime Error: Division by zero\n"); exit(70); }
        return rt_float(rt_as_double(a) / d);
    }
    long long d = rt_as_int(b);
    if (d == 0) { fprintf(stderr, "Runtime Error: Division by zero\n"); exit(70); }
    return rt_int(rt_as_int(a) / d);
}

RtValue *rt_mod(RtValue *a, RtValue *b) {
    long long d = rt_as_int(b);
    if (d == 0) { fprintf(stderr, "Runtime Error: Division by zero\n"); exit(70); }
    return rt_int(rt_as_int(a) % d);
}

RtValue *rt_neg(RtValue *a) {
    if (a && a->type == RT_FLOAT) return rt_float(-a->f);
    return rt_int(-rt_as_int(a));
}

RtValue *rt_not(RtValue *a) { return rt_bool(!rt_truthy(a)); }

RtValue *rt_eq(RtValue *a, RtValue *b) { return rt_bool(rt_equal(a, b)); }
RtValue *rt_ne(RtValue *a, RtValue *b) { return rt_bool(!rt_equal(a, b)); }

static int rt_cmp(RtValue *a, RtValue *b) {
    if (a && b && (a->type == RT_STRING && b->type == RT_STRING)) return strcmp(a->s, b->s);
    double x = rt_as_double(a), y = rt_as_double(b);
    if (x < y) return -1;
    if (x > y) return 1;
    return 0;
}

RtValue *rt_lt(RtValue *a, RtValue *b) { return rt_bool(rt_cmp(a, b) < 0); }
RtValue *rt_le(RtValue *a, RtValue *b) { return rt_bool(rt_cmp(a, b) <= 0); }
RtValue *rt_gt(RtValue *a, RtValue *b) { return rt_bool(rt_cmp(a, b) > 0); }
RtValue *rt_ge(RtValue *a, RtValue *b) { return rt_bool(rt_cmp(a, b) >= 0); }

RtValue *rt_and(RtValue *a, RtValue *b) { return rt_bool(rt_truthy(a) && rt_truthy(b)); }
RtValue *rt_or(RtValue *a, RtValue *b) { return rt_bool(rt_truthy(a) || rt_truthy(b)); }

RtValue *rt_index(RtValue *lst, RtValue *idx) {
    if (!lst || lst->type != RT_LIST) return rt_null();
    long long i = rt_as_int(idx);
    if (i < 0 || i >= lst->list.count) return rt_null();
    return lst->list.items[i];
}

RtValue *rt_print(RtValue *v) {
    char *s = rt_stringify(v);
    printf("%s\n", s);
    free(s);
    return rt_null();
}

static char *process_multiline(const char *raw) {
    if (!raw) return strdup("");
    size_t len = strlen(raw);
    char *copy = strdup(raw);
    size_t line_count = 0, cap = 8;
    char **lines = malloc(sizeof(char*) * cap);
    char *start = copy;
    for (size_t i = 0; i <= len; i++) {
        if (copy[i] == '\n' || copy[i] == '\0') {
            char old = copy[i];
            copy[i] = '\0';
            if (line_count + 1 > cap) { cap *= 2; lines = realloc(lines, sizeof(char*) * cap); }
            lines[line_count++] = start;
            start = copy + i + 1;
            if (old == '\0') break;
        }
    }
    size_t start_idx = 0;
    if (line_count > 1 && lines[0][0] == '\0') start_idx = 1;
    size_t end_idx = line_count;
    while (end_idx > start_idx + 1) {
        char *l = lines[end_idx - 1];
        int blank = 1;
        for (char *p = l; *p; p++) {
            if (*p != ' ' && *p != '\t' && *p != '\r') { blank = 0; break; }
        }
        if (blank) end_idx--; else break;
    }
    int min_indent = -1;
    for (size_t i = start_idx + 1; i < end_idx; i++) {
        int spaces = 0;
        while (lines[i][spaces] == ' ') spaces++;
        if (lines[i][spaces] != '\0') {
            if (min_indent == -1 || spaces < min_indent) min_indent = spaces;
        }
    }
    if (min_indent < 0) min_indent = 0;
    size_t out_cap = len + 1;
    char *out = malloc(out_cap);
    out[0] = '\0';
    size_t out_len = 0;
    for (size_t i = start_idx; i < end_idx; i++) {
        char *l = lines[i];
        if (i > start_idx) {
            int spaces = 0;
            while (l[spaces] == ' ' && spaces < min_indent) spaces++;
            l += spaces;
        }
        size_t llen = strlen(l);
        if (out_len + llen + 2 >= out_cap) { out_cap = out_cap * 2 + llen + 2; out = realloc(out, out_cap); }
        strcpy(out + out_len, l);
        out_len += llen;
        if (i + 1 < end_idx) { out[out_len++] = '\n'; out[out_len] = '\0'; }
    }
    free(lines); free(copy);
    return out;
}

RtValue *rt_printml(RtValue *v) {
    if (!v || v->type != RT_STRING) {
        fprintf(stderr, "Runtime Error: !printml requires a string\n");
        return rt_print(v);
    }
    char *processed = process_multiline(v->s);
    printf("%s\n", processed);
    free(processed);
    return rt_null();
}

RtValue *rt_input(RtValue *prompt) {
    if (prompt) {
        char *s = rt_stringify(prompt);
        printf("%s", s);
        fflush(stdout);
        free(s);
    }
    char *line = NULL;
    size_t cap = 0;
    ssize_t n = getline(&line, &cap, stdin);
    if (n < 0) { free(line); return rt_string(""); }
    if (n > 0 && line[n - 1] == '\n') line[n - 1] = '\0';
    RtValue *v = rt_string(line);
    free(line);
    return v;
}

// ---------------------------------------------------------------------------
// Platform natives for the native backend (mapped by the code generator).
// ---------------------------------------------------------------------------

RtValue *rt_platform_os(void) {
#if defined(__ANDROID__)
    return rt_string("android");
#elif defined(__linux__)
    return rt_string("linux");
#elif defined(_WIN32)
    return rt_string("windows");
#elif defined(__APPLE__)
    return rt_string("macos");
#else
    return rt_string("unknown");
#endif
}

RtValue *rt_platform_arch(void) {
#if defined(__aarch64__) || defined(__arm64__)
    return rt_string("aarch64");
#elif defined(__x86_64__)
    return rt_string("x86_64");
#elif defined(__i386__)
    return rt_string("x86");
#elif defined(__arm__)
    return rt_string("arm");
#else
    return rt_string("unknown");
#endif
}

RtValue *rt_now_ms(void) {
    struct timespec ts;
#if defined(CLOCK_MONOTONIC)
    clock_gettime(CLOCK_MONOTONIC, &ts);
#else
    ts.tv_sec = time(NULL);
    ts.tv_nsec = 0;
#endif
    return rt_int((long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

RtValue *rt_unix_time(void) {
    return rt_int((long long)time(NULL));
}


extern int cmltn_perm_system_command;
RtValue *rt_command(RtValue *cmd, RtValue *timeout);

RtValue *rt_command(RtValue *cmd, RtValue *timeout) {
    RtValue *list = rt_list_new();
    if (!cmltn_perm_system_command) {
        const char *msg = "Permission denied: capability 'system.command' is required for !command";
        fprintf(stderr, "%s\n", msg);
        rt_list_append(list, rt_int(-1));
        rt_list_append(list, rt_string(""));
        rt_list_append(list, rt_string(msg));
        rt_list_append(list, rt_bool(0));
        return list;
    }

    const char *s = cmd && cmd->type == RT_STRING ? cmd->s : "";
    int ms = timeout && timeout->type == RT_INT ? (int)timeout->i : CMLTN_COMMAND_DEFAULT_TIMEOUT_MS;
    if (ms <= 0) ms = CMLTN_COMMAND_DEFAULT_TIMEOUT_MS;

    CmdResult r;
    cmd_result_init(&r);
    cmd_run_shell(s, ms, &r);

    rt_list_append(list, rt_int(r.exit_status));
    rt_list_append(list, rt_string(r.out ? r.out : ""));
    rt_list_append(list, rt_string(r.err ? r.err : ""));
    rt_list_append(list, rt_bool(r.timed_out != 0));
    cmd_result_free(&r);
    return list;
}

RtValue *rt_env_get(RtValue *name) {
    if (!name || name->type != RT_STRING) return rt_string("");
    const char *v = getenv(name->s);
    return rt_string(v ? v : "");
}

RtValue *rt_fs_read(RtValue *path) {
    if (!path || path->type != RT_STRING) return rt_null();
    FILE *f = fopen(path->s, "rb");
    if (!f) return rt_null();
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len < 0) { fclose(f); return rt_null(); }
    char *buf = malloc((size_t)len + 1);
    if (!buf) { fclose(f); return rt_null(); }
    size_t got = fread(buf, 1, (size_t)len, f);
    buf[got] = '\0';
    fclose(f);
    RtValue *v = rt_string(buf);
    free(buf);
    return v;
}

static RtValue *rt_fs_write_mode(RtValue *path, RtValue *content, const char *mode) {
    if (!path || path->type != RT_STRING) return rt_bool(0);
    char *data = rt_stringify(content);
    FILE *f = fopen(path->s, mode);
    if (!f) { free(data); return rt_bool(0); }
    size_t len = strlen(data);
    size_t wrote = fwrite(data, 1, len, f);
    fclose(f);
    free(data);
    return rt_bool(wrote == len);
}

RtValue *rt_fs_write(RtValue *path, RtValue *content) {
    return rt_fs_write_mode(path, content, "wb");
}

RtValue *rt_fs_append(RtValue *path, RtValue *content) {
    return rt_fs_write_mode(path, content, "ab");
}

RtValue *rt_fs_exists(RtValue *path) {
    if (!path || path->type != RT_STRING) return rt_bool(0);
    return rt_bool(access(path->s, F_OK) == 0);
}

// ---------------------------------------------------------------------------
// Networking + JSON natives for the native backend (mapped by the codegen).
// The socket/URL/HTTP and JSON implementations are shared with the interpreter
// via bootstrap/runtime/net_core.c and json_core.c.
// ---------------------------------------------------------------------------


static const char *rt_cstr(RtValue *v) {
    return (v && v->type == RT_STRING) ? v->s : "";
}

static long long rt_int_arg(RtValue *v, long long dflt) {
    return (v && v->type == RT_INT) ? v->i : dflt;
}

static char *rt_headers_from_list(RtValue *v) {
    if (!v || v->type != RT_LIST) return strdup("");
    size_t total = 1;
    for (long i = 0; i < v->list.count; i++) {
        if (v->list.items[i] && v->list.items[i]->type == RT_STRING)
            total += strlen(v->list.items[i]->s) + 2;
    }
    char *buf = malloc(total);
    if (!buf) return strdup("");
    buf[0] = '\0';
    for (long i = 0; i < v->list.count; i++) {
        if (v->list.items[i] && v->list.items[i]->type == RT_STRING) {
            strcat(buf, v->list.items[i]->s);
            strcat(buf, "\r\n");
        }
    }
    return buf;
}

RtValue *rt_tcp_connect(RtValue *host, RtValue *port) {
    char err[512] = "";
    int fd = nc_tcp_connect(rt_cstr(host), (int)rt_int_arg(port, 0),
                            NC_DEFAULT_CONNECT_TIMEOUT_MS, err, sizeof(err));
    if (fd < 0) {
        fprintf(stderr, "Runtime Error: %s\n", err);
        return rt_int(-1);
    }
    return rt_int(fd);
}

RtValue *rt_tcp_connect_timeout(RtValue *host, RtValue *port, RtValue *ms) {
    char err[512] = "";
    int fd = nc_tcp_connect(rt_cstr(host), (int)rt_int_arg(port, 0),
                            (int)rt_int_arg(ms, NC_DEFAULT_CONNECT_TIMEOUT_MS),
                            err, sizeof(err));
    if (fd < 0) {
        fprintf(stderr, "Runtime Error: %s\n", err);
        return rt_int(-1);
    }
    return rt_int(fd);
}

RtValue *rt_tcp_send(RtValue *fd, RtValue *data) {
    return rt_int(nc_tcp_send((int)rt_int_arg(fd, -1), rt_cstr(data), strlen(rt_cstr(data))));
}

RtValue *rt_tcp_recv(RtValue *fd, RtValue *max_bytes) {
    long long maxb = rt_int_arg(max_bytes, 65536);
    if (maxb <= 0 || maxb > 16 * 1024 * 1024) maxb = 65536;
    char *buf = malloc((size_t)maxb + 1);
    if (!buf) return rt_string("");
    long n = nc_tcp_recv((int)rt_int_arg(fd, -1), buf, (size_t)maxb);
    if (n < 0) n = 0;
    buf[n] = '\0';
    RtValue *v = rt_string(buf);
    free(buf);
    return v;
}

RtValue *rt_tcp_close(RtValue *fd) {
    nc_tcp_close((int)rt_int_arg(fd, -1));
    return rt_null();
}

RtValue *rt_dns_lookup(RtValue *host) {
    char out[128];
    if (nc_dns_lookup(rt_cstr(host), out, sizeof(out)) != 0) return rt_string("");
    return rt_string(out);
}

RtValue *rt_url_encode(RtValue *s) {
    const char *in = rt_cstr(s);
    size_t cap = strlen(in) * 3 + 1;
    char *out = malloc(cap);
    if (!out) return rt_string("");
    nc_url_encode(in, out, cap);
    RtValue *v = rt_string(out);
    free(out);
    return v;
}

static RtValue *rt_response_to_value(const NcHttpResponse *resp) {
    RtValue **items = malloc(sizeof(RtValue *) * 3);
    if (!items) return rt_null();
    items[0] = rt_int(resp->status);
    items[1] = rt_string(resp->headers ? resp->headers : "");
    items[2] = rt_string(resp->body ? resp->body : "");
    RtValue *v = rt_list_from(items, 3);
    free(items);
    return v;
}

static RtValue *rt_http_request_impl(RtValue *method, RtValue *url, RtValue *headers,
                                    RtValue *body, int cms, int rms) {
    char *hdr = rt_headers_from_list(headers);
    char *b = rt_stringify(body);
    NcHttpResponse resp;
    memset(&resp, 0, sizeof(resp));
    char err[512] = "";
    int rc = nc_http_request(rt_cstr(method), rt_cstr(url), hdr, b, cms, rms,
                             &resp, err, sizeof(err));
    free(hdr);
    free(b);
    if (rc != 0) {
        fprintf(stderr, "Runtime Error: %s\n", err);
        return rt_null();
    }
    RtValue *v = rt_response_to_value(&resp);
    nc_http_response_free(&resp);
    return v;
}

RtValue *rt_http_request(RtValue *method, RtValue *url, RtValue *headers, RtValue *body) {
    return rt_http_request_impl(method, url, headers, body,
                                NC_DEFAULT_CONNECT_TIMEOUT_MS,
                                NC_DEFAULT_READ_TIMEOUT_MS);
}

RtValue *rt_http_request_timeout(RtValue *method, RtValue *url, RtValue *headers,
                                RtValue *body, RtValue *cms, RtValue *rms) {
    return rt_http_request_impl(method, url, headers, body,
                                (int)rt_int_arg(cms, NC_DEFAULT_CONNECT_TIMEOUT_MS),
                                (int)rt_int_arg(rms, NC_DEFAULT_READ_TIMEOUT_MS));
}

static RtValue *rt_http_get_impl(RtValue *url, int cms, int rms) {
    NcHttpResponse resp;
    memset(&resp, 0, sizeof(resp));
    char err[512] = "";
    if (nc_http_request("GET", rt_cstr(url), "", "", cms, rms,
                        &resp, err, sizeof(err)) != 0) {
        fprintf(stderr, "Runtime Error: %s\n", err);
        return rt_string("");
    }
    RtValue *v = rt_string(resp.body ? resp.body : "");
    nc_http_response_free(&resp);
    return v;
}

RtValue *rt_http_get(RtValue *url) {
    return rt_http_get_impl(url, NC_DEFAULT_CONNECT_TIMEOUT_MS, NC_DEFAULT_READ_TIMEOUT_MS);
}

RtValue *rt_http_get_timeout(RtValue *url, RtValue *cms, RtValue *rms) {
    return rt_http_get_impl(url, (int)rt_int_arg(cms, NC_DEFAULT_CONNECT_TIMEOUT_MS),
                            (int)rt_int_arg(rms, NC_DEFAULT_READ_TIMEOUT_MS));
}

RtValue *rt_http_open(RtValue *method, RtValue *url, RtValue *headers, RtValue *body,
                      RtValue *cms, RtValue *rms) {
    char *hdr = rt_headers_from_list(headers);
    char *b = rt_stringify(body);
    char err[512] = "";
    int handle = nc_http_open(rt_cstr(method), rt_cstr(url), hdr, b,
                              (int)rt_int_arg(cms, NC_DEFAULT_CONNECT_TIMEOUT_MS),
                              (int)rt_int_arg(rms, NC_DEFAULT_READ_TIMEOUT_MS),
                              err, sizeof(err));
    free(hdr);
    free(b);
    if (handle < 0) {
        fprintf(stderr, "Runtime Error: %s\n", err);
        return rt_int(-1);
    }
    return rt_int(handle);
}

RtValue *rt_http_status(RtValue *handle) {
    return rt_int(nc_http_status((int)rt_int_arg(handle, -1)));
}

RtValue *rt_http_headers(RtValue *handle) {
    return rt_string(nc_http_headers((int)rt_int_arg(handle, -1)));
}

RtValue *rt_http_read(RtValue *handle, RtValue *max_bytes) {
    long long maxb = rt_int_arg(max_bytes, 65536);
    if (maxb <= 0 || maxb > 16 * 1024 * 1024) maxb = 65536;
    char *buf = malloc((size_t)maxb + 1);
    if (!buf) return rt_string("");
    long n = nc_http_read((int)rt_int_arg(handle, -1), buf, (size_t)maxb);
    if (n < 0) {
        free(buf);
        fprintf(stderr, "Runtime Error: http_read failed or timed out\n");
        return rt_string("");
    }
    buf[n] = '\0';
    RtValue *v = rt_string(buf);
    free(buf);
    return v;
}

RtValue *rt_http_close(RtValue *handle) {
    nc_http_close((int)rt_int_arg(handle, -1));
    return rt_null();
}

// JSON ---------------------------------------------------------------------
static RtValue *rt_jv_to_value(const JValue *v) {
    if (!v) return rt_null();
    switch (v->kind) {
        case JV_NULL: return rt_null();
        case JV_BOOL: return rt_bool(v->as.boolean);
        case JV_INT: return rt_int(v->as.integer);
        case JV_DOUBLE: return rt_float(v->as.number);
        case JV_STRING: return rt_string(v->as.string ? v->as.string : "");
        case JV_ARRAY: {
            RtValue *lst = rt_list_new();
            for (size_t i = 0; i < v->as.array.count; i++)
                rt_list_append(lst, rt_jv_to_value(v->as.array.items[i]));
            return lst;
        }
        case JV_OBJECT: {
            RtValue *lst = rt_list_new();
            for (size_t i = 0; i < v->as.object.count; i++) {
                RtValue *pair = rt_list_new();
                rt_list_append(pair, rt_string(v->as.object.keys[i]));
                rt_list_append(pair, rt_jv_to_value(v->as.object.values[i]));
                rt_list_append(lst, pair);
            }
            return lst;
        }
    }
    return rt_null();
}

static int rt_value_looks_like_object(RtValue *v) {
    if (!v || v->type != RT_LIST || v->list.count == 0) return 0;
    for (long i = 0; i < v->list.count; i++) {
        RtValue *item = v->list.items[i];
        if (!item || item->type != RT_LIST || item->list.count != 2) return 0;
        if (!item->list.items[0] || item->list.items[0]->type != RT_STRING) return 0;
    }
    return 1;
}

static JValue *rt_value_to_jv(RtValue *v) {
    if (!v) return jv_new_null();
    switch (v->type) {
        case RT_NULL: return jv_new_null();
        case RT_BOOL: return jv_new_bool(v->b);
        case RT_INT: return jv_new_int(v->i);
        case RT_FLOAT: return jv_new_double(v->f);
        case RT_STRING: return jv_new_string(v->s ? v->s : "");
        case RT_LIST:
            if (rt_value_looks_like_object(v)) {
                JValue *obj = jv_new_object();
                for (long i = 0; i < v->list.count; i++) {
                    RtValue *pair = v->list.items[i];
                    jv_object_set(obj, pair->list.items[0]->s,
                                  rt_value_to_jv(pair->list.items[1]));
                }
                return obj;
            } else {
                JValue *arr = jv_new_array();
                for (long i = 0; i < v->list.count; i++)
                    jv_array_append(arr, rt_value_to_jv(v->list.items[i]));
                return arr;
            }
        default:
            return jv_new_null();
    }
}

RtValue *rt_json_parse(RtValue *text) {
    if (!text || text->type != RT_STRING) return rt_null();
    char err[256] = "";
    JValue *v = jv_parse(text->s, err, sizeof(err));
    if (!v) {
        fprintf(stderr, "Runtime Error: %s\n", err[0] ? err : "json_parse failed");
        return rt_null();
    }
    RtValue *out = rt_jv_to_value(v);
    jv_free(v);
    return out;
}

RtValue *rt_json_encode(RtValue *value) {
    JValue *v = rt_value_to_jv(value);
    char *text = jv_encode(v);
    jv_free(v);
    if (!text) return rt_string("");
    RtValue *out = rt_string(text);
    free(text);
    return out;
}

RtValue *rt_json_get(RtValue *obj, RtValue *key) {
    if (!obj || obj->type != RT_LIST || !key || key->type != RT_STRING) return rt_null();
    for (long i = 0; i < obj->list.count; i++) {
        RtValue *pair = obj->list.items[i];
        if (!pair || pair->type != RT_LIST || pair->list.count != 2) continue;
        if (pair->list.items[0] && pair->list.items[0]->type == RT_STRING &&
            strcmp(pair->list.items[0]->s, key->s) == 0) {
            return pair->list.items[1];
        }
    }
    return rt_null();
}



// ==========================================================================
// Graphics natives for the native backend (mapped by the code generator).
// Implementation shared with the interpreter via graphics_core.c.
// ==========================================================================

static int gfx_rt_vec3(RtValue *args, size_t argc, size_t idx, float out[3]) {
    if (idx >= argc || args[idx].type != RT_LIST || args[idx].list.count < 3)
        return -1;
    out[0] = (float)rt_as_double(args[idx].list.items[0]);
    out[1] = (float)rt_as_double(args[idx].list.items[1]);
    out[2] = (float)rt_as_double(args[idx].list.items[2]);
    return 0;
}

static int gfx_rt_custom_mesh(RtValue *vpos, RtValue *vidx, int *out_handle) {
    if (!vpos || vpos->type != RT_LIST || !vidx || vidx->type != RT_LIST)
        return -1;
    size_t vc = vpos->list.count;
    float *pos = malloc(sizeof(float) * vc * 3);
    if (!pos) return -1;
    for (size_t i = 0; i < vc; i++) {
        RtValue *p = vpos->list.items[i];
        if (!p || p->type != RT_LIST || p->list.count < 3) { free(pos); return -1; }
        pos[i*3+0] = (float)rt_as_double(p->list.items[0]);
        pos[i*3+1] = (float)rt_as_double(p->list.items[1]);
        pos[i*3+2] = (float)rt_as_double(p->list.items[2]);
    }
    size_t tc = vidx->list.count;
    int *idx = malloc(sizeof(int) * tc * 3);
    if (!idx) { free(pos); return -1; }
    for (size_t i = 0; i < tc; i++) {
        RtValue *t = vidx->list.items[i];
        if (!t || t->type != RT_LIST || t->list.count < 3) { free(pos); free(idx); return -1; }
        idx[i*3+0] = (int)rt_as_double(t->list.items[0]);
        idx[i*3+1] = (int)rt_as_double(t->list.items[1]);
        idx[i*3+2] = (int)rt_as_double(t->list.items[2]);
    }
    int h = gfx_mesh_create_custom(pos, NULL, NULL, vc, idx, tc);
    free(pos); free(idx);
    *out_handle = h;
    return 0;
}

static RtValue *rt_list_int2(long a, long b) {
    RtValue *l = rt_list_new();
    rt_list_append(l, rt_int(a));
    rt_list_append(l, rt_int(b));
    return l;
}

static RtValue *rt_list_int3(long a, long b, long c) {
    RtValue *l = rt_list_new();
    rt_list_append(l, rt_int(a));
    rt_list_append(l, rt_int(b));
    rt_list_append(l, rt_int(c));
    return l;
}

static RtValue *rt_list_int4(long a, long b, long c, long d) {
    RtValue *l = rt_list_new();
    rt_list_append(l, rt_int(a));
    rt_list_append(l, rt_int(b));
    rt_list_append(l, rt_int(c));
    rt_list_append(l, rt_int(d));
    return l;
}

/* ---- core ---- */

RtValue *rt_gfx_version(void) {
    return rt_string("camelthon-graphics 0.1.0");
}

RtValue *rt_gfx_ffmpeg_available(void) {
    return rt_int(gfx_ffmpeg_available() ? 1 : 0);
}

/* ---- mesh ---- */

RtValue *rt_gfx_mesh_cube_create(RtValue *size) {
    return rt_int(gfx_mesh_create_cube((float)rt_as_double(size)));
}

RtValue *rt_gfx_mesh_plane_create(RtValue *size) {
    return rt_int(gfx_mesh_create_plane((float)rt_as_double(size)));
}

RtValue *rt_gfx_mesh_sphere_create(RtValue *radius, RtValue *segments) {
    return rt_int(gfx_mesh_create_sphere((float)rt_as_double(radius),
                                         (int)rt_int_arg(segments, 8)));
}

RtValue *rt_gfx_mesh_custom_create(RtValue *verts, RtValue *indices) {
    int h = -1;
    if (gfx_rt_custom_mesh(verts, indices, &h) != 0) h = -1;
    return rt_int(h);
}

RtValue *rt_gfx_mesh_load_obj(RtValue *path) {
    if (path->type != RT_STRING) return rt_int(-1);
    return rt_int(gfx_mesh_load_obj(path->s));
}

RtValue *rt_gfx_mesh_load_gltf(RtValue *path) {
    if (path->type != RT_STRING) return rt_int(-1);
    return rt_int(gfx_mesh_load_gltf(path->s));
}

RtValue *rt_gfx_mesh_set_position(RtValue *mesh, RtValue *x, RtValue *y, RtValue *z) {
    gfx_mesh_set_position((int)rt_int_arg(mesh, -1),
                          (float)rt_as_double(x), (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_mesh_set_rotation(RtValue *mesh, RtValue *x, RtValue *y, RtValue *z) {
    gfx_mesh_set_rotation((int)rt_int_arg(mesh, -1),
                          (float)rt_as_double(x), (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_mesh_set_scale(RtValue *mesh, RtValue *x, RtValue *y, RtValue *z) {
    gfx_mesh_set_scale((int)rt_int_arg(mesh, -1),
                       (float)rt_as_double(x), (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_mesh_set_material(RtValue *mesh, RtValue *material) {
    gfx_mesh_set_material((int)rt_int_arg(mesh, -1), (int)rt_int_arg(material, -1));
    return rt_null();
}

RtValue *rt_gfx_mesh_set_animation(RtValue *mesh, RtValue *animation) {
    gfx_mesh_set_animation((int)rt_int_arg(mesh, -1), (int)rt_int_arg(animation, -1));
    return rt_null();
}

RtValue *rt_gfx_mesh_set_culling(RtValue *mesh, RtValue *on) {
    gfx_mesh_set_culling((int)rt_int_arg(mesh, -1), rt_int_arg(on, 0) != 0);
    return rt_null();
}

RtValue *rt_gfx_mesh_set_lighting(RtValue *mesh, RtValue *on) {
    gfx_mesh_set_lighting((int)rt_int_arg(mesh, -1), rt_int_arg(on, 0) != 0);
    return rt_null();
}

RtValue *rt_gfx_mesh_destroy(RtValue *mesh) {
    gfx_free_handle((int)rt_int_arg(mesh, -1));
    return rt_null();
}

RtValue *rt_gfx_mesh_vertex_count(RtValue *mesh) {
    GfxMesh *m = gfx_get((int)rt_int_arg(mesh, -1), GFX_OBJ_MESH);
    return rt_int(m ? (long)m->vert_count : 0);
}

RtValue *rt_gfx_mesh_triangle_count(RtValue *mesh) {
    GfxMesh *m = gfx_get((int)rt_int_arg(mesh, -1), GFX_OBJ_MESH);
    return rt_int(m ? (long)m->tri_count : 0);
}

/* ---- camera ---- */

RtValue *rt_gfx_camera_perspective(RtValue *fov, RtValue *near, RtValue *far) {
    return rt_int(gfx_camera_create_perspective((float)rt_as_double(fov),
                                                (float)rt_as_double(near),
                                                (float)rt_as_double(far)));
}

RtValue *rt_gfx_camera_orthographic(RtValue *size, RtValue *near, RtValue *far) {
    return rt_int(gfx_camera_create_orthographic((float)rt_as_double(size),
                                                 (float)rt_as_double(near),
                                                 (float)rt_as_double(far)));
}

RtValue *rt_gfx_camera_set_position(RtValue *cam, RtValue *x, RtValue *y, RtValue *z) {
    gfx_camera_set_position((int)rt_int_arg(cam, -1),
                            (float)rt_as_double(x), (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_camera_set_rotation(RtValue *cam, RtValue *x, RtValue *y, RtValue *z) {
    gfx_camera_set_rotation((int)rt_int_arg(cam, -1),
                            (float)rt_as_double(x), (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_camera_look_at(RtValue *cam, RtValue *ex, RtValue *ey, RtValue *ez,
                               RtValue *tx, RtValue *ty, RtValue *tz) {
    gfx_camera_look_at((int)rt_int_arg(cam, -1),
                       (float)rt_as_double(ex), (float)rt_as_double(ey), (float)rt_as_double(ez),
                       (float)rt_as_double(tx), (float)rt_as_double(ty), (float)rt_as_double(tz));
    return rt_null();
}

RtValue *rt_gfx_camera_set_fov(RtValue *cam, RtValue *fov) {
    gfx_camera_set_fov((int)rt_int_arg(cam, -1), (float)rt_as_double(fov));
    return rt_null();
}

RtValue *rt_gfx_camera_set_clip(RtValue *cam, RtValue *near, RtValue *far) {
    gfx_camera_set_clip((int)rt_int_arg(cam, -1),
                        (float)rt_as_double(near), (float)rt_as_double(far));
    return rt_null();
}

RtValue *rt_gfx_camera_destroy(RtValue *cam) {
    gfx_free_handle((int)rt_int_arg(cam, -1));
    return rt_null();
}

/* ---- scene ---- */

RtValue *rt_gfx_scene_create(void) {
    return rt_int(gfx_scene_create());
}

RtValue *rt_gfx_scene_add_mesh(RtValue *scene, RtValue *mesh) {
    gfx_scene_add_mesh((int)rt_int_arg(scene, -1), (int)rt_int_arg(mesh, -1));
    return rt_null();
}

RtValue *rt_gfx_scene_add_camera(RtValue *scene, RtValue *camera) {
    gfx_scene_add_camera((int)rt_int_arg(scene, -1), (int)rt_int_arg(camera, -1));
    return rt_null();
}

RtValue *rt_gfx_scene_add_light(RtValue *scene, RtValue *light) {
    gfx_scene_add_light((int)rt_int_arg(scene, -1), (int)rt_int_arg(light, -1));
    return rt_null();
}

RtValue *rt_gfx_scene_destroy(RtValue *scene) {
    gfx_free_handle((int)rt_int_arg(scene, -1));
    return rt_null();
}

RtValue *rt_gfx_scene_set_ambient(RtValue *scene, RtValue *r, RtValue *g,
                                  RtValue *b, RtValue *intensity) {
    gfx_scene_set_ambient((int)rt_int_arg(scene, -1),
                          (float)rt_as_double(r), (float)rt_as_double(g),
                          (float)rt_as_double(b), (float)rt_as_double(intensity));
    return rt_null();
}

/* ---- material ---- */

RtValue *rt_gfx_material_create(RtValue *r, RtValue *g, RtValue *b,
                                RtValue *ambient, RtValue *diffuse,
                                RtValue *specular, RtValue *shininess) {
    return rt_int(gfx_material_create((float)rt_as_double(r), (float)rt_as_double(g),
                                      (float)rt_as_double(b), (float)rt_as_double(ambient),
                                      (float)rt_as_double(diffuse), (float)rt_as_double(specular),
                                      (float)rt_as_double(shininess)));
}

RtValue *rt_gfx_material_set_texture(RtValue *material, RtValue *texture) {
    gfx_material_set_texture((int)rt_int_arg(material, -1), (int)rt_int_arg(texture, -1));
    return rt_null();
}

RtValue *rt_gfx_material_set_uv_scale(RtValue *material, RtValue *scale) {
    gfx_material_set_uv_scale((int)rt_int_arg(material, -1), (float)rt_as_double(scale));
    return rt_null();
}

RtValue *rt_gfx_material_destroy(RtValue *material) {
    gfx_free_handle((int)rt_int_arg(material, -1));
    return rt_null();
}

/* ---- texture ---- */

RtValue *rt_gfx_texture_solid(RtValue *r, RtValue *g, RtValue *b) {
    return rt_int(gfx_texture_solid((float)rt_as_double(r), (float)rt_as_double(g),
                                    (float)rt_as_double(b)));
}

RtValue *rt_gfx_texture_checker(RtValue *r1, RtValue *g1, RtValue *b1,
                                RtValue *r2, RtValue *g2, RtValue *b2, RtValue *scale) {
    return rt_int(gfx_texture_checker((float)rt_as_double(r1), (float)rt_as_double(g1),
                                      (float)rt_as_double(b1), (float)rt_as_double(r2),
                                      (float)rt_as_double(g2), (float)rt_as_double(b2),
                                      (float)rt_as_double(scale)));
}

RtValue *rt_gfx_texture_destroy(RtValue *texture) {
    gfx_free_handle((int)rt_int_arg(texture, -1));
    return rt_null();
}

RtValue *rt_gfx_texture_load_png(RtValue *path) {
    if (path->type != RT_STRING) return rt_int(-1);
    return rt_int(gfx_texture_load_png(path->s));
}

RtValue *rt_gfx_texture_load_jpeg(RtValue *path) {
    if (path->type != RT_STRING) return rt_int(-1);
    return rt_int(gfx_texture_load_jpeg(path->s));
}

RtValue *rt_gfx_texture_set_filter(RtValue *texture, RtValue *filter) {
    gfx_texture_set_filter((int)rt_int_arg(texture, -1), rt_int_arg(filter, 0));
    return rt_null();
}

RtValue *rt_gfx_texture_set_wrap(RtValue *texture, RtValue *wrap_s, RtValue *wrap_t) {
    gfx_texture_set_wrap((int)rt_int_arg(texture, -1),
                         rt_int_arg(wrap_s, 0), rt_int_arg(wrap_t, 0));
    return rt_null();
}

/* ---- lighting ---- */

RtValue *rt_gfx_light_ambient(RtValue *r, RtValue *g, RtValue *b, RtValue *intensity) {
    return rt_int(gfx_light_ambient((float)rt_as_double(r), (float)rt_as_double(g),
                                    (float)rt_as_double(b), (float)rt_as_double(intensity)));
}

RtValue *rt_gfx_light_directional(RtValue *dx, RtValue *dy, RtValue *dz,
                                  RtValue *r, RtValue *g, RtValue *b, RtValue *intensity) {
    return rt_int(gfx_light_directional((float)rt_as_double(dx), (float)rt_as_double(dy),
                                        (float)rt_as_double(dz), (float)rt_as_double(r),
                                        (float)rt_as_double(g), (float)rt_as_double(b),
                                        (float)rt_as_double(intensity)));
}

RtValue *rt_gfx_light_point(RtValue *x, RtValue *y, RtValue *z,
                            RtValue *r, RtValue *g, RtValue *b, RtValue *intensity) {
    return rt_int(gfx_light_point((float)rt_as_double(x), (float)rt_as_double(y),
                                  (float)rt_as_double(z), (float)rt_as_double(r),
                                  (float)rt_as_double(g), (float)rt_as_double(b),
                                  (float)rt_as_double(intensity)));
}

RtValue *rt_gfx_light_spot(RtValue *x, RtValue *y, RtValue *z,
                           RtValue *dx, RtValue *dy, RtValue *dz,
                           RtValue *r, RtValue *g, RtValue *b, RtValue *intensity) {
    return rt_int(gfx_light_spot((float)rt_as_double(x), (float)rt_as_double(y),
                                 (float)rt_as_double(z), (float)rt_as_double(dx),
                                 (float)rt_as_double(dy), (float)rt_as_double(dz),
                                 (float)rt_as_double(r), (float)rt_as_double(g),
                                 (float)rt_as_double(b), (float)rt_as_double(intensity)));
}

RtValue *rt_gfx_light_destroy(RtValue *light) {
    gfx_free_handle((int)rt_int_arg(light, -1));
    return rt_null();
}

/* ---- framebuffer ---- */

RtValue *rt_gfx_fb_create(RtValue *w, RtValue *h) {
    return rt_int(gfx_fb_create((int)rt_int_arg(w, 0), (int)rt_int_arg(h, 0)));
}

RtValue *rt_gfx_fb_destroy(RtValue *fb) {
    gfx_free_handle((int)rt_int_arg(fb, -1));
    return rt_null();
}

RtValue *rt_gfx_fb_width(RtValue *fb) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    return rt_int(f ? (long)f->width : 0);
}

RtValue *rt_gfx_fb_height(RtValue *fb) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    return rt_int(f ? (long)f->height : 0);
}

RtValue *rt_gfx_fb_checksum(RtValue *fb) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    return rt_int(f ? (long)gfx_fb_checksum(f) : 0);
}

RtValue *rt_gfx_fb_non_background(RtValue *fb, RtValue *r, RtValue *g, RtValue *b) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    if (!f) return rt_int(0);
    return rt_int(gfx_fb_non_background(f, (unsigned char)rt_int_arg(r, 0),
                                        (unsigned char)rt_int_arg(g, 0),
                                        (unsigned char)rt_int_arg(b, 0)));
}

RtValue *rt_gfx_fb_get_pixel(RtValue *fb, RtValue *x, RtValue *y) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    unsigned char px[3] = {0,0,0};
    if (f) gfx_fb_get_pixel(f, (int)rt_int_arg(x, 0), (int)rt_int_arg(y, 0), px);
    return rt_int((long)((px[0] << 16) | (px[1] << 8) | px[2]));
}

/* ---- renderer ---- */

RtValue *rt_gfx_render(RtValue *scene, RtValue *camera, RtValue *fb) {
    GfxScene *s = gfx_get((int)rt_int_arg(scene, -1), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)rt_int_arg(camera, -1), GFX_OBJ_CAMERA);
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    if (!s || !c || !f) { return rt_list_int2(-1, -1); }
    int drawn = gfx_render(s, c, f, 0.0f);
    return rt_list_int2(drawn, 0);
}

RtValue *rt_gfx_render_at(RtValue *scene, RtValue *camera, RtValue *fb, RtValue *time) {
    GfxScene *s = gfx_get((int)rt_int_arg(scene, -1), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)rt_int_arg(camera, -1), GFX_OBJ_CAMERA);
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    if (!s || !c || !f) { return rt_list_int2(-1, -1); }
    int drawn = gfx_render(s, c, f, (float)rt_as_double(time));
    return rt_list_int2(drawn, 0);
}

RtValue *rt_gfx_render_ppm(RtValue *scene, RtValue *camera, RtValue *path,
                           RtValue *w, RtValue *h) {
    GfxScene *s = gfx_get((int)rt_int_arg(scene, -1), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)rt_int_arg(camera, -1), GFX_OBJ_CAMERA);
    if (!s || !c || path->type != RT_STRING) return rt_int(0);
    GfxFramebuffer fb;
    fb.width = (int)rt_int_arg(w, 320); fb.height = (int)rt_int_arg(h, 240);
    size_t npix = (size_t)fb.width * (size_t)fb.height;
    fb.rgb = malloc(npix * 3); fb.depth = malloc(sizeof(float) * npix);
    if (!fb.rgb || !fb.depth) { free(fb.rgb); free(fb.depth); return rt_int(0); }
    gfx_fb_clear(&fb, GFX_BG_R, GFX_BG_G, GFX_BG_B);
    int rc = gfx_render(s, c, &fb, 0.0f);
    int ok = (rc >= 0) ? gfx_image_write_ppm(&fb, path->s) : -1;
    free(fb.rgb); free(fb.depth);
    return rt_int(ok >= 0 ? 1 : 0);
}

RtValue *rt_gfx_render_png(RtValue *scene, RtValue *camera, RtValue *path,
                           RtValue *w, RtValue *h) {
    GfxScene *s = gfx_get((int)rt_int_arg(scene, -1), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)rt_int_arg(camera, -1), GFX_OBJ_CAMERA);
    if (!s || !c || path->type != RT_STRING) return rt_int(0);
    GfxFramebuffer fb;
    fb.width = (int)rt_int_arg(w, 320); fb.height = (int)rt_int_arg(h, 240);
    size_t npix = (size_t)fb.width * (size_t)fb.height;
    fb.rgb = malloc(npix * 3); fb.depth = malloc(sizeof(float) * npix);
    if (!fb.rgb || !fb.depth) { free(fb.rgb); free(fb.depth); return rt_int(0); }
    gfx_fb_clear(&fb, GFX_BG_R, GFX_BG_G, GFX_BG_B);
    int rc = gfx_render(s, c, &fb, 0.0f);
    int ok = (rc >= 0) ? gfx_image_write_png(&fb, path->s) : -1;
    free(fb.rgb); free(fb.depth);
    return rt_int(ok >= 0 ? 1 : 0);
}

/* ---- animation ---- */

RtValue *rt_gfx_animation_create(void) {
    return rt_int(gfx_animation_create());
}

RtValue *rt_gfx_animation_kf_position(RtValue *anim, RtValue *t,
                                      RtValue *x, RtValue *y, RtValue *z) {
    gfx_animation_kf_position((int)rt_int_arg(anim, -1),
                              (float)rt_as_double(t), (float)rt_as_double(x),
                              (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_animation_kf_rotation(RtValue *anim, RtValue *t,
                                      RtValue *x, RtValue *y, RtValue *z) {
    gfx_animation_kf_rotation((int)rt_int_arg(anim, -1),
                              (float)rt_as_double(t), (float)rt_as_double(x),
                              (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_animation_kf_scale(RtValue *anim, RtValue *t,
                                   RtValue *x, RtValue *y, RtValue *z) {
    gfx_animation_kf_scale((int)rt_int_arg(anim, -1),
                           (float)rt_as_double(t), (float)rt_as_double(x),
                           (float)rt_as_double(y), (float)rt_as_double(z));
    return rt_null();
}

RtValue *rt_gfx_animation_set_interpolation(RtValue *anim, RtValue *interp) {
    gfx_animation_set_interpolation((int)rt_int_arg(anim, -1),
                                    rt_int_arg(interp, 0) != 0);
    return rt_null();
}

RtValue *rt_gfx_animation_duration(RtValue *anim) {
    return rt_float(gfx_animation_duration((int)rt_int_arg(anim, -1)));
}

RtValue *rt_gfx_animation_destroy(RtValue *anim) {
    gfx_free_handle((int)rt_int_arg(anim, -1));
    return rt_null();
}

/* ---- image ---- */

RtValue *rt_gfx_image_write_ppm(RtValue *fb, RtValue *path) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    if (!f || path->type != RT_STRING) return rt_int(0);
    return rt_int(gfx_image_write_ppm(f, path->s) >= 0 ? 1 : 0);
}

RtValue *rt_gfx_image_write_png(RtValue *fb, RtValue *path) {
    GfxFramebuffer *f = gfx_get((int)rt_int_arg(fb, -1), GFX_OBJ_FRAMEBUFFER);
    if (!f || path->type != RT_STRING) return rt_int(0);
    return rt_int(gfx_image_write_png(f, path->s) >= 0 ? 1 : 0);
}

/* ---- video ---- */

RtValue *rt_gfx_video_export(RtValue *scene, RtValue *camera, RtValue *path,
                             RtValue *w, RtValue *h, RtValue *fps, RtValue *duration) {
    GfxScene *s = gfx_get((int)rt_int_arg(scene, -1), GFX_OBJ_SCENE);
    GfxCamera *c = gfx_get((int)rt_int_arg(camera, -1), GFX_OBJ_CAMERA);
    if (!s || !c || path->type != RT_STRING) {
        return rt_list_int4(0, 0, 0, 0);
    }
    int rc = gfx_video_export(s, c, path->s,
                              (int)rt_int_arg(w, 320), (int)rt_int_arg(h, 240),
                              (int)rt_int_arg(fps, 30),
                              (float)rt_as_double(duration));
    int frames = (int)((float)rt_as_double(duration) * (float)rt_int_arg(fps, 30) + 0.5f);
    if (frames < 1) frames = 1;
    RtValue *l = rt_list_new();
    rt_list_append(l, rt_int(rc >= 0 ? 1 : 0));
    rt_list_append(l, rt_int(frames));
    rt_list_append(l, rt_int(rc >= 0 ? (long)rc : 0));
    return l;
}

RtValue *rt_gfx_last_error(void) {
    return rt_string(gfx_last_error());
}

