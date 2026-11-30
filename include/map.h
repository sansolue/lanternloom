#ifndef MAP_H
#define MAP_H

#include "engine.h"
#include "script.h"
#include "tileset.h"

#define MAX_MAP_W  128
#define MAX_MAP_H  128
#define MAX_EVENTS 64

typedef enum {
    LAYER_GROUND,    /* below everything; an empty ground tile is impassable void */
    LAYER_DECOR,     /* below characters */
    LAYER_OVERHEAD,  /* drawn above characters */
    LAYER_COUNT
} MapLayer;

typedef struct {
    char id[MAX_IDENT];       /* file name without extension */
    char title[MAX_IDENT];    /* display name */
    char parent[MAX_IDENT];   /* map this one is organised under (editor tree only; "" = top level) */
    char music[MAX_IDENT];    /* track to play on arrival: "" = keep current, "-" = silence */
    int w, h;
    Tileset tileset;
    char layers[LAYER_COUNT][MAX_MAP_H][MAX_MAP_W];
    int startX, startY;
    Direction startDir;
    Event events[MAX_EVENTS];
    int eventCount;
    /* Map scripts: run on every arrival / just before a warp takes the player away. */
    Event enterScript, leaveScript;
    bool hasEnter, hasLeave;
} Map;

bool map_load(Map *m, const char *id);
bool map_tile_solid(const Map *m, int x, int y);
void map_draw_layer(const Map *m, MapLayer layer, int camX, int camY, float time);

#endif
