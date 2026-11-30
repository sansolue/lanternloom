/* Lanternloom Editor: create and edit game projects for the engine. */
#include "editor.h"
#include "assets.h"
#include "util.h"
#include "rlgl.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Editor ED;

/* ------------------------------------------------------------------ */
/* Shared drawing helpers                                             */
/* ------------------------------------------------------------------ */

void ed_begin_mode2d(Camera2D cam)
{
    /* BeginDrawing() scales everything by the display's DPI factor, but BeginMode2D() resets
     * the transform and loses it, so the world would render at half size on Retina screens.
     * Folding the scale into the camera keeps world drawing and mouse coordinates in sync. */
    if (IsWindowState(FLAG_WINDOW_HIGHDPI)) {
        Vector2 dpi = GetWindowScaleDPI();
        cam.zoom *= dpi.x;
        cam.offset.x *= dpi.x;
        cam.offset.y *= dpi.y;
    }
    BeginMode2D(cam);
}

void ed_draw_tile_index(const Tileset *ts, int index, Rectangle dst)
{
    Texture2D tex = assets_texture(ts->image);
    int size = ts->tileSize > 0 ? ts->tileSize : TILE_SIZE;
    int cols = tex.width / size;
    if (cols <= 0) cols = 1;
    Rectangle src = { (float)((index % cols) * size), (float)((index / cols) * size), (float)size, (float)size };
    DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0, WHITE);
}

void ed_draw_tile(const Tileset *ts, char c, Rectangle dst, float time)
{
    tileset_draw(ts, c, 0, 0, dst, time, WHITE, NULL, NULL);
}

typedef struct { const EdMap *map; int layer; } EdLayerRef;

static int edlayer_at(const void *ctx, int x, int y)
{
    const EdLayerRef *r = ctx;
    if (x < 0 || y < 0 || x >= r->map->w || y >= r->map->h) return -1;
    return (unsigned char)r->map->layers[r->layer][y * r->map->w + x];
}

void ed_draw_map_tile(const Tileset *ts, const EdMap *m, int layer, int x, int y, Rectangle dst, float time, Color tint)
{
    char c = edmap_get(m, layer, x, y);
    EdLayerRef ref = { m, layer };
    if (c) tileset_draw(ts, c, x, y, dst, time, tint, edlayer_at, &ref);
}

void ed_draw_sprite_preview(const char *sprite, SpriteKind kind, Direction dir, int frame, Rectangle dst)
{
    if (kind == SPRITE_NONE || !sprite[0]) return;
    char rel[128];
    snprintf(rel, sizeof rel, "sprites/%s.png", sprite);
    Texture2D tex = assets_texture(rel);
    Rectangle src = { 0, 0, (float)tex.width, (float)tex.height };
    if (kind == SPRITE_CHARACTER) {
        src.width = tex.width / 3.0f;
        src.height = tex.height / 4.0f;
        src.x = frame * src.width;
        src.y = (int)dir * src.height;
    }
    /* fit, keeping aspect, bottom-centered */
    float s = dst.width / src.width < dst.height / src.height ? dst.width / src.width : dst.height / src.height;
    Rectangle out = { dst.x + (dst.width - src.width * s) / 2, dst.y + dst.height - src.height * s, src.width * s, src.height * s };
    DrawTexturePro(tex, src, out, (Vector2){ 0, 0 }, 0, WHITE);
}

