/*
 * assetgen: bakes placeholder art into PNGs under assets/.
 *
 *   assets/tilesets/world.png   8x4 grid of 16x16 tiles (see world.tileset)
 *   assets/sprites/<name>.png   character sheets: 3 cols (walk frames) x 4 rows (down, left, right, up)
 *   assets/sprites/<obj>.png    single-frame object images
 *
 * Replace any of these with hand-drawn art using the same layout.
 */
#include "raylib.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef ASSETS_PATH
#define ASSETS_PATH "assets"
#endif

#define T 16
#define TILESET_COLS 8
#define TILESET_ROWS 4

static const Color CLEAR = { 0, 0, 0, 0 };
static const Color SHADOW = { 0, 0, 0, 60 };

static void rect(Image *im, int x, int y, int w, int h, Color c) { ImageDrawRectangle(im, x, y, w, h, c); }
static void line(Image *im, int x0, int y0, int x1, int y1, Color c) { ImageDrawLine(im, x0, y0, x1, y1, c); }

static unsigned hash2(int x, int y)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static void save(Image im, const char *rel)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s", ASSETS_PATH, rel);
    const char *dir = GetDirectoryPath(path);
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    if (ExportImage(im, path)) printf("wrote %s\n", path);
    else fprintf(stderr, "failed to write %s\n", path);
}

/* ------------------------------------------------------------------ */
/* Tileset                                                            */
/* ------------------------------------------------------------------ */

static const Color GRASS = { 92, 168, 72, 255 };
static const Color PATH  = { 198, 166, 110, 255 };
static const Color WOOD  = { 150, 104, 64, 255 };
static const Color WATER = { 60, 110, 200, 255 };
static const Color STONE = { 170, 160, 150, 255 };
static const Color ROOF  = { 160, 60, 50, 255 };
static const Color LEAF  = { 40, 110, 50, 255 };
static const Color LEAF_HI = { 60, 140, 64, 255 };
static const Color BARK  = { 100, 64, 36, 255 };

static void tile_grass(Image *im, int px, int py, unsigned seed)
{
    rect(im, px, py, T, T, GRASS);
    Color dark = ColorBrightness(GRASS, -0.2f);
    for (int i = 0; i < 4; i++) {
        unsigned r = hash2((int)seed, i);
        rect(im, px + (int)(r % 14) + 1, py + (int)((r >> 4) % 14) + 1, 1, 2, dark);
    }
}

static void tile_path(Image *im, int px, int py)
{
    rect(im, px, py, T, T, PATH);
    Color dark = ColorBrightness(PATH, -0.15f);
    rect(im, px + 3, py + 4, 2, 1, dark);
    rect(im, px + 10, py + 9, 2, 1, dark);
    rect(im, px + 6, py + 13, 1, 1, dark);
}

static void tile_floor(Image *im, int px, int py)
{
    rect(im, px, py, T, T, WOOD);
    Color dark = ColorBrightness(WOOD, -0.2f);
    for (int i = 0; i < T; i += 4) line(im, px, py + i, px + T - 1, py + i, dark);
    line(im, px + 5, py, px + 5, py + 3, dark);
    line(im, px + 12, py + 4, px + 12, py + 7, dark);
    line(im, px + 2, py + 8, px + 2, py + 11, dark);
    line(im, px + 9, py + 12, px + 9, py + 15, dark);
}

static void tile_water(Image *im, int px, int py, int frame)
{
    rect(im, px, py, T, T, WATER);
    Color hi = ColorBrightness(WATER, 0.25f);
    int s = frame * 4;
    line(im, px + (s % 16), py + 4, px + (s % 16) + 4, py + 4, hi);
    line(im, px + ((s + 8) % 16), py + 11, px + ((s + 8) % 16) + 4, py + 11, hi);
}

static void tile_wall(Image *im, int px, int py)
{
    rect(im, px, py, T, T, STONE);
    Color dark = ColorBrightness(STONE, -0.2f);
    for (int row = 0; row < 4; row++) {
        int y = py + row * 4;
        line(im, px, y, px + T - 1, y, dark);
        for (int x = (row % 2) ? 4 : 0; x < T; x += 8) line(im, px + x, y, px + x, y + 3, dark);
    }
}

