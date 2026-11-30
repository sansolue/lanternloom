#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

char *str_trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    str_rtrim(s);
    return s;
}

void str_rtrim(char *s)
{
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = '\0';
}

char *str_split_word(char *line, char *word, size_t wordSize)
{
    size_t n = 0;
    while (*line && !isspace((unsigned char)*line)) {
        if (n + 1 < wordSize) word[n++] = *line;
        line++;
    }
    word[n] = '\0';
    return str_trim(line);
}

void str_copy(char *dst, const char *src, size_t size)
{
    snprintf(dst, size, "%s", src);
}

char *str_next_line(char **cursor)
{
    char *line = *cursor;
    if (!line || !*line) return NULL;
    char *nl = strchr(line, '\n');
    if (nl) { *nl = '\0'; *cursor = nl + 1; }
    else *cursor = NULL;
    return line;
}
