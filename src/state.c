#include "state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool flag_get(const Flags *f, const char *name)
{
    for (int i = 0; i < f->count; i++)
        if (!strcmp(f->names[i], name)) return f->values[i];
    return false;
}

void flag_set(Flags *f, const char *name, bool value)
{
    for (int i = 0; i < f->count; i++)
        if (!strcmp(f->names[i], name)) { f->values[i] = value; return; }
    if (f->count >= MAX_FLAGS) { TraceLog(LOG_WARNING, "STATE: flag table full, dropping '%s'", name); return; }
    snprintf(f->names[f->count], MAX_IDENT, "%s", name);
    f->values[f->count++] = value;
}

int var_get(const Vars *v, const char *name)
{
    for (int i = 0; i < v->count; i++)
        if (!strcmp(v->names[i], name)) return v->values[i];
    return 0;
}

void var_set(Vars *v, const char *name, int value)
{
    for (int i = 0; i < v->count; i++)
        if (!strcmp(v->names[i], name)) { v->values[i] = value; return; }
    if (v->count >= MAX_VARS) { TraceLog(LOG_WARNING, "STATE: variable table full, dropping '%s'", name); return; }
    snprintf(v->names[v->count], MAX_IDENT, "%s", name);
    v->values[v->count++] = value;
}

int inv_count(const Inventory *inv, const char *id)
{
    for (int i = 0; i < inv->count; i++)
        if (!strcmp(inv->slots[i].id, id)) return inv->slots[i].count;
    return 0;
}

void inv_add(Inventory *inv, const char *id, int n)
{
    for (int i = 0; i < inv->count; i++) {
        if (strcmp(inv->slots[i].id, id)) continue;
        inv->slots[i].count += n;
        if (inv->slots[i].count <= 0) {
            memmove(&inv->slots[i], &inv->slots[i + 1], sizeof inv->slots[0] * (size_t)(inv->count - i - 1));
            inv->count--;
        }
        return;
    }
    if (n <= 0) return;
    if (inv->count >= MAX_INV) { TraceLog(LOG_WARNING, "STATE: inventory full, dropping '%s'", id); return; }
    snprintf(inv->slots[inv->count].id, MAX_IDENT, "%s", id);
    inv->slots[inv->count++].count = n;
}

/* ------------------------------------------------------------------ */
/* Conditions                                                         */
/* ------------------------------------------------------------------ */

static bool parse_op(const char *s, CompareOp *op)
{
    static const char *ops[] = { "==", "!=", "<", "<=", ">", ">=" };
    for (int i = 0; i < 6; i++)
        if (!strcmp(s, ops[i])) { *op = (CompareOp)i; return true; }
    if (!strcmp(s, "=")) { *op = OP_EQ; return true; }
    return false;
}

static bool parse_int(const char *s, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end) return false;
    *out = (int)v;
    return true;
}

bool condition_parse(const char *text, Condition *out, char *err, int errSize)
{
    char a[MAX_IDENT] = "", b[MAX_IDENT] = "", c[MAX_IDENT] = "", d[MAX_IDENT] = "", extra[8] = "";
    int n = sscanf(text, "%31s %31s %31s %31s %7s", a, b, c, d, extra);
    memset(out, 0, sizeof *out);

    if (n == 1) {
        out->kind = COND_FLAG;
        snprintf(out->name, sizeof out->name, "%s", a);
        return true;
    }
    if (!strcmp(a, "quest") && (n == 3 || n == 4)) {
        out->kind = COND_VAR;
        snprintf(out->name, sizeof out->name, "quest_%s", b);
        if (n == 3 && !strcmp(c, "started")) { out->op = OP_GE; out->value = 1; return true; }
        if (n == 3 && !strcmp(c, "done")) { out->op = OP_GE; out->value = 1000; return true; }
        if (n == 4) {
            if (!parse_op(c, &out->op)) { snprintf(err, (size_t)errSize, "unknown operator '%s'", c); return false; }
            if (!parse_int(d, &out->value)) { snprintf(err, (size_t)errSize, "bad stage number '%s'", d); return false; }
            return true;
        }
        snprintf(err, (size_t)errSize, "use: quest <id> started | done | >= <stage>");
        return false;
    }
    if (!strcmp(a, "leaving") && n == 2) {
        out->kind = COND_LEAVING;
        snprintf(out->name, sizeof out->name, "%s", b);
        return true;
    }
    if (!strcmp(a, "facing") && n == 2) {
        out->kind = COND_FACING;
        snprintf(out->name, sizeof out->name, "%s", b);
        return true;
    }
    if (!strcmp(a, "has") && (n == 2 || n == 3)) {
        out->kind = COND_ITEM;
        snprintf(out->name, sizeof out->name, "%s", b);
        out->op = OP_GE;
        out->value = 1;
        if (n == 3 && !parse_int(c, &out->value)) { snprintf(err, (size_t)errSize, "bad count '%s'", c); return false; }
        return true;
    }
    if (!strcmp(a, "item") && n == 4) {
        out->kind = COND_ITEM;
        snprintf(out->name, sizeof out->name, "%s", b);
        if (!parse_op(c, &out->op)) { snprintf(err, (size_t)errSize, "unknown operator '%s'", c); return false; }
        if (!parse_int(d, &out->value)) { snprintf(err, (size_t)errSize, "bad number '%s'", d); return false; }
        return true;
    }
    if (n == 3) {
        out->kind = COND_VAR;
        snprintf(out->name, sizeof out->name, "%s", a);
        if (!parse_op(b, &out->op)) { snprintf(err, (size_t)errSize, "unknown operator '%s'", b); return false; }
        if (!parse_int(c, &out->value)) { snprintf(err, (size_t)errSize, "bad number '%s'", c); return false; }
        return true;
    }
    snprintf(err, (size_t)errSize, "can't parse condition '%s'", text);
    return false;
}

bool condition_eval(const Condition *c, const Flags *f, const Vars *v, const Inventory *inv)
{
    if (c->kind == COND_FLAG) return flag_get(f, c->name);
    if (c->kind == COND_FACING || c->kind == COND_LEAVING) return false;
    int lhs = c->kind == COND_VAR ? var_get(v, c->name) : inv_count(inv, c->name);
    switch (c->op) {
    case OP_EQ: return lhs == c->value;
    case OP_NE: return lhs != c->value;
    case OP_LT: return lhs < c->value;
    case OP_LE: return lhs <= c->value;
    case OP_GT: return lhs > c->value;
    case OP_GE: return lhs >= c->value;
    }
    return false;
}
