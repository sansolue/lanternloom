#include "edmodel.h"
#include "assets.h"
#include "util.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void set_err(char *err, int size, const char *fmt, ...)
{
    if (!err) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, (size_t)size, fmt, ap);
    va_end(ap);
}

void sanitize_ident(char *s)
{
    char *o = s;
    for (char *p = s; *p; p++) {
        if (isalnum((unsigned char)*p) || *p == '_') *o++ = *p;
        else if (*p == ' ' || *p == '-') *o++ = '_';
    }
    *o = '\0';
}

bool copy_file(const char *src, const char *dst)
{
    int size = 0;
    unsigned char *data = LoadFileData(src, &size);
    if (!data && !(FileExists(src) && GetFileLength(src) == 0)) return false;
    const char *dir = GetDirectoryPath(dst);
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    bool ok = SaveFileData(dst, data ? data : (unsigned char *)"", size);
    if (data) UnloadFileData(data);
    return ok;
}

/* Lists files in <root>/<subdir> with the given extension; writes base names (no extension). */
static int list_files(const char *subdir, const char *ext, char names[][MAX_IDENT], int max)
{
    char dir[512];
    project_path(dir, sizeof dir, "%s", subdir);
    if (!DirectoryExists(dir)) return 0;
    FilePathList list = LoadDirectoryFilesEx(dir, ext, false);
    int n = 0;
    for (unsigned i = 0; i < list.count && n < max; i++) {
        if (!IsFileExtension(list.paths[i], ext)) continue;
        str_copy(names[n], GetFileNameWithoutExt(list.paths[i]), MAX_IDENT);
        n++;
    }
    UnloadDirectoryFiles(list);
    /* stable alphabetical order */
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--) {
            char t[MAX_IDENT];
            memcpy(t, names[j], MAX_IDENT);
            memcpy(names[j], names[j - 1], MAX_IDENT);
            memcpy(names[j - 1], t, MAX_IDENT);
        }
    return n;
}

/* ------------------------------------------------------------------ */
/* Items                                                              */
/* ------------------------------------------------------------------ */

static void load_items(EdProject *p)
{
    char path[512];
    project_path(path, sizeof path, "data/items.txt");
    p->itemCount = 0;
    char *text = LoadFileText(path);
    if (!text) return;

    EdItem *cur = NULL;
    bool inUse = false;
    char *useBuf = NULL;
    size_t useLen = 0;
    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        char tmp[1024];
        str_copy(tmp, raw, sizeof tmp);
        char *line = str_trim(tmp);
        if (inUse) {
            if (!strcmp(line, "enduse")) {
                inUse = false;
                /* dedent by the smallest indentation */
                int minInd = 1 << 20;
                for (char *q = useBuf; q && *q;) {
                    int n = 0;
                    while (q[n] == ' ') n++;
                    if (q[n] && q[n] != '\n' && n < minInd) minInd = n;
                    char *nl = strchr(q, '\n');
                    q = nl ? nl + 1 : q + strlen(q);
                }
                size_t outLen = 0;
                char *out = malloc(useLen + 1);
                for (char *q = useBuf; q && *q;) {
                    int n = 0;
                    while (n < minInd && q[n] == ' ') n++;
                    q += n;
                    while (*q && *q != '\n') out[outLen++] = *q++;
                    if (*q == '\n') out[outLen++] = *q++;
                }
                while (outLen && out[outLen - 1] == '\n') outLen--;
                out[outLen] = '\0';
                if (cur) { free(cur->use); cur->use = out; } else free(out);
                free(useBuf);
                useBuf = NULL;
                useLen = 0;
                continue;
            }
            str_rtrim(raw);
            size_t n = strlen(raw);
            useBuf = realloc(useBuf, useLen + n + 2);
            memcpy(useBuf + useLen, raw, n);
            useLen += n;
            useBuf[useLen++] = '\n';
            useBuf[useLen] = '\0';
            continue;
        }
        if (!*line || line[0] == '#') continue;
        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        if (!strcmp(kw, "item")) {
            if (p->itemCount >= MAX_PROJECT_ITEMS) { cur = NULL; continue; }
            cur = &p->items[p->itemCount++];
            memset(cur, 0, sizeof *cur);
            str_copy(cur->id, rest, sizeof cur->id);
            str_copy(cur->name, rest, sizeof cur->name);
            cur->icon = -1;
        } else if (!strcmp(kw, "end")) cur = NULL;
        else if (!cur) continue;
        else if (!strcmp(kw, "name")) str_copy(cur->name, rest, sizeof cur->name);
        else if (!strcmp(kw, "desc")) str_copy(cur->desc, rest, sizeof cur->desc);
        else if (!strcmp(kw, "icon")) cur->icon = atoi(rest);
        else if (!strcmp(kw, "use")) inUse = true;
    }
    free(useBuf);
    UnloadFileText(text);
}

