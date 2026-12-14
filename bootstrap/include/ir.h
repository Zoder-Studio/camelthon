#ifndef CAMELTHON_IR_H
#define CAMELTHON_IR_H

#include "ast.h"
#include <stddef.h>
#include <stdbool.h>

/* Camelthon Intermediate Representation (three-address code).
 * Target-independent, used for optimizations before native codegen.
 */

/* ----- Operand types ----- */

typedef enum {
    IR_OP_INVALID,
    IR_OP_IMM_INT,    /* 64-bit integer immediate */
    IR_OP_IMM_FLOAT,  /* double immediate */
    IR_OP_IMM_STRING, /* string immediate */
    IR_OP_IMM_BOOL,   /* boolean immediate */
    IR_OP_IMM_NULL,   /* null immediate */
    IR_OP_VAR,        /* named variable (source-level) */
    IR_OP_TEMP,       /* compiler-generated temporary */
    IR_OP_LABEL,      /* basic block label */
    IR_OP_FUNC,       /* function reference */
} IROpndKind;

typedef struct {
    IROpndKind kind;
    union {
        int64_t imm_int;
        double imm_float;
        char *imm_string;
        bool imm_bool;
        char *var_name;   /* for IR_OP_VAR */
        int temp_idx;     /* for IR_OP_TEMP */
        int label_idx;    /* for IR_OP_LABEL */
        char *func_name;  /* for IR_OP_FUNC */
    };
} IROpnd;

/* ----- Instruction opcodes ----- */

typedef enum {
    IR_INS_INVALID,

    /* Data movement */
    IR_MOVE,            /* dst = src */
    IR_LOAD_CONST,      /* dst = immediate */

    /* Arithmetic */
    IR_ADD, IR_SUB, IR_MUL, IR_DIV, IR_MOD, IR_NEG,

    /* Comparison */
    IR_EQ, IR_NE, IR_LT, IR_LE, IR_GT, IR_GE,

    /* Logic */
    IR_AND, IR_OR, IR_NOT,

    /* Index / list */
    IR_INDEX,           /* dst = src[idx] */
    IR_STORE_INDEX,     /* src[idx] = val */

    /* Control flow */
    IR_LABEL,           /* label: */
    IR_JUMP,            /* goto label */
    IR_JUMP_IF,         /* if cond goto label */
    IR_JUMP_IF_NOT,     /* if !cond goto label */
    IR_CALL,            /* call func, args..., dst = result */
    IR_PARAM,           /* parameter passing */
    IR_RETURN,          /* return value */
    IR_RETURN_VOID,     /* return void */

    IR_INS_COUNT
} IROpcode;

/* ----- Instruction ----- */

typedef struct IRIns {
    IROpcode op;
    IROpnd dst;     /* destination (may be IR_OP_INVALID) */
    IROpnd src1;    /* first source (may be IR_OP_INVALID) */
    IROpnd src2;    /* second source (may be IR_OP_INVALID) */
    int line;
    int col;
    struct IRIns *next;
    struct IRIns *prev;
} IRIns;

/* ----- Basic block ----- */

typedef struct IRBlock {
    char *label;
    IRIns *head;
    IRIns *tail;
    struct IRBlock *next;
} IRBlock;

/* ----- Function ----- */

typedef struct IRFunc {
    char *name;
    char **params;
    size_t param_count;
    IRBlock *blocks;
    IRIns *insns;      /* flat instruction list */
    struct IRFunc *next;
} IRFunc;

/* ----- Module ----- */

typedef struct IRModule {
    IRFunc *functions;
    char **strings;     /* string constants */
    size_t string_count;
} IRModule;

/* ----- Constructor/destructor ----- */

IRModule *ir_module_create(void);
void ir_module_free(IRModule *m);

IRFunc *ir_func_create(const char *name, char **params, size_t param_count);
void ir_func_free(IRFunc *f);

IRBlock *ir_block_create(const char *label);
void ir_block_free(IRBlock *b);

IRIns *ir_ins_create(IROpcode op, IROpnd dst, IROpnd src1, IROpnd src2,
                     int line, int col);

/* ----- Operand helpers ----- */

IROpnd ir_opnd_imm_int(int64_t v);
IROpnd ir_opnd_imm_float(double v);
IROpnd ir_opnd_imm_string(const char *v);
IROpnd ir_opnd_imm_bool(bool v);
IROpnd ir_opnd_imm_null(void);
IROpnd ir_opnd_var(const char *name);
IROpnd ir_opnd_temp(int idx);
IROpnd ir_opnd_label(int idx);
IROpnd ir_opnd_func(const char *name);
IROpnd ir_opnd_invalid(void);

/* ----- Operand cleanup ----- */

void ir_opnd_free(IROpnd *o);

/* ----- Module building ----- */

void ir_module_add_function(IRModule *m, IRFunc *f);
void ir_func_add_block(IRFunc *f, IRBlock *b);
void ir_block_append_insn(IRBlock *b, IRIns *ins);
void ir_func_append_insn(IRFunc *f, IRIns *ins);

/* ----- Lowering: AST -> IR ----- */

IRModule *ir_lower_from_ast(ASTNode *program);

/* ----- Validation ----- */

/* Validate IR module structure. Returns 0 on success, -1 on error. */
int ir_module_validate(IRModule *m);

/* ----- Printing (for debug/dump) ----- */

void ir_module_print(IRModule *m, FILE *out);

#endif
