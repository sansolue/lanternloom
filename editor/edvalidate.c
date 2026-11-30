/* Script validation: runs the engine's own parser over script text and collects
 * its warnings, then checks references (maps, items, sprites) against the project. */
#include "editor.h"
#include "scriptparse.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Problems *capture;

static void add_problem(Problems *pr, int line, const char *fmt, ...)
{
    if (pr->count >= MAX_PROBLEMS) return;
    Problem *p = &pr->items[pr->count++];
    p->line = line;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(p->text, sizeof p->text, fmt, ap);
    va_end(ap);
}

/* While validating, engine warnings ("script:<line>: message") become problems. */
static void log_callback(int level, const char *fmt, va_list args)
{
    char msg[512];
    vsnprintf(msg, sizeof msg, fmt, args);
    if (capture && level == LOG_WARNING) {
        int line = 0;
        const char *text = msg;
        if (!strncmp(msg, "script:", 7)) {
            line = atoi(msg + 7);
            const char *colon = strchr(msg + 7, ':');
            if (colon) text = colon[1] == ' ' ? colon + 2 : colon + 1;
        }
        add_problem(capture, line, "%s", text);
        return;
    }
    if (level >= LOG_WARNING) fprintf(stderr, "%s\n", msg);
}

static void ensure_callback(void)
{
    static bool installed;
    if (!installed) { SetTraceLogCallback(log_callback); installed = true; }
}

static bool is_property(const char *kw)
{
    static const char *props[] = { "sprite", "image", "face", "trigger", "passable", "speed", "wander", "route", "hideif", "showif", NULL };
    for (int i = 0; props[i]; i++) if (!strcmp(kw, props[i])) return true;
    return false;
}

static bool item_exists(const EdProject *p, const char *id)
{
    for (int i = 0; i < p->itemCount; i++) if (!strcmp(p->items[i].id, id)) return true;
    return false;
}

void validate_script(const EdProject *p, const char *text, Problems *out)
{
    ensure_callback();
    static Event ev;
    static int cmdLine[MAX_CMDS];
    memset(&ev, 0, sizeof ev);
    str_copy(ev.name, "script", sizeof ev.name);
    BlockStack blocks = { .depth = 0 };
    ParseCtx ctx = { "script", 0 };

    capture = out;
    char *copy = strdup(text ? text : ""), *cursor = copy, *raw;
    while ((raw = str_next_line(&cursor))) {
        ctx.lineNo++;
        char *line = str_trim(raw);
        if (!*line || line[0] == '#') continue;
        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        if (is_property(kw)) {
            add_problem(out, ctx.lineNo, "'%s' is an event property: set it in the panel instead", kw);
            continue;
        }
        int before = ev.cmdCount;
        if (!script_parse_command(&ev, &blocks, &ctx, kw, rest))
            add_problem(out, ctx.lineNo, "unknown command '%s'", kw);
        for (int i = before; i < ev.cmdCount; i++) cmdLine[i] = ctx.lineNo;
    }
    if (blocks.depth) add_problem(out, ctx.lineNo, "an if/choice block is missing its endif/endchoice");
    free(copy);
    capture = NULL;

    /* references */
    for (int i = 0; i < ev.cmdCount; i++) {
        const Command *c = &ev.cmds[i];
        switch (c->type) {
        case CMD_WARP:
            if (project_find_map(p, c->text) < 0) add_problem(out, cmdLine[i], "warp: there's no map named '%s'", c->text);
            break;
        case CMD_PORTRAIT: {
            if (!strcmp(c->target, "-")) break;
            char want[MAX_IDENT * 2 + 2];
            bool found = false, plain = false;
            snprintf(want, sizeof want, "%s_%s", c->target, c->text);
            for (int f = 0; f < p->faceCount; f++) {
                if (c->text[0] && !strcmp(p->faces[f], want)) found = true;
                if (!strcmp(p->faces[f], c->target)) plain = true;
            }
            if (c->text[0] && !found && plain)
                add_problem(out, cmdLine[i], "no portrait faces/%s.png; faces/%s.png will be used", want, c->target);
            else if (!found && !plain)
                add_problem(out, cmdLine[i], "no portrait image sprites/faces/%s.png", c->text[0] ? want : c->target);
            break;
        }
        case CMD_QUEST: {
            const Quest *q = quests_find(&p->quests, c->target);
            if (!q) add_problem(out, cmdLine[i], "no quest with id '%s' (see the Quests tab)", c->target);
            else if (c->varOp == 'g' && (c->value < 1 || c->value > q->stageCount))
                add_problem(out, cmdLine[i], "quest '%s' has stages 1-%d, not %d", c->target, q->stageCount, c->value);
            break;
        }
        case CMD_MUSIC: {
            if (!strcmp(c->target, "stop")) break;
            bool found = false;
            for (int k = 0; k < p->musicCount; k++) if (!strcmp(p->music[k], c->target)) found = true;
            if (!found) add_problem(out, cmdLine[i], "no music track '%s' in audio/music/ (see the Audio tab)", c->target);
            break;
        }
        case CMD_SOUND: {
            bool found = false;
            for (int k = 0; k < p->soundCount; k++) if (!strcmp(p->sounds[k], c->target)) found = true;
            if (!found) add_problem(out, cmdLine[i], "no sound '%s' in audio/sfx/ (see the Audio tab)", c->target);
            break;
        }
        case CMD_GIVE:
        case CMD_TAKE:
            if (!item_exists(p, c->target)) add_problem(out, cmdLine[i], "no item with id '%s' (see the Items tab)", c->target);
            break;
        case CMD_IF:
        case CMD_IFNOT:
            if (c->cond.kind == COND_ITEM && !item_exists(p, c->cond.name))
                add_problem(out, cmdLine[i], "no item with id '%s' (see the Items tab)", c->cond.name);
            if (c->cond.kind == COND_VAR && !strncmp(c->cond.name, "quest_", 6) && !quests_find(&p->quests, c->cond.name + 6))
                add_problem(out, cmdLine[i], "no quest with id '%s' (see the Quests tab)", c->cond.name + 6);
            if (c->cond.kind == COND_LEAVING && project_find_map(p, c->cond.name) < 0)
                add_problem(out, cmdLine[i], "leaving: there's no map named '%s'", c->cond.name);
            break;
        default:
            break;
        }
    }
}

