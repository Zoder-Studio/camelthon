#ifndef CAMELTHON_PROJECT_H
#define CAMELTHON_PROJECT_H

#include "common.h"

// Locate the Camelthon project root for a source file. Walks upward from the
// file's directory looking for a project marker (.cmlcfg or .cmlroot); if none
// is found, the source file's directory is used. Never depends on the process
// working directory. Returns a newly allocated absolute path.
char *project_root_for_source(const char *source_path);

// Resolve a project-root absolute import path to a physical file. The path must
// start with '/', which denotes the project root (not the OS filesystem root).
// Extensionless paths resolve to "<path>.cmltn"; other extensions are rejected.
// Ensures the result stays inside the project root.
// Returns a newly allocated canonical path, or NULL with err populated.
char *project_resolve_file(const char *root, const char *import_path,
                           char *err, size_t errlen);

// Resolve a project-root absolute directory path (used for wildcard imports).
char *project_resolve_dir(const char *root, const char *import_path,
                          char *err, size_t errlen);

#endif