static void tile_roof(Image *im, int px, int py)
{
    rect(im, px, py, T, T, ROOF);
    for (int i = 0; i < T; i += 4) rect(im, px, py + i, T, 2, ColorBrightness(ROOF, 0.15f));
}

static void tile_door(Image *im, int px, int py)
{
    tile_wall(im, px, py);
    Color d = { 110, 70, 40, 255 };
    rect(im, px + 2, py, 12, 16, ColorBrightness(d, -0.3f));
    rect(im, px + 3, py + 1, 10, 15, d);
    rect(im, px + 10, py + 8, 2, 2, GOLD);
}

static void tile_flowers(Image *im, int px, int py)
{
    Color petals[] = { { 240, 220, 80, 255 }, { 240, 120, 160, 255 }, RAYWHITE };
    int pos[][2] = { { 2, 3 }, { 10, 2 }, { 6, 8 }, { 12, 11 }, { 3, 12 } };
    for (int i = 0; i < 5; i++) {
        rect(im, px + pos[i][0], py + pos[i][1] + 2, 1, 2, ColorBrightness(GRASS, -0.3f));
        rect(im, px + pos[i][0] - 1, py + pos[i][1], 2, 2, petals[i % 3]);
    }
}

static void tile_bush_tree(Image *im, int px, int py)
{
    rect(im, px + 6, py + 11, 4, 5, BARK);
    ImageDrawCircle(im, px + 8, py + 7, 7, LEAF);
    ImageDrawCircle(im, px + 6, py + 5, 3, LEAF_HI);
}

/* A tall tree spanning two tiles: top half -> overhead canopy, bottom half -> trunk. */
static void tall_tree(Image *im, int topX, int topY, int bottomX, int bottomY)
{
    Image tree = GenImageColor(T, T * 2, CLEAR);
    rect(&tree, 4, 30, 8, 2, SHADOW);
    rect(&tree, 6, 18, 4, 13, BARK);
    rect(&tree, 6, 18, 1, 13, ColorBrightness(BARK, 0.2f));
    ImageDrawCircle(&tree, 8, 12, 8, LEAF);
    ImageDrawCircle(&tree, 5, 9, 4, LEAF_HI);
    ImageDrawCircle(&tree, 11, 15, 2, LEAF_HI);
    ImageDraw(im, tree, (Rectangle){ 0, 0, T, T }, (Rectangle){ topX, topY, T, T }, WHITE);
    ImageDraw(im, tree, (Rectangle){ 0, T, T, T }, (Rectangle){ bottomX, bottomY, T, T }, WHITE);
    UnloadImage(tree);
}

static void tile_fence(Image *im, int px, int py)
{
    Color rail = { 200, 170, 120, 255 }, post = { 170, 136, 90, 255 };
    rect(im, px, py + 5, T, 2, rail);
    rect(im, px, py + 10, T, 2, rail);
    rect(im, px + 2, py + 3, 3, 11, post);
    rect(im, px + 11, py + 3, 3, 11, post);
}

static void tile_table(Image *im, int px, int py)
{
    rect(im, px + 1, py + 12, 14, 2, SHADOW);
    rect(im, px + 2, py + 10, 2, 4, ColorBrightness(WOOD, -0.4f));
    rect(im, px + 12, py + 10, 2, 4, ColorBrightness(WOOD, -0.4f));
    rect(im, px + 1, py + 2, 14, 9, (Color){ 120, 76, 40, 255 });
    rect(im, px + 1, py + 2, 14, 2, (Color){ 160, 110, 66, 255 });
}

