#include "json_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static char *jstrdup(const char *s) {
    if (!s) s = "";
    size_t n = strlen(s);
    char *r = malloc(n + 1);
    if (r) memcpy(r, s, n + 1);
    return r;
}

JValue *jv_new_null(void) {
    JValue *v = calloc(1, sizeof(JValue));
    if (v) v->kind = JV_NULL;
    return v;
}

JValue *jv_new_bool(int value) {
    JValue *v = calloc(1, sizeof(JValue));
    if (v) { v->kind = JV_BOOL; v->as.boolean = value ? 1 : 0; }
    return v;
}

JValue *jv_new_int(long long value) {
    JValue *v = calloc(1, sizeof(JValue));
    if (v) { v->kind = JV_INT; v->as.integer = value; }
    return v;
}

JValue *jv_new_double(double value) {
    JValue *v = calloc(1, sizeof(JValue));
    if (v) { v->kind = JV_DOUBLE; v->as.number = value; }
    return v;
}

JValue *jv_new_string(const char *value) {
    JValue *v = calloc(1, sizeof(JValue));
    if (!v) return NULL;
    v->kind = JV_STRING;
    v->as.string = jstrdup(value);
    if (!v->as.string) { free(v); return NULL; }
    return v;
}

JValue *jv_new_array(void) {
    JValue *v = calloc(1, sizeof(JValue));
    if (v) v->kind = JV_ARRAY;
    return v;
}

JValue *jv_new_object(void) {
    JValue *v = calloc(1, sizeof(JValue));
    if (v) v->kind = JV_OBJECT;
    return v;
}

void jv_array_append(JValue *array, JValue *item) {
    if (!array || array->kind != JV_ARRAY) { jv_free(item); return; }
    JValue **items = realloc(array->as.array.items,
                             sizeof(JValue *) * (array->as.array.count + 1));
    if (!items) { jv_free(item); return; }
    array->as.array.items = items;
    array->as.array.items[array->as.array.count++] = item;
}

void jv_object_set(JValue *object, const char *key, JValue *value) {
    if (!object || object->kind != JV_OBJECT) { jv_free(value); return; }
    char **keys = realloc(object->as.object.keys,
                          sizeof(char *) * (object->as.object.count + 1));
    if (!keys) { jv_free(value); return; }
    object->as.object.keys = keys;
    JValue **values = realloc(object->as.object.values,
                              sizeof(JValue *) * (object->as.object.count + 1));
    if (!values) { jv_free(value); return; }
    object->as.object.values = values;
    object->as.object.keys[object->as.object.count] = jstrdup(key);
    object->as.object.values[object->as.object.count] = value;
    object->as.object.count++;
}

void jv_free(JValue *v) {
    if (!v) return;
    switch (v->kind) {
        case JV_STRING:
            free(v->as.string);
            break;
        case JV_ARRAY:
            for (size_t i = 0; i < v->as.array.count; i++) jv_free(v->as.array.items[i]);
            free(v->as.array.items);
            break;
        case JV_OBJECT:
            for (size_t i = 0; i < v->as.object.count; i++) {
                free(v->as.object.keys[i]);
                jv_free(v->as.object.values[i]);
            }
            free(v->as.object.keys);
            free(v->as.object.values);
            break;
        default:
            break;
    }
    free(v);
}

// Parser ------------------------------------------------------------------
typedef struct {
    const char *p;
    char *err;
    size_t errlen;
    int failed;
} Parser;

static void pfail(Parser *ps, const char *msg) {
    if (!ps->failed) {
        ps->failed = 1;
        if (ps->err && ps->errlen) snprintf(ps->err, ps->errlen, "%s", msg);
    }
}

static void skip_ws(Parser *ps) {
    while (*ps->p == ' ' || *ps->p == '\t' || *ps->p == '\r' || *ps->p == '\n') ps->p++;
}