/* Draws an event at tile pixel (x, y) in world space with the given tile size. */
void ed_draw_event(const EdEvent *e, float x, float y, float tile, bool selected)
{
    if (e->spriteKind != SPRITE_NONE && e->sprite[0]) {
        char rel[128];
        snprintf(rel, sizeof rel, "sprites/%s.png", e->sprite);
        Texture2D tex = assets_texture(rel);
        Rectangle src = { 0, 0, (float)tex.width, (float)tex.height };
        if (e->spriteKind == SPRITE_CHARACTER) {
            src.width = tex.width / 3.0f;
            src.height = tex.height / 4.0f;
            src.x = src.width;
            src.y = (int)e->facing * src.height;
        }
        float s = tile / TILE_SIZE;
        Rectangle dst = { x + (tile - src.width * s) / 2, y + tile - src.height * s, src.width * s, src.height * s };
        DrawTexturePro(tex, src, dst, (Vector2){ 0, 0 }, 0, WHITE);
    } else {
        /* invisible event: tinted box with a letter */
        bool warp = !strcmp(e->name, "warp");
        Color c = warp ? (Color){ 80, 200, 255, 255 } : e->trigger == TRIGGER_AUTO ? (Color){ 255, 170, 60, 255 } : (Color){ 200, 120, 255, 255 };
        DrawRectangleRec((Rectangle){ x + 1, y + 1, tile - 2, tile - 2 }, Fade(c, 0.25f));
        DrawRectangleLinesEx((Rectangle){ x + 1, y + 1, tile - 2, tile - 2 }, tile / 16, Fade(c, 0.9f));
        const char *letter = warp ? "W" : e->trigger == TRIGGER_AUTO ? "A" : "E";
        float fs = tile * 0.6f;
        Vector2 ts = MeasureTextEx(uiFont, letter, fs, 0);
        DrawTextEx(uiFont, letter, (Vector2){ x + (tile - ts.x) / 2, y + (tile - ts.y) / 2 }, fs, 0, c);
    }
    if (selected) DrawRectangleLinesEx((Rectangle){ x - 1, y - 1, tile + 2, tile + 2 }, tile / 16 + 1, YELLOW);
}

/* ------------------------------------------------------------------ */
/* Zoom helpers                                                       */
/* ------------------------------------------------------------------ */

int zoom_levels(const float *candidates, int n, float *out)
{
    float dpi = GetWindowScaleDPI().x;
    if (dpi < 1) dpi = 1;
    int k = 0;
    for (int i = 0; i < n; i++) {
        float phys = candidates[i] * dpi;
        if (candidates[i] < 1 || fabsf(phys - roundf(phys)) < 0.01f) out[k++] = candidates[i];
    }
    return k;
}

float zoom_next(float z, int dir, const float *levels, int count)
{
    if (dir > 0) {
        for (int i = 0; i < count; i++) if (levels[i] > z + 0.001f) return levels[i];
        return levels[count - 1];
    }
    for (int i = count - 1; i >= 0; i--) if (levels[i] < z - 0.001f) return levels[i];
    return levels[0];
}

float zoom_fit(float fit, const float *levels, int count)
{
    float best = levels[0];
    for (int i = 0; i < count; i++) if (levels[i] <= fit + 0.001f) best = levels[i];
    return best;
}

int zoom_wheel_input(float *accum, Vector2 *pan)
{
    Vector2 w = GetMouseWheelMoveV();
    *pan = (Vector2){ 0, 0 };
    bool zoomMod = ui_cmd_down() || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (!zoomMod) {
        *accum = 0;
        /* Shift turns a plain mouse wheel into horizontal scrolling. */
        if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) { if (w.x == 0) { w.x = w.y; w.y = 0; } }
        *pan = (Vector2){ w.x * 32, w.y * 32 };
        return 0;
    }
    /* One mouse-wheel notch = one step; trackpad deltas add up until they reach a notch. */
    *accum += w.y != 0 ? w.y : w.x;
    if (*accum >= 1) { *accum = 0; return 1; }
    if (*accum <= -1) { *accum = 0; return -1; }
    return 0;
}

int zoom_key_input(void)
{
    if (ui_text_focused() || !ui_input_enabled()) return 0;
    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) return 1;
    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) return -1;
    if (IsKeyPressed(KEY_ZERO) || IsKeyPressed(KEY_KP_0)) return 2;
    return 0;
}

