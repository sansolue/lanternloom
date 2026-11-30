/* Modal dialogs: event editor, project/map/tileset/item creation, confirmations. */
#include "editor.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *DIR_LABELS[4] = { "Down", "Left", "Right", "Up" };
static const char *SPRITE_KIND_LABELS[3] = { "None (invisible)", "Character (3x4 sheet)", "Image (single picture)" };
static const char *TRIGGER_LABELS[3] = { "Talk (action button)", "Touch (step on / bump)", "Auto (on entering the map)" };
static const char *MOVE_LABELS[3] = { "Stand still", "Wander randomly", "Follow a route" };

static Rectangle centered(float w, float h)
{
    return (Rectangle){ (GetScreenWidth() - w) / 2, (GetScreenHeight() - h) / 2, w, h };
}

static bool enter_pressed(void)
{
    return !ui_text_focused() && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER));
}

/* ------------------------------------------------------------------ */
/* Recent projects                                                    */
/* ------------------------------------------------------------------ */

static void recent_path(char *out, int size)
{
    if (editor_is_packaged()) {   /* the install folder may be read-only (Program Files, a signed .app) */
        char dir[512];
        user_data_dir(dir, sizeof dir, "Lanternloom");
        if (!DirectoryExists(dir)) MakeDirectory(dir);
        snprintf(out, (size_t)size, "%s/editor_recent.txt", dir);
    } else {
        snprintf(out, (size_t)size, "%seditor_recent.txt", GetApplicationDirectory());
    }
}

void recent_load(Editor *ed)
{
    char path[600];
    recent_path(path, sizeof path);
    ed->recentCount = 0;
    if (!FileExists(path)) return;
    char *text = LoadFileText(path);
    if (!text) return;
    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor)) && ed->recentCount < MAX_RECENT) {
        char *line = str_trim(raw);
        if (*line) str_copy(ed->recent[ed->recentCount++], line, sizeof ed->recent[0]);
    }
    UnloadFileText(text);
}

void recent_add(Editor *ed, const char *root)
{
    if (ed->shotMode) return;
    char list[MAX_RECENT][512];
    int n = 0;
    str_copy(list[n++], root, sizeof list[0]);
    for (int i = 0; i < ed->recentCount && n < MAX_RECENT; i++)
        if (strcmp(ed->recent[i], root)) str_copy(list[n++], ed->recent[i], sizeof list[0]);
    memcpy(ed->recent, list, sizeof list);
    ed->recentCount = n;

    char path[600];
    recent_path(path, sizeof path);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < n; i++) fprintf(f, "%s\n", ed->recent[i]);
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* Event editor                                                       */
/* ------------------------------------------------------------------ */

static const char *SNIPPET_LABELS[] = {
    "say  (message)", "choice  (menu)", "if / else / endif", "set flag", "var gold += 10",
    "give item", "warp to map", "move character", "wait", "name  (speaker)",
    "portrait  (face in messages)", "notify  (popup)",
    "quest start", "quest stage", "quest done", "if quest ... done",
    "music  (change track)", "sound  (effect)",
};
static const char *SNIPPETS[] = {
    "say Hello there!\n",
    "say Pick one:\nchoice cancel\n  option Yes\n    say You chose yes.\n  option No\n    say You chose no.\nendchoice\n",
    "if some_flag\n  say The flag is set.\nelse\n  say The flag is not set.\nendif\n",
    "set some_flag\n",
    "var gold += 10\n",
    "give potion\n",
    "warp village 5 5 down\n",
    "move self left*2 face player\n",
    "wait 1\n",
    "name Narrator\n",
    "portrait mom happy\n",
    "notify Got something!\n",
    "quest start my_quest\n",
    "quest stage my_quest 2\n",
    "quest done my_quest\n",
    "if quest my_quest done\n  say Thanks for your help!\nelse\n  say Please help me!\nendif\n",
    "music village 1.0\n",
    "sound chest\n",
};
#define SNIPPET_COUNT ((int)(sizeof SNIPPETS / sizeof SNIPPETS[0]))

void open_event_dialog(Editor *ed, int index, bool isNew)
{
    EdMap *m = editor_current_map(ed);
    if (!m || index < 0 || index >= m->eventCount) return;
    edevent_copy(&ed->eventEdit, &m->events[index]);
    te_set(&ed->eventScript, ed->eventEdit.script ? ed->eventEdit.script : "");
    ed->eventEditIndex = index;
    ed->eventNew = isNew;
    ed->eventTemplate = -1;
    ed->eventError[0] = '\0';
    ed->dialog = DLG_EVENT;
    ui_unfocus();
}

/* Template mode: OK writes back to the template (back to Manage templates either way). */
static void close_template_editor(Editor *ed, bool apply)
{
    EdProject *p = &ed->project;
    int t = ed->eventTemplate;
    if (apply && t >= 0 && t < p->templateCount) {
        EdEvent *e = &ed->eventEdit;
        sanitize_ident(e->name);
        if (!e->name[0]) { snprintf(ed->eventError, sizeof ed->eventError, "The template needs a name."); return; }
        for (int i = 0; i < p->templateCount; i++)
            if (i != t && !strcmp(p->templates[i].name, e->name)) {
                snprintf(ed->eventError, sizeof ed->eventError, "Another template is already called '%s'.", e->name);
                return;
            }
        edevent_set_script(e, te_text(&ed->eventScript));
        e->x = e->y = 0;
        edevent_copy(&p->templates[t], e);
        p->templatesDirty = true;
        ui_status("Template '%s' updated. Save (Cmd+S) to write data/templates.txt.", e->name);
        str_copy(ed->dlgName, e->name, sizeof ed->dlgName);
    }
    ed->eventTemplate = -1;
    ed->dialog = DLG_TEMPLATES;
    ui_unfocus();
}

void open_template_editor(Editor *ed, int index)
{
    EdProject *p = &ed->project;
    if (index < 0 || index >= p->templateCount) return;
    edevent_copy(&ed->eventEdit, &p->templates[index]);
    te_set(&ed->eventScript, ed->eventEdit.script ? ed->eventEdit.script : "");
    ed->eventTemplate = index;
    ed->eventNew = false;
    ed->eventError[0] = '\0';
    ed->dialog = DLG_EVENT;
    ui_unfocus();
}

static void close_event_dialog(Editor *ed, bool apply)
{
    if (ed->eventTemplate >= 0) { close_template_editor(ed, apply); return; }
    EdMap *m = editor_current_map(ed);
    if (m && ed->eventEditIndex < m->eventCount) {
        if (apply) {
            EdEvent *e = &ed->eventEdit;
            sanitize_ident(e->name);
            if (!e->name[0]) str_copy(e->name, "Event", sizeof e->name);
            edevent_set_script(e, te_text(&ed->eventScript));
            if (!ed->eventNew) edmap_checkpoint(m); /* a new event already has its checkpoint */
            edevent_copy(&m->events[ed->eventEditIndex], e);
            m->dirty = true;
        } else if (ed->eventNew) {
            edmap_remove_event(m, ed->eventEditIndex);
            ed->eventSel = -1;
        }
    }
    ed->dialog = DLG_NONE;
    ui_unfocus();
}

