#ifndef DRAW_H
#define DRAW_H

#include "engine.h"
#include "script.h"

/* Draws frame (0-2) of a 3x4 character sheet, bottom-aligned on tile pixel (x, y). */
void draw_character(const char *sprite, int x, int y, Direction dir, int frame);
void draw_event_sprite(const Event *e, int x, int y);

#endif
