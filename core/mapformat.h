#ifndef MAPFORMAT_H
#define MAPFORMAT_H

/* Map file limits and layers, shared by the engine's loader and the editor. */

#define MAX_MAP_W  128
#define MAX_MAP_H  128
#define MAX_EVENTS 64

typedef enum {
    LAYER_GROUND,    /* below everything; an empty ground tile is impassable void */
    LAYER_DECOR,     /* below characters */
    LAYER_OVERHEAD,  /* drawn above characters */
    LAYER_COUNT
} MapLayer;

#endif
