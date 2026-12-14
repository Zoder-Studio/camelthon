#include "../include/permissions.h"
#include "../include/config_parser.h"

#include <strings.h>

typedef struct {
    char *name;
    bool granted;
} Permission;

static Permission *g_perms = NULL;
static size_t g_perm_count = 0;
static size_t g_perm_cap = 0;
static int g_command_timeout_ms = CMLTN_COMMAND_DEFAULT_TIMEOUT_MS;

void permissions_reset(void) {
    for (size_t i = 0; i < g_perm_count; i++) free(g_perms[i].name);
    free(g_perms);
    g_perms = NULL;
    g_perm_count = 0;
    g_perm_cap = 0;
    g_command_timeout_ms = CMLTN_COMMAND_DEFAULT_TIMEOUT_MS;
}

void permission_set(const char *name, bool granted) {
    for (size_t i = 0; i < g_perm_count; i++) {
        if (strcmp(g_perms[i].name, name) == 0) {
            g_perms[i].granted = granted;
            return;
        }
    }
    if (g_perm_count + 1 > g_perm_cap) {
        g_perm_cap = g_perm_cap < 4 ? 4 : g_perm_cap * 2;
        g_perms = realloc(g_perms, sizeof(Permission) * g_perm_cap);
    }
    g_perms[g_perm_count].name = strdup_safe(name);
    g_perms[g_perm_count].granted = granted;
    g_perm_count++;
}

bool permission_is_granted(const char *name) {
    for (size_t i = 0; i < g_perm_count; i++) {
        if (strcmp(g_perms[i].name, name) == 0) return g_perms[i].granted;
    }
    return false;
}

void permissions_set_command_timeout(int ms) {
    g_command_timeout_ms = ms > 0 ? ms : CMLTN_COMMAND_DEFAULT_TIMEOUT_MS;
}

int permissions_command_timeout(void) {
    return g_command_timeout_ms;
}

static bool parse_bool(const char *value, bool *out) {
    if (!value) return false;
    if (strcasecmp(value, "true") == 0 || strcasecmp(value, "yes") == 0 ||
        strcasecmp(value, "on") == 0 || strcasecmp(value, "allow") == 0 ||
        strcmp(value, "1") == 0) {
        *out = true;
        return true;
    }
    if (strcasecmp(value, "false") == 0 || strcasecmp(value, "no") == 0 ||
        strcasecmp(value, "off") == 0 || strcasecmp(value, "deny") == 0 ||
        strcmp(value, "0") == 0) {
        *out = false;
        return true;
    }
    return false;
}

bool permissions_load_for_root(const char *project_root) {
    if (!project_root) return false;
    char path[4096];
    snprintf(path, sizeof(path), "%s/.cmlcfg", project_root);
    char *content = read_file_to_string(path);
    if (!content) return false;

    ConfigFile *cfg = config_parse(content);
    free(content);
    if (!cfg) return false;

    for (size_t s = 0; s < cfg->count; s++) {
        if (strcmp(cfg->sections[s].name, "permissions") != 0) continue;
        ConfigSection *sec = &cfg->sections[s];
        for (size_t i = 0; i < sec->count; i++) {
            const char *key = sec->items[i].key;
            const char *val = sec->items[i].value;
            if (strcmp(key, "system.command") == 0) {
                bool granted = false;
                if (parse_bool(val, &granted)) {
                    permission_set(CMLTN_PERM_SYSTEM_COMMAND, granted);
                } else {
                    fprintf(stderr,
                            "Config warning: unrecognized permission value '%s' for system.command; denied\n",
                            val);
                    permission_set(CMLTN_PERM_SYSTEM_COMMAND, false);
                }
            } else if (strcmp(key, "system.command.timeout_ms") == 0) {
                int ms = atoi(val);
                if (ms > 0) permissions_set_command_timeout(ms);
            }
        }
    }
    config_free(cfg);
    return true;
}
