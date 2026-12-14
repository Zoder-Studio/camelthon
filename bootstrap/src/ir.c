#include "ir.h"
#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ----- Operand helpers ----- */

IROpnd ir_opnd_imm_int(int64_t v) {
    IROpnd o; o.kind = IR_OP_IMM_INT; o.imm_int = v; return o;
}

IROpnd ir_opnd_imm_float(double v) {
    IROpnd o; o.kind = IR_OP_IMM_FLOAT; o.imm_float = v; return o;
}

IROpnd ir_opnd_imm_string(const char *v) {
    IROpnd o; o.kind = IR_OP_IMM_STRING;
    o.imm_string = strdup_safe(v ? v : ""); return o;
}

IROpnd ir_opnd_imm_bool(bool v) {
    IROpnd o; o.kind = IR_OP_IMM_BOOL; o.imm_bool = v; return o;
}

IROpnd ir_opnd_imm_null(void) {
    IROpnd o; o.kind = IR_OP_IMM_NULL; return o;
}

IROpnd ir_opnd_var(const char *name) {
    IROpnd o; o.kind = IR_OP_VAR;
    o.var_name = strdup_safe(name ? name : ""); return o;
}

IROpnd ir_opnd_temp(int idx) {
    IROpnd o; o.kind = IR_OP_TEMP; o.temp_idx = idx; return o;
}

IROpnd ir_opnd_label(int idx) {
    IROpnd o; o.kind = IR_OP_LABEL; o.label_idx = idx; return o;
}

IROpnd ir_opnd_func(const char *name) {
    IROpnd o; o.kind = IR_OP_FUNC;
    o.func_name = strdup_safe(name ? name : ""); return o;
}

IROpnd ir_opnd_invalid(void) {
    IROpnd o; o.kind = IR_OP_INVALID; return o;
}

/* ----- Operand cleanup ----- */

void ir_opnd_free(IROpnd *o) {
    if (!o) return;
    switch (o->kind) {
        case IR_OP_IMM_STRING: free(o->imm_string); break;
        case IR_OP_VAR: free(o->var_name); break;
        case IR_OP_FUNC: free(o->func_name); break;
        default: break;
    }
    o->kind = IR_OP_INVALID;
}

/* ----- Instruction ----- */

IRIns *ir_ins_create(IROpcode op, IROpnd dst, IROpnd src1, IROpnd src2,
                     int line, int col) {
    IRIns *ins = calloc(1, sizeof(IRIns));
    if (!ins) return NULL;
    ins->op = op;
    ins->dst = dst;
    ins->src1 = src1;
    ins->src2 = src2;
    ins->line = line;
    ins->col = col;
    ins->next = NULL;
    ins->prev = NULL;
    return ins;
}

static void ir_ins_free(IRIns *ins) {
    if (!ins) return;
    ir_opnd_free(&ins->dst);
    ir_opnd_free(&ins->src1);
    ir_opnd_free(&ins->src2);
    free(ins);
}

/* ----- Basic block ----- */

IRBlock *ir_block_create(const char *label) {
    IRBlock *b = calloc(1, sizeof(IRBlock));
    if (!b) return NULL;
    b->label = strdup_safe(label ? label : "");
    return b;
}

void ir_block_free(IRBlock *b) {
    if (!b) return;
    IRIns *ins = b->head;
    while (ins) {
        IRIns *next = ins->next;
        ir_ins_free(ins);
        ins = next;
    }
    free(b->label);
    free(b);
}

void ir_block_append_insn(IRBlock *b, IRIns *ins) {
    if (!b || !ins) return;
    if (!b->head) {
        b->head = ins;
        b->tail = ins;
    } else {
        b->tail->next = ins;
        ins->prev = b->tail;
        b->tail = ins;
    }
}

/* ----- Function ----- */

IRFunc *ir_func_create(const char *name, char **params, size_t param_count) {
    IRFunc *f = calloc(1, sizeof(IRFunc));
    if (!f) return NULL;
    f->name = strdup_safe(name ? name : "");
    f->param_count = param_count;
    if (param_count > 0) {
        f->params = malloc(sizeof(char *) * param_count);
        for (size_t i = 0; i < param_count; i++)
            f->params[i] = strdup_safe(params[i] ? params[i] : "");
    }
    return f;
}

