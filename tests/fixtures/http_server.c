// Test fixture: a tiny local server used to exercise Camelthon networking in
// the automated test suite. This is a test helper only; it is not part of the
// Camelthon runtime or standard library.
//
// Usage: fixture_server <portfile> [http|echo]
//   http (default): serve HTTP/1.1 requests until killed.
//   echo:           echo bytes back until the client closes, accepting many
//                   sequential connections until killed.
//
// The server binds to 127.0.0.1:0 and writes the chosen port to <portfile>.
//
// HTTP endpoints:
//   /hello            -> 200 "hello-from-fixture"
//   /echo             -> 200, echoes the request body
//   /query            -> 200, returns the raw request target (path+query)
//   /echoheader       -> 200, returns the X-Test-Request request header value
//   /json             -> 200, a small JSON document
//   /chunked          -> 200, chunked transfer-encoding body
//   /big?bytes=N      -> 200, N 'x' bytes
//   /slow?ms=N        -> 200 "slow-done" after sleeping N milliseconds
//   /status/NNN       -> status NNN with body "status-NNN"
//   anything else     -> 404 "not-found"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

static int write_port_file(const char *path, int port) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "%d\n", port);
    fclose(f);
    return 0;
}

static void send_all_str(int fd, const char *s) {
    size_t len = strlen(s), sent = 0;
    while (sent < len) {
        ssize_t w = send(fd, s + sent, len - sent, 0);
        if (w <= 0) return;
        sent += (size_t)w;
    }
}

static void send_all_bytes(int fd, const char *s, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        ssize_t w = send(fd, s + sent, len - sent, 0);
        if (w <= 0) return;
        sent += (size_t)w;
    }
}

static const char *reason_for(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 204: return "No Content";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 500: return "Internal Server Error";
        default: return "OK";
    }
}

static void send_response(int fd, int status, const char *ctype,
                          const char *body, size_t body_len,
                          const char *extra_headers) {
    char head[512];
    int n = snprintf(head, sizeof(head),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "%s"
        "\r\n",
        status, reason_for(status), ctype, body_len,
        extra_headers ? extra_headers : "");
    send_all_bytes(fd, head, (size_t)n);
    if (body_len) send_all_bytes(fd, body, body_len);
}

static char *find_header_value(char *headers, const char *name);

