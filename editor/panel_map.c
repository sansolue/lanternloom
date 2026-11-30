/* Maps tab: map list & properties (left), canvas (center), tools/layers/palette (right). */
#include "editor.h"
#include "assets.h"
#include "util.h"
#include "raymath.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LEFT_W  250
#define RIGHT_W 290
#define CELL    36

static const char *TOOL_NAMES[TOOL_COUNT] = { "Pencil", "Rect", "Fill", "Erase", "Pick", "Events", "Start" };
static const char *TOOL_KEYS[TOOL_COUNT] = { "P", "R", "F", "E", "I", "V", "T" };
static const char *TOOL_TIPS[TOOL_COUNT] = {
    "Paint tiles (P). Alt/Option+click picks a tile.",
    "Fill a rectangle (R)",
    "Flood fill (F)",
    "Erase tiles on the current layer (E)",
    "Pick the tile under the cursor (I)",
    "Place, move and edit events (V). Double-click to create/edit.",
    "Set the player's start position on this map (T)",
};
static const char *LAYER_LABELS[LAYER_COUNT] = { "Ground", "Decor", "Overhead" };
static const char *DIR_LABELS[4] = { "down", "left", "right", "up" };

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

static void draw_tile_tinted(const Tileset *ts, char c, Rectangle dst, float time, Color tint)
{
    const TileDef *d = tileset_def(ts, c);
    if (!d) return;
    int index = d->index;
    if (d->animFrames > 1 && d->animSpeed > 0) index += (int)(time / d->animSpeed) % d->animFrames;
    Texture2D tex = assets_texture(ts->image);
    int size = ts->tileSize > 0 ? ts->tileSize : TILE_SIZE;
    int cols = tex.width / size;
    if (cols <= 0) cols = 1;
    Rectangle src = { (float)((index % cols) * size), (float)((index / cols) * size), (float)size, (float)size };
    DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0, tint);
}

/* Whole-number pixel sizes at every level (a 16px tile is 4..128 screen px). */
static const float ZOOM_CANDIDATES[] = { 0.25f, 0.5f, 1, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8 };
static float ZOOM_LEVELS[16];
static int ZOOM_COUNT;

static void ensure_levels(void)
{
    ZOOM_COUNT = zoom_levels(ZOOM_CANDIDATES, (int)(sizeof ZOOM_CANDIDATES / sizeof ZOOM_CANDIDATES[0]), ZOOM_LEVELS);
}

/* Keeps the map's top-left corner on a whole screen pixel so tiles don't shimmer or seam. */
static void snap_camera(Camera2D *cam)
{
    float ox = cam->offset.x - cam->target.x * cam->zoom;
    float oy = cam->offset.y - cam->target.y * cam->zoom;
    cam->target.x += (ox - roundf(ox)) / cam->zoom;
    cam->target.y += (oy - roundf(oy)) / cam->zoom;
}

/* Changes zoom keeping the world point under `anchor` (screen) fixed. */
static void zoom_at(Camera2D *cam, float zoom, Vector2 anchor)
{
    Vector2 world = GetScreenToWorld2D(anchor, *cam);
    cam->zoom = zoom;
    cam->offset = anchor;
    cam->target = world;
    snap_camera(cam);
}

static void fit_camera(Editor *ed, EdMap *m, Rectangle canvas)
{
    ensure_levels();
    float zx = (canvas.width - 40) / (m->w * (float)TILE_SIZE), zy = (canvas.height - 40) / (m->h * (float)TILE_SIZE);
    ed->cam.zoom = zoom_fit(zx < zy ? zx : zy, ZOOM_LEVELS, ZOOM_COUNT);
    ed->cam.rotation = 0;
    ed->cam.offset = (Vector2){ roundf(canvas.x + canvas.width / 2), roundf(canvas.y + canvas.height / 2) };
    ed->cam.target = (Vector2){ m->w * TILE_SIZE / 2.0f, m->h * TILE_SIZE / 2.0f };
    snap_camera(&ed->cam);
}

static Rectangle zoom_toolbar_rect(Rectangle canvas)
{
    return (Rectangle){ canvas.x + canvas.width - 166, canvas.y + 6, 160, 22 };
}

/* Applies a zoom command (+1 in, -1 out, 2 fit) anchored at `anchor`. */
static void apply_zoom(Editor *ed, EdMap *m, Rectangle canvas, int cmd, Vector2 anchor)
{
    if (cmd == 2) { fit_camera(ed, m, canvas); return; }
    if (cmd == 0) return;
    ensure_levels();
    float z = zoom_next(ed->cam.zoom, cmd, ZOOM_LEVELS, ZOOM_COUNT);
    if (z != ed->cam.zoom) zoom_at(&ed->cam, z, anchor);
}