void ir_func_free(IRFunc *f) {
    if (!f) return;
    free(f->name);
    for (size_t i = 0; i < f->param_count; i++) free(f->params[i]);
    free(f->params);
    IRBlock *b = f->blocks;
    while (b) {
        IRBlock *next = b->next;
        ir_block_free(b);
        b = next;
    }
    free(f);
}

void ir_func_add_block(IRFunc *f, IRBlock *b) {
    if (!f || !b) return;
    if (!f->blocks) {
        f->blocks = b;
    } else {
        IRBlock *cur = f->blocks;
        while (cur->next) cur = cur->next;
        cur->next = b;
    }
}

void ir_func_append_insn(IRFunc *f, IRIns *ins) {
    if (!f || !ins) return;
    if (!f->insns) {
        f->insns = ins;
    } else {
        IRIns *cur = f->insns;
        while (cur->next) cur = cur->next;
        cur->next = ins;
        ins->prev = cur;
    }
}

/* ----- Module ----- */

IRModule *ir_module_create(void) {
    IRModule *m = calloc(1, sizeof(IRModule));
    return m;
}

void ir_module_free(IRModule *m) {
    if (!m) return;
    IRFunc *f = m->functions;
    while (f) {
        IRFunc *next = f->next;
        ir_func_free(f);
        f = next;
    }
    for (size_t i = 0; i < m->string_count; i++) free(m->strings[i]);
    free(m->strings);
    free(m);
}

void ir_module_add_function(IRModule *m, IRFunc *f) {
    if (!m || !f) return;
    if (!m->functions) {
        m->functions = f;
    } else {
        IRFunc *cur = m->functions;
        while (cur->next) cur = cur->next;
        cur->next = f;
    }
}

/* ----- Lowering: AST -> IR ----- */

typedef struct {
    IRModule *module;
    IRFunc *current_func;
    IRBlock *current_block;
    int temp_counter;
    int label_counter;
    int string_counter;
} IRLower;

static IROpnd ir_lower_temp(IRLower *l) {
    return ir_opnd_temp(l->temp_counter++);
}

static int ir_lower_label(IRLower *l) {
    return l->label_counter++;
}

static IRBlock *ir_lower_new_block(IRLower *l, const char *prefix) {
    int idx = ir_lower_label(l);
    char name[64];
    snprintf(name, sizeof(name), "%s%d", prefix ? prefix : "L", idx);
    IRBlock *b = ir_block_create(name);
    ir_func_add_block(l->current_func, b);
    l->current_block = b;
    return b;
}

static void ir_lower_emit(IRLower *l, IROpcode op, IROpnd dst,
                          IROpnd src1, IROpnd src2, int line, int col) {
    IRIns *ins = ir_ins_create(op, dst, src1, src2, line, col);
    ir_func_append_insn(l->current_func, ins);
    /* Block structure reserved for future control flow. */
}

/* Lower an expression into an operand. Returns a temp or immediate. */
static IROpnd ir_lower_expr(IRLower *l, ASTNode *node);

static IROpnd ir_lower_literal(ASTNode *node) {
    switch (node->type) {
        case AST_LITERAL_INT:  return ir_opnd_imm_int(node->int_val);
        case AST_LITERAL_FLOAT: return ir_opnd_imm_float(node->float_val);
        case AST_LITERAL_STRING: return ir_opnd_imm_string(node->string_val);
        case AST_LITERAL_BOOL:  return ir_opnd_imm_bool(node->bool_val);
        case AST_LITERAL_NULL:  return ir_opnd_imm_null();
        default: return ir_opnd_invalid();
    }
}

