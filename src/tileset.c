#include "tileset.h"
#include "assets.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool tileset_load(Tileset *ts, const char *name)
{
    char path[512];
    project_path(path, sizeof path, "tilesets/%s.tileset", name);
    char *text = LoadFileText(path);
    if (!text) {
        TraceLog(LOG_ERROR, "TILESET: could not load %s", path);
        return false;
    }

    memset(ts, 0, sizeof *ts);
    str_copy(ts->name, name, sizeof ts->name);
    snprintf(ts->image, sizeof ts->image, "tilesets/%s.png", name);
    ts->tileSize = TILE_SIZE;

    char *cursor = text, *raw;
    int lineNo = 0;
    while ((raw = str_next_line(&cursor))) {
        lineNo++;
        char *line = str_trim(raw);
        if (!*line || line[0] == '#') continue;

        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        if (!strcmp(kw, "image")) {
            snprintf(ts->image, sizeof ts->image, "tilesets/%s", rest);
        } else if (!strcmp(kw, "tilesize")) {
            ts->tileSize = atoi(rest);
        } else if (!strcmp(kw, "tile")) {
            /* tile <char> <index> [solid] [anim <frames> <seconds>] [vary <n>] */
            char ch = rest[0];
            if (!ch || tile_is_empty(ch) || (unsigned char)ch >= 128) {
                TraceLog(LOG_WARNING, "TILESET %s:%d: invalid tile character", name, lineNo);
                continue;
            }
            TileDef *d = &ts->defs[(int)ch];
            memset(d, 0, sizeof *d);
            d->defined = true;

            char *tok = strtok(rest + 1, " \t");
            d->index = tok ? atoi(tok) : 0;
            while ((tok = strtok(NULL, " \t"))) {
                if (tok[0] == '#') break; /* trailing comment */
                if (!strcmp(tok, "solid")) {
                    d->solid = true;
                } else if (!strcmp(tok, "anim")) {
                    char *f = strtok(NULL, " \t"), *s = strtok(NULL, " \t");
                    d->animFrames = f ? atoi(f) : 1;
                    d->animSpeed = s ? (float)atof(s) : 0.25f;
                } else if (!strcmp(tok, "vary")) {
                    char *n = strtok(NULL, " \t");
                    d->variants = n ? atoi(n) : 1;
                } else {
                    TraceLog(LOG_WARNING, "TILESET %s:%d: unknown option '%s'", name, lineNo, tok);
                }
            }
        } else {
            TraceLog(LOG_WARNING, "TILESET %s:%d: unknown keyword '%s'", name, lineNo, kw);
        }
    }
    UnloadFileText(text);

    if (ts->tileSize <= 0) ts->tileSize = TILE_SIZE;
    return true;
}

const TileDef *tileset_def(const Tileset *ts, char c)
{
    if (tile_is_empty(c) || (unsigned char)c >= 128) return NULL;
    const TileDef *d = &ts->defs[(int)c];
    return d->defined ? d : NULL;
}

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

void tileset_draw(const Tileset *ts, char c, int tx, int ty, int px, int py, float time)
{
    const TileDef *d = tileset_def(ts, c);
    if (!d) return;

    int index = d->index;
    if (d->variants > 1) index += (int)(hash2(tx, ty) % (unsigned)d->variants);
    if (d->animFrames > 1 && d->animSpeed > 0) index += (int)(time / d->animSpeed) % d->animFrames;

    Texture2D tex = assets_texture(ts->image);
    int size = ts->tileSize;
    int cols = tex.width / size;
    if (cols <= 0) cols = 1;
    Rectangle src = { (float)((index % cols) * size), (float)((index / cols) * size), (float)size, (float)size };
    Rectangle dst = { (float)px, (float)py, TILE_SIZE, TILE_SIZE };
    DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0, WHITE);
}

bool tileset_save(const Tileset *ts)
{
    char path[512];
    project_path(path, sizeof path, "tilesets/%s.tileset", ts->name);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    const char *image = strncmp(ts->image, "tilesets/", 9) ? ts->image : ts->image + 9;
    fprintf(f, "# tile <char> <index> [solid] [anim <frames> <seconds>] [vary <n>]\n");
    fprintf(f, "image %s\n", image);
    fprintf(f, "tilesize %d\n\n", ts->tileSize);
    for (int c = 0; c < 128; c++) {
        const TileDef *d = &ts->defs[c];
        if (!d->defined) continue;
        fprintf(f, "tile %c %d", c, d->index);
        if (d->solid) fprintf(f, " solid");
        if (d->animFrames > 1) fprintf(f, " anim %d %g", d->animFrames, d->animSpeed);
        if (d->variants > 1) fprintf(f, " vary %d", d->variants);
        fprintf(f, "\n");
    }
    return fclose(f) == 0;
}