static bool save_items(const EdProject *p)
{
    char path[512], dir[512];
    project_path(dir, sizeof dir, "data");
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    project_path(path, sizeof path, "data/items.txt");
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# item <id> / name / desc / icon <index into sprites/items.png> / use ... enduse / end\n");
    for (int i = 0; i < p->itemCount; i++) {
        const EdItem *it = &p->items[i];
        fprintf(f, "\nitem %s\n", it->id);
        fprintf(f, "  name %s\n", it->name);
        if (it->desc[0]) fprintf(f, "  desc %s\n", it->desc);
        if (it->icon >= 0) fprintf(f, "  icon %d\n", it->icon);
        if (it->use && it->use[0]) {
            fprintf(f, "  use\n");
            const char *q = it->use;
            while (*q) {
                const char *nl = strchr(q, '\n');
                int n = nl ? (int)(nl - q) : (int)strlen(q);
                if (n) fprintf(f, "    %.*s\n", n, q);
                else fprintf(f, "\n");
                if (!nl) break;
                q = nl + 1;
            }
            fprintf(f, "  enduse\n");
        }
        fprintf(f, "end\n");
    }
    return fclose(f) == 0;
}

int project_add_item(EdProject *p, const char *id)
{
    if (p->itemCount >= MAX_PROJECT_ITEMS) return -1;
    EdItem *it = &p->items[p->itemCount];
    memset(it, 0, sizeof *it);
    str_copy(it->id, id, sizeof it->id);
    str_copy(it->name, id, sizeof it->name);
    it->icon = -1;
    p->itemsDirty = true;
    return p->itemCount++;
}

void project_delete_item(EdProject *p, int index)
{
    if (index < 0 || index >= p->itemCount) return;
    free(p->items[index].use);
    memmove(&p->items[index], &p->items[index + 1], sizeof p->items[0] * (size_t)(p->itemCount - index - 1));
    p->itemCount--;
    p->itemsDirty = true;
}

/* ------------------------------------------------------------------ */
/* Open / save / close                                                */
/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/* Event templates                                                    */
/* ------------------------------------------------------------------ */

static void load_templates(EdProject *p)
{
    p->templateCount = 0;
    char path[512];
    project_path(path, sizeof path, "data/templates.txt");
    if (!FileExists(path)) return;
    char *text = LoadFileText(path);
    if (!text) return;
    /* reuse the map parser: templates are event blocks */
    size_t n = strlen(text);
    char *src = malloc(n + 32);
    snprintf(src, n + 32, "layer ground\n.\nend\n%s\n", text);
    EdMap tmp = { 0 };
    if (edmap_parse(&tmp, "templates", src))
        for (int i = 0; i < tmp.eventCount && p->templateCount < MAX_TEMPLATES; i++) {
            EdEvent *t = &p->templates[p->templateCount++];
            memset(t, 0, sizeof *t);
            edevent_copy(t, &tmp.events[i]);
            t->x = t->y = 0;
        }
    edmap_free(&tmp);
    free(src);
    UnloadFileText(text);
}

static bool save_templates(const EdProject *p)
{
    char path[512], dir[512];
    project_path(dir, sizeof dir, "data");
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    project_path(path, sizeof path, "data/templates.txt");
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# Event templates for the editor's right-click \"New ...\" menu.\n");
    fprintf(f, "# Each is an ordinary event block; $NAME in a script becomes the new event's name.\n");
    for (int i = 0; i < p->templateCount; i++) {
        char *text = edevent_to_text(&p->templates[i]);
        fprintf(f, "\n%s", text);
        free(text);
    }
    return fclose(f) == 0;
}

/* "opened_Chest_2" -> "opened_$NAME" when the event is Chest_2: identifiers that end in
 * "_<event name>" become per-copy again. Plain words (e.g. dialogue) are left alone. */
static char *generalize_script(const char *script, const char *name)
{
    size_t nl = strlen(name), len = strlen(script);
    char *out = malloc(len * 2 + 16), *o = out;
    const char *q = script;
    while (*q) {
        bool ident = (isalnum((unsigned char)q[0]) || q[0] == '_');
        if (q[0] == '_' && !strncmp(q + 1, name, nl) && !(isalnum((unsigned char)q[1 + nl]) || q[1 + nl] == '_') && q > script &&
            (isalnum((unsigned char)q[-1]) || q[-1] == '_')) {
            memcpy(o, "_$NAME", 6);
            o += 6;
            q += 1 + nl;
            continue;
        }
        (void)ident;
        *o++ = *q++;
    }
    *o = '\0';
    return out;
}

int project_add_template(EdProject *p, const EdEvent *e, const char *rawName)
{
    char name[MAX_IDENT];
    str_copy(name, rawName, sizeof name);
    sanitize_ident(name);
    if (!name[0]) str_copy(name, "Template", sizeof name);
    int at = -1;
    for (int i = 0; i < p->templateCount; i++) if (!strcmp(p->templates[i].name, name)) at = i; /* replace same name */
    if (at < 0) {
        if (p->templateCount >= MAX_TEMPLATES) return -1;
        at = p->templateCount++;
        memset(&p->templates[at], 0, sizeof p->templates[at]);
    }
    edevent_copy(&p->templates[at], e);
    char *general = generalize_script(e->script ? e->script : "", e->name);
    edevent_set_script(&p->templates[at], general);
    free(general);
    str_copy(p->templates[at].name, name, sizeof p->templates[at].name);
    p->templates[at].x = p->templates[at].y = 0;
    p->templatesDirty = true;
    return at;
}

