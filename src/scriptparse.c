#include "scriptparse.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Command *script_add_command(Event *e, ParseCtx *ctx, CommandType type)
{
    if (e->cmdCount >= MAX_CMDS) { PARSE_WARN(ctx, "event '%s' has too many commands", e->name); return NULL; }
    Command *c = &e->cmds[e->cmdCount++];
    memset(c, 0, sizeof *c);
    c->type = type;
    c->jump = -1;
    return c;
}

static bool block_push(BlockStack *b, ParseCtx *ctx, BlockKind kind, int index)
{
    if (b->depth >= 16) { PARSE_WARN(ctx, "blocks nested too deeply"); return false; }
    b->kind[b->depth] = kind;
    b->index[b->depth++] = index;
    return true;
}

static bool block_top(const BlockStack *b, BlockKind kind)
{
    return b->depth > 0 && b->kind[b->depth - 1] == kind;
}

void script_parse_condition(Condition *out, bool *has, ParseCtx *ctx, const char *text)
{
    char err[128];
    if (condition_parse(text, out, err, sizeof err)) *has = true;
    else PARSE_WARN(ctx, "%s", err);
}

bool script_parse_command(Event *e, BlockStack *blocks, ParseCtx *ctx, const char *kw, char *rest)
{
    Command *c;
    bool ok = false;

    if (!strcmp(kw, "say")) {
        if ((c = script_add_command(e, ctx, CMD_SAY))) str_copy(c->text, rest, sizeof c->text);
    } else if (!strcmp(kw, "name")) {
        if ((c = script_add_command(e, ctx, CMD_NAME))) str_copy(c->text, rest, sizeof c->text);
    } else if (!strcmp(kw, "set") || !strcmp(kw, "clear")) {
        if ((c = script_add_command(e, ctx, kw[0] == 's' ? CMD_SET : CMD_CLEAR))) str_copy(c->text, rest, sizeof c->text);
    } else if (!strcmp(kw, "if") || !strcmp(kw, "ifnot")) {
        if ((c = script_add_command(e, ctx, kw[2] ? CMD_IFNOT : CMD_IF))) {
            script_parse_condition(&c->cond, &ok, ctx, rest);
            block_push(blocks, ctx, BLOCK_IF, e->cmdCount - 1);
        }
    } else if (!strcmp(kw, "else")) {
        if (!block_top(blocks, BLOCK_IF)) { PARSE_WARN(ctx, "else without if"); return true; }
        if ((c = script_add_command(e, ctx, CMD_ELSE))) {
            int ifIdx = blocks->index[blocks->depth - 1];
            e->cmds[ifIdx].jump = e->cmdCount;                /* false branch starts after else */
            blocks->index[blocks->depth - 1] = e->cmdCount - 1; /* else jumps to endif */
        }
    } else if (!strcmp(kw, "endif")) {
        if (!block_top(blocks, BLOCK_IF)) { PARSE_WARN(ctx, "endif without matching if"); return true; }
        if (script_add_command(e, ctx, CMD_ENDIF)) {
            int idx = blocks->index[--blocks->depth];
            e->cmds[idx].jump = e->cmdCount - 1;
        }
    } else if (!strcmp(kw, "choice")) {
        if ((c = script_add_command(e, ctx, CMD_CHOICE))) {
            c->cancellable = !strcmp(rest, "cancel");
            if (*rest && !c->cancellable) PARSE_WARN(ctx, "usage: choice [cancel]");
            block_push(blocks, ctx, BLOCK_CHOICE, e->cmdCount - 1);
        }
    } else if (!strcmp(kw, "option")) {
        if (!block_top(blocks, BLOCK_CHOICE)) { PARSE_WARN(ctx, "option outside a choice (or an if is still open)"); return true; }
        Command *choice = &e->cmds[blocks->index[blocks->depth - 1]];
        if (choice->optionCount >= MAX_CHOICES) { PARSE_WARN(ctx, "more than %d options", MAX_CHOICES); return true; }
        if ((c = script_add_command(e, ctx, CMD_OPTION))) {
            str_copy(c->text, rest, sizeof c->text);
            choice->options[choice->optionCount++] = e->cmdCount - 1;
        }
    } else if (!strcmp(kw, "endchoice")) {
        if (!block_top(blocks, BLOCK_CHOICE)) { PARSE_WARN(ctx, "endchoice without matching choice"); return true; }
        if (script_add_command(e, ctx, CMD_ENDCHOICE)) {
            Command *choice = &e->cmds[blocks->index[--blocks->depth]];
            if (choice->optionCount == 0) PARSE_WARN(ctx, "choice has no options");
            /* Reaching the next option means the previous option's body is done. */
            for (int i = 0; i < choice->optionCount; i++) e->cmds[choice->options[i]].jump = e->cmdCount - 1;
        }
    } else if (!strcmp(kw, "var")) {
        if ((c = script_add_command(e, ctx, CMD_VAR))) {
            char op[4] = "";
            if (sscanf(rest, "%31s %3s %d", c->target, op, &c->value) != 3 ||
                (strcmp(op, "=") && strcmp(op, "+=") && strcmp(op, "-="))) {
                PARSE_WARN(ctx, "usage: var <name> = | += | -= <number>");
                e->cmdCount--;
            } else {
                c->varOp = op[0];
            }
        }
    } else if (!strcmp(kw, "give") || !strcmp(kw, "take")) {
        if ((c = script_add_command(e, ctx, kw[0] == 'g' ? CMD_GIVE : CMD_TAKE))) {
            c->value = 1;
            if (sscanf(rest, "%31s %d", c->target, &c->value) < 1) {
                PARSE_WARN(ctx, "usage: %s <item> [count]", kw);
                e->cmdCount--;
            }
        }
    } else if (!strcmp(kw, "warp")) {
        if ((c = script_add_command(e, ctx, CMD_WARP))) {
            char dir[16] = "";
            if (sscanf(rest, "%31s %d %d %15s", c->text, &c->x, &c->y, dir) < 3)
                PARSE_WARN(ctx, "usage: warp <map> <x> <y> [dir]");
            c->dir = dir_parse(dir, DIR_DOWN);
        }
    } else if (!strcmp(kw, "wait")) {
        if ((c = script_add_command(e, ctx, CMD_WAIT))) c->seconds = (float)atof(rest);
    } else if (!strcmp(kw, "move") || !strcmp(kw, "move_nowait")) {
        if ((c = script_add_command(e, ctx, kw[4] ? CMD_MOVE_NOWAIT : CMD_MOVE))) {
            char *route = str_split_word(rest, c->target, sizeof c->target);
            str_copy(c->text, route, sizeof c->text);
            Route tmp;
            char err[128];
            if (!c->target[0]) PARSE_WARN(ctx, "usage: %s <self|player|event> <route>", kw);
            else if (!route_parse(c->text, &tmp, err, sizeof err)) PARSE_WARN(ctx, "%s: %s", kw, err);
        }
    } else if (!strcmp(kw, "portrait")) {
        /* portrait <character> [expression]   or   portrait -  /  portrait none */
        if ((c = script_add_command(e, ctx, CMD_PORTRAIT))) {
            char extra[8] = "";
            int n = sscanf(rest, "%31s %191s %7s", c->target, c->text, extra);
            if (n < 1 || n > 2) PARSE_WARN(ctx, "usage: portrait <character> [expression]   (or: portrait -)");
            if (!strcmp(c->target, "none")) str_copy(c->target, "-", sizeof c->target);
        }
    } else if (!strcmp(kw, "quest")) {
        /* quest start <id> [quiet] | quest stage <id> <n> [quiet] | quest done <id> [quiet] */
        if ((c = script_add_command(e, ctx, CMD_QUEST))) {
            char op[16] = "", w3[16] = "", w4[16] = "";
            int n = sscanf(rest, "%15s %31s %15s %15s", op, c->target, w3, w4);
            c->varOp = !strcmp(op, "start") ? 's' : !strcmp(op, "stage") ? 'g' : !strcmp(op, "done") ? 'd' : 0;
            const char *quiet = c->varOp == 'g' ? w4 : w3;
            c->cancellable = !strcmp(quiet, "quiet");     /* reused as "no popup" */
            if (c->varOp == 'g') {
                char *end;
                c->value = (int)strtol(w3, &end, 10);
                if (n < 3 || *end || c->value < 1) PARSE_WARN(ctx, "usage: quest stage <id> <number>");
            }
            if (!c->varOp || n < 2) PARSE_WARN(ctx, "usage: quest start|stage|done <id> ...");
            else if (quiet[0] && !c->cancellable) PARSE_WARN(ctx, "unexpected '%s' (did you mean 'quiet'?)", quiet);
        }
    } else if (!strcmp(kw, "music")) {
        /* music <track> [fade seconds]  |  music stop [fade seconds] */
        if ((c = script_add_command(e, ctx, CMD_MUSIC))) {
            char fade[16] = "";
            c->seconds = 1.0f;
            if (sscanf(rest, "%31s %15s", c->target, fade) < 1) PARSE_WARN(ctx, "usage: music <track> [fade seconds]   or   music stop");
            if (!strcmp(c->target, "none")) str_copy(c->target, "stop", sizeof c->target);
            if (fade[0]) {
                char *end;
                c->seconds = strtof(fade, &end);
                if (*end || c->seconds < 0) PARSE_WARN(ctx, "fade must be a number of seconds");
            }
        }
    } else if (!strcmp(kw, "sound")) {
        if ((c = script_add_command(e, ctx, CMD_SOUND))) {
            if (sscanf(rest, "%31s", c->target) < 1) PARSE_WARN(ctx, "usage: sound <name>");
        }
    } else if (!strcmp(kw, "notify")) {
        if ((c = script_add_command(e, ctx, CMD_NOTIFY))) {
            str_copy(c->text, rest, sizeof c->text);
            if (!*rest) PARSE_WARN(ctx, "usage: notify <text>");
        }
    } else if (!strcmp(kw, "stay")) {
        script_add_command(e, ctx, CMD_STAY);
    } else if (!strcmp(kw, "waitmoves")) {
        script_add_command(e, ctx, CMD_WAITMOVES);
    } else {
        return false;
    }
    (void)ok;
    return true;
}

void script_parse_finish(const Event *e, const BlockStack *blocks, ParseCtx *ctx)
{
    if (blocks->depth) PARSE_WARN(ctx, "'%s' has an unclosed if/choice", e->name);
}