static IROpnd ir_lower_expr(IRLower *l, ASTNode *node) {
    if (!node) return ir_opnd_invalid();

    switch (node->type) {
        case AST_LITERAL_INT:
        case AST_LITERAL_FLOAT:
        case AST_LITERAL_STRING:
        case AST_LITERAL_BOOL:
        case AST_LITERAL_NULL:
            return ir_lower_literal(node);

        case AST_VARIABLE:
            return ir_opnd_var(node->var_name);

        case AST_BINARY: {
            IROpnd left = ir_lower_expr(l, node->binary.left);
            IROpnd right = ir_lower_expr(l, node->binary.right);
            IROpnd dst = ir_lower_temp(l);
            IROpcode op;
            switch (node->binary.op) {
                case TOKEN_PLUS: op = IR_ADD; break;
                case TOKEN_MINUS: op = IR_SUB; break;
                case TOKEN_STAR: op = IR_MUL; break;
                case TOKEN_SLASH: op = IR_DIV; break;
                case TOKEN_PERCENT: op = IR_MOD; break;
                case TOKEN_EQ: op = IR_EQ; break;
                case TOKEN_NE: op = IR_NE; break;
                case TOKEN_LT: op = IR_LT; break;
                case TOKEN_LE: op = IR_LE; break;
                case TOKEN_GT: op = IR_GT; break;
                case TOKEN_GE: op = IR_GE; break;
                case TOKEN_AND: op = IR_AND; break;
                case TOKEN_OR: op = IR_OR; break;
                default: op = IR_INS_INVALID; break;
            }
            ir_lower_emit(l, op, dst, left, right,
                          node->line, node->col);
            return dst;
        }

        case AST_UNARY: {
            IROpnd operand = ir_lower_expr(l, node->unary.operand);
            IROpnd dst = ir_lower_temp(l);
            IROpcode op = (node->unary.op == TOKEN_MINUS) ? IR_NEG : IR_NOT;
            ir_lower_emit(l, op, dst, operand, ir_opnd_invalid(),
                          node->line, node->col);
            return dst;
        }

        case AST_CALL: {
            /* Emit params */
            for (size_t i = 0; i < node->call.args.count; i++) {
                IROpnd arg = ir_lower_expr(l, node->call.args.nodes[i]);
                ir_lower_emit(l, IR_PARAM, arg, ir_opnd_invalid(), ir_opnd_invalid(),
                              node->line, node->col);
            }
            IROpnd dst = ir_lower_temp(l);
            ir_lower_emit(l, IR_CALL, dst, ir_opnd_func(node->call.name),
                          ir_opnd_invalid(), node->line, node->col);
            return dst;
        }

        default:
            return ir_opnd_invalid();
    }
}

/* Lower a statement list */
static void ir_lower_stmts(IRLower *l, ASTNodeList *list) {
    for (size_t i = 0; i < list->count; i++) {
        ASTNode *s = list->nodes[i];
        switch (s->type) {
            case AST_VAR_DECL: {
                IROpnd val = ir_lower_expr(l, s->var_decl.initializer);
                IROpnd dst = ir_opnd_var(s->var_decl.name);
                ir_lower_emit(l, IR_MOVE, dst, val, ir_opnd_invalid(),
                              s->line, s->col);
                break;
            }
            case AST_ASSIGN: {
                IROpnd val = ir_lower_expr(l, s->assign.value);
                IROpnd dst = ir_opnd_var(s->assign.name);
                ir_lower_emit(l, IR_MOVE, dst, val, ir_opnd_invalid(),
                              s->line, s->col);
                break;
            }
            case AST_RETURN: {
                if (s->return_stmt.value) {
                    IROpnd val = ir_lower_expr(l, s->return_stmt.value);
                    ir_lower_emit(l, IR_RETURN, val, ir_opnd_invalid(),
                                  ir_opnd_invalid(), s->line, s->col);
                } else {
                    ir_lower_emit(l, IR_RETURN_VOID, ir_opnd_invalid(),
                                  ir_opnd_invalid(), ir_opnd_invalid(),
                                  s->line, s->col);
                }
                break;
            }
            case AST_IF: {
                /* TODO: full if lowering with jump_if_not */
                break;
            }
            case AST_WHILE:
            case AST_LOOP:
            case AST_EXPR_STMT:
            case AST_BUILTIN_PRINT:
            case AST_BUILTIN_PRINTML:
            case AST_BUILTIN_INPUT:
            case AST_BUILTIN_COMMAND:
            case AST_TRY_CATCH:
            default:
                break;
        }
    }
}

IRModule *ir_lower_from_ast(ASTNode *program) {
    IRModule *m = ir_module_create();
    IRLower l;
    memset(&l, 0, sizeof(l));
    l.module = m;
    l.temp_counter = 0;
    l.label_counter = 0;
    l.string_counter = 0;

    for (size_t i = 0; i < program->program.stmts.count; i++) {
        ASTNode *s = program->program.stmts.nodes[i];
        if (s->type == AST_FUNC_DECL) {
            IRFunc *f = ir_func_create(s->func_decl.name,
                                       s->func_decl.params,
                                       s->func_decl.param_count);
            l.current_func = f;
            IRBlock *entry = ir_block_create("entry");
            ir_func_add_block(f, entry);
            l.current_block = entry;
            ir_lower_stmts(&l, &s->func_decl.body);
            ir_module_add_function(m, f);
            l.current_func = NULL;
            l.current_block = NULL;
        }
    }
    return m;
}

