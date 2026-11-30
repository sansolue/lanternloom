#include "save.h"
#include "pack.h"
#include "game.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAVE_MAGIC "advsave 1"

static void save_dir(char *out, int size)
{
    snprintf(out, (size_t)size, "%s", project_save_dir());
}

void save_slot_path(int slot, char *out, int size)
{
    save_path(out, size, "slot%d.sav", slot + 1);
}

void format_play_time(float seconds, char *out, int size)
{
    int t = (int)seconds;
    snprintf(out, (size_t)size, "%d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
}

bool save_write(const Game *g, int slot)
{
    char dir[512], path[512], tmp[520];
    save_dir(dir, sizeof dir);
    if (!DirectoryExists(dir) && MakeDirectory(dir) != 0) {
        TraceLog(LOG_ERROR, "SAVE: could not create %s", dir);
        return false;
    }
    save_slot_path(slot, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);

    FILE *f = fopen(tmp, "w");
    if (!f) {
        TraceLog(LOG_ERROR, "SAVE: could not write %s", tmp);
        return false;
    }
    const Mover *p = &g->player.mv;
    fprintf(f, "%s\n", SAVE_MAGIC);
    fprintf(f, "title %s\n", g->map.title);
    fprintf(f, "map %s\n", g->map.id);
    fprintf(f, "pos %d %d %s\n", p->x, p->y, dir_name(p->facing));
    fprintf(f, "time %.1f\n", g->playTime);
    for (int i = 0; i < g->flags.count; i++)
        if (g->flags.values[i]) fprintf(f, "flag %s\n", g->flags.names[i]);
    for (int i = 0; i < g->vars.count; i++)
        fprintf(f, "var %s %d\n", g->vars.names[i], g->vars.values[i]);
    for (int i = 0; i < g->inventory.count; i++)
        fprintf(f, "item %s %d\n", g->inventory.slots[i].id, g->inventory.slots[i].count);
    bool ok = fclose(f) == 0;

    /* Write-then-rename so a crash mid-save never corrupts the existing slot. */
    if (!ok || rename(tmp, path) != 0) {
        TraceLog(LOG_ERROR, "SAVE: could not finish writing %s", path);
        remove(tmp);
        return false;
    }
    TraceLog(LOG_INFO, "SAVE: wrote %s", path);
    return true;
}

/* Splits "name ... value" at the last space: the name may contain spaces, the value can't. */
static bool split_last(char *rest, char **name, int *value)
{
    char *sp = strrchr(rest, ' ');
    if (!sp) return false;
    *sp = '\0';
    *name = str_trim(rest);
    *value = atoi(sp + 1);
    return **name != '\0';
}

typedef struct {
    char title[MAX_IDENT];
    char map[MAX_IDENT];
    int x, y;
    Direction dir;
    float time;
    Flags flags;
    Vars vars;
    Inventory inventory;
} SaveData;

static bool read_save(int slot, SaveData *d, char *err, int errSize)
{
    char path[512];
    save_slot_path(slot, path, sizeof path);
    memset(d, 0, sizeof *d);
    if (!FileExists(path)) { snprintf(err, (size_t)errSize, "That slot is empty."); return false; }

    char *text = LoadFileText(path);
    if (!text) { snprintf(err, (size_t)errSize, "Couldn't read the save file."); return false; }

    char *cursor = text, *raw;
    bool header = false, hasPos = false;
    while ((raw = str_next_line(&cursor))) {
        char *line = str_trim(raw);
        if (!*line) continue;
        if (!header) {
            header = !strcmp(line, SAVE_MAGIC);
            if (!header) break;
            continue;
        }
        char kw[16], *name;
        int value;
        char *rest = str_split_word(line, kw, sizeof kw);
        if (!strcmp(kw, "title")) {
            str_copy(d->title, rest, sizeof d->title);
        } else if (!strcmp(kw, "map")) {
            str_copy(d->map, rest, sizeof d->map);
        } else if (!strcmp(kw, "pos")) {
            char dir[16] = "";
            hasPos = sscanf(rest, "%d %d %15s", &d->x, &d->y, dir) >= 2;
            d->dir = dir_parse(dir, DIR_DOWN);
        } else if (!strcmp(kw, "time")) {
            d->time = (float)atof(rest);
        } else if (!strcmp(kw, "flag")) {
            flag_set(&d->flags, rest, true);
        } else if (!strcmp(kw, "var") && split_last(rest, &name, &value)) {
            var_set(&d->vars, name, value);
        } else if (!strcmp(kw, "item") && split_last(rest, &name, &value)) {
            inv_add(&d->inventory, name, value);
        } else {
            TraceLog(LOG_WARNING, "SAVE: ignoring line '%s'", line);
        }
    }
    UnloadFileText(text);

    if (!header || !d->map[0] || !hasPos) {
        snprintf(err, (size_t)errSize, "The save file is damaged.");
        return false;
    }
    return true;
}

bool save_read_info(int slot, SaveInfo *out)
{
    static SaveData d; /* large; not reentrant, which is fine for the UI */
    char err[64];
    memset(out, 0, sizeof *out);
    if (!read_save(slot, &d, err, sizeof err)) return false;
    out->exists = true;
    str_copy(out->title, d.title[0] ? d.title : d.map, sizeof out->title);
    out->playTime = d.time;
    char path[512];
    save_slot_path(slot, path, sizeof path);
    out->modTime = GetFileModTime(path);
    return true;
}

int save_latest_slot(const SaveInfo slots[SAVE_SLOTS])
{
    int best = -1;
    for (int i = 0; i < SAVE_SLOTS; i++)
        if (slots[i].exists && (best < 0 || slots[i].modTime > slots[best].modTime)) best = i;
    return best;
}

bool save_load(Game *g, int slot, char *err, int errSize)
{
    static SaveData d;
    if (!read_save(slot, &d, err, errSize)) return false;

    char mapPath[512];
    project_path(mapPath, sizeof mapPath, "maps/%s.map", d.map);
    if (!asset_exists(mapPath)) {
        snprintf(err, (size_t)errSize, "Saved map '%s' no longer exists.", d.map);
        return false;
    }

    g->flags = d.flags;
    g->vars = d.vars;
    g->inventory = d.inventory;
    g->playTime = d.time;

    /* Drop anything in progress, then travel to the saved spot with the usual fade. */
    memset(&g->script, 0, sizeof g->script);
    g->dialogue.active = false;
    g->choice.active = false;
    g->inventoryMenu.open = false;
    game_request_warp(g, d.map, d.x, d.y, d.dir);
    g->warp.leaveHandled = true; /* loading a save isn't "leaving" the current map */
    g->queueCount = 0;
    TraceLog(LOG_INFO, "SAVE: loaded slot %d (%s)", slot + 1, d.map);
    return true;
}
