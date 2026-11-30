#include "core.h"
#include "pack.h"
#include "game.h"
#include "assets.h"
#include "audio.h"
#include "config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Game game; /* large (maps + events), so keep it off the stack */

/* An exported game carries its data next to the executable (Windows/Linux) or in
 * Contents/Resources inside a macOS .app: either packed into game.pak, or as a "game" folder.
 * The pack is served under <dir>/game, so the rest of the engine sees the same paths. */
static bool find_bundled_game(char *out, int size)
{
    const char *app = GetApplicationDirectory();   /* ends with a separator */
    const char *dirs[] = { "", "../Resources/" };
    for (int i = 0; i < 2; i++) {
        char probe[1100];
        snprintf(out, (size_t)size, "%s%sgame", app, dirs[i]);
        snprintf(probe, sizeof probe, "%s%s" PACK_FILE_NAME, app, dirs[i]);
        if (FileExists(probe) && pack_mount(probe, out)) return true;
        snprintf(probe, sizeof probe, "%s/data/game.txt", out);
        if (FileExists(probe)) return true;
    }
    return false;
}

static void set_window_icon(const GameConfig *c)
{
#ifdef __APPLE__
    (void)c;   /* macOS windows have no icons; the .app bundle's AppIcon.icns is used */
    return;
#endif
    if (!c->icon[0]) return;
    char path[512];
    project_path(path, sizeof path, "sprites/%s.png", c->icon);
    Image img = LoadImage(path);
    if (!img.data) return;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    int side = img.width > img.height ? img.width : img.height;
    if (img.width != img.height)   /* pad to a square, centered */
        ImageResizeCanvas(&img, side, side, (side - img.width) / 2, (side - img.height) / 2, BLANK);
    int scale = side >= 64 ? 1 : (64 + side - 1) / side;
    ImageResizeNN(&img, side * scale, side * scale);  /* keep pixel art crisp */
    SetWindowIcon(img);
    UnloadImage(img);
}

int main(int argc, char **argv)
{
    /* Usage: lanternloom [--project DIR] [map [--at X Y]] [--shot out.png [--frames N]]
     * --project  game folder to run (default: an exported game's bundled "game" folder, else the sample in assets/)
     * map        skip the title and start a new game on this map (--at overrides the map's start tile)
     * --shot     render N frames (default 60), save the virtual screen to a PNG and exit (for testing) */
    char bundled[1024];
    bool exported = find_bundled_game(bundled, sizeof bundled);
    if (exported) {
        project_set_root(bundled);
        SetTraceLogLevel(LOG_WARNING);   /* players don't need raylib's chatter */
    }

    const char *startMap = NULL;
    const char *shotPath = NULL;
    int shotFrames = 60, atX = -1, atY = -1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shotPath = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) shotFrames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--project") && i + 1 < argc) { project_set_root(argv[++i]); exported = false; pack_unmount(); }
        else if (!strncmp(argv[i], "-psn_", 5)) continue;   /* old macOS Finder launch argument */
        else if (!strcmp(argv[i], "--at") && i + 2 < argc) { atX = atoi(argv[++i]); atY = atoi(argv[++i]); }
        else startMap = argv[i];
    }
    int frameCount = 0;

    if (exported) {   /* players' saves go to a per-user folder, not inside the app */
        GameConfig cfg;
        char id[MAX_IDENT], dir[600];
        config_load(&cfg);
        config_game_id(&cfg, id, sizeof id);
        user_data_dir(dir, sizeof dir, id);
        project_set_save_dir(dir);
    }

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
    set_window_icon(&game.config);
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
    pack_unmount();
    UnloadRenderTexture(target);
    CloseWindow();
    return 0;
}