static void tile_bookshelf(Image *im, int px, int py)
{
    Color frame = { 110, 70, 40, 255 };
    Color books[] = { { 180, 50, 50, 255 }, { 50, 90, 170, 255 }, { 60, 140, 70, 255 }, { 200, 170, 60, 255 } };
    rect(im, px + 1, py, 14, 16, frame);
    for (int shelf = 0; shelf < 2; shelf++) {
        int y = py + 2 + shelf * 7;
        rect(im, px + 2, y, 12, 5, ColorBrightness(frame, -0.4f));
        for (int b = 0; b < 5; b++) rect(im, px + 3 + b * 2, y + (b % 2), 2, 5 - (b % 2), books[(b + shelf) % 4]);
    }
}

static void tile_pot(Image *im, int px, int py)
{
    rect(im, px + 4, py + 14, 8, 2, SHADOW);
    rect(im, px + 5, py + 9, 6, 6, (Color){ 180, 90, 50, 255 });
    rect(im, px + 4, py + 9, 8, 2, (Color){ 200, 110, 70, 255 });
    ImageDrawCircle(im, px + 8, py + 5, 4, LEAF);
    ImageDrawCircle(im, px + 7, py + 4, 2, LEAF_HI);
}

#define SLOT(i) ((i) % TILESET_COLS) * T, ((i) / TILESET_COLS) * T

static void gen_tileset(void)
{
    Image im = GenImageColor(TILESET_COLS * T, TILESET_ROWS * T, CLEAR);

    /* Row 0-1: ground (opaque) */
    tile_grass(&im, SLOT(0), 1);
    tile_grass(&im, SLOT(1), 2);
    tile_path(&im, SLOT(2));
    tile_floor(&im, SLOT(3));
    for (int f = 0; f < 4; f++) tile_water(&im, SLOT(4 + f), f);
    tile_wall(&im, SLOT(8));
    tile_roof(&im, SLOT(9));
    tile_door(&im, SLOT(10));

    /* Row 2: decor (transparent) */
    tile_flowers(&im, SLOT(16));
    tile_bush_tree(&im, SLOT(17));
    /* 18 = tall tree trunk, 23 = its canopy (below) */
    tile_fence(&im, SLOT(19));
    tile_table(&im, SLOT(20));
    tile_bookshelf(&im, SLOT(21));
    tile_pot(&im, SLOT(22));
    tall_tree(&im, SLOT(23), SLOT(18));

    save(im, "tilesets/world.png");
    UnloadImage(im);
}

/* ------------------------------------------------------------------ */
/* Sprites                                                            */
/* ------------------------------------------------------------------ */

static void person_frame(Image *im, int x, int y, Color body, int dir, int step)
{
    Color skin = { 240, 200, 160, 255 };
    Color hair = ColorBrightness(body, -0.45f);
    Color legs = { 50, 50, 70, 255 };

    rect(im, x + 4, y + 14, 8, 2, SHADOW);
    rect(im, x + 5, y + 12 + (step > 0), 2, 3 - (step > 0), legs);
    rect(im, x + 9, y + 12 + (step < 0), 2, 3 - (step < 0), legs);
    rect(im, x + 4, y + 7, 8, 6, body);
    rect(im, x + 4, y + 7, 8, 1, ColorBrightness(body, 0.2f));
    rect(im, x + 4, y + 1, 8, 7, skin);
    rect(im, x + 4, y, 8, 3, hair);

    switch (dir) {
    case 0: /* down */
        rect(im, x + 6, y + 4, 1, 2, BLACK);
        rect(im, x + 9, y + 4, 1, 2, BLACK);
        break;
    case 1: /* left */
        rect(im, x + 9, y + 1, 3, 6, hair);
        rect(im, x + 5, y + 4, 1, 2, BLACK);
        break;
    case 2: /* right */
        rect(im, x + 4, y + 1, 3, 6, hair);
        rect(im, x + 10, y + 4, 1, 2, BLACK);
        break;
    case 3: /* up */
        rect(im, x + 4, y + 1, 8, 6, hair);
        break;
    }
}