/* ----- Validation ----- */

int ir_module_validate(IRModule *m) {
    if (!m) return -1;
    int errors = 0;
    for (IRFunc *f = m->functions; f; f = f->next) {
        if (!f->name) { errors++; continue; }
        for (IRIns *ins = f->insns; ins; ins = ins->next) {
            switch (ins->op) {
                case IR_CALL:
                    if (ins->dst.kind == IR_OP_INVALID) { errors++; }
                    break;
                case IR_RETURN:
                    if (ins->src1.kind == IR_OP_INVALID) { errors++; }
                    break;
                default: break;
            }
        }
    }
    return errors > 0 ? -1 : 0;
}

/* ----- Printing ----- */

static void ir_opnd_print(IROpnd *o, FILE *out) {
    switch (o->kind) {
        case IR_OP_IMM_INT: fprintf(out, "%lld", (long long)o->imm_int); break;
        case IR_OP_IMM_FLOAT: fprintf(out, "%g", o->imm_float); break;
        case IR_OP_IMM_STRING: fprintf(out, "\"%s\"", o->imm_string); break;
        case IR_OP_IMM_BOOL: fprintf(out, "%s", o->imm_bool ? "true" : "false"); break;
        case IR_OP_IMM_NULL: fprintf(out, "null"); break;
        case IR_OP_VAR: fprintf(out, "%s", o->var_name); break;
        case IR_OP_TEMP: fprintf(out, "t%d", o->temp_idx); break;
        case IR_OP_LABEL: fprintf(out, "L%d", o->label_idx); break;
        case IR_OP_FUNC: fprintf(out, "@%s", o->func_name); break;
        default: fprintf(out, "<invalid>"); break;
    }
}

static const char *ir_opcode_name(IROpcode op) {
    switch (op) {
        case IR_MOVE: return "move";
        case IR_LOAD_CONST: return "load_const";
        case IR_ADD: return "add";
        case IR_SUB: return "sub";
        case IR_MUL: return "mul";
        case IR_DIV: return "div";
        case IR_MOD: return "mod";
        case IR_NEG: return "neg";
        case IR_EQ: return "eq";
        case IR_NE: return "ne";
        case IR_LT: return "lt";
        case IR_LE: return "le";
        case IR_GT: return "gt";
        case IR_GE: return "ge";
        case IR_AND: return "and";
        case IR_OR: return "or";
        case IR_NOT: return "not";
        case IR_INDEX: return "index";
        case IR_STORE_INDEX: return "store_index";
        case IR_LABEL: return "label";
        case IR_JUMP: return "jump";
        case IR_JUMP_IF: return "jump_if";
        case IR_JUMP_IF_NOT: return "jump_if_not";
        case IR_CALL: return "call";
        case IR_PARAM: return "param";
        case IR_RETURN: return "return";
        case IR_RETURN_VOID: return "return_void";
        default: return "invalid";
    }
}

void ir_module_print(IRModule *m, FILE *out) {
    for (IRFunc *f = m->functions; f; f = f->next) {
        fprintf(out, "function %s(", f->name);
        for (size_t i = 0; i < f->param_count; i++) {
            if (i > 0) fprintf(out, ", ");
            fprintf(out, "%s", f->params[i]);
        }
        fprintf(out, ") {\n");
        for (IRIns *ins = f->insns; ins; ins = ins->next) {
            fprintf(out, "    ");
            if (ins->dst.kind != IR_OP_INVALID) {
                ir_opnd_print(&ins->dst, out);
                fprintf(out, " = ");
            }
            fprintf(out, "%s", ir_opcode_name(ins->op));
            if (ins->src1.kind != IR_OP_INVALID) {
                fprintf(out, " ");
                ir_opnd_print(&ins->src1, out);
            }
            if (ins->src2.kind != IR_OP_INVALID) {
                fprintf(out, ", ");
                ir_opnd_print(&ins->src2, out);
            }
            fprintf(out, "\n");
        }
        fprintf(out, "}\n\n");
    }
}
