#ifndef STATE_H
#define STATE_H

#include "engine.h"

#define MAX_FLAGS 128
#define MAX_VARS  128
#define MAX_INV   64

/* Global switches: set/clear, tested with `if <flag>`. */
typedef struct {
    char names[MAX_FLAGS][MAX_IDENT];
    bool values[MAX_FLAGS];
    int count;
} Flags;

/* Integer variables: `var gold += 10`, tested with `if gold >= 10`. Unset = 0. */
typedef struct {
    char names[MAX_VARS][MAX_IDENT];
    int values[MAX_VARS];
    int count;
} Vars;

typedef struct {
    char id[MAX_IDENT];
    int count;
} InvSlot;

/* Items the player holds, in the order they were first obtained. */
typedef struct {
    InvSlot slots[MAX_INV];
    int count;
} Inventory;

bool flag_get(const Flags *f, const char *name);
void flag_set(Flags *f, const char *name, bool value);

int var_get(const Vars *v, const char *name);
void var_set(Vars *v, const char *name, int value);

int inv_count(const Inventory *inv, const char *id);
/* Adds (n > 0) or removes (n < 0) items; slots that reach 0 are removed. */
void inv_add(Inventory *inv, const char *id, int n);

typedef enum { COND_FLAG, COND_VAR, COND_ITEM, COND_FACING, COND_LEAVING } CondKind;
typedef enum { OP_EQ, OP_NE, OP_LT, OP_LE, OP_GT, OP_GE } CompareOp;

typedef struct {
    CondKind kind;
    char name[MAX_IDENT];
    CompareOp op;
    int value;
} Condition;

/* Parses: "<flag>", "<var> <op> <n>", "has <item> [n]", "item <item> <op> <n>", "facing <event>",
 * "leaving <map>", "quest <id> started|done|<op> <stage>". */
bool condition_parse(const char *text, Condition *out, char *err, int errSize);
/* COND_FACING / COND_LEAVING need the world; use game_condition() for them (this returns false). */
bool condition_eval(const Condition *c, const Flags *f, const Vars *v, const Inventory *inv);

#endif
