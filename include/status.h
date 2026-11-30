#ifndef STATUS_H
#define STATUS_H

#include "engine.h"
#include "state.h"

/* data/status.txt: pages shown under Pause > Status, and the meters on them.
 * A meter displays the integer variable with the same name as its id. */

#define MAX_STATUS_PAGES  16
#define MAX_METERS        64

typedef enum { METER_BAR, METER_NUMBER } MeterStyle;

typedef struct {
    char id[MAX_IDENT];
    char title[MAX_IDENT];
    char showIf[MAX_TEXT];     /* raw condition text ("" = always) */
    Condition cond;
    bool hasCond;
} StatusPage;

typedef struct {
    char id[MAX_IDENT];        /* also the variable it shows */
    char label[MAX_IDENT];
    char page[MAX_IDENT];      /* page id, "" = on no page (HUD only) */
    int min, max;
    Color color;
    char face[MAX_IDENT];      /* sprites/faces/<face>.png thumbnail, "" = none */
    MeterStyle style;
    bool hud;                  /* also drawn on screen during play */
    char showIf[MAX_TEXT];
    Condition cond;
    bool hasCond;
} Meter;

typedef struct {
    StatusPage pages[MAX_STATUS_PAGES];
    int pageCount;
    Meter meters[MAX_METERS];
    int meterCount;
} StatusDb;

bool status_load(StatusDb *db);                 /* missing file = empty db, returns false */
bool status_save(const StatusDb *db);
void status_meter_defaults(Meter *m, const char *id);
/* Re-parses the showIf texts into conditions (after editing). Returns false if any is invalid. */
bool status_parse_conditions(StatusDb *db);

#endif