int zoom_toolbar(Rectangle r, float zoom)
{
    int result = 0;
    float b = r.height;
    char pct[16];
    snprintf(pct, sizeof pct, "%d%%", (int)(zoom * 100 + 0.5f));
    if (ui_button((Rectangle){ r.x, r.y, b, b }, "-")) result = -1;
    ui_tooltip((Rectangle){ r.x, r.y, b, b }, "Zoom out (-)");
    DrawRectangleRec((Rectangle){ r.x + b + 2, r.y, 52, b }, theme.field);
    ui_label((Rectangle){ r.x + b + 2, r.y, 52, b }, pct, theme.text, 1);
    if (ui_button((Rectangle){ r.x + b + 56, r.y, b, b }, "+")) result = 1;
    ui_tooltip((Rectangle){ r.x + b + 56, r.y, b, b }, "Zoom in (+)");
    if (ui_button((Rectangle){ r.x + 2 * b + 60, r.y, 40, b }, "Fit")) result = 2;
    ui_tooltip((Rectangle){ r.x + 2 * b + 60, r.y, 40, b }, "Fit to view (0)");
    return result;
}

/* ------------------------------------------------------------------ */
/* Project actions                                                    */
/* ------------------------------------------------------------------ */

EdMap *editor_current_map(Editor *ed)
{
    if (!ed->hasProject || ed->mapSel < 0 || ed->mapSel >= ed->project.mapCount) return NULL;
    return ed->project.maps[ed->mapSel];
}

Tileset *editor_tileset_for(Editor *ed, const char *name)
{
    int i = project_find_tileset(&ed->project, name);
    return i >= 0 ? &ed->project.tilesets[i] : NULL;
}

void editor_open_project(Editor *ed, const char *root)
{
    char err[256];
    preview_stop();
    if (!project_open(&ed->project, root, err, sizeof err)) {
        ui_status("%s", err);
        return;
    }
    ed->hasProject = true;
    ed->tab = TAB_MAPS;
    ed->exportDir[0] = '\0';   /* back to <project>/exports */
    ed->mapSel = project_find_map(&ed->project, ed->project.config.startMap);
    if (ed->mapSel < 0) ed->mapSel = ed->project.mapCount > 0 ? 0 : -1;
    ed->camForMap = -1;
    ed->eventSel = -1;
    ed->tilesetSel = ed->project.tilesetCount > 0 ? 0 : -1;
    ed->tileSel = 0;
    ed->defSel = 0;
    ed->itemSel = ed->project.itemCount > 0 ? 0 : -1;
    ed->itemScriptFor = -2;
    ed->spriteSel = 0;
    ed->statusPage = 0;
    ed->questSel = ed->project.quests.count > 0 ? 0 : -1;
    ed->statusMeter = -1;
    ed->brush = 0;
    ed->lastSizeMap = -1;
    recent_add(ed, root);
    SetWindowTitle(TextFormat("%s - Lanternloom Editor", ed->project.config.title));
    ui_status("Opened %s", root);
}

void editor_request_open(Editor *ed, const char *root)
{
    if (ed->hasProject && project_dirty(&ed->project)) {
        str_copy(ed->pendingOpen, root, sizeof ed->pendingOpen);
        ed->quitAfterUnsaved = false;
        ed->dialog = DLG_UNSAVED;
        return;
    }
    ed->dialog = DLG_NONE;
    editor_open_project(ed, root);
}

void editor_save(Editor *ed)
{
    if (!ed->hasProject) return;
    char err[256];
    int n = project_save(&ed->project, err, sizeof err);
    if (n < 0) ui_status("Save failed: %s", err);
    else if (n == 0) ui_status("Nothing to save.");
    else ui_status("Saved %d file%s.", n, n == 1 ? "" : "s");
}

static void shell_quote(char *out, size_t size, const char *s)
{
#ifdef _WIN32
    snprintf(out, size, "\"%s\"", s);
#else
    size_t n = 0;
    if (n < size) out[n++] = '\'';
    for (; *s && n + 5 < size; s++) {
        if (*s == '\'') { memcpy(out + n, "'\\''", 4); n += 4; }
        else out[n++] = *s;
    }
    if (n < size) out[n++] = '\'';
    out[n < size ? n : size - 1] = '\0';
#endif
}