void validate_event(const EdProject *p, const EdEvent *e, Problems *out)
{
    out->count = 0;
    char err[128];
    if (!e->name[0]) add_problem(out, 0, "the event needs a name");
    if (e->spriteKind != SPRITE_NONE) {
        bool found = false;
        for (int i = 0; i < p->spriteCount; i++) if (!strcmp(p->sprites[i], e->sprite)) found = true;
        if (!found) add_problem(out, 0, "sprite '%s' not found in sprites/", e->sprite);
    }
    if (e->moveType == MOVE_ROUTE) {
        Route r;
        if (!route_parse(e->route, &r, err, sizeof err)) add_problem(out, 0, "route: %s", err);
        else if (r.count == 0) add_problem(out, 0, "route is empty");
    }
    Condition c;
    if (e->hideIf[0] && !condition_parse(e->hideIf, &c, err, sizeof err)) add_problem(out, 0, "hide if: %s", err);
    if (e->showIf[0] && !condition_parse(e->showIf, &c, err, sizeof err)) add_problem(out, 0, "show if: %s", err);
    validate_script(p, e->script, out);
}

void draw_problems(Rectangle r, const Problems *pr)
{
    DrawRectangleRec(r, theme.field);
    DrawRectangleLinesEx(r, 1, theme.border);
    if (pr->count == 0) {
        ui_label((Rectangle){ r.x + 8, r.y + 4, r.width - 16, 20 }, "No problems found.", theme.ok, 0);
        return;
    }
    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    for (int i = 0; i < pr->count; i++) {
        char line[220];
        if (pr->items[i].line > 0) snprintf(line, sizeof line, "Line %d: %s", pr->items[i].line, pr->items[i].text);
        else snprintf(line, sizeof line, "%s", pr->items[i].text);
        ui_label((Rectangle){ r.x + 8, r.y + 4 + i * 20, r.width - 16, 20 }, line, theme.warn, 0);
    }
    EndScissorMode();
}
