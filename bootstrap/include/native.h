#ifndef CAMELTHON_NATIVE_H
#define CAMELTHON_NATIVE_H

#include "interpreter.h"

// Registers all built-in native functions into the global environment.
// Native primitives use a reserved "__" prefix; the public, Camelthon-owned
// API is provided by std/*.cmltn wrappers.
void native_register_builtins(Environment *env);

// Module registration hooks.
void platform_register_natives(Environment *env);
void net_register_natives(Environment *env);
void json_register_natives(Environment *env);
void graphics_register_natives(Environment *env);

#endif