static void event_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    EdEvent *e = &ed->eventEdit;
    EdMap *m = editor_current_map(ed);
    bool tpl = ed->eventTemplate >= 0;
    if (!m && !tpl) { ed->dialog = DLG_NONE; return; }

    float W = GetScreenWidth() - 120.0f, H = GetScreenHeight() - 100.0f;
    if (W > 1180) W = 1180;
    if (H > 760) H = 760;
    char title[96];
    if (tpl) snprintf(title, sizeof title, "Template: %s   (New %s... in the right-click menu)", e->name, e->name);
    else snprintf(title, sizeof title, "Event: %s   (map %s)", e->name, m->id);
    Rectangle in = ui_window(centered(W, H), title);

    /* --- properties column --- */
    float x = in.x, y = in.y, cw = 330, lw = 96, fw = cw - lw;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Name", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, e->name, sizeof e->name);
    if (tpl) ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "Menu name, and the base name for placed copies (Chest, Chest_2...)");
    y += UI_ROW + 6;
    if (tpl) {
        ui_label((Rectangle){ x, y, cw, UI_ROW }, "Use $NAME in the script for per-copy names.", theme.dim, 0);
    } else {
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Position", theme.text, 0);
        ui_intfield((Rectangle){ x + lw, y, fw / 2 - 4, UI_ROW }, &e->x, 0, m->w - 1);
        ui_intfield((Rectangle){ x + lw + fw / 2 + 4, y, fw / 2 - 4, UI_ROW }, &e->y, 0, m->h - 1);
    }
    y += UI_ROW + 14;

    ui_heading((Rectangle){ x, y, cw, 20 }, "Appearance");
    y += 22;
    int kind = (int)e->spriteKind;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Type", theme.text, 0);
    Rectangle kindR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 6;
    if (e->spriteKind != SPRITE_NONE) {
        const char *names[MAX_PROJECT_SPRITES];
        int sel = -1;
        for (int i = 0; i < p->spriteCount; i++) {
            names[i] = p->sprites[i];
            if (!strcmp(p->sprites[i], e->sprite)) sel = i;
        }
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Sprite", theme.text, 0);
        Rectangle sr = { x + lw, y, fw - 72, UI_ROW };
        y += UI_ROW + 6;
        int dir = (int)e->facing;
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Facing", theme.text, 0);
        Rectangle fr = { x + lw, y, fw - 72, UI_ROW };
        Rectangle prev = { x + cw - 64, y - UI_ROW - 6, 64, 64 };
        DrawRectangleRec(prev, theme.field);
        DrawRectangleLinesEx(prev, 1, theme.border);
        int frame = e->spriteKind == SPRITE_CHARACTER ? (int[]){ 0, 1, 2, 1 }[(int)(GetTime() * 4) % 4] : 0;
        ed_draw_sprite_preview(e->sprite, e->spriteKind, e->facing, frame, (Rectangle){ prev.x + 4, prev.y + 4, 56, 56 });
        y += UI_ROW + 6;
        if (y < prev.y + prev.height + 4) y = prev.y + prev.height + 4;
        if (ui_dropdown(fr, DIR_LABELS, 4, &dir)) e->facing = (Direction)dir;
        if (ui_dropdown(sr, names, p->spriteCount, &sel) && sel >= 0) str_copy(e->sprite, p->sprites[sel], sizeof e->sprite);
    }
    if (ui_dropdown(kindR, SPRITE_KIND_LABELS, 3, &kind)) {
        e->spriteKind = (SpriteKind)kind;
        if (kind != SPRITE_NONE && !e->sprite[0] && p->spriteCount > 0) str_copy(e->sprite, p->sprites[0], sizeof e->sprite);
    }
    y += 8;

    ui_heading((Rectangle){ x, y, cw, 20 }, "Behaviour");
    y += 22;
    int trig = (int)e->trigger;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Trigger", theme.text, 0);
    Rectangle trigR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 6;
    ui_checkbox((Rectangle){ x + lw, y, fw, UI_ROW }, "Passable (walk through)", &e->passable);
    y += UI_ROW + 6;
    int mv = (int)e->moveType;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Movement", theme.text, 0);
    Rectangle moveR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 6;
    if (e->moveType == MOVE_WANDER) {
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Radius", theme.text, 0);
        ui_intfield((Rectangle){ x + lw, y, 110, UI_ROW }, &e->wanderRadius, 0, 64);
        ui_label((Rectangle){ x + lw + 116, y, fw - 116, UI_ROW }, "0 = anywhere", theme.dim, 0);
        y += UI_ROW + 6;
    }
    if (e->moveType == MOVE_ROUTE) {
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Route", theme.text, 0);
        ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, e->route, sizeof e->route);
        ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "e.g. right*4 wait 1 left*4 wait 1  (repeats forever)");
        y += UI_ROW + 6;
    }
    if (e->moveType != MOVE_FIXED) {
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Speed", theme.text, 0);
        ui_floatfield((Rectangle){ x + lw, y, 110, UI_ROW }, &e->speed, 0.5f, 12, 0.5f);
        ui_label((Rectangle){ x + lw + 116, y, fw - 116, UI_ROW }, "tiles / sec", theme.dim, 0);
        y += UI_ROW + 6;
    }
    y += 8;
    ui_heading((Rectangle){ x, y, cw, 20 }, "Visibility (conditions)");
    y += 22;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Hide if", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, e->hideIf, sizeof e->hideIf);
    ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "e.g.  gate_open   /   gold >= 10   /   has old_key");
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Show if", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, e->showIf, sizeof e->showIf);
    ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "Leave empty to always show");

    /* dropdowns last so their popups don't fight with fields below */
    if (ui_dropdown(moveR, MOVE_LABELS, 3, &mv)) e->moveType = (MoveType)mv;
    if (ui_dropdown(trigR, TRIGGER_LABELS, 3, &trig)) e->trigger = (TriggerType)trig;

    /* --- script column --- */
    float sx = in.x + cw + 20, sw = in.x + in.width - sx;
    float bottom = in.y + in.height - UI_ROW - 10;
    ui_heading((Rectangle){ sx, in.y, 200, 20 }, "Script");
    static int snippet = -1;
    Rectangle insR = { sx + sw - 220, in.y - 2, 220, UI_ROW };
    if (ui_dropdown(insR, SNIPPET_LABELS, SNIPPET_COUNT, &snippet) && snippet >= 0) {
        ui_take_focus(&ed->eventScript);
        te_insert(&ed->eventScript, SNIPPETS[snippet]);
        snippet = -1;
    }
    if (snippet < 0) ui_label((Rectangle){ insR.x + 6, insR.y, insR.width - 26, insR.height }, "Insert command...", theme.dim, 0);
    Rectangle pickR = { insR.x - 214, insR.y, 206, UI_ROW };
    if (ui_button(pickR, "Pick warp destination...")) open_warp_dialog(ed, e->x, e->y, true);
    ui_tooltip(pickR, "Choose a map and click where the player arrives; inserts a warp line");

    float probH = 96;
    Rectangle teR = { sx, in.y + 24, sw, bottom - in.y - 24 - probH - 30 };
    te_draw(&ed->eventScript, teR);

    edevent_set_script(e, te_text(&ed->eventScript));
    validate_event(p, e, &ed->eventProblems);
    te_clear_marks(&ed->eventScript);
    for (int i = 0; i < ed->eventProblems.count; i++)
        if (ed->eventProblems.items[i].line > 0) te_mark_line(&ed->eventScript, ed->eventProblems.items[i].line);

    float py = teR.y + teR.height + 6;
    ui_heading((Rectangle){ sx, py, sw, 20 }, "Problems");
    draw_problems((Rectangle){ sx, py + 22, sw, probH }, &ed->eventProblems);

    /* --- buttons --- */
    float by = in.y + in.height - UI_ROW;
    if (!tpl && ui_button((Rectangle){ in.x, by, 120, UI_ROW }, "Delete event")) {
        if (!ed->eventNew) edmap_checkpoint(m);
        edmap_remove_event(m, ed->eventEditIndex);
        ed->eventSel = -1;
        ed->dialog = DLG_NONE;
        return;
    }
    if (ed->eventError[0]) ui_label((Rectangle){ in.x, by, in.width - 240, UI_ROW }, ed->eventError, theme.danger, 0);
    else ui_label((Rectangle){ in.x + (tpl ? 0 : 130), by, 400, UI_ROW }, "Cmd+Enter: OK    Esc: cancel", theme.border, 0);
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") ||
        (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused())) {
        close_event_dialog(ed, false);
        return;
    }
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "OK") ||
        (ui_cmd_down() && IsKeyPressed(KEY_ENTER))) {
        close_event_dialog(ed, true);
    }
}

