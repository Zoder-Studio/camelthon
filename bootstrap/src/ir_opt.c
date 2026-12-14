#include "ir_opt.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ========================================================================
 * Helper: operand equality
 * ======================================================================== */

static bool ir_opnd_equal(const IROpnd *a, const IROpnd *b) {
    if (!a || !b) return false;
    if (a->kind != b->kind) return false;
    switch (a->kind) {
        case IR_OP_IMM_INT: return a->imm_int == b->imm_int;
        case IR_OP_IMM_FLOAT: return a->imm_float == b->imm_float;
        case IR_OP_IMM_STRING: return strcmp(a->imm_string, b->imm_string) == 0;
        case IR_OP_IMM_BOOL: return a->imm_bool == b->imm_bool;
        case IR_OP_IMM_NULL: return true;
        case IR_OP_VAR: return strcmp(a->var_name, b->var_name) == 0;
        case IR_OP_TEMP: return a->temp_idx == b->temp_idx;
        case IR_OP_LABEL: return a->label_idx == b->label_idx;
        case IR_OP_FUNC: return strcmp(a->func_name, b->func_name) == 0;
        default: return false;
    }
}

/* ========================================================================
 * Constant folding
 * ======================================================================== */

static bool ir_is_imm_int(const IROpnd *o, int64_t *out) {
    if (o && o->kind == IR_OP_IMM_INT) { *out = o->imm_int; return true; }
    return false;
}

static bool ir_is_imm_float(const IROpnd *o, double *out) {
    if (o && o->kind == IR_OP_IMM_FLOAT) { *out = o->imm_float; return true; }
    return false;
}

static bool ir_is_imm_bool(const IROpnd *o, bool *out) {
    if (o && o->kind == IR_OP_IMM_BOOL) { *out = o->imm_bool; return true; }
    return false;
}

