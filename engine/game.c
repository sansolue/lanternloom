#include "game.h"
#include "draw.h"
#include "util.h"
#include "audio.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define WALK_SPEED 4.0f  /* tiles per second */
#define RUN_SPEED  7.0f
#define FADE_SPEED 4.0f
#define BANNER_TIME 2.0f
#define PLAYER_SPRITE "player"

/* ------------------------------------------------------------------ */
/* World queries                                                      */
/* ------------------------------------------------------------------ */

bool game_event_present(const Game *g, const Event *e)
{
    /* hideif/showif can't use `facing` (that would depend on presence itself). */
    if (e->hasHideIf && condition_eval(&e->hideIf, &g->flags, &g->vars, &g->inventory)) return false;
    if (e->hasShowIf && !condition_eval(&e->showIf, &g->flags, &g->vars, &g->inventory)) return false;
    return true;
}

bool game_condition(Game *g, const Condition *c)
{
    if (c->kind == COND_LEAVING)
        return g->warp.pending && g->warp.kind == WARP_MAP && !strcmp(g->warp.map, c->name);
    if (c->kind == COND_FACING) {
        const Mover *p = &g->player.mv;
        const Event *e = game_event_at(g, p->x + dir_dx(p->facing), p->y + dir_dy(p->facing));
        return e && !strcmp(e->name, c->name);
    }
    return condition_eval(c, &g->flags, &g->vars, &g->inventory);
}

/* ------------------------------------------------------------------ */
/* Map transitions                                                    */
/* ------------------------------------------------------------------ */

void game_request_warp(Game *g, const char *map, int x, int y, Direction dir)
{
    /* A warp issued from inside onleave just redirects; don't run onleave again. */
    bool redirect = g->warp.pending && g->warp.kind == WARP_MAP && g->warp.leaveHandled;
    g->warp.pending = true;
    g->warp.leaveHandled = redirect;
    g->warp.kind = WARP_MAP;
    snprintf(g->warp.map, sizeof g->warp.map, "%s", map);
    g->warp.x = x;
    g->warp.y = y;
    g->warp.dir = dir;
}

static void place_player(Game *g, int x, int y, Direction dir)
{
    memset(&g->player, 0, sizeof g->player);
    g->player.mv.speed = WALK_SPEED;
    mover_place(&g->player.mv, x, y, dir);
}

static void queue_script(Game *g, Event *e)
{
    if (g->queueCount < (int)(sizeof g->scriptQueue / sizeof g->scriptQueue[0])) g->scriptQueue[g->queueCount++] = e;
}

/* Starts the next queued script. Auto events are re-checked here, so an onenter
 * script can hide one by setting a flag. */
static void run_next_queued(Game *g)
{
    while (!g->script.active && g->queueCount > 0) {
        Event *e = g->scriptQueue[0];
        memmove(g->scriptQueue, g->scriptQueue + 1, sizeof g->scriptQueue[0] * (size_t)--g->queueCount);
        bool mapEvent = e >= g->map.events && e < g->map.events + g->map.eventCount;
        if (mapEvent && !game_event_present(g, e)) continue;
        script_start(g, e);
    }
}

/* On arrival: the map's onenter script, then every auto event in map order. */
static void run_enter_scripts(Game *g)
{
    g->queueCount = 0;
    if (g->map.hasEnter) queue_script(g, &g->map.enterScript);
    for (int i = 0; i < g->map.eventCount; i++)
        if (g->map.events[i].trigger == TRIGGER_AUTO) queue_script(g, &g->map.events[i]);
    run_next_queued(g);
}

#define MUSIC_FADE 0.8f

/* A map's `music` line: a track, "-" for silence, or nothing to keep what's playing. */
static void apply_map_music(Game *g)
{
    if (!strcmp(g->map.music, "-")) audio_stop_music(MUSIC_FADE);
    else if (g->map.music[0]) audio_play_music(g->map.music, MUSIC_FADE);
}

static bool enter_map(Game *g, const char *id, int x, int y, Direction dir)
{
    if (!map_load(&g->map, id)) return false;
    g->mode = MODE_PLAYING;
    apply_map_music(g);
    place_player(g, x, y, dir);
    g->bannerTimer = BANNER_TIME;
    run_enter_scripts(g);
    return true;
}

