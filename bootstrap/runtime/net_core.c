#define _GNU_SOURCE
#include "net_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <strings.h>

#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define NC_MAX_HANDLES 64

static void set_err(char *err, size_t errlen, const char *msg) {
    if (err && errlen) snprintf(err, errlen, "%s", msg);
}

static char *ci_strstr(const char *haystack, const char *needle) {
    if (!needle || !needle[0]) return (char *)haystack;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return (char *)p;
    }
    return NULL;
}

int nc_tcp_connect(const char *host, int port, int timeout_ms, char *err, size_t errlen) {
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    char portbuf[16];
    snprintf(portbuf, sizeof(portbuf), "%d", port);

    struct addrinfo *res = NULL;
    int gai = getaddrinfo(host, portbuf, &hints, &res);
    if (gai != 0) {
        char msg[512];
        snprintf(msg, sizeof(msg), "DNS resolution failed for '%s': %s", host, gai_strerror(gai));
        set_err(err, errlen, msg);
        return -1;
    }

    int fd = -1;
    for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;

        int flags = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
        int rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
        if (rc < 0 && errno == EINPROGRESS) {
            struct pollfd pfd;
            pfd.fd = fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            int pr = poll(&pfd, 1, timeout_ms);
            if (pr > 0) {
                int soerr = 0;
                socklen_t slen = sizeof(soerr);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &slen);
                if (soerr == 0) rc = 0;
            } else if (pr == 0) {
                set_err(err, errlen, "Connection timed out");
            }
        }
        if (rc == 0) {
            fcntl(fd, F_SETFL, flags); // restore blocking
            break;
        }
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0 && err && errlen && err[0] == '\0') {
        char msg[512];
        snprintf(msg, sizeof(msg), "Connection to %s:%d failed", host, port);
        set_err(err, errlen, msg);
    }
    return fd;
}

int nc_tcp_send(int fd, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, data + sent, len - sent, MSG_NOSIGNAL);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return (int)sent;
}

long nc_tcp_recv(int fd, char *buf, size_t max) {
    ssize_t n = recv(fd, buf, max, 0);
    return (long)n;
}

void nc_tcp_close(int fd) {
    if (fd >= 0) close(fd);
}

int nc_dns_lookup(const char *host, char *out, size_t outlen) {
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *res = NULL;
    if (getaddrinfo(host, NULL, &hints, &res) != 0) {
        if (outlen) out[0] = '\0';
        return -1;
    }
    out[0] = '\0';
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        if (ai->ai_family == AF_INET) {
            struct sockaddr_in *s = (struct sockaddr_in *)ai->ai_addr;
            inet_ntop(AF_INET, &s->sin_addr, out, (socklen_t)outlen);
            break;
        }
    }
    if (out[0] == '\0') {
        for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
            if (ai->ai_family == AF_INET6) {
                struct sockaddr_in6 *s = (struct sockaddr_in6 *)ai->ai_addr;
                inet_ntop(AF_INET6, &s->sin6_addr, out, (socklen_t)outlen);
                break;
            }
        }
    }
    freeaddrinfo(res);
    return out[0] ? 0 : -1;
}

int nc_url_encode(const char *in, char *out, size_t outlen) {
    static const char hex[] = "0123456789ABCDEF";
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p; p++) {
        unsigned char c = *p;
        int safe = isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~';
        size_t need = safe ? 1 : 3;
        if (o + need + 1 > outlen) return -1;
        if (safe) {
            out[o++] = (char)c;
        } else {
            out[o++] = '%';
            out[o++] = hex[c >> 4];
            out[o++] = hex[c & 0xF];
        }
    }
    out[o] = '\0';
    return (int)o;
}