static void gen_character(const char *name, Color body)
{
    static const int steps[3] = { -1, 0, 1 };
    Image im = GenImageColor(3 * T, 4 * T, CLEAR);
    for (int dir = 0; dir < 4; dir++)
        for (int f = 0; f < 3; f++) person_frame(&im, f * T, dir * T, body, dir, steps[f]);
    char rel[128];
    snprintf(rel, sizeof rel, "sprites/%s.png", name);
    save(im, rel);
    UnloadImage(im);
}

static void gen_objects(void)
{
    Image im = GenImageColor(T, T, CLEAR);
    Color wood = { 150, 90, 40, 255 };
    rect(&im, 2, 13, 12, 2, SHADOW);
    rect(&im, 2, 5, 12, 9, wood);
    rect(&im, 2, 5, 12, 3, ColorBrightness(wood, 0.2f));
    rect(&im, 2, 8, 12, 1, ColorBrightness(wood, -0.4f));
    rect(&im, 7, 7, 2, 3, GOLD);
    save(im, "sprites/chest.png");
    UnloadImage(im);

    im = GenImageColor(T, T, CLEAR);
    Color sign = { 180, 130, 80, 255 };
    rect(&im, 5, 14, 6, 2, SHADOW);
    rect(&im, 7, 9, 2, 6, ColorBrightness(sign, -0.3f));
    rect(&im, 2, 3, 12, 7, sign);
    line(&im, 4, 5, 11, 5, ColorBrightness(sign, -0.4f));
    line(&im, 4, 7, 9, 7, ColorBrightness(sign, -0.4f));
    save(im, "sprites/sign.png");
    UnloadImage(im);

    im = GenImageColor(T, T, CLEAR);
    Color iron = { 80, 80, 90, 255 };
    rect(&im, 0, 2, 16, 2, iron);
    rect(&im, 0, 12, 16, 2, iron);
    for (int i = 1; i < 16; i += 4) rect(&im, i, 1, 2, 14, iron);
    rect(&im, 6, 6, 4, 4, GOLD);
    save(im, "sprites/gate.png");
    UnloadImage(im);
}

static void gen_item_icons(void)
{
    Image im = GenImageColor(4 * T, T, CLEAR);
    /* 0: key */
    Color iron = { 150, 140, 130, 255 };
    ImageDrawCircle(&im, 4, 8, 3, iron);
    ImageDrawCircle(&im, 4, 8, 1, CLEAR);
    rect(&im, 7, 7, 7, 2, iron);
    rect(&im, 11, 9, 1, 2, iron);
    rect(&im, 13, 9, 1, 3, iron);
    /* 1: potion */
    int px = T;
    rect(&im, px + 7, 2, 2, 3, (Color){ 170, 120, 80, 255 });
    rect(&im, px + 6, 5, 4, 2, (Color){ 200, 220, 230, 255 });
    ImageDrawCircle(&im, px + 8, 10, 4, (Color){ 200, 220, 230, 255 });
    ImageDrawCircle(&im, px + 8, 10, 3, (Color){ 210, 40, 60, 255 });
    rect(&im, px + 6, 8, 1, 2, RAYWHITE);
    /* 2: herb */
    px = 2 * T;
    line(&im, px + 8, 14, px + 8, 6, (Color){ 60, 110, 40, 255 });
    ImageDrawCircle(&im, px + 5, 6, 3, (Color){ 80, 170, 60, 255 });
    ImageDrawCircle(&im, px + 11, 8, 3, (Color){ 80, 170, 60, 255 });
    ImageDrawCircle(&im, px + 8, 3, 2, (Color){ 110, 200, 80, 255 });
    /* 3: fish */
    px = 3 * T;
    Color scale = { 90, 150, 200, 255 };
    ImageDrawCircle(&im, px + 7, 8, 4, scale);
    rect(&im, px + 3, 6, 8, 5, scale);
    rect(&im, px + 11, 5, 2, 2, scale);
    rect(&im, px + 11, 10, 2, 2, scale);
    rect(&im, px + 12, 7, 2, 3, scale);
    rect(&im, px + 4, 7, 1, 1, BLACK);
    save(im, "sprites/items.png");
    UnloadImage(im);
}

