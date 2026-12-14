#ifndef CAMELTHON_IR_OPT_H
#define CAMELTHON_IR_OPT_H

#include "ir.h"

/* Run all optimization passes on the module.
 * Returns the number of transformations applied. */
int ir_optimize(IRModule *m);

/* Individual passes (exposed for testing) */
int ir_opt_constant_folding(IRModule *m);
int ir_opt_constant_propagation(IRModule *m);
int ir_opt_dead_code_elimination(IRModule *m);
int ir_opt_common_subexpression_elimination(IRModule *m);

#endif
