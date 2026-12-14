#ifndef CAMELTHON_NET_CORE_H
#define CAMELTHON_NET_CORE_H

#include <stddef.h>

// Shared networking core used by both the interpreter and the native runtime.
// Pure C: no dependency on Value/RtValue. All functions are synchronous; the
// async/event-loop layer is a later milestone.

#define NC_DEFAULT_CONNECT_TIMEOUT_MS 8000
#define NC_DEFAULT_READ_TIMEOUT_MS 15000

// TCP / DNS ---------------------------------------------------------------
int nc_tcp_connect(const char *host, int port, int timeout_ms, char *err, size_t errlen);
int nc_tcp_send(int fd, const char *data, size_t len);
long nc_tcp_recv(int fd, char *buf, size_t max);
void nc_tcp_close(int fd);
int nc_dns_lookup(const char *host, char *out, size_t outlen);

// Percent-encode a string for use in a URL query component.
// Returns the number of bytes written (excluding the terminator), or -1.
int nc_url_encode(const char *in, char *out, size_t outlen);

// HTTP --------------------------------------------------------------------
typedef struct {
    int status;
    char *headers;     // owned by the caller after nc_http_request
    char *body;        // owned by the caller after nc_http_request
    size_t body_len;
} NcHttpResponse;

// Perform a full HTTP/1.1 request and read the entire response.
// Returns 0 on success, -1 on failure (err populated).
int nc_http_request(const char *method, const char *url, const char *headers,
                    const char *body, int connect_timeout_ms, int read_timeout_ms,
                    NcHttpResponse *out, char *err, size_t errlen);
void nc_http_response_free(NcHttpResponse *r);

// Streaming HTTP: open a response and read the body in chunks.
// Returns a handle >= 0 on success, -1 on failure (err populated).
int nc_http_open(const char *method, const char *url, const char *headers,
                 const char *body, int connect_timeout_ms, int read_timeout_ms,
                 char *err, size_t errlen);
int nc_http_status(int handle);
const char *nc_http_headers(int handle);
// Read up to max bytes into buf. Returns >0 bytes read, 0 at EOF, -1 on error.
long nc_http_read(int handle, char *buf, size_t max);
void nc_http_close(int handle);

#endif
