#include "../include/native.h"
#include "../include/common.h"

#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

// ---------------------------------------------------------------------------
// Camelthon platform natives (interpreter backend).
// Public API lives in std/platform.cmltn; these are the __-prefixed primitives.
// ---------------------------------------------------------------------------

static const char *platform_os_name(void) {
#if defined(__ANDROID__)
    return "android";
#elif defined(__linux__)
    return "linux";
#elif defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "unknown";
#endif
}

static const char *platform_arch_name(void) {
#if defined(__aarch64__) || defined(__arm64__)
    return "aarch64";
#elif defined(__x86_64__)
    return "x86_64";
#elif defined(__i386__)
    return "x86";
#elif defined(__arm__)
    return "arm";
#else
    return "unknown";
#endif
}

static const char *need_string(Value *args, size_t argc, size_t i, int line, const char *what) {
    if (i >= argc || args[i].type != VAL_STRING) {
        char msg[256];
        snprintf(msg, sizeof(msg), "%s expects a string argument", what);
        runtime_error(line, msg);
        return "";
    }
    return args[i].string_val;
}

static Value n_os(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_string(platform_os_name());
}

static Value n_arch(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_string(platform_arch_name());
}

static Value n_now_ms(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    struct timespec ts;
#if defined(CLOCK_MONOTONIC)
    clock_gettime(CLOCK_MONOTONIC, &ts);
#else
    ts.tv_sec = time(NULL);
    ts.tv_nsec = 0;
#endif
    int64_t ms = (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    return value_create_int(ms);
}

static Value n_unix_time(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp; (void)args; (void)argc; (void)line;
    return value_create_int((int64_t)time(NULL));
}

static Value n_env_get(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *name = need_string(args, argc, 0, line, "env_get");
    const char *val = getenv(name);
    return value_create_string(val ? val : "");
}

static Value n_fs_read(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *path = need_string(args, argc, 0, line, "fs_read");
    char *content = read_file_to_string(path);
    if (!content) {
        char msg[512];
        snprintf(msg, sizeof(msg), "fs_read: cannot open '%s'", path);
        runtime_error(line, msg);
        return value_create_null();
    }
    Value v = value_create_string(content);
    free(content);
    return v;
}

static Value n_fs_write(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *path = need_string(args, argc, 0, line, "fs_write");
    if (argc < 2) {
        runtime_error(line, "fs_write expects (path, content)");
        return value_create_bool(false);
    }
    char *content = value_to_string(args[1]);
    FILE *f = fopen(path, "wb");
    if (!f) {
        free(content);
        return value_create_bool(false);
    }
    size_t len = strlen(content);
    size_t wrote = fwrite(content, 1, len, f);
    fclose(f);
    free(content);
    return value_create_bool(wrote == len);
}

static Value n_fs_append(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *path = need_string(args, argc, 0, line, "fs_append");
    if (argc < 2) {
        runtime_error(line, "fs_append expects (path, content)");
        return value_create_bool(false);
    }
    char *content = value_to_string(args[1]);
    FILE *f = fopen(path, "ab");
    if (!f) {
        free(content);
        return value_create_bool(false);
    }
    size_t len = strlen(content);
    size_t wrote = fwrite(content, 1, len, f);
    fclose(f);
    free(content);
    return value_create_bool(wrote == len);
}

static Value n_fs_exists(Interpreter *interp, Value *args, size_t argc, int line) {
    (void)interp;
    const char *path = need_string(args, argc, 0, line, "fs_exists");
    return value_create_bool(access(path, F_OK) == 0);
}

void platform_register_natives(Environment *env) {
    env_define_native(env, "__os", n_os);
    env_define_native(env, "__arch", n_arch);
    env_define_native(env, "__now_ms", n_now_ms);
    env_define_native(env, "__unix_time", n_unix_time);
    env_define_native(env, "__env_get", n_env_get);
    env_define_native(env, "__fs_read", n_fs_read);
    env_define_native(env, "__fs_write", n_fs_write);
    env_define_native(env, "__fs_append", n_fs_append);
    env_define_native(env, "__fs_exists", n_fs_exists);
}
