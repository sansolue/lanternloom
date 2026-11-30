#ifndef SAVE_H
#define SAVE_H

#include "engine.h"

#define SAVE_SLOTS 3

typedef struct {
    bool exists;
    char title[MAX_IDENT];  /* map title at the time of saving */
    float playTime;         /* seconds */
    long modTime;           /* file modification time, to find the latest save */
} SaveInfo;

struct Game;

/* Saves live in <project>/saves/slotN.sav as plain text. Slots are 0-based. */
void save_slot_path(int slot, char *out, int size);
bool save_write(const struct Game *g, int slot);
bool save_read_info(int slot, SaveInfo *out);
/* Restores flags/vars/inventory and warps to the saved spot. On failure leaves the game untouched. */
bool save_load(struct Game *g, int slot, char *err, int errSize);

/* Index of the most recently written slot, or -1 if there are no saves. */
int save_latest_slot(const SaveInfo slots[SAVE_SLOTS]);
void format_play_time(float seconds, char *out, int size);

#endif