void project_delete_template(EdProject *p, int index)
{
    if (index < 0 || index >= p->templateCount) return;
    edevent_free(&p->templates[index]);
    memmove(&p->templates[index], &p->templates[index + 1], sizeof p->templates[0] * (size_t)(p->templateCount - index - 1));
    p->templateCount--;
    p->templatesDirty = true;
}

const char *project_template_missing(const EdProject *p, int index)
{
    const EdEvent *t = &p->templates[index];
    if (t->spriteKind == SPRITE_NONE) return "";
    for (int i = 0; i < p->spriteCount; i++) if (!strcmp(p->sprites[i], t->sprite)) return "";
    static char msg[64];
    snprintf(msg, sizeof msg, "needs sprites/%s.png", t->sprite);
    return msg;
}

static const char *AUDIO_EXTS = ".ogg;.mp3;.wav;.qoa";

static int list_audio(const char *subdir, char names[][MAX_IDENT], int max)
{
    char dir[512];
    project_path(dir, sizeof dir, "%s", subdir);
    if (!DirectoryExists(dir)) return 0;
    FilePathList list = LoadDirectoryFilesEx(dir, AUDIO_EXTS, false);
    int n = 0;
    for (unsigned i = 0; i < list.count && n < max; i++) {
        if (!IsFileExtension(list.paths[i], AUDIO_EXTS)) continue;
        const char *base = GetFileNameWithoutExt(list.paths[i]);
        bool dup = false;  /* the same name in two formats: list once */
        for (int k = 0; k < n; k++) if (!strcmp(names[k], base)) dup = true;
        if (!dup) str_copy(names[n++], base, MAX_IDENT);
    }
    UnloadDirectoryFiles(list);
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && strcmp(names[j - 1], names[j]) > 0; j--) {
            char t[MAX_IDENT];
            memcpy(t, names[j], MAX_IDENT); memcpy(names[j], names[j - 1], MAX_IDENT); memcpy(names[j - 1], t, MAX_IDENT);
        }
    return n;
}

void project_scan_audio(EdProject *p)
{
    p->musicCount = list_audio("audio/music", p->music, MAX_PROJECT_SPRITES);
    p->soundCount = list_audio("audio/sfx", p->sounds, MAX_PROJECT_SPRITES);
}

bool project_import_audio(EdProject *p, const char *srcPath, bool music, char *outName, int outSize, char *err, int errSize)
{
    if (!IsFileExtension(srcPath, AUDIO_EXTS)) { set_err(err, errSize, "Audio must be .ogg, .mp3, .wav or .qoa."); return false; }
    if (!FileExists(srcPath)) { set_err(err, errSize, "File not found: %s", srcPath); return false; }
    char dst[512];
    project_path(dst, sizeof dst, "audio/%s/%s", music ? "music" : "sfx", GetFileName(srcPath));
    if (strcmp(dst, srcPath) && !copy_file(srcPath, dst)) { set_err(err, errSize, "Couldn't copy to %s", dst); return false; }
    if (outName) str_copy(outName, GetFileNameWithoutExt(srcPath), (size_t)outSize);
    project_scan_audio(p);
    return true;
}

void project_scan_sprites(EdProject *p)
{
    p->spriteCount = list_files("sprites", ".png", p->sprites, MAX_PROJECT_SPRITES);
    p->faceCount = list_files("sprites/faces", ".png", p->faces, MAX_PROJECT_SPRITES);
}

bool project_open(EdProject *p, const char *root, char *err, int errSize)
{
    char mapsDir[512];
    snprintf(mapsDir, sizeof mapsDir, "%s/maps", root);
    if (!DirectoryExists(mapsDir)) {
        set_err(err, errSize, "Not a project folder (no maps/ inside): %s", root);
        return false;
    }
    project_close(p);
    memset(p, 0, sizeof *p);
    str_copy(p->root, root, sizeof p->root);
    project_set_root(root);
    assets_unload_all();

    config_load(&p->config);

    static char names[MAX_PROJECT_MAPS][MAX_IDENT];
    int n = list_files("maps", ".map", names, MAX_PROJECT_MAPS);
    for (int i = 0; i < n; i++) {
        char path[512];
        project_path(path, sizeof path, "maps/%s.map", names[i]);
        char *text = LoadFileText(path);
        if (!text) continue;
        EdMap *m = calloc(1, sizeof *m);
        if (edmap_parse(m, names[i], text)) { str_copy(m->savedId, names[i], sizeof m->savedId); p->maps[p->mapCount++] = m; }
        else { edmap_free(m); free(m); TraceLog(LOG_WARNING, "EDITOR: couldn't parse map %s", names[i]); }
        UnloadFileText(text);
    }

    static char tsNames[MAX_PROJECT_TILESETS][MAX_IDENT];
    int tn = list_files("tilesets", ".tileset", tsNames, MAX_PROJECT_TILESETS);
    for (int i = 0; i < tn; i++)
        if (tileset_load(&p->tilesets[p->tilesetCount], tsNames[i])) p->tilesetCount++;

    load_items(p);
    project_scan_sprites(p);
    project_scan_audio(p);
    status_load(&p->status);
    quests_load(&p->quests);
    load_templates(p);
    return true;
}