/* 48x48 dialogue portraits: sprites/faces/<name>.png and <name>_happy.png */
static void face(Image *im, Color body, Color hair, bool happy, bool beard)
{
    Color skin = { 240, 200, 160, 255 }, skinDark = { 215, 170, 130, 255 };
    Color eye = { 40, 30, 40, 255 };
    /* shoulders */
    ImageDrawCircle(im, 24, 54, 18, body);
    rect(im, 20, 36, 8, 6, skinDark);                       /* neck */
    /* hair behind the head */
    ImageDrawCircle(im, 24, 21, 15, hair);
    rect(im, 9, 21, 30, 14, hair);
    /* head */
    ImageDrawCircle(im, 24, 24, 12, skin);
    rect(im, 13, 22, 22, 9, skin);
    rect(im, 11, 23, 2, 5, skinDark);                       /* ears */
    rect(im, 35, 23, 2, 5, skinDark);
    /* fringe */
    rect(im, 12, 10, 24, 6, hair);
    rect(im, 12, 16, 6, 4, hair);
    rect(im, 30, 16, 6, 3, hair);
    /* eyes & brows */
    if (happy) {
        line(im, 17, 25, 19, 23, eye); line(im, 19, 23, 21, 25, eye);   /* ^ ^ */
        line(im, 27, 25, 29, 23, eye); line(im, 29, 23, 31, 25, eye);
        rect(im, 15, 28, 4, 2, (Color){ 240, 150, 150, 255 });         /* blush */
        rect(im, 29, 28, 4, 2, (Color){ 240, 150, 150, 255 });
    } else {
        rect(im, 18, 23, 2, 3, eye);
        rect(im, 28, 23, 2, 3, eye);
        rect(im, 17, 20, 4, 1, ColorBrightness(hair, -0.2f));
        rect(im, 27, 20, 4, 1, ColorBrightness(hair, -0.2f));
    }
    rect(im, 23, 27, 2, 2, skinDark);                       /* nose */
    /* mouth */
    Color lip = { 170, 80, 80, 255 };
    if (happy) { rect(im, 21, 31, 6, 1, lip); rect(im, 20, 30, 1, 1, lip); rect(im, 27, 30, 1, 1, lip); rect(im, 22, 32, 4, 1, (Color){ 200, 110, 110, 255 }); }
    else rect(im, 22, 31, 4, 1, lip);
    if (beard) {
        ImageDrawCircle(im, 24, 33, 6, hair);
        rect(im, 18, 30, 12, 4, hair);
        if (happy) rect(im, 21, 31, 6, 1, lip); else rect(im, 22, 31, 4, 1, lip);
    }
}

static void gen_face(const char *name, Color body, Color hair, bool beard)
{
    for (int happy = 0; happy < 2; happy++) {
        Image im = GenImageColor(48, 48, CLEAR);
        face(&im, body, hair, happy, beard);
        char rel[128];
        snprintf(rel, sizeof rel, happy ? "sprites/faces/%s_happy.png" : "sprites/faces/%s.png", name);
        save(im, rel);
        UnloadImage(im);
    }
}

/* ------------------------------------------------------------------ */
/* Audio: tiny synthesizer for placeholder sound effects and music    */
/* ------------------------------------------------------------------ */

#define SR 22050
enum { WAVE_SQUARE, WAVE_PULSE, WAVE_TRIANGLE, WAVE_NOISE };

static float osc(int wave, float phase)
{
    switch (wave) {
    case WAVE_SQUARE:   return phase < 0.5f ? 1.0f : -1.0f;
    case WAVE_PULSE:    return phase < 0.25f ? 1.0f : -1.0f;
    case WAVE_TRIANGLE: return 4.0f * fabsf(phase - 0.5f) - 1.0f;
    default:            return (float)GetRandomValue(-1000, 1000) / 1000.0f;
    }
}

static float midi_hz(int n) { return 440.0f * powf(2.0f, (n - 69) / 12.0f); }

