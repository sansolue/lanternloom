/* Editor-side project model. Mirrors the engine's text formats, but keeps event and
 * item scripts as raw text so they round-trip exactly as the author wrote them. */
#ifndef EDMODEL_H
#define EDMODEL_H

#include "config.h"
#include "status.h"
#include "quests.h"
#include "mapformat.h"
#include "script.h"
#include "tileset.h"

#define MAX_PROJECT_MAPS     128
#define MAX_PROJECT_TILESETS 32
#define MAX_PROJECT_ITEMS    128
#define MAX_PROJECT_SPRITES  256
#define MAP_UNDO_LEVELS      64
#define MAX_TEMPLATES        32

typedef struct {
    char name[MAX_IDENT];
    int x, y;
    SpriteKind spriteKind;
    char sprite[MAX_IDENT];
    Direction facing;
    TriggerType trigger;
    bool passable;
    MoveType moveType;
    int wanderRadius;
    float speed;
    char route[MAX_TEXT];
    char hideIf[MAX_TEXT];
    char showIf[MAX_TEXT];
    char *script;            /* heap; lines separated by '\n', without the block's base indent */
} EdEvent;

typedef struct {
    char id[MAX_IDENT];      /* file name without .map */
    char savedId[MAX_IDENT]; /* id of the file on disk ("" = never saved); differs after a rename */
    char title[MAX_IDENT];
    char tileset[MAX_IDENT];
    char parent[MAX_IDENT];  /* map this one sits under in the tree ("" = top level) */
    char music[MAX_IDENT];   /* "" = keep playing, "-" = silence, else a track */
    bool collapsed;          /* tree UI state (not saved) */
    bool hasStart;
    int startX, startY;
    Direction startDir;
    int w, h;
    char *layers[LAYER_COUNT];   /* w*h; '\0' = empty */
    EdEvent events[MAX_EVENTS];
    int eventCount;
    char *onEnter;           /* heap script text or NULL */
    char *onLeave;
    bool dirty;

    /* undo/redo: serialized snapshots */
    char *undo[MAP_UNDO_LEVELS];
    int undoCount, undoPos;
} EdMap;

typedef struct {
    char id[MAX_IDENT];
    char name[MAX_IDENT];
    char desc[MAX_TEXT];
    int icon;
    char *use;               /* heap script text, NULL = not usable */
} EdItem;

typedef struct {
    char root[512];
    GameConfig config;
    bool configDirty;

    EdMap *maps[MAX_PROJECT_MAPS];
    int mapCount;

    Tileset tilesets[MAX_PROJECT_TILESETS];
    bool tilesetDirty[MAX_PROJECT_TILESETS];
    int tilesetCount;

    EdItem items[MAX_PROJECT_ITEMS];
    int itemCount;
    bool itemsDirty;

    char sprites[MAX_PROJECT_SPRITES][MAX_IDENT];   /* sprites/<name>.png */
    int spriteCount;
    char faces[MAX_PROJECT_SPRITES][MAX_IDENT];     /* sprites/faces/<name>.png (dialogue portraits) */
    int faceCount;
    char music[MAX_PROJECT_SPRITES][MAX_IDENT];     /* audio/music/<name>.(ogg|mp3|wav|qoa) */
    int musicCount;
    char sounds[MAX_PROJECT_SPRITES][MAX_IDENT];    /* audio/sfx/<name>.* */
    int soundCount;

    StatusDb status;                                /* data/status.txt: pages & meters */
    bool statusDirty;
    QuestDb quests;                                 /* data/quests.txt */
    bool questsDirty;

    /* data/templates.txt: event templates for the map's right-click "New ..." menu */
    EdEvent templates[MAX_TEMPLATES];
    int templateCount;
    bool templatesDirty;
} EdProject;

/* --- maps (edmap.c) --- */
void edmap_init(EdMap *m, const char *id, int w, int h, const char *tileset, char fill);
bool edmap_parse(EdMap *m, const char *id, const char *text);
char *edmap_serialize(const EdMap *m);     /* malloc'd */
bool edmap_save(EdMap *m);
void edmap_free(EdMap *m);
void edmap_resize(EdMap *m, int w, int h, char fill);
/* Replaces a map script (empty text removes it). */
void edmap_set_script(char **slot, const char *text);
char edmap_get(const EdMap *m, int layer, int x, int y);
void edmap_set(EdMap *m, int layer, int x, int y, char c);
int edmap_event_at(const EdMap *m, int x, int y);   /* -1 if none */
int edmap_add_event(EdMap *m, const char *name, int x, int y);
void edmap_remove_event(EdMap *m, int index);
void edevent_set_script(EdEvent *e, const char *text);
/* Event as map-file text (`event Name x y ... end`), malloc'd. Used for the clipboard. */
char *edevent_to_text(const EdEvent *e);
/* Adds the events found in map-file text, the first one at (x, y) (or the nearest free tile),
 * keeping the others' relative positions and making names unique. Returns the index of the
 * first pasted event or -1; *pasted gets the count. Call edmap_checkpoint() first. */