void project_close(EdProject *p)
{
    for (int i = 0; i < p->mapCount; i++) { edmap_free(p->maps[i]); free(p->maps[i]); }
    for (int i = 0; i < p->itemCount; i++) free(p->items[i].use);
    for (int i = 0; i < p->templateCount; i++) edevent_free(&p->templates[i]);
    p->mapCount = p->itemCount = p->tilesetCount = p->templateCount = 0;
}

bool project_dirty(const EdProject *p)
{
    if (p->configDirty || p->itemsDirty || p->statusDirty || p->templatesDirty || p->questsDirty) return true;
    for (int i = 0; i < p->mapCount; i++)
        if (p->maps[i]->dirty || strcmp(p->maps[i]->savedId, p->maps[i]->id)) return true;
    for (int i = 0; i < p->tilesetCount; i++) if (p->tilesetDirty[i]) return true;
    return false;
}

/* ------------------------------------------------------------------ */
/* Renaming maps                                                      */
/* ------------------------------------------------------------------ */

/* Rewrites map references in script text, keeping its formatting:
 *   warp <map> ...      and      if / ifnot leaving <map>
 * Returns the number of references found; with newId == NULL it only counts. */
static int rewrite_refs(char **script, const char *oldId, const char *newId)
{
    if (!*script || !**script) return 0;
    const char *src = *script;
    size_t cap = strlen(src) * 2 + 64, n = 0;
    char *out = newId ? malloc(cap) : NULL;
    int count = 0;
    while (*src) {
        const char *eol = strchr(src, '\n');
        size_t len = eol ? (size_t)(eol - src) : strlen(src);
        char line[1024];
        snprintf(line, sizeof line, "%.*s", (int)len, src);

        /* locate the word that names a map, if any */
        const char *p = line;
        while (*p == ' ') p++;
        const char *target = NULL;
        size_t tlen = 0;
        char w1[32] = "", w2[32] = "";
        int a = 0, b = 0;
        sscanf(p, "%31s%n %31s%n", w1, &a, w2, &b);
        if (!strcmp(w1, "warp")) {
            target = p + a;
        } else if ((!strcmp(w1, "if") || !strcmp(w1, "ifnot")) && !strcmp(w2, "leaving")) {
            target = p + b;
        }
        if (target) {
            while (*target == ' ') target++;
            while (target[tlen] && target[tlen] != ' ') tlen++;
            if (tlen != strlen(oldId) || strncmp(target, oldId, tlen)) target = NULL;
        }

        if (target) count++;
        if (out) {
            size_t need = n + len + strlen(newId) + 2;
            if (need > cap) { cap = need * 2; out = realloc(out, cap); }
            /* copy from the original text (the `line` copy is only for matching) */
            if (target) {
                size_t pre = (size_t)(target - line);
                memcpy(out + n, src, pre); n += pre;
                memcpy(out + n, newId, strlen(newId)); n += strlen(newId);
                memcpy(out + n, src + pre + tlen, len - pre - tlen); n += len - pre - tlen;
            } else {
                memcpy(out + n, src, len); n += len;
            }
            if (eol) out[n++] = '\n';
        }
        if (!eol) break;
        src = eol + 1;
    }
    if (out) {
        out[n] = '\0';
        if (count) { free(*script); *script = out; }
        else free(out);
    }
    return count;
}

/* Applies rewrite_refs to every script in the project; marks changed maps/items dirty. */
static int rewrite_all(EdProject *p, const char *oldId, const char *newId, int *places)
{
    int total = 0;
    *places = 0;
    for (int i = 0; i < p->mapCount; i++) {
        EdMap *m = p->maps[i];
        int before = total;
        for (int e = 0; e < m->eventCount; e++) total += rewrite_refs(&m->events[e].script, oldId, newId);
        total += rewrite_refs(&m->onEnter, oldId, newId);
        total += rewrite_refs(&m->onLeave, oldId, newId);
        if (total > before) { (*places)++; if (newId) m->dirty = true; }
    }
    int before = total;
    for (int i = 0; i < p->itemCount; i++) total += rewrite_refs(&p->items[i].use, oldId, newId);
    if (total > before) { (*places)++; if (newId) p->itemsDirty = true; }
    return total;
}

void project_count_map_refs(const EdProject *p, const char *id, int *scriptRefs, int *places, int *settings)
{
    /* rewrite_all only reads when newId is NULL */
    *scriptRefs = rewrite_all((EdProject *)p, id, NULL, places);
    *settings = !strcmp(p->config.startMap, id) + !strcmp(p->config.titleMap, id);
    for (int i = 0; i < p->mapCount; i++) if (!strcmp(p->maps[i]->parent, id)) (*settings)++;
}

