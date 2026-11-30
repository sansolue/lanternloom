/* Quests tab: quest list (left); details, stages, script lines and usages (right).
 * Edits data/quests.txt. */
#include "editor.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LIST_W 260

static bool quest_id_taken(const QuestDb *db, const char *id, int except)
{
    for (int i = 0; i < db->count; i++) if (i != except && !strcmp(db->quests[i].id, id)) return true;
    return false;
}

/* Does this script mention the quest (quest start/stage/done <id>, or "quest <id>" in a condition)? */
static bool script_uses_quest(const char *script, const char *id, char *how, int howSize)
{
    if (!script) return false;
    size_t n = strlen(id);
    for (const char *line = script; *line;) {
        const char *eol = strchr(line, '\n');
        size_t len = eol ? (size_t)(eol - line) : strlen(line);
        char buf[256];
        snprintf(buf, sizeof buf, "%.*s", (int)len, line);
        char *q = strstr(buf, "quest ");
        while (q) {
            char w1[32] = "", w2[64] = "";
            sscanf(q + 6, "%31s %63s", w1, w2);
            const char *target = (!strcmp(w1, "start") || !strcmp(w1, "stage") || !strcmp(w1, "done")) ? w2 : w1;
            if (strlen(target) == n && !strncmp(target, id, n)) {
                if (!strcmp(w1, "start") || !strcmp(w1, "stage") || !strcmp(w1, "done")) snprintf(how, (size_t)howSize, "%s", w1);
                else snprintf(how, (size_t)howSize, "checks it");
                return true;
            }
            q = strstr(q + 6, "quest ");
        }
        if (!eol) break;
        line = eol + 1;
    }
    return false;
}

static void copy_line(Rectangle r, const char *text)
{
    DrawRectangleRec(r, theme.field);
    DrawRectangleLinesEx(r, 1, theme.border);
    ui_text_mono(text, r.x + 8, r.y + (r.height - UI_MONO_SIZE) / 2, theme.text);
    Rectangle b = { r.x + r.width - 58, r.y + 2, 56, r.height - 4 };
    if (ui_button(b, "Copy")) { SetClipboardText(text); ui_status("Copied: %s", text); }
}

