#include "edmodel.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *LAYER_NAMES[LAYER_COUNT] = { "ground", "decor", "overhead" };

/* ------------------------------------------------------------------ */
/* Events                                                             */
/* ------------------------------------------------------------------ */

static void edevent_defaults(EdEvent *e, const char *name, int x, int y)
{
    memset(e, 0, sizeof *e);
    str_copy(e->name, name, sizeof e->name);
    e->x = x;
    e->y = y;
    e->facing = DIR_DOWN;
    e->trigger = TRIGGER_ACTION;
    e->moveType = MOVE_FIXED;
    e->speed = 3.0f;
}

void edevent_set_script(EdEvent *e, const char *text)
{
    free(e->script);
    e->script = strdup(text ? text : "");
}

void edevent_free(EdEvent *e)
{
    free(e->script);
    e->script = NULL;
}

void edevent_copy(EdEvent *dst, const EdEvent *src)
{
    char *old = dst->script;
    *dst = *src;
    dst->script = strdup(src->script ? src->script : "");
    free(old);
}

/* ------------------------------------------------------------------ */
/* Map basics                                                         */
/* ------------------------------------------------------------------ */

void edmap_set_script(char **slot, const char *text)
{
    free(*slot);
    *slot = text && *text ? strdup(text) : NULL;
}

static void free_layers_and_events(EdMap *m)
{
    edmap_set_script(&m->onEnter, NULL);
    edmap_set_script(&m->onLeave, NULL);
    for (int l = 0; l < LAYER_COUNT; l++) { free(m->layers[l]); m->layers[l] = NULL; }
    for (int i = 0; i < m->eventCount; i++) edevent_free(&m->events[i]);
    m->eventCount = 0;
}

void edmap_init(EdMap *m, const char *id, int w, int h, const char *tileset, char fill)
{
    free_layers_and_events(m);
    str_copy(m->id, id, sizeof m->id);
    str_copy(m->title, id, sizeof m->title);
    str_copy(m->tileset, tileset, sizeof m->tileset);
    m->parent[0] = '\0';
    m->music[0] = '\0';
    m->hasStart = false;
    m->startX = m->startY = 0;
    m->startDir = DIR_DOWN;
    m->w = w;
    m->h = h;
    for (int l = 0; l < LAYER_COUNT; l++) m->layers[l] = calloc((size_t)(w * h), 1);
    if (fill) memset(m->layers[LAYER_GROUND], fill, (size_t)(w * h));
}

void edmap_free(EdMap *m)
{
    free_layers_and_events(m);
    for (int i = 0; i < m->undoCount; i++) free(m->undo[i]);
    m->undoCount = m->undoPos = 0;
}

char edmap_get(const EdMap *m, int layer, int x, int y)
{
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return '\0';
    return m->layers[layer][y * m->w + x];
}

void edmap_set(EdMap *m, int layer, int x, int y, char c)
{
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) return;
    if (m->layers[layer][y * m->w + x] == c) return;
    m->layers[layer][y * m->w + x] = c;
    m->dirty = true;
}

void edmap_resize(EdMap *m, int w, int h, char fill)
{
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (w > MAX_MAP_W) w = MAX_MAP_W;
    if (h > MAX_MAP_H) h = MAX_MAP_H;
    for (int l = 0; l < LAYER_COUNT; l++) {
        char *nl = calloc((size_t)(w * h), 1);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                char c = (x < m->w && y < m->h) ? m->layers[l][y * m->w + x] : (l == LAYER_GROUND ? fill : '\0');
                nl[y * w + x] = c;
            }
        free(m->layers[l]);
        m->layers[l] = nl;
    }
    m->w = w;
    m->h = h;
    m->dirty = true;
}

int edmap_event_at(const EdMap *m, int x, int y)
{
    for (int i = m->eventCount - 1; i >= 0; i--)
        if (m->events[i].x == x && m->events[i].y == y) return i;
    return -1;
}

int edmap_add_event(EdMap *m, const char *name, int x, int y)
{
    if (m->eventCount >= MAX_EVENTS) return -1;
    EdEvent *e = &m->events[m->eventCount];
    edevent_defaults(e, name, x, y);
    e->script = strdup("");
    m->dirty = true;
    return m->eventCount++;
}

void edmap_remove_event(EdMap *m, int index)
{
    if (index < 0 || index >= m->eventCount) return;
    edevent_free(&m->events[index]);
    memmove(&m->events[index], &m->events[index + 1], sizeof m->events[0] * (size_t)(m->eventCount - index - 1));
    m->eventCount--;
    m->dirty = true;
}

