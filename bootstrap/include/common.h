#ifndef CAMELTHON_COMMON_H
#define CAMELTHON_COMMON_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <setjmp.h>

void fatal_error(const char *fmt, ...);
void syntax_error(int line, int col, const char *fmt, ...);
void indentation_error(int line, const char *msg);
void type_error(int line, const char *msg);
void runtime_error(int line, const char *msg);

// Dynamic error handling for interpreter try/catch support
extern jmp_buf *cmltn_error_jmp;
extern char cmltn_error_message[1024];

char *read_file_to_string(const char *path);
char *strdup_safe(const char *s);

#endif