void panel_quests(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    QuestDb *db = &p->quests;

    /* --- list --- */
    Rectangle left = { r.x, r.y, LIST_W, r.height };
    ui_panel(left);
    float x = left.x + UI_PAD, w = left.width - UI_PAD * 2, y = left.y + UI_PAD;
    ui_heading((Rectangle){ x, y, w, 20 }, "Quests  (Pause > Journal)");
    y += 22;
    static char labels[MAX_QUESTS][MAX_IDENT * 2 + 8];
    const char *items[MAX_QUESTS];
    for (int i = 0; i < db->count; i++) {
        snprintf(labels[i], sizeof labels[i], "%s%s", db->quests[i].main ? "! " : "", db->quests[i].title);
        items[i] = labels[i];
    }
    if (ed->questSel >= db->count) ed->questSel = db->count - 1;
    float listH = left.height - 22 - UI_ROW - UI_PAD * 3 - 40;
    ui_list((Rectangle){ x, y, w, listH }, items, db->count, &ed->questSel, &ed->questListScroll, NULL);
    y += listH + 6;
    float bw = (w - 12) / 4;
    bool has = ed->questSel >= 0 && ed->questSel < db->count;
    if (ui_button_ex((Rectangle){ x, y, bw, UI_ROW }, "New", false, db->count < MAX_QUESTS)) {
        Quest *q = &db->quests[db->count];
        memset(q, 0, sizeof *q);
        for (int n = 1; n < 1000; n++) {
            snprintf(q->id, sizeof q->id, "quest_%d", n);
            if (!quest_id_taken(db, q->id, -1)) break;
        }
        str_copy(q->title, "New Quest", sizeof q->title);
        str_copy(q->stages[0], "Describe the first objective.", sizeof q->stages[0]);
        q->stageCount = 1;
        ed->questSel = db->count++;
        p->questsDirty = true;
    }
    if (ui_button_ex((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Delete", false, has)) {
        memmove(&db->quests[ed->questSel], &db->quests[ed->questSel + 1], sizeof db->quests[0] * (size_t)(db->count - ed->questSel - 1));
        db->count--;
        if (ed->questSel >= db->count) ed->questSel = db->count - 1;
        p->questsDirty = true;
        ui_status("Quest deleted. Scripts that still use it will show a problem.");
        has = ed->questSel >= 0;
    }
    if (ui_button_ex((Rectangle){ x + 2 * (bw + 4), y, bw, UI_ROW }, "Up", false, has && ed->questSel > 0)) {
        Quest t = db->quests[ed->questSel]; db->quests[ed->questSel] = db->quests[ed->questSel - 1]; db->quests[--ed->questSel] = t;
        p->questsDirty = true;
    }
    if (ui_button_ex((Rectangle){ x + 3 * (bw + 4), y, bw, UI_ROW }, "Down", false, has && ed->questSel < db->count - 1)) {
        Quest t = db->quests[ed->questSel]; db->quests[ed->questSel] = db->quests[ed->questSel + 1]; db->quests[++ed->questSel] = t;
        p->questsDirty = true;
    }
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, w, 20 }, "! = main quest. Order = journal order.", theme.dim, 0);

    /* --- details --- */
    Rectangle main = { r.x + LIST_W, r.y, r.width - LIST_W, r.height };
    DrawRectangleRec(main, theme.bg);
    if (!has) { ui_label(main, "No quest selected. Click New to add one.", theme.dim, 1); return; }
    Quest *q = &db->quests[ed->questSel];
    bool dirty = false;
    float col = 16, mx = main.x + col, mw = main.width - col * 2 - 360, lw = 110;
    y = main.y + 14;

    ui_label((Rectangle){ mx, y, lw, UI_ROW }, "ID", theme.text, 0);
    char oldId[MAX_IDENT];
    str_copy(oldId, q->id, sizeof oldId);
    if (ui_textfield((Rectangle){ mx + lw, y, 300, UI_ROW }, q->id, sizeof q->id)) { sanitize_ident(q->id); dirty = true; }
    ui_tooltip((Rectangle){ mx + lw, y, 300, UI_ROW }, "Used by scripts (quest start <id>). Changing it breaks scripts that use the old ID.");
    if (quest_id_taken(db, q->id, ed->questSel)) ui_label((Rectangle){ mx + lw + 308, y, 260, UI_ROW }, "Another quest has this ID", theme.danger, 0);
    y += UI_ROW + 6;
    ui_label((Rectangle){ mx, y, lw, UI_ROW }, "Title", theme.text, 0);
    dirty |= ui_textfield((Rectangle){ mx + lw, y, mw - lw, UI_ROW }, q->title, sizeof q->title);
    y += UI_ROW + 6;
    ui_label((Rectangle){ mx, y, lw, UI_ROW }, "Type", theme.text, 0);
    if (ui_button_ex((Rectangle){ mx + lw, y, 110, UI_ROW }, "Main quest", q->main, true) && !q->main) { q->main = true; dirty = true; }
    if (ui_button_ex((Rectangle){ mx + lw + 114, y, 110, UI_ROW }, "Side quest", !q->main, true) && q->main) { q->main = false; dirty = true; }
    y += UI_ROW + 6;
    ui_label((Rectangle){ mx, y, lw, UI_ROW }, "Description", theme.text, 0);
    dirty |= ui_textfield((Rectangle){ mx + lw, y, mw - lw, UI_ROW }, q->desc, sizeof q->desc);
    y += UI_ROW + 16;

    /* stages */
    ui_heading((Rectangle){ mx, y, mw, 20 }, "Stages  (what the journal says to do next, in order)");
    y += 24;
    int remove = -1, swapA = -1, swapB = -1;
    for (int s = 0; s < q->stageCount; s++) {
        ui_label((Rectangle){ mx, y, 30, UI_ROW }, TextFormat("%d", s + 1), theme.accent, 1);
        dirty |= ui_textfield((Rectangle){ mx + 34, y, mw - 34 - 3 * 30, UI_ROW }, q->stages[s], sizeof q->stages[s]);
        float bx = mx + mw - 3 * 30 + 4;
        if (ui_button_ex((Rectangle){ bx, y, 26, UI_ROW }, "^", false, s > 0)) { swapA = s; swapB = s - 1; }
        if (ui_button_ex((Rectangle){ bx + 30, y, 26, UI_ROW }, "v", false, s < q->stageCount - 1)) { swapA = s; swapB = s + 1; }
        if (ui_button((Rectangle){ bx + 60, y, 26, UI_ROW }, "x")) remove = s;
        y += UI_ROW + 4;
    }
    if (swapA >= 0) {
        char t[MAX_TEXT];
        str_copy(t, q->stages[swapA], sizeof t);
        str_copy(q->stages[swapA], q->stages[swapB], sizeof q->stages[0]);
        str_copy(q->stages[swapB], t, sizeof q->stages[0]);
        dirty = true;
    }
    if (remove >= 0) {
        memmove(q->stages[remove], q->stages[remove + 1], sizeof q->stages[0] * (size_t)(q->stageCount - remove - 1));
        q->stageCount--;
        dirty = true;
    }
    if (ui_button_ex((Rectangle){ mx + 34, y, 140, UI_ROW }, "+ Add stage", false, q->stageCount < MAX_QUEST_STAGES)) {
        q->stages[q->stageCount][0] = '\0';
        q->stageCount++;
        dirty = true;
    }
    ui_label((Rectangle){ mx + 184, y, mw - 184, UI_ROW }, "Moving stages renumbers them: check your quest stage lines.", theme.border, 0);
    y += UI_ROW + 14;
    ui_label((Rectangle){ mx, y, lw, UI_ROW }, "When done", theme.text, 0);
    dirty |= ui_textfield((Rectangle){ mx + lw, y, mw - lw, UI_ROW }, q->doneText, sizeof q->doneText);
    ui_tooltip((Rectangle){ mx + lw, y, mw - lw, UI_ROW }, "Shown in the journal's Completed tab");

    /* --- right side: script lines and usages --- */
    float rx = main.x + main.width - 360, rw = 344, ry = main.y + 14;
    ui_heading((Rectangle){ rx, ry, rw, 20 }, "Use it in event scripts");
    ry += 24;
    char line[128];
    snprintf(line, sizeof line, "quest start %s", q->id);
    copy_line((Rectangle){ rx, ry, rw, UI_ROW + 2 }, line); ry += UI_ROW + 6;
    snprintf(line, sizeof line, "quest stage %s %d", q->id, q->stageCount >= 2 ? 2 : 1);
    copy_line((Rectangle){ rx, ry, rw, UI_ROW + 2 }, line); ry += UI_ROW + 6;
    snprintf(line, sizeof line, "quest done %s", q->id);
    copy_line((Rectangle){ rx, ry, rw, UI_ROW + 2 }, line); ry += UI_ROW + 6;
    snprintf(line, sizeof line, "if quest %s done", q->id);
    copy_line((Rectangle){ rx, ry, rw, UI_ROW + 2 }, line); ry += UI_ROW + 6;
    snprintf(line, sizeof line, "if quest %s >= 2", q->id);
    copy_line((Rectangle){ rx, ry, rw, UI_ROW + 2 }, line); ry += UI_ROW + 8;
    ui_label((Rectangle){ rx, ry, rw, 20 }, "Popups show when progress changes; add", theme.dim, 0);
    ui_label((Rectangle){ rx, ry + 18, rw, 20 }, "'quiet' at the end to skip them.", theme.dim, 0);
    ry += 50;

    ui_heading((Rectangle){ rx, ry, rw, 20 }, "Used by");
    ry += 22;
    int shown = 0;
    char how[32];
    for (int i = 0; i < p->mapCount && shown < 12; i++) {
        const EdMap *m = p->maps[i];
        for (int e = 0; e < m->eventCount && shown < 12; e++)
            if (script_uses_quest(m->events[e].script, q->id, how, sizeof how)) {
                ui_label((Rectangle){ rx, ry, rw, 20 }, TextFormat("%s / %s   (%s)", m->id, m->events[e].name, how), theme.text, 0);
                ry += 20; shown++;
            }
        if (script_uses_quest(m->onEnter, q->id, how, sizeof how)) { ui_label((Rectangle){ rx, ry, rw, 20 }, TextFormat("%s / On enter   (%s)", m->id, how), theme.text, 0); ry += 20; shown++; }
        if (script_uses_quest(m->onLeave, q->id, how, sizeof how)) { ui_label((Rectangle){ rx, ry, rw, 20 }, TextFormat("%s / On leave   (%s)", m->id, how), theme.text, 0); ry += 20; shown++; }
    }
    for (int i = 0; i < p->itemCount && shown < 12; i++)
        if (script_uses_quest(p->items[i].use, q->id, how, sizeof how)) {
            ui_label((Rectangle){ rx, ry, rw, 20 }, TextFormat("item %s   (%s)", p->items[i].id, how), theme.text, 0);
            ry += 20; shown++;
        }
    if (!shown) ui_label((Rectangle){ rx, ry, rw, 20 }, "Nothing yet: the quest can't start until a script does 'quest start'.", theme.warn, 0);

    if (dirty) p->questsDirty = true;
    (void)oldId;
}
