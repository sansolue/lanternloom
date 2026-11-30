#ifndef UI_H
#define UI_H

#include "engine.h"

#define UI_LINE_LEN 96
#define UI_LINE_H   13

static const Color UI_BG     = { 20, 24, 48, 235 };
static const Color UI_BORDER = { 220, 220, 240, 255 };
static const Color UI_TEXT   = { 245, 245, 245, 255 };
static const Color UI_DIM    = { 150, 155, 180, 255 };
static const Color UI_ACCENT = { 255, 203, 0, 255 };

void ui_panel(Rectangle r);
/* Word-wraps text to maxWidth pixels. A literal "\n" forces a break. Returns line count. */
int ui_wrap(const char *text, int maxWidth, char out[][UI_LINE_LEN], int maxLines);
/* Small blinking cursor arrow pointing right, at (x, y) = left edge, vertical center. */
void ui_cursor(int x, int y, float time);

typedef enum { UI_SND_TEXT, UI_SND_CURSOR, UI_SND_CONFIRM, UI_SND_CANCEL, UI_SND_COUNT } UiSound;
/* Names of audio/sfx files for interface sounds ("" = none); set from game.txt. */
void ui_set_sound(UiSound which, const char *name);
void ui_sound(UiSound which);

bool ui_confirm_pressed(void);
bool ui_cancel_pressed(void);

#endif
