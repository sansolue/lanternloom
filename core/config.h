#ifndef CONFIG_H
#define CONFIG_H

#include "core.h"

/* <project>/data/game.txt */
typedef struct {
    char title[64];
    char subtitle[96];
    char id[MAX_IDENT];        /* exported games keep saves in a per-user folder of this name (default: from the title) */
    char icon[MAX_IDENT];      /* sprites/<icon>.png: window and app icon ("" = none) */
    char startMap[MAX_IDENT];  /* where New Game begins */
    char titleMap[MAX_IDENT];  /* shown behind the title screen (default: startMap) */
    char titleMusic[MAX_IDENT];   /* audio/music track on the title screen ("" = silence) */
    char soundText[MAX_IDENT];    /* audio/sfx: blip while messages type out */
    char soundCursor[MAX_IDENT];  /* menu cursor moves */
    char soundConfirm[MAX_IDENT]; /* menu choice / message advance */
    char soundCancel[MAX_IDENT];  /* back / close */
} GameConfig;

bool config_load(GameConfig *c);   /* fills defaults if the file is missing */
bool config_save(const GameConfig *c);
/* The id if set, else the title with characters unsafe in file names removed. */
void config_game_id(const GameConfig *c, char *out, int size);

#endif
