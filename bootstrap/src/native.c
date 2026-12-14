#include "../include/native.h"

void native_register_builtins(Environment *env) {
    platform_register_natives(env);
    net_register_natives(env);
    json_register_natives(env);
    graphics_register_natives(env);
}
