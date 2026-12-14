#include "../include/native.h"
#include "../include/common.h"
#include "../runtime/net_core.h"

#include <arpa/inet.h>

// ---------------------------------------------------------------------------
// Camelthon networking natives (interpreter backend).
// Public API lives in std/net.cmltn; these are the __-prefixed primitives.
//
// The socket/URL/HTTP implementation is shared with the native runtime via
// bootstrap/runtime/net_core.c. Scope: plain TCP + DNS + HTTP/1.1 client.
// TLS/HTTPS is intentionally NOT implemented; requesting https:// returns a
// clear error.
// ---------------------------------------------------------------------------

static const char *need_string(Value *args, size_t argc, size_t i, int line, const char *what) {
    if (i >= argc || args[i].type != VAL_STRING) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s expects a string argument at position %zu", what, i + 1);
        runtime_error(line, msg);
        return "";
    }
    return args[i].string_val;
}

static long long need_int(Value *args, size_t argc, size_t i, int line, const char *what) {
    if (i >= argc || args[i].type != VAL_INT) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s expects an integer argument at position %zu", what, i + 1);
        runtime_error(line, msg);
        return 0;
    }
    return args[i].int_val;
}

static long long opt_int(Value *args, size_t argc, size_t i, long long dflt) {
    if (i >= argc || args[i].type != VAL_INT) return dflt;
    return args[i].int_val;
}

static Value tcp_connect_impl(const char *host, long long port, long long timeout, int line) {
    char err[512] = "";
    int fd = nc_tcp_connect(host, (int)port, (int)timeout, err, sizeof(err));
    if (fd < 0) {
        runtime_error(line, err);
        return value_create_int(-1);
    }
    return value_create_int(fd);
}

static Value n_tcp_connect(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *host = need_string(args, argc, 0, line, "tcp_connect");
    long long port = need_int(args, argc, 1, line, "tcp_connect");
    return tcp_connect_impl(host, port, NC_DEFAULT_CONNECT_TIMEOUT_MS, line);
}

static Value n_tcp_connect_timeout(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *host = need_string(args, argc, 0, line, "tcp_connect_timeout");
    long long port = need_int(args, argc, 1, line, "tcp_connect_timeout");
    long long timeout = need_int(args, argc, 2, line, "tcp_connect_timeout");
    return tcp_connect_impl(host, port, timeout, line);
}

static Value n_tcp_send(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long fd = need_int(args, argc, 0, line, "tcp_send");
    const char *data = need_string(args, argc, 1, line, "tcp_send");
    int n = nc_tcp_send((int)fd, data, strlen(data));
    return value_create_int(n);
}

static Value n_tcp_recv(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long fd = need_int(args, argc, 0, line, "tcp_recv");
    long long maxb = need_int(args, argc, 1, line, "tcp_recv");
    if (maxb <= 0 || maxb > 16 * 1024 * 1024) maxb = 65536;
    char *buf = malloc((size_t)maxb + 1);
    if (!buf) {
        runtime_error(line, "tcp_recv: out of memory");
        return value_create_string("");
    }
    long n = nc_tcp_recv((int)fd, buf, (size_t)maxb);
    if (n < 0) n = 0;
    buf[n] = '\0';
    Value v = value_create_string(buf);
    free(buf);
    return v;
}

static Value n_tcp_close(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long fd = need_int(args, argc, 0, line, "tcp_close");
    nc_tcp_close((int)fd);
    return value_create_null();
}

static Value n_dns_lookup(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *host = need_string(args, argc, 0, line, "dns_lookup");
    char out[INET6_ADDRSTRLEN];
    if (nc_dns_lookup(host, out, sizeof(out)) != 0) {
        return value_create_string("");
    }
    return value_create_string(out);
}

static Value n_url_encode(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *s = need_string(args, argc, 0, line, "url_encode");
    size_t cap = strlen(s) * 3 + 1;
    char *out = malloc(cap);
    if (!out) {
        runtime_error(line, "url_encode: out of memory");
        return value_create_string("");
    }
    nc_url_encode(s, out, cap);
    Value v = value_create_string(out);
    free(out);
    return v;
}

static Value response_to_value(const NcHttpResponse *resp) {
    ValueList list;
    list.count = 3;
    list.capacity = 3;
    list.items = malloc(sizeof(Value) * 3);
    if (!list.items) {
        return value_create_null();
    }
    list.items[0] = value_create_int(resp->status);
    list.items[1] = value_create_string(resp->headers ? resp->headers : "");
    list.items[2] = value_create_string(resp->body ? resp->body : "");
    return value_create_list(list);
}

static char *build_headers_from_list(Value *args, size_t argc, size_t idx) {
    if (idx >= argc || args[idx].type != VAL_LIST) return strdup_safe("");
    Value *list = &args[idx];
    size_t total = 1;
    for (size_t i = 0; i < list->list_val.count; i++) {
        if (list->list_val.items[i].type == VAL_STRING)
            total += strlen(list->list_val.items[i].string_val) + 2;
    }
    char *buf = malloc(total);
    if (!buf) return strdup_safe("");
    buf[0] = '\0';
    for (size_t i = 0; i < list->list_val.count; i++) {
        if (list->list_val.items[i].type == VAL_STRING) {
            strcat(buf, list->list_val.items[i].string_val);
            strcat(buf, "\r\n");
        }
    }
    return buf;
}