// Parse "http://host[:port]/path[?query]". HTTPS is rejected explicitly.
static int parse_http_url(const char *url, char *host, size_t hostlen,
                          int *port, char *path, size_t pathlen,
                          char *err, size_t errlen) {
    if (strncasecmp(url, "https://", 8) == 0) {
        set_err(err, errlen, "HTTPS/TLS is not implemented yet (use http://)");
        return -1;
    }
    if (strncasecmp(url, "http://", 7) != 0) {
        set_err(err, errlen, "Unsupported URL scheme (only http:// is supported)");
        return -1;
    }
    const char *p = url + 7;
    if (*p == '\0') {
        set_err(err, errlen, "Invalid URL: missing host");
        return -1;
    }
    const char *host_start = p;
    const char *host_end;
    const char *after;
    if (*p == '[') {
        // Bracketed IPv6 literal.
        const char *close = strchr(p, ']');
        if (!close) {
            set_err(err, errlen, "Invalid URL: unterminated IPv6 address");
            return -1;
        }
        host_start = p + 1;
        host_end = close;
        after = close + 1;
    } else {
        const char *slash = strchr(p, '/');
        host_end = slash ? slash : p + strlen(p);
        // A ':' before the path denotes a port.
        const char *colon = NULL;
        for (const char *q = p; q < host_end; q++) {
            if (*q == ':') { colon = q; break; }
        }
        if (colon) host_end = colon;
        after = colon ? colon : (slash ? slash : p + strlen(p));
    }
    size_t hlen = (size_t)(host_end - host_start);
    if (hlen == 0 || hlen >= hostlen) {
        set_err(err, errlen, "Invalid URL: missing host");
        return -1;
    }
    memcpy(host, host_start, hlen);
    host[hlen] = '\0';

    *port = 80;
    if (*after == ':') {
        *port = atoi(after + 1);
        if (*port <= 0 || *port > 65535) {
            set_err(err, errlen, "Invalid URL: bad port");
            return -1;
        }
    }

    const char *path_start = after;
    if (*path_start == ':') {
        // skip the port digits
        while (*path_start && *path_start != '/') path_start++;
    }
    if (*path_start != '/') path_start = "/";
    if (strlen(path_start) >= pathlen) {
        set_err(err, errlen, "Invalid URL: path too long");
        return -1;
    }
    strcpy(path, path_start);
    return 0;
}

// Poll for readability. Returns 1 ready, 0 timeout, -1 error.
static int wait_readable(int fd, int timeout_ms) {
    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    int pr = poll(&pfd, 1, timeout_ms);
    if (pr < 0) return -1;
    return pr > 0 ? 1 : 0;
}

static char *decode_chunked(const char *body, size_t len, size_t *out_len) {
    size_t cap = len + 1, pos = 0;
    char *out = malloc(cap);
    if (!out) return NULL;
    size_t i = 0;
    while (i < len) {
        long chunk = 0;
        int any = 0;
        while (i < len && isxdigit((unsigned char)body[i])) {
            char c = body[i++];
            int d = (c >= '0' && c <= '9') ? c - '0' :
                    (tolower((unsigned char)c) - 'a' + 10);
            chunk = chunk * 16 + d;
            any = 1;
        }
        if (!any) break;
        while (i < len && body[i] != '\n') i++;
        if (i < len) i++;
        if (chunk <= 0) break;
        if (i + (size_t)chunk > len) chunk = (long)(len - i);
        if (pos + (size_t)chunk + 1 > cap) {
            cap = (pos + (size_t)chunk + 1) * 2;
            char *nb = realloc(out, cap);
            if (!nb) { free(out); return NULL; }
            out = nb;
        }
        memcpy(out + pos, body + i, (size_t)chunk);
        pos += (size_t)chunk;
        i += (size_t)chunk;
        while (i < len && (body[i] == '\r' || body[i] == '\n')) i++;
    }
    out[pos] = '\0';
    if (out_len) *out_len = pos;
    return out;
}