/* ------------------------------------------------------------------ */
/* Parsing                                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    char *data;
    size_t len, cap;
} Buf;

static void buf_add(Buf *b, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (b->len + (size_t)n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->len + (size_t)n + 1) cap *= 2;
        b->data = realloc(b->data, cap);
        b->cap = cap;
    }
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
}

/* Returns true if `line` (trimmed) is an event property and applies it. */
static bool parse_property(EdEvent *e, const char *kw, const char *rest)
{
    if (!strcmp(kw, "sprite")) { e->spriteKind = SPRITE_CHARACTER; str_copy(e->sprite, rest, sizeof e->sprite); }
    else if (!strcmp(kw, "image")) { e->spriteKind = SPRITE_IMAGE; str_copy(e->sprite, rest, sizeof e->sprite); }
    else if (!strcmp(kw, "face")) e->facing = dir_parse(rest, DIR_DOWN);
    else if (!strcmp(kw, "trigger")) e->trigger = !strcmp(rest, "touch") ? TRIGGER_TOUCH : !strcmp(rest, "auto") ? TRIGGER_AUTO : TRIGGER_ACTION;
    else if (!strcmp(kw, "passable")) e->passable = true;
    else if (!strcmp(kw, "speed")) e->speed = (float)atof(rest);
    else if (!strcmp(kw, "wander")) { e->moveType = MOVE_WANDER; e->wanderRadius = atoi(rest); }
    else if (!strcmp(kw, "route")) { e->moveType = MOVE_ROUTE; str_copy(e->route, rest, sizeof e->route); }
    else if (!strcmp(kw, "hideif")) str_copy(e->hideIf, rest, sizeof e->hideIf);
    else if (!strcmp(kw, "showif")) str_copy(e->showIf, rest, sizeof e->showIf);
    else return false;
    return true;
}

/* Removes the common leading indentation from all non-blank lines. */
static void dedent(Buf *b)
{
    if (!b->data) return;
    int minIndent = 1 << 20;
    char *p = b->data;
    while (*p) {
        int n = 0;
        while (p[n] == ' ') n++;
        if (p[n] && p[n] != '\n' && n < minIndent) minIndent = n;
        char *nl = strchr(p, '\n');
        if (!nl) break;
        p = nl + 1;
    }
    if (minIndent == 0 || minIndent == 1 << 20) return;
    char *out = b->data, *in = b->data;
    while (*in) {
        int n = 0;
        while (n < minIndent && in[n] == ' ') n++;
        in += n;
        while (*in && *in != '\n') *out++ = *in++;
        if (*in == '\n') *out++ = *in++;
    }
    *out = '\0';
    b->len = (size_t)(out - b->data);
}