/* Points save files that were made on the old map at the new one. */
static void update_save_files(const char *oldId, const char *newId)
{
    char dir[512];
    project_path(dir, sizeof dir, "saves");
    if (!DirectoryExists(dir)) return;
    FilePathList list = LoadDirectoryFilesEx(dir, ".sav", false);
    char want[MAX_IDENT + 8];
    snprintf(want, sizeof want, "map %s", oldId);
    for (unsigned i = 0; i < list.count; i++) {
        char *text = LoadFileText(list.paths[i]);
        if (!text) continue;
        size_t len = strlen(text);
        char *out = malloc(len + strlen(newId) + 16), *o = out;
        bool changed = false;
        for (char *line = text; *line;) {
            char *eol = strchr(line, '\n');
            size_t n = eol ? (size_t)(eol - line) : strlen(line);
            if (n == strlen(want) && !strncmp(line, want, n)) { o += sprintf(o, "map %s", newId); changed = true; }
            else { memcpy(o, line, n); o += n; }
            if (!eol) break;
            *o++ = '\n';
            line = eol + 1;
        }
        *o = '\0';
        if (changed) SaveFileText(list.paths[i], out);
        free(out);
        UnloadFileText(text);
    }
    UnloadDirectoryFiles(list);
}

static bool same_ignoring_case(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return *a == *b;
}

int project_rename_map(EdProject *p, int index, const char *rawId, char *err, int errSize)
{
    if (index < 0 || index >= p->mapCount) return -1;
    char newId[MAX_IDENT], oldId[MAX_IDENT];
    str_copy(newId, rawId, sizeof newId);
    sanitize_ident(newId);
    str_copy(oldId, p->maps[index]->id, sizeof oldId);
    if (!newId[0]) { set_err(err, errSize, "The name can't be empty."); return -1; }
    if (!strcmp(newId, oldId)) return index;
    /* macOS and Windows disks ignore case, so "Cave" and "cave" would be the same file. */
    for (int i = 0; i < p->mapCount; i++)
        if (i != index && same_ignoring_case(p->maps[i]->id, newId)) {
            set_err(err, errSize, "A map called '%s' already exists.", p->maps[i]->id);
            return -1;
        }

    int places;
    rewrite_all(p, oldId, newId, &places);
    if (!strcmp(p->config.startMap, oldId)) { str_copy(p->config.startMap, newId, sizeof p->config.startMap); p->configDirty = true; }
    if (!strcmp(p->config.titleMap, oldId)) { str_copy(p->config.titleMap, newId, sizeof p->config.titleMap); p->configDirty = true; }

    for (int i = 0; i < p->mapCount; i++)
        if (!strcmp(p->maps[i]->parent, oldId)) { str_copy(p->maps[i]->parent, newId, sizeof p->maps[i]->parent); p->maps[i]->dirty = true; }

    EdMap *m = p->maps[index];
    str_copy(m->id, newId, sizeof m->id);
    m->dirty = true;

    /* keep the list sorted */
    memmove(&p->maps[index], &p->maps[index + 1], sizeof p->maps[0] * (size_t)(p->mapCount - index - 1));
    p->mapCount--;
    int at = p->mapCount;
    while (at > 0 && strcmp(p->maps[at - 1]->id, newId) > 0) { p->maps[at] = p->maps[at - 1]; at--; }
    p->maps[at] = m;
    p->mapCount++;
    return at;
}

int project_save(EdProject *p, char *err, int errSize)
{
    int written = 0;
    project_set_root(p->root);
    for (int i = 0; i < p->mapCount; i++) {
        EdMap *m = p->maps[i];
        if (!m->dirty && !strcmp(m->savedId, m->id)) continue;
        char oldId[MAX_IDENT];
        str_copy(oldId, m->savedId, sizeof oldId);
        if (!edmap_save(m)) { set_err(err, errSize, "Couldn't write map %s", m->id); return -1; }
        if (oldId[0] && strcmp(oldId, m->id)) update_save_files(oldId, m->id);
        written++;
    }
    for (int i = 0; i < p->tilesetCount; i++) {
        if (!p->tilesetDirty[i]) continue;
        if (!tileset_save(&p->tilesets[i])) { set_err(err, errSize, "Couldn't write tileset %s", p->tilesets[i].name); return -1; }
        p->tilesetDirty[i] = false;
        written++;
    }
    if (p->itemsDirty) {
        if (!save_items(p)) { set_err(err, errSize, "Couldn't write data/items.txt"); return -1; }
        p->itemsDirty = false;
        written++;
    }
    if (p->questsDirty) {
        if (!quests_save(&p->quests)) { set_err(err, errSize, "Couldn't write data/quests.txt"); return -1; }
        p->questsDirty = false;
        written++;
    }
    if (p->templatesDirty) {
        if (!save_templates(p)) { set_err(err, errSize, "Couldn't write data/templates.txt"); return -1; }
        p->templatesDirty = false;
        written++;
    }
    if (p->statusDirty) {
        if (!status_save(&p->status)) { set_err(err, errSize, "Couldn't write data/status.txt"); return -1; }
        p->statusDirty = false;
        written++;
    }
    if (p->configDirty) {
        if (!config_save(&p->config)) { set_err(err, errSize, "Couldn't write data/game.txt"); return -1; }
        p->configDirty = false;
        written++;
    }
    return written;
}

