#include "core.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char root[512] = ASSETS_PATH;
static char saveDir[512];   /* "" = <root>/saves */

void project_set_root(const char *dir)
{
    snprintf(root, sizeof root, "%s", dir);
    size_t n = strlen(root);
    while (n > 1 && (root[n - 1] == '/' || root[n - 1] == '\\')) root[--n] = '\0';
}

const char *project_root(void) { return root; }

void project_path(char *out, int size, const char *fmt, ...)
{
    char rel[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(rel, sizeof rel, fmt, ap);
    va_end(ap);
    snprintf(out, (size_t)size, "%s/%s", root, rel);
}

void project_set_save_dir(const char *dir)
{
    snprintf(saveDir, sizeof saveDir, "%s", dir ? dir : "");
}

const char *project_save_dir(void)
{
    static char def[600];
    if (saveDir[0]) return saveDir;
    snprintf(def, sizeof def, "%s/saves", root);
    return def;
}

void save_path(char *out, int size, const char *fmt, ...)
{
    char rel[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(rel, sizeof rel, fmt, ap);
    va_end(ap);
    snprintf(out, (size_t)size, "%s/%s", project_save_dir(), rel);
}

void user_data_dir(char *out, int size, const char *gameId)
{
#if defined(_WIN32)
    const char *appdata = getenv("APPDATA");
    if (appdata && *appdata) snprintf(out, (size_t)size, "%s\\%s", appdata, gameId);
    else snprintf(out, (size_t)size, "saves\\%s", gameId);
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    snprintf(out, (size_t)size, "%s/Library/Application Support/%s", home ? home : ".", gameId);
#else
    const char *home = getenv("HOME");
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg && *xdg) snprintf(out, (size_t)size, "%s/%s", xdg, gameId);
    else snprintf(out, (size_t)size, "%s/.local/share/%s", home ? home : ".", gameId);
#endif
}

static const char *DIR_NAMES[4] = { "down", "left", "right", "up" }; /* Direction order */

Direction dir_parse(const char *s, Direction fallback)
{
    if (!s) return fallback;
    for (int i = 0; i < 4; i++)
        if (!strcmp(s, DIR_NAMES[i])) return (Direction)i;
    return fallback;
}

const char *dir_name(Direction d)
{
    return (unsigned)d < 4 ? DIR_NAMES[d] : "down";
}