static Value http_request_impl(const char *method, const char *url, const char *headers,
                               const char *body, int connect_ms, int read_ms, int line) {
    NcHttpResponse resp;
    memset(&resp, 0, sizeof(resp));
    char err[512] = "";
    if (nc_http_request(method, url, headers, body, connect_ms, read_ms,
                        &resp, err, sizeof(err)) != 0) {
        runtime_error(line, err);
        return value_create_null();
    }
    Value v = response_to_value(&resp);
    nc_http_response_free(&resp);
    return v;
}

static Value n_http_request(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *method = need_string(args, argc, 0, line, "http_request");
    const char *url = need_string(args, argc, 1, line, "http_request");
    char *headers = build_headers_from_list(args, argc, 2);
    char *body = NULL;
    if (argc >= 4) body = value_to_string(args[3]);
    Value result = http_request_impl(method, url, headers, body ? body : "", 
                                     NC_DEFAULT_CONNECT_TIMEOUT_MS,
                                     NC_DEFAULT_READ_TIMEOUT_MS, line);
    free(headers);
    free(body);
    return result;
}

static Value n_http_request_timeout(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *method = need_string(args, argc, 0, line, "http_request_timeout");
    const char *url = need_string(args, argc, 1, line, "http_request_timeout");
    char *headers = build_headers_from_list(args, argc, 2);
    char *body = NULL;
    if (argc >= 4) body = value_to_string(args[3]);
    long long cms = opt_int(args, argc, 4, NC_DEFAULT_CONNECT_TIMEOUT_MS);
    long long rms = opt_int(args, argc, 5, NC_DEFAULT_READ_TIMEOUT_MS);
    Value result = http_request_impl(method, url, headers, body ? body : "",
                                     (int)cms, (int)rms, line);
    free(headers);
    free(body);
    return result;
}

static Value http_get_impl(const char *url, int cms, int rms, int line) {
    Value result = http_request_impl("GET", url, "", "", cms, rms, line);
    if (result.type != VAL_LIST || result.list_val.count < 3) {
        return value_create_string("");
    }
    Value body = value_dup(result.list_val.items[2]);
    value_free(result);
    return body;
}

static Value n_http_get(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *url = need_string(args, argc, 0, line, "http_get");
    return http_get_impl(url, NC_DEFAULT_CONNECT_TIMEOUT_MS, NC_DEFAULT_READ_TIMEOUT_MS, line);
}

static Value n_http_get_timeout(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *url = need_string(args, argc, 0, line, "http_get_timeout");
    long long cms = need_int(args, argc, 1, line, "http_get_timeout");
    long long rms = need_int(args, argc, 2, line, "http_get_timeout");
    return http_get_impl(url, (int)cms, (int)rms, line);
}

// Streaming handles -------------------------------------------------------
static Value n_http_open(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *method = need_string(args, argc, 0, line, "http_open");
    const char *url = need_string(args, argc, 1, line, "http_open");
    char *headers = build_headers_from_list(args, argc, 2);
    char *body = NULL;
    if (argc >= 4) body = value_to_string(args[3]);
    long long cms = need_int(args, argc, 4, line, "http_open");
    long long rms = need_int(args, argc, 5, line, "http_open");
    char err[512] = "";
    int handle = nc_http_open(method, url, headers, body ? body : "",
                              (int)cms, (int)rms, err, sizeof(err));
    free(headers);
    free(body);
    if (handle < 0) {
        runtime_error(line, err);
        return value_create_int(-1);
    }
    return value_create_int(handle);
}

static Value n_http_status(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long handle = need_int(args, argc, 0, line, "http_status");
    return value_create_int(nc_http_status((int)handle));
}

static Value n_http_headers(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long handle = need_int(args, argc, 0, line, "http_headers");
    return value_create_string(nc_http_headers((int)handle));
}

static Value n_http_read(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long handle = need_int(args, argc, 0, line, "http_read");
    long long maxb = need_int(args, argc, 1, line, "http_read");
    if (maxb <= 0 || maxb > 16 * 1024 * 1024) maxb = 65536;
    char *buf = malloc((size_t)maxb + 1);
    if (!buf) {
        runtime_error(line, "http_read: out of memory");
        return value_create_string("");
    }
    long n = nc_http_read((int)handle, buf, (size_t)maxb);
    if (n < 0) {
        free(buf);
        runtime_error(line, "http_read: read failed or timed out");
        return value_create_string("");
    }
    buf[n] = '\0';
    Value v = value_create_string(buf);
    free(buf);
    return v;
}

static Value n_http_close(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    long long handle = need_int(args, argc, 0, line, "http_close");
    nc_http_close((int)handle);
    return value_create_null();
}

void net_register_natives(Environment *env) {
    env_define_native(env, "__tcp_connect", n_tcp_connect);
    env_define_native(env, "__tcp_connect_timeout", n_tcp_connect_timeout);
    env_define_native(env, "__tcp_send", n_tcp_send);
    env_define_native(env, "__tcp_recv", n_tcp_recv);
    env_define_native(env, "__tcp_close", n_tcp_close);
    env_define_native(env, "__dns_lookup", n_dns_lookup);
    env_define_native(env, "__url_encode", n_url_encode);
    env_define_native(env, "__http_get", n_http_get);
    env_define_native(env, "__http_get_timeout", n_http_get_timeout);
    env_define_native(env, "__http_request", n_http_request);
    env_define_native(env, "__http_request_timeout", n_http_request_timeout);
    env_define_native(env, "__http_open", n_http_open);
    env_define_native(env, "__http_status", n_http_status);
    env_define_native(env, "__http_headers", n_http_headers);
    env_define_native(env, "__http_read", n_http_read);
    env_define_native(env, "__http_close", n_http_close);
}
