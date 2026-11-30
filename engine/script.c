#include "script.h"
#include "pack.h"
#include "game.h"
#include "audio.h"

#include <stdio.h>
#include <string.h>


/* ------------------------------------------------------------------ */
/* Interpreter                                                        */
/* ------------------------------------------------------------------ */

static void default_speaker(char *dst, const Event *ev)
{
    if (ev->spriteKind != SPRITE_CHARACTER) { dst[0] = '\0'; return; }
    snprintf(dst, MAX_IDENT, "%s", ev->name);
    for (char *p = dst; *p; p++) if (*p == '_') *p = ' ';
}

/* Replaces {var} with the variable's value. */
static void interpolate(const Game *g, const char *src, char *dst, size_t size)
{
    size_t n = 0;
    while (*src && n + 1 < size) {
        const char *close = *src == '{' ? strchr(src, '}') : NULL;
        if (close && close - src - 1 < MAX_IDENT) {
            char name[MAX_IDENT];
            snprintf(name, sizeof name, "%.*s", (int)(close - src - 1), src + 1);
            int w = snprintf(dst + n, size - n, "%d", var_get(&g->vars, name));
            if (w > 0) n += (size_t)w < size - n ? (size_t)w : size - n - 1;
            src = close + 1;
        } else {
            dst[n++] = *src++;
        }
    }
    dst[n] = '\0';
}

/* sprites/faces/<who>_<expression>.png, falling back to <who>.png when that expression is missing. */
static void portrait_path(const char *who, const char *expression, char *out, size_t size)
{
    char full[512];
    if (expression[0]) {
        snprintf(out, size, "sprites/faces/%s_%s.png", who, expression);
        project_path(full, sizeof full, "%s", out);
        if (asset_exists(full)) return;
        TraceLog(LOG_WARNING, "SCRIPT: no portrait %s, using sprites/faces/%s.png", out, who);
    }
    snprintf(out, size, "sprites/faces/%s.png", who);
}

void script_start(Game *g, Event *ev)
{
    ScriptRunner *s = &g->script;
    memset(s, 0, sizeof *s);
    s->ev = ev;
    s->active = ev->cmdCount > 0;
    s->waitChoice = -1;
    default_speaker(s->speaker, ev);
}

