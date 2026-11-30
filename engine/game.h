#ifndef GAME_H
#define GAME_H

#include "core.h"
#include "config.h"
#include "map.h"
#include "script.h"
#include "dialogue.h"
#include "items.h"
#include "menu.h"
#include "state.h"

typedef struct {
    Mover mv;
    RouteRunner forced;  /* scripted `move player ...` */
    bool stepFromInput;  /* only player-driven steps fire touch events */
} Player;

typedef enum { FADE_NONE, FADE_OUT, FADE_IN } FadeState;
typedef enum { MODE_TITLE, MODE_PLAYING } GameMode;

/* What happens once the screen has faded to black. */
typedef enum { WARP_MAP, WARP_NEW_GAME, WARP_TITLE } WarpKind;

typedef struct {
    bool pending;
    bool leaveHandled;   /* the current map's onleave script has had its turn */
    WarpKind kind;
    char map[MAX_IDENT];
    int x, y;
    Direction dir;
} Warp;

typedef struct Game {
    GameMode mode;
    GameConfig config;
    TitleMenu titleMenu;
    Map map;
    Player player;
    Dialogue dialogue;
    ScriptRunner script;
    Event *scriptQueue[MAX_EVENTS + 2];  /* scripts waiting to run after the current one */
    int queueCount;
    Flags flags;
    Vars vars;
    Inventory inventory;
    ItemDb items;
    ChoiceMenu choice;
    InventoryMenu inventoryMenu;
    Notifications notes;
    StatusDb status;
    StatusMenu statusMenu;
    QuestDb quests;
    JournalMenu journal;
    OptionsMenu options;
    float musicVol, sfxVol;
    PauseMenu pause;
    float playTime;
    bool quit;
    Warp warp;
    FadeState fade;
    float fadeAlpha;
    float bannerTimer;
    float time;
} Game;

/* Loads config and item data. Follow with game_show_title() or game_start_new(). */
/* Event script runner (script.c) */
void script_start(Game *g, Event *ev);
void script_update(Game *g, float dt);

bool game_init(Game *g);
void game_show_title(Game *g);
/* Starts a fresh game on `map` (NULL = config start map). */
bool game_start_new(Game *g, const char *map);
/* Moves the player to a tile (used by the editor's "playtest from here"). */
void game_place_player(Game *g, int x, int y);
void game_update(Game *g, float dt);
void game_draw(Game *g);
void game_shutdown(Game *g);

bool game_event_present(const Game *g, const Event *e);
Event *game_event_at(Game *g, int x, int y);
/* Evaluates any condition, including ones that look at the world (facing). */
bool game_condition(Game *g, const Condition *c);
/* Can `self` (NULL = the player) step onto (x, y)? */
bool game_can_enter(Game *g, const Event *self, int x, int y);
/* Resolves "self", "player" or an event name to its mover and scripted route runner. */
bool game_find_actor(Game *g, Event *self, const char *name, Mover **mv, RouteRunner **run);
bool game_moves_pending(const Game *g);

/* movement.c */
void game_update_player_route(Game *g, float dt);
void game_update_events(Game *g, float dt, bool paused);
void game_request_warp(Game *g, const char *map, int x, int y, Direction dir);

#endif
