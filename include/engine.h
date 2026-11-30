#ifndef ENGINE_H
#define ENGINE_H

#include <stdbool.h>
#include "raylib.h"

/* Virtual resolution: everything renders here, then scales to the window. */
#define VIRTUAL_W    320
#define VIRTUAL_H    240
#define WINDOW_SCALE 3
#define TILE_SIZE    16
#define FONT_SIZE    10

#define MAX_IDENT 32
#define MAX_TEXT  192

/* The sample project shipped with the engine; used when no project is given. */
#ifndef ASSETS_PATH
#define ASSETS_PATH "assets"
#endif

/* Project root: a folder containing maps/, tilesets/, sprites/, data/ (see README). */
void project_set_root(const char *dir);
const char *project_root(void);
/* Writes <project root>/<formatted relative path> into out. */
void project_path(char *out, int size, const char *fmt, ...);

typedef enum { DIR_DOWN, DIR_LEFT, DIR_RIGHT, DIR_UP } Direction;

static inline int dir_dx(Direction d) { return d == DIR_LEFT ? -1 : d == DIR_RIGHT ? 1 : 0; }
static inline int dir_dy(Direction d) { return d == DIR_UP ? -1 : d == DIR_DOWN ? 1 : 0; }
static inline Direction dir_opposite(Direction d) { return (Direction)(3 - d); }

/* Parses "down"/"left"/"right"/"up"; returns fallback otherwise. */
Direction dir_parse(const char *s, Direction fallback);
const char *dir_name(Direction d);

#endif
