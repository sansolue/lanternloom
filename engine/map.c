#include "map.h"
#include "scriptparse.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_TILESET "world"

/* ------------------------------------------------------------------ */
/* Queries & drawing                                                  */
/* ------------------------------------------------------------------ */

bool map_tile_solid(const Map *m, int x, int y)
{
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return true;
    char cells[LAYER_COUNT];
    for (int l = 0; l < LAYER_COUNT; l++) cells[l] = m->layers[l][y][x];
    return tileset_cell_blocked(&m->tileset, cells, LAYER_COUNT);
}

typedef struct { const Map *map; int layer; } LayerRef;

static int layer_at(const void *ctx, int x, int y)
{
    const LayerRef *r = ctx;
    if (x < 0 || y < 0 || x >= r->map->w || y >= r->map->h) return -1;
    return (unsigned char)r->map->layers[r->layer][y][x];
}

void map_draw_layer(const Map *m, MapLayer layer, int camX, int camY, float time)
{
    int x0 = camX / TILE_SIZE - 1, y0 = camY / TILE_SIZE - 1;
    int x1 = (camX + VIRTUAL_W) / TILE_SIZE + 1, y1 = (camY + VIRTUAL_H) / TILE_SIZE + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= m->w) x1 = m->w - 1;
    if (y1 >= m->h) y1 = m->h - 1;

    LayerRef ref = { m, layer };
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            Rectangle dst = { (float)(x * TILE_SIZE - camX), (float)(y * TILE_SIZE - camY), TILE_SIZE, TILE_SIZE };
            tileset_draw(&m->tileset, m->layers[layer][y][x], x, y, dst, time, WHITE, layer_at, &ref);
        }
}

/* ------------------------------------------------------------------ */
/* Map file parser                                                    */
/* ------------------------------------------------------------------ */

static Event *new_event(Map *m, ParseCtx *ctx, const char *name, int x, int y)
{
    if (m->eventCount >= MAX_EVENTS) { PARSE_WARN(ctx, "too many events"); return NULL; }
    Event *e = &m->events[m->eventCount++];
    memset(e, 0, sizeof *e);
    str_copy(e->name, name, sizeof e->name);
    e->x = x;
    e->y = y;
    e->facing = DIR_DOWN;
    e->spriteKind = SPRITE_NONE;
    e->trigger = TRIGGER_ACTION;
    e->solid = true;
    e->speed = 3.0f;
    return e;
}

/* Parses one line inside an `event ... end` block. */
static void parse_event_line(Event *e, BlockStack *blocks, ParseCtx *ctx, char *line)
{
    char kw[32];
    char *rest = str_split_word(line, kw, sizeof kw);

    /* --- properties --- */
    if (!strcmp(kw, "sprite")) {
        e->spriteKind = SPRITE_CHARACTER;
        str_copy(e->sprite, rest, sizeof e->sprite);
    } else if (!strcmp(kw, "image")) {
        e->spriteKind = SPRITE_IMAGE;
        str_copy(e->sprite, rest, sizeof e->sprite);
    } else if (!strcmp(kw, "face")) {
        e->facing = dir_parse(rest, DIR_DOWN);
    } else if (!strcmp(kw, "trigger")) {
        if (!strcmp(rest, "touch")) e->trigger = TRIGGER_TOUCH;
        else if (!strcmp(rest, "auto")) e->trigger = TRIGGER_AUTO;
        else e->trigger = TRIGGER_ACTION;
    } else if (!strcmp(kw, "speed")) {
        e->speed = (float)atof(rest);
        if (e->speed <= 0) { PARSE_WARN(ctx, "speed must be > 0"); e->speed = 3.0f; }
    } else if (!strcmp(kw, "wander")) {
        e->moveType = MOVE_WANDER;
        e->wanderRadius = *rest ? atoi(rest) : 0;
    } else if (!strcmp(kw, "route")) {
        char err[128];
        if (route_parse(rest, &e->autoRoute, err, sizeof err)) e->moveType = MOVE_ROUTE;
        else PARSE_WARN(ctx, "route: %s", err);
    } else if (!strcmp(kw, "passable")) {
        e->solid = false;
    } else if (!strcmp(kw, "hideif")) {
        script_parse_condition(&e->hideIf, &e->hasHideIf, ctx, rest);
    } else if (!strcmp(kw, "showif")) {
        script_parse_condition(&e->showIf, &e->hasShowIf, ctx, rest);
    } else if (!script_parse_command(e, blocks, ctx, kw, rest)) {
        PARSE_WARN(ctx, "unknown event keyword '%s'", kw);
    }
}