// Build the request bytes. Caller frees.
static char *build_request(const char *method, const char *path, const char *host,
                           int port, const char *extra_headers, const char *body,
                           size_t *out_len) {
    size_t body_len = body ? strlen(body) : 0;
    size_t cap = strlen(method) + strlen(path) + strlen(host) + 512 +
                 (extra_headers ? strlen(extra_headers) : 0) + body_len;
    char *req = malloc(cap);
    if (!req) return NULL;
    int off;
    if (port != 80) {
        off = snprintf(req, cap,
                       "%s %s HTTP/1.1\r\n"
                       "Host: %s:%d\r\n"
                       "User-Agent: Camelthon/0.1\r\n"
                       "Accept: */*\r\n"
                       "Connection: close\r\n",
                       method, path, host, port);
    } else {
        off = snprintf(req, cap,
                       "%s %s HTTP/1.1\r\n"
                       "Host: %s\r\n"
                       "User-Agent: Camelthon/0.1\r\n"
                       "Accept: */*\r\n"
                       "Connection: close\r\n",
                       method, path, host);
    }
    if (extra_headers && extra_headers[0]) {
        off += snprintf(req + off, cap - (size_t)off, "%s", extra_headers);
        if (off > 0 && (size_t)off < cap && req[off - 1] != '\n') {
            off += snprintf(req + off, cap - (size_t)off, "\r\n");
        }
    }
    if (body_len > 0) {
        off += snprintf(req + off, cap - (size_t)off, "Content-Length: %zu\r\n", body_len);
    }
    off += snprintf(req + off, cap - (size_t)off, "\r\n");
    if (body_len > 0 && (size_t)off + body_len < cap) {
        memcpy(req + off, body, body_len);
        off += (int)body_len;
    }
    *out_len = (size_t)off;
    return req;
}

// Parse the status line and locate headers/body. Returns status (>0) or -1.
// header_out receives the header block (excluding the status line), body points
// into resp and body_len is set.
static int parse_response_head(char *resp, size_t resp_len, char **header_out,
                               char **body_out, size_t *body_len,
                               int *is_chunked, long long *content_length) {
    char *line_end = strstr(resp, "\r\n");
    if (!line_end || strncmp(resp, "HTTP/", 5) != 0) return -1;
    int status = 0;
    char *sp = strchr(resp, ' ');
    if (sp) status = atoi(sp + 1);
    if (status <= 0) return -1;

    char *header_start = line_end + 2;
    char *sep = strstr(header_start, "\r\n\r\n");
    size_t hlen;
    if (sep) {
        hlen = (size_t)(sep - header_start);
        *body_out = sep + 4;
        *body_len = resp_len - (size_t)(*body_out - resp);
    } else {
        hlen = resp_len - (size_t)(header_start - resp);
        *body_out = resp + resp_len;
        *body_len = 0;
    }
    char *headers = malloc(hlen + 1);
    if (!headers) return -1;
    memcpy(headers, header_start, hlen);
    headers[hlen] = '\0';
    *header_out = headers;

    *is_chunked = (ci_strstr(headers, "transfer-encoding:") &&
                   ci_strstr(headers, "chunked")) ? 1 : 0;
    *content_length = -1;
    char *cl = ci_strstr(headers, "content-length:");
    if (cl) {
        cl += strlen("content-length:");
        while (*cl == ' ' || *cl == '\t') cl++;
        *content_length = atoll(cl);
    }
    return status;
}

// Streaming handle table ---------------------------------------------------
typedef struct {
    int used;
    int fd;
    int status;
    char *headers;
    int buffered;          // body fully buffered (chunked case)
    char *buf;
    size_t buf_len;
    size_t buf_pos;
    long long content_remaining; // -1 unknown
    int read_timeout_ms;
    int eof;
} NcHandle;

static NcHandle *g_handles[NC_MAX_HANDLES];

static NcHandle *get_handle(int h) {
    if (h < 0 || h >= NC_MAX_HANDLES) return NULL;
    return g_handles[h];
}

static int alloc_handle(NcHandle *handle) {
    for (int i = 0; i < NC_MAX_HANDLES; i++) {
        if (!g_handles[i]) { g_handles[i] = handle; return i; }
    }
    return -1;
}