/* In a packaged release the sample lives inside the install folder, which may be read-only,
 * so it's copied to the projects folder first (once) and that copy is opened. */
static void open_sample(Editor *ed)
{
    if (!editor_is_packaged()) { editor_request_open(ed, project_sample_dir()); return; }
    char dir[512], copy[600], game[700], err[256];
    default_location(dir, sizeof dir);
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    snprintf(copy, sizeof copy, "%s/Greenvale", dir);
    snprintf(game, sizeof game, "%s/data/game.txt", copy);
    if (!FileExists(game) && !project_create(copy, "Greenvale", TEMPLATE_SAMPLE, err, sizeof err)) {
        ui_status("Couldn't copy the sample: %s", err);
        return;
    }
    editor_request_open(ed, copy);
}

void editor_playtest(Editor *ed, const char *map, int x, int y)
{
    if (!ed->hasProject) return;
    char err[256];
    if (project_save(&ed->project, err, sizeof err) < 0) { ui_status("Save failed: %s", err); return; }

    char engine[600], qEngine[700], qRoot[700], cmd[2048];
#ifdef _WIN32
    snprintf(engine, sizeof engine, "%slanternloom.exe", GetApplicationDirectory());
#else
    snprintf(engine, sizeof engine, "%slanternloom", GetApplicationDirectory());
#endif
    if (!FileExists(engine)) { ui_status("Engine not found next to the editor: %s", engine); return; }
    shell_quote(qEngine, sizeof qEngine, engine);
    shell_quote(qRoot, sizeof qRoot, ed->project.root);
    int n = snprintf(cmd, sizeof cmd,
#ifdef _WIN32
                     "start \"\" %s --project %s", qEngine, qRoot);
#else
                     "%s --project %s", qEngine, qRoot);
#endif
    if (map) n += snprintf(cmd + n, sizeof cmd - (size_t)n, " %s", map);
    if (map && x >= 0) n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --at %d %d", x, y);
#ifndef _WIN32
    snprintf(cmd + n, sizeof cmd - (size_t)n, " > /dev/null 2>&1 &");
#endif
    if (system(cmd) != 0) ui_status("Couldn't launch the engine.");
    else ui_status(map ? "Playtesting map '%s'..." : "Playtesting from the title screen...", map);
}

void editor_confirm(Editor *ed, ConfirmKind kind, int index, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(ed->confirmMsg, sizeof ed->confirmMsg, fmt, ap);
    va_end(ap);
    ed->confirmKind = kind;
    ed->confirmIndex = index;
    ed->dialog = DLG_CONFIRM;
}

/* ------------------------------------------------------------------ */
/* Frame                                                              */
/* ------------------------------------------------------------------ */

static const char *TAB_NAMES[TAB_COUNT] = { "Maps", "Tilesets", "Items", "Sprites", "Audio", "Status", "Quests", "Game" };