static bool parse_layer_name(const char *s, MapLayer *out)
{
    if (!strcmp(s, "ground")) { *out = LAYER_GROUND; return true; }
    if (!strcmp(s, "decor")) { *out = LAYER_DECOR; return true; }
    if (!strcmp(s, "overhead")) { *out = LAYER_OVERHEAD; return true; }
    return false;
}

/* Blanks out characters the tileset doesn't define, warning once per character. */
static void validate_tiles(Map *m)
{
    bool warned[128] = { false };
    for (int l = 0; l < LAYER_COUNT; l++)
        for (int y = 0; y < m->h; y++)
            for (int x = 0; x < m->w; x++) {
                char c = m->layers[l][y][x];
                if (tile_is_empty(c) || tileset_def(&m->tileset, c)) continue;
                int k = (unsigned char)c & 127;
                if (!warned[k]) {
                    TraceLog(LOG_WARNING, "MAP %s: tile '%c' not defined in tileset '%s'", m->id, c, m->tileset.name);
                    warned[k] = true;
                }
                m->layers[l][y][x] = '\0';
            }
}

bool map_load(Map *m, const char *id)
{
    char path[512];
    project_path(path, sizeof path, "maps/%s.map", id);
    char *text = LoadFileText(path);
    if (!text) {
        TraceLog(LOG_ERROR, "MAP: could not load %s", path);
        return false;
    }

    memset(m, 0, sizeof *m);
    str_copy(m->id, id, sizeof m->id);
    str_copy(m->title, id, sizeof m->title);
    char tilesetName[MAX_IDENT] = DEFAULT_TILESET;

    enum { SEC_TOP, SEC_LAYER, SEC_EVENT, SEC_SCRIPT } sec = SEC_TOP;
    ParseCtx ctx = { id, 0 };
    Event *ev = NULL;
    BlockStack blocks = { .depth = 0 };
    MapLayer layer = LAYER_GROUND;
    int layerRow = 0;

    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        ctx.lineNo++;

        if (sec == SEC_LAYER) {
            /* Rows keep leading spaces (they mean "empty") so columns stay aligned. */
            str_rtrim(raw);
            if (!strcmp(raw, "end")) { sec = SEC_TOP; continue; }
            if (layerRow >= MAX_MAP_H) { PARSE_WARN(&ctx, "map too tall"); continue; }
            int len = (int)strlen(raw);
            if (len > MAX_MAP_W) { PARSE_WARN(&ctx, "row too wide"); len = MAX_MAP_W; }
            memcpy(m->layers[layer][layerRow], raw, (size_t)len);
            if (len > m->w) m->w = len;
            if (++layerRow > m->h) m->h = layerRow;
            continue;
        }

        char *line = str_trim(raw);
        if (!*line || line[0] == '#') continue;

        if (sec == SEC_SCRIPT) { /* onenter / onleave: commands only */
            if (!strcmp(line, "end")) {
                script_parse_finish(ev, &blocks, &ctx);
                sec = SEC_TOP;
                ev = NULL;
                continue;
            }
            char kw[32];
            char *rest = str_split_word(line, kw, sizeof kw);
            if (!script_parse_command(ev, &blocks, &ctx, kw, rest))
                PARSE_WARN(&ctx, "unknown command '%s' in %s", kw, ev->name);
            continue;
        }

        if (sec == SEC_EVENT) {
            if (!strcmp(line, "end")) {
                if (ev) script_parse_finish(ev, &blocks, &ctx);
                sec = SEC_TOP;
                ev = NULL;
                continue;
            }
            if (ev) parse_event_line(ev, &blocks, &ctx, line);
            continue;
        }

        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        if (!strcmp(kw, "title")) {
            str_copy(m->title, rest, sizeof m->title);
        } else if (!strcmp(kw, "tileset")) {
            str_copy(tilesetName, rest, sizeof tilesetName);
        } else if (!strcmp(kw, "parent")) {
            str_copy(m->parent, rest, sizeof m->parent);
        } else if (!strcmp(kw, "music")) {
            str_copy(m->music, !strcmp(rest, "none") || !strcmp(rest, "stop") ? "-" : rest, sizeof m->music);
        } else if (!strcmp(kw, "layer") || !strcmp(kw, "tiles")) {
            if (kw[0] == 't') layer = LAYER_GROUND;
            else if (!parse_layer_name(rest, &layer)) {
                PARSE_WARN(&ctx, "unknown layer '%s' (use ground, decor or overhead)", rest);
                layer = LAYER_DECOR;
            }
            layerRow = 0;
            sec = SEC_LAYER;
        } else if (!strcmp(kw, "start")) {
            char dir[16] = "";
            sscanf(rest, "%d %d %15s", &m->startX, &m->startY, dir);
            m->startDir = dir_parse(dir, DIR_DOWN);
        } else if (!strcmp(kw, "onenter") || !strcmp(kw, "onleave")) {
            bool enter = kw[2] == 'e';
            ev = enter ? &m->enterScript : &m->leaveScript;
            if (enter ? m->hasEnter : m->hasLeave) PARSE_WARN(&ctx, "map already has an %s block; replacing it", kw);
            memset(ev, 0, sizeof *ev);
            str_copy(ev->name, kw, sizeof ev->name);
            ev->spriteKind = SPRITE_NONE;
            if (enter) m->hasEnter = true; else m->hasLeave = true;
            blocks.depth = 0;
            sec = SEC_SCRIPT;
        } else if (!strcmp(kw, "event")) {
            char name[MAX_IDENT] = "";
            int x = 0, y = 0;
            if (sscanf(rest, "%31s %d %d", name, &x, &y) != 3)
                PARSE_WARN(&ctx, "usage: event <name> <x> <y>");
            ev = new_event(m, &ctx, name, x, y);
            blocks.depth = 0;
            sec = SEC_EVENT;
        } else if (!strcmp(kw, "warp")) {
            /* shorthand: warp <x> <y> <map> <tx> <ty> [dir] */
            int x, y, tx, ty;
            char target[MAX_IDENT], dir[16] = "";
            if (sscanf(rest, "%d %d %31s %d %d %15s", &x, &y, target, &tx, &ty, dir) < 5) {
                PARSE_WARN(&ctx, "usage: warp <x> <y> <map> <tx> <ty> [dir]");
                continue;
            }
            Event *w = new_event(m, &ctx, "warp", x, y);
            if (!w) continue;
            w->solid = false;
            w->trigger = TRIGGER_TOUCH;
            Command *c = script_add_command(w, &ctx, CMD_WARP);
            str_copy(c->text, target, sizeof c->text);
            c->x = tx;
            c->y = ty;
            c->dir = dir_parse(dir, DIR_DOWN);
        } else {
            PARSE_WARN(&ctx, "unknown keyword '%s'", kw);
        }
    }
    UnloadFileText(text);

    if (sec == SEC_LAYER) PARSE_WARN(&ctx, "layer block missing 'end'");
    if (sec == SEC_SCRIPT || sec == SEC_EVENT) PARSE_WARN(&ctx, "block missing 'end'");
    if (m->w == 0 || m->h == 0) {
        TraceLog(LOG_ERROR, "MAP %s: no layers", id);
        return false;
    }
    if (!tileset_load(&m->tileset, tilesetName)) return false;
    validate_tiles(m);

    for (int i = 0; i < m->eventCount; i++) {
        Event *e = &m->events[i];
        e->mv.speed = e->speed;
        mover_place(&e->mv, e->x, e->y, e->facing);
        if (e->moveType == MOVE_ROUTE) route_start(&e->autoRun, &e->autoRoute, true, false);
        e->idleTimer = GetRandomValue(50, 250) / 100.0f;
    }

    TraceLog(LOG_INFO, "MAP: loaded '%s' (%dx%d, tileset '%s', %d events)",
             id, m->w, m->h, tilesetName, m->eventCount);
    return true;
}