static int hexval(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void append_utf8(char **buf, size_t *len, size_t *cap, unsigned cp) {
    char tmp[4];
    int n = 0;
    if (cp <= 0x7F) {
        tmp[n++] = (char)cp;
    } else if (cp <= 0x7FF) {
        tmp[n++] = (char)(0xC0 | (cp >> 6));
        tmp[n++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp <= 0xFFFF) {
        tmp[n++] = (char)(0xE0 | (cp >> 12));
        tmp[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (cp & 0x3F));
    } else {
        tmp[n++] = (char)(0xF0 | (cp >> 18));
        tmp[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[n++] = (char)(0x80 | (cp & 0x3F));
    }
    if (*len + (size_t)n + 1 > *cap) {
        *cap = (*len + (size_t)n + 1) * 2;
        char *nb = realloc(*buf, *cap);
        if (!nb) return;
        *buf = nb;
    }
    for (int i = 0; i < n; i++) (*buf)[(*len)++] = tmp[i];
}

static char *parse_string_raw(Parser *ps) {
    if (*ps->p != '"') { pfail(ps, "Expected string"); return NULL; }
    ps->p++;
    size_t cap = 32, len = 0;
    char *buf = malloc(cap);
    if (!buf) { pfail(ps, "Out of memory"); return NULL; }
    while (*ps->p && *ps->p != '"') {
        unsigned char c = (unsigned char)*ps->p;
        if (c == '\\') {
            ps->p++;
            char e = *ps->p;
            char decoded = 0;
            int is_simple = 1;
            switch (e) {
                case '"': decoded = '"'; break;
                case '\\': decoded = '\\'; break;
                case '/': decoded = '/'; break;
                case 'b': decoded = '\b'; break;
                case 'f': decoded = '\f'; break;
                case 'n': decoded = '\n'; break;
                case 'r': decoded = '\r'; break;
                case 't': decoded = '\t'; break;
                case 'u': {
                    is_simple = 0;
                    ps->p++;
                    unsigned cp = 0;
                    for (int i = 0; i < 4; i++) {
                        int h = hexval(*ps->p);
                        if (h < 0) { pfail(ps, "Invalid \\u escape"); free(buf); return NULL; }
                        cp = cp * 16 + (unsigned)h;
                        ps->p++;
                    }
                    if (cp >= 0xD800 && cp <= 0xDBFF &&
                        ps->p[0] == '\\' && ps->p[1] == 'u') {
                        ps->p += 2;
                        unsigned lo = 0;
                        for (int i = 0; i < 4; i++) {
                            int h = hexval(*ps->p);
                            if (h < 0) { pfail(ps, "Invalid surrogate escape"); free(buf); return NULL; }
                            lo = lo * 16 + (unsigned)h;
                            ps->p++;
                        }
                        if (lo >= 0xDC00 && lo <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        }
                    }
                    append_utf8(&buf, &len, &cap, cp);
                    if (!buf) { pfail(ps, "Out of memory"); return NULL; }
                    continue;
                }
                default:
                    pfail(ps, "Invalid escape sequence");
                    free(buf);
                    return NULL;
            }
            if (is_simple) {
                if (len + 2 > cap) {
                    cap *= 2;
                    char *nb = realloc(buf, cap);
                    if (!nb) { free(buf); pfail(ps, "Out of memory"); return NULL; }
                    buf = nb;
                }
                buf[len++] = decoded;
            }
            ps->p++;
        } else {
            if (len + 2 > cap) {
                cap *= 2;
                char *nb = realloc(buf, cap);
                if (!nb) { free(buf); pfail(ps, "Out of memory"); return NULL; }
                buf = nb;
            }
            buf[len++] = (char)c;
            ps->p++;
        }
    }
    if (*ps->p != '"') { pfail(ps, "Unterminated string"); free(buf); return NULL; }
    ps->p++;
    buf[len] = '\0';
    return buf;
}

static JValue *parse_value(Parser *ps);

static JValue *parse_number(Parser *ps) {
    const char *start = ps->p;
    int is_float = 0;
    if (*ps->p == '-' || *ps->p == '+') ps->p++;
    while (*ps->p >= '0' && *ps->p <= '9') ps->p++;
    if (*ps->p == '.') { is_float = 1; ps->p++; while (*ps->p >= '0' && *ps->p <= '9') ps->p++; }
    if (*ps->p == 'e' || *ps->p == 'E') {
        is_float = 1;
        ps->p++;
        if (*ps->p == '-' || *ps->p == '+') ps->p++;
        while (*ps->p >= '0' && *ps->p <= '9') ps->p++;
    }
    size_t n = (size_t)(ps->p - start);
    if (n == 0) { pfail(ps, "Invalid number"); return NULL; }
    char tmp[128];
    if (n >= sizeof(tmp)) { pfail(ps, "Number too long"); return NULL; }
    memcpy(tmp, start, n);
    tmp[n] = '\0';
    if (is_float) {
        return jv_new_double(strtod(tmp, NULL));
    }
    return jv_new_int(strtoll(tmp, NULL, 10));
}

static JValue *parse_value(Parser *ps) {
    skip_ws(ps);
    switch (*ps->p) {
        case 'n':
            if (strncmp(ps->p, "null", 4) == 0) { ps->p += 4; return jv_new_null(); }
            pfail(ps, "Invalid literal");
            return NULL;
        case 't':
            if (strncmp(ps->p, "true", 4) == 0) { ps->p += 4; return jv_new_bool(1); }
            pfail(ps, "Invalid literal");
            return NULL;
        case 'f':
            if (strncmp(ps->p, "false", 5) == 0) { ps->p += 5; return jv_new_bool(0); }
            pfail(ps, "Invalid literal");
            return NULL;
        case '"': {
            char *s = parse_string_raw(ps);
            if (!s) return NULL;
            JValue *v = jv_new_string(s);
            free(s);
            return v;
        }
        case '[': {
            ps->p++;
            JValue *arr = jv_new_array();
            skip_ws(ps);
            if (*ps->p == ']') { ps->p++; return arr; }
            for (;;) {
                JValue *item = parse_value(ps);
                if (ps->failed) { jv_free(item); jv_free(arr); return NULL; }
                jv_array_append(arr, item);
                skip_ws(ps);
                if (*ps->p == ',') { ps->p++; continue; }
                if (*ps->p == ']') { ps->p++; break; }
                pfail(ps, "Expected ',' or ']' in array");
                jv_free(arr);
                return NULL;
            }
            return arr;
        }
        case '{': {
            ps->p++;
            JValue *obj = jv_new_object();
            skip_ws(ps);
            if (*ps->p == '}') { ps->p++; return obj; }
            for (;;) {
                skip_ws(ps);
                char *key = parse_string_raw(ps);
                if (ps->failed) { jv_free(obj); return NULL; }
                skip_ws(ps);
                if (*ps->p != ':') {
                    pfail(ps, "Expected ':' in object");
                    free(key);
                    jv_free(obj);
                    return NULL;
                }
                ps->p++;
                JValue *val = parse_value(ps);
                if (ps->failed) { free(key); jv_free(val); jv_free(obj); return NULL; }
                jv_object_set(obj, key, val);
                free(key);
                skip_ws(ps);
                if (*ps->p == ',') { ps->p++; continue; }
                if (*ps->p == '}') { ps->p++; break; }
                pfail(ps, "Expected ',' or '}' in object");
                jv_free(obj);
                return NULL;
            }
            return obj;
        }
        default:
            if (*ps->p == '-' || (*ps->p >= '0' && *ps->p <= '9')) return parse_number(ps);
            pfail(ps, "Unexpected character in JSON");
            return NULL;
    }
}

JValue *jv_parse(const char *text, char *err, size_t errlen) {
    Parser ps;
    ps.p = text;
    ps.err = err;
    ps.errlen = errlen;
    ps.failed = 0;
    if (err && errlen) err[0] = '\0';
    JValue *v = parse_value(&ps);
    if (ps.failed) { jv_free(v); return NULL; }
    skip_ws(&ps);
    if (*ps.p != '\0') {
        pfail(&ps, "Trailing characters after JSON value");
        jv_free(v);
        return NULL;
    }
    return v;
}

// Encoder -----------------------------------------------------------------
typedef struct {
    char *buf;
    size_t len;
    size_t cap;
    int failed;
} Buf;

static void buf_reserve(Buf *b, size_t extra) {
    if (b->failed) return;
    if (b->len + extra + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 64;
        while (nc < b->len + extra + 1) nc *= 2;
        char *nb = realloc(b->buf, nc);
        if (!nb) { b->failed = 1; return; }
        b->buf = nb;
        b->cap = nc;
    }
}

static void buf_putc(Buf *b, char c) {
    buf_reserve(b, 1);
    if (b->failed) return;
    b->buf[b->len++] = c;
}

static void buf_puts(Buf *b, const char *s) {
    size_t n = strlen(s);
    buf_reserve(b, n);
    if (b->failed) return;
    memcpy(b->buf + b->len, s, n);
    b->len += n;
}

static void encode_string(Buf *b, const char *s) {
    buf_putc(b, '"');
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
            case '"': buf_puts(b, "\\\""); break;
            case '\\': buf_puts(b, "\\\\"); break;
            case '\b': buf_puts(b, "\\b"); break;
            case '\f': buf_puts(b, "\\f"); break;
            case '\n': buf_puts(b, "\\n"); break;
            case '\r': buf_puts(b, "\\r"); break;
            case '\t': buf_puts(b, "\\t"); break;
            default:
                if (*p < 0x20) {
                    char tmp[8];
                    snprintf(tmp, sizeof(tmp), "\\u%04x", *p);
                    buf_puts(b, tmp);
                } else {
                    buf_putc(b, (char)*p);
                }
        }
    }
    buf_putc(b, '"');
}

static void encode_value(Buf *b, const JValue *v) {
    if (!v) { buf_puts(b, "null"); return; }
    switch (v->kind) {
        case JV_NULL: buf_puts(b, "null"); break;
        case JV_BOOL: buf_puts(b, v->as.boolean ? "true" : "false"); break;
        case JV_INT: {
            char tmp[32];
            snprintf(tmp, sizeof(tmp), "%lld", v->as.integer);
            buf_puts(b, tmp);
            break;
        }
        case JV_DOUBLE: {
            if (!isfinite(v->as.number)) { buf_puts(b, "null"); break; }
            char tmp[64];
            snprintf(tmp, sizeof(tmp), "%.17g", v->as.number);
            buf_puts(b, tmp);
            break;
        }
        case JV_STRING: encode_string(b, v->as.string ? v->as.string : ""); break;
        case JV_ARRAY:
            buf_putc(b, '[');
            for (size_t i = 0; i < v->as.array.count; i++) {
                if (i) buf_putc(b, ',');
                encode_value(b, v->as.array.items[i]);
            }
            buf_putc(b, ']');
            break;
        case JV_OBJECT:
            buf_putc(b, '{');
            for (size_t i = 0; i < v->as.object.count; i++) {
                if (i) buf_putc(b, ',');
                encode_string(b, v->as.object.keys[i]);
                buf_putc(b, ':');
                encode_value(b, v->as.object.values[i]);
            }
            buf_putc(b, '}');
            break;
    }
}

char *jv_encode(const JValue *v) {
    Buf b;
    memset(&b, 0, sizeof(b));
    encode_value(&b, v);
    if (b.failed) { free(b.buf); return NULL; }
    buf_reserve(&b, 0);
    if (b.failed) { free(b.buf); return NULL; }
    b.buf[b.len] = '\0';
    return b.buf;
}