/* ------------------------------------------------------------------ */
/* Map scripts (onenter / onleave)                                    */
/* ------------------------------------------------------------------ */

void open_map_script_dialog(Editor *ed, bool leave)
{
    EdMap *m = editor_current_map(ed);
    if (!m) return;
    const char *text = leave ? m->onLeave : m->onEnter;
    te_set(&ed->mapScript, text ? text : "");
    ed->mapScriptLeave = leave;
    ed->dialog = DLG_MAP_SCRIPT;
    ui_take_focus(&ed->mapScript);
}

static const char *MAP_SNIPPET_LABELS[] = {
    "if leaving <map>", "stay  (cancel leaving)", "say  (message)", "notify  (popup)", "if / else / endif", "set flag", "var name += 1",
};
static const char *MAP_SNIPPETS[] = {
    "if leaving village\n  say See you soon!\nendif\n",
    "stay\n",
    "say Hello!\n",
    "notify Welcome back!\n",
    "if some_flag\n  say The flag is set.\nelse\n  say The flag is not set.\nendif\n",
    "set some_flag\n",
    "var visits += 1\n",
};
#define MAP_SNIPPET_COUNT ((int)(sizeof MAP_SNIPPETS / sizeof MAP_SNIPPETS[0]))

static void map_script_dialog(Editor *ed)
{
    EdMap *m = editor_current_map(ed);
    if (!m) { ed->dialog = DLG_NONE; return; }
    bool leave = ed->mapScriptLeave;
    float W = GetScreenWidth() - 160.0f, H = GetScreenHeight() - 120.0f;
    if (W > 1000) W = 1000;
    if (H > 680) H = 680;
    char title[96];
    snprintf(title, sizeof title, "%s script: %s", leave ? "On leave" : "On enter", m->id);
    Rectangle in = ui_window(centered(W, H), title);

    float y = in.y;
    const char *help = leave
        ? "Runs just before a warp takes the player off this map, while the map is still visible."
        : "Runs every time the player arrives here (walking in, New Game, loading a save), then auto events run.";
    ui_label((Rectangle){ in.x, y, in.width - 230, 20 }, help, theme.dim, 0);
    static int snippet = -1;
    Rectangle insR = { in.x + in.width - 220, y - 2, 220, UI_ROW };
    y += 22;
    if (leave) {
        ui_label((Rectangle){ in.x, y, in.width, 20 },
                 "'if leaving <map>' checks the destination; 'stay' cancels the trip; 'warp' sends the player elsewhere.", theme.dim, 0);
        y += 22;
    }
    y += 4;

    float probH = 90, by = in.y + in.height - UI_ROW;
    Rectangle teR = { in.x, y, in.width, by - y - probH - 40 };
    te_draw(&ed->mapScript, teR);
    ed->mapScriptProblems.count = 0;
    validate_script(&ed->project, te_text(&ed->mapScript), &ed->mapScriptProblems);
    if (!leave)
        for (const char *q = te_text(&ed->mapScript); (q = strstr(q, "stay")); q += 4)
            if ((q == te_text(&ed->mapScript) || q[-1] == '\n' || q[-1] == ' ') && (q[4] == '\0' || q[4] == '\n' || q[4] == ' ')) {
                if (ed->mapScriptProblems.count < MAX_PROBLEMS) {
                    Problem *pr = &ed->mapScriptProblems.items[ed->mapScriptProblems.count++];
                    pr->line = 0;
                    snprintf(pr->text, sizeof pr->text, "'stay' only does something in an On leave script");
                }
                break;
            }
    te_clear_marks(&ed->mapScript);
    for (int i = 0; i < ed->mapScriptProblems.count; i++)
        if (ed->mapScriptProblems.items[i].line > 0) te_mark_line(&ed->mapScript, ed->mapScriptProblems.items[i].line);
    float py = teR.y + teR.height + 6;
    ui_heading((Rectangle){ in.x, py, 200, 20 }, "Problems");
    draw_problems((Rectangle){ in.x, py + 22, in.width, probH }, &ed->mapScriptProblems);

    if (ui_dropdown(insR, MAP_SNIPPET_LABELS, MAP_SNIPPET_COUNT, &snippet) && snippet >= 0) {
        ui_take_focus(&ed->mapScript);
        te_insert(&ed->mapScript, MAP_SNIPPETS[snippet]);
        snippet = -1;
    }
    if (snippet < 0) ui_label((Rectangle){ insR.x + 6, insR.y, insR.width - 26, insR.height }, "Insert command...", theme.dim, 0);

    ui_label((Rectangle){ in.x, by, 400, UI_ROW }, "Cmd+Enter: OK    Esc: cancel", theme.border, 0);
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused())) {
        ed->dialog = DLG_NONE;
        ui_unfocus();
        return;
    }
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "OK") || (ui_cmd_down() && IsKeyPressed(KEY_ENTER))) {
        char **slot = leave ? &m->onLeave : &m->onEnter;
        const char *now = te_text(&ed->mapScript);
        if (strcmp(*slot ? *slot : "", now)) {
            edmap_checkpoint(m);
            edmap_set_script(slot, now);
            m->dirty = true;
        }
        ed->dialog = DLG_NONE;
        ui_unfocus();
    }
}

/* ------------------------------------------------------------------ */
/* Warp destination picker                                            */
/* ------------------------------------------------------------------ */

void open_warp_dialog(Editor *ed, int srcX, int srcY, bool forScript)
{
    EdProject *p = &ed->project;
    if (p->mapCount == 0) return;
    /* default target: the first other map (a door usually leads elsewhere) */
    ed->warpMap = 0;
    for (int i = 0; i < p->mapCount; i++) if (i != ed->mapSel) { ed->warpMap = i; break; }
    const EdMap *t = p->maps[ed->warpMap];
    ed->warpX = t->hasStart ? t->startX : t->w / 2;
    ed->warpY = t->hasStart ? t->startY : t->h / 2;
    ed->warpDir = (int)DIR_DOWN;
    ed->warpSrcX = srcX;
    ed->warpSrcY = srcY;
    ed->warpForScript = forScript;
    ed->dialog = DLG_WARP;
    ui_unfocus();
}

