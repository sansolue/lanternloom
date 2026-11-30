#ifndef EDITOR_H
#define EDITOR_H

#include "edmodel.h"
#include "eui.h"
#include "textedit.h"
#include "export.h"

#define TOPBAR_H    40
#define STATUSBAR_H 24
#define MAX_RECENT  8
#define MAX_PROBLEMS 32

typedef enum { TAB_MAPS, TAB_TILESETS, TAB_ITEMS, TAB_SPRITES, TAB_AUDIO, TAB_STATUS, TAB_QUESTS, TAB_GAME, TAB_COUNT } EditorTab;

typedef enum {
    TOOL_PENCIL, TOOL_RECT, TOOL_FILL, TOOL_ERASE, TOOL_PICK, TOOL_EVENTS, TOOL_START, TOOL_COUNT
} MapTool;

typedef enum {
    DLG_NONE, DLG_NEW_PROJECT, DLG_OPEN_PROJECT, DLG_NEW_MAP, DLG_NEW_TILESET, DLG_NEW_ITEM,
    DLG_CONFIRM, DLG_EVENT, DLG_UNSAVED, DLG_MAP_SCRIPT, DLG_RENAME_MAP, DLG_WARP,
    DLG_TEMPLATES, DLG_SAVE_TEMPLATE, DLG_EXPORT,
} DialogKind;

typedef enum {
    CONFIRM_DELETE_MAP, CONFIRM_DELETE_TILESET, CONFIRM_DELETE_ITEM, CONFIRM_REMOVE_TILEDEF,
    CONFIRM_DELETE_PAGE, CONFIRM_DELETE_METER,
} ConfirmKind;

/* Script validation results */
typedef struct {
    int line;           /* 1-based, 0 = not tied to a line */
    char text[160];
} Problem;

typedef struct {
    Problem items[MAX_PROBLEMS];
    int count;
} Problems;

typedef struct Editor {
    EdProject project;
    bool hasProject;
    EditorTab tab;
    bool quit;
    bool shotMode;

    /* --- maps tab --- */
    int mapSel;
    int layer;                    /* MapLayer being painted */
    bool layerVisible[LAYER_COUNT];
    bool dimOtherLayers;
    bool showGrid;
    MapTool tool;
    char brush;
    Camera2D cam;
    int camForMap;                /* map index the camera was fitted to */
    bool painting;
    int lastPaintX, lastPaintY;
    bool rectActive;
    int rectX0, rectY0;
    bool panning;
    int eventSel;
    bool draggingEvent;
    int hoverX, hoverY;           /* tile under the mouse, -1 if outside */
    float mapListScroll, paletteScroll, eventListScroll;
    float zoomAccum;              /* fractional Cmd+scroll input (trackpads) */
    int cursorX, cursorY;         /* tile last clicked with the Events tool (-1 = none) */
    int ctxX, ctxY, ctxEvent;     /* right-click menu: tile and event under it */
    int ctxActions[16];
    int treeDragFrom;             /* map being dragged in the tree, -1 if none */
    bool treeDragging;
    Vector2 treePressPos;
    int resizeW, resizeH;
    int lastSizeMap;

    /* --- event dialog --- */
    EdEvent eventEdit;
    int eventEditIndex;
    TextEdit eventScript;
    Problems eventProblems;
    bool eventNew;                /* created by double-clicking empty ground */
    int eventTemplate;            /* >= 0: the dialog is editing this template, not a map event */
    char eventError[96];

    /* --- warp destination picker --- */
    int warpMap;                  /* target map index */
    int warpX, warpY, warpDir;
    int warpSrcX, warpSrcY;       /* where a new warp event goes */
    bool warpForScript;           /* true: insert a warp line into the open event's script */

    /* --- templates dialogs --- */
    int tplSel;
    float tplScroll;
    int tplX, tplY;               /* tile to place on, from the right-click menu */
    int tplFromEvent;             /* event being saved as a template */

    /* --- map script dialog (onenter / onleave) --- */
    bool mapScriptLeave;          /* false = on enter, true = on leave */
    TextEdit mapScript;
    Problems mapScriptProblems;

    /* --- tilesets tab --- */
    int tilesetSel;
    int tileSel;                  /* tile index in the image */
    char defSel;                  /* selected definition character */
    float tsZoom;
    Vector2 tsScroll;
    float tsZoomAccum;
    char newCharBuf[4];
    float tsListScroll, defListScroll;

    /* --- items tab --- */
    int itemSel;
    int itemScriptFor;            /* item index loaded into itemScript */
    TextEdit itemScript;
    Problems itemProblems;
    float itemListScroll;

    /* --- sprites tab --- */
    int spriteSel;
    bool spritesShowFaces;        /* Sprites tab: showing sprites/faces/ instead of sprites/ */
    float spriteListScroll;
    char importPath[512];

    /* --- status tab --- */
    int statusPage;               /* page index; == pageCount means "(no page)" */
    int statusMeter;              /* meter index in the db, -1 = none */
    float statusPageScroll, statusMeterScroll;

    /* --- audio tab --- */
    bool audioShowSounds;         /* false = music list, true = sound effects */
    int audioSel;
    float audioListScroll;
    char audioImportPath[512];

    /* --- quests tab --- */
    int questSel;
    float questListScroll, questStageScroll;

    /* --- export dialog --- */
    bool exportSel[EXPORT_PLATFORM_COUNT];
    bool exportOk[EXPORT_PLATFORM_COUNT];
    char exportResult[EXPORT_PLATFORM_COUNT][700];
    char exportDir[512];
    bool exportArchive;
    bool exportLoose;             /* false (default): pack data into game.pak */
    int exportPending;            /* frames until the export runs (lets "Exporting..." draw) */

    /* --- dialogs --- */
    DialogKind dialog;
    char dlgName[128];
    char dlgPath[512];
    int dlgW, dlgH, dlgSel, dlgSel2;
    char dlgError[256];
    ConfirmKind confirmKind;
    int confirmIndex;
    char confirmMsg[256];
    bool quitAfterUnsaved;
    char pendingOpen[512];        /* project to open once unsaved changes are handled */
    float recentScroll;
    int recentSel;

    char recent[MAX_RECENT][512];
    int recentCount;
} Editor;

