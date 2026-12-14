#ifndef CAMELTHON_PERMISSIONS_H
#define CAMELTHON_PERMISSIONS_H

#include "common.h"

#define CMLTN_PERM_SYSTEM_COMMAND "system.command"
#define CMLTN_COMMAND_DEFAULT_TIMEOUT_MS 30000

// Reset to the safe default: no capabilities granted.
void permissions_reset(void);

// Load permissions from "<project_root>/.cmlcfg" if present. Returns true when
// a configuration file was parsed (permissions not present are denied).
bool permissions_load_for_root(const char *project_root);

// Grant/deny a capability explicitly (used by config loading and tests).
void permission_set(const char *name, bool granted);

// Check a capability.
bool permission_is_granted(const char *name);

// Configured default timeout for system commands (milliseconds).
void permissions_set_command_timeout(int ms);
int permissions_command_timeout(void);

#endif