static bool tile_blocked_ed(Editor *ed, const EdMap *m, int x, int y)
{
    Tileset *ts = editor_tileset_for(ed, m->tileset);
    char cells[LAYER_COUNT];
    for (int l = 0; l < LAYER_COUNT; l++) cells[l] = edmap_get(m, l, x, y);
    if (!ts) return tile_is_empty(cells[0]);
    return tileset_cell_blocked(ts, cells, LAYER_COUNT);
}

static void warp_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    EdMap *src = editor_current_map(ed);
    if (p->mapCount == 0 || (!src && !ed->warpForScript)) { ed->dialog = ed->warpForScript ? DLG_EVENT : DLG_NONE; return; }
    if (ed->warpMap < 0 || ed->warpMap >= p->mapCount) ed->warpMap = 0;
    EdMap *t = p->maps[ed->warpMap];

    float W = fminf(GetScreenWidth() - 120.0f, 1100), H = fminf(GetScreenHeight() - 100.0f, 720);
    Rectangle in = ui_window(centered(W, H), ed->warpForScript ? "Pick a warp destination" : TextFormat("New door / warp at %d, %d on '%s'", ed->warpSrcX, ed->warpSrcY, src->id));
    float x = in.x, y = in.y, lw = 90, cw = 290, fw = cw - lw;

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Go to map", theme.text, 0);
    const char *maps[MAX_PROJECT_MAPS];
    for (int i = 0; i < p->mapCount; i++) maps[i] = p->maps[i]->id;
    Rectangle mapR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Arrive at", theme.text, 0);
    ui_intfield((Rectangle){ x + lw, y, fw / 2 - 4, UI_ROW }, &ed->warpX, 0, t->w - 1);
    ui_intfield((Rectangle){ x + lw + fw / 2 + 4, y, fw / 2 - 4, UI_ROW }, &ed->warpY, 0, t->h - 1);
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Facing", theme.text, 0);
    Rectangle dirR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 14;

    ui_label((Rectangle){ x, y, cw, 20 }, "Click the map on the right to choose", theme.dim, 0);
    ui_label((Rectangle){ x, y + 18, cw, 20 }, "where the player arrives.", theme.dim, 0);
    y += 46;
    if (ed->warpX >= t->w) ed->warpX = t->w - 1;
    if (ed->warpY >= t->h) ed->warpY = t->h - 1;
    if (tile_blocked_ed(ed, t, ed->warpX, ed->warpY)) {
        ui_label((Rectangle){ x, y, cw, 20 }, "That tile is solid: the player", theme.warn, 0);
        ui_label((Rectangle){ x, y + 18, cw, 20 }, "would arrive stuck.", theme.warn, 0);
        y += 44;
    }
    int on = edmap_event_at(t, ed->warpX, ed->warpY);
    if (on >= 0 && !t->events[on].passable) {
        ui_label((Rectangle){ x, y, cw, 20 }, TextFormat("'%s' stands on that tile.", t->events[on].name), theme.warn, 0);
        y += 24;
    }
    if (!ed->warpForScript) {
        y += 10;
        ui_label((Rectangle){ x, y, cw, 20 }, "Tip: for a two-way door, add a warp", theme.dim, 0);
        ui_label((Rectangle){ x, y + 18, cw, 20 }, "back on the other map the same way.", theme.dim, 0);
    }

    /* preview of the target map; click to set the destination */
    Rectangle area = { in.x + cw + 20, in.y, in.width - cw - 20, in.height - UI_ROW - 12 };
    DrawRectangleRec(area, (Color){ 20, 21, 25, 255 });
    DrawRectangleLinesEx(area, 1, theme.border);
    float cell = fminf((area.width - 16) / t->w, (area.height - 16) / t->h);
    if (cell > 32) cell = 32;
    float ox = area.x + (area.width - cell * t->w) / 2, oy = area.y + (area.height - cell * t->h) / 2;
    Tileset *ts = editor_tileset_for(ed, t->tileset);
    float time = (float)GetTime();
    for (int l = 0; l < LAYER_COUNT && ts; l++)
        for (int ty = 0; ty < t->h; ty++)
            for (int tx = 0; tx < t->w; tx++) {
                ed_draw_map_tile(ts, t, l, tx, ty, (Rectangle){ ox + tx * cell, oy + ty * cell, cell, cell }, time, WHITE);
            }
    for (int i = 0; i < t->eventCount; i++)
        ed_draw_event(&t->events[i], ox + t->events[i].x * cell, oy + t->events[i].y * cell, cell, false);
    Vector2 mouse = GetMousePosition();
    int hx = (int)floorf((mouse.x - ox) / cell), hy = (int)floorf((mouse.y - oy) / cell);
    bool inside = ui_hover(area) && hx >= 0 && hy >= 0 && hx < t->w && hy < t->h;
    if (inside) {
        DrawRectangleLinesEx((Rectangle){ ox + hx * cell, oy + hy * cell, cell, cell }, 1, WHITE);
        ui_tooltip(area, TextFormat("%d, %d", hx, hy));
        if (ui_pressed(area)) { ed->warpX = hx; ed->warpY = hy; }
    }
    Rectangle dest = { ox + ed->warpX * cell, oy + ed->warpY * cell, cell, cell };
    DrawRectangleRec(dest, (Color){ 80, 230, 120, 90 });
    DrawRectangleLinesEx(dest, 2, (Color){ 80, 230, 120, 255 });
    /* facing arrow */
    float cx = dest.x + cell / 2, cy = dest.y + cell / 2, a = cell * 0.3f;
    int dx = dir_dx((Direction)ed->warpDir), dy = dir_dy((Direction)ed->warpDir);
    DrawLineEx((Vector2){ cx, cy }, (Vector2){ cx + dx * a, cy + dy * a }, 2, WHITE);
    ui_label((Rectangle){ area.x + 8, area.y + 4, area.width - 16, 20 }, TextFormat("%s  (%d x %d)", t->id, t->w, t->h), theme.dim, 0);

    static const char *dirs[4] = { "Down", "Left", "Right", "Up" };
    if (ui_dropdown(dirR, dirs, 4, &ed->warpDir)) {}
    int sel = ed->warpMap;
    if (ui_dropdown(mapR, maps, p->mapCount, &sel) && sel != ed->warpMap) {
        ed->warpMap = sel;
        t = p->maps[sel];
        ed->warpX = t->hasStart ? t->startX : t->w / 2;
        ed->warpY = t->hasStart ? t->startY : t->h / 2;
    }

    char line[MAX_TEXT];
    snprintf(line, sizeof line, "warp %s %d %d %s", p->maps[ed->warpMap]->id, ed->warpX, ed->warpY, dir_name((Direction)ed->warpDir));
    float by = in.y + in.height - UI_ROW;
    ui_label((Rectangle){ in.x, by, 500, UI_ROW }, line, theme.dim, 0);
    if (ui_button((Rectangle){ in.x + in.width - 250, by, 110, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused())) {
        ed->dialog = ed->warpForScript ? DLG_EVENT : DLG_NONE;
        return;
    }
    if (ui_button((Rectangle){ in.x + in.width - 134, by, 134, UI_ROW }, ed->warpForScript ? "Insert" : "Create warp") || enter_pressed()) {
        if (ed->warpForScript) {
            ed->dialog = DLG_EVENT;
            ui_take_focus(&ed->eventScript);
            te_insert(&ed->eventScript, TextFormat("%s\n", line));
            return;
        }
        if (edmap_event_at(src, ed->warpSrcX, ed->warpSrcY) >= 0) { ui_status("There's already an event on that tile."); ed->dialog = DLG_NONE; return; }
        edmap_checkpoint(src);
        int idx = edmap_add_event(src, "warp", ed->warpSrcX, ed->warpSrcY);
        if (idx >= 0) {
            EdEvent *e = &src->events[idx];
            e->passable = true;
            e->trigger = TRIGGER_TOUCH;
            edevent_set_script(e, line);
            ed->tool = TOOL_EVENTS;
            ed->eventSel = idx;
            ui_status("Warp created: stepping on %d, %d goes to '%s' at %d, %d.", ed->warpSrcX, ed->warpSrcY, p->maps[ed->warpMap]->id, ed->warpX, ed->warpY);
        }
        ed->dialog = DLG_NONE;
    }
}