/* Clears everything a playthrough accumulates. */
static void reset_progress(Game *g)
{
    memset(&g->flags, 0, sizeof g->flags);
    memset(&g->vars, 0, sizeof g->vars);
    memset(&g->inventory, 0, sizeof g->inventory);
    memset(&g->script, 0, sizeof g->script);
    g->queueCount = 0;
    g->notes.count = 0;
    g->statusMenu.open = false;
    g->journal.open = false;
    g->options.open = false;
    g->dialogue.active = false;
    g->choice.active = false;
    g->inventoryMenu.open = false;
    g->pause.screen = PAUSE_CLOSED;
    g->playTime = 0;
}

static void load_options(Game *g)
{
    g->musicVol = g->sfxVol = 0.8f;
    char path[512];
    project_path(path, sizeof path, "saves/options.txt");
    char *text = FileExists(path) ? LoadFileText(path) : NULL;
    if (text) {
        int m = 80, s = 80;
        const char *mm = strstr(text, "music "), *ss = strstr(text, "sound ");
        if (mm) sscanf(mm, "music %d", &m);
        if (ss) sscanf(ss, "sound %d", &s);
        g->musicVol = m / 100.0f;
        g->sfxVol = s / 100.0f;
        UnloadFileText(text);
    }
    audio_set_volumes(g->musicVol, g->sfxVol);
}

static void save_options(const Game *g)
{
    char dir[512], path[512];
    project_path(dir, sizeof dir, "saves");
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    project_path(path, sizeof path, "saves/options.txt");
    SaveFileText(path, (char *)TextFormat("music %d\nsound %d\n", (int)(g->musicVol * 100 + 0.5f), (int)(g->sfxVol * 100 + 0.5f)));
}

bool game_init(Game *g)
{
    memset(g, 0, sizeof *g);
    config_load(&g->config);
    itemdb_load(&g->items);
    status_load(&g->status);
    quests_load(&g->quests);
    load_options(g);
    ui_set_sound(UI_SND_TEXT, g->config.soundText);
    ui_set_sound(UI_SND_CURSOR, g->config.soundCursor);
    ui_set_sound(UI_SND_CONFIRM, g->config.soundConfirm);
    ui_set_sound(UI_SND_CANCEL, g->config.soundCancel);
    return true;
}

static bool begin_new_game(Game *g, const char *map)
{
    reset_progress(g);
    if (!map_load(&g->map, map)) return false;
    g->mode = MODE_PLAYING;
    apply_map_music(g);
    place_player(g, g->map.startX, g->map.startY, g->map.startDir);
    g->bannerTimer = BANNER_TIME;
    run_enter_scripts(g);
    return true;
}

static void begin_title(Game *g)
{
    reset_progress(g);
    g->mode = MODE_TITLE;
    g->bannerTimer = 0;
    const char *bg = g->config.titleMap[0] ? g->config.titleMap : g->config.startMap;
    if (!map_load(&g->map, bg)) memset(&g->map, 0, sizeof g->map);
    if (g->config.titleMusic[0]) audio_play_music(g->config.titleMusic, MUSIC_FADE);
    else audio_stop_music(MUSIC_FADE);
    place_player(g, -100, -100, DIR_DOWN); /* off the map: NPCs wander freely */
    title_menu_open(&g->titleMenu);
}

void game_show_title(Game *g)
{
    begin_title(g);
    g->fade = FADE_IN;
    g->fadeAlpha = 1.0f;
}

bool game_start_new(Game *g, const char *map)
{
    if (!begin_new_game(g, map ? map : g->config.startMap)) return false;
    g->fade = FADE_IN;
    g->fadeAlpha = 1.0f;
    return true;
}

void game_place_player(Game *g, int x, int y)
{
    place_player(g, x, y, g->player.mv.facing);
}

static void request_transition(Game *g, WarpKind kind)
{
    memset(&g->warp, 0, sizeof g->warp);
    g->warp.pending = true;
    g->warp.kind = kind;
}

/* ------------------------------------------------------------------ */
/* Update                                                             */
/* ------------------------------------------------------------------ */

static bool action_pressed(void)
{
    return IsKeyPressed(KEY_Z) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER);
}

static bool read_direction(Direction *out)
{
    if (IsKeyDown(KEY_UP) || IsKeyDown(KEY_W))    { *out = DIR_UP;    return true; }
    if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S))  { *out = DIR_DOWN;  return true; }
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A))  { *out = DIR_LEFT;  return true; }
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) { *out = DIR_RIGHT; return true; }
    return false;
}