static void draw_topbar(Editor *ed)
{
    int sw = GetScreenWidth();
    DrawRectangle(0, 0, sw, TOPBAR_H, theme.panel);
    DrawLine(0, TOPBAR_H - 1, sw, TOPBAR_H - 1, theme.border);

    float x = 8, y = 8, h = TOPBAR_H - 16;
    if (ui_button((Rectangle){ x, y, 60, h }, "New")) { ed->dialog = DLG_NEW_PROJECT; ed->dlgError[0] = '\0'; }
    ui_tooltip((Rectangle){ x, y, 60, h }, "New project (Cmd+N)");
    x += 64;
    if (ui_button((Rectangle){ x, y, 60, h }, "Open")) { ed->dialog = DLG_OPEN_PROJECT; ed->dlgError[0] = '\0'; }
    ui_tooltip((Rectangle){ x, y, 60, h }, "Open project (Cmd+O)");
    x += 64;
    bool dirty = ed->hasProject && project_dirty(&ed->project);
    if (ui_button_ex((Rectangle){ x, y, 60, h }, dirty ? "Save*" : "Save", false, ed->hasProject)) editor_save(ed);
    ui_tooltip((Rectangle){ x, y, 60, h }, "Save all changes (Cmd+S)");
    x += 64;
    if (ui_button_ex((Rectangle){ x, y, 70, h }, "Play", false, ed->hasProject)) editor_playtest(ed, NULL, -1, -1);
    ui_tooltip((Rectangle){ x, y, 70, h }, "Save and run the game from its title screen (F5)");
    x += 74;
    if (ui_button_ex((Rectangle){ x, y, 70, h }, "Export", false, ed->hasProject)) open_export_dialog(ed);
    ui_tooltip((Rectangle){ x, y, 70, h }, "Build a standalone game for macOS, Windows or Linux (Cmd+E)");
    x += 86;

    if (ed->hasProject) {
        for (int i = 0; i < TAB_COUNT; i++) {
            Rectangle t = { x, y, 72, h };
            if (ui_button_ex(t, TAB_NAMES[i], ed->tab == (EditorTab)i, true)) ed->tab = (EditorTab)i;
            x += 75;
        }
        Rectangle info = { x + 12, 0, sw - x - 20, TOPBAR_H };
        ui_label(info, ed->project.root, theme.dim, 2);
    }
}

static void draw_statusbar(Editor *ed)
{
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    Rectangle r = { 0, (float)(sh - STATUSBAR_H), (float)sw, STATUSBAR_H };
    DrawRectangleRec(r, theme.panel);
    DrawLine(0, sh - STATUSBAR_H, sw, sh - STATUSBAR_H, theme.border);
    float a;
    const char *s = ui_status_text(&a);
    if (a > 0) ui_label((Rectangle){ 10, r.y, sw * 0.6f, r.height }, s, Fade(theme.text, a), 0);

    char right[160] = "";
    EdMap *m = editor_current_map(ed);
    if (ed->tab == TAB_MAPS && m) {
        if (ed->hoverX >= 0) snprintf(right, sizeof right, "%s  %dx%d   tile %d,%d   zoom %.0f%%", m->id, m->w, m->h, ed->hoverX, ed->hoverY, ed->cam.zoom * 100);
        else snprintf(right, sizeof right, "%s  %dx%d   zoom %.0f%%", m->id, m->w, m->h, ed->cam.zoom * 100);
    }
    ui_label((Rectangle){ sw * 0.5f, r.y, sw * 0.5f - 10, r.height }, right, theme.dim, 2);
}

static void draw_welcome(Editor *ed, Rectangle r)
{
    float w = 460, h = 420;
    Rectangle box = { r.x + (r.width - w) / 2, r.y + (r.height - h) / 2, w, h };
    Rectangle in = ui_window(box, "Lanternloom Editor");
    float y = in.y;
    ui_label((Rectangle){ in.x, y, in.width, 24 }, "Create a new game project or open an existing one.", theme.dim, 0);
    y += 34;
    if (ui_button((Rectangle){ in.x, y, in.width, 32 }, "New Project...")) { ed->dialog = DLG_NEW_PROJECT; ed->dlgError[0] = '\0'; }
    y += 38;
    if (ui_button((Rectangle){ in.x, y, in.width, 32 }, "Open Project...")) { ed->dialog = DLG_OPEN_PROJECT; ed->dlgError[0] = '\0'; }
    y += 38;
    if (ui_button((Rectangle){ in.x, y, in.width, 32 }, "Open the bundled sample (Greenvale)")) open_sample(ed);
    y += 48;
    ui_heading((Rectangle){ in.x, y, in.width, 20 }, "Recent projects");
    y += 24;
    const char *items[MAX_RECENT];
    for (int i = 0; i < ed->recentCount; i++) items[i] = ed->recent[i];
    bool activated = false;
    ui_list((Rectangle){ in.x, y, in.width, in.y + in.height - y }, items, ed->recentCount, &ed->recentSel, &ed->recentScroll, &activated);
    if (activated && ed->recentSel >= 0 && ed->recentSel < ed->recentCount) {
        char root[512];
        str_copy(root, ed->recent[ed->recentSel], sizeof root);
        editor_request_open(ed, root);
    }
    ui_label((Rectangle){ r.x, box.y + box.height + 10, r.width, 20 }, "Tip: drag a project folder onto this window to open it.", theme.dim, 1);
}