/* Adds one note to a float buffer with a short attack and a decaying release. */
static void tone(float *buf, int total, float start, float dur, float hz, int wave, float vol, float decay)
{
    int a = (int)(start * SR), n = (int)(dur * SR);
    float phase = 0;
    for (int i = 0; i < n && a + i < total; i++) {
        float t = (float)i / SR;
        float env = fminf(1.0f, t / 0.005f) * expf(-t * decay);
        float tail = (float)(n - i) / (SR * 0.02f);       /* 20 ms fade-out avoids clicks */
        if (tail < 1) env *= tail;
        buf[a + i] += osc(wave, phase) * vol * env;
        phase += hz / SR;
        if (phase >= 1) phase -= 1;
    }
}

static void export_audio(float *buf, int total, const char *rel)
{
    short *pcm = malloc(sizeof(short) * (size_t)total);
    for (int i = 0; i < total; i++) {
        float v = buf[i];
        if (v > 1) v = 1;
        if (v < -1) v = -1;
        pcm[i] = (short)(v * 30000);
    }
    Wave w = { .frameCount = (unsigned)total, .sampleRate = SR, .sampleSize = 16, .channels = 1, .data = pcm };
    char path[512];
    snprintf(path, sizeof path, "%s/%s", ASSETS_PATH, rel);
    const char *dir = GetDirectoryPath(path);
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    if (ExportWave(w, path)) printf("wrote %s\n", path);
    else fprintf(stderr, "failed to write %s\n", path);
    free(pcm);
}

static void gen_sfx(void)
{
    struct { const char *name; float len; } fx[] = {
        { "blip", 0.04f }, { "cursor", 0.05f }, { "confirm", 0.12f }, { "cancel", 0.12f },
        { "chest", 0.40f }, { "door", 0.30f }, { "coin", 0.35f },
    };
    for (int k = 0; k < (int)(sizeof fx / sizeof fx[0]); k++) {
        int total = (int)(fx[k].len * SR);
        float *b = calloc((size_t)total, sizeof(float));
        switch (k) {
        case 0: tone(b, total, 0, 0.035f, 1250, WAVE_SQUARE, 0.12f, 60); break;
        case 1: tone(b, total, 0, 0.045f, 880, WAVE_TRIANGLE, 0.35f, 40); break;
        case 2: tone(b, total, 0, 0.05f, 660, WAVE_PULSE, 0.18f, 20); tone(b, total, 0.05f, 0.07f, 990, WAVE_PULSE, 0.18f, 20); break;
        case 3: tone(b, total, 0, 0.05f, 520, WAVE_PULSE, 0.18f, 20); tone(b, total, 0.05f, 0.07f, 390, WAVE_PULSE, 0.18f, 20); break;
        case 4: for (int i = 0; i < 4; i++) tone(b, total, i * 0.06f, 0.16f, midi_hz(72 + (int[]){ 0, 4, 7, 12 }[i]), WAVE_TRIANGLE, 0.3f, 8); break;
        case 5: tone(b, total, 0, 0.25f, 0, WAVE_NOISE, 0.25f, 18); tone(b, total, 0, 0.18f, 90, WAVE_SQUARE, 0.2f, 20); break;
        case 6: tone(b, total, 0, 0.07f, 988, WAVE_SQUARE, 0.22f, 6); tone(b, total, 0.07f, 0.28f, 1319, WAVE_SQUARE, 0.22f, 9); break;
        }
        export_audio(b, total, TextFormat("audio/sfx/%s.wav", fx[k].name));
        free(b);
    }
}

