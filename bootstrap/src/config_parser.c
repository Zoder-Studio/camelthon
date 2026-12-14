#include "../include/config_parser.h"

ConfigFile *config_parse(const char *content) {
    ConfigFile *config = calloc(1, sizeof(ConfigFile));
    config->sections = NULL;
    config->count = 0;
    config->capacity = 0;

    char *copy = strdup_safe(content);
    char *line = copy;
    ConfigSection *current_section = NULL;

    while (line && *line) {
        char *next = strchr(line, '\n');
        if (next) *next = '\0';

        // Trim trailing whitespace/carriage return
        int len = (int)strlen(line);
        while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == ' ')) {
            line[--len] = '\0';
        }

        // Skip blank lines and comments
        char *scan = line;
        while (*scan == ' ' || *scan == '\t') scan++;

        if (*scan == '\0' || *scan == '#') {
            line = next ? next + 1 : NULL;
            continue;
        }

        int indent = (int)(scan - line);

        if (indent == 0) {
            // Section header: "name:"
            int slen = (int)strlen(scan);
            if (slen > 0 && scan[slen - 1] == ':') {
                scan[slen - 1] = '\0';
                // trim trailing spaces
                int n = (int)strlen(scan);
                while (n > 0 && scan[n - 1] == ' ') scan[--n] = '\0';

                if (config->count + 1 > config->capacity) {
                    config->capacity = config->capacity < 4 ? 4 : config->capacity * 2;
                    config->sections = realloc(config->sections, sizeof(ConfigSection) * config->capacity);
                }
                current_section = &config->sections[config->count++];
                current_section->name = strdup_safe(scan);
                current_section->items = NULL;
                current_section->count = 0;
                current_section->capacity = 0;
                line = next ? next + 1 : NULL;
                continue;
            }
            fprintf(stderr, "Config Error [line]: expected section header ending with ':', got '%s'\n", scan);
            free(copy);
            config_free(config);
            return NULL;
        } else {
            // Key-value pair ("key: value")
            if (!current_section) {
                fprintf(stderr, "Config Error: key-value pair outside of any section: '%s'\n", scan);
                free(copy);
                config_free(config);
                return NULL;
            }
            char *colon = strchr(scan, ':');
            if (!colon) {
                fprintf(stderr, "Config Error: expected ':' in key-value pair, got '%s'\n", scan);
                free(copy);
                config_free(config);
                return NULL;
            }
            *colon = '\0';
            char *key = scan;
            int klen = (int)strlen(key);
            while (klen > 0 && key[klen - 1] == ' ') key[--klen] = '\0';

            char *value = colon + 1;
            while (*value == ' ') value++;

            if (current_section->count + 1 > current_section->capacity) {
                current_section->capacity = current_section->capacity < 4 ? 4 : current_section->capacity * 2;
                current_section->items = realloc(current_section->items, sizeof(ConfigItem) * current_section->capacity);
            }
            ConfigItem *item = &current_section->items[current_section->count++];
            item->key = strdup_safe(key);
            item->value = strdup_safe(value);
        }

        line = next ? next + 1 : NULL;
    }

    free(copy);
    return config;
}

void config_free(ConfigFile *config) {
    if (!config) return;
    for (size_t i = 0; i < config->count; i++) {
        free(config->sections[i].name);
        for (size_t j = 0; j < config->sections[i].count; j++) {
            free(config->sections[i].items[j].key);
            free(config->sections[i].items[j].value);
        }
        free(config->sections[i].items);
    }
    free(config->sections);
    free(config);
}

const char *config_get(ConfigFile *config, const char *section, const char *key, const char *default_val) {
    if (!config) return default_val;
    for (size_t i = 0; i < config->count; i++) {
        if (strcmp(config->sections[i].name, section) == 0) {
            for (size_t j = 0; j < config->sections[i].count; j++) {
                if (strcmp(config->sections[i].items[j].key, key) == 0) {
                    return config->sections[i].items[j].value;
                }
            }
        }
    }
    return default_val;
}

void config_print(ConfigFile *config) {
    if (!config) {
        printf("(no configuration)\n");
        return;
    }
    for (size_t i = 0; i < config->count; i++) {
        printf("%s:\n", config->sections[i].name);
        for (size_t j = 0; j < config->sections[i].count; j++) {
            printf("    %s: %s\n", config->sections[i].items[j].key, config->sections[i].items[j].value);
        }
    }
}