static void handle_drops(Editor *ed)
{
    if (!IsFileDropped()) return;
    FilePathList files = LoadDroppedFiles();
    for (unsigned i = 0; i < files.count; i++) {
        const char *path = files.paths[i];
        char maps[600];
        snprintf(maps, sizeof maps, "%s/maps", path);
        if (DirectoryExists(path) && DirectoryExists(maps)) {
            editor_request_open(ed, path);
            break;
        }
        if (ed->hasProject && IsFileExtension(path, ".ogg;.mp3;.wav;.qoa")) {
            char err[256], name[128];
            bool music = !(ed->tab == TAB_AUDIO && ed->audioShowSounds);
            if (project_import_audio(&ed->project, path, music, name, sizeof name, err, sizeof err)) {
                ed->tab = TAB_AUDIO;
                ed->audioShowSounds = !music;
                ui_status("Imported %s into audio/%s/", name, music ? "music" : "sfx");
            } else ui_status("%s", err);
            continue;
        }
        if (!ed->hasProject || !IsFileExtension(path, ".png")) {
            ui_status("Drop a project folder to open it, or a .png on the Sprites/Tilesets tab to import it.");
            continue;
        }
        char err[256], name[128];
        const char *sub = ed->tab == TAB_TILESETS ? "tilesets" : (ed->tab == TAB_SPRITES && ed->spritesShowFaces) ? "sprites/faces" : "sprites";
        if (project_import_png(&ed->project, path, sub, name, sizeof name, err, sizeof err)) {
            ui_status("Imported %s into %s/", name, sub);
            if (ed->tab == TAB_TILESETS) {
                /* offer to create a tileset from it */
                ed->dialog = DLG_NEW_TILESET;
                str_copy(ed->dlgName, GetFileNameWithoutExt(path), sizeof ed->dlgName);
                str_copy(ed->dlgPath, name, sizeof ed->dlgPath);
                ed->dlgW = TILE_SIZE;
                ed->dlgError[0] = '\0';
            } else if (ed->tab == TAB_SPRITES && ed->spritesShowFaces) {
                for (int s = 0; s < ed->project.faceCount; s++)
                    if (!strcmp(ed->project.faces[s], GetFileNameWithoutExt(path))) ed->spriteSel = s;
            } else {
                ed->tab = TAB_SPRITES;
                ed->spritesShowFaces = false;
                for (int s = 0; s < ed->project.spriteCount; s++)
                    if (!strcmp(ed->project.sprites[s], GetFileNameWithoutExt(path))) ed->spriteSel = s;
            }
        } else {
            ui_status("%s", err);
        }
    }
    UnloadDroppedFiles(files);
}

static void handle_shortcuts(Editor *ed)
{
    if (ed->dialog != DLG_NONE) return;
    bool cmd = ui_cmd_down();
    if (cmd && IsKeyPressed(KEY_S)) editor_save(ed);
    if (cmd && IsKeyPressed(KEY_N)) { ed->dialog = DLG_NEW_PROJECT; ed->dlgError[0] = '\0'; }
    if (cmd && IsKeyPressed(KEY_O)) { ed->dialog = DLG_OPEN_PROJECT; ed->dlgError[0] = '\0'; }
    if (cmd && IsKeyPressed(KEY_E)) open_export_dialog(ed);
    if (IsKeyPressed(KEY_F5)) editor_playtest(ed, NULL, -1, -1);
    if (ed->hasProject && ed->tab == TAB_MAPS && !ui_text_focused()) map_shortcuts(ed);
}