/* ------------------------------------------------------------------ */
/* Event templates                                                    */
/* ------------------------------------------------------------------ */

void open_templates_dialog(Editor *ed, int x, int y)
{
    ed->tplX = x;
    ed->tplY = y;
    if (ed->tplSel >= ed->project.templateCount) ed->tplSel = 0;
    ed->dlgName[0] = '\0';
    if (ed->project.templateCount > 0) str_copy(ed->dlgName, ed->project.templates[ed->tplSel].name, sizeof ed->dlgName);
    ed->dialog = DLG_TEMPLATES;
}

void open_save_template_dialog(Editor *ed, int eventIndex)
{
    EdMap *m = editor_current_map(ed);
    if (!m || eventIndex < 0 || eventIndex >= m->eventCount) return;
    ed->tplFromEvent = eventIndex;
    /* "Chest_3" -> suggest "Chest" */
    str_copy(ed->dlgName, m->events[eventIndex].name, sizeof ed->dlgName);
    char *us = strrchr(ed->dlgName, '_');
    if (us && us[1] && strspn(us + 1, "0123456789") == strlen(us + 1)) *us = '\0';
    ed->dlgError[0] = '\0';
    ed->dialog = DLG_SAVE_TEMPLATE;
}

static void save_template_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    EdMap *m = editor_current_map(ed);
    if (!m || ed->tplFromEvent >= m->eventCount) { ed->dialog = DLG_NONE; return; }
    const EdEvent *e = &m->events[ed->tplFromEvent];
    Rectangle in = ui_window(centered(520, 250), TextFormat("Save '%s' as a template", e->name));
    float x = in.x, y = in.y, lw = 70;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Name", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, in.width - lw, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
    y += UI_ROW + 10;
    ui_label((Rectangle){ x, y, in.width, 20 }, "It appears as \"New <name>...\" when you right-click a tile.", theme.dim, 0);
    y += 20;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Copies the sprite, behaviour, conditions and script.", theme.dim, 0);
    y += 20;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Tip: use $NAME in the script for things unique to each copy,", theme.dim, 0);
    y += 20;
    ui_label((Rectangle){ x, y, in.width, 20 }, "e.g.  ifnot opened_$NAME", theme.dim, 0);
    y += 24;
    bool replaces = false;
    char clean[MAX_IDENT];
    str_copy(clean, ed->dlgName, sizeof clean);
    sanitize_ident(clean);
    for (int i = 0; i < p->templateCount; i++) if (!strcmp(p->templates[i].name, clean)) replaces = true;
    if (replaces) ui_label((Rectangle){ x, y, in.width, 20 }, TextFormat("Replaces the existing '%s' template.", clean), theme.warn, 0);
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y, in.width, 20 }, ed->dlgError, theme.danger, 0);

    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Save") || enter_pressed()) {
        if (project_add_template(p, e, ed->dlgName) < 0) { snprintf(ed->dlgError, sizeof ed->dlgError, "Too many templates (max %d).", MAX_TEMPLATES); return; }
        ui_status("Saved template '%s'. Right-click a tile to use it.", clean[0] ? clean : "Template");
        ed->dialog = DLG_NONE;
    }
}

