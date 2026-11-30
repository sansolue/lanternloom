#include "engine.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char root[512] = ASSETS_PATH;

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