static void paint_line(EdMap *m, int layer, int x0, int y0, int x1, int y1, char c)
{
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        edmap_set(m, layer, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void flood_fill(EdMap *m, int layer, int x, int y, char c)
{
    char target = edmap_get(m, layer, x, y);
    if (target == c) return;
    int cap = m->w * m->h, n = 0;
    int *stack = malloc(sizeof(int) * (size_t)cap * 4);
    stack[n++] = y * m->w + x;
    while (n > 0) {
        int i = stack[--n], px = i % m->w, py = i / m->w;
        if (m->layers[layer][i] != target) continue;
        m->layers[layer][i] = c;
        if (px > 0) stack[n++] = i - 1;
        if (px < m->w - 1) stack[n++] = i + 1;
        if (py > 0) stack[n++] = i - m->w;
        if (py < m->h - 1) stack[n++] = i + m->w;
    }
    free(stack);
    m->dirty = true;
}

/* Topmost visible tile at (x, y), preferring the current layer. */
static char pick_tile(Editor *ed, EdMap *m, int x, int y, int *layerOut)
{
    char c = edmap_get(m, ed->layer, x, y);
    if (c) { *layerOut = ed->layer; return c; }
    for (int l = LAYER_COUNT - 1; l >= 0; l--) {
        if (!ed->layerVisible[l]) continue;
        c = edmap_get(m, l, x, y);
        if (c) { *layerOut = l; return c; }
    }
    return '\0';
}

static void unique_event_name_base(EdMap *m, const char *base, char *out, int size)
{
    for (int n = 1; n < 1000; n++) {
        snprintf(out, (size_t)size, "%s_%d", base, n);
        bool used = false;
        for (int i = 0; i < m->eventCount; i++) if (!strcmp(m->events[i].name, out)) used = true;
        if (!used) return;
    }
}

static void unique_event_name(EdMap *m, char *out, int size)
{
    for (int n = 1; n < 1000; n++) {
        snprintf(out, (size_t)size, "Event_%d", n);
        bool used = false;
        for (int i = 0; i < m->eventCount; i++) if (!strcmp(m->events[i].name, out)) used = true;
        if (!used) return;
    }
}

/* ------------------------------------------------------------------ */
/* Event templates                                                    */
/* ------------------------------------------------------------------ */

typedef enum { TPL_BLANK, TPL_AUTO } EventTemplate;

static void after_create(Editor *ed, int idx, int x, int y)
{
    ed->tool = TOOL_EVENTS;
    ed->eventSel = idx;
    ed->cursorX = x;
    ed->cursorY = y;
    open_event_dialog(ed, idx, true);
}

/* Built-in starting points that need no art: a blank event and an auto-run event. */
static void create_event(Editor *ed, EdMap *m, EventTemplate tpl, int x, int y)
{
    char name[MAX_IDENT];
    unique_event_name_base(m, tpl == TPL_AUTO ? "Auto" : "Event", name, sizeof name);
    edmap_checkpoint(m);
    int idx = edmap_add_event(m, name, x, y);
    if (idx < 0) { ui_status("This map already has the maximum of %d events.", MAX_EVENTS); return; }
    if (tpl == TPL_AUTO) {
        EdEvent *e = &m->events[idx];
        char script[MAX_TEXT];
        e->trigger = TRIGGER_AUTO;
        e->passable = true;
        snprintf(script, sizeof script, "# Runs each time the player enters this map.\nifnot seen_%s\n  say Something happens...\n  set seen_%s\nendif", name, name);
        edevent_set_script(e, script);
    }
    after_create(ed, idx, x, y);
}

/* From one of the project's templates (data/templates.txt). */
void create_from_template(Editor *ed, EdMap *m, int tpl, int x, int y)
{
    EdProject *p = &ed->project;
    if (tpl < 0 || tpl >= p->templateCount) return;
    if (edmap_event_at(m, x, y) >= 0) { ui_status("There's already an event on %d, %d.", x, y); return; }
    edmap_checkpoint(m);
    int idx = edmap_add_from_template(m, &p->templates[tpl], x, y);
    if (idx < 0) { ui_status("This map already has the maximum of %d events.", MAX_EVENTS); return; }
    after_create(ed, idx, x, y);
}

/* ------------------------------------------------------------------ */
/* Event clipboard                                                    */
/* ------------------------------------------------------------------ */

static bool has_selected_event(Editor *ed, EdMap *m)
{
    return ed->eventSel >= 0 && ed->eventSel < m->eventCount;
}

/* Copies the selected event to the system clipboard as map-file text, so it can be
 * pasted into another map, another project, or a text editor. */
static void copy_event(Editor *ed, EdMap *m, bool cut)
{
    if (!has_selected_event(ed, m)) { ui_status("Select an event first (Events tool)."); return; }
    char *text = edevent_to_text(&m->events[ed->eventSel]);
    SetClipboardText(text);
    free(text);
    if (cut) {
        edmap_checkpoint(m);
        ui_status("Cut event '%s'.", m->events[ed->eventSel].name);
        edmap_remove_event(m, ed->eventSel);
        ed->eventSel = -1;
    } else {
        ui_status("Copied event '%s'.", m->events[ed->eventSel].name);
    }
}

static void paste_at(Editor *ed, EdMap *m, const char *text, int x, int y, const char *verb)
{
    if (edmap_count_events_in_text(text) == 0) { ui_status("The clipboard doesn't contain an event."); return; }
    if (m->eventCount >= MAX_EVENTS) { ui_status("This map already has the maximum of %d events.", MAX_EVENTS); return; }
    edmap_checkpoint(m);
    int pasted = 0;
    int first = edmap_paste_text(m, text, x, y, &pasted);
    if (first < 0) { ui_status("Nothing could be pasted."); return; }
    ed->tool = TOOL_EVENTS;
    ed->eventSel = first;
    const EdEvent *e = &m->events[first];
    if (pasted == 1) ui_status("%s '%s' at %d, %d.", verb, e->name, e->x, e->y);
    else ui_status("%s %d events.", verb, pasted);
}

static void paste_events(Editor *ed, EdMap *m)
{
    const char *clip = GetClipboardText();
    int x = m->w / 2, y = m->h / 2;
    if (ed->hoverX >= 0) { x = ed->hoverX; y = ed->hoverY; }                 /* under the mouse */
    else if (has_selected_event(ed, m)) { x = m->events[ed->eventSel].x; y = m->events[ed->eventSel].y; }
    paste_at(ed, m, clip, x, y, "Pasted");
}

static void duplicate_event(Editor *ed, EdMap *m)
{
    if (!has_selected_event(ed, m)) { ui_status("Select an event first (Events tool)."); return; }
    const EdEvent *e = &m->events[ed->eventSel];
    char *text = edevent_to_text(e);
    paste_at(ed, m, text, e->x, e->y, "Duplicated as"); /* lands on the nearest free tile */
    free(text);
}

/* ------------------------------------------------------------------ */
/* Right-click menu                                                   */
/* ------------------------------------------------------------------ */

#define MAP_MENU 1

typedef enum {
    ACT_NEW_EVENT, ACT_NEW_WARP, ACT_NEW_AUTO, ACT_MANAGE_TEMPLATES,
    ACT_PASTE, ACT_SET_START, ACT_TEST_HERE,
    ACT_EDIT, ACT_COPY, ACT_CUT, ACT_DUPLICATE, ACT_DELETE, ACT_SAVE_TEMPLATE, ACT_SEP,
    ACT_TEMPLATE = 100,   /* + template index */
} MapAction;

#define MENU_TEMPLATES 7  /* the rest are reachable from "Manage templates..." */

static void open_map_menu(Editor *ed, EdMap *m, int tx, int ty, Vector2 at)
{
    const char *items[16];
    bool enabled[16];
    int n = 0;
    ed->ctxX = tx;
    ed->ctxY = ty;
    ed->ctxEvent = edmap_event_at(m, tx, ty);
#define ADD(label, act, en) do { items[n] = (label); enabled[n] = (en); ed->ctxActions[n] = (act); n++; } while (0)
    static char editLabel[MAX_IDENT + 16];
    if (ed->ctxEvent >= 0) {
        snprintf(editLabel, sizeof editLabel, "Edit '%s'...", m->events[ed->ctxEvent].name);
        ADD(editLabel, ACT_EDIT, true);
        ADD("-", ACT_SEP, false);
        ADD("Copy", ACT_COPY, true);
        ADD("Cut", ACT_CUT, true);
        ADD("Duplicate", ACT_DUPLICATE, true);
        ADD("Delete", ACT_DELETE, true);
        ADD("Save as template...", ACT_SAVE_TEMPLATE, true);
    } else {
        EdProject *p = &ed->project;
        ADD("New event...", ACT_NEW_EVENT, true);
        ADD("New door / warp...", ACT_NEW_WARP, p->mapCount > 0);
        ADD("New auto-run event...", ACT_NEW_AUTO, true);
        /* this project's own templates */
        static char tplLabels[MENU_TEMPLATES][MAX_IDENT + 48];
        int shown = p->templateCount < MENU_TEMPLATES ? p->templateCount : MENU_TEMPLATES;
        if (shown) ADD("-", ACT_SEP, false);
        for (int t = 0; t < shown; t++) {
            const char *missing = project_template_missing(p, t);
            char nice[MAX_IDENT];
            str_copy(nice, p->templates[t].name, sizeof nice);
            for (char *q = nice; *q; q++) if (*q == '_') *q = ' ';
            if (missing[0]) snprintf(tplLabels[t], sizeof tplLabels[t], "New %s...  (%s)", nice, missing);
            else snprintf(tplLabels[t], sizeof tplLabels[t], "New %s...", nice);
            ADD(tplLabels[t], ACT_TEMPLATE + t, !missing[0]);
        }
        ADD(p->templateCount > shown ? "More templates..." : "Manage templates...", ACT_MANAGE_TEMPLATES, true);
        ADD("-", ACT_SEP, false);
        ADD("Paste event here", ACT_PASTE, edmap_count_events_in_text(GetClipboardText()) > 0);
    }
    ADD("-", ACT_SEP, false);
    ADD("Set player start here", ACT_SET_START, ed->ctxEvent < 0 || m->events[ed->ctxEvent].passable);
    ADD("Test play from here", ACT_TEST_HERE, true);
#undef ADD
    ui_menu_open(MAP_MENU, at, items, enabled, n);
}

static void handle_map_menu(Editor *ed, EdMap *m)
{
    int choice = ui_menu_take(MAP_MENU);
    if (choice < 0) return;
    int x = ed->ctxX, y = ed->ctxY, ev = ed->ctxEvent;
    int action = ed->ctxActions[choice];
    if (action >= ACT_TEMPLATE) { create_from_template(ed, m, action - ACT_TEMPLATE, x, y); return; }
    switch ((MapAction)action) {
    case ACT_NEW_EVENT: create_event(ed, m, TPL_BLANK, x, y); break;
    case ACT_NEW_AUTO:  create_event(ed, m, TPL_AUTO, x, y); break;
    case ACT_MANAGE_TEMPLATES: open_templates_dialog(ed, x, y); break;
    case ACT_SAVE_TEMPLATE: open_save_template_dialog(ed, ev); break;
    case ACT_NEW_WARP:  open_warp_dialog(ed, x, y, false); break;
    case ACT_PASTE:     paste_at(ed, m, GetClipboardText(), x, y, "Pasted"); break;
    case ACT_SET_START:
        edmap_checkpoint(m);
        m->hasStart = true;
        m->startX = x;
        m->startY = y;
        m->dirty = true;
        ui_status("Player start set to %d, %d", x, y);
        break;
    case ACT_TEST_HERE: editor_playtest(ed, m->id, x, y); break;
    case ACT_EDIT:      ed->eventSel = ev; open_event_dialog(ed, ev, false); break;
    case ACT_COPY:      ed->eventSel = ev; copy_event(ed, m, false); break;
    case ACT_CUT:       ed->eventSel = ev; copy_event(ed, m, true); break;
    case ACT_DUPLICATE: ed->eventSel = ev; duplicate_event(ed, m); break;
    case ACT_DELETE:
        edmap_checkpoint(m);
        ui_status("Deleted event '%s'.", m->events[ev].name);
        edmap_remove_event(m, ev);
        ed->eventSel = -1;
        break;
    case ACT_SEP:
    case ACT_TEMPLATE: break;
    }
}

/* ------------------------------------------------------------------ */
/* Shortcuts                                                          */
/* ------------------------------------------------------------------ */

/* For screenshots/tests: open the right-click menu on a tile. */
void map_debug_open_menu(Editor *ed, int tx, int ty)
{
    EdMap *m = editor_current_map(ed);
    if (!m) return;
    Vector2 at = GetWorldToScreen2D((Vector2){ tx * TILE_SIZE + TILE_SIZE / 2.0f, ty * TILE_SIZE + TILE_SIZE / 2.0f }, ed->cam);
    open_map_menu(ed, m, tx, ty, at);
}

void map_shortcuts(Editor *ed)
{
    EdMap *m = editor_current_map(ed);
    if (!m) return;
    bool cmd = ui_cmd_down(), shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (cmd && IsKeyPressed(KEY_Z)) {
        if (shift ? edmap_redo(m) : edmap_undo(m)) { ed->eventSel = -1; ui_status(shift ? "Redo" : "Undo"); }
        return;
    }
    if (cmd && IsKeyPressed(KEY_Y)) { if (edmap_redo(m)) { ed->eventSel = -1; ui_status("Redo"); } return; }
    if (cmd && IsKeyPressed(KEY_V)) { paste_events(ed, m); return; }
    if (cmd && ed->tool == TOOL_EVENTS) {
        if (IsKeyPressed(KEY_C)) copy_event(ed, m, false);
        if (IsKeyPressed(KEY_X)) copy_event(ed, m, true);
        if (IsKeyPressed(KEY_D)) duplicate_event(ed, m);
    }
    if (cmd) return;

    static const int keys[TOOL_COUNT] = { KEY_P, KEY_R, KEY_F, KEY_E, KEY_I, KEY_V, KEY_T };
    for (int i = 0; i < TOOL_COUNT; i++) if (IsKeyPressed(keys[i])) ed->tool = (MapTool)i;
    if (IsKeyPressed(KEY_ONE)) ed->layer = LAYER_GROUND;
    if (IsKeyPressed(KEY_TWO)) ed->layer = LAYER_DECOR;
    if (IsKeyPressed(KEY_THREE)) ed->layer = LAYER_OVERHEAD;
    if (IsKeyPressed(KEY_G)) ed->showGrid = !ed->showGrid;
    if (IsKeyPressed(KEY_F6)) editor_playtest(ed, m->id, -1, -1);
    if (ed->tool == TOOL_EVENTS && ed->eventSel >= 0 && ed->eventSel < m->eventCount) {
        if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) {
            edmap_checkpoint(m);
            edmap_remove_event(m, ed->eventSel);
            ed->eventSel = -1;
        } else if (IsKeyPressed(KEY_ENTER)) {
            open_event_dialog(ed, ed->eventSel, false);
        }
    }
    if (IsKeyPressed(KEY_ESCAPE)) ed->eventSel = -1;
}

/* ------------------------------------------------------------------ */
/* Map tree                                                           */
/* ------------------------------------------------------------------ */

#define TREE_INDENT 16

static void select_map(Editor *ed, int i)
{
    if (ed->mapSel == i) return;
    ed->mapSel = i;
    ed->eventSel = -1;
    ed->camForMap = -1;
}

/* Tree of maps: click to select, arrow to expand/collapse, drag onto another map to nest it,
 * or onto the empty space below to make it top level. */
static void map_tree(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    static int order[MAX_PROJECT_MAPS], depth[MAX_PROJECT_MAPS];
    static bool kids[MAX_PROJECT_MAPS];
    int n = project_map_tree(p, false, order, depth, kids);

    DrawRectangleRec(r, theme.field);
    DrawRectangleLinesEx(r, 1, theme.border);
    Rectangle in = { r.x + 1, r.y + 1, r.width - 2, r.height - 2 };
    ui_scroll(in, &ed->mapListScroll, (n + 1) * (float)UI_ROW);
    Vector2 mouse = GetMousePosition();
    bool overList = CheckCollisionPointRec(mouse, in) && ui_hover(in);
    int hoverMap = -1;
    int from = ed->treeDragFrom;

    BeginScissorMode((int)in.x, (int)in.y, (int)in.width, (int)in.height);
    for (int k = 0; k < n; k++) {
        int i = order[k];
        EdMap *m = p->maps[i];
        Rectangle row = { in.x, in.y + k * UI_ROW - ed->mapListScroll, in.width, UI_ROW };
        if (row.y + row.height < in.y || row.y > in.y + in.height) continue;
        bool hot = overList && CheckCollisionPointRec(mouse, row);
        if (hot) hoverMap = i;
        bool dropOk = ed->treeDragging && hot && i != from && !project_is_ancestor(p, from, i);

        if (dropOk) {
            DrawRectangleRec(row, Fade(theme.accent, 0.25f));
            DrawRectangleLinesEx(row, 1, theme.accent);
        } else if (i == ed->mapSel) DrawRectangleRec(row, theme.sel);
        else if (hot && !ed->treeDragging) DrawRectangleRec(row, theme.hover);

        float ix = row.x + 6 + depth[k] * TREE_INDENT;
        for (int d = 1; d <= depth[k]; d++)  /* guide lines */
            DrawRectangleRec((Rectangle){ row.x + 6 + d * TREE_INDENT - 10, row.y, 1, UI_ROW }, theme.border);
        Rectangle toggle = { ix - 2, row.y, 16, UI_ROW };
        if (kids[i]) {
            float cx = ix + 5, cy = row.y + UI_ROW / 2.0f;
            if (m->collapsed) DrawTriangle((Vector2){ cx - 2, cy - 5 }, (Vector2){ cx - 2, cy + 5 }, (Vector2){ cx + 4, cy }, theme.dim);
            else DrawTriangle((Vector2){ cx - 5, cy - 2 }, (Vector2){ cx, cy + 4 }, (Vector2){ cx + 5, cy - 2 }, theme.dim);
        }
        char label[MAX_IDENT + 24];
        bool start = !strcmp(m->id, p->config.startMap);
        bool hiddenKids = kids[i] && m->collapsed;
        snprintf(label, sizeof label, "%s%s%s%s", m->id, start ? "  (start)" : "", hiddenKids ? "  ..." : "", (m->dirty || strcmp(m->savedId, m->id)) ? " *" : "");
        ui_label((Rectangle){ ix + 14, row.y, row.x + row.width - ix - 18, UI_ROW }, label, theme.text, 0);

        if (hot && ui_pressed(row) && !ed->treeDragging) {
            if (kids[i] && CheckCollisionPointRec(mouse, toggle)) m->collapsed = !m->collapsed;
            else {
                select_map(ed, i);
                ed->treeDragFrom = i;
                ed->treePressPos = mouse;
            }
            if (ui_double_clicked(row) && kids[i] && !CheckCollisionPointRec(mouse, toggle)) m->collapsed = !m->collapsed;
        }
    }

    /* empty space below the rows = "top level" drop zone */
    float rowsEnd = in.y + n * UI_ROW - ed->mapListScroll;
    bool overEmpty = overList && hoverMap < 0 && mouse.y >= rowsEnd;
    if (ed->treeDragging && overEmpty && project_map_parent(p, from) >= 0) {
        Rectangle zone = { in.x + 2, rowsEnd + 2, in.width - 4, fmaxf(UI_ROW, in.y + in.height - rowsEnd - 4) };
        DrawRectangleRec(zone, Fade(theme.accent, 0.15f));
        DrawRectangleLinesEx(zone, 1, theme.accent);
        ui_label((Rectangle){ zone.x, zone.y, zone.width, UI_ROW }, "Move to top level", theme.text, 1);
    }
    EndScissorMode();

    /* drag & drop */
    if (ed->treeDragFrom >= 0) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            if (!ed->treeDragging && Vector2Distance(mouse, ed->treePressPos) > 6) ed->treeDragging = true;
        } else {
            if (ed->treeDragging && ed->treeDragFrom < p->mapCount) {
                char err[160];
                int target = hoverMap >= 0 ? hoverMap : overEmpty ? -1 : -2;
                if (target != -2 && target != ed->treeDragFrom) {
                    int oldParent = project_map_parent(p, ed->treeDragFrom);
                    if (target != oldParent) {
                        if (project_set_parent(p, ed->treeDragFrom, target, err, sizeof err))
                            ui_status(target >= 0 ? "Moved '%s' under '%s'." : "Moved '%s' to the top level.",
                                      p->maps[ed->treeDragFrom]->id, target >= 0 ? p->maps[target]->id : "");
                        else ui_status("%s", err);
                    }
                }
            }
            ed->treeDragFrom = -1;
            ed->treeDragging = false;
        }
    }
    if (ed->treeDragging && ed->treeDragFrom >= 0 && ed->treeDragFrom < p->mapCount) {
        const char *name = p->maps[ed->treeDragFrom]->id;
        float w = ui_text_width(name) + 16;
        Rectangle ghost = { mouse.x + 12, mouse.y + 4, w, UI_ROW };
        DrawRectangleRec(ghost, Fade(theme.panel2, 0.9f));
        DrawRectangleLinesEx(ghost, 1, theme.accent);
        ui_label(ghost, name, theme.text, 1);
    }
}