/* ------------------------------------------------------------------ */
/* Maps & tilesets                                                    */
/* ------------------------------------------------------------------ */

int project_find_map(const EdProject *p, const char *id)
{
    for (int i = 0; i < p->mapCount; i++) if (!strcmp(p->maps[i]->id, id)) return i;
    return -1;
}

int project_find_tileset(const EdProject *p, const char *name)
{
    for (int i = 0; i < p->tilesetCount; i++) if (!strcmp(p->tilesets[i].name, name)) return i;
    return -1;
}

static char first_tile_char(const Tileset *ts)
{
    if (ts->defs['.'].defined) return '.';
    for (int c = 33; c < 127; c++) if (ts->defs[c].defined && !ts->defs[c].solid) return (char)c;
    for (int c = 33; c < 127; c++) if (ts->defs[c].defined) return (char)c;
    return '\0';
}

/* ------------------------------------------------------------------ */
/* Map tree                                                           */
/* ------------------------------------------------------------------ */

int project_map_parent(const EdProject *p, int index)
{
    const char *parent = p->maps[index]->parent;
    if (!parent[0]) return -1;
    int pi = project_find_map(p, parent);
    if (pi < 0 || pi == index) return -1;
    /* a loop (a -> b -> a) would hide both maps; treat the map as top level instead */
    int cur = pi;
    for (int guard = 0; guard <= p->mapCount; guard++) {
        if (cur == index) return -1;
        const char *pp = p->maps[cur]->parent;
        if (!pp[0]) return pi;
        cur = project_find_map(p, pp);
        if (cur < 0) return pi;
    }
    return -1;
}

bool project_is_ancestor(const EdProject *p, int ancestor, int index)
{
    for (int cur = index, guard = 0; cur >= 0 && guard <= p->mapCount; guard++) {
        if (cur == ancestor) return true;
        cur = project_map_parent(p, cur);
    }
    return false;
}

bool project_map_has_children(const EdProject *p, int index)
{
    for (int i = 0; i < p->mapCount; i++) if (i != index && project_map_parent(p, i) == index) return true;
    return false;
}

static void tree_visit(const EdProject *p, const int *parents, int i, int d, bool showAll, int *order, int *depth, int *n)
{
    order[*n] = i;
    depth[*n] = d;
    (*n)++;
    if (p->maps[i]->collapsed && !showAll) return;
    for (int j = 0; j < p->mapCount; j++)       /* maps[] is sorted, so children come out sorted */
        if (parents[j] == i) tree_visit(p, parents, j, d + 1, showAll, order, depth, n);
}

int project_map_tree(const EdProject *p, bool showAll, int *order, int *depth, bool *hasKids)
{
    int parents[MAX_PROJECT_MAPS];
    for (int i = 0; i < p->mapCount; i++) parents[i] = project_map_parent(p, i);
    if (hasKids) {
        for (int i = 0; i < p->mapCount; i++) hasKids[i] = false;
        for (int i = 0; i < p->mapCount; i++) if (parents[i] >= 0) hasKids[parents[i]] = true;
    }
    int n = 0;
    for (int i = 0; i < p->mapCount; i++)
        if (parents[i] < 0) tree_visit(p, parents, i, 0, showAll, order, depth, &n);
    return n;
}

bool project_set_parent(EdProject *p, int index, int parentIndex, char *err, int errSize)
{
    EdMap *m = p->maps[index];
    if (parentIndex >= 0 && project_is_ancestor(p, index, parentIndex)) {
        set_err(err, errSize, "'%s' can't go inside itself or one of its own sub-maps.", m->id);
        return false;
    }
    const char *newParent = parentIndex >= 0 ? p->maps[parentIndex]->id : "";
    if (!strcmp(m->parent, newParent)) return true;
    edmap_checkpoint(m);
    str_copy(m->parent, newParent, sizeof m->parent);
    m->dirty = true;
    if (parentIndex >= 0) p->maps[parentIndex]->collapsed = false; /* show where it went */
    return true;
}

int project_add_map(EdProject *p, const char *rawId, int w, int h, const char *tileset, const char *parent, char *err, int errSize)
{
    char id[MAX_IDENT];
    str_copy(id, rawId, sizeof id);
    sanitize_ident(id);
    if (!id[0]) { set_err(err, errSize, "Map name can't be empty."); return -1; }
    if (project_find_map(p, id) >= 0) { set_err(err, errSize, "A map called '%s' already exists.", id); return -1; }
    if (p->mapCount >= MAX_PROJECT_MAPS) { set_err(err, errSize, "Too many maps."); return -1; }
    int ts = project_find_tileset(p, tileset);
    char fill = ts >= 0 ? first_tile_char(&p->tilesets[ts]) : '.';
    EdMap *m = calloc(1, sizeof *m);
    edmap_init(m, id, w, h, tileset, fill);
    m->hasStart = true;
    m->startX = w / 2;
    m->startY = h / 2;
    if (parent && parent[0] && project_find_map(p, parent) >= 0) {
        str_copy(m->parent, parent, sizeof m->parent);
        p->maps[project_find_map(p, parent)]->collapsed = false;
    }
    m->dirty = true;
    /* keep the list sorted */
    int at = p->mapCount;
    while (at > 0 && strcmp(p->maps[at - 1]->id, id) > 0) { p->maps[at] = p->maps[at - 1]; at--; }
    p->maps[at] = m;
    p->mapCount++;
    return at;
}

