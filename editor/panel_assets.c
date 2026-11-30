/* Tilesets, Items, Sprites and Game tabs. */
#include "editor.h"
#include "assets.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIDE_W 260

/* ------------------------------------------------------------------ */
/* Tilesets                                                           */
/* ------------------------------------------------------------------ */

static int tile_usage(const EdProject *p, const char *tileset, char c)
{
    int n = 0;
    for (int i = 0; i < p->mapCount; i++) {
        const EdMap *m = p->maps[i];
        if (strcmp(m->tileset, tileset)) continue;
        for (int l = 0; l < LAYER_COUNT; l++)
            for (int k = 0; k < m->w * m->h; k++) if (m->layers[l][k] == c) n++;
    }
    return n;
}

static char suggest_char(const Tileset *ts)
{
    const char *pool = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,=#~^*+%&@!?$:;<>/|()[]{}_'\"`";
    for (const char *c = pool; *c; c++) if (!ts->defs[(int)*c].defined) return *c;
    return 0;
}

static void tileset_left(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    ui_panel(r);
    float x = r.x + UI_PAD, w = r.width - UI_PAD * 2, y = r.y + UI_PAD;
    ui_heading((Rectangle){ x, y, w, 20 }, "Tilesets");
    y += 22;
    static char labels[MAX_PROJECT_TILESETS][MAX_IDENT + 4];
    const char *items[MAX_PROJECT_TILESETS];
    for (int i = 0; i < p->tilesetCount; i++) {
        snprintf(labels[i], sizeof labels[i], "%s%s", p->tilesets[i].name, p->tilesetDirty[i] ? " *" : "");
        items[i] = labels[i];
    }
    if (ui_list((Rectangle){ x, y, w, 160 }, items, p->tilesetCount, &ed->tilesetSel, &ed->tsListScroll, NULL)) { ed->tileSel = 0; ed->defSel = 0; }
    y += 166;
    float bw = (w - 4) / 2;
    if (ui_button((Rectangle){ x, y, bw, UI_ROW }, "New...")) {
        ed->dialog = DLG_NEW_TILESET;
        ed->dlgName[0] = ed->dlgPath[0] = ed->dlgError[0] = '\0';
        ed->dlgW = TILE_SIZE;
    }
    bool has = ed->tilesetSel >= 0 && ed->tilesetSel < p->tilesetCount;
    if (ui_button_ex((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Delete", false, has))
        editor_confirm(ed, CONFIRM_DELETE_TILESET, ed->tilesetSel, "Delete tileset '%s'? Its .tileset file is removed (the image stays).", p->tilesets[ed->tilesetSel].name);
    y += UI_ROW + 16;
    if (!has) return;

    Tileset *ts = &p->tilesets[ed->tilesetSel];
    ui_heading((Rectangle){ x, y, w, 20 }, "Properties");
    y += 24;
    float lw = 74;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Image", theme.text, 0);
    static char images[64][MAX_IDENT * 2];
    const char *imgItems[64];
    int n = 0, sel = -1;
    char dir[512];
    project_path(dir, sizeof dir, "tilesets");
    FilePathList list = LoadDirectoryFilesEx(dir, ".png", false);
    for (unsigned i = 0; i < list.count && n < 64; i++) {
        str_copy(images[n], GetFileName(list.paths[i]), sizeof images[n]);
        imgItems[n] = images[n];
        if (!strcmp(ts->image + (strncmp(ts->image, "tilesets/", 9) ? 0 : 9), images[n])) sel = n;
        n++;
    }
    UnloadDirectoryFiles(list);
    if (ui_dropdown((Rectangle){ x + lw, y, w - lw, UI_ROW }, imgItems, n, &sel) && sel >= 0) {
        snprintf(ts->image, sizeof ts->image, "tilesets/%s", images[sel]);
        p->tilesetDirty[ed->tilesetSel] = true;
    }
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Tile size", theme.text, 0);
    if (ui_intfield((Rectangle){ x + lw, y, 110, UI_ROW }, &ts->tileSize, 4, 128)) p->tilesetDirty[ed->tilesetSel] = true;
    y += UI_ROW + 10;

    Texture2D tex = assets_texture(ts->image);
    int cols = ts->tileSize > 0 ? tex.width / ts->tileSize : 0, rows = ts->tileSize > 0 ? tex.height / ts->tileSize : 0;
    int defs = 0, maps = 0;
    for (int c = 0; c < 128; c++) if (ts->defs[c].defined) defs++;
    for (int i = 0; i < p->mapCount; i++) if (!strcmp(p->maps[i]->tileset, ts->name)) maps++;
    char info[128];
    snprintf(info, sizeof info, "%dx%d px, %d x %d tiles", tex.width, tex.height, cols, rows);
    ui_label((Rectangle){ x, y, w, 20 }, info, theme.dim, 0);
    y += 20;
    snprintf(info, sizeof info, "%d tile definition%s, used by %d map%s", defs, defs == 1 ? "" : "s", maps, maps == 1 ? "" : "s");
    ui_label((Rectangle){ x, y, w, 20 }, info, theme.dim, 0);
    y += 30;
    ui_label((Rectangle){ x, y, w, 20 }, "Maps use one character per tile.", theme.dim, 0);
    y += 18;
    ui_label((Rectangle){ x, y, w, 20 }, "Click a tile, then give it a character.", theme.dim, 0);
    y += 18;
    ui_label((Rectangle){ x, y, w, 20 }, "Drop a .png here to import a new image.", theme.dim, 0);
}

static void tileset_canvas(Editor *ed, Rectangle r, Tileset *ts)
{
    DrawRectangleRec(r, (Color){ 20, 21, 25, 255 });
    Texture2D tex = assets_texture(ts->image);
    int size = ts->tileSize > 0 ? ts->tileSize : TILE_SIZE;
    int cols = tex.width / size, rows = tex.height / size;
    if (cols < 1) cols = 1;

    static const float candidates[] = { 1, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8, 10, 12 };
    float levels[16];
    const int nLevels = zoom_levels(candidates, (int)(sizeof candidates / sizeof candidates[0]), levels);
    Rectangle bar = { r.x + r.width - 166, r.y + 6, 160, 22 };
    Vector2 mouse = GetMousePosition();
    bool over = ui_hover(r) && !CheckCollisionPointRec(mouse, bar);

    /* zoom command: +1 / -1 step, 2 = fit; anchored at the mouse (wheel) or the view center */
    Vector2 pan = { 0, 0 };
    int cmd = over ? zoom_wheel_input(&ed->tsZoomAccum, &pan) : 0;
    Vector2 anchor = mouse;
    int key = zoom_key_input();
    if (!cmd && key) { cmd = key; anchor = (Vector2){ r.x + r.width / 2, r.y + r.height / 2 }; }
    if (cmd == 2) {
        float fit = fminf((r.width - 40) / tex.width, (r.height - 60) / tex.height);
        ed->tsZoom = zoom_fit(fit, levels, nLevels);
        ed->tsScroll = (Vector2){ 0, 0 };
    } else if (cmd) {
        float nz = zoom_next(ed->tsZoom, cmd, levels, nLevels);
        /* keep the image pixel under the anchor in place */
        Vector2 origin = { r.x + 20 + ed->tsScroll.x, r.y + 20 + ed->tsScroll.y };
        float px = (anchor.x - origin.x) / ed->tsZoom, py = (anchor.y - origin.y) / ed->tsZoom;
        ed->tsScroll.x = anchor.x - px * nz - r.x - 20;
        ed->tsScroll.y = anchor.y - py * nz - r.y - 20;
        ed->tsZoom = nz;
    }
    if (over && (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) || (IsKeyDown(KEY_SPACE) && !ui_text_focused() && IsMouseButtonDown(MOUSE_BUTTON_LEFT)))) {
        Vector2 d = GetMouseDelta();
        pan.x += d.x;
        pan.y += d.y;
    }
    ed->tsScroll.x = roundf(ed->tsScroll.x + pan.x);
    ed->tsScroll.y = roundf(ed->tsScroll.y + pan.y);

    float z = ed->tsZoom, cell = size * z;
    Vector2 origin = { r.x + 20 + ed->tsScroll.x, r.y + 20 + ed->tsScroll.y };

    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    /* checkerboard so transparency is visible */
    for (int ty = 0; ty < rows; ty++)
        for (int tx = 0; tx < cols; tx++)
            for (int q = 0; q < 4; q++)
                DrawRectangleRec((Rectangle){ origin.x + tx * cell + (q % 2) * cell / 2, origin.y + ty * cell + (q / 2) * cell / 2, cell / 2, cell / 2 },
                                 ((q == 0) || (q == 3)) ? (Color){ 60, 62, 70, 255 } : (Color){ 48, 50, 58, 255 });
    DrawTextureEx(tex, origin, 0, z, WHITE);

    for (int x = 0; x <= cols; x++) DrawRectangleRec((Rectangle){ origin.x + x * cell, origin.y, 1, rows * cell }, (Color){ 255, 255, 255, 30 });
    for (int y = 0; y <= rows; y++) DrawRectangleRec((Rectangle){ origin.x, origin.y + y * cell, cols * cell, 1 }, (Color){ 255, 255, 255, 30 });

    /* labels for defined tiles */
    for (int c = 33; c < 127; c++) {
        const TileDef *d = &ts->defs[c];
        if (!d->defined) continue;
        float tx = origin.x + (d->index % cols) * cell, ty = origin.y + (d->index / cols) * cell;
        char s[2] = { (char)c, 0 };
        DrawRectangleRec((Rectangle){ tx + 1, ty + 1, 15, 16 }, (Color){ 0, 0, 0, 170 });
        ui_text(s, tx + 4, ty + 1, d->solid ? theme.danger : theme.text);
        int extra[256];
        int ne = tileset_def_tiles(d, cols, extra, 256);
        for (int i = 0; i < ne; i++) {
            int idx = extra[i];
            DrawRectangleLinesEx((Rectangle){ origin.x + (idx % cols) * cell + 2, origin.y + (idx / cols) * cell + 2, cell - 4, cell - 4 }, 1, Fade(theme.accent, 0.6f));
        }
    }

    int hx = (int)floorf((mouse.x - origin.x) / cell), hy = (int)floorf((mouse.y - origin.y) / cell);
    bool inside = over && hx >= 0 && hy >= 0 && hx < cols && hy < rows;
    bool spaceHeld = IsKeyDown(KEY_SPACE) && !ui_text_focused();
    if (inside && !spaceHeld) {
        DrawRectangleLinesEx((Rectangle){ origin.x + hx * cell, origin.y + hy * cell, cell, cell }, 1, theme.text);
        if (ui_pressed(r)) {
            ed->tileSel = hy * cols + hx;
            ed->defSel = 0;
            for (int c = 33; c < 127; c++) if (ts->defs[c].defined && ts->defs[c].index == ed->tileSel) { ed->defSel = (char)c; break; }
        }
        char tip[32];
        snprintf(tip, sizeof tip, "tile %d", hy * cols + hx);
        ui_tooltip(r, tip);
    }
    int sx = ed->tileSel % cols, sy = ed->tileSel / cols;
    DrawRectangleLinesEx((Rectangle){ origin.x + sx * cell - 1, origin.y + sy * cell - 1, cell + 2, cell + 2 }, 2, YELLOW);
    EndScissorMode();
    ui_label((Rectangle){ r.x + 10, r.y + r.height - 24, r.width - 20, 20 },
             "Scroll / Space+drag: pan   Cmd/Ctrl+scroll or +/-: zoom   Click: select tile", theme.border, 2);
    int tb = zoom_toolbar(bar, ed->tsZoom);
    if (tb == 2) {
        float fit = fminf((r.width - 40) / tex.width, (r.height - 60) / tex.height);
        ed->tsZoom = zoom_fit(fit, levels, nLevels);
        ed->tsScroll = (Vector2){ 0, 0 };
    } else if (tb) {
        Vector2 c = { r.x + r.width / 2, r.y + r.height / 2 };
        float nz = zoom_next(ed->tsZoom, tb, levels, nLevels);
        float px = (c.x - origin.x) / ed->tsZoom, py = (c.y - origin.y) / ed->tsZoom;
        ed->tsScroll.x = roundf(c.x - px * nz - r.x - 20);
        ed->tsScroll.y = roundf(c.y - py * nz - r.y - 20);
        ed->tsZoom = nz;
    }
}

static void tileset_right(Editor *ed, Rectangle r, Tileset *ts)
{
    EdProject *p = &ed->project;
    ui_panel(r);
    float x = r.x + UI_PAD, w = r.width - UI_PAD * 2, y = r.y + UI_PAD;
    if (!ed->defSel || !ts->defs[(int)ed->defSel].defined || ts->defs[(int)ed->defSel].index != ed->tileSel) {
        ed->defSel = 0;
        for (int c = 33; c < 127; c++)
            if (ts->defs[c].defined && ts->defs[c].index == ed->tileSel) { ed->defSel = (char)c; break; }
    }
    char head[48];
    snprintf(head, sizeof head, "Tile %d", ed->tileSel);
    ui_heading((Rectangle){ x, y, w, 20 }, head);
    y += 24;
    Rectangle prev = { x, y, 96, 96 };
    DrawRectangleRec(prev, theme.field);
    if (ed->defSel && ts->defs[(int)ed->defSel].defined) ed_draw_tile(ts, ed->defSel, prev, (float)GetTime());
    else ed_draw_tile_index(ts, ed->tileSel, prev);
    DrawRectangleLinesEx(prev, 1, theme.border);

    /* characters mapped to this tile */
    float cx = x + 108;
    ui_label((Rectangle){ cx, y, w - 108, 20 }, "Characters:", theme.dim, 0);
    float bx = cx, by = y + 22;
    int count = 0;
    for (int c = 33; c < 127; c++) {
        if (!ts->defs[c].defined || ts->defs[c].index != ed->tileSel) continue;
        char s[4] = { (char)c, 0 };
        if (ui_button_ex((Rectangle){ bx, by, 30, UI_ROW }, s, ed->defSel == c, true)) ed->defSel = (char)c;
        bx += 34;
        if (bx > x + w - 30) { bx = cx; by += UI_ROW + 4; }
        count++;
    }
    if (!count) ui_label((Rectangle){ cx, by, w - 108, UI_ROW }, "(none yet)", theme.dim, 0);
    y += 106;

    ui_label((Rectangle){ x, y, 110, UI_ROW }, "Add character", theme.text, 0);
    ui_textfield((Rectangle){ x + 110, y, 40, UI_ROW }, ed->newCharBuf, 2);
    if (ui_button((Rectangle){ x + 156, y, 60, UI_ROW }, "Add")) {
        char c = ed->newCharBuf[0];
        if (!c || tile_is_empty(c) || c < 33 || c > 126) ui_status("Pick a visible character other than '-' (e.g. a, #, ~).");
        else if (ts->defs[(int)c].defined) ui_status("'%c' is already tile %d in this tileset.", c, ts->defs[(int)c].index);
        else {
            ts->defs[(int)c] = (TileDef){ .defined = true, .index = ed->tileSel };
            p->tilesetDirty[ed->tilesetSel] = true;
            ed->defSel = c;
            ed->newCharBuf[0] = '\0';
        }
    }
    if (ui_button((Rectangle){ x + 220, y, w - 220, UI_ROW }, "Suggest")) {
        char c = suggest_char(ts);
        ed->newCharBuf[0] = c;
        ed->newCharBuf[1] = '\0';
    }
    y += UI_ROW + 16;

    if (ed->defSel && ts->defs[(int)ed->defSel].defined) {
        TileDef *d = &ts->defs[(int)ed->defSel];
        char h[48];
        snprintf(h, sizeof h, "Character '%c'", ed->defSel);
        ui_heading((Rectangle){ x, y, w, 20 }, h);
        y += 24;
        bool dirty = false;
        dirty |= ui_checkbox((Rectangle){ x, y, w, UI_ROW }, "Solid (blocks movement)", &d->solid);
        y += UI_ROW + 6;
        dirty |= ui_checkbox((Rectangle){ x, y, w, UI_ROW }, "Autotile (2x3 block, joins neighbors)", &d->autotile);
        ui_tooltip((Rectangle){ x, y, w, UI_ROW }, "This tile is the top-left of a 2x3 block: single, inner corners, then a 2x2 area of edges. Animation frames sit side by side.");
        y += UI_ROW + 6;
        dirty |= ui_checkbox((Rectangle){ x, y, w, UI_ROW }, "Bridge (walkable over solid tiles below)", &d->bridge);
        y += UI_ROW + 6;
        int frames = d->animFrames < 1 ? 1 : d->animFrames;
        ui_label((Rectangle){ x, y, 120, UI_ROW }, "Anim. frames", theme.text, 0);
        if (ui_intfield((Rectangle){ x + 120, y, 110, UI_ROW }, &frames, 1, 32)) { d->animFrames = frames; if (d->animSpeed <= 0) d->animSpeed = 0.25f; dirty = true; }
        y += UI_ROW + 6;
        if (d->animFrames > 1) {
            ui_label((Rectangle){ x, y, 120, UI_ROW }, "Sec. per frame", theme.text, 0);
            dirty |= ui_floatfield((Rectangle){ x + 120, y, 110, UI_ROW }, &d->animSpeed, 0.05f, 5, 0.05f);
            y += UI_ROW + 6;
        }
        int vary = d->variants < 1 ? 1 : d->variants;
        ui_label((Rectangle){ x, y, 120, UI_ROW }, "Variants", theme.text, 0);
        if (ui_intfield((Rectangle){ x + 120, y, 110, UI_ROW }, &vary, 1, 16)) { d->variants = vary; dirty = true; }
        ui_tooltip((Rectangle){ x, y, w, UI_ROW }, "Pick randomly among this many tiles (starting here) per map position");
        y += UI_ROW + 6;
        int used = tile_usage(p, ts->name, ed->defSel);
        char u[64];
        snprintf(u, sizeof u, "Used on %d map tile%s", used, used == 1 ? "" : "s");
        ui_label((Rectangle){ x, y, w, 20 }, u, theme.dim, 0);
        y += 24;
        if (ui_button((Rectangle){ x, y, w, UI_ROW }, "Remove this character")) {
            if (used > 0) editor_confirm(ed, CONFIRM_REMOVE_TILEDEF, ed->defSel, "'%c' is used on %d map tiles; they'll show as empty. Remove it?", ed->defSel, used);
            else { d->defined = false; ed->defSel = 0; dirty = true; }
        }
        if (dirty) p->tilesetDirty[ed->tilesetSel] = true;
        y += UI_ROW + 16;
    }

    ui_heading((Rectangle){ x, y, w, 20 }, "All characters");
    y += 22;
    static char labels[128][48];
    const char *items[128];
    char chars[128];
    int n = 0;
    for (int c = 33; c < 127; c++) {
        if (!ts->defs[c].defined) continue;
        const TileDef *d = &ts->defs[c];
        snprintf(labels[n], sizeof labels[n], "'%c'  ->  tile %d%s%s%s", c, d->index, d->solid ? "   solid" : "", d->autotile ? "   auto" : "", d->animFrames > 1 ? "   anim" : "");
        items[n] = labels[n];
        chars[n++] = (char)c;
    }
    int sel = -1;
    for (int i = 0; i < n; i++) if (chars[i] == ed->defSel) sel = i;
    if (ui_list((Rectangle){ x, y, w, r.y + r.height - y - UI_PAD }, items, n, &sel, &ed->defListScroll, NULL) && sel >= 0) {
        ed->defSel = chars[sel];
        ed->tileSel = ts->defs[(int)chars[sel]].index;
    }
}

void panel_tilesets(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    Rectangle left = { r.x, r.y, SIDE_W, r.height };
    Rectangle right = { r.x + r.width - 320, r.y, 320, r.height };
    Rectangle mid = { r.x + SIDE_W, r.y, r.width - SIDE_W - 320, r.height };
    bool has = ed->tilesetSel >= 0 && ed->tilesetSel < p->tilesetCount;
    if (has) tileset_canvas(ed, mid, &p->tilesets[ed->tilesetSel]);
    else { DrawRectangleRec(mid, (Color){ 20, 21, 25, 255 }); ui_label(mid, "No tileset selected.", theme.dim, 1); }
    tileset_left(ed, left);
    if (has) tileset_right(ed, right, &p->tilesets[ed->tilesetSel]);
    else ui_panel(right);
}

/* ------------------------------------------------------------------ */
/* Items                                                              */
/* ------------------------------------------------------------------ */

void panel_items(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    Rectangle left = { r.x, r.y, SIDE_W, r.height };
    ui_panel(left);
    float x = left.x + UI_PAD, w = left.width - UI_PAD * 2, y = left.y + UI_PAD;
    ui_heading((Rectangle){ x, y, w, 20 }, "Items");
    y += 22;
    static char labels[MAX_PROJECT_ITEMS][80];
    const char *items[MAX_PROJECT_ITEMS];
    for (int i = 0; i < p->itemCount; i++) {
        snprintf(labels[i], sizeof labels[i], "%s  (%s)", p->items[i].name, p->items[i].id);
        items[i] = labels[i];
    }
    float listH = left.height - 22 - UI_ROW - UI_PAD * 3;
    ui_list((Rectangle){ x, y, w, listH }, items, p->itemCount, &ed->itemSel, &ed->itemListScroll, NULL);
    y += listH + 6;
    float bw = (w - 4) / 2;
    if (ui_button((Rectangle){ x, y, bw, UI_ROW }, "New...")) { ed->dialog = DLG_NEW_ITEM; ed->dlgName[0] = ed->dlgError[0] = '\0'; }
    bool has = ed->itemSel >= 0 && ed->itemSel < p->itemCount;
    if (ui_button_ex((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Delete", false, has))
        editor_confirm(ed, CONFIRM_DELETE_ITEM, ed->itemSel, "Delete item '%s'?", p->items[ed->itemSel].id);

    Rectangle main = { r.x + SIDE_W, r.y, r.width - SIDE_W, r.height };
    ui_panel(main);
    if (!has) { ui_label(main, "No item selected. Create one with New...", theme.dim, 1); return; }
    EdItem *it = &p->items[ed->itemSel];
    if (ed->itemScriptFor != ed->itemSel) {
        te_set(&ed->itemScript, it->use ? it->use : "");
        ed->itemScriptFor = ed->itemSel;
    }

    x = main.x + 16;
    y = main.y + 14;
    float fw = 420, lw = 100;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "ID", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, it->id, sizeof it->id)) { sanitize_ident(it->id); p->itemsDirty = true; }
    ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "Changing the ID breaks scripts that still use the old one");
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Name", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, it->name, sizeof it->name)) p->itemsDirty = true;
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Description", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, main.width - lw - 40, UI_ROW }, it->desc, sizeof it->desc)) p->itemsDirty = true;
    y += UI_ROW + 12;

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Icon", theme.text, 0);
    Texture2D icons = assets_texture(ITEM_ICONS);
    int n = (icons.width / 16) * (icons.height / 16);
    float ix = x + lw;
    if (ui_button_ex((Rectangle){ ix, y, 64, 36 }, "None", it->icon < 0, true)) { it->icon = -1; p->itemsDirty = true; }
    ix += 70;
    for (int i = 0; i < n; i++) {
        Rectangle cell = { ix + i * 40, y, 36, 36 };
        DrawRectangleRec(cell, ui_hover(cell) ? theme.hover : theme.field);
        int cols = icons.width / 16;
        DrawTexturePro(icons, (Rectangle){ (float)(i % cols) * 16, (float)(i / cols) * 16, 16, 16 }, (Rectangle){ cell.x + 2, cell.y + 2, 32, 32 }, (Vector2){ 0, 0 }, 0, WHITE);
        if (it->icon == i) DrawRectangleLinesEx(cell, 2, YELLOW);
        if (ui_pressed(cell)) { it->icon = i; p->itemsDirty = true; }
    }
    y += 40;
    ui_label((Rectangle){ x + lw, y, 600, 20 }, "Icons come from sprites/items.png (16x16 each).", theme.dim, 0);
    y += 30;

    ui_heading((Rectangle){ x, y, 400, 20 }, "Use script  (runs when the player uses the item; empty = can't be used)");
    y += 24;
    float probH = 80;
    Rectangle teR = { x, y, main.width - 32, main.y + main.height - y - probH - 40 };
    if (te_draw(&ed->itemScript, teR)) {
        free(it->use);
        it->use = te_text(&ed->itemScript)[0] ? strdup(te_text(&ed->itemScript)) : NULL;
        p->itemsDirty = true;
    }
    ed->itemProblems.count = 0;
    validate_script(p, te_text(&ed->itemScript), &ed->itemProblems);
    te_clear_marks(&ed->itemScript);
    for (int i = 0; i < ed->itemProblems.count; i++)
        if (ed->itemProblems.items[i].line > 0) te_mark_line(&ed->itemScript, ed->itemProblems.items[i].line);
    y = teR.y + teR.height + 6;
    ui_heading((Rectangle){ x, y, 200, 20 }, "Problems");
    draw_problems((Rectangle){ x, y + 22, teR.width, probH }, &ed->itemProblems);
}

/* ------------------------------------------------------------------ */
/* Sprites                                                            */
/* ------------------------------------------------------------------ */

void panel_sprites(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    Rectangle left = { r.x, r.y, SIDE_W, r.height };
    ui_panel(left);
    float x = left.x + UI_PAD, w = left.width - UI_PAD * 2, y = left.y + UI_PAD;
    bool faces = ed->spritesShowFaces;
    float hw = (w - 4) / 2;
    if (ui_button_ex((Rectangle){ x, y, hw, UI_ROW }, "Sprites", !faces, true) && faces) { ed->spritesShowFaces = false; ed->spriteSel = 0; ed->spriteListScroll = 0; }
    if (ui_button_ex((Rectangle){ x + hw + 4, y, hw, UI_ROW }, "Faces", faces, true) && !faces) { ed->spritesShowFaces = true; ed->spriteSel = 0; ed->spriteListScroll = 0; }
    ui_tooltip((Rectangle){ x + hw + 4, y, hw, UI_ROW }, "Dialogue portraits in sprites/faces/  (portrait <name> [expression])");
    faces = ed->spritesShowFaces;
    y += UI_ROW + 6;
    ui_heading((Rectangle){ x, y, w, 20 }, faces ? "Portraits  (sprites/faces/*.png)" : "Sprites  (sprites/*.png)");
    y += 22;
    int count = faces ? p->faceCount : p->spriteCount;
    const char *items[MAX_PROJECT_SPRITES];
    for (int i = 0; i < count; i++) items[i] = faces ? p->faces[i] : p->sprites[i];
    float listH = left.height - 190;
    ui_list((Rectangle){ x, y, w, listH }, items, count, &ed->spriteSel, &ed->spriteListScroll, NULL);
    y += listH + 8;
    ui_label((Rectangle){ x, y, w, 20 }, "Import a .png (path):", theme.dim, 0);
    y += 20;
    ui_textfield((Rectangle){ x, y, w, UI_ROW }, ed->importPath, sizeof ed->importPath);
    y += UI_ROW + 4;
    float bw = (w - 4) / 2;
    if (ui_button((Rectangle){ x, y, bw, UI_ROW }, "Import")) {
        char err[256], name[128];
        if (project_import_png(p, ed->importPath, faces ? "sprites/faces" : "sprites", name, sizeof name, err, sizeof err)) { ui_status("Imported %s", name); ed->importPath[0] = '\0'; }
        else ui_status("%s", err);
    }
    if (ui_button((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Rescan folder")) {
        project_scan_sprites(p);
        for (int i = 0; i < p->spriteCount; i++) assets_forget(TextFormat("sprites/%s.png", p->sprites[i]));
        for (int i = 0; i < p->faceCount; i++) assets_forget(TextFormat("sprites/faces/%s.png", p->faces[i]));
        ui_status("Reloaded %d sprites and %d portraits from disk.", p->spriteCount, p->faceCount);
    }
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, w, 20 }, "Or drag .png files onto the window.", theme.dim, 0);

    Rectangle main = { r.x + SIDE_W, r.y, r.width - SIDE_W, r.height };
    DrawRectangleRec(main, (Color){ 20, 21, 25, 255 });
    if (ed->spriteSel < 0 || ed->spriteSel >= count) { ui_label(main, faces ? "No portrait selected. Put PNGs in sprites/faces/." : "No sprite selected.", theme.dim, 1); return; }
    if (faces) {
        /* portrait preview: actual size, large, and inside a mock message box */
        const char *fname = p->faces[ed->spriteSel];
        Texture2D ft = assets_texture(TextFormat("sprites/faces/%s.png", fname));
        float fx = main.x + 20, fy = main.y + 16;
        ui_label((Rectangle){ fx, fy, main.width - 40, 20 }, TextFormat("faces/%s.png   %d x %d px", fname, ft.width, ft.height), theme.text, 0);
        fy += 24;
        char use[96];
        const char *us = strrchr(fname, '_');
        if (us) snprintf(use, sizeof use, "Use with  portrait %.*s %s   (or just  portrait %.*s  for %.*s.png)", (int)(us - fname), fname, us + 1, (int)(us - fname), fname, (int)(us - fname), fname);
        else snprintf(use, sizeof use, "Use with  portrait %s", fname);
        ui_label((Rectangle){ fx, fy, main.width - 40, 20 }, use, theme.dim, 0);
        fy += 34;
        float z = floorf(fminf(256.0f / ft.width, 256.0f / ft.height));
        if (z < 1) z = 1;
        DrawRectangleRec((Rectangle){ fx - 2, fy - 2, ft.width * z + 4, ft.height * z + 4 }, (Color){ 50, 52, 60, 255 });
        DrawTextureEx(ft, (Vector2){ fx, fy }, 0, z, WHITE);
        float gx = fx + ft.width * z + 40;
        ui_heading((Rectangle){ gx, fy - 24, 300, 20 }, "In a message (2x)");
        Rectangle box = { gx, fy, 600, 110 };
        DrawRectangleRec(box, (Color){ 20, 24, 48, 255 });
        DrawRectangleLinesEx(box, 2, (Color){ 220, 220, 240, 255 });
        Rectangle frame = { box.x + 8, box.y + 7, 96, 96 };
        DrawRectangleRec(frame, (Color){ 10, 12, 28, 255 });
        float s = fminf(96.0f / ft.width, 96.0f / ft.height);
        DrawTexturePro(ft, (Rectangle){ 0, 0, (float)ft.width, (float)ft.height },
                       (Rectangle){ frame.x + (96 - ft.width * s) / 2, frame.y + (96 - ft.height * s) / 2, ft.width * s, ft.height * s }, (Vector2){ 0, 0 }, 0, WHITE);
        DrawRectangleLinesEx(frame, 2, (Color){ 150, 155, 180, 255 });
        DrawText("Hello! This is how I look", (int)box.x + 120, (int)box.y + 18, 20, RAYWHITE);
        DrawText("when I talk.", (int)box.x + 120, (int)box.y + 44, 20, RAYWHITE);
        ui_label((Rectangle){ fx, box.y + 300, main.width - 40, 20 }, "Portraits are scaled to fit a 48x48 frame in the game; 48x48 or 96x96 art looks crispest.", theme.dim, 0);
        return;
    }
    const char *name = p->sprites[ed->spriteSel];
    char rel[128];
    snprintf(rel, sizeof rel, "sprites/%s.png", name);
    Texture2D tex = assets_texture(rel);
    bool sheet = tex.width % 3 == 0 && tex.height % 4 == 0 && tex.width >= 3 && tex.height >= 4 && strcmp(name, "items");

    x = main.x + 20;
    y = main.y + 16;
    char info[160];
    snprintf(info, sizeof info, "%s.png   %d x %d px", name, tex.width, tex.height);
    ui_label((Rectangle){ x, y, main.width - 40, 20 }, info, theme.text, 0);
    y += 24;
    if (sheet) snprintf(info, sizeof info, "Character sheet: 3 frames x 4 directions, %d x %d per frame. Use with  sprite %s", tex.width / 3, tex.height / 4, name);
    else snprintf(info, sizeof info, "Single image. Use with  image %s", name);
    ui_label((Rectangle){ x, y, main.width - 40, 20 }, info, theme.dim, 0);
    y += 34;

    /* full sheet, zoomed */
    float z = floorf(fminf((main.width * 0.45f) / tex.width, (main.height - 200) / tex.height));
    if (z < 1) z = 1;
    if (z > 8) z = 8;
    DrawRectangleRec((Rectangle){ x - 2, y - 2, tex.width * z + 4, tex.height * z + 4 }, (Color){ 50, 52, 60, 255 });
    DrawTextureEx(tex, (Vector2){ x, y }, 0, z, WHITE);
    if (sheet) {
        float fw = tex.width / 3.0f * z, fh = tex.height / 4.0f * z;
        for (int i = 1; i < 3; i++) DrawRectangleRec((Rectangle){ x + i * fw, y, 1, tex.height * z }, (Color){ 255, 255, 255, 40 });
        for (int i = 1; i < 4; i++) DrawRectangleRec((Rectangle){ x, y + i * fh, tex.width * z, 1 }, (Color){ 255, 255, 255, 40 });

        /* walking previews */
        float px = x + tex.width * z + 40, py = y;
        ui_heading((Rectangle){ px, py - 24, 300, 20 }, "Walk preview");
        static const char *dirs[4] = { "down", "left", "right", "up" };
        int frame = (int[]){ 0, 1, 2, 1 }[(int)(GetTime() * 5) % 4];
        for (int d = 0; d < 4; d++) {
            Rectangle cell = { px + d * 100, py, 92, 92 };
            DrawRectangleRec(cell, theme.field);
            ed_draw_sprite_preview(name, SPRITE_CHARACTER, (Direction)d, frame, (Rectangle){ cell.x + 6, cell.y + 6, 80, 80 });
            ui_label((Rectangle){ cell.x, cell.y + 94, 92, 20 }, dirs[d], theme.dim, 1);
        }
    }

    /* where it's used */
    float uy = main.y + main.height - 120;
    ui_heading((Rectangle){ x, uy, 400, 20 }, "Used by");
    uy += 22;
    int shown = 0;
    for (int i = 0; i < p->mapCount && shown < 4; i++)
        for (int j = 0; j < p->maps[i]->eventCount && shown < 4; j++) {
            const EdEvent *e = &p->maps[i]->events[j];
            if (e->spriteKind == SPRITE_NONE || strcmp(e->sprite, name)) continue;
            ui_label((Rectangle){ x, uy, 500, 20 }, TextFormat("%s  /  %s", p->maps[i]->id, e->name), theme.text, 0);
            uy += 20;
            shown++;
        }
    if (!shown) ui_label((Rectangle){ x, uy, 500, 20 }, !strcmp(name, "player") ? "The player character." : !strcmp(name, "items") ? "Item icons." : "Not used by any event.", theme.dim, 0);
}

/* ------------------------------------------------------------------ */
/* Game settings                                                      */
/* ------------------------------------------------------------------ */

void panel_game(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    GameConfig *c = &p->config;
    DrawRectangleRec(r, theme.bg);
    Rectangle box = { r.x + (r.width - 640) / 2, r.y + 20, 640, 690 };
    Rectangle in = ui_window(box, "Game settings  (data/game.txt)");
    float x = in.x, y = in.y, lw = 140, fw = in.width - lw;

    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Title", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, c->title, sizeof c->title)) p->configDirty = true;
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Subtitle", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, c->subtitle, sizeof c->subtitle)) p->configDirty = true;
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Game ID", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, c->id, sizeof c->id)) p->configDirty = true;
    y += UI_ROW + 2;
    {
        char id[MAX_IDENT];
        config_game_id(c, id, sizeof id);
        ui_label((Rectangle){ x + lw, y, fw, 20 },
                 TextFormat(c->id[0] ? "Exported games save to a folder named \"%s\"." : "Empty: saves use the title (\"%s\"). Set it so renaming keeps saves.", id),
                 theme.dim, 0);
    }
    y += 26;
    const char *iconItems[MAX_PROJECT_SPRITES + 1];
    int iconSel = 0;
    iconItems[0] = "(none)";
    for (int i = 0; i < p->spriteCount; i++) {
        iconItems[i + 1] = p->sprites[i];
        if (!strcmp(p->sprites[i], c->icon)) iconSel = i + 1;
    }
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Icon", theme.text, 0);
    Rectangle iconR = { x + lw, y, fw - 40, UI_ROW };
    if (c->icon[0]) ed_draw_sprite_preview(c->icon, SPRITE_IMAGE, DIR_DOWN, 0, (Rectangle){ x + lw + fw - 32, y - 4, 32, 32 });
    y += UI_ROW + 2;
    ui_label((Rectangle){ x + lw, y, fw, 20 }, "A sprite used as the window and app icon (square images look best).", theme.dim, 0);
    y += 30;

    const char *maps[MAX_PROJECT_MAPS + 1];
    int startSel = -1, titleSel = 0;
    maps[0] = "(same as the start map)";
    for (int i = 0; i < p->mapCount; i++) {
        maps[i + 1] = p->maps[i]->id;
        if (!strcmp(p->maps[i]->id, c->startMap)) startSel = i;
        if (!strcmp(p->maps[i]->id, c->titleMap)) titleSel = i + 1;
    }
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Start map", theme.text, 0);
    Rectangle startR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 2;
    ui_label((Rectangle){ x + lw, y, fw, 20 }, "New Game begins here, at the map's Start position.", theme.dim, 0);
    y += 26;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Title screen map", theme.text, 0);
    Rectangle titleR = { x + lw, y, fw, UI_ROW };
    y += UI_ROW + 2;
    ui_label((Rectangle){ x + lw, y, fw, 20 }, "Scrolls slowly behind the title menu.", theme.dim, 0);
    y += 30;

    if (startSel < 0) ui_label((Rectangle){ x + lw, y, fw, 20 }, TextFormat("Start map '%s' doesn't exist!", c->startMap), theme.danger, 0);
    y += 24;

    /* --- audio --- */
    ui_heading((Rectangle){ x, y, in.width, 20 }, "Audio");
    y += 24;
    const char *musicItems[MAX_PROJECT_SPRITES + 1], *soundItems[MAX_PROJECT_SPRITES + 1];
    musicItems[0] = soundItems[0] = "(none)";
    for (int i = 0; i < p->musicCount; i++) musicItems[i + 1] = p->music[i];
    for (int i = 0; i < p->soundCount; i++) soundItems[i + 1] = p->sounds[i];
    struct { const char *label; char *value; bool music; } rows[] = {
        { "Title music", c->titleMusic, true },
        { "Text blip", c->soundText, false },
        { "Menu cursor", c->soundCursor, false },
        { "Menu confirm", c->soundConfirm, false },
        { "Menu cancel", c->soundCancel, false },
    };
    static Rectangle audioR[5];
    static int audioSel[5];
    for (int i = 0; i < 5; i++) {
        ui_label((Rectangle){ x, y, lw, UI_ROW }, rows[i].label, theme.text, 0);
        audioSel[i] = 0;
        int n = rows[i].music ? p->musicCount : p->soundCount;
        for (int k = 0; k < n; k++)
            if (!strcmp(rows[i].value, rows[i].music ? p->music[k] : p->sounds[k])) audioSel[i] = k + 1;
        audioR[i] = (Rectangle){ x + lw, y, fw - 70, UI_ROW };
        Rectangle play = { x + lw + fw - 64, y, 64, UI_ROW };
        bool playing = rows[i].value[0] && preview_is_playing(rows[i].value, rows[i].music);
        if (ui_button_ex(play, playing ? "Stop" : "Play", false, rows[i].value[0] != 0)) {
            if (playing) preview_stop(); else preview_play(rows[i].value, rows[i].music);
        }
        y += UI_ROW + 6;
    }
    y += 10;
    ui_heading((Rectangle){ x, y, in.width, 20 }, "Project folder");
    y += 22;
    ui_label((Rectangle){ x, y, in.width, 20 }, p->root, theme.text, 0);
    y += 28;
#ifdef __APPLE__
    if (ui_button((Rectangle){ x, y, 180, UI_ROW }, "Show in Finder")) {
        char cmd[700];
        snprintf(cmd, sizeof cmd, "open '%s'", p->root);
        if (system(cmd) != 0) ui_status("Couldn't open the folder.");
    }
#endif
    if (ui_button((Rectangle){ x + in.width - 180, y, 180, UI_ROW }, "Export Game...")) open_export_dialog(ed);

    for (int i = 4; i >= 0; i--) {   /* bottom-up so upper popups draw over lower fields */
        bool isMusic = i == 0;
        int n = isMusic ? p->musicCount : p->soundCount;
        if (ui_dropdown(audioR[i], isMusic ? musicItems : soundItems, n + 1, &audioSel[i])) {
            char *dst = i == 0 ? c->titleMusic : i == 1 ? c->soundText : i == 2 ? c->soundCursor : i == 3 ? c->soundConfirm : c->soundCancel;
            str_copy(dst, audioSel[i] == 0 ? "" : (isMusic ? p->music[audioSel[i] - 1] : p->sounds[audioSel[i] - 1]), MAX_IDENT);
            p->configDirty = true;
        }
    }
    if (ui_dropdown(iconR, iconItems, p->spriteCount + 1, &iconSel)) {
        str_copy(c->icon, iconSel == 0 ? "" : p->sprites[iconSel - 1], sizeof c->icon);
        p->configDirty = true;
    }
    if (ui_dropdown(titleR, maps, p->mapCount + 1, &titleSel)) {
        if (titleSel == 0) c->titleMap[0] = '\0';
        else str_copy(c->titleMap, p->maps[titleSel - 1]->id, sizeof c->titleMap);
        p->configDirty = true;
    }
    if (ui_dropdown(startR, maps + 1, p->mapCount, &startSel) && startSel >= 0) {
        str_copy(c->startMap, p->maps[startSel]->id, sizeof c->startMap);
        p->configDirty = true;
    }
}