int nc_http_open(const char *method, const char *url, const char *headers,
                 const char *body, int connect_timeout_ms, int read_timeout_ms,
                 char *err, size_t errlen) {
    char host[512], path[4096];
    int port = 80;
    if (parse_http_url(url, host, sizeof(host), &port, path, sizeof(path), err, errlen) != 0) {
        return -1;
    }
    if (connect_timeout_ms <= 0) connect_timeout_ms = NC_DEFAULT_CONNECT_TIMEOUT_MS;
    if (read_timeout_ms <= 0) read_timeout_ms = NC_DEFAULT_READ_TIMEOUT_MS;

    int fd = nc_tcp_connect(host, port, connect_timeout_ms, err, errlen);
    if (fd < 0) return -1;

    size_t req_len = 0;
    char *req = build_request(method, path, host, port, headers, body, &req_len);
    if (!req) {
        nc_tcp_close(fd);
        set_err(err, errlen, "Out of memory building HTTP request");
        return -1;
    }
    if (nc_tcp_send(fd, req, req_len) < 0) {
        free(req);
        nc_tcp_close(fd);
        set_err(err, errlen, "Failed to send HTTP request");
        return -1;
    }
    free(req);

    // Read until end of headers.
    size_t cap = 8192, len = 0;
    char *resp = malloc(cap);
    if (!resp) { nc_tcp_close(fd); set_err(err, errlen, "Out of memory"); return -1; }
    char *hdr_end = NULL;
    while (!hdr_end) {
        if (len + 4096 + 1 > cap) {
            cap *= 2;
            char *nb = realloc(resp, cap);
            if (!nb) { free(resp); nc_tcp_close(fd); set_err(err, errlen, "Out of memory"); return -1; }
            resp = nb;
        }
        int ready = wait_readable(fd, read_timeout_ms);
        if (ready == 0) {
            free(resp); nc_tcp_close(fd);
            set_err(err, errlen, "Timed out waiting for HTTP response");
            return -1;
        }
        if (ready < 0) {
            free(resp); nc_tcp_close(fd);
            set_err(err, errlen, "Socket error while reading HTTP response");
            return -1;
        }
        ssize_t n = recv(fd, resp + len, 4096, 0);
        if (n <= 0) break;
        len += (size_t)n;
        resp[len] = '\0';
        hdr_end = strstr(resp, "\r\n\r\n");
    }
    resp[len] = '\0';
    if (!hdr_end) {
        free(resp); nc_tcp_close(fd);
        set_err(err, errlen, "Malformed or truncated HTTP response");
        return -1;
    }

    char *header_block = NULL, *body_ptr = NULL;
    size_t body_len = 0;
    int chunked = 0;
    long long content_length = -1;
    int status = parse_response_head(resp, len, &header_block, &body_ptr, &body_len,
                                     &chunked, &content_length);
    if (status <= 0) {
        free(header_block); free(resp); nc_tcp_close(fd);
        set_err(err, errlen, "Malformed HTTP status line");
        return -1;
    }

    NcHandle *h = calloc(1, sizeof(NcHandle));
    if (!h) { free(header_block); free(resp); nc_tcp_close(fd); set_err(err, errlen, "Out of memory"); return -1; }
    h->fd = fd;
    h->status = status;
    h->headers = header_block;
    h->read_timeout_ms = read_timeout_ms;
    h->content_remaining = content_length;

    if (chunked) {
        // Buffer and decode the whole chunked body.
        size_t total = body_len;
        char *raw = malloc(total + 1);
        if (!raw) { free(resp); nc_tcp_close(fd); free(header_block); free(h); set_err(err, errlen, "Out of memory"); return -1; }
        memcpy(raw, body_ptr, body_len);
        raw[total] = '\0';
        for (;;) {
            char tmp[4096];
            int ready = wait_readable(fd, read_timeout_ms);
            if (ready <= 0) break;
            ssize_t n = recv(fd, tmp, sizeof(tmp), 0);
            if (n <= 0) break;
            char *grown = realloc(raw, total + (size_t)n + 1);
            if (!grown) break;
            raw = grown;
            memcpy(raw + total, tmp, (size_t)n);
            total += (size_t)n;
            raw[total] = '\0';
        }
        size_t decoded_len = 0;
        h->buf = decode_chunked(raw, total, &decoded_len);
        free(raw);
        if (!h->buf) h->buf = strdup("");
        h->buf_len = decoded_len;
        h->buffered = 1;
        h->eof = 1;
        nc_tcp_close(fd);
        h->fd = -1;
    } else {
        // Keep leftover bytes as the initial buffer; stream the rest from the socket.
        h->buf = malloc(body_len + 1);
        if (!h->buf) { free(resp); nc_tcp_close(fd); free(header_block); free(h); set_err(err, errlen, "Out of memory"); return -1; }
        memcpy(h->buf, body_ptr, body_len);
        h->buf[body_len] = '\0';
        h->buf_len = body_len;
        h->buffered = 0;
        if (h->content_remaining >= 0) {
            h->content_remaining -= (long long)body_len;
            if (h->content_remaining <= 0) h->eof = 1;
        }
    }
    free(resp);

    int handle = alloc_handle(h);
    if (handle < 0) {
        nc_tcp_close(h->fd);
        free(h->buf);
        free(h->headers);
        free(h);
        set_err(err, errlen, "Too many open HTTP handles");
        return -1;
    }
    return handle;
}