static void templates_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    Rectangle in = ui_window(centered(720, 460), "Event templates");
    float x = in.x, y = in.y, lw = 300;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Templates are this project's own \"New ...\" entries (saved in data/templates.txt).", theme.dim, 0);
    y += 26;

    static char labels[MAX_TEMPLATES][MAX_IDENT + 48];
    const char *items[MAX_TEMPLATES];
    for (int i = 0; i < p->templateCount; i++) {
        const char *missing = project_template_missing(p, i);
        snprintf(labels[i], sizeof labels[i], "%s%s%s", p->templates[i].name, missing[0] ? "   - " : "", missing);
        items[i] = labels[i];
    }
    int before = ed->tplSel;
    float listH = in.y + in.height - y - UI_ROW - 12;
    ui_list((Rectangle){ x, y, lw, listH }, items, p->templateCount, &ed->tplSel, &ed->tplScroll, NULL);
    if (before != ed->tplSel && ed->tplSel >= 0 && ed->tplSel < p->templateCount)
        str_copy(ed->dlgName, p->templates[ed->tplSel].name, sizeof ed->dlgName);

    float rx = x + lw + 16, rw = in.width - lw - 16;
    if (p->templateCount == 0) {
        ui_label((Rectangle){ rx, y, rw, 20 }, "No templates yet.", theme.text, 0);
        ui_label((Rectangle){ rx, y + 22, rw, 20 }, "Make an event the way you like it, then", theme.dim, 0);
        ui_label((Rectangle){ rx, y + 40, rw, 20 }, "right-click it and choose Save as template.", theme.dim, 0);
    } else if (ed->tplSel >= 0 && ed->tplSel < p->templateCount) {
        EdEvent *t = &p->templates[ed->tplSel];
        Rectangle prev = { rx, y, 72, 72 };
        DrawRectangleRec(prev, theme.field);
        ed_draw_sprite_preview(t->sprite, t->spriteKind, t->facing, 1, (Rectangle){ prev.x + 6, prev.y + 6, 60, 60 });
        if (t->spriteKind == SPRITE_NONE) ui_label(prev, "(no sprite)", theme.dim, 1);
        int lines = 1;
        for (const char *q = t->script; q && *q; q++) if (*q == '\n') lines++;
        ui_label((Rectangle){ rx + 84, y, rw - 84, 20 }, TextFormat("%s %s", t->spriteKind == SPRITE_CHARACTER ? "sprite" : t->spriteKind == SPRITE_IMAGE ? "image" : "invisible", t->sprite), theme.text, 0);
        ui_label((Rectangle){ rx + 84, y + 20, rw - 84, 20 }, TextFormat("%d script line%s", lines, lines == 1 ? "" : "s"), theme.dim, 0);
        const char *missing = project_template_missing(p, ed->tplSel);
        if (missing[0]) ui_label((Rectangle){ rx + 84, y + 40, rw - 84, 20 }, TextFormat("Can't be placed: %s", missing), theme.warn, 0);
        y += 86;
        ui_label((Rectangle){ rx, y, 60, UI_ROW }, "Name", theme.text, 0);
        ui_textfield((Rectangle){ rx + 60, y, rw - 60 - 92, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
        if (ui_button((Rectangle){ rx + rw - 86, y, 86, UI_ROW }, "Rename")) {
            char clean[MAX_IDENT];
            str_copy(clean, ed->dlgName, sizeof clean);
            sanitize_ident(clean);
            if (clean[0]) { str_copy(t->name, clean, sizeof t->name); p->templatesDirty = true; }
        }
        y += UI_ROW + 10;
        if (ui_button((Rectangle){ rx, y, rw, UI_ROW }, "Edit...")) {
            open_template_editor(ed, ed->tplSel);
            return;
        }
        ui_tooltip((Rectangle){ rx, y, rw, UI_ROW }, "Change the template's sprite, behaviour, conditions and script");
        y += UI_ROW + 6;
        if (ed->tplX >= 0 && ui_button_ex((Rectangle){ rx, y, rw, UI_ROW }, TextFormat("Place on tile %d, %d", ed->tplX, ed->tplY), false, !missing[0])) {
            EdMap *m = editor_current_map(ed);
            ed->dialog = DLG_NONE;
            if (m) create_from_template(ed, m, ed->tplSel, ed->tplX, ed->tplY);
            return;
        }
        y += UI_ROW + 6;
        if (ui_button((Rectangle){ rx, y, rw, UI_ROW }, "Delete template")) {
            project_delete_template(p, ed->tplSel);
            if (ed->tplSel >= p->templateCount) ed->tplSel = p->templateCount - 1;
            if (ed->tplSel >= 0) str_copy(ed->dlgName, p->templates[ed->tplSel].name, sizeof ed->dlgName);
        }
        y += UI_ROW + 16;
        ui_label((Rectangle){ rx, y, rw, 20 }, "Editing a template doesn't change copies already", theme.dim, 0);
        ui_label((Rectangle){ rx, y + 18, rw, 20 }, "placed on maps; only new ones.", theme.dim, 0);
    }
    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Close") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
}

/* ------------------------------------------------------------------ */
/* Rename map                                                         */
/* ------------------------------------------------------------------ */

static void rename_map_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    EdMap *m = editor_current_map(ed);
    if (!m) { ed->dialog = DLG_NONE; return; }
    Rectangle in = ui_window(centered(520, 270), TextFormat("Rename map '%s'", m->id));
    float x = in.x, y = in.y, lw = 90;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "New ID", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, in.width - lw, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
    y += UI_ROW + 4;
    char clean[MAX_IDENT];
    str_copy(clean, ed->dlgName, sizeof clean);
    sanitize_ident(clean);
    if (strcmp(clean, ed->dlgName))
        ui_label((Rectangle){ x + lw, y, in.width - lw, 20 }, TextFormat("Will be saved as: %s", clean), theme.dim, 0);
    y += 26;

    int refs, places, settings;
    project_count_map_refs(p, m->id, &refs, &places, &settings);
    ui_heading((Rectangle){ x, y, in.width, 20 }, "Also updates");
    y += 22;
    if (refs) ui_label((Rectangle){ x, y, in.width, 20 }, TextFormat("%d warp / leaving reference%s in %d place%s (maps and items)", refs, refs == 1 ? "" : "s", places, places == 1 ? "" : "s"), theme.text, 0);
    else ui_label((Rectangle){ x, y, in.width, 20 }, "No scripts refer to this map.", theme.dim, 0);
    y += 20;
    if (settings) ui_label((Rectangle){ x, y, in.width, 20 }, "The game's start / title-screen map setting", theme.text, 0), y += 20;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Save files made on this map (when you save the project)", theme.dim, 0);
    y += 24;
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y, in.width, 20 }, ed->dlgError, theme.danger, 0);

    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Rename") || enter_pressed()) {
        char old[MAX_IDENT];
        str_copy(old, m->id, sizeof old);
        int idx = project_rename_map(p, ed->mapSel, ed->dlgName, ed->dlgError, sizeof ed->dlgError);
        if (idx >= 0) {
            ed->mapSel = idx;
            ed->camForMap = idx;   /* same map, keep the view */
            ed->lastSizeMap = idx;
            ed->dialog = DLG_NONE;
            if (strcmp(old, p->maps[idx]->id))
                ui_status("Renamed '%s' to '%s' and updated %d reference%s. Save to apply on disk.", old, p->maps[idx]->id, refs + settings, refs + settings == 1 ? "" : "s");
        }
    }
}

/* ------------------------------------------------------------------ */
/* Project dialogs                                                    */
/* ------------------------------------------------------------------ */

void default_location(char *out, int size)
{
    const char *home = getenv("HOME");
    if (!home) home = getenv("USERPROFILE");
    snprintf(out, (size_t)size, "%s/AdventureProjects", home ? home : ".");
}

static void new_project_dialog(Editor *ed)
{
    Rectangle in = ui_window(centered(560, 330), "New Project");
    float x = in.x, y = in.y, lw = 100, fw = in.width - lw;
    if (!ed->dlgPath[0]) default_location(ed->dlgPath, sizeof ed->dlgPath);

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Game title", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Location", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, ed->dlgPath, sizeof ed->dlgPath);
    y += UI_ROW + 14;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Start from", theme.text, 0);
    float bw = (fw - 8) / 2;
    if (ui_button_ex((Rectangle){ x + lw, y, bw, 30 }, "Empty project", ed->dlgSel == 0, true)) ed->dlgSel = 0;
    if (ui_button_ex((Rectangle){ x + lw + bw + 8, y, bw, 30 }, "Copy of the sample game", ed->dlgSel == 1, true)) ed->dlgSel = 1;
    y += 36;
    ui_label((Rectangle){ x + lw, y, fw, 20 },
             ed->dlgSel == 0 ? "One blank map, the sample tileset and a player sprite." : "Greenvale: maps, NPCs, items and a small quest to learn from.",
             theme.dim, 0);
    y += 30;

    char folder[128];
    str_copy(folder, ed->dlgName[0] ? ed->dlgName : "MyAdventure", sizeof folder);
    sanitize_ident(folder);
    char root[700];
    snprintf(root, sizeof root, "%s/%s", ed->dlgPath, folder);
    ui_label((Rectangle){ x, y, in.width, 20 }, TextFormat("Will create: %s", root), theme.dim, 0);
    y += 24;
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y, in.width, 20 }, ed->dlgError, theme.danger, 0);

    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Create") || enter_pressed()) {
        if (!folder[0]) { snprintf(ed->dlgError, sizeof ed->dlgError, "Please enter a title."); return; }
        MakeDirectory(ed->dlgPath);
        if (project_create(root, ed->dlgName[0] ? ed->dlgName : folder, ed->dlgSel ? TEMPLATE_SAMPLE : TEMPLATE_EMPTY, ed->dlgError, sizeof ed->dlgError)) {
            ed->dialog = DLG_NONE;
            editor_request_open(ed, root);
            ed->dlgName[0] = '\0';
        }
    }
}