bool edmap_parse(EdMap *m, const char *id, const char *srcText)
{
    char *text = strdup(srcText);
    /* First pass: dimensions */
    int w = 0, h = 0, row = 0;
    bool inLayer = false;
    {
        char *copy = strdup(srcText), *cursor = copy, *raw;
        while ((raw = str_next_line(&cursor))) {
            str_rtrim(raw);
            if (inLayer) {
                if (!strcmp(raw, "end")) { inLayer = false; continue; }
                int len = (int)strlen(raw);
                if (len > w) w = len;
                if (++row > h) h = row;
                continue;
            }
            char *t = str_trim(raw);
            if (!strncmp(t, "layer", 5) || !strcmp(t, "tiles")) { inLayer = true; row = 0; }
        }
        free(copy);
    }
    if (w == 0 || h == 0) { free(text); return false; }
    if (w > MAX_MAP_W) w = MAX_MAP_W;
    if (h > MAX_MAP_H) h = MAX_MAP_H;

    edmap_init(m, id, w, h, "world", '\0');

    enum { TOP, LAYER, EVENT, MAPSCRIPT } sec = TOP;
    char **scriptSlot = NULL;
    int layer = LAYER_GROUND;
    EdEvent *ev = NULL;
    Buf script = { 0 };
    row = 0;

    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        if (sec == LAYER) {
            str_rtrim(raw);
            if (!strcmp(raw, "end")) { sec = TOP; continue; }
            if (row < h)
                for (int x = 0; raw[x] && x < w; x++)
                    m->layers[layer][row * w + x] = tile_is_empty(raw[x]) ? '\0' : raw[x];
            row++;
            continue;
        }
        if (sec == MAPSCRIPT) {
            char tmp[1024];
            str_copy(tmp, raw, sizeof tmp);
            if (!strcmp(str_trim(tmp), "end")) {
                dedent(&script);
                size_t n = script.data ? strlen(script.data) : 0;
                while (n && script.data[n - 1] == '\n') script.data[--n] = '\0';
                edmap_set_script(scriptSlot, script.data ? script.data : "");
                free(script.data);
                script = (Buf){ 0 };
                sec = TOP;
                continue;
            }
            str_rtrim(raw);
            buf_add(&script, "%s\n", raw);
            continue;
        }
        if (sec == EVENT) {
            char tmp[1024];
            str_copy(tmp, raw, sizeof tmp);
            char *t = str_trim(tmp);
            if (!strcmp(t, "end")) {
                dedent(&script);
                if (ev) edevent_set_script(ev, script.data ? script.data : "");
                /* drop trailing newline */
                if (ev && ev->script[0]) {
                    size_t n = strlen(ev->script);
                    while (n && ev->script[n - 1] == '\n') ev->script[--n] = '\0';
                }
                free(script.data);
                script = (Buf){ 0 };
                sec = TOP;
                ev = NULL;
                continue;
            }
            char kw[32];
            char *rest = str_split_word(t, kw, sizeof kw);
            if (ev && *t && parse_property(ev, kw, rest)) continue;
            str_rtrim(raw);
            buf_add(&script, "%s\n", raw);
            continue;
        }

        char *t = str_trim(raw);
        if (!*t || t[0] == '#') continue;
        char kw[32];
        char *rest = str_split_word(t, kw, sizeof kw);
        if (!strcmp(kw, "title")) str_copy(m->title, rest, sizeof m->title);
        else if (!strcmp(kw, "tileset")) str_copy(m->tileset, rest, sizeof m->tileset);
        else if (!strcmp(kw, "parent")) str_copy(m->parent, rest, sizeof m->parent);
        else if (!strcmp(kw, "music")) str_copy(m->music, !strcmp(rest, "none") || !strcmp(rest, "stop") ? "-" : rest, sizeof m->music);
        else if (!strcmp(kw, "start")) {
            char dir[16] = "";
            m->hasStart = sscanf(rest, "%d %d %15s", &m->startX, &m->startY, dir) >= 2;
            m->startDir = dir_parse(dir, DIR_DOWN);
        } else if (!strcmp(kw, "tiles") || !strcmp(kw, "layer")) {
            layer = LAYER_GROUND;
            for (int l = 0; l < LAYER_COUNT; l++) if (!strcmp(rest, LAYER_NAMES[l])) layer = l;
            row = 0;
            sec = LAYER;
        } else if (!strcmp(kw, "onenter") || !strcmp(kw, "onleave")) {
            scriptSlot = kw[2] == 'e' ? &m->onEnter : &m->onLeave;
            free(script.data);
            script = (Buf){ 0 };
            sec = MAPSCRIPT;
        } else if (!strcmp(kw, "event")) {
            char name[MAX_IDENT] = "";
            int x = 0, y = 0;
            sscanf(rest, "%31s %d %d", name, &x, &y);
            int idx = edmap_add_event(m, name, x, y);
            ev = idx >= 0 ? &m->events[idx] : NULL;
            sec = EVENT;
        } else if (!strcmp(kw, "warp")) {
            int x, y, tx, ty;
            char target[MAX_IDENT], dir[16] = "";
            if (sscanf(rest, "%d %d %31s %d %d %15s", &x, &y, target, &tx, &ty, dir) >= 5) {
                int idx = edmap_add_event(m, "warp", x, y);
                if (idx >= 0) {
                    EdEvent *e = &m->events[idx];
                    e->passable = true;
                    e->trigger = TRIGGER_TOUCH;
                    char s[MAX_TEXT];
                    snprintf(s, sizeof s, "warp %s %d %d%s%s", target, tx, ty, dir[0] ? " " : "", dir);
                    edevent_set_script(e, s);
                }
            }
        }
    }
    free(script.data);
    free(text);
    m->dirty = false;
    return true;
}

/* ------------------------------------------------------------------ */
/* Writing                                                            */
/* ------------------------------------------------------------------ */

static bool layer_empty(const EdMap *m, int l)
{
    for (int i = 0; i < m->w * m->h; i++) if (m->layers[l][i]) return false;
    return true;
}

