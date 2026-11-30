#ifndef QUESTS_H
#define QUESTS_H

#include "engine.h"

/* data/quests.txt. A quest's progress lives in the variable quest_<id>:
 *   0 = not started, 1..N = current stage, QUEST_DONE = completed. */

#define MAX_QUESTS       64
#define MAX_QUEST_STAGES 16
#define QUEST_DONE       1000

typedef struct {
    char id[MAX_IDENT];
    char title[MAX_IDENT * 2];
    bool main;                       /* main quest (listed first, marked) */
    char desc[MAX_TEXT];
    char stages[MAX_QUEST_STAGES][MAX_TEXT];
    int stageCount;
    char doneText[MAX_TEXT];
} Quest;

typedef struct {
    Quest quests[MAX_QUESTS];
    int count;
} QuestDb;

bool quests_load(QuestDb *db);      /* missing file = empty db, returns false */
bool quests_save(const QuestDb *db);
const Quest *quests_find(const QuestDb *db, const char *id);
/* "quest_<id>": the variable holding a quest's progress */
void quest_var_name(const char *id, char *out, int size);

#endif
