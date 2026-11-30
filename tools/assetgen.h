/* Helpers shared by assetgen's generators. */
#ifndef ASSETGEN_H
#define ASSETGEN_H

#include "raylib.h"

#include <stdio.h>

#ifndef ASSETS_PATH
#define ASSETS_PATH "assets"
#endif

#define T 16

static const Color CLEAR = { 0, 0, 0, 0 };
static const Color SHADOW = { 0, 0, 0, 60 };

static inline void rect(Image *im, int x, int y, int w, int h, Color c) { ImageDrawRectangle(im, x, y, w, h, c); }
static inline void line(Image *im, int x0, int y0, int x1, int y1, Color c) { ImageDrawLine(im, x0, y0, x1, y1, c); }
static inline void dot(Image *im, int x, int y, Color c) { ImageDrawPixel(im, x, y, c); }

static inline unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline void save(Image im, const char *rel)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", ASSETS_PATH, rel);
    const char *dir = GetDirectoryPath(path);
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    if (ExportImage(im, path)) printf("wrote %s\n", path);
    else fprintf(stderr, "failed to write %s\n", path);
}

void gen_tileset(void); /* tilegen.c */

#endif
