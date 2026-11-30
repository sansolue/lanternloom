#ifndef ASSETS_H
#define ASSETS_H

#include "raylib.h"

/* Loads (once) and returns a texture by path relative to the project root.
 * Missing files return a magenta checkerboard and log a single warning. */
Texture2D assets_texture(const char *relPath);
void assets_unload_all(void);
/* Drops one cached texture so the next request reloads it from disk. */
void assets_forget(const char *relPath);

#endif
