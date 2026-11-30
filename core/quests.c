#include "quests.h"
#include "pack.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

void quest_var_name(const char *id, char *out, int size)
{
    snprintf(out, (size_t)size, "quest_%s", id);
}

const Quest *quests_find(const QuestDb *db, const char *id)
{
    for (int i = 0; i < db->count; i++) if (!strcmp(db->quests[i].id, id)) return &db->quests[i];
    return NULL;
}

bool quests_load(QuestDb *db)
{
    memset(db, 0, sizeof *db);
    char path[512];
    project_path(path, sizeof path, "data/quests.txt");
    if (!asset_exists(path)) return false;
    char *text = LoadFileText(path);
    if (!text) return false;

    Quest *q = NULL;
    int lineNo = 0;
    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        lineNo++;
        char *line = str_trim(raw);
        if (!*line || line[0] == '#') continue;
        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);
        if (!strcmp(kw, "quest")) {
            if (db->count >= MAX_QUESTS) { TraceLog(LOG_WARNING, "QUESTS:%d: too many quests", lineNo); q = NULL; continue; }
            q = &db->quests[db->count++];
            memset(q, 0, sizeof *q);
            str_copy(q->id, rest, sizeof q->id);
            str_copy(q->title, rest, sizeof q->title);
        } else if (!strcmp(kw, "end")) {
            q = NULL;
        } else if (!q) {
            TraceLog(LOG_WARNING, "QUESTS:%d: '%s' outside a quest block", lineNo, kw);
        } else if (!strcmp(kw, "title")) str_copy(q->title, rest, sizeof q->title);
        else if (!strcmp(kw, "main")) q->main = true;
        else if (!strcmp(kw, "side")) q->main = false;
        else if (!strcmp(kw, "desc")) str_copy(q->desc, rest, sizeof q->desc);
        else if (!strcmp(kw, "done")) str_copy(q->doneText, rest, sizeof q->doneText);
        else if (!strcmp(kw, "stage")) {
            if (q->stageCount >= MAX_QUEST_STAGES) TraceLog(LOG_WARNING, "QUESTS:%d: more than %d stages", lineNo, MAX_QUEST_STAGES);
            else str_copy(q->stages[q->stageCount++], rest, sizeof q->stages[0]);
        } else TraceLog(LOG_WARNING, "QUESTS:%d: unknown keyword '%s'", lineNo, kw);
    }
    UnloadFileText(text);
    return true;
}

bool quests_save(const QuestDb *db)
{
    char path[512], dir[512];
    project_path(dir, sizeof dir, "data");
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    project_path(path, sizeof path, "data/quests.txt");
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# Quests for the journal (Pause > Journal).\n");
    fprintf(f, "# Scripts: quest start <id> / quest stage <id> <n> / quest done <id>   (add 'quiet' to skip the popup)\n");
    fprintf(f, "# Conditions: if quest <id> started / done / >= <n>\n");
    for (int i = 0; i < db->count; i++) {
        const Quest *q = &db->quests[i];
        fprintf(f, "\nquest %s\n  title %s\n", q->id, q->title);
        if (q->main) fprintf(f, "  main\n");
        if (q->desc[0]) fprintf(f, "  desc %s\n", q->desc);
        for (int s = 0; s < q->stageCount; s++) fprintf(f, "  stage %s\n", q->stages[s]);
        if (q->doneText[0]) fprintf(f, "  done %s\n", q->doneText);
        fprintf(f, "end\n");
    }
    return fclose(f) == 0;
}
