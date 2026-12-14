#ifndef CAMELTHON_CODEGEN_H
#define CAMELTHON_CODEGEN_H

#include "ast.h"

int codegen_compile_to_native(ASTNode *program, const char *output_filename,
                              const char *target_arch);
void codegen_set_save_temps(bool save);

#endif