int edmap_paste_text(EdMap *m, const char *text, int x, int y, int *pasted);
int edmap_count_events_in_text(const char *text);  /* 0 if the text holds no events */
void edevent_copy(EdEvent *dst, const EdEvent *src);   /* deep copy (dst script freed first) */
void edevent_free(EdEvent *e);
/* Undo: call edmap_checkpoint() BEFORE a change. */
void edmap_checkpoint(EdMap *m);
bool edmap_undo(EdMap *m);
bool edmap_redo(EdMap *m);

/* --- project (edproject.c) --- */
typedef enum { TEMPLATE_EMPTY, TEMPLATE_SAMPLE } ProjectTemplate;

bool project_open(EdProject *p, const char *root, char *err, int errSize);
void project_close(EdProject *p);
/* Saves everything that changed. Returns the number of files written, or -1 on error. */
int project_save(EdProject *p, char *err, int errSize);
bool project_dirty(const EdProject *p);
bool project_create(const char *root, const char *title, ProjectTemplate tmpl, char *err, int errSize);
/* The bundled sample game: sample/ next to the editor (or in the macOS bundle's Resources/)
 * in a packaged release, otherwise the source tree's assets/. */
const char *project_sample_dir(void);
/* True when running from a packaged release (a sample/ folder ships next to the editor). */
bool editor_is_packaged(void);
void project_scan_sprites(EdProject *p);

int project_find_map(const EdProject *p, const char *id);
int project_find_tileset(const EdProject *p, const char *name);
int project_add_map(EdProject *p, const char *id, int w, int h, const char *tileset, const char *parent, char *err, int errSize);
/* Map tree. A map whose parent is missing (or would form a loop) is treated as top level. */
int project_map_parent(const EdProject *p, int index);            /* parent's index or -1 */
bool project_is_ancestor(const EdProject *p, int ancestor, int index);  /* ancestor == index counts */
bool project_set_parent(EdProject *p, int index, int parentIndex, char *err, int errSize); /* -1 = top level */
/* Depth-first tree order; skips children of collapsed maps unless showAll. Returns the row count.
 * hasKids (optional, indexed by map) says which maps have children. */
int project_map_tree(const EdProject *p, bool showAll, int *order, int *depth, bool *hasKids);
bool project_map_has_children(const EdProject *p, int index);
bool project_delete_map(EdProject *p, int index, char *err, int errSize);
/* Renames a map and updates every reference to it: warp commands and `leaving` conditions in
 * all event, map and item scripts, and the game's start/title map. Files on disk (including
 * save files) follow on the next project_save(). Returns the map's new index, or -1 on error. */
int project_rename_map(EdProject *p, int index, const char *newId, char *err, int errSize);
/* Counts what project_rename_map would update: references in scripts, and settings. */
void project_count_map_refs(const EdProject *p, const char *id, int *scriptRefs, int *places, int *settings);
int project_add_tileset(EdProject *p, const char *name, const char *imageFile, int tileSize, char *err, int errSize);
bool project_delete_tileset(EdProject *p, int index, char *err, int errSize);
int project_add_item(EdProject *p, const char *id);
void project_delete_item(EdProject *p, int index);
/* Copies an external PNG into <project>/<subdir>/ (keeps its file name). */
bool project_import_png(EdProject *p, const char *srcPath, const char *subdir, char *outName, int outSize, char *err, int errSize);
/* Copies an audio file (.ogg .mp3 .wav .qoa) into audio/music or audio/sfx. */
bool project_import_audio(EdProject *p, const char *srcPath, bool music, char *outName, int outSize, char *err, int errSize);
void project_scan_audio(EdProject *p);

/* Event templates. A template is an event block; its name labels the menu entry and is the
 * base for new events' names. "$NAME" in its script becomes the new event's name. */
int project_add_template(EdProject *p, const EdEvent *e, const char *name);   /* -1 if full */
void project_delete_template(EdProject *p, int index);
/* Missing art for a template ("" if fine), e.g. "sprite chest". */
const char *project_template_missing(const EdProject *p, int index);
/* Adds an event from a template at (x, y). Returns its index or -1. Call edmap_checkpoint() first. */
int edmap_add_from_template(EdMap *m, const EdEvent *tpl, int x, int y);

/* Identifier helper: keeps [A-Za-z0-9_], turns spaces into '_'. */
void sanitize_ident(char *s);
bool copy_file(const char *src, const char *dst);

#endif
