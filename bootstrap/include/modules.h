#ifndef CAMELTHON_MODULES_H
#define CAMELTHON_MODULES_H

#include "common.h"

typedef struct ModuleList {
    char **names;
    size_t count;
    size_t capacity;
} ModuleList;

void mod_init(void);
void mod_list(void);
void mod_add(const char *module_name);
void mod_remove(const char *module_name);
void mod_install(void);
void mod_update(void);
void mod_info(const char *module_name);

bool resolve_source_uses(const char *source_path, char **visited, size_t *visited_count);

#endif