bool project_delete_map(EdProject *p, int index, char *err, int errSize)
{
    if (index < 0 || index >= p->mapCount) return false;
    char path[512];
    const EdMap *dm = p->maps[index];
    project_path(path, sizeof path, "maps/%s.map", dm->savedId[0] ? dm->savedId : dm->id);
    if (dm->savedId[0] && FileExists(path) && remove(path) != 0) { set_err(err, errSize, "Couldn't delete %s", path); return false; }
    for (int i = 0; i < p->mapCount; i++) {
        EdMap *c = p->maps[i];
        if (i == index || strcmp(c->parent, dm->id)) continue;
        str_copy(c->parent, dm->parent, sizeof c->parent);   /* move children up a level */
        c->dirty = true;
    }
    edmap_free(p->maps[index]);
    free(p->maps[index]);
    memmove(&p->maps[index], &p->maps[index + 1], sizeof p->maps[0] * (size_t)(p->mapCount - index - 1));
    p->mapCount--;
    return true;
}

int project_add_tileset(EdProject *p, const char *rawName, const char *imageFile, int tileSize, char *err, int errSize)
{
    char name[MAX_IDENT];
    str_copy(name, rawName, sizeof name);
    sanitize_ident(name);
    if (!name[0]) { set_err(err, errSize, "Tileset name can't be empty."); return -1; }
    if (project_find_tileset(p, name) >= 0) { set_err(err, errSize, "A tileset called '%s' already exists.", name); return -1; }
    if (p->tilesetCount >= MAX_PROJECT_TILESETS) { set_err(err, errSize, "Too many tilesets."); return -1; }
    int i = p->tilesetCount++;
    Tileset *ts = &p->tilesets[i];
    memset(ts, 0, sizeof *ts);
    str_copy(ts->name, name, sizeof ts->name);
    snprintf(ts->image, sizeof ts->image, "tilesets/%s", imageFile);
    ts->tileSize = tileSize > 0 ? tileSize : TILE_SIZE;
    p->tilesetDirty[i] = true;
    return i;
}

bool project_delete_tileset(EdProject *p, int index, char *err, int errSize)
{
    if (index < 0 || index >= p->tilesetCount) return false;
    for (int i = 0; i < p->mapCount; i++)
        if (!strcmp(p->maps[i]->tileset, p->tilesets[index].name)) {
            set_err(err, errSize, "Map '%s' still uses this tileset.", p->maps[i]->id);
            return false;
        }
    char path[512];
    project_path(path, sizeof path, "tilesets/%s.tileset", p->tilesets[index].name);
    if (FileExists(path)) remove(path);
    memmove(&p->tilesets[index], &p->tilesets[index + 1], sizeof p->tilesets[0] * (size_t)(p->tilesetCount - index - 1));
    memmove(&p->tilesetDirty[index], &p->tilesetDirty[index + 1], sizeof p->tilesetDirty[0] * (size_t)(p->tilesetCount - index - 1));
    p->tilesetCount--;
    return true;
}

bool project_import_png(EdProject *p, const char *srcPath, const char *subdir, char *outName, int outSize, char *err, int errSize)
{
    if (!IsFileExtension(srcPath, ".png")) { set_err(err, errSize, "Only .png files can be imported."); return false; }
    if (!FileExists(srcPath)) { set_err(err, errSize, "File not found: %s", srcPath); return false; }
    char dst[512];
    project_path(dst, sizeof dst, "%s/%s", subdir, GetFileName(srcPath));
    if (strcmp(dst, srcPath) && !copy_file(srcPath, dst)) { set_err(err, errSize, "Couldn't copy to %s", dst); return false; }
    char rel[256];
    snprintf(rel, sizeof rel, "%s/%s", subdir, GetFileName(srcPath));
    assets_forget(rel);
    if (outName) str_copy(outName, GetFileName(srcPath), (size_t)outSize);
    if (!strncmp(subdir, "sprites", 7)) project_scan_sprites(p);
    return true;
}

/* ------------------------------------------------------------------ */
/* New projects                                                       */
/* ------------------------------------------------------------------ */

static bool copy_tree(const char *src, const char *dst, const char *skipDir)
{
    FilePathList list = LoadDirectoryFilesEx(src, NULL, true);
    bool ok = true;
    size_t srcLen = strlen(src);
    for (unsigned i = 0; i < list.count; i++) {
        const char *rel = list.paths[i] + srcLen;
        while (*rel == '/' || *rel == '\\') rel++;
        if (skipDir && !strncmp(rel, skipDir, strlen(skipDir))) continue;
        if (DirectoryExists(list.paths[i])) continue;
        char out[1024];
        snprintf(out, sizeof out, "%s/%s", dst, rel);
        if (!copy_file(list.paths[i], out)) ok = false;
    }
    UnloadDirectoryFiles(list);
    return ok;
}

