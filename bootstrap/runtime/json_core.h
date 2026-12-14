#ifndef CAMELTHON_JSON_CORE_H
#define CAMELTHON_JSON_CORE_H

#include <stddef.h>

// Minimal, dependency-free JSON parser/encoder shared by the interpreter and
// the native runtime. Uses a small dynamic tree; callers convert to/from their
// own value representation.

typedef enum {
    JV_NULL,
    JV_BOOL,
    JV_INT,
    JV_DOUBLE,
    JV_STRING,
    JV_ARRAY,
    JV_OBJECT
} JvKind;

typedef struct JValue JValue;

struct JValue {
    JvKind kind;
    union {
        int boolean;
        long long integer;
        double number;
        char *string;
        struct {
            JValue **items;
            size_t count;
        } array;
        struct {
            char **keys;
            JValue **values;
            size_t count;
        } object;
    } as;
};

JValue *jv_parse(const char *text, char *err, size_t errlen);
void jv_free(JValue *v);
char *jv_encode(const JValue *v);

JValue *jv_new_null(void);
JValue *jv_new_bool(int value);
JValue *jv_new_int(long long value);
JValue *jv_new_double(double value);
JValue *jv_new_string(const char *value);
JValue *jv_new_array(void);
JValue *jv_new_object(void);
void jv_array_append(JValue *array, JValue *item);
void jv_object_set(JValue *object, const char *key, JValue *value);

#endif
