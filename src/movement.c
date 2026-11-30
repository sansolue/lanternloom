/* Collision, move routes, and autonomous NPC movement. */
#include "game.h"

#include <stdlib.h>
#include <string.h>

#define FORCED_SKIP_AFTER 1.0f /* scripted steps blocked this long are skipped */

Event *game_event_at(Game *g, int x, int y)
{
    for (int i = 0; i < g->map.eventCount; i++) {
        Event *e = &g->map.events[i];
        if (e->mv.x == x && e->mv.y == y && game_event_present(g, e)) return e;
    }
    return NULL;
}

bool game_can_enter(Game *g, const Event *self, int x, int y)
{
    if (map_tile_solid(&g->map, x, y)) return false;
    if (self && !self->solid) return true; /* passable events go through actors */

    const Mover *p = &g->player.mv;
    if (self && p->x == x && p->y == y) return false;

    for (int i = 0; i < g->map.eventCount; i++) {
        const Event *e = &g->map.events[i];
        if (e == self || !e->solid || !game_event_present(g, e)) continue;
        if (e->mv.x == x && e->mv.y == y) return false;
    }
    return true;
}

bool game_find_actor(Game *g, Event *self, const char *name, Mover **mv, RouteRunner **run)
{
    if (!strcmp(name, "player")) {
        *mv = &g->player.mv;
        *run = &g->player.forced;
        return true;
    }
    Event *e = NULL;
    if (!strcmp(name, "self")) {
        /* Item `use` scripts aren't map events and have no body to move. */
        bool onMap = self >= g->map.events && self < g->map.events + g->map.eventCount;
        e = onMap ? self : NULL;
    }
    else
        for (int i = 0; i < g->map.eventCount && !e; i++)
            if (!strcmp(g->map.events[i].name, name)) e = &g->map.events[i];
    if (!e) return false;
    *mv = &e->mv;
    *run = &e->forced;
    return true;
}

bool game_moves_pending(const Game *g)
{
    if (g->player.forced.active || g->player.mv.moving) return true;
    for (int i = 0; i < g->map.eventCount; i++) {
        if (g->map.events[i].forced.active) return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Route execution                                                    */
/* ------------------------------------------------------------------ */

/* Direction from (fx,fy) toward (tx,ty) along the longer axis; `alt` gets the other axis. */
static bool dir_toward(int fx, int fy, int tx, int ty, Direction *main, Direction *alt)
{
    int dx = tx - fx, dy = ty - fy;
    if (dx == 0 && dy == 0) return false;
    Direction h = dx < 0 ? DIR_LEFT : DIR_RIGHT, v = dy < 0 ? DIR_UP : DIR_DOWN;
    if (abs(dx) >= abs(dy)) { *main = h; *alt = dy ? v : h; }
    else { *main = v; *alt = dx ? h : v; }
    return true;
}

static bool try_step(Game *g, Event *self, Mover *m, Direction d)
{
    m->facing = d;
    if (!game_can_enter(g, self, m->x + dir_dx(d), m->y + dir_dy(d))) return false;
    mover_step(m, d);
    return true;
}

/* Advances a route on an idle mover. `self` is NULL for the player. */
static void run_route(Game *g, Event *self, Mover *m, RouteRunner *r, float dt)
{
    const Mover *player = &g->player.mv;

    for (int guard = 0; r->active && guard < MAX_ROUTE * 2; guard++) {
        if (r->wait > 0) {
            r->wait -= dt;
            if (r->wait > 0) return;
            dt = 0;
        }
        if (r->index >= r->route.count) {
            if (r->loop) r->index = 0;
            else { r->active = false; return; }
        }

        const RouteStep *s = &r->route.steps[r->index];
        Direction d = DIR_DOWN, alt = DIR_DOWN;
        bool moved;

        switch (s->type) {
        case STEP_WAIT:
            r->wait = s->seconds;
            r->index++;
            continue;
        case STEP_FACE:
            m->facing = s->dir;
            r->index++;
            continue;
        case STEP_FACE_PLAYER:
            if (dir_toward(m->x, m->y, player->x, player->y, &d, &alt)) m->facing = d;
            r->index++;
            continue;
        case STEP_MOVE:
            moved = try_step(g, self, m, s->dir);
            break;
        case STEP_RANDOM:
            moved = try_step(g, self, m, (Direction)GetRandomValue(0, 3));
            if (!moved) { r->index++; return; } /* random steps never wait */
            break;
        case STEP_TOWARD_PLAYER:
        case STEP_AWAY_PLAYER:
            if (!dir_toward(m->x, m->y, player->x, player->y, &d, &alt)) { r->index++; continue; }
            if (s->type == STEP_AWAY_PLAYER) { d = dir_opposite(d); alt = dir_opposite(alt); }
            moved = try_step(g, self, m, d) || (alt != d && try_step(g, self, m, alt));
            break;
        default:
            r->index++;
            continue;
        }

        if (moved) {
            r->index++;
            r->blocked = 0;
        } else {
            r->blocked += dt;
            if (r->forced && r->blocked > FORCED_SKIP_AFTER) { r->index++; r->blocked = 0; }
        }
        return; /* one step per update */
    }
}

static void wander(Game *g, Event *e, float dt)
{
    e->idleTimer -= dt;
    if (e->idleTimer > 0) return;
    e->idleTimer = GetRandomValue(100, 300) / 100.0f;

    Direction d = (Direction)GetRandomValue(0, 3);
    int nx = e->mv.x + dir_dx(d), ny = e->mv.y + dir_dy(d);
    if (e->wanderRadius > 0 && (abs(nx - e->x) > e->wanderRadius || abs(ny - e->y) > e->wanderRadius)) {
        e->mv.facing = d;
        return;
    }
    try_step(g, e, &e->mv, d);
}

void game_update_player_route(Game *g, float dt)
{
    run_route(g, NULL, &g->player.mv, &g->player.forced, dt);
}

void game_update_events(Game *g, float dt, bool paused)
{
    for (int i = 0; i < g->map.eventCount; i++) {
        Event *e = &g->map.events[i];
        if (!game_event_present(g, e)) continue;

        mover_update(&e->mv, dt); /* always finish a step in progress */
        if (e->mv.moving) continue;

        if (e->forced.active) {
            run_route(g, e, &e->mv, &e->forced, dt);
        } else if (!paused) {
            if (e->moveType == MOVE_ROUTE) run_route(g, e, &e->mv, &e->autoRun, dt);
            else if (e->moveType == MOVE_WANDER) wander(g, e, dt);
        }
    }
}