static char sampleDir[1024];
static bool packaged;

static void find_sample(void)
{
    if (sampleDir[0]) return;
    const char *app = GetApplicationDirectory();   /* ends with a separator */
    const char *candidates[] = { "sample", "../Resources/sample" };
    for (int i = 0; i < 2; i++) {
        char game[1200];
        snprintf(sampleDir, sizeof sampleDir, "%s%s", app, candidates[i]);
        snprintf(game, sizeof game, "%s/data/game.txt", sampleDir);
        if (FileExists(game)) { packaged = true; return; }
    }
    str_copy(sampleDir, ASSETS_PATH, sizeof sampleDir);
}

const char *project_sample_dir(void) { find_sample(); return sampleDir; }
bool editor_is_packaged(void) { find_sample(); return packaged; }

bool project_create(const char *root, const char *title, ProjectTemplate tmpl, char *err, int errSize)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/maps", root);
    if (DirectoryExists(path)) { set_err(err, errSize, "There's already a project in %s", root); return false; }
    if (MakeDirectory(root) != 0 && !DirectoryExists(root)) { set_err(err, errSize, "Couldn't create %s", root); return false; }

    const char *sample = project_sample_dir();
    if (tmpl == TEMPLATE_SAMPLE) {
        if (!copy_tree(sample, root, "saves")) { set_err(err, errSize, "Couldn't copy the sample project."); return false; }
    } else {
        /* Starter kit: the sample tileset and a few sprites, plus one empty map. */
        static const char *files[] = {
            "tilesets/world.tileset", "tilesets/world.png",
            "sprites/player.png", "sprites/items.png", "sprites/chest.png", "sprites/sign.png",
            "sprites/villager.png",
            "audio/sfx/blip.wav", "audio/sfx/cursor.wav", "audio/sfx/confirm.wav", "audio/sfx/cancel.wav",
            "audio/sfx/chest.wav", "audio/sfx/door.wav", "audio/sfx/coin.wav", NULL,
        };
        for (int i = 0; files[i]; i++) {
            char s[1024], d[1024];
            snprintf(s, sizeof s, "%s/%s", sample, files[i]);
            snprintf(d, sizeof d, "%s/%s", root, files[i]);
            if (FileExists(s) && !copy_file(s, d)) { set_err(err, errSize, "Couldn't copy %s", files[i]); return false; }
        }
        for (const char *const *sub = (const char *const[]){ "maps", "data", "sprites", "tilesets", NULL }; *sub; sub++) {
            snprintf(path, sizeof path, "%s/%s", root, *sub);
            MakeDirectory(path);
        }
        char old[512];
        str_copy(old, project_root(), sizeof old);
        project_set_root(root);
        EdMap m = { 0 };
        edmap_init(&m, "start", 20, 15, "world", '.');
        str_copy(m.title, "Start", sizeof m.title);
        m.hasStart = true;
        m.startX = 10;
        m.startY = 7;
        bool ok = edmap_save(&m);
        edmap_free(&m);
        snprintf(path, sizeof path, "%s/data/items.txt", root);
        ok = ok && SaveFileText(path, "# item <id> / name / desc / icon / use ... enduse / end\n");
        snprintf(path, sizeof path, "%s/data/templates.txt", root);
        ok = ok && SaveFileText(path,
            "# Event templates for the editor's right-click \"New ...\" menu.\n"
            "# Each is an ordinary event block; $NAME in a script becomes the new event's name.\n"
            "\nevent NPC 0 0\n  sprite villager\n  say Hello there!\nend\n"
            "\nevent Sign 0 0\n  image sign\n  say \"Write the sign's text here.\"\nend\n"
            "\nevent Chest 0 0\n  image chest\n  ifnot opened_$NAME\n    var gold += 10\n    notify +10 G\n    set opened_$NAME\n"
            "  else\n    say The chest is empty.\n  endif\nend\n");
        project_set_root(old);
        if (!ok) { set_err(err, errSize, "Couldn't write the starter files."); return false; }
    }

    /* game.txt with the chosen title */
    char old[512];
    str_copy(old, project_root(), sizeof old);
    project_set_root(root);
    GameConfig c;
    memset(&c, 0, sizeof c);
    if (tmpl == TEMPLATE_SAMPLE) config_load(&c);
    str_copy(c.title, title && *title ? title : "My Adventure", sizeof c.title);
    if (tmpl == TEMPLATE_EMPTY) {
        c.subtitle[0] = '\0';
        str_copy(c.startMap, "start", sizeof c.startMap);
        c.titleMap[0] = '\0';
        str_copy(c.soundText, "blip", sizeof c.soundText);
        str_copy(c.soundCursor, "cursor", sizeof c.soundCursor);
        str_copy(c.soundConfirm, "confirm", sizeof c.soundConfirm);
        str_copy(c.soundCancel, "cancel", sizeof c.soundCancel);
    }
    bool ok = config_save(&c);
    project_set_root(old);
    if (!ok) { set_err(err, errSize, "Couldn't write data/game.txt"); return false; }
    return true;
}
