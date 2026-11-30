#include "items.h"
#include "scriptparse.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool itemdb_load(ItemDb *db)
{
    char path[512];
    project_path(path, sizeof path, "data/items.txt");
    memset(db, 0, sizeof *db);
    char *text = LoadFileText(path);
    if (!text) {
        TraceLog(LOG_WARNING, "ITEMS: could not load %s", path);
        return false;
    }

    ItemDef *cur = NULL;
    Event *use = NULL;       /* non-NULL while inside a use ... enduse block */
    BlockStack blocks = { .depth = 0 };
    ParseCtx ctx = { "items", 0 };
    int lineNo = 0;
    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        lineNo++;
        char *line = str_trim(raw);
        if (!*line || line[0] == '#') continue;

        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        ctx.lineNo = lineNo;

        if (use) {
            if (!strcmp(kw, "enduse")) {
                script_parse_finish(use, &blocks, &ctx);
                use = NULL;
            } else if (!script_parse_command(use, &blocks, &ctx, kw, rest)) {
                PARSE_WARN(&ctx, "unknown command '%s' in use block", kw);
            }
            continue;
        }

        if (!strcmp(kw, "item")) {
            if (db->count >= MAX_ITEMS) { TraceLog(LOG_WARNING, "ITEMS:%d: too many items", lineNo); cur = NULL; continue; }
            cur = &db->items[db->count++];
            str_copy(cur->id, rest, sizeof cur->id);
            str_copy(cur->name, rest, sizeof cur->name);
            cur->icon = -1;
        } else if (!strcmp(kw, "end")) {
            cur = NULL;
        } else if (!cur) {
            TraceLog(LOG_WARNING, "ITEMS:%d: '%s' outside an item block", lineNo, kw);
        } else if (!strcmp(kw, "name")) {
            str_copy(cur->name, rest, sizeof cur->name);
        } else if (!strcmp(kw, "desc")) {
            str_copy(cur->desc, rest, sizeof cur->desc);
        } else if (!strcmp(kw, "icon")) {
            cur->icon = atoi(rest);
        } else if (!strcmp(kw, "use")) {
            if (cur->use) { TraceLog(LOG_WARNING, "ITEMS:%d: '%s' already has a use block", lineNo, cur->id); continue; }
            use = cur->use = calloc(1, sizeof *use);
            if (!use) continue;
            str_copy(use->name, cur->id, sizeof use->name);
            use->spriteKind = SPRITE_NONE;
            blocks.depth = 0;
        } else {
            TraceLog(LOG_WARNING, "ITEMS:%d: unknown keyword '%s'", lineNo, kw);
        }
    }
    if (use) TraceLog(LOG_WARNING, "ITEMS: use block for '%s' missing 'enduse'", use->name);
    UnloadFileText(text);
    TraceLog(LOG_INFO, "ITEMS: loaded %d item definitions", db->count);
    return true;
}

const ItemDef *itemdb_find(const ItemDb *db, const char *id)
{
    for (int i = 0; i < db->count; i++)
        if (!strcmp(db->items[i].id, id)) return &db->items[i];
    return NULL;
}

void itemdb_free(ItemDb *db)
{
    for (int i = 0; i < db->count; i++) {
        free(db->items[i].use);
        db->items[i].use = NULL;
    }
    db->count = 0;
}
