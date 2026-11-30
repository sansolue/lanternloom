#include "assets.h"
#include "pack.h"
#include "core.h"

#include <stdio.h>
#include <string.h>

#define MAX_TEXTURES 128

typedef struct {
    char path[128];
    Texture2D tex;
} CacheEntry;

static CacheEntry cache[MAX_TEXTURES];
static int cacheCount;
static Texture2D missing;

static Texture2D missing_texture(void)
{
    if (missing.id == 0) {
        Image im = GenImageChecked(16, 16, 4, 4, MAGENTA, BLACK);
        missing = LoadTextureFromImage(im);
        UnloadImage(im);
    }
    return missing;
}

Texture2D assets_texture(const char *relPath)
{
    for (int i = 0; i < cacheCount; i++)
        if (!strcmp(cache[i].path, relPath)) return cache[i].tex;

    char full[512];
    project_path(full, sizeof full, "%s", relPath);
    Texture2D tex = { 0 };
    if (asset_exists(full)) tex = LoadTexture(full);
    if (tex.id == 0) {
        TraceLog(LOG_WARNING, "ASSETS: missing texture '%s'", full);
        tex = missing_texture();
    }

    if (cacheCount < MAX_TEXTURES) {
        snprintf(cache[cacheCount].path, sizeof cache[cacheCount].path, "%s", relPath);
        cache[cacheCount++].tex = tex;
    }
    return tex;
}

void assets_unload_all(void)
{
    for (int i = 0; i < cacheCount; i++)
        if (cache[i].tex.id != missing.id) UnloadTexture(cache[i].tex);
    if (missing.id) UnloadTexture(missing);
    cacheCount = 0;
    missing = (Texture2D){ 0 };
}

void assets_forget(const char *relPath)
{
    for (int i = 0; i < cacheCount; i++) {
        if (strcmp(cache[i].path, relPath)) continue;
        if (cache[i].tex.id != missing.id) UnloadTexture(cache[i].tex);
        cache[i] = cache[--cacheCount];
        return;
    }
}
