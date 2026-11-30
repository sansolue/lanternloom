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
                } else if (!strcmp(tok, "auto")) {
                    d->autotile = true;
                } else if (!strcmp(tok, "bridge")) {
                    d->bridge = true;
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

static Rectangle tile_src(int index, int cols, int size)
{
    return (Rectangle){ (float)((index % cols) * size), (float)((index / cols) * size), (float)size, (float)size };
}

static bool same_at(TileAtFn at, const void *ctx, int x, int y, char c)
{
    int n = at(ctx, x, y);
    return n < 0 || (char)n == c;
}

void tileset_draw(const Tileset *ts, char c, int tx, int ty, Rectangle dst, float time, Color tint,
                  TileAtFn at, const void *ctx)
{
    const TileDef *d = tileset_def(ts, c);
    if (!d) return;

    Texture2D tex = assets_texture(ts->image);
    int size = ts->tileSize > 0 ? ts->tileSize : TILE_SIZE;
    int cols = tex.width / size;
    if (cols <= 0) cols = 1;

    int frame = (d->animFrames > 1 && d->animSpeed > 0) ? (int)(time / d->animSpeed) % d->animFrames : 0;

    if (!d->autotile) {
        int index = d->index + frame;
        if (d->variants > 1) index += (int)(hash2(tx, ty) % (unsigned)d->variants);
        DrawTexturePro(tex, tile_src(index, cols, size), dst, (Vector2){ 0, 0 }, 0, tint);
        return;
    }

    int base = d->index + frame * AUTOTILE_W;
    float bx = (float)((base % cols) * size), by = (float)((base / cols) * size);
    if (!at) {
        DrawTexturePro(tex, tile_src(base, cols, size), dst, (Vector2){ 0, 0 }, 0, tint);
        return;
    }

    /* quarters: (sx, sy) = which half of the tile; qx/qy = quarter position inside the 2x3 block */
    float q = size / 2.0f, dw = dst.width / 2, dh = dst.height / 2;
    for (int sy = 0; sy < 2; sy++)
        for (int sx = 0; sx < 2; sx++) {
            int dx = sx ? 1 : -1, dy = sy ? 1 : -1;
            bool h = same_at(at, ctx, tx + dx, ty, c);
            bool v = same_at(at, ctx, tx, ty + dy, c);
            int qx, qy;
            if (h && v) {
                if (same_at(at, ctx, tx + dx, ty + dy, c)) { qx = sx ? 1 : 2; qy = 2 + (sy ? 1 : 2); } /* center */
                else { qx = 2 + sx; qy = sy; }                                                    /* inner corner */
            } else if (h) { qx = sx ? 1 : 2; qy = 2 + (sy ? 3 : 0); }  /* top/bottom edge */
            else if (v) { qx = sx ? 3 : 0; qy = 2 + (sy ? 1 : 2); }    /* left/right edge */
            else { qx = sx ? 3 : 0; qy = 2 + (sy ? 3 : 0); }           /* outer corner */
            Rectangle src = { bx + qx * q, by + qy * q, q, q };
            Rectangle out = { dst.x + sx * dw, dst.y + sy * dh, dw, dh };
            DrawTexturePro(tex, src, out, (Vector2){ 0, 0 }, 0, tint);
        }
}

int tileset_def_tiles(const TileDef *d, int cols, int *out, int max)
{
    int n = 0, frames = d->animFrames > 1 ? d->animFrames : 1;
    for (int f = 0; f < frames; f++) {
        if (d->autotile) {
            int base = d->index + f * AUTOTILE_W;
            for (int y = 0; y < AUTOTILE_H; y++)
                for (int x = 0; x < AUTOTILE_W; x++) {
                    int idx = base + y * cols + x;
                    if (idx != d->index && n < max) out[n++] = idx;
                }
        } else if (f > 0 && n < max) {
            out[n++] = d->index + f;
        }
    }
    return n;
}

bool tileset_cell_blocked(const Tileset *ts, const char *cells, int count)
{
    for (int l = count - 1; l >= 0; l--) {
        const TileDef *d = tileset_def(ts, cells[l]);
        if (!d) continue;
        if (d->solid) return true;
        if (d->bridge) return false;
    }
    return count <= 0 || tile_is_empty(cells[0]); /* void */
}

bool tileset_save(const Tileset *ts)
{
    char path[512];
    project_path(path, sizeof path, "tilesets/%s.tileset", ts->name);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    const char *image = strncmp(ts->image, "tilesets/", 9) ? ts->image : ts->image + 9;
    fprintf(f, "# tile <char> <index> [solid] [auto] [bridge] [anim <frames> <seconds>] [vary <n>]\n");
    fprintf(f, "image %s\n", image);
    fprintf(f, "tilesize %d\n\n", ts->tileSize);
    for (int c = 0; c < 128; c++) {
        const TileDef *d = &ts->defs[c];
        if (!d->defined) continue;
        fprintf(f, "tile %c %d", c, d->index);
        if (d->solid) fprintf(f, " solid");
        if (d->autotile) fprintf(f, " auto");
        if (d->bridge) fprintf(f, " bridge");
        if (d->animFrames > 1) fprintf(f, " anim %d %g", d->animFrames, d->animSpeed);
        if (d->variants > 1) fprintf(f, " vary %d", d->variants);
        fprintf(f, "\n");
    }
    return fclose(f) == 0;
}