/* A plain warp tile can be written with the one-line shorthand. */
static bool is_warp_shorthand(const EdEvent *e, char *target, int *tx, int *ty, char *dir)
{
    if (strcmp(e->name, "warp") || e->spriteKind != SPRITE_NONE || !e->passable || e->trigger != TRIGGER_TOUCH) return false;
    if (e->moveType != MOVE_FIXED || e->hideIf[0] || e->showIf[0] || e->facing != DIR_DOWN) return false;
    if (!e->script || strchr(e->script, '\n')) return false;
    dir[0] = '\0';
    char extra[8] = "";
    int n = sscanf(e->script, "warp %31s %d %d %15s %7s", target, tx, ty, dir, extra);
    return n == 3 || n == 4;
}

/* Writes one event as an `event ... end` block (the map-file format). */
static void write_event(Buf *b, const EdEvent *e)
{
    buf_add(b, "\nevent %s %d %d\n", e->name, e->x, e->y);
    if (e->spriteKind == SPRITE_CHARACTER) buf_add(b, "  sprite %s\n", e->sprite);
    if (e->spriteKind == SPRITE_IMAGE) buf_add(b, "  image %s\n", e->sprite);
    if (e->facing != DIR_DOWN) buf_add(b, "  face %s\n", dir_name(e->facing));
    if (e->trigger == TRIGGER_TOUCH) buf_add(b, "  trigger touch\n");
    if (e->trigger == TRIGGER_AUTO) buf_add(b, "  trigger auto\n");
    if (e->passable) buf_add(b, "  passable\n");
    if (e->moveType == MOVE_WANDER) {
        if (e->wanderRadius > 0) buf_add(b, "  wander %d\n", e->wanderRadius);
        else buf_add(b, "  wander\n");
    }
    if (e->moveType == MOVE_ROUTE) buf_add(b, "  route %s\n", e->route);
    if (e->speed != 3.0f) buf_add(b, "  speed %g\n", e->speed);
    if (e->hideIf[0]) buf_add(b, "  hideif %s\n", e->hideIf);
    if (e->showIf[0]) buf_add(b, "  showif %s\n", e->showIf);

    const char *p = e->script ? e->script : "";
    while (*p) {
        const char *nl = strchr(p, '\n');
        int n = nl ? (int)(nl - p) : (int)strlen(p);
        if (n == 0) buf_add(b, "\n");
        else buf_add(b, "  %.*s\n", n, p);
        if (!nl) break;
        p = nl + 1;
    }
    buf_add(b, "end\n");
}

char *edmap_serialize(const EdMap *m)
{
    Buf b = { 0 };
    buf_add(&b, "title %s\n", m->title);
    if (m->parent[0]) buf_add(&b, "parent %s\n", m->parent);
    if (m->music[0]) buf_add(&b, "music %s\n", !strcmp(m->music, "-") ? "none" : m->music);
    buf_add(&b, "tileset %s\n", m->tileset);
    if (m->hasStart) buf_add(&b, "start %d %d %s\n", m->startX, m->startY, dir_name(m->startDir));

    char *row = malloc((size_t)m->w + 1);
    for (int l = 0; l < LAYER_COUNT; l++) {
        if (l != LAYER_GROUND && layer_empty(m, l)) continue;
        buf_add(&b, "\nlayer %s\n", LAYER_NAMES[l]);
        for (int y = 0; y < m->h; y++) {
            for (int x = 0; x < m->w; x++) {
                char c = m->layers[l][y * m->w + x];
                row[x] = c ? c : '-';
            }
            row[m->w] = '\0';
            buf_add(&b, "%s\n", row);
        }
        buf_add(&b, "end\n");
    }
    free(row);

    const char *scripts[2] = { m->onEnter, m->onLeave };
    for (int k = 0; k < 2; k++) {
        if (!scripts[k] || !scripts[k][0]) continue;
        buf_add(&b, "\n%s\n", k == 0 ? "onenter" : "onleave");
        const char *p = scripts[k];
        while (*p) {
            const char *nl = strchr(p, '\n');
            int n = nl ? (int)(nl - p) : (int)strlen(p);
            if (n == 0) buf_add(&b, "\n");
            else buf_add(&b, "  %.*s\n", n, p);
            if (!nl) break;
            p = nl + 1;
        }
        buf_add(&b, "end\n");
    }

    bool anyWarp = false;
    for (int i = 0; i < m->eventCount; i++) {
        char target[MAX_IDENT], dir[16];
        int tx, ty;
        if (!is_warp_shorthand(&m->events[i], target, &tx, &ty, dir)) continue;
        if (!anyWarp) buf_add(&b, "\n");
        anyWarp = true;
        const EdEvent *e = &m->events[i];
        buf_add(&b, "warp %d %d %s %d %d%s%s\n", e->x, e->y, target, tx, ty, dir[0] ? " " : "", dir);
    }

    for (int i = 0; i < m->eventCount; i++) {
        char target[MAX_IDENT], dir[16];
        int tx, ty;
        if (!is_warp_shorthand(&m->events[i], target, &tx, &ty, dir)) write_event(&b, &m->events[i]);
    }
    return b.data;
}