static void open_project_dialog(Editor *ed)
{
    Rectangle in = ui_window(centered(640, 440), "Open Project");
    float x = in.x, y = in.y;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Project folder (the one containing maps/, tilesets/, sprites/, data/):", theme.dim, 0);
    y += 24;
    ui_textfield((Rectangle){ x, y, in.width - 90, UI_ROW }, ed->dlgPath, sizeof ed->dlgPath);
    bool open = ui_button((Rectangle){ x + in.width - 84, y, 84, UI_ROW }, "Open");
    y += UI_ROW + 14;
    ui_heading((Rectangle){ x, y, in.width, 20 }, "Recent (double-click)");
    y += 22;
    const char *items[MAX_RECENT];
    for (int i = 0; i < ed->recentCount; i++) items[i] = ed->recent[i];
    bool activated = false;
    float listH = in.y + in.height - y - UI_ROW - 40;
    if (ui_list((Rectangle){ x, y, in.width, listH }, items, ed->recentCount, &ed->recentSel, &ed->recentScroll, &activated) && ed->recentSel >= 0)
        str_copy(ed->dlgPath, ed->recent[ed->recentSel], sizeof ed->dlgPath);
    y += listH + 6;
    ui_label((Rectangle){ x, y, in.width, 20 }, "You can also drag a project folder onto the window.", theme.dim, 0);
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y + 18, in.width, 20 }, ed->dlgError, theme.danger, 0);

    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (open || activated || enter_pressed()) {
        char maps[600];
        snprintf(maps, sizeof maps, "%s/maps", ed->dlgPath);
        if (!DirectoryExists(maps)) snprintf(ed->dlgError, sizeof ed->dlgError, "That folder isn't a project (no maps/ inside).");
        else { char root[512]; str_copy(root, ed->dlgPath, sizeof root); ed->dialog = DLG_NONE; editor_request_open(ed, root); }
    }
}

/* ------------------------------------------------------------------ */
/* New map / tileset / item                                           */
/* ------------------------------------------------------------------ */

static void new_map_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    Rectangle in = ui_window(centered(460, 282), "New Map");
    float x = in.x, y = in.y, lw = 90, fw = in.width - lw;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Name", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Size", theme.text, 0);
    ui_intfield((Rectangle){ x + lw, y, 120, UI_ROW }, &ed->dlgW, 1, MAX_MAP_W);
    ui_label((Rectangle){ x + lw + 120, y, 20, UI_ROW }, "x", theme.dim, 1);
    ui_intfield((Rectangle){ x + lw + 140, y, 120, UI_ROW }, &ed->dlgH, 1, MAX_MAP_H);
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Tileset", theme.text, 0);
    const char *names[MAX_PROJECT_TILESETS];
    for (int i = 0; i < p->tilesetCount; i++) names[i] = p->tilesets[i].name;
    if (ed->dlgSel >= p->tilesetCount) ed->dlgSel = 0;
    Rectangle tsR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Inside", theme.text, 0);
    static const char *parents[MAX_PROJECT_MAPS + 1];
    parents[0] = "(top level)";
    for (int i = 0; i < p->mapCount; i++) parents[i + 1] = p->maps[i]->id;
    if (ed->dlgSel2 < 0 || ed->dlgSel2 > p->mapCount) ed->dlgSel2 = 0;
    Rectangle parR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 10;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Names become file names: letters, digits and _ only.", theme.dim, 0);
    y += 22;
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y, in.width, 20 }, ed->dlgError, theme.danger, 0);
    ui_dropdown(parR, parents, p->mapCount + 1, &ed->dlgSel2);
    ui_dropdown(tsR, names, p->tilesetCount, &ed->dlgSel);

    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Create") || enter_pressed()) {
        if (p->tilesetCount == 0) { snprintf(ed->dlgError, sizeof ed->dlgError, "Create a tileset first (Tilesets tab)."); return; }
        int idx = project_add_map(p, ed->dlgName, ed->dlgW, ed->dlgH, p->tilesets[ed->dlgSel].name, ed->dlgSel2 > 0 ? p->maps[ed->dlgSel2 - 1]->id : "", ed->dlgError, sizeof ed->dlgError);
        if (idx >= 0) {
            ed->mapSel = idx;
            ed->camForMap = -1;
            ed->eventSel = -1;
            ed->dialog = DLG_NONE;
            ed->tab = TAB_MAPS;
            ui_status("Created map '%s' (not saved yet)", p->maps[idx]->id);
        }
    }
}

static int list_tileset_images(char names[][MAX_IDENT * 2], int max)
{
    char dir[512];
    project_path(dir, sizeof dir, "tilesets");
    if (!DirectoryExists(dir)) return 0;
    FilePathList list = LoadDirectoryFilesEx(dir, ".png", false);
    int n = 0;
    for (unsigned i = 0; i < list.count && n < max; i++) str_copy(names[n++], GetFileName(list.paths[i]), MAX_IDENT * 2);
    UnloadDirectoryFiles(list);
    return n;
}

static void new_tileset_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    Rectangle in = ui_window(centered(560, 300), "New Tileset");
    float x = in.x, y = in.y, lw = 100, fw = in.width - lw;
    static char images[64][MAX_IDENT * 2];
    int n = list_tileset_images(images, 64);
    const char *items[64];
    int sel = -1;
    for (int i = 0; i < n; i++) { items[i] = images[i]; if (!strcmp(images[i], ed->dlgPath)) sel = i; }

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Name", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Image", theme.text, 0);
    Rectangle imgR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Tile size", theme.text, 0);
    ui_intfield((Rectangle){ x + lw, y, 120, UI_ROW }, &ed->dlgW, 4, 128);
    ui_label((Rectangle){ x + lw + 128, y, fw - 128, UI_ROW }, "pixels (square tiles)", theme.dim, 0);
    y += UI_ROW + 12;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Images come from the project's tilesets/ folder.", theme.dim, 0);
    y += 20;
    ui_label((Rectangle){ x, y, in.width, 20 }, "To add one, drag a .png onto the window while on the Tilesets tab.", theme.dim, 0);
    y += 24;
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y, in.width, 20 }, ed->dlgError, theme.danger, 0);
    if (ui_dropdown(imgR, items, n, &sel) && sel >= 0) str_copy(ed->dlgPath, images[sel], sizeof ed->dlgPath);

    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Create") || enter_pressed()) {
        if (!ed->dlgPath[0]) { snprintf(ed->dlgError, sizeof ed->dlgError, "Choose an image."); return; }
        int idx = project_add_tileset(p, ed->dlgName, ed->dlgPath, ed->dlgW, ed->dlgError, sizeof ed->dlgError);
        if (idx >= 0) {
            ed->tilesetSel = idx;
            ed->tileSel = 0;
            ed->defSel = 0;
            ed->tab = TAB_TILESETS;
            ed->dialog = DLG_NONE;
            ui_status("Created tileset '%s'. Click tiles to give them characters.", p->tilesets[idx].name);
        }
    }
}

