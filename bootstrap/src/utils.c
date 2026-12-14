#include "../include/common.h"
#include <stdarg.h>

jmp_buf *cmltn_error_jmp = NULL;
char cmltn_error_message[1024] = {0};

void fatal_error(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "Fatal Error: ");
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
    exit(1);
}

void syntax_error(int line, int col, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "Syntax Error [line %d, col %d]: ", line, col);
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
    exit(1);
}

void indentation_error(int line, const char *msg) {
    fprintf(stderr, "Indentation Error [line %d]: %s\n", line, msg);
    exit(1);
}

void type_error(int line, const char *msg) {
    fprintf(stderr, "Type Error [line %d]: %s\n", line, msg);
    exit(1);
}

void runtime_error(int line, const char *msg) {
    if (cmltn_error_jmp != NULL) {
        if (line > 0) {
            snprintf(cmltn_error_message, sizeof(cmltn_error_message), "%s (line %d)", msg, line);
        } else {
            snprintf(cmltn_error_message, sizeof(cmltn_error_message), "%s", msg);
        }
        longjmp(*cmltn_error_jmp, 1);
    }
    fprintf(stderr, "Runtime Error [line %d]: %s\n", line, msg);
    exit(1);
}

char *read_file_to_string(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) {
        return NULL;
    }

    fseek(file, 0, SEEK_END);
    long length = ftell(file);
    fseek(file, 0, SEEK_SET);

    char *buffer = malloc(length + 1);
    if (!buffer) {
        fclose(file);
        return NULL;
    }

    size_t read_bytes = fread(buffer, 1, length, file);
    buffer[read_bytes] = '\0';
    fclose(file);

    return buffer;
}

char *strdup_safe(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *dup = malloc(len + 1);
    if (dup) {
        strcpy(dup, s);
    }
    return dup;
}
