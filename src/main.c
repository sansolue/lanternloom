#include "engine.h"
#include "game.h"
#include "assets.h"
#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static Game game; /* large (maps + events), so keep it off the stack */

int main(int argc, char **argv)
{
    /* Usage: lanternloom [--project DIR] [map [--at X Y]] [--shot out.png [--frames N]]
     * --project  game folder to run (default: the bundled sample in assets/)
     * map        skip the title and start a new game on this map (--at overrides the map's start tile)
     * --shot     render N frames (default 60), save the virtual screen to a PNG and exit (for testing) */
    const char *startMap = NULL;
    const char *shotPath = NULL;
    int shotFrames = 60, atX = -1, atY = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shotPath = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) shotFrames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--project") && i + 1 < argc) project_set_root(argv[++i]);
        else if (!strcmp(argv[i], "--at") && i + 2 < argc) { atX = atoi(argv[++i]); atY = atoi(argv[++i]); }
        else startMap = argv[i];
    }
    int frameCount = 0;

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(VIRTUAL_W * WINDOW_SCALE, VIRTUAL_H * WINDOW_SCALE, "Lanternloom");
    SetWindowMinSize(VIRTUAL_W, VIRTUAL_H);
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    if (!shotPath) audio_init();   /* screenshots/tests stay silent */
    RenderTexture2D target = LoadRenderTexture(VIRTUAL_W, VIRTUAL_H);
    SetTextureFilter(target.texture, TEXTURE_FILTER_POINT);

    game_init(&game);
    SetWindowTitle(game.config.title);
    if (startMap) {
        if (!game_start_new(&game, startMap)) {
            CloseWindow();
            return 1;
        }
        if (atX >= 0) game_place_player(&game, atX, atY);
    } else {
        game_show_title(&game);
    }

    while (!WindowShouldClose() && !game.quit) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;

        if (IsKeyPressed(KEY_F11) || (IsKeyDown(KEY_LEFT_ALT) && IsKeyPressed(KEY_ENTER)))
            ToggleBorderlessWindowed();

        game_update(&game, dt);

        BeginTextureMode(target);
        ClearBackground(BLACK);
        game_draw(&game);
        EndTextureMode();

        if (shotPath && ++frameCount == shotFrames) {
            Image shot = LoadImageFromTexture(target.texture);
            ImageFlipVertical(&shot);
            ExportImage(shot, shotPath);
            UnloadImage(shot);
            break;
        }

        /* Integer scaling when possible keeps pixels crisp; letterbox the rest. */
        float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
        float scale = fminf(sw / VIRTUAL_W, sh / VIRTUAL_H);
        if (scale >= 1.0f) scale = floorf(scale);
        Rectangle dst = { (sw - VIRTUAL_W * scale) / 2, (sh - VIRTUAL_H * scale) / 2,
                          VIRTUAL_W * scale, VIRTUAL_H * scale };

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTexturePro(target.texture, (Rectangle){ 0, 0, VIRTUAL_W, -VIRTUAL_H }, dst,
                       (Vector2){ 0, 0 }, 0, WHITE);
        EndDrawing();
    }

    game_shutdown(&game);
    audio_shutdown();
    assets_unload_all();
    UnloadRenderTexture(target);
    CloseWindow();
    return 0;
}
