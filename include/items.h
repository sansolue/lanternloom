#ifndef ITEMS_H
#define ITEMS_H

#include "engine.h"
#include "script.h"

#define MAX_ITEMS 128
#define ITEM_ICONS "sprites/items.png" /* 16x16 icons, indexed left-to-right, top-to-bottom */

typedef struct {
    char id[MAX_IDENT];
    char name[MAX_IDENT];
    char desc[MAX_TEXT];
    int icon;  /* -1 = none */
    Event *use; /* script run when used from the item screen; NULL = can't be used */
} ItemDef;

typedef struct {
    ItemDef items[MAX_ITEMS];
    int count;
} ItemDb;

/* Loads assets/data/items.txt. */
bool itemdb_load(ItemDb *db);
const ItemDef *itemdb_find(const ItemDb *db, const char *id);
void itemdb_free(ItemDb *db);

#endif