/* ------------------------------------------------------------------ */
/* Left column                                                        */
/* ------------------------------------------------------------------ */

static void left_column(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    ui_panel(r);
    float x = r.x + UI_PAD, w = r.width - UI_PAD * 2, y = r.y + UI_PAD;

    ui_heading((Rectangle){ x, y, w, 20 }, "Maps");
    y += 22;
    map_tree(ed, (Rectangle){ x, y, w, 200 });
    y += 206;
    float bw = (w - 8) / 3;
    if (ui_button((Rectangle){ x, y, bw, UI_ROW }, "New...")) {
        ed->dialog = DLG_NEW_MAP;
        ed->dlgName[0] = '\0';
        ed->dlgW = 20;
        ed->dlgH = 15;
        ed->dlgSel = 0;
        ed->dlgSel2 = ed->mapSel + 1;   /* new maps go under the selected one */
        ed->dlgError[0] = '\0';
    }
    ui_tooltip((Rectangle){ x, y, bw, UI_ROW }, "New map (placed under the selected map; change it in the dialog)");
    EdMap *m = editor_current_map(ed);
    if (ui_button_ex((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Delete", false, m != NULL))
        editor_confirm(ed, CONFIRM_DELETE_MAP, ed->mapSel,
                       project_map_has_children(p, ed->mapSel) ? "Delete map '%s'? Its file is removed; its sub-maps move up a level."
                                                               : "Delete map '%s'? Its file is removed from disk.", m->id);
    if (ui_button_ex((Rectangle){ x + 2 * (bw + 4), y, bw, UI_ROW }, "Test (F6)", false, m != NULL))
        editor_playtest(ed, m->id, -1, -1);
    ui_tooltip((Rectangle){ x + 2 * (bw + 4), y, bw, UI_ROW }, "Save and play this map from its start position");
    y += UI_ROW + 16;

    if (!m) return;
    ui_heading((Rectangle){ x, y, w, 20 }, "Map properties");
    y += 24;
    float lw = 70;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "ID", theme.text, 0);
    ui_label((Rectangle){ x + lw, y, w - lw - 84, UI_ROW }, m->id, theme.text, 0);
    Rectangle rb = { x + w - 80, y, 80, UI_ROW };
    if (ui_button(rb, "Rename...")) {
        ed->dialog = DLG_RENAME_MAP;
        str_copy(ed->dlgName, m->id, sizeof ed->dlgName);
        ed->dlgError[0] = '\0';
    }
    ui_tooltip(rb, "Rename the map file; warps and settings that point at it are updated");
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Title", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, w - lw, UI_ROW }, m->title, sizeof m->title)) m->dirty = true;
    y += UI_ROW + 6;

    /* parent: any map except this one and its own sub-maps */
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Inside", theme.text, 0);
    static int parentIdx[MAX_PROJECT_MAPS + 1];
    const char *parentNames[MAX_PROJECT_MAPS + 1];
    int pn = 0, psel = 0, cur = project_map_parent(p, ed->mapSel);
    parentNames[pn] = "(top level)";
    parentIdx[pn++] = -1;
    for (int i = 0; i < p->mapCount; i++) {
        if (project_is_ancestor(p, ed->mapSel, i)) continue;
        if (i == cur) psel = pn;
        parentNames[pn] = p->maps[i]->id;
        parentIdx[pn++] = i;
    }
    Rectangle parentR = { x + lw, y, w - lw, UI_ROW };
    ui_tooltip(parentR, "Organise maps in a tree, e.g. rooms inside a house inside a village. Or drag maps in the list.");
    y += UI_ROW + 6;

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Music", theme.text, 0);
    const char *tracks[MAX_PROJECT_SPRITES + 2];
    int tn = 0, tsel = 0;
    tracks[tn++] = "(keep playing)";
    tracks[tn++] = "(silence)";
    if (!strcmp(m->music, "-")) tsel = 1;
    for (int i = 0; i < p->musicCount; i++) { if (!strcmp(m->music, p->music[i])) tsel = tn; tracks[tn++] = p->music[i]; }
    Rectangle musicR = { x + lw, y, w - lw, UI_ROW };
    ui_tooltip(musicR, "Plays when the player arrives (crossfades). 'keep playing' leaves the current track on.");
    y += UI_ROW + 6;

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Tileset", theme.text, 0);
    const char *tsNames[MAX_PROJECT_TILESETS];
    int tsSel = -1;
    for (int i = 0; i < p->tilesetCount; i++) {
        tsNames[i] = p->tilesets[i].name;
        if (!strcmp(p->tilesets[i].name, m->tileset)) tsSel = i;
    }
    if (ui_dropdown((Rectangle){ x + lw, y, w - lw, UI_ROW }, tsNames, p->tilesetCount, &tsSel) && tsSel >= 0) {
        edmap_checkpoint(m);
        str_copy(m->tileset, p->tilesets[tsSel].name, sizeof m->tileset);
        m->dirty = true;
        ed->brush = 0;
    }
    y += UI_ROW + 6;

    if (ed->lastSizeMap != ed->mapSel) { ed->resizeW = m->w; ed->resizeH = m->h; ed->lastSizeMap = ed->mapSel; }
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Size", theme.text, 0);
    float fw = (w - lw - 16) / 2;
    ui_intfield((Rectangle){ x + lw, y, fw, UI_ROW }, &ed->resizeW, 1, MAX_MAP_W);
    ui_label((Rectangle){ x + lw + fw, y, 16, UI_ROW }, "x", theme.dim, 1);
    ui_intfield((Rectangle){ x + lw + fw + 16, y, fw, UI_ROW }, &ed->resizeH, 1, MAX_MAP_H);
    y += UI_ROW + 4;
    bool sizeChanged = ed->resizeW != m->w || ed->resizeH != m->h;
    if (ui_button_ex((Rectangle){ x + lw, y, w - lw, UI_ROW }, "Apply size", false, sizeChanged)) {
        edmap_checkpoint(m);
        Tileset *ts = editor_tileset_for(ed, m->tileset);
        char fill = ts && ts->defs['.'].defined ? '.' : '\0';
        edmap_resize(m, ed->resizeW, ed->resizeH, fill);
        ed->camForMap = -1;
        ui_status("Resized %s to %dx%d (grows/shrinks from the bottom-right).", m->id, m->w, m->h);
    }
    y += UI_ROW + 10;

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Start", theme.text, 0);
    char start[48];
    if (m->hasStart) snprintf(start, sizeof start, "%d, %d", m->startX, m->startY);
    else snprintf(start, sizeof start, "(not set)");
    ui_label((Rectangle){ x + lw, y, 70, UI_ROW }, start, m->hasStart ? theme.text : theme.dim, 0);
    int dir = (int)m->startDir;
    if (ui_dropdown((Rectangle){ x + lw + 74, y, w - lw - 74, UI_ROW }, DIR_LABELS, 4, &dir)) {
        m->startDir = (Direction)dir;
        m->dirty = true;
    }
    y += UI_ROW + 2;
    ui_label((Rectangle){ x, y, w, 20 }, "Place it with the Start tool (T).", theme.dim, 0);
    y += 26;

    if (ui_dropdown(musicR, tracks, tn, &tsel)) {
        str_copy(m->music, tsel == 0 ? "" : tsel == 1 ? "-" : tracks[tsel], sizeof m->music);
        m->dirty = true;
    }
    if (ui_dropdown(parentR, parentNames, pn, &psel)) {
        char err[160];
        if (project_set_parent(p, ed->mapSel, parentIdx[psel], err, sizeof err)) ui_status("'%s' is now %s%s.", m->id, parentIdx[psel] >= 0 ? "inside " : "at the top level", parentIdx[psel] >= 0 ? p->maps[parentIdx[psel]]->id : "");
        else ui_status("%s", err);
    }

    ui_heading((Rectangle){ x, y, w, 20 }, "Map scripts");
    y += 24;
    const char *scriptNames[2] = { "On enter", "On leave" };
    const char *tips[2] = {
        "Runs every time the player arrives on this map (before auto events)",
        "Runs just before a warp takes the player off this map. Use 'if leaving <map>' and 'stay'.",
    };
    char *scripts[2] = { m->onEnter, m->onLeave };
    for (int k = 0; k < 2; k++) {
        int lines = 0;
        for (const char *q = scripts[k]; q && *q; q++) if (*q == '\n') lines++;
        if (scripts[k] && scripts[k][0]) lines++;
        char lbl[64];
        if (lines) snprintf(lbl, sizeof lbl, "%s...  (%d line%s)", scriptNames[k], lines, lines == 1 ? "" : "s");
        else snprintf(lbl, sizeof lbl, "%s...  (empty)", scriptNames[k]);
        Rectangle b = { x, y, w, UI_ROW };
        if (ui_button(b, lbl)) open_map_script_dialog(ed, k == 1);
        ui_tooltip(b, tips[k]);
        y += UI_ROW + 4;
    }
    y += 8;

    char info[96];
    snprintf(info, sizeof info, "%d event%s on this map", m->eventCount, m->eventCount == 1 ? "" : "s");
    ui_label((Rectangle){ x, y, w, 20 }, info, theme.dim, 0);
}

/* ------------------------------------------------------------------ */
/* Right column                                                       */
/* ------------------------------------------------------------------ */

static void right_column(Editor *ed, Rectangle r, EdMap *m, Tileset *ts)
{
    ui_panel(r);
    float x = r.x + UI_PAD, w = r.width - UI_PAD * 2, y = r.y + UI_PAD;

    ui_heading((Rectangle){ x, y, w, 20 }, "Tools");
    y += 22;
    float bw = (w - 12) / 4;
    for (int i = 0; i < TOOL_COUNT; i++) {
        Rectangle b = { x + (i % 4) * (bw + 4), y + (i / 4) * (UI_ROW + 4), bw, UI_ROW };
        char label[32];
        snprintf(label, sizeof label, "%s", TOOL_NAMES[i]);
        if (ui_button_ex(b, label, ed->tool == (MapTool)i, true)) ed->tool = (MapTool)i;
        char tip[128];
        snprintf(tip, sizeof tip, "%s", TOOL_TIPS[i]);
        ui_tooltip(b, tip);
        (void)TOOL_KEYS;
    }
    y += 2 * (UI_ROW + 4) + 10;

    ui_heading((Rectangle){ x, y, w, 20 }, "Layers  (1 / 2 / 3)");
    y += 22;
    for (int l = 0; l < LAYER_COUNT; l++) {
        ui_checkbox((Rectangle){ x, y, 22, UI_ROW }, "", &ed->layerVisible[l]);
        ui_tooltip((Rectangle){ x, y, 22, UI_ROW }, "Show / hide this layer");
        if (ui_button_ex((Rectangle){ x + 26, y, w - 26, UI_ROW }, LAYER_LABELS[l], ed->layer == l && ed->tool != TOOL_EVENTS && ed->tool != TOOL_START, true)) {
            ed->layer = l;
            if (ed->tool == TOOL_EVENTS || ed->tool == TOOL_START) ed->tool = TOOL_PENCIL;
        }
        y += UI_ROW + 4;
    }
    ui_checkbox((Rectangle){ x, y, w / 2, UI_ROW }, "Dim other layers", &ed->dimOtherLayers);
    ui_checkbox((Rectangle){ x + w / 2, y, w / 2, UI_ROW }, "Grid (G)", &ed->showGrid);
    y += UI_ROW + 12;

    if (ed->tool == TOOL_EVENTS) {
        ui_heading((Rectangle){ x, y, w, 20 }, "Events");
        y += 22;
        static char labels[MAX_EVENTS][64];
        const char *items[MAX_EVENTS];
        for (int i = 0; i < m->eventCount; i++) {
            snprintf(labels[i], sizeof labels[i], "%s  (%d, %d)", m->events[i].name, m->events[i].x, m->events[i].y);
            items[i] = labels[i];
        }
        bool activated = false;
        float listH = r.y + r.height - y - 2 * UI_ROW - 66;
        ui_list((Rectangle){ x, y, w, listH }, items, m->eventCount, &ed->eventSel, &ed->eventListScroll, &activated);
        if (activated && ed->eventSel >= 0) open_event_dialog(ed, ed->eventSel, false);
        y += listH + 6;
        float b3 = (w - 8) / 3;
        bool has = ed->eventSel >= 0 && ed->eventSel < m->eventCount;
        bool haveCursor = ed->cursorX >= 0 && ed->cursorX < m->w && ed->cursorY >= 0 && ed->cursorY < m->h;
        char newLabel[32];
        if (haveCursor) snprintf(newLabel, sizeof newLabel, "New @%d,%d", ed->cursorX, ed->cursorY);
        else snprintf(newLabel, sizeof newLabel, "New");
        Rectangle newR = { x, y, b3, UI_ROW };
        if (ui_button(newR, newLabel)) {
            int cx = haveCursor ? ed->cursorX : m->w / 2, cy = haveCursor ? ed->cursorY : m->h / 2;
            if (edmap_event_at(m, cx, cy) >= 0) ui_status("There's already an event on %d, %d. Click an empty tile first.", cx, cy);
            else create_event(ed, m, TPL_BLANK, cx, cy);
        }
        ui_tooltip(newR, "New event on the tile you last clicked (or right-click any tile for more options)");
        if (ui_button_ex((Rectangle){ x + b3 + 4, y, b3, UI_ROW }, "Edit...", false, has)) open_event_dialog(ed, ed->eventSel, false);
        if (ui_button_ex((Rectangle){ x + 2 * (b3 + 4), y, b3, UI_ROW }, "Delete", false, has)) {
            edmap_checkpoint(m);
            edmap_remove_event(m, ed->eventSel);
            ed->eventSel = -1;
        }
        y += UI_ROW + 4;
        float b4 = (w - 12) / 4;
        Rectangle bc = { x, y, b4, UI_ROW }, bx = { x + b4 + 4, y, b4, UI_ROW };
        Rectangle bv = { x + 2 * (b4 + 4), y, b4, UI_ROW }, bd = { x + 3 * (b4 + 4), y, b4, UI_ROW };
        if (ui_button_ex(bc, "Copy", false, has)) copy_event(ed, m, false);
        if (ui_button_ex(bx, "Cut", false, has)) copy_event(ed, m, true);
        if (ui_button(bv, "Paste")) paste_events(ed, m);
        if (ui_button_ex(bd, "Dupl.", false, has)) duplicate_event(ed, m);
        ui_tooltip(bc, "Copy event (Cmd/Ctrl+C). Works across maps and projects.");
        ui_tooltip(bx, "Cut event (Cmd/Ctrl+X)");
        ui_tooltip(bv, "Paste under the mouse, or next to the selected event (Cmd/Ctrl+V)");
        ui_tooltip(bd, "Duplicate onto the nearest free tile (Cmd/Ctrl+D)");
        y += UI_ROW + 8;
        ui_label((Rectangle){ x, y, w, 20 }, "Right-click a tile: new NPC, sign, chest, warp...", theme.dim, 0);
        y += 18;
        ui_label((Rectangle){ x, y, w, 20 }, "Double-click: add / edit.  Drag: move.", theme.dim, 0);
        return;
    }

    char head[64];
    snprintf(head, sizeof head, "Tiles  (%s)", ts ? ts->name : "no tileset");
    ui_heading((Rectangle){ x, y, w, 20 }, head);
    y += 22;
    if (!ts) {
        ui_label((Rectangle){ x, y, w, 20 }, "Pick a tileset in the map properties.", theme.dim, 0);
        return;
    }

    /* palette of defined characters, ordered by tile index */
    char chars[128];
    int n = 0;
    for (int c = 33; c < 127; c++) if (ts->defs[c].defined) chars[n++] = (char)c;
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && ts->defs[(int)chars[j - 1]].index > ts->defs[(int)chars[j]].index; j--) {
            char t = chars[j]; chars[j] = chars[j - 1]; chars[j - 1] = t;
        }
    if (!ed->brush || !ts->defs[(int)ed->brush].defined) ed->brush = n > 0 ? chars[0] : 0;

    Rectangle area = { x, y, w, r.y + r.height - y - 70 };
    int cols = (int)(w / (CELL + 4));
    float contentH = ((n + cols - 1) / cols) * (CELL + 4.0f);
    DrawRectangleRec(area, theme.field);
    ui_scroll(area, &ed->paletteScroll, contentH);
    BeginScissorMode((int)area.x, (int)area.y, (int)area.width, (int)area.height);
    for (int i = 0; i < n; i++) {
        Rectangle cell = { area.x + 2 + (i % cols) * (CELL + 4), area.y + 2 + (i / cols) * (CELL + 4) - ed->paletteScroll, CELL, CELL };
        if (cell.y + CELL < area.y || cell.y > area.y + area.height) continue;
        DrawRectangleRec(cell, (Color){ 50, 54, 64, 255 });
        ed_draw_tile(ts, chars[i], cell, (float)GetTime());
        const TileDef *d = &ts->defs[(int)chars[i]];
        if (d->solid) DrawRectangleRec((Rectangle){ cell.x + CELL - 7, cell.y + 1, 6, 6 }, theme.danger);
        bool sel = chars[i] == ed->brush;
        bool hot = ui_hover(cell) && CheckCollisionPointRec(GetMousePosition(), area);
        if (sel) DrawRectangleLinesEx((Rectangle){ cell.x - 2, cell.y - 2, CELL + 4, CELL + 4 }, 2, YELLOW);
        else if (hot) DrawRectangleLinesEx(cell, 1, theme.text);
        if (hot) {
            char tip[96];
            snprintf(tip, sizeof tip, "'%c'  tile %d%s%s", chars[i], d->index, d->solid ? "  solid" : "", d->animFrames > 1 ? "  animated" : "");
            ui_tooltip(cell, tip);
            if (ui_pressed(cell)) {
                ed->brush = chars[i];
                if (ed->tool == TOOL_ERASE || ed->tool == TOOL_PICK) ed->tool = TOOL_PENCIL;
            }
        }
    }
    EndScissorMode();
    y = area.y + area.height + 8;

    if (ed->brush) {
        const TileDef *d = &ts->defs[(int)ed->brush];
        char info[96];
        snprintf(info, sizeof info, "Brush: '%c'  (tile %d%s)", ed->brush, d->index, d->solid ? ", solid" : "");
        DrawRectangleRec((Rectangle){ x, y, 36, 36 }, (Color){ 50, 54, 64, 255 });
        ed_draw_tile(ts, ed->brush, (Rectangle){ x, y, 36, 36 }, (float)GetTime());
        ui_label((Rectangle){ x + 44, y, w - 44, 18 }, info, theme.text, 0);
        ui_label((Rectangle){ x + 44, y + 18, w - 44, 18 }, "Red corner = solid tile", theme.dim, 0);
    }
}

/* ------------------------------------------------------------------ */
/* Canvas                                                             */
/* ------------------------------------------------------------------ */

static void canvas_input(Editor *ed, Rectangle canvas, EdMap *m, Tileset *ts)
{
    Vector2 mouse = GetMousePosition();
    bool over = ui_hover(canvas) && !CheckCollisionPointRec(mouse, zoom_toolbar_rect(canvas));

    /* Cmd/Ctrl+scroll zooms around the mouse; plain scroll (or a trackpad swipe) pans. */
    if (over) {
        Vector2 pan;
        int step = zoom_wheel_input(&ed->zoomAccum, &pan);
        apply_zoom(ed, m, canvas, step, mouse);
        if (pan.x != 0 || pan.y != 0) {
            ed->cam.target.x -= pan.x / ed->cam.zoom;
            ed->cam.target.y -= pan.y / ed->cam.zoom;
            snap_camera(&ed->cam);
        }
    }
    /* keyboard: zoom around the canvas center */
    apply_zoom(ed, m, canvas, zoom_key_input(), (Vector2){ roundf(canvas.x + canvas.width / 2), roundf(canvas.y + canvas.height / 2) });

    /* pan: middle mouse, or space + left drag */
    bool spaceDrag = IsKeyDown(KEY_SPACE) && !ui_text_focused();
    if (over && (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) || (spaceDrag && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))) ed->panning = true;
    if (ed->panning) {
        Vector2 d = GetMouseDelta();
        ed->cam.target.x -= d.x / ed->cam.zoom;
        ed->cam.target.y -= d.y / ed->cam.zoom;
        snap_camera(&ed->cam);
        if (!IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) ed->panning = false;
        return;
    }

    Vector2 world = GetScreenToWorld2D(mouse, ed->cam);
    int tx = (int)floorf(world.x / TILE_SIZE), ty = (int)floorf(world.y / TILE_SIZE);
    bool inside = tx >= 0 && ty >= 0 && tx < m->w && ty < m->h;
    ed->hoverX = over && inside ? tx : -1;
    ed->hoverY = over && inside ? ty : -1;

    bool pressed = over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    bool down = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    bool released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);

    /* right-click: context menu for the tile (new event here, paste, start, test...) */
    if (over && inside && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        ed->painting = ed->rectActive = ed->draggingEvent = false;
        open_map_menu(ed, m, tx, ty, mouse);
        return;
    }
    /* Alt/Option+click: eyedropper in any paint tool */
    bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
    if (alt && pressed && inside && ed->tool != TOOL_EVENTS && ed->tool != TOOL_START) {
        int layer;
        char c = pick_tile(ed, m, tx, ty, &layer);
        if (c) { ed->brush = c; ed->layer = layer; ui_status("Picked '%c' from the %s layer", c, LAYER_LABELS[layer]); }
        return;
    }

    int cx = tx < 0 ? 0 : tx >= m->w ? m->w - 1 : tx;
    int cy = ty < 0 ? 0 : ty >= m->h ? m->h - 1 : ty;

    switch (ed->tool) {
    case TOOL_PENCIL:
    case TOOL_ERASE: {
        char c = ed->tool == TOOL_ERASE ? '\0' : ed->brush;
        if (ed->tool == TOOL_PENCIL && !c) break;
        if (pressed && inside) {
            edmap_checkpoint(m);
            ed->painting = true;
            edmap_set(m, ed->layer, tx, ty, c);
            ed->lastPaintX = tx;
            ed->lastPaintY = ty;
        } else if (ed->painting && down) {
            if (cx != ed->lastPaintX || cy != ed->lastPaintY) {
                paint_line(m, ed->layer, ed->lastPaintX, ed->lastPaintY, cx, cy, c);
                ed->lastPaintX = cx;
                ed->lastPaintY = cy;
            }
        }
        if (!down) ed->painting = false;
        break;
    }
    case TOOL_RECT:
        if (pressed && inside && ed->brush) { ed->rectActive = true; ed->rectX0 = tx; ed->rectY0 = ty; }
        if (ed->rectActive && released) {
            edmap_checkpoint(m);
            int x0 = ed->rectX0 < cx ? ed->rectX0 : cx, x1 = ed->rectX0 < cx ? cx : ed->rectX0;
            int y0 = ed->rectY0 < cy ? ed->rectY0 : cy, y1 = ed->rectY0 < cy ? cy : ed->rectY0;
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) edmap_set(m, ed->layer, x, y, ed->brush);
            ed->rectActive = false;
        }
        if (!down && !released) ed->rectActive = false;
        break;
    case TOOL_FILL:
        if (pressed && inside && ed->brush) {
            edmap_checkpoint(m);
            flood_fill(m, ed->layer, tx, ty, ed->brush);
        }
        break;
    case TOOL_PICK:
        if (pressed && inside) {
            int layer;
            char c = pick_tile(ed, m, tx, ty, &layer);
            if (c) { ed->brush = c; ed->layer = layer; ed->tool = TOOL_PENCIL; }
        }
        break;
    case TOOL_START:
        if (pressed && inside) {
            edmap_checkpoint(m);
            m->hasStart = true;
            m->startX = tx;
            m->startY = ty;
            m->dirty = true;
            ui_status("Start position set to %d, %d", tx, ty);
        }
        break;
    case TOOL_EVENTS: {
        int at = inside ? edmap_event_at(m, tx, ty) : -1;
        if (pressed && inside) {
            if (ui_double_clicked(canvas)) {
                if (at >= 0) open_event_dialog(ed, at, false);
                else {
                    char name[MAX_IDENT];
                    unique_event_name(m, name, sizeof name);
                    edmap_checkpoint(m);
                    int idx = edmap_add_event(m, name, tx, ty);
                    if (idx >= 0) { ed->eventSel = idx; open_event_dialog(ed, idx, true); }
                }
                ed->draggingEvent = false;
                break;
            }
            ed->eventSel = at;
            ed->draggingEvent = at >= 0;
            ed->cursorX = tx;   /* remembered for "New" */
            ed->cursorY = ty;
            ed->lastPaintX = tx;
            ed->lastPaintY = ty;
            ed->painting = false; /* becomes true once the drag actually moves */
        }
        if (ed->draggingEvent && down && ed->eventSel >= 0 && (cx != ed->lastPaintX || cy != ed->lastPaintY)) {
            int other = edmap_event_at(m, cx, cy);
            if (other < 0 || other == ed->eventSel) {
                if (!ed->painting) { edmap_checkpoint(m); ed->painting = true; }
                m->events[ed->eventSel].x = cx;
                m->events[ed->eventSel].y = cy;
                m->dirty = true;
                ed->lastPaintX = cx;
                ed->lastPaintY = cy;
            }
        }
        if (!down) { ed->draggingEvent = false; ed->painting = false; }
        break;
    }
    default:
        break;
    }
    (void)ts;
}

