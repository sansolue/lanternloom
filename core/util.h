#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/* Trims leading and trailing whitespace in place; returns the new start. */
char *str_trim(char *s);
/* Removes trailing whitespace only (keeps leading spaces). */
void str_rtrim(char *s);
/* Copies the first whitespace-delimited word of `line` into `word`; returns the trimmed remainder. */
char *str_split_word(char *line, char *word, size_t wordSize);
void str_copy(char *dst, const char *src, size_t size);
/* Destructively iterates lines of a text buffer. Returns NULL at the end. */
char *str_next_line(char **cursor);

#endif