static int ir_opt_fold_insn(IRIns *ins) {
    int64_t a, b;
    double fa, fb;
    bool ba, bb;

    switch (ins->op) {
        case IR_ADD:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_int(a + b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            if (ir_is_imm_float(&ins->src1, &fa) && ir_is_imm_float(&ins->src2, &fb)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_float(fa + fb);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_SUB:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_int(a - b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_MUL:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_int(a * b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_DIV:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b) && b != 0) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_int(a / b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_MOD:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b) && b != 0) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_int(a % b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_NEG:
            if (ir_is_imm_int(&ins->src1, &a)) {
                ir_opnd_free(&ins->src1);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_int(-a);
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_EQ:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(a == b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_NE:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(a != b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_LT:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(a < b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_GT:
            if (ir_is_imm_int(&ins->src1, &a) && ir_is_imm_int(&ins->src2, &b)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(a > b);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_AND:
            if (ir_is_imm_bool(&ins->src1, &ba) && ir_is_imm_bool(&ins->src2, &bb)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(ba && bb);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_OR:
            if (ir_is_imm_bool(&ins->src1, &ba) && ir_is_imm_bool(&ins->src2, &bb)) {
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(ba || bb);
                ins->src1 = ir_opnd_invalid();
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        case IR_NOT:
            if (ir_is_imm_bool(&ins->src1, &ba)) {
                ir_opnd_free(&ins->src1);
                ins->op = IR_LOAD_CONST;
                ins->dst = ir_opnd_imm_bool(!ba);
                ins->src2 = ir_opnd_invalid();
                return 1;
            }
            break;
        default:
            break;
    }
    return 0;
}

int ir_opt_constant_folding(IRModule *m) {
    int count = 0;
    for (IRFunc *f = m->functions; f; f = f->next) {
        IRIns *ins = f->insns;
        while (ins) {
            IRIns *next = ins->next;
            count += ir_opt_fold_insn(ins);
            ins = next;
        }
    }
    return count;
}

/* ========================================================================
 * Constant propagation
 * ======================================================================== */

typedef struct {
    char *name;
    IROpnd value;
    bool known;
} ConstEntry;

static ConstEntry *const_table_find(ConstEntry *table, size_t count,
                                    const char *name) {
    for (size_t i = 0; i < count; i++) {
        if (strcmp(table[i].name, name) == 0) return &table[i];
    }
    return NULL;
}

int ir_opt_constant_propagation(IRModule *m) {
    int count = 0;
    for (IRFunc *f = m->functions; f; f = f->next) {
        /* Build constant table: variable -> known constant */
        size_t cap = 16, nconst = 0;
        ConstEntry *table = malloc(sizeof(ConstEntry) * cap);

        IRIns *ins = f->insns;
        while (ins) {
            IRIns *next = ins->next;

            /* Track MOVE dst = const */
            if (ins->op == IR_MOVE &&
                ins->dst.kind == IR_OP_VAR &&
                (ins->src1.kind == IR_OP_IMM_INT ||
                 ins->src1.kind == IR_OP_IMM_FLOAT ||
                 ins->src1.kind == IR_OP_IMM_BOOL ||
                 ins->src1.kind == IR_OP_IMM_NULL ||
                 ins->src1.kind == IR_OP_IMM_STRING)) {
                ConstEntry *e = const_table_find(table, nconst, ins->dst.var_name);
                if (e) {
                    ir_opnd_free(&e->value);
                    e->value = ins->src1;
                    ins->src1 = ir_opnd_invalid();
                    e->known = true;
                } else {
                    if (nconst + 1 > cap) {
                        cap *= 2;
                        table = realloc(table, sizeof(ConstEntry) * cap);
                    }
                    table[nconst].name = strdup_safe(ins->dst.var_name);
                    table[nconst].value = ins->src1;
                    ins->src1 = ir_opnd_invalid();
                    table[nconst].known = true;
                    nconst++;
                }
            }

            /* Replace uses of known constants in src1/src2 */
            if (ins->src1.kind == IR_OP_VAR) {
                ConstEntry *e = const_table_find(table, nconst, ins->src1.var_name);
                if (e && e->known) {
                    ir_opnd_free(&ins->src1);
                    ins->src1 = e->value;
                    /* Deep copy: we need to keep e->value valid too */
                    /* For simplicity, duplicate */
                    switch (e->value.kind) {
                        case IR_OP_IMM_INT:
                            ins->src1 = ir_opnd_imm_int(e->value.imm_int); break;
                        case IR_OP_IMM_FLOAT:
                            ins->src1 = ir_opnd_imm_float(e->value.imm_float); break;
                        case IR_OP_IMM_BOOL:
                            ins->src1 = ir_opnd_imm_bool(e->value.imm_bool); break;
                        case IR_OP_IMM_NULL:
                            ins->src1 = ir_opnd_imm_null(); break;
                        case IR_OP_IMM_STRING:
                            ins->src1 = ir_opnd_imm_string(e->value.imm_string); break;
                        default: break;
                    }
                    count++;
                }
            }
            if (ins->src2.kind == IR_OP_VAR) {
                ConstEntry *e = const_table_find(table, nconst, ins->src2.var_name);
                if (e && e->known) {
                    ir_opnd_free(&ins->src2);
                    switch (e->value.kind) {
                        case IR_OP_IMM_INT:
                            ins->src2 = ir_opnd_imm_int(e->value.imm_int); break;
                        case IR_OP_IMM_FLOAT:
                            ins->src2 = ir_opnd_imm_float(e->value.imm_float); break;
                        case IR_OP_IMM_BOOL:
                            ins->src2 = ir_opnd_imm_bool(e->value.imm_bool); break;
                        case IR_OP_IMM_NULL:
                            ins->src2 = ir_opnd_imm_null(); break;
                        case IR_OP_IMM_STRING:
                            ins->src2 = ir_opnd_imm_string(e->value.imm_string); break;
                        default: break;
                    }
                    count++;
                }
            }

            /* A non-const assignment to a variable invalidates its constness */
            if (ins->op == IR_MOVE && ins->dst.kind == IR_OP_VAR) {
                ConstEntry *e = const_table_find(table, nconst, ins->dst.var_name);
                if (e) e->known = false;
            }
            /* Calls and returns may clobber everything - be conservative */
            if (ins->op == IR_CALL || ins->op == IR_RETURN) {
                for (size_t i = 0; i < nconst; i++) table[i].known = false;
            }

            ins = next;
        }

        for (size_t i = 0; i < nconst; i++) {
            free(table[i].name);
            ir_opnd_free(&table[i].value);
        }
        free(table);
    }
    return count;
}

/* ========================================================================
 * Dead code elimination
 * ======================================================================== */

/* Returns true if an instruction's result is used later in the function */
static bool ir_result_used_later(IRIns *start, const IROpnd *result) {
    if (result->kind == IR_OP_INVALID || result->kind == IR_OP_IMM_INT ||
        result->kind == IR_OP_IMM_FLOAT || result->kind == IR_OP_IMM_STRING ||
        result->kind == IR_OP_IMM_BOOL || result->kind == IR_OP_IMM_NULL)
        return false;

    for (IRIns *ins = start; ins; ins = ins->next) {
        if (ir_opnd_equal(&ins->src1, result) || ir_opnd_equal(&ins->src2, result))
            return true;
        /* CALL writes to dst, not a use */
    }
    return false;
}

int ir_opt_dead_code_elimination(IRModule *m) {
    int count = 0;
    for (IRFunc *f = m->functions; f; f = f->next) {
        IRIns *ins = f->insns;
        while (ins) {
            IRIns *next = ins->next;
            bool is_def = (ins->op == IR_MOVE || ins->op == IR_LOAD_CONST ||
                           ins->op == IR_ADD || ins->op == IR_SUB ||
                           ins->op == IR_MUL || ins->op == IR_DIV ||
                           ins->op == IR_MOD || ins->op == IR_NEG ||
                           ins->op == IR_EQ || ins->op == IR_NE ||
                           ins->op == IR_LT || ins->op == IR_LE ||
                           ins->op == IR_GT || ins->op == IR_GE ||
                           ins->op == IR_AND || ins->op == IR_OR ||
                           ins->op == IR_NOT || ins->op == IR_CALL);

            if (is_def && ins->dst.kind != IR_OP_INVALID &&
                !ir_result_used_later(next, &ins->dst)) {
                /* Dead instruction: remove it */
                ir_opnd_free(&ins->dst);
                ir_opnd_free(&ins->src1);
                ir_opnd_free(&ins->src2);
                if (ins->prev) ins->prev->next = ins->next;
                else f->insns = ins->next;
                if (ins->next) ins->next->prev = ins->prev;
                free(ins);
                count++;
            }
            ins = next;
        }
    }
    return count;
}

/* ========================================================================
 * Common subexpression elimination
 * ======================================================================== */

/* Returns true if an opcode is pure (no side effects, deterministic) */
static bool ir_op_is_pure(IROpcode op) {
    switch (op) {
        case IR_ADD: case IR_SUB: case IR_MUL: case IR_DIV: case IR_MOD:
        case IR_NEG: case IR_EQ: case IR_NE: case IR_LT: case IR_LE:
        case IR_GT: case IR_GE: case IR_AND: case IR_OR: case IR_NOT:
        case IR_LOAD_CONST: return true;
        default: return false;
    }
}

int ir_opt_common_subexpression_elimination(IRModule *m) {
    int count = 0;
    for (IRFunc *f = m->functions; f; f = f->next) {
        IRIns *ins = f->insns;
        while (ins) {
            IRIns *next = ins->next;
            if (ir_op_is_pure(ins->op) && ins->dst.kind != IR_OP_INVALID) {
                /* Search previous instructions for the same computation */
                for (IRIns *prev = f->insns; prev != ins; prev = prev->next) {
                    if (!ir_op_is_pure(prev->op)) continue;
                    if (prev->op != ins->op) continue;
                    if (!ir_opnd_equal(&prev->dst, &ins->dst)) continue;
                    if (!ir_opnd_equal(&prev->src1, &ins->src1)) continue;
                    if (!ir_opnd_equal(&prev->src2, &ins->src2)) continue;
                    /* Found a duplicate: replace ins with MOVE from prev->dst */
                    ir_opnd_free(&ins->src1);
                    ir_opnd_free(&ins->src2);
                    ins->op = IR_MOVE;
                    ins->src1 = prev->dst;
                    /* Deep copy prev->dst */
                    switch (prev->dst.kind) {
                        case IR_OP_IMM_INT:
                            ins->src1 = ir_opnd_imm_int(prev->dst.imm_int); break;
                        case IR_OP_IMM_FLOAT:
                            ins->src1 = ir_opnd_imm_float(prev->dst.imm_float); break;
                        case IR_OP_IMM_BOOL:
                            ins->src1 = ir_opnd_imm_bool(prev->dst.imm_bool); break;
                        case IR_OP_IMM_NULL:
                            ins->src1 = ir_opnd_imm_null(); break;
                        case IR_OP_IMM_STRING:
                            ins->src1 = ir_opnd_imm_string(prev->dst.imm_string); break;
                        case IR_OP_VAR:
                            ins->src1 = ir_opnd_var(prev->dst.var_name); break;
                        case IR_OP_TEMP:
                            ins->src1 = ir_opnd_temp(prev->dst.temp_idx); break;
                        default: break;
                    }
                    ins->src2 = ir_opnd_invalid();
                    count++;
                    break;
                }
            }
            ins = next;
        }
    }
    return count;
}

/* ========================================================================
 * Main optimization driver
 * ======================================================================== */

int ir_optimize(IRModule *m) {
    if (!m) return 0;
    int total = 0;
    int changed = 1;
    int rounds = 0;

    /* Run passes to fixpoint (max 10 rounds) */
    while (changed && rounds < 10) {
        changed = 0;
        int c = ir_opt_constant_folding(m);
        if (c > 0) changed = 1;
        total += c;

        c = ir_opt_constant_propagation(m);
        if (c > 0) changed = 1;
        total += c;

        c = ir_opt_common_subexpression_elimination(m);
        if (c > 0) changed = 1;
        total += c;

        c = ir_opt_dead_code_elimination(m);
        if (c > 0) changed = 1;
        total += c;

        rounds++;
    }
    return total;
}
