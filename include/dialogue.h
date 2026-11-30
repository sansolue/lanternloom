#ifndef DIALOGUE_H
#define DIALOGUE_H

#include "engine.h"
#include "ui.h"

#define DLG_MAX_LINES      24
#define DLG_LINES_PER_PAGE 3

typedef struct {
    bool active;
    bool hold;     /* stay on screen after the last page (a choice follows) */
    char speaker[MAX_IDENT];
    char portrait[128];  /* texture path relative to the project, "" = none */
    char lines[DLG_MAX_LINES][UI_LINE_LEN];
    int lineCount;
    int page;
    float shown;   /* characters revealed on current page */
    float blink;
} Dialogue;

/* portrait: image path relative to the project (e.g. "sprites/faces/mom_happy.png"), or NULL/"" */
void dialogue_open(Dialogue *d, const char *speaker, const char *portrait, const char *text, bool hold);
void dialogue_update(Dialogue *d, float dt);
void dialogue_draw(const Dialogue *d);
/* True while the player still has to read/advance; a held box that is fully shown is not busy. */
bool dialogue_busy(const Dialogue *d);
float dialogue_top(void); /* y of the box's top edge */

#endif