static void new_item_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    Rectangle in = ui_window(centered(440, 200), "New Item");
    float x = in.x, y = in.y, lw = 60;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "ID", theme.text, 0);
    ui_textfield((Rectangle){ x + lw, y, in.width - lw, UI_ROW }, ed->dlgName, sizeof ed->dlgName);
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Used in scripts: give <id>, take <id>, if has <id>", theme.dim, 0);
    y += 24;
    if (ed->dlgError[0]) ui_label((Rectangle){ x, y, in.width, 20 }, ed->dlgError, theme.danger, 0);
    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || (IsKeyPressed(KEY_ESCAPE) && !ui_text_focused()))
        ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Create") || enter_pressed()) {
        char id[MAX_IDENT];
        str_copy(id, ed->dlgName, sizeof id);
        sanitize_ident(id);
        for (int i = 0; i < p->itemCount; i++)
            if (!strcmp(p->items[i].id, id)) { snprintf(ed->dlgError, sizeof ed->dlgError, "That ID is taken."); return; }
        if (!id[0]) { snprintf(ed->dlgError, sizeof ed->dlgError, "Enter an ID."); return; }
        int idx = project_add_item(p, id);
        if (idx >= 0) { ed->itemSel = idx; ed->dialog = DLG_NONE; }
    }
}

/* ------------------------------------------------------------------ */
/* Confirmations                                                      */
/* ------------------------------------------------------------------ */

static void do_confirmed(Editor *ed)
{
    EdProject *p = &ed->project;
    char err[256] = "";
    switch (ed->confirmKind) {
    case CONFIRM_DELETE_MAP:
        if (project_delete_map(p, ed->confirmIndex, err, sizeof err)) {
            if (ed->mapSel >= p->mapCount) ed->mapSel = p->mapCount - 1;
            ed->camForMap = -1;
            ui_status("Map deleted.");
        }
        break;
    case CONFIRM_DELETE_TILESET:
        if (project_delete_tileset(p, ed->confirmIndex, err, sizeof err)) {
            if (ed->tilesetSel >= p->tilesetCount) ed->tilesetSel = p->tilesetCount - 1;
            ui_status("Tileset deleted.");
        }
        break;
    case CONFIRM_DELETE_ITEM:
        project_delete_item(p, ed->confirmIndex);
        if (ed->itemSel >= p->itemCount) ed->itemSel = p->itemCount - 1;
        ed->itemScriptFor = -2;
        break;
    case CONFIRM_DELETE_PAGE: {
        StatusDb *db = &p->status;
        int i = ed->confirmIndex;
        if (i < 0 || i >= db->pageCount) break;
        for (int m = 0; m < db->meterCount; m++)
            if (!strcmp(db->meters[m].page, db->pages[i].id)) db->meters[m].page[0] = '\0';  /* -> (no page) */
        memmove(&db->pages[i], &db->pages[i + 1], sizeof db->pages[0] * (size_t)(db->pageCount - i - 1));
        db->pageCount--;
        if (ed->statusPage > db->pageCount) ed->statusPage = db->pageCount;
        ed->statusMeter = -1;
        p->statusDirty = true;
        break;
    }
    case CONFIRM_DELETE_METER: {
        StatusDb *db = &p->status;
        int i = ed->confirmIndex;
        if (i < 0 || i >= db->meterCount) break;
        memmove(&db->meters[i], &db->meters[i + 1], sizeof db->meters[0] * (size_t)(db->meterCount - i - 1));
        db->meterCount--;
        ed->statusMeter = -1;
        p->statusDirty = true;
        break;
    }
    case CONFIRM_REMOVE_TILEDEF:
        if (ed->tilesetSel >= 0) {
            p->tilesets[ed->tilesetSel].defs[ed->confirmIndex].defined = false;
            p->tilesetDirty[ed->tilesetSel] = true;
            ed->defSel = 0;
        }
        break;
    }
    if (err[0]) ui_status("%s", err);
}

static void confirm_dialog(Editor *ed)
{
    Rectangle in = ui_window(centered(480, 170), "Are you sure?");
    ui_label((Rectangle){ in.x, in.y, in.width, 40 }, ed->confirmMsg, theme.text, 0);
    float by = in.y + in.height - UI_ROW;
    if (ui_button((Rectangle){ in.x + in.width - 220, by, 104, UI_ROW }, "Cancel") || IsKeyPressed(KEY_ESCAPE)) ed->dialog = DLG_NONE;
    if (ui_button((Rectangle){ in.x + in.width - 108, by, 108, UI_ROW }, "Delete")) {
        ed->dialog = DLG_NONE;
        do_confirmed(ed);
    }
}

static void unsaved_dialog(Editor *ed)
{
    Rectangle in = ui_window(centered(500, 170), "Unsaved changes");
    ui_label((Rectangle){ in.x, in.y, in.width, 24 }, "This project has unsaved changes.", theme.text, 0);
    ui_label((Rectangle){ in.x, in.y + 24, in.width, 24 }, "Save them first?", theme.dim, 0);
    float by = in.y + in.height - UI_ROW;
    bool proceed = false;
    if (ui_button((Rectangle){ in.x, by, 104, UI_ROW }, "Cancel") || IsKeyPressed(KEY_ESCAPE)) {
        ed->dialog = DLG_NONE;
        ed->pendingOpen[0] = '\0';
        ed->quitAfterUnsaved = false;
        return;
    }
    if (ui_button((Rectangle){ in.x + in.width - 270, by, 140, UI_ROW }, "Don't save")) proceed = true;
    if (ui_button((Rectangle){ in.x + in.width - 122, by, 122, UI_ROW }, "Save")) {
        char err[256];
        if (project_save(&ed->project, err, sizeof err) < 0) { ui_status("Save failed: %s", err); ed->dialog = DLG_NONE; return; }
        proceed = true;
    }
    if (!proceed) return;
    ed->dialog = DLG_NONE;
    if (ed->quitAfterUnsaved) { ed->quit = true; return; }
    if (ed->pendingOpen[0]) {
        char root[512];
        str_copy(root, ed->pendingOpen, sizeof root);
        ed->pendingOpen[0] = '\0';
        ed->hasProject = false; /* skip the dirty check on purpose */
        editor_open_project(ed, root);
    }
}

void dialogs_draw(Editor *ed)
{
    switch (ed->dialog) {
    case DLG_EVENT:        event_dialog(ed); break;
    case DLG_NEW_PROJECT:  new_project_dialog(ed); break;
    case DLG_OPEN_PROJECT: open_project_dialog(ed); break;
    case DLG_NEW_MAP:      new_map_dialog(ed); break;
    case DLG_NEW_TILESET:  new_tileset_dialog(ed); break;
    case DLG_NEW_ITEM:     new_item_dialog(ed); break;
    case DLG_CONFIRM:      confirm_dialog(ed); break;
    case DLG_UNSAVED:      unsaved_dialog(ed); break;
    case DLG_MAP_SCRIPT:   map_script_dialog(ed); break;
    case DLG_RENAME_MAP:   rename_map_dialog(ed); break;
    case DLG_WARP:         warp_dialog(ed); break;
    case DLG_TEMPLATES:    templates_dialog(ed); break;
    case DLG_SAVE_TEMPLATE: save_template_dialog(ed); break;
    case DLG_EXPORT:       export_dialog(ed); break;
    case DLG_NONE:         break;
    }
}
