#ifndef CAMELTHON_CONFIG_PARSER_H
#define CAMELTHON_CONFIG_PARSER_H

#include "common.h"

typedef struct ConfigItem {
    char *key;
    char *value;
} ConfigItem;

typedef struct ConfigSection {
    char *name;
    ConfigItem *items;
    size_t count;
    size_t capacity;
} ConfigSection;

typedef struct ConfigFile {
    ConfigSection *sections;
    size_t count;
    size_t capacity;
} ConfigFile;

ConfigFile *config_parse(const char *content);
void config_free(ConfigFile *config);
const char *config_get(ConfigFile *config, const char *section, const char *key, const char *default_val);
void config_print(ConfigFile *config);

#endif