static void frame(Editor *ed)
{
    preview_update();
    ui_begin();
    handle_drops(ed);
    handle_shortcuts(ed);

    ClearBackground(theme.bg);
    bool modal = ed->dialog != DLG_NONE;
    ui_set_input(!modal);

    Rectangle content = { 0, TOPBAR_H, (float)GetScreenWidth(), (float)(GetScreenHeight() - TOPBAR_H - STATUSBAR_H) };
    if (!ed->hasProject) draw_welcome(ed, content);
    else switch (ed->tab) {
        case TAB_MAPS:     panel_maps(ed, content); break;
        case TAB_TILESETS: panel_tilesets(ed, content); break;
        case TAB_ITEMS:    panel_items(ed, content); break;
        case TAB_SPRITES:  panel_sprites(ed, content); break;
        case TAB_STATUS:   panel_status(ed, content); break;
        case TAB_QUESTS:   panel_quests(ed, content); break;
        case TAB_AUDIO:    panel_audio(ed, content); break;
        case TAB_GAME:     panel_game(ed, content); break;
        default: break;
    }
    draw_topbar(ed);
    draw_statusbar(ed);

    ui_set_input(true);
    if (modal) {
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), (Color){ 0, 0, 0, 120 });
        dialogs_draw(ed);
    }
    ui_end();
}

