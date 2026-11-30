#ifndef TILESET_H
#define TILESET_H

#include "core.h"

typedef struct {
    bool defined;
    bool solid;
    int index;        /* tile index in the image, row-major */
    int animFrames;   /* >1: cycles index..index+frames-1 */
    float animSpeed;  /* seconds per frame */
    int variants;     /* >1: picks index..index+variants-1 per position */
    bool autotile;    /* index is the top-left of a 2x3 block; edges follow same-character neighbors */
    bool bridge;      /* walkable even over solid tiles on the layers below it */
} TileDef;

typedef struct {
    char name[MAX_IDENT];
    char image[128];  /* relative to the project root, e.g. "tilesets/world.png" */
    int tileSize;
    TileDef defs[128];
} Tileset;

/* Characters that mean "no tile" in any layer. */
static inline bool tile_is_empty(char c) { return c == '\0' || c == ' ' || c == '-'; }

/* Autotile blocks (2 tiles wide, 3 tall), RPG Maker style:
 *   [single] [inner corners]
 *   [  2x2 area with outer corners, edges and center  ]
 * Each drawn tile is put together from four half-size quarters picked by its neighbors.
 * Animated autotiles put frame f's block 2*f tiles to the right. */
#define AUTOTILE_W 2
#define AUTOTILE_H 3

/* Character at (x,y) on the same layer, or -1 off the map (counts as a matching neighbor). */
typedef int (*TileAtFn)(const void *ctx, int x, int y);

bool tileset_load(Tileset *ts, const char *name);
/* Writes <project>/tilesets/<ts->name>.tileset. */
bool tileset_save(const Tileset *ts);
const TileDef *tileset_def(const Tileset *ts, char c); /* NULL if empty/undefined */
/* Draws character c (map cell tx,ty) scaled into dst. at/ctx look up neighbors for autotiles;
 * with at == NULL an autotile draws its single-tile preview. */
void tileset_draw(const Tileset *ts, char c, int tx, int ty, Rectangle dst, float time, Color tint,
                  TileAtFn at, const void *ctx);
/* Image tiles an autotile/animation occupies beyond its index (for editor markers); returns count. */
int tileset_def_tiles(const TileDef *d, int cols, int *out, int max);
/* True if a cell with these characters (ground first) blocks movement:
 * empty ground is void, any solid tile blocks unless a bridge tile lies above it. */
bool tileset_cell_blocked(const Tileset *ts, const char *cells, int count);

#endif