bool edmap_save(EdMap *m)
{
    char path[512], tmp[520], old[512];
    project_path(path, sizeof path, "maps/%s.map", m->id);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    char *text = edmap_serialize(m);
    bool ok = SaveFileText(tmp, text);
    free(text);
    if (!ok) { remove(tmp); return false; }
    /* After a rename, drop the old file first: on case-insensitive disks "House.map" and
     * "house.map" are the same file, so writing the new name then deleting the old would lose it. */
    if (m->savedId[0] && strcmp(m->savedId, m->id)) {
        project_path(old, sizeof old, "maps/%s.map", m->savedId);
        remove(old);
    }
    if (rename(tmp, path) != 0) { remove(tmp); return false; }
    str_copy(m->savedId, m->id, sizeof m->savedId);
    m->dirty = false;
    return true;
}

/* ------------------------------------------------------------------ */
/* Undo                                                               */
/* ------------------------------------------------------------------ */

static void restore_snapshot(EdMap *m, const char *snap)
{
    char *undo[MAP_UNDO_LEVELS];
    int count = m->undoCount, pos = m->undoPos;
    memcpy(undo, m->undo, sizeof undo);
    char id[MAX_IDENT];
    str_copy(id, m->id, sizeof id);
    m->undoCount = 0; /* keep edmap_parse from touching the stack */
    edmap_parse(m, id, snap);
    memcpy(m->undo, undo, sizeof undo);
    m->undoCount = count;
    m->undoPos = pos;
    m->dirty = true;
}

void edmap_checkpoint(EdMap *m)
{
    for (int i = m->undoPos; i < m->undoCount; i++) free(m->undo[i]);
    m->undoCount = m->undoPos;
    if (m->undoCount == MAP_UNDO_LEVELS) {
        free(m->undo[0]);
        memmove(m->undo, m->undo + 1, sizeof m->undo[0] * (MAP_UNDO_LEVELS - 1));
        m->undoCount--;
    }
    m->undo[m->undoCount++] = edmap_serialize(m);
    m->undoPos = m->undoCount;
}

bool edmap_undo(EdMap *m)
{
    if (m->undoPos == 0) return false;
    if (m->undoPos == m->undoCount) { /* remember the current state for redo */
        edmap_checkpoint(m);
        m->undoPos--;
    }
    m->undoPos--;
    restore_snapshot(m, m->undo[m->undoPos]);
    return true;
}

bool edmap_redo(EdMap *m)
{
    if (m->undoPos + 1 >= m->undoCount) return false;
    m->undoPos++;
    restore_snapshot(m, m->undo[m->undoPos]);
    return true;
}

/* ------------------------------------------------------------------ */
/* Clipboard                                                          */
/* ------------------------------------------------------------------ */

char *edevent_to_text(const EdEvent *e)
{
    Buf b = { 0 };
    write_event(&b, e);
    /* drop the leading blank line */
    if (b.data && b.data[0] == '\n') memmove(b.data, b.data + 1, b.len--);
    return b.data;
}

/* Name not used by another event on the map; "Guard" -> "Guard_2", "Guard_2" -> "Guard_3". */
static void unique_name(const EdMap *m, char *name, int size)
{
    if (!strcmp(name, "warp")) return; /* warps all share this name */
    bool taken = false;
    for (int i = 0; i < m->eventCount && !taken; i++) taken = !strcmp(m->events[i].name, name);
    if (!taken) return;
    char base[MAX_IDENT];
    str_copy(base, name, sizeof base);
    char *us = strrchr(base, '_');
    if (us && us[1] && strspn(us + 1, "0123456789") == strlen(us + 1)) *us = '\0';
    for (int n = 2; n < 10000; n++) {
        char cand[MAX_IDENT + 8];
        snprintf(cand, sizeof cand, "%.*s_%d", MAX_IDENT - 8, base, n);
        taken = false;
        for (int i = 0; i < m->eventCount && !taken; i++) taken = !strcmp(m->events[i].name, cand);
        if (!taken) { str_copy(name, cand, (size_t)size); return; }
    }
}