// Read a full request: headers up to \r\n\r\n, then Content-Length body bytes.
static int read_request(int fd, char *req, size_t cap, size_t *out_len) {
    size_t len = 0;
    char *hdr_end = NULL;
    while (len < cap - 1) {
        ssize_t n = recv(fd, req + len, cap - 1 - len, 0);
        if (n <= 0) break;
        len += (size_t)n;
        req[len] = '\0';
        hdr_end = strstr(req, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end) return -1;
    size_t header_len = (size_t)(hdr_end - req) + 4;
    char *clv = find_header_value(req, "Content-Length");
    long content_length = clv ? atol(clv) : 0;
    free(clv);
    if (content_length < 0) content_length = 0;
    size_t have = len - header_len;
    while (have < (size_t)content_length && len < cap - 1) {
        ssize_t n = recv(fd, req + len, cap - 1 - len, 0);
        if (n <= 0) break;
        len += (size_t)n;
        have += (size_t)n;
        req[len] = '\0';
    }
    *out_len = len;
    return (int)header_len;
}

static char *find_header_value(char *headers, const char *name) {
    size_t nlen = strlen(name);
    char *p = headers;
    while (p && *p) {
        char *eol = strstr(p, "\r\n");
        if (!eol) break;
        if (strncasecmp(p, name, nlen) == 0 && p[nlen] == ':') {
            char *v = p + nlen + 1;
            while (*v == ' ' || *v == '\t') v++;
            size_t vlen = (size_t)(eol - v);
            char *out = malloc(vlen + 1);
            if (!out) return NULL;
            memcpy(out, v, vlen);
            out[vlen] = '\0';
            return out;
        }
        p = eol + 2;
    }
    return NULL;
}

static void handle_http(int fd) {
    char req[65536];
    size_t len = 0;
    int header_len = read_request(fd, req, sizeof(req), &len);
    if (header_len < 0) { close(fd); return; }
    char *body = req + header_len;
    size_t body_len = len - (size_t)header_len;

    char method[16] = "";
    char target[4096] = "";
    if (sscanf(req, "%15s %4095s", method, target) != 2) {
        send_response(fd, 400, "text/plain", "bad-request", 11, NULL);
        close(fd);
        return;
    }

    if (strncmp(target, "/hello", 6) == 0) {
        const char *b = "hello-from-fixture";
        send_response(fd, 200, "text/plain", b, strlen(b), NULL);
    } else if (strncmp(target, "/echoheader", 11) == 0) {
        char *v = find_header_value(req, "X-Test-Request");
        const char *b = v ? v : "none";
        send_response(fd, 200, "text/plain", b, strlen(b), NULL);
        free(v);
    } else if (strncmp(target, "/echo", 5) == 0) {
        send_response(fd, 200, "application/octet-stream", body, body_len, NULL);
    } else if (strncmp(target, "/query", 6) == 0) {
        send_response(fd, 200, "text/plain", target, strlen(target), NULL);
    } else if (strncmp(target, "/json", 5) == 0) {
        const char *b = "{\"ok\":true,\"n\":42,\"items\":[\"a\",\"b\"]}";
        send_response(fd, 200, "application/json", b, strlen(b), NULL);
    } else if (strncmp(target, "/chunked", 8) == 0) {
        const char *head =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/plain\r\n"
            "Transfer-Encoding: chunked\r\n"
            "Connection: close\r\n"
            "\r\n";
        send_all_str(fd, head);
        send_all_str(fd, "7\r\nchunk-a\r\n");
        send_all_str(fd, "7\r\nchunk-b\r\n");
        send_all_str(fd, "0\r\n\r\n");
    } else if (strncmp(target, "/big", 4) == 0) {
        long bytes = 1024;
        char *q = strstr(target, "bytes=");
        if (q) bytes = atol(q + 6);
        if (bytes < 0) bytes = 0;
        if (bytes > 1024 * 1024) bytes = 1024 * 1024;
        char *buf = malloc((size_t)bytes + 1);
        if (!buf) { close(fd); return; }
        memset(buf, 'x', (size_t)bytes);
        send_response(fd, 200, "text/plain", buf, (size_t)bytes, NULL);
        free(buf);
    } else if (strncmp(target, "/slow", 5) == 0) {
        long ms = 1000;
        char *q = strstr(target, "ms=");
        if (q) ms = atol(q + 3);
        if (ms < 0) ms = 0;
        if (ms > 5000) ms = 5000;
        usleep((useconds_t)ms * 1000);
        const char *b = "slow-done";
        send_response(fd, 200, "text/plain", b, strlen(b), NULL);
    } else if (strncmp(target, "/status/", 8) == 0) {
        int status = atoi(target + 8);
        if (status <= 0) status = 200;
        char b[64];
        snprintf(b, sizeof(b), "status-%d", status);
        send_response(fd, status, "text/plain", b, strlen(b), NULL);
    } else {
        const char *b = "not-found";
        send_response(fd, 404, "text/plain", b, strlen(b), NULL);
    }
    close(fd);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <portfile> [http|echo]\n", argv[0]);
        return 2;
    }
    const char *mode = argc >= 3 ? argv[2] : "http";

    signal(SIGPIPE, SIG_IGN);

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0) { perror("bind"); return 1; }
    if (listen(srv, 16) != 0) { perror("listen"); return 1; }

    socklen_t alen = sizeof(addr);
    if (getsockname(srv, (struct sockaddr *)&addr, &alen) != 0) { perror("getsockname"); return 1; }
    int port = ntohs(addr.sin_port);
    if (write_port_file(argv[1], port) != 0) { perror("portfile"); return 1; }

    for (;;) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) break;
        if (strcmp(mode, "echo") == 0) {
            char buf[4096];
            for (;;) {
                ssize_t n = recv(cli, buf, sizeof(buf), 0);
                if (n <= 0) break;
                send_all_bytes(cli, buf, (size_t)n);
            }
            close(cli);
        } else {
            handle_http(cli);
        }
    }
    close(srv);
    return 0;
}