static void canvas_draw(Editor *ed, Rectangle canvas, EdMap *m, Tileset *ts)
{
    float time = (float)GetTime();
    DrawRectangleRec(canvas, (Color){ 20, 21, 25, 255 });
    BeginScissorMode((int)canvas.x, (int)canvas.y, (int)canvas.width, (int)canvas.height);
    ed_begin_mode2d(ed->cam);

    Vector2 tl = GetScreenToWorld2D((Vector2){ canvas.x, canvas.y }, ed->cam);
    Vector2 br = GetScreenToWorld2D((Vector2){ canvas.x + canvas.width, canvas.y + canvas.height }, ed->cam);
    int x0 = (int)floorf(tl.x / TILE_SIZE), y0 = (int)floorf(tl.y / TILE_SIZE);
    int x1 = (int)ceilf(br.x / TILE_SIZE), y1 = (int)ceilf(br.y / TILE_SIZE);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > m->w) x1 = m->w;
    if (y1 > m->h) y1 = m->h;

    /* void checkerboard */
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (!m->layers[LAYER_GROUND][y * m->w + x] || !ed->layerVisible[LAYER_GROUND])
                DrawRectangle(x * TILE_SIZE, y * TILE_SIZE, TILE_SIZE, TILE_SIZE, ((x + y) & 1) ? (Color){ 34, 36, 42, 255 } : (Color){ 42, 44, 52, 255 });

    for (int l = 0; l < LAYER_COUNT; l++) {
        if (l == LAYER_OVERHEAD) {
            for (int i = 0; i < m->eventCount; i++) {
                const EdEvent *e = &m->events[i];
                ed_draw_event(e, e->x * TILE_SIZE, e->y * TILE_SIZE, TILE_SIZE, ed->tool == TOOL_EVENTS && i == ed->eventSel);
            }
        }
        if (!ed->layerVisible[l] || !ts) continue;
        Color tint = WHITE;
        if (ed->dimOtherLayers && l != ed->layer && ed->tool != TOOL_EVENTS) tint = (Color){ 255, 255, 255, 70 };
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) {
                char c = m->layers[l][y * m->w + x];
                if (c) draw_tile_tinted(ts, c, (Rectangle){ (float)x * TILE_SIZE, (float)y * TILE_SIZE, TILE_SIZE, TILE_SIZE }, time, tint);
            }
    }

    float px = 1.0f / ed->cam.zoom;
    if (ed->showGrid && ed->cam.zoom >= 1.0f) {
        Color gc = { 255, 255, 255, 28 };
        for (int x = x0; x <= x1; x++) DrawRectangleRec((Rectangle){ (float)x * TILE_SIZE, (float)y0 * TILE_SIZE, px, (float)(y1 - y0) * TILE_SIZE }, gc);
        for (int y = y0; y <= y1; y++) DrawRectangleRec((Rectangle){ (float)x0 * TILE_SIZE, (float)y * TILE_SIZE, (float)(x1 - x0) * TILE_SIZE, px }, gc);
    }
    DrawRectangleLinesEx((Rectangle){ -px, -px, m->w * TILE_SIZE + 2 * px, m->h * TILE_SIZE + 2 * px }, px, theme.border);

    if (m->hasStart) {
        float sx = m->startX * TILE_SIZE, sy = m->startY * TILE_SIZE;
        DrawRectangleLinesEx((Rectangle){ sx + 1, sy + 1, TILE_SIZE - 2, TILE_SIZE - 2 }, px * 2, (Color){ 90, 230, 120, 255 });
        DrawTextEx(uiFont, "S", (Vector2){ sx + 4, sy + 1 }, 13, 0, (Color){ 90, 230, 120, 255 });
    }

    /* selected tile for "New" in the Events tool */
    if (ed->tool == TOOL_EVENTS && ed->cursorX >= 0 && ed->cursorX < m->w && ed->cursorY < m->h && edmap_event_at(m, ed->cursorX, ed->cursorY) < 0) {
        Rectangle c = { (float)ed->cursorX * TILE_SIZE, (float)ed->cursorY * TILE_SIZE, TILE_SIZE, TILE_SIZE };
        DrawRectangleRec(c, (Color){ 255, 220, 80, 50 });
        DrawRectangleLinesEx(c, px * 2, (Color){ 255, 220, 80, 255 });
    }

    /* hover / previews */
    if (ed->hoverX >= 0) {
        Rectangle h = { (float)ed->hoverX * TILE_SIZE, (float)ed->hoverY * TILE_SIZE, TILE_SIZE, TILE_SIZE };
        if ((ed->tool == TOOL_PENCIL || ed->tool == TOOL_FILL) && ts && ed->brush && !ed->rectActive)
            draw_tile_tinted(ts, ed->brush, h, time, (Color){ 255, 255, 255, 150 });
        DrawRectangleLinesEx(h, px * 2, ed->tool == TOOL_ERASE ? theme.danger : (Color){ 255, 255, 255, 200 });
    }
    if (ed->rectActive && ed->hoverX >= 0) {
        int ax = ed->rectX0 < ed->hoverX ? ed->rectX0 : ed->hoverX, bx = ed->rectX0 < ed->hoverX ? ed->hoverX : ed->rectX0;
        int ay = ed->rectY0 < ed->hoverY ? ed->rectY0 : ed->hoverY, by = ed->rectY0 < ed->hoverY ? ed->hoverY : ed->rectY0;
        Rectangle rr = { (float)ax * TILE_SIZE, (float)ay * TILE_SIZE, (float)(bx - ax + 1) * TILE_SIZE, (float)(by - ay + 1) * TILE_SIZE };
        DrawRectangleRec(rr, (Color){ 255, 255, 255, 40 });
        DrawRectangleLinesEx(rr, px * 2, YELLOW);
    }
    EndMode2D();
    EndScissorMode();

    char hud[96];
    if (ed->tool == TOOL_EVENTS) snprintf(hud, sizeof hud, "Events");
    else if (ed->tool == TOOL_START) snprintf(hud, sizeof hud, "Start position");
    else snprintf(hud, sizeof hud, "%s  -  %s layer", TOOL_NAMES[ed->tool], LAYER_LABELS[ed->layer]);
    ui_label((Rectangle){ canvas.x + 10, canvas.y + 6, 300, 20 }, hud, theme.dim, 0);
    ui_label((Rectangle){ canvas.x + canvas.width - 560, canvas.y + canvas.height - 24, 550, 20 },
             "Right-click: menu   Alt+click: pick tile   Scroll: pan   Cmd/Ctrl+scroll or +/-: zoom", theme.border, 2);
}