/* ------------------------------------------------------------------ */
/* main                                                               */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    /* Usage: lanternloom-editor [project-dir] [--shot out.png [--tab maps|tilesets|items|sprites|game] [--map ID]
     *                                   [--tool events] [--event NAME (select; with --shot alone: open editor)]]
     *        lanternloom-editor project-dir --export macos,windows,linux-x64,linux-arm64|all [--out DIR] [--archive] [--loose]
     *            (no window: exports the project and exits; status 1 if any platform failed) */
    const char *projectArg = NULL, *shotPath = NULL, *tabArg = NULL, *eventArg = NULL, *mapArg = NULL, *toolArg = NULL, *meterArg = NULL;
    int menuX = -1, menuY = -1, warpX = -1, warpY = -1;
    const char *editTplArg = NULL, *exportArg = NULL, *outArg = NULL;
    bool archiveArg = false, exportDlgArg = false, looseArg = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shotPath = argv[++i];
        else if (!strcmp(argv[i], "--tab") && i + 1 < argc) tabArg = argv[++i];
        else if (!strcmp(argv[i], "--event") && i + 1 < argc) eventArg = argv[++i];
        else if (!strcmp(argv[i], "--map") && i + 1 < argc) mapArg = argv[++i];
        else if (!strcmp(argv[i], "--tool") && i + 1 < argc) toolArg = argv[++i];
        else if (!strcmp(argv[i], "--faces")) ED.spritesShowFaces = true;
        else if (!strcmp(argv[i], "--meter") && i + 1 < argc) meterArg = argv[++i];
        else if (!strcmp(argv[i], "--edit-template") && i + 1 < argc) editTplArg = argv[++i];
        else if (!strcmp(argv[i], "--menu") && i + 2 < argc) { menuX = atoi(argv[++i]); menuY = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--warp") && i + 2 < argc) { warpX = atoi(argv[++i]); warpY = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--export") && i + 1 < argc) exportArg = argv[++i];
        else if (!strcmp(argv[i], "--out") && i + 1 < argc) outArg = argv[++i];
        else if (!strcmp(argv[i], "--archive")) archiveArg = true;
        else if (!strcmp(argv[i], "--loose")) looseArg = true;
        else if (!strcmp(argv[i], "--export-dialog")) exportDlgArg = true;   /* with --shot */
        else if (!strncmp(argv[i], "-psn_", 5)) continue;   /* old macOS Finder launch argument */
        else projectArg = argv[i];
    }
    if (exportArg) return export_cli(projectArg, exportArg, outArg, archiveArg, looseArg);

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI);
    InitWindow(1360, 860, "Lanternloom Editor");
    SetWindowMinSize(1000, 640);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    ui_init();
    if (!shotPath) InitAudioDevice();   /* for previews on the Audio tab */

    Editor *ed = &ED;
    ed->mapSel = ed->tilesetSel = ed->itemSel = ed->eventSel = -1;
    ed->layerVisible[0] = ed->layerVisible[1] = ed->layerVisible[2] = true;
    ed->showGrid = true;
    ed->tsZoom = 3;
    ed->camForMap = -1;
    ed->recentSel = -1;
    ed->treeDragFrom = -1;
    ed->cursorX = ed->cursorY = -1;
    ed->eventTemplate = -1;
    ed->shotMode = shotPath != NULL;
    recent_load(ed);
    if (projectArg) editor_open_project(ed, projectArg);

    if (tabArg) {
        char want[32];
        str_copy(want, TextToLower(tabArg), sizeof want); /* TextToLower reuses one static buffer */
        for (int i = 0; i < TAB_COUNT; i++)
            if (!strcmp(want, TextToLower(TAB_NAMES[i]))) ed->tab = (EditorTab)i;
    }
    if (mapArg && ed->hasProject) {
        int m = project_find_map(&ed->project, mapArg);
        if (m >= 0) ed->mapSel = m;
    }

    int frameNo = 0;
    while (!ed->quit) {
        if (WindowShouldClose()) {
            if (ed->hasProject && project_dirty(&ed->project)) { ed->dialog = DLG_UNSAVED; ed->quitAfterUnsaved = true; }
            else break;
        }
        if (shotPath && frameNo == 3 && editTplArg && ed->hasProject)
            for (int i = 0; i < ed->project.templateCount; i++)
                if (!strcmp(ed->project.templates[i].name, editTplArg)) open_template_editor(ed, i);
        if (shotPath && frameNo == 3 && exportDlgArg) open_export_dialog(ed);
        if (shotPath && frameNo == 3 && menuX >= 0 && ed->hasProject) map_debug_open_menu(ed, menuX, menuY);
        if (shotPath && frameNo == 3 && warpX >= 0 && ed->hasProject) open_warp_dialog(ed, warpX, warpY, false);
        if (shotPath && frameNo == 2 && meterArg && ed->hasProject)
            for (int i = 0; i < ed->project.status.meterCount; i++)
                if (!strcmp(ed->project.status.meters[i].id, meterArg)) {
                    ed->statusMeter = i;
                    for (int pg = 0; pg < ed->project.status.pageCount; pg++)
                        if (!strcmp(ed->project.status.pages[pg].id, ed->project.status.meters[i].page)) ed->statusPage = pg;
                }
        if (shotPath && frameNo == 2 && toolArg && !strcmp(toolArg, "events")) ed->tool = TOOL_EVENTS;
        if (shotPath && frameNo == 2 && eventArg && ed->hasProject) {
            EdMap *m = editor_current_map(ed);
            for (int i = 0; m && i < m->eventCount; i++)
                if (!strcmp(m->events[i].name, eventArg)) {
                    ed->eventSel = i;
                    if (!toolArg) open_event_dialog(ed, i, false);
                }
        }
        BeginDrawing();
        frame(ed);
        /* --shot: read back the real framebuffer (physical pixels, so high-DPI is exercised) */
        bool done = shotPath && ++frameNo == 20;
        if (done) {
            rlDrawRenderBatchActive(); /* flush queued draws before reading pixels */
            Image im = LoadImageFromScreen();
            ExportImage(im, shotPath);
            UnloadImage(im);
        }
        EndDrawing();
        if (done) break;
    }

    preview_stop();
    if (IsAudioDeviceReady()) CloseAudioDevice();
    project_close(&ed->project);
    te_free(&ed->eventScript);
    te_free(&ed->itemScript);
    te_free(&ed->mapScript);
    assets_unload_all();
    ui_shutdown();
    CloseWindow();
    return 0;
}