/* edmain.c */
void editor_open_project(Editor *ed, const char *root);
/* Opens a project, asking about unsaved changes first. */
void editor_request_open(Editor *ed, const char *root);
void editor_save(Editor *ed);
void editor_playtest(Editor *ed, const char *map, int x, int y);
void editor_confirm(Editor *ed, ConfirmKind kind, int index, const char *fmt, ...);
EdMap *editor_current_map(Editor *ed);
Tileset *editor_tileset_for(Editor *ed, const char *name);

/* BeginMode2D that keeps high-DPI scaling (raylib's BeginMode2D drops it on Retina displays). */
void ed_begin_mode2d(Camera2D cam);

/* shared drawing (edmain.c) */
void ed_draw_tile(const Tileset *ts, char c, Rectangle dst, float time);   /* palette preview */
void default_location(char *out, int size);   /* ~/AdventureProjects: where new projects go */
/* A map cell, with autotiles joined to their neighbors. */
void ed_draw_map_tile(const Tileset *ts, const EdMap *m, int layer, int x, int y, Rectangle dst, float time, Color tint);
void ed_draw_tile_index(const Tileset *ts, int index, Rectangle dst);
void ed_draw_sprite_preview(const char *sprite, SpriteKind kind, Direction dir, int frame, Rectangle dst);
void ed_draw_event(const EdEvent *e, float x, float y, float tile, bool selected);

/* zoom helpers (edmain.c): fixed levels keep pixel art crisp */
/* Filters candidate levels to those that map each image pixel to a whole number of
 * physical pixels on this display (so 1.5x is allowed on Retina, not on 1x screens). */
int zoom_levels(const float *candidates, int n, float *out);
float zoom_next(float z, int dir, const float *levels, int count);  /* dir +1 / -1 */
float zoom_fit(float fit, const float *levels, int count);          /* largest level <= fit */
/* Wheel input for a canvas under the mouse: Cmd/Ctrl+scroll returns zoom steps (+in / -out),
 * plain scroll is returned in *pan (pixels). Small trackpad deltas accumulate in *accum. */
int zoom_wheel_input(float *accum, Vector2 *pan);
/* Keyboard zoom: +/- (or Cmd/Ctrl +/-) step, 0 fits. Returns +1/-1 step, 2 = fit, 0 = none. */
int zoom_key_input(void);
/* Small "- 100% + Fit" toolbar; returns the same codes as zoom_key_input. */
int zoom_toolbar(Rectangle r, float zoom);

/* validation (edvalidate.c) */
void validate_script(const EdProject *p, const char *text, Problems *out);
void validate_event(const EdProject *p, const EdEvent *e, Problems *out);
void draw_problems(Rectangle r, const Problems *pr);

/* panels */
void panel_maps(Editor *ed, Rectangle r);
void panel_tilesets(Editor *ed, Rectangle r);
void panel_items(Editor *ed, Rectangle r);
void panel_sprites(Editor *ed, Rectangle r);
void panel_game(Editor *ed, Rectangle r);
void panel_status(Editor *ed, Rectangle r);
void panel_quests(Editor *ed, Rectangle r);
void panel_audio(Editor *ed, Rectangle r);
/* Audio preview (panel_audio.c): plays a track or sound from the project. */
void preview_play(const char *name, bool music);
void preview_stop(void);
void preview_update(void);
bool preview_is_playing(const char *name, bool music);
void map_shortcuts(Editor *ed);
void map_debug_open_menu(Editor *ed, int tx, int ty);

/* dialogs (eddialogs.c) */
void dialogs_draw(Editor *ed);
void open_event_dialog(Editor *ed, int index, bool isNew);
void open_map_script_dialog(Editor *ed, bool leave);
/* Warp destination picker. forScript: insert into the event being edited; otherwise create a
 * warp event at (srcX, srcY) on the current map. */
void open_warp_dialog(Editor *ed, int srcX, int srcY, bool forScript);
void open_templates_dialog(Editor *ed, int x, int y);
void open_template_editor(Editor *ed, int index);
void open_save_template_dialog(Editor *ed, int eventIndex);
void create_from_template(Editor *ed, EdMap *m, int tpl, int x, int y);
void recent_load(Editor *ed);
/* export.c */
void open_export_dialog(Editor *ed);
void export_dialog(Editor *ed);
void recent_add(Editor *ed, const char *root);

#endif