static void on_step_finished(Game *g)
{
    Event *e = game_event_at(g, g->player.mv.x, g->player.mv.y);
    if (e && e->trigger == TRIGGER_TOUCH) script_start(g, e);
}

static void update_player(Game *g, float dt, bool inputEnabled)
{
    Player *p = &g->player;
    Mover *m = &p->mv;

    if (mover_update(m, dt) && p->stepFromInput) {
        p->stepFromInput = false;
        on_step_finished(g);
        if (g->script.active) return;
    }
    if (m->moving) return;

    if (p->forced.active) {
        m->speed = WALK_SPEED;
        game_update_player_route(g, dt);
        return;
    }
    if (!inputEnabled) return;

    Direction dir;
    if (read_direction(&dir)) {
        int nx = m->x + dir_dx(dir), ny = m->y + dir_dy(dir);
        m->facing = dir;
        if (game_can_enter(g, NULL, nx, ny)) {
            m->speed = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_X)) ? RUN_SPEED : WALK_SPEED;
            mover_step(m, dir);
            p->stepFromInput = true;
            return;
        }
        /* Bumping into a solid touch-event triggers it. */
        Event *e = game_event_at(g, nx, ny);
        if (e && e->trigger == TRIGGER_TOUCH) { script_start(g, e); return; }
    }

    if (action_pressed()) {
        Event *e = game_event_at(g, m->x + dir_dx(m->facing), m->y + dir_dy(m->facing));
        if (e && e->trigger == TRIGGER_ACTION) {
            if (e->spriteKind == SPRITE_CHARACTER && !e->mv.moving) e->mv.facing = dir_opposite(m->facing);
            script_start(g, e);
        }
        return;
    }

    if (IsKeyPressed(KEY_I) || IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_C)) {
        inventory_menu_open(&g->inventoryMenu);
        ui_sound(UI_SND_CONFIRM);
    } else if (IsKeyPressed(KEY_ESCAPE)) {
        pause_open(&g->pause);
        ui_sound(UI_SND_CONFIRM);
    }
}

/* Using an item closes the item screen and runs its `use` script in the field. */
static void use_item(Game *g, int slot)
{
    const ItemDef *def = itemdb_find(&g->items, g->inventory.slots[slot].id);
    if (!def || !def->use || def->use->cmdCount == 0) {
        inventory_menu_toast(&g->inventoryMenu, "You can't use that here.");
        return;
    }
    g->inventoryMenu.open = false;
    script_start(g, def->use);
}

static StatusView status_view(const Game *g)
{
    return (StatusView){ &g->status, &g->flags, &g->vars, &g->inventory };
}

static void update_pause(Game *g, float dt)
{
    int slot = 0;
    char msg[96];
    switch (pause_update(&g->pause, dt, &slot)) {
    case PAUSE_ITEMS:
        g->pause.screen = PAUSE_CLOSED;
        inventory_menu_open(&g->inventoryMenu);
        break;
    case PAUSE_STATUS: {
        StatusView v = status_view(g);
        if (status_menu_open(&g->statusMenu, &v)) g->pause.screen = PAUSE_CLOSED;
        else pause_toast(&g->pause, "Nothing to show yet.");
        break;
    }
    case PAUSE_OPTIONS:
        g->pause.screen = PAUSE_CLOSED;
        options_open(&g->options);
        break;
    case PAUSE_JOURNAL:
        g->pause.screen = PAUSE_CLOSED;
        journal_open(&g->journal);
        break;
    case PAUSE_DO_SAVE:
        if (save_write(g, slot)) snprintf(msg, sizeof msg, "Saved to slot %d.", slot + 1);
        else snprintf(msg, sizeof msg, "Saving failed!");
        pause_refresh_slots(&g->pause);
        g->pause.screen = PAUSE_MAIN;
        pause_toast(&g->pause, msg);
        break;
    case PAUSE_DO_LOAD:
        if (save_load(g, slot, msg, sizeof msg)) g->pause.screen = PAUSE_CLOSED;
        else pause_toast(&g->pause, msg);
        break;
    case PAUSE_TITLE:
        request_transition(g, WARP_TITLE);
        break;
    case PAUSE_QUIT:
        g->quit = true;
        break;
    case PAUSE_NONE:
        break;
    }
}

void game_shutdown(Game *g)
{
    itemdb_free(&g->items);
}