void script_update(Game *g, float dt)
{
    ScriptRunner *s = &g->script;

    while (s->active) {
        if (s->waitDialogue) {
            if (dialogue_busy(&g->dialogue)) return;
            s->waitDialogue = false;
        }
        if (s->waitChoice >= 0) {
            if (g->choice.active) return;
            const Command *ch = &s->ev->cmds[s->waitChoice];
            s->pc = ch->options[g->choice.result] + 1;
            s->waitChoice = -1;
            g->dialogue.active = false; /* the question was held open for the menu */
        }
        if (s->waitRoute) {
            if (s->waitRoute->active || s->waitMover->moving) return;
            s->waitRoute = NULL;
            s->waitMover = NULL;
        }
        if (s->waitAllMoves) {
            if (game_moves_pending(g)) return;
            s->waitAllMoves = false;
        }
        if (s->waitTimer > 0) {
            s->waitTimer -= dt;
            if (s->waitTimer > 0) return;
            dt = 0;
        }
        if (s->pc >= s->ev->cmdCount) { s->active = false; break; }

        const Command *c = &s->ev->cmds[s->pc++];
        switch (c->type) {
        case CMD_SAY: {
            char text[MAX_TEXT];
            interpolate(g, c->text, text, sizeof text);
            /* Keep the question on screen when a choice follows. */
            bool hold = s->pc < s->ev->cmdCount && s->ev->cmds[s->pc].type == CMD_CHOICE;
            dialogue_open(&g->dialogue, s->speaker, s->portrait, text, hold);
            s->waitDialogue = true;
            break;
        }
        case CMD_NAME:
            if (!strcmp(c->text, "-")) s->speaker[0] = '\0';
            else snprintf(s->speaker, sizeof s->speaker, "%s", c->text);
            break;
        case CMD_SET:   flag_set(&g->flags, c->text, true);  break;
        case CMD_CLEAR: flag_set(&g->flags, c->text, false); break;
        case CMD_IF:
            if (!game_condition(g, &c->cond)) s->pc = c->jump;
            break;
        case CMD_IFNOT:
            if (game_condition(g, &c->cond)) s->pc = c->jump;
            break;
        case CMD_ELSE:
            s->pc = c->jump; /* reached from the true branch: skip to endif */
            break;
        case CMD_ENDIF:
            break;
        case CMD_WARP:
            game_request_warp(g, c->text, c->x, c->y, c->dir);
            s->active = false; /* map is about to be replaced */
            break;
        case CMD_WAIT:
            s->waitTimer = c->seconds;
            break;
        case CMD_MOVE:
        case CMD_MOVE_NOWAIT: {
            Mover *mv;
            RouteRunner *run;
            Route route;
            char err[128];
            if (!game_find_actor(g, s->ev, c->target, &mv, &run)) {
                TraceLog(LOG_WARNING, "SCRIPT: move target '%s' not found", c->target);
                break;
            }
            if (!route_parse(c->text, &route, err, sizeof err)) break; /* already reported at load */
            route_start(run, &route, false, true);
            if (c->type == CMD_MOVE) {
                s->waitMover = mv;
                s->waitRoute = run;
            }
            break;
        }
        case CMD_WAITMOVES:
            s->waitAllMoves = true;
            break;
        case CMD_VAR: {
            int v = var_get(&g->vars, c->target);
            if (c->varOp == '+') v += c->value;
            else if (c->varOp == '-') v -= c->value;
            else v = c->value;
            var_set(&g->vars, c->target, v);
            break;
        }
        case CMD_GIVE:
        case CMD_TAKE:
            if (!itemdb_find(&g->items, c->target))
                TraceLog(LOG_WARNING, "SCRIPT: item '%s' is not defined in data/items.txt", c->target);
            inv_add(&g->inventory, c->target, c->type == CMD_GIVE ? c->value : -c->value);
            break;
        case CMD_CHOICE: {
            if (c->optionCount == 0) break;
            char labels[MAX_OPTIONS][OPTION_LEN];
            for (int i = 0; i < c->optionCount; i++)
                interpolate(g, s->ev->cmds[c->options[i]].text, labels[i], OPTION_LEN);
            choice_open(&g->choice, (const char (*)[OPTION_LEN])labels, c->optionCount,
                        c->cancellable ? c->optionCount - 1 : -1);
            s->waitChoice = s->pc - 1;
            break;
        }
        case CMD_OPTION:
            s->pc = c->jump; /* end of the previous option's body */
            break;
        case CMD_ENDCHOICE:
            break;
        case CMD_PORTRAIT:
            if (!strcmp(c->target, "-")) s->portrait[0] = '\0';
            else portrait_path(c->target, c->text, s->portrait, sizeof s->portrait);
            break;
        case CMD_NOTIFY: {
            char text[MAX_TEXT];
            interpolate(g, c->text, text, sizeof text);
            notify_push(&g->notes, text);
            break;
        }
        case CMD_QUEST: {
            char var[MAX_IDENT];
            quest_var_name(c->target, var, sizeof var);
            const Quest *q = quests_find(&g->quests, c->target);
            if (!q) TraceLog(LOG_WARNING, "SCRIPT: quest '%s' is not defined in data/quests.txt", c->target);
            const char *title = q ? q->title : c->target;
            int before = var_get(&g->vars, var), after = before;
            const char *msg = NULL;
            if (c->varOp == 's' && before == 0) { after = 1; msg = "New quest: %s"; }
            else if (c->varOp == 'g' && before != c->value && before != QUEST_DONE) { after = c->value; msg = "Quest updated: %s"; }
            else if (c->varOp == 'd' && before != QUEST_DONE) { after = QUEST_DONE; msg = "Quest complete: %s"; }
            if (after != before) {
                var_set(&g->vars, var, after);
                /* popups only when progress actually changes, so repeated talks stay quiet */
                if (msg && !c->cancellable) notify_push(&g->notes, TextFormat(msg, title));
            }
            break;
        }
        case CMD_MUSIC:
            if (!strcmp(c->target, "stop")) audio_stop_music(c->seconds);
            else audio_play_music(c->target, c->seconds);
            break;
        case CMD_SOUND:
            audio_play_sound(c->target);
            break;
        case CMD_STAY:
            g->warp.pending = false; /* cancels a pending warp (used in onleave) */
            break;
        }
    }
}
