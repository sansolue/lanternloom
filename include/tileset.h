#ifndef TILESET_H
#define TILESET_H

#include "engine.h"

typedef struct {
    bool defined;
    bool solid;
    int index;        /* tile index in the image, row-major */
    int animFrames;   /* >1: cycles index..index+frames-1 */
    float animSpeed;  /* seconds per frame */
    int variants;     /* >1: picks index..index+variants-1 per position */
} TileDef;

typedef struct {
    char name[MAX_IDENT];
    char image[128];  /* relative to the project root, e.g. "tilesets/world.png" */
    int tileSize;
    TileDef defs[128];
} Tileset;

/* Characters that mean "no tile" in any layer. */
static inline bool tile_is_empty(char c) { return c == '\0' || c == ' ' || c == '-'; }

bool tileset_load(Tileset *ts, const char *name);
/* Writes <project>/tilesets/<ts->name>.tileset. */
bool tileset_save(const Tileset *ts);
const TileDef *tileset_def(const Tileset *ts, char c); /* NULL if empty/undefined */
void tileset_draw(const Tileset *ts, char c, int tx, int ty, int px, int py, float time);

#endif
