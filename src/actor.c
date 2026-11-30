#include "actor.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mover_place(Mover *m, int x, int y, Direction dir)
{
    float speed = m->speed;
    memset(m, 0, sizeof *m);
    m->x = m->fromX = x;
    m->y = m->fromY = y;
    m->facing = dir;
    m->speed = speed > 0 ? speed : 3.0f;
}

void mover_step(Mover *m, Direction dir)
{
    /* Keep the walk cycle going across consecutive steps; restart it from idle. */
    if (!m->justFinished) m->walkPhase = 0;
    m->facing = dir;
    m->fromX = m->x;
    m->fromY = m->y;
    m->x += dir_dx(dir);
    m->y += dir_dy(dir);
    m->t = 0;
    m->moving = true;
}

bool mover_update(Mover *m, float dt)
{
    m->justFinished = false;
    if (!m->moving) return false;
    m->t += m->speed * dt;
    m->walkPhase += m->speed * dt;
    if (m->t < 1.0f) return false;
    m->t = 0;
    m->moving = false;
    m->fromX = m->x;
    m->fromY = m->y;
    m->justFinished = true;
    return true;
}

Vector2 mover_pixel(const Mover *m)
{
    float t = m->moving ? m->t : 1.0f;
    return (Vector2){
        (m->fromX + (m->x - m->fromX) * t) * TILE_SIZE,
        (m->fromY + (m->y - m->fromY) * t) * TILE_SIZE,
    };
}

int mover_frame(const Mover *m)
{
    static const int cycle[4] = { 0, 1, 2, 1 };
    return m->moving ? cycle[(int)(m->walkPhase * 2) % 4] : 1;
}

/* ------------------------------------------------------------------ */
/* Route parsing                                                      */
/* ------------------------------------------------------------------ */

static bool parse_dir_word(const char *s, Direction *out)
{
    static const char *names[4] = { "down", "left", "right", "up" }; /* Direction order */
    for (int i = 0; i < 4; i++)
        if (!strcmp(s, names[i])) { *out = (Direction)i; return true; }
    return false;
}

static bool push(Route *r, RouteStep s, char *err, int errSize)
{
    if (r->count >= MAX_ROUTE) {
        snprintf(err, (size_t)errSize, "route longer than %d steps", MAX_ROUTE);
        return false;
    }
    r->steps[r->count++] = s;
    return true;
}

bool route_parse(const char *text, Route *out, char *err, int errSize)
{
    char buf[MAX_TEXT];
    str_copy(buf, text, sizeof buf);
    memset(out, 0, sizeof *out);
    err[0] = '\0';

    char *save = NULL;
    for (char *tok = strtok_r(buf, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
        /* Optional repeat suffix: up*3 */
        int repeat = 1;
        char *star = strchr(tok, '*');
        if (star) {
            *star = '\0';
            repeat = atoi(star + 1);
            if (repeat < 1) { snprintf(err, (size_t)errSize, "bad repeat count in '%s*%s'", tok, star + 1); return false; }
        }

        RouteStep s = { 0 };
        Direction d;
        if (parse_dir_word(tok, &d)) {
            s.type = STEP_MOVE;
            s.dir = d;
        } else if (!strcmp(tok, "toward_player")) {
            s.type = STEP_TOWARD_PLAYER;
        } else if (!strcmp(tok, "away_from_player")) {
            s.type = STEP_AWAY_PLAYER;
        } else if (!strcmp(tok, "random")) {
            s.type = STEP_RANDOM;
        } else if (!strcmp(tok, "face")) {
            char *arg = strtok_r(NULL, " \t", &save);
            if (arg && !strcmp(arg, "player")) s.type = STEP_FACE_PLAYER;
            else if (arg && parse_dir_word(arg, &d)) { s.type = STEP_FACE; s.dir = d; }
            else { snprintf(err, (size_t)errSize, "'face' needs a direction or 'player'"); return false; }
        } else if (!strcmp(tok, "wait")) {
            char *arg = strtok_r(NULL, " \t", &save);
            if (!arg) { snprintf(err, (size_t)errSize, "'wait' needs seconds"); return false; }
            s.type = STEP_WAIT;
            s.seconds = (float)atof(arg);
        } else {
            snprintf(err, (size_t)errSize, "unknown route step '%s'", tok);
            return false;
        }
        for (int i = 0; i < repeat; i++)
            if (!push(out, s, err, errSize)) return false;
    }
    return true;
}

void route_start(RouteRunner *r, const Route *route, bool loop, bool forced)
{
    memset(r, 0, sizeof *r);
    r->route = *route;
    r->loop = loop;
    r->forced = forced;
    r->active = route->count > 0;
}