static void finish_transition(Game *g)
{
    Warp w = g->warp;
    g->warp.pending = false;
    switch (w.kind) {
    case WARP_NEW_GAME:
        if (!begin_new_game(g, g->config.startMap)) {
            TraceLog(LOG_ERROR, "GAME: start map '%s' failed to load", g->config.startMap);
            begin_title(g);
            title_menu_toast(&g->titleMenu, "Couldn't start a new game.");
        }
        break;
    case WARP_TITLE:
        begin_title(g);
        break;
    case WARP_MAP:
        if (!enter_map(g, w.map, w.x, w.y, w.dir)) {
            TraceLog(LOG_ERROR, "GAME: warp to '%s' failed", w.map);
            if (g->mode == MODE_TITLE) title_menu_toast(&g->titleMenu, "Couldn't load that map.");
        }
        break;
    }
}

static void update_title(Game *g, float dt)
{
    int slot = 0;
    char msg[96];
    switch (title_menu_update(&g->titleMenu, dt, &slot)) {
    case TITLE_NEW:
        request_transition(g, WARP_NEW_GAME);
        break;
    case TITLE_LOAD:
        /* save_load restores state and requests a warp; the fade then switches to playing. */
        if (!save_load(g, slot, msg, sizeof msg)) title_menu_toast(&g->titleMenu, msg);
        break;
    case TITLE_QUIT:
        g->quit = true;
        break;
    case TITLE_NONE:
        break;
    }
    game_update_events(g, dt, false); /* ambient NPC movement behind the title */
}

void game_update(Game *g, float dt)
{
    g->time += dt;
    audio_update(dt);
    if (g->mode == MODE_PLAYING && g->pause.screen != PAUSE_CLOSED) {
        update_pause(g, dt);
        return;
    }
    if (g->mode == MODE_PLAYING) {
        g->playTime += dt;
        notify_update(&g->notes, dt);
    }
    if (g->bannerTimer > 0) g->bannerTimer -= dt;

    if (g->fade == FADE_OUT) {
        g->fadeAlpha += dt * FADE_SPEED;
        if (g->mode == MODE_TITLE) game_update_events(g, dt, false);
        if (g->fadeAlpha < 1.0f) return;
        g->fadeAlpha = 1.0f;
        finish_transition(g);
        g->fade = FADE_IN;
        return;
    }
    if (g->fade == FADE_IN) {
        g->fadeAlpha -= dt * FADE_SPEED;
        if (g->fadeAlpha <= 0) { g->fadeAlpha = 0; g->fade = FADE_NONE; }
        else return;
    }

    if (g->mode == MODE_TITLE) {
        update_title(g, dt);
        if (g->warp.pending) g->fade = FADE_OUT;
        return;
    }

    /* Decide this before updating dialogue/scripts: the key press that closes the
     * last message must not also reach the player and re-trigger the event. */
    bool inputEnabled = !g->script.active && !g->dialogue.active && !g->choice.active;

    /* The status and item screens pause the world. */
    if (g->options.open) {
        if (options_update(&g->options, &g->musicVol, &g->sfxVol)) save_options(g);
        return;
    }
    if (g->journal.open) {
        journal_update(&g->journal, &g->quests, &g->vars, dt);
        return;
    }
    if (g->statusMenu.open) {
        StatusView v = status_view(g);
        status_menu_update(&g->statusMenu, &v, dt);
        return;
    }
    if (g->inventoryMenu.open) {
        int used = inventory_menu_update(&g->inventoryMenu, &g->inventory, dt);
        if (used >= 0) use_item(g, used);
        return;
    }

    if (g->dialogue.active) dialogue_update(&g->dialogue, dt);
    if (g->choice.active) choice_update(&g->choice, dt);
    if (g->script.active) script_update(g, dt);

    /* Leaving the map: give its onleave script a chance to react, redirect or `stay`. */
    if (g->warp.pending && g->warp.kind == WARP_MAP && !g->warp.leaveHandled) {
        g->warp.leaveHandled = true;
        g->queueCount = 0;
        if (g->map.hasLeave) {
            memset(&g->script, 0, sizeof g->script);
            script_start(g, &g->map.leaveScript);
        }
    }
    if (g->warp.pending && !g->script.active) {
        g->queueCount = 0;
        g->fade = FADE_OUT;
        return;
    }
    if (!g->script.active) run_next_queued(g);

    bool paused = g->script.active || g->dialogue.active || g->choice.active;
    update_player(g, dt, inputEnabled && !paused);
    game_update_events(g, dt, paused);
}

/* ------------------------------------------------------------------ */
/* Draw                                                               */
/* ------------------------------------------------------------------ */

