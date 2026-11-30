#include "config.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

bool config_load(GameConfig *c)
{
    memset(c, 0, sizeof *c);
    str_copy(c->title, "Adventure", sizeof c->title);
    str_copy(c->startMap, "village", sizeof c->startMap);

    char path[512];
    project_path(path, sizeof path, "data/game.txt");
    char *text = LoadFileText(path);
    if (!text) {
        TraceLog(LOG_WARNING, "GAME: no %s, using defaults", path);
        return false;
    }
    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        char *hash = strchr(raw, '#');
        if (hash) *hash = '\0'; /* comments */
        char *line = str_trim(raw);
        if (!*line) continue;
        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        if (!strcmp(kw, "title")) str_copy(c->title, rest, sizeof c->title);
        else if (!strcmp(kw, "subtitle")) str_copy(c->subtitle, rest, sizeof c->subtitle);
        else if (!strcmp(kw, "id")) str_copy(c->id, rest, sizeof c->id);
        else if (!strcmp(kw, "icon")) str_copy(c->icon, rest, sizeof c->icon);
        else if (!strcmp(kw, "start")) str_copy(c->startMap, rest, sizeof c->startMap);
        else if (!strcmp(kw, "titlemap")) str_copy(c->titleMap, rest, sizeof c->titleMap);
        else if (!strcmp(kw, "titlemusic")) str_copy(c->titleMusic, rest, sizeof c->titleMusic);
        else if (!strcmp(kw, "sound_text")) str_copy(c->soundText, rest, sizeof c->soundText);
        else if (!strcmp(kw, "sound_cursor")) str_copy(c->soundCursor, rest, sizeof c->soundCursor);
        else if (!strcmp(kw, "sound_confirm")) str_copy(c->soundConfirm, rest, sizeof c->soundConfirm);
        else if (!strcmp(kw, "sound_cancel")) str_copy(c->soundCancel, rest, sizeof c->soundCancel);
        else TraceLog(LOG_WARNING, "GAME: unknown keyword '%s' in game.txt", kw);
    }
    UnloadFileText(text);
    return true;
}

bool config_save(const GameConfig *c)
{
    char path[512], dir[512];
    project_path(dir, sizeof dir, "data");
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    project_path(path, sizeof path, "data/game.txt");
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# Game-wide settings\n");
    fprintf(f, "title %s\n", c->title);
    if (c->subtitle[0]) fprintf(f, "subtitle %s\n", c->subtitle);
    if (c->id[0]) fprintf(f, "id %s\n", c->id);
    if (c->icon[0]) fprintf(f, "icon %s\n", c->icon);
    fprintf(f, "start %s\n", c->startMap);
    if (c->titleMap[0]) fprintf(f, "titlemap %s\n", c->titleMap);
    if (c->titleMusic[0]) fprintf(f, "titlemusic %s\n", c->titleMusic);
    if (c->soundText[0]) fprintf(f, "sound_text %s\n", c->soundText);
    if (c->soundCursor[0]) fprintf(f, "sound_cursor %s\n", c->soundCursor);
    if (c->soundConfirm[0]) fprintf(f, "sound_confirm %s\n", c->soundConfirm);
    if (c->soundCancel[0]) fprintf(f, "sound_cancel %s\n", c->soundCancel);
    return fclose(f) == 0;
}

void config_game_id(const GameConfig *c, char *out, int size)
{
    const char *src = c->id[0] ? c->id : c->title;
    int n = 0;
    for (const char *s = src; *s && n < size - 1; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || strchr("/\\:*?\"<>|", ch)) continue;
        if (n == 0 && (ch == ' ' || ch == '.')) continue;  /* no leading blanks or dots */
        out[n++] = (char)ch;
    }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '.')) n--;
    out[n] = '\0';
    if (!n) str_copy(out, "Lanternloom Game", size);
}
