#include "../include/native.h"
#include "../include/common.h"
#include "../runtime/json_core.h"

// ---------------------------------------------------------------------------
// Camelthon JSON natives (interpreter backend).
//
// Value mapping:
//   null -> null, true/false -> bool, numbers -> int/float, strings -> string
//   arrays -> list
//   objects -> list of two-element [key, value] lists (insertion order)
//
// The encoder treats a non-empty list whose every element is a two-element
// list with a string first element as an object; all other lists are arrays.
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

static Value jv_to_value(const JValue *v) {
    if (!v) return value_create_null();
    switch (v->kind) {
        case JV_NULL: return value_create_null();
        case JV_BOOL: return value_create_bool(v->as.boolean);
        case JV_INT: return value_create_int(v->as.integer);
        case JV_DOUBLE: return value_create_float(v->as.number);
        case JV_STRING: return value_create_string(v->as.string ? v->as.string : "");
        case JV_ARRAY: {
            ValueList list;
            list.count = v->as.array.count;
            list.capacity = v->as.array.count;
            list.items = malloc(sizeof(Value) * (list.count ? list.count : 1));
            if (!list.items) return value_create_null();
            for (size_t i = 0; i < list.count; i++) {
                list.items[i] = jv_to_value(v->as.array.items[i]);
            }
            return value_create_list(list);
        }
        case JV_OBJECT: {
            ValueList list;
            list.count = v->as.object.count;
            list.capacity = v->as.object.count;
            list.items = malloc(sizeof(Value) * (list.count ? list.count : 1));
            if (!list.items) return value_create_null();
            for (size_t i = 0; i < list.count; i++) {
                ValueList pair;
                pair.count = 2;
                pair.capacity = 2;
                pair.items = malloc(sizeof(Value) * 2);
                pair.items[0] = value_create_string(v->as.object.keys[i]);
                pair.items[1] = jv_to_value(v->as.object.values[i]);
                list.items[i] = value_create_list(pair);
            }
            return value_create_list(list);
        }
    }
    return value_create_null();
}

static int value_looks_like_object(const Value *v) {
    if (!v || v->type != VAL_LIST || v->list_val.count == 0) return 0;
    for (size_t i = 0; i < v->list_val.count; i++) {
        const Value *item = &v->list_val.items[i];
        if (item->type != VAL_LIST || item->list_val.count != 2) return 0;
        if (item->list_val.items[0].type != VAL_STRING) return 0;
    }
    return 1;
}

static JValue *value_to_jv(const Value *v) {
    if (!v) return jv_new_null();
    switch (v->type) {
        case VAL_NULL: return jv_new_null();
        case VAL_BOOL: return jv_new_bool(v->bool_val);
        case VAL_INT: return jv_new_int(v->int_val);
        case VAL_FLOAT: return jv_new_double(v->float_val);
        case VAL_STRING: return jv_new_string(v->string_val ? v->string_val : "");
        case VAL_LIST:
            if (value_looks_like_object(v)) {
                JValue *obj = jv_new_object();
                for (size_t i = 0; i < v->list_val.count; i++) {
                    const Value *pair = &v->list_val.items[i];
                    const char *key = pair->list_val.items[0].string_val;
                    jv_object_set(obj, key, value_to_jv(&pair->list_val.items[1]));
                }
                return obj;
            } else {
                JValue *arr = jv_new_array();
                for (size_t i = 0; i < v->list_val.count; i++) {
                    jv_array_append(arr, value_to_jv(&v->list_val.items[i]));
                }
                return arr;
            }
        default:
            return jv_new_null();
    }
}

static Value n_json_parse(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *text = need_string(args, argc, 0, line, "json_parse");
    char err[256] = "";
    JValue *v = jv_parse(text, err, sizeof(err));
    if (!v) {
        runtime_error(line, err[0] ? err : "json_parse: invalid JSON");
        return value_create_null();
    }
    Value out = jv_to_value(v);
    jv_free(v);
    return out;
}

static Value n_json_encode(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    if (argc < 1) {
        runtime_error(line, "json_encode expects a value");
        return value_create_string("");
    }
    JValue *v = value_to_jv(&args[0]);
    char *text = jv_encode(v);
    jv_free(v);
    if (!text) {
        runtime_error(line, "json_encode: encoding failed");
        return value_create_string("");
    }
    Value out = value_create_string(text);
    free(text);
    return out;
}

static Value n_json_get(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    if (argc < 2 || args[0].type != VAL_LIST || args[1].type != VAL_STRING) {
        return value_create_null();
    }
    const char *key = args[1].string_val;
    for (size_t i = 0; i < args[0].list_val.count; i++) {
        Value *pair = &args[0].list_val.items[i];
        if (pair->type != VAL_LIST || pair->list_val.count != 2) continue;
        if (pair->list_val.items[0].type != VAL_STRING) continue;
        if (strcmp(pair->list_val.items[0].string_val, key) == 0) {
            return value_dup(pair->list_val.items[1]);
        }
    }
    return value_create_null();
}

void json_register_natives(Environment *env) {
    env_define_native(env, "__json_parse", n_json_parse);
    env_define_native(env, "__json_encode", n_json_encode);
    env_define_native(env, "__json_get", n_json_get);
}