static int camera_axis(float center, int mapPixels, int viewPixels)
{
    if (mapPixels <= viewPixels) return (mapPixels - viewPixels) / 2;
    int c = (int)roundf(center) - viewPixels / 2;
    if (c < 0) c = 0;
    if (c > mapPixels - viewPixels) c = mapPixels - viewPixels;
    return c;
}

static void draw_world(Game *g, int camX, int camY, bool withPlayer)
{
    Vector2 pp = mover_pixel(&g->player.mv);
    map_draw_layer(&g->map, LAYER_GROUND, camX, camY, g->time);
    map_draw_layer(&g->map, LAYER_DECOR, camX, camY, g->time);

    /* Y-sort actors by pixel position so moving characters overlap correctly. */
    typedef struct { const Event *e; Vector2 pos; } Drawable;
    Drawable list[MAX_EVENTS + 1];
    int n = 0;
    for (int i = 0; i < g->map.eventCount; i++) {
        const Event *e = &g->map.events[i];
        if (e->spriteKind == SPRITE_NONE || !game_event_present(g, e)) continue;
        list[n++] = (Drawable){ e, mover_pixel(&e->mv) };
    }
    if (withPlayer) list[n++] = (Drawable){ NULL, pp };
    for (int i = 1; i < n; i++) /* insertion sort: n is small */
        for (int j = i; j > 0 && list[j - 1].pos.y > list[j].pos.y; j--) {
            Drawable t = list[j]; list[j] = list[j - 1]; list[j - 1] = t;
        }
    for (int i = 0; i < n; i++) {
        int x = (int)list[i].pos.x - camX, y = (int)list[i].pos.y - camY;
        if (list[i].e) draw_event_sprite(list[i].e, x, y);
        else draw_character(PLAYER_SPRITE, x, y, g->player.mv.facing, mover_frame(&g->player.mv));
    }

    map_draw_layer(&g->map, LAYER_OVERHEAD, camX, camY, g->time);
}

void game_draw(Game *g)
{
    if (g->mode == MODE_TITLE) {
        /* Slow pan back and forth across the background map. */
        int spanX = g->map.w * TILE_SIZE - VIRTUAL_W;
        float t = 0.5f - 0.5f * cosf(g->time * 0.06f);
        int camX = spanX > 0 ? (int)(t * spanX) : spanX / 2;
        int camY = camera_axis(g->map.h * TILE_SIZE / 2.0f, g->map.h * TILE_SIZE, VIRTUAL_H);
        draw_world(g, camX, camY, false);
        title_menu_draw(&g->titleMenu, g->config.title, g->config.subtitle);
        if (g->fadeAlpha > 0) DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, Fade(BLACK, g->fadeAlpha));
        return;
    }

    Vector2 pp = mover_pixel(&g->player.mv);
    int camX = camera_axis(pp.x + TILE_SIZE / 2.0f, g->map.w * TILE_SIZE, VIRTUAL_W);
    int camY = camera_axis(pp.y + TILE_SIZE / 2.0f, g->map.h * TILE_SIZE, VIRTUAL_H);
    draw_world(g, camX, camY, true);

    if (g->bannerTimer > 0) {
        float a = g->bannerTimer > 0.5f ? 1.0f : g->bannerTimer / 0.5f;
        int w = MeasureText(g->map.title, FONT_SIZE) + 16;
        int x = (VIRTUAL_W - w) / 2;
        DrawRectangle(x, 8, w, 16, Fade((Color){ 20, 24, 48, 255 }, 0.85f * a));
        DrawText(g->map.title, x + 8, 11, FONT_SIZE, Fade(RAYWHITE, a));
    }

    StatusView sv = status_view(g);
    status_hud_draw(&sv);
    dialogue_draw(&g->dialogue);
    notify_draw(&g->notes, g->bannerTimer > 0 ? 28 : 6); /* stay clear of the map-name banner */
    choice_draw(&g->choice, g->dialogue.active);
    inventory_menu_draw(&g->inventoryMenu, &g->inventory, &g->items, var_get(&g->vars, "gold"));
    status_menu_draw(&g->statusMenu, &sv);
    journal_draw(&g->journal, &g->quests, &g->vars);
    options_draw(&g->options, g->musicVol, g->sfxVol);
    pause_draw(&g->pause, var_get(&g->vars, "gold"), g->playTime);

    if (g->fadeAlpha > 0) DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, Fade(BLACK, g->fadeAlpha));
}
