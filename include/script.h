#ifndef SCRIPT_H
#define SCRIPT_H

#include "engine.h"
#include "actor.h"
#include "state.h"

#define MAX_CMDS    64
#define MAX_CHOICES 6  /* options per choice block (matches MAX_OPTIONS) */

typedef enum {
    CMD_SAY,     /* say <text>             show a message box               */
    CMD_NAME,    /* name <text> | name -   set / clear the speaker name     */
    CMD_SET,     /* set <flag>                                              */
    CMD_CLEAR,   /* clear <flag>                                            */
    CMD_IF,      /* if <condition>                                          */
    CMD_IFNOT,   /* ifnot <condition>                                       */
    CMD_ELSE,
    CMD_ENDIF,
    CMD_WARP,    /* warp <map> <x> <y> [dir]  (ends the script)             */
    CMD_WAIT,    /* wait <seconds>                                          */
    CMD_MOVE,    /* move <target> <route>        waits until the route ends */
    CMD_MOVE_NOWAIT, /* move_nowait <target> <route>                        */
    CMD_WAITMOVES,   /* waitmoves: until every scripted move has finished   */
    CMD_VAR,     /* var <name> = | += | -= <n>                              */
    CMD_GIVE,    /* give <item> [n]                                         */
    CMD_TAKE,    /* take <item> [n]                                         */
    CMD_CHOICE,  /* choice [cancel]                                         */
    CMD_OPTION,  /* option <label>                                          */
    CMD_ENDCHOICE,
    CMD_STAY,    /* stay: cancel the warp that triggered the map's onleave script */
    CMD_PORTRAIT,/* portrait <character> [expression] | portrait -                  */
    CMD_NOTIFY,  /* notify <text>: popup at the top-right, script keeps going   */
    CMD_QUEST,   /* quest start|stage|done <id> [stage] [quiet]                  */
    CMD_MUSIC,   /* music <track> [fade] | music stop [fade]                     */
    CMD_SOUND,   /* sound <name>                                                 */
} CommandType;

typedef struct {
    CommandType type;
    char text[MAX_TEXT];   /* message text, flag name, map id, or route */
    char target[MAX_IDENT]; /* move target, var name, or item id */
    Condition cond;        /* if / ifnot */
    char varOp;            /* var: '=', '+', '-' */
    int value;             /* var operand, give/take count */
    int options[MAX_CHOICES]; /* choice: command index of each option */
    int optionCount;
    bool cancellable;      /* choice: X/Esc picks the last option */
    int x, y;
    Direction dir;
    float seconds;
    int jump;              /* branch target: if/ifnot/else -> past branch, option -> endchoice */
} Command;

typedef enum { MOVE_FIXED, MOVE_WANDER, MOVE_ROUTE } MoveType;

typedef enum { TRIGGER_ACTION, TRIGGER_TOUCH, TRIGGER_AUTO } TriggerType;
typedef enum {
    SPRITE_NONE,       /* invisible */
    SPRITE_CHARACTER,  /* 3x4 walk sheet: turns to face the player, speaks with its name */
    SPRITE_IMAGE,      /* single static image */
} SpriteKind;

typedef struct Event {
    char name[MAX_IDENT];
    int x, y;            /* home tile, as written in the map file */
    Direction facing;    /* initial facing */
    SpriteKind spriteKind;
    char sprite[MAX_IDENT];  /* file in assets/sprites/, without .png */
    TriggerType trigger;
    bool solid;
    Condition hideIf;        /* event is absent while this holds */
    Condition showIf;        /* event is absent until this holds */
    bool hasHideIf, hasShowIf;
    Command cmds[MAX_CMDS];
    int cmdCount;

    /* Autonomous movement */
    MoveType moveType;
    int wanderRadius;    /* tiles from home; 0 = unlimited */
    float speed;         /* tiles per second */
    Route autoRoute;     /* MOVE_ROUTE: looped */

    /* Runtime state */
    Mover mv;
    RouteRunner autoRun; /* autonomous route, paused during scripts */
    RouteRunner forced;  /* route started by a script `move` */
    float idleTimer;     /* wander pause */
} Event;

typedef struct {
    Event *ev;
    int pc;
    bool active;
    bool waitDialogue;
    float waitTimer;
    const Mover *waitMover;        /* blocking `move`: wait for this actor */
    const RouteRunner *waitRoute;
    bool waitAllMoves;
    int waitChoice;                /* index of the choice command being answered, or -1 */
    char speaker[MAX_IDENT];
    char portrait[128];            /* set by `portrait`, shown with following messages */
} ScriptRunner;

struct Game;
void script_start(struct Game *g, Event *ev);
void script_update(struct Game *g, float dt);

#endif