/* Nearest tile to (x, y) with no event on it (searching outward ring by ring). */
static bool free_tile_near(const EdMap *m, int x, int y, int *ox, int *oy)
{
    for (int r = 0; r < m->w + m->h; r++)
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                if (abs(dx) != r && abs(dy) != r) continue;
                int tx = x + dx, ty = y + dy;
                if (tx < 0 || ty < 0 || tx >= m->w || ty >= m->h) continue;
                if (edmap_event_at(m, tx, ty) < 0) { *ox = tx; *oy = ty; return true; }
            }
    return false;
}

int edmap_count_events_in_text(const char *text)
{
    if (!text || (!strstr(text, "event ") && !strstr(text, "warp "))) return 0;
    size_t n = strlen(text);
    char *src = malloc(n + 32);
    snprintf(src, n + 32, "layer ground\n.\nend\n%s\n", text);
    EdMap tmp = { 0 };
    int count = edmap_parse(&tmp, "clipboard", src) ? tmp.eventCount : 0;
    free(src);
    edmap_free(&tmp);
    return count;
}

int edmap_paste_text(EdMap *m, const char *text, int x, int y, int *pasted)
{
    *pasted = 0;
    if (!text || (!strstr(text, "event ") && !strstr(text, "warp "))) return -1;

    /* Reuse the map parser: give the snippet a dummy 1x1 layer. */
    size_t n = strlen(text);
    char *src = malloc(n + 32);
    snprintf(src, n + 32, "layer ground\n.\nend\n%s\n", text);
    EdMap tmp = { 0 };
    bool ok = edmap_parse(&tmp, "clipboard", src);
    free(src);
    if (!ok || tmp.eventCount == 0) { edmap_free(&tmp); return -1; }

    /* Keep the events' layout relative to the first one, which lands on (x, y). */
    int ax = tmp.events[0].x, ay = tmp.events[0].y, first = -1;
    for (int i = 0; i < tmp.eventCount && m->eventCount < MAX_EVENTS; i++) {
        EdEvent *ev = &tmp.events[i];
        int tx = x + (ev->x - ax), ty = y + (ev->y - ay);
        if (tx < 0) tx = 0;
        if (ty < 0) ty = 0;
        if (tx >= m->w) tx = m->w - 1;
        if (ty >= m->h) ty = m->h - 1;
        if (!free_tile_near(m, tx, ty, &tx, &ty)) break;
        EdEvent *dst = &m->events[m->eventCount];
        memset(dst, 0, sizeof *dst);
        edevent_copy(dst, ev);
        dst->x = tx;
        dst->y = ty;
        unique_name(m, dst->name, sizeof dst->name);
        if (first < 0) first = m->eventCount;
        m->eventCount++;
        (*pasted)++;
    }
    edmap_free(&tmp);
    if (*pasted) m->dirty = true;
    return first;
}

/* Replaces every "$NAME" in text with name (malloc'd result). */
static char *replace_name(const char *text, const char *name)
{
    size_t n = 0, nl = strlen(name);
    for (const char *q = text; (q = strstr(q, "$NAME")); q += 5) n++;
    char *out = malloc(strlen(text) + n * nl + 1), *o = out;
    while (*text) {
        if (!strncmp(text, "$NAME", 5)) { memcpy(o, name, nl); o += nl; text += 5; }
        else *o++ = *text++;
    }
    *o = '\0';
    return out;
}

int edmap_add_from_template(EdMap *m, const EdEvent *tpl, int x, int y)
{
    if (m->eventCount >= MAX_EVENTS || x < 0 || y < 0 || x >= m->w || y >= m->h) return -1;
    EdEvent *e = &m->events[m->eventCount];
    memset(e, 0, sizeof *e);
    edevent_copy(e, tpl);
    e->x = x;
    e->y = y;
    unique_name(m, e->name, sizeof e->name);
    /* templates named like "Chest" become Chest_2 etc. only on clashes; give a numbered name up front */
    char *script = replace_name(e->script ? e->script : "", e->name);
    free(e->script);
    e->script = script;
    char *s;
    if (strstr(e->hideIf, "$NAME")) { s = replace_name(e->hideIf, e->name); str_copy(e->hideIf, s, sizeof e->hideIf); free(s); }
    if (strstr(e->showIf, "$NAME")) { s = replace_name(e->showIf, e->name); str_copy(e->showIf, s, sizeof e->showIf); free(s); }
    m->dirty = true;
    return m->eventCount++;
}
