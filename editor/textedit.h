/* Multi-line code editor widget for event and item scripts. */
#ifndef TEXTEDIT_H
#define TEXTEDIT_H

#include "raylib.h"

#include <stdbool.h>

#define TE_MAX_MARKS 32
#define TE_UNDO      64

typedef struct {
    char *text;
    int len, cap;
    int cursor, anchor;     /* selection = [min, max) when they differ */
    int preferredCol;
    float scrollX, scrollY;
    bool dragging;

    int markLines[TE_MAX_MARKS];  /* 1-based lines to highlight as errors */
    int markCount;

    char *undo[TE_UNDO];
    int undoCursor[TE_UNDO];
    int undoCount, undoPos;
    double lastEditTime;
} TextEdit;

void te_set(TextEdit *te, const char *text);  /* replaces content and clears undo */
void te_free(TextEdit *te);
const char *te_text(const TextEdit *te);
/* Draws and handles input; returns true if the text changed this frame. */
bool te_draw(TextEdit *te, Rectangle r);
void te_clear_marks(TextEdit *te);
/* Inserts text at the cursor; continuation lines get the current line's indentation. */
void te_insert(TextEdit *te, const char *text);
void te_mark_line(TextEdit *te, int line);

#endif