/* ------------------------------------------------------------------ */
/* Panel                                                              */
/* ------------------------------------------------------------------ */

void panel_maps(Editor *ed, Rectangle r)
{
    Rectangle left = { r.x, r.y, LEFT_W, r.height };
    Rectangle right = { r.x + r.width - RIGHT_W, r.y, RIGHT_W, r.height };
    Rectangle canvas = { r.x + LEFT_W, r.y, r.width - LEFT_W - RIGHT_W, r.height };

    EdMap *m = editor_current_map(ed);
    Tileset *ts = m ? editor_tileset_for(ed, m->tileset) : NULL;
    if (m && ed->camForMap != ed->mapSel) { fit_camera(ed, m, canvas); ed->camForMap = ed->mapSel; }

    if (m) {
        handle_map_menu(ed, m);
        canvas_input(ed, canvas, m, ts);
        canvas_draw(ed, canvas, m, ts);
        int z = zoom_toolbar(zoom_toolbar_rect(canvas), ed->cam.zoom);
        apply_zoom(ed, m, canvas, z, (Vector2){ roundf(canvas.x + canvas.width / 2), roundf(canvas.y + canvas.height / 2) });
    } else {
        DrawRectangleRec(canvas, (Color){ 20, 21, 25, 255 });
        ui_label(canvas, "No map selected. Create one with New... on the left.", theme.dim, 1);
        ed->hoverX = ed->hoverY = -1;
    }
    left_column(ed, left);
    if (m) right_column(ed, right, m, ts);
    else ui_panel(right);
}