/* 8 bars of eighth notes (0 = rest). Each note holds until the next one (max 4 eighths). */
static void gen_track(const char *name, int bpm, const int *melody, int melodyWave, float melodyVol,
                      const int *bassRoots, int bassWave, bool hats)
{
    float eighth = 60.0f / bpm / 2;
    int steps = 64, total = (int)(steps * eighth * SR);
    float *b = calloc((size_t)total, sizeof(float));
    for (int i = 0; i < steps; i++) {
        if (!melody[i]) continue;
        int len = 1;
        while (i + len < steps && !melody[i + len] && len < 4) len++;
        tone(b, total, i * eighth, len * eighth, midi_hz(melody[i]), melodyWave, melodyVol, 2.5f);
    }
    for (int bar = 0; bar < 8; bar++)          /* bass: root and fifth on the beats */
        for (int beat = 0; beat < 4; beat++) {
            int n = bassRoots[bar] + (beat % 2 ? 7 : 0);
            tone(b, total, (bar * 8 + beat * 2) * eighth, 2 * eighth * 0.95f, midi_hz(n), bassWave, 0.28f, 1.5f);
        }
    if (hats)
        for (int i = 1; i < steps; i += 2) tone(b, total, i * eighth, 0.03f, 0, WAVE_NOISE, 0.05f, 60);
    export_audio(b, total, TextFormat("audio/music/%s.qoa", name));
    free(b);
}

static void gen_music(void)
{
    static const int village[64] = {
        72,0,76,79, 76,0,74,72,  74,0,72,69, 67,0,0,0,  72,0,76,79, 81,0,79,76,  74,0,76,74, 72,0,0,0,
        69,0,72,74, 76,0,74,72,  74,0,76,79, 76,0,0,0,  72,0,74,76, 79,0,76,74,  72,0,67,0, 72,0,0,0 };
    static const int villageBass[8] = { 48, 43, 48, 43, 45, 41, 43, 48 };
    static const int home[64] = {
        67,0,0,72, 71,0,67,0,  69,0,0,0, 64,0,0,0,  65,0,0,69, 67,0,64,0,  62,0,0,0, 0,0,0,0,
        67,0,0,72, 74,0,72,0,  71,0,0,0, 67,0,0,0,  65,0,64,0, 62,0,64,0,  60,0,0,0, 0,0,0,0 };
    static const int homeBass[8] = { 48, 45, 41, 43, 48, 43, 41, 48 };
    static const int title[64] = {
        60,0,64,0, 67,0,72,0,  71,0,67,0, 64,0,0,0,  65,0,69,0, 72,0,77,0,  76,0,72,0, 67,0,0,0,
        69,0,72,0, 76,0,81,0,  79,0,76,0, 72,0,0,0,  74,0,72,0, 71,0,74,0,  72,0,0,0, 0,0,0,0 };
    static const int titleBass[8] = { 48, 43, 41, 48, 45, 40, 43, 48 };
    gen_track("village", 120, village, WAVE_PULSE, 0.16f, villageBass, WAVE_TRIANGLE, true);
    gen_track("home", 84, home, WAVE_TRIANGLE, 0.30f, homeBass, WAVE_TRIANGLE, false);
    gen_track("title", 96, title, WAVE_SQUARE, 0.13f, titleBass, WAVE_TRIANGLE, false);
}

int main(void)
{
    gen_tileset();
    gen_character("player", (Color){ 200, 60, 60, 255 });
    gen_character("elder", (Color){ 120, 80, 160, 255 });
    gen_character("mom", (Color){ 200, 120, 160, 255 });
    gen_character("fisher", (Color){ 60, 140, 180, 255 });
    gen_character("villager", (Color){ 220, 150, 50, 255 });
    gen_character("guard", (Color){ 90, 100, 130, 255 });
    gen_character("merchant", (Color){ 70, 150, 110, 255 });
    gen_objects();
    gen_item_icons();
    gen_face("mom", (Color){ 200, 120, 160, 255 }, (Color){ 110, 60, 50, 255 }, false);
    gen_face("elder", (Color){ 120, 80, 160, 255 }, (Color){ 200, 200, 205, 255 }, true);
    gen_face("merchant", (Color){ 70, 150, 110, 255 }, (Color){ 60, 40, 30, 255 }, false);
    gen_face("fisher", (Color){ 60, 140, 180, 255 }, (Color){ 30, 70, 90, 255 }, false);
    SetRandomSeed(1234);  /* deterministic noise */
    gen_sfx();
    gen_music();
    return 0;
}
