#ifndef ACTOR_H
#define ACTOR_H

#include "engine.h"

#define MAX_ROUTE 32

/* Grid movement shared by the player and events. While moving, (x, y) is the
 * destination tile (it's occupied immediately) and (fromX, fromY) the origin. */
typedef struct {
    int x, y, fromX, fromY;
    float t;          /* 0..1 progress of the current step */
    float speed;      /* tiles per second */
    float walkPhase;  /* drives the walk-cycle animation */
    bool moving;
    bool justFinished;
    Direction facing;
} Mover;

void mover_place(Mover *m, int x, int y, Direction dir);
void mover_step(Mover *m, Direction dir);   /* caller checks collision first */
bool mover_update(Mover *m, float dt);       /* true on the frame a step completes */
Vector2 mover_pixel(const Mover *m);
int mover_frame(const Mover *m);             /* sheet column: 1 = standing */

/* Move routes: "up*3 wait 0.5 face player left random toward_player" */
typedef enum {
    STEP_MOVE,          /* one tile in dir */
    STEP_FACE,          /* turn to dir */
    STEP_FACE_PLAYER,
    STEP_TOWARD_PLAYER, /* one tile toward the player */
    STEP_AWAY_PLAYER,   /* one tile away from the player */
    STEP_RANDOM,        /* one tile in a random direction */
    STEP_WAIT,
} RouteStepType;

typedef struct {
    RouteStepType type;
    Direction dir;
    float seconds;
} RouteStep;

typedef struct {
    RouteStep steps[MAX_ROUTE];
    int count;
} Route;

typedef struct {
    Route route;
    int index;
    float wait;
    float blocked;  /* seconds the current move has been blocked */
    bool active;
    bool loop;
    bool forced;    /* started by a script: skips steps blocked for >1s, ignores pausing */
} RouteRunner;

/* Returns false and fills err on a syntax error. */
bool route_parse(const char *text, Route *out, char *err, int errSize);
void route_start(RouteRunner *r, const Route *route, bool loop, bool forced);

#endif