int nc_http_status(int handle) {
    NcHandle *h = get_handle(handle);
    return h ? h->status : 0;
}

const char *nc_http_headers(int handle) {
    NcHandle *h = get_handle(handle);
    return h && h->headers ? h->headers : "";
}

long nc_http_read(int handle, char *buf, size_t max) {
    NcHandle *h = get_handle(handle);
    if (!h || max == 0) return 0;

    if (h->buf_pos < h->buf_len) {
        size_t avail = h->buf_len - h->buf_pos;
        size_t n = avail < max ? avail : max;
        memcpy(buf, h->buf + h->buf_pos, n);
        h->buf_pos += n;
        return (long)n;
    }
    if (h->buffered || h->eof || h->fd < 0) return 0;

    if (h->content_remaining >= 0 && (size_t)h->content_remaining < max) {
        max = (size_t)h->content_remaining;
    }
    if (max == 0) { h->eof = 1; return 0; }

    int ready = wait_readable(h->fd, h->read_timeout_ms);
    if (ready == 0) return -1; // timeout
    if (ready < 0) return -1;
    ssize_t n = recv(h->fd, buf, max, 0);
    if (n < 0) return -1;
    if (n == 0) { h->eof = 1; return 0; }
    if (h->content_remaining >= 0) {
        h->content_remaining -= n;
        if (h->content_remaining <= 0) h->eof = 1;
    }
    return (long)n;
}

void nc_http_close(int handle) {
    NcHandle *h = get_handle(handle);
    if (!h) return;
    if (h->fd >= 0) nc_tcp_close(h->fd);
    free(h->buf);
    free(h->headers);
    free(h);
    g_handles[handle] = NULL;
}

int nc_http_request(const char *method, const char *url, const char *headers,
                    const char *body, int connect_timeout_ms, int read_timeout_ms,
                    NcHttpResponse *out, char *err, size_t errlen) {
    int handle = nc_http_open(method, url, headers, body, connect_timeout_ms,
                              read_timeout_ms, err, errlen);
    if (handle < 0) return -1;

    size_t cap = 8192, len = 0;
    char *buf = malloc(cap);
    if (!buf) {
        nc_http_close(handle);
        set_err(err, errlen, "Out of memory");
        return -1;
    }
    for (;;) {
        if (len + 4096 + 1 > cap) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) { free(buf); nc_http_close(handle); set_err(err, errlen, "Out of memory"); return -1; }
            buf = nb;
        }
        long n = nc_http_read(handle, buf + len, 4096);
        if (n < 0) {
            free(buf); nc_http_close(handle);
            set_err(err, errlen, "Read error or timeout while reading HTTP body");
            return -1;
        }
        if (n == 0) break;
        len += (size_t)n;
    }
    buf[len] = '\0';

    out->status = nc_http_status(handle);
    const char *hdrs = nc_http_headers(handle);
    out->headers = strdup(hdrs ? hdrs : "");
    out->body = buf;
    out->body_len = len;
    nc_http_close(handle);
    return 0;
}

void nc_http_response_free(NcHttpResponse *r) {
    if (!r) return;
    free(r->headers);
    free(r->body);
    r->headers = NULL;
    r->body = NULL;
    r->body_len = 0;
}
