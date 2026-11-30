/*
 * tilegen: the "world" tileset (assets/tilesets/world.png + world.tileset).
 *
 * 16 tiles per row. Rows 0-5 hold autotile terrains (2x3 blocks: single, inner corners, then a
 * 2x2 area of edges, see core/tileset.h); rows 6+ hold single tiles. Everything is drawn from
 * code so it can be regenerated; replace the PNG with hand-drawn art in the same layout.
 */
#include "assetgen.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLS 16
#define ROWS 12

/* ------------------------------------------------------------------ */
/* Palette                                                            */
/* ------------------------------------------------------------------ */

static const Color GRASS   = { 92, 168, 72, 255 };
static const Color PATH    = { 198, 166, 110, 255 };
static const Color SAND    = { 226, 206, 150, 255 };
static const Color DIRT    = { 140, 100, 64, 255 };
static const Color WOOD    = { 150, 104, 64, 255 };
static const Color WATER   = { 60, 110, 200, 255 };
static const Color STONE   = { 170, 160, 150, 255 };
static const Color ROOF    = { 160, 60, 50, 255 };
static const Color SLATE   = { 70, 90, 130, 255 };
static const Color LEAF    = { 40, 110, 50, 255 };
static const Color LEAF_HI = { 60, 140, 64, 255 };
static const Color PINE    = { 30, 90, 60, 255 };
static const Color BARK    = { 100, 64, 36, 255 };
static const Color PLANK   = { 176, 128, 80, 255 };
static const Color IRON    = { 70, 70, 80, 255 };
static const Color GLASS   = { 120, 170, 220, 255 };
static const Color PLASTER = { 226, 214, 186, 255 };
static const Color RUG     = { 160, 40, 50, 255 };
static const Color TRIM    = { 220, 180, 70, 255 };

static Color shade(Color c, float f) { return ColorBrightness(c, f); }

static void ellipse(Image *im, int cx, int cy, int rx, int ry, Color c)
{
    for (int y = -ry; y <= ry; y++)
        for (int x = -rx; x <= rx; x++)
            if ((float)(x * x) / (rx * rx) + (float)(y * y) / (ry * ry) <= 1.0f) dot(im, cx + x, cy + y, c);
}

static Color grass_px(int lx, int ly, int seed)
{
    unsigned h = hash2(lx + seed * 17, ly + seed * 31);
    unsigned up = hash2(lx + seed * 17, ly - 1 + seed * 31);
    if (h % 19 == 0 || up % 19 == 0) return shade(GRASS, -0.2f);
    if (h % 37 == 5) return shade(GRASS, 0.12f);
    return GRASS;
}

/* ------------------------------------------------------------------ */
/* Autotile terrains                                                  */
/* ------------------------------------------------------------------ */

typedef struct {
    int lx, ly;                   /* pixel inside its 16x16 tile */
    int up, down, left, right;    /* straight distance to the terrain's edge (99: none nearby) */
    float dist;                   /* distance to the edge, square outer corners */
    float round;                  /* like dist, with rounded outer corners (<= 0: outside) */
    int frame;
} TPx;

/* Returns false for a transparent pixel. */
typedef bool (*TerrainFn)(const TPx *t, Color *out);

#define CANVAS 64
#define REACH 8

static bool canvas_in(const bool *mask, int x, int y)
{
    if (x < 0 || y < 0 || x >= CANVAS || y >= CANVAS) return false;
    return mask[y * CANVAS + x];
}

static int ray(const bool *mask, int x, int y, int dx, int dy)
{
    for (int k = 1; k <= REACH; k++)
        if (!canvas_in(mask, x + dx * k, y + dy * k)) return k;
    return 99;
}

/* Renders the w x h pixels at canvas (cx, cy) into the image at (ix, iy). */
static void render_part(Image *im, const bool *mask, int cx, int cy, int w, int h, int ix, int iy,
                        TerrainFn fn, int frame)
{
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int mx = cx + x, my = cy + y;
            TPx t = { .lx = x % T, .ly = y % T, .frame = frame };
            t.up = ray(mask, mx, my, 0, -1);
            t.down = ray(mask, mx, my, 0, 1);
            t.left = ray(mask, mx, my, -1, 0);
            t.right = ray(mask, mx, my, 1, 0);
            float best = 99;
            for (int dy = -REACH; dy <= REACH; dy++)
                for (int dx = -REACH; dx <= REACH; dx++)
                    if (!canvas_in(mask, mx + dx, my + dy)) {
                        float d = sqrtf((float)(dx * dx + dy * dy));
                        if (d < best) best = d;
                    }
            t.dist = best;
            const float R = 6;
            int dv = t.up < t.down ? t.up : t.down, dh = t.left < t.right ? t.left : t.right;
            if (dv < R && dh < R) t.round = R - sqrtf((R - dv) * (R - dv) + (R - dh) * (R - dh));
            else t.round = best;
            Color c;
            if (fn(&t, &c)) dot(im, ix + x, iy + y, c);
        }
}

/* Draws a 2x3 autotile block with its top-left tile at slot (col, row). */
static void autotile(Image *im, int col, int row, TerrainFn fn, int frame)
{
    static bool mask[CANVAS * CANVAS];
    int ox = col * T, oy = row * T;

    /* single tile: a 16x16 island */
    memset(mask, 0, sizeof mask);
    for (int y = 16; y < 32; y++) for (int x = 16; x < 32; x++) mask[y * CANVAS + x] = true;
    render_part(im, mask, 16, 16, T, T, ox, oy, fn, frame);

    /* inner corners: surrounded except for the four diagonal neighbors */
    memset(mask, 0, sizeof mask);
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 48; x++) {
            bool corner = (x < 16 || x >= 32) && (y < 16 || y >= 32);
            mask[y * CANVAS + x] = !corner;
        }
    render_part(im, mask, 16, 16, T, T, ox + T, oy, fn, frame);

    /* 2x2 area: outer corners, edges, center */
    memset(mask, 0, sizeof mask);
    for (int y = 16; y < 48; y++) for (int x = 16; x < 48; x++) mask[y * CANVAS + x] = true;
    render_part(im, mask, 16, 16, 2 * T, 2 * T, ox, oy + T, fn, frame);
}

static float jitter(const TPx *t, int salt) { return (float)(hash2(t->lx * 3 + salt, t->ly * 5 - salt) % 3) * 0.45f - 0.45f; }

static int g_waterFrame;

static bool water_fn(const TPx *t, Color *c)
{
    float e = t->round + jitter(t, 1) * 0.6f;
    if (e < 1.2f) { *c = grass_px(t->lx, t->ly, 1); return true; }
    if (e < 2.6f) { *c = (t->ly + t->lx) % 3 ? (Color){ 112, 86, 56, 255 } : (Color){ 96, 74, 48, 255 }; return true; }
    if (e < 3.6f) { *c = (Color){ 150, 196, 236, 255 }; return true; }
    if (e < 5.0f) { *c = shade(WATER, 0.12f); return true; }
    *c = WATER;
    int s = g_waterFrame * 4;
    if (t->ly == 4 && ((t->lx - s) & 15) < 4) *c = shade(WATER, 0.28f);
    if (t->ly == 11 && ((t->lx - s + 8) & 15) < 4) *c = shade(WATER, 0.28f);
    return true;
}

/* Ground that frays into grass at its edges. */
static bool soft_ground(const TPx *t, Color *c, Color base, int salt)
{
    float e = t->round + jitter(t, salt);
    if (e < 1.5f) { *c = grass_px(t->lx, t->ly, 1); return true; }
    if (e < 2.4f) { *c = shade(base, -0.18f); return true; }
    unsigned h = hash2(t->lx + salt, t->ly * 3 + salt);
    *c = base;
    if (h % 23 == 0) *c = shade(base, -0.16f);
    else if (h % 29 == 0) *c = shade(base, 0.12f);
    return true;
}

static bool path_fn(const TPx *t, Color *c) { return soft_ground(t, c, PATH, 3); }
static bool sand_fn(const TPx *t, Color *c) { return soft_ground(t, c, SAND, 5); }
static bool dirt_fn(const TPx *t, Color *c) { return soft_ground(t, c, DIRT, 7); }

static bool cobble_fn(const TPx *t, Color *c)
{
    float e = t->round;
    if (e < 1.0f) { *c = grass_px(t->lx, t->ly, 1); return true; }
    if (e < 2.0f) { *c = shade(STONE, -0.45f); return true; }
    int row = t->ly / 4, x = (t->lx + (row % 2) * 2) % 4, y = t->ly % 4;
    Color stone = shade(STONE, (float)(hash2((t->lx + (row % 2) * 2) / 4, row) % 3) * 0.06f - 0.04f);
    if (x == 3 || y == 3) *c = shade(STONE, -0.35f);
    else if (x == 0 && y == 0) *c = shade(stone, 0.15f);
    else *c = stone;
    return true;
}

static bool tilled_fn(const TPx *t, Color *c)
{
    float e = t->round + jitter(t, 9) * 0.5f;
    if (e < 1.2f) { *c = grass_px(t->lx, t->ly, 1); return true; }
    if (e < 2.2f) { *c = shade(DIRT, -0.35f); return true; }
    int y = t->ly % 4;
    *c = y == 0 ? shade(DIRT, 0.15f) : y == 3 ? shade(DIRT, -0.3f) : shade(DIRT, -0.08f);
    return true;
}

static bool roof_fn_base(const TPx *t, Color *c, Color base)
{
    if (t->down == 1) { *c = shade(base, -0.6f); return true; }                  /* eave shadow */
    if (t->down <= 3) { *c = shade(base, -0.25f); return true; }                 /* eave trim */
    if (t->left == 1 || t->right == 1) { *c = shade(base, -0.5f); return true; } /* gable */
    if (t->left == 2 || t->right == 2) { *c = shade(base, 0.2f); return true; }
    if (t->up == 1) { *c = shade(base, -0.45f); return true; }                   /* ridge */
    if (t->up == 2) { *c = shade(base, 0.3f); return true; }
    if (t->dist < 1.5f) { *c = shade(base, -0.5f); return true; }                /* inner corner */
    if (t->dist < 2.5f) { *c = shade(base, 0.2f); return true; }
    int row = t->ly / 4;
    if (t->ly % 4 == 3) *c = shade(base, -0.3f);
    else if ((t->lx + row * 3) % 6 == 0) *c = shade(base, -0.18f);
    else if (t->ly % 4 == 0) *c = shade(base, 0.12f);
    else *c = base;
    return true;
}

static bool roof_fn(const TPx *t, Color *c) { return roof_fn_base(t, c, ROOF); }
static bool slate_fn(const TPx *t, Color *c) { return roof_fn_base(t, c, SLATE); }

static bool rug_fn(const TPx *t, Color *c)
{
    float e = t->dist;
    if (e < 1.5f) { *c = shade(RUG, -0.45f); return true; }
    if (e < 2.5f) { *c = TRIM; return true; }
    if (e < 3.5f) { *c = shade(RUG, -0.15f); return true; }
    int dx = abs(t->lx - 8), dy = abs(t->ly - 8);
    *c = (dx + dy) % 6 == 0 ? shade(TRIM, -0.15f) : RUG;
    return true;
}

static bool hedge_fn(const TPx *t, Color *c)
{
    float e = t->round + jitter(t, 11) * 0.7f;
    if (e < 1.0f) return false;
    if (e < 2.0f) { *c = shade(LEAF, -0.45f); return true; }
    unsigned h = hash2(t->lx * 7, t->ly * 13);
    Color base = t->down <= 4 ? shade(LEAF, -0.22f) : LEAF;
    *c = h % 5 == 0 ? shade(base, 0.25f) : h % 7 == 0 ? shade(base, -0.2f) : base;
    return true;
}

static bool tallgrass_fn(const TPx *t, Color *c)
{
    float e = t->round + jitter(t, 13);
    if (e < 1.6f) return false;
    int blade = (t->lx + (t->ly / 4) * 2) % 4;
    Color dark = { 50, 120, 50, 255 };
    if (t->ly % 4 == 3) *c = dark;
    else if (blade == 0) *c = (Color){ 120, 190, 80, 255 };
    else if (blade == 2) *c = (Color){ 70, 145, 60, 255 };
    else *c = (Color){ 84, 160, 66, 255 };
    return true;
}

static bool rock_fn(const TPx *t, Color *c)
{
    float e = t->round + jitter(t, 15) * 0.6f;
    if (e < 1.0f) return false;
    Color rock = { 140, 128, 112, 255 };
    if (e < 2.0f) { *c = shade(rock, -0.55f); return true; }
    if (t->down <= 5) { /* cliff face */
        *c = t->lx % 4 == 1 ? shade(rock, -0.6f) : shade(rock, -0.35f);
        if (t->down == 5) *c = shade(rock, 0.25f);
        if (t->down == 1) *c = shade(rock, -0.7f);
        return true;
    }
    unsigned h = hash2(t->lx * 5 + 1, t->ly * 9 + 2);
    *c = h % 9 == 0 ? shade(rock, -0.25f) : h % 11 == 0 ? shade(rock, 0.18f) : rock;
    return true;
}

/* ------------------------------------------------------------------ */
/* Single tiles                                                       */
/* ------------------------------------------------------------------ */

static void tile_grass(Image *im, int px, int py, int v)
{
    for (int y = 0; y < T; y++)
        for (int x = 0; x < T; x++) dot(im, px + x, py + y, grass_px(x, y, v + 1));
    if (v == 3) dot(im, px + 11, py + 4, (Color){ 240, 220, 80, 255 });
}

static void tile_floor(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px, py, T, T, WOOD);
    Color dark = shade(WOOD, -0.2f);
    for (int i = 0; i < T; i += 4) line(im, px, py + i, px + T - 1, py + i, dark);
    line(im, px + 5, py, px + 5, py + 3, dark);
    line(im, px + 12, py + 4, px + 12, py + 7, dark);
    line(im, px + 2, py + 8, px + 2, py + 11, dark);
    line(im, px + 9, py + 12, px + 9, py + 15, dark);
}

static void tile_stonefloor(Image *im, int px, int py, int v)
{
    (void)v;
    Color base = { 150, 148, 150, 255 };
    rect(im, px, py, T, T, base);
    for (int q = 0; q < 4; q++) {
        int x = px + (q % 2) * 8, y = py + (q / 2) * 8;
        rect(im, x, y, 8, 1, shade(base, -0.3f));
        rect(im, x, y, 1, 8, shade(base, -0.3f));
        rect(im, x + 1, y + 1, 6, 1, shade(base, 0.15f));
        if (q == 1 || q == 2) rect(im, x + 2, y + 3, 4, 3, shade(base, -0.06f));
    }
}

static void tile_wall(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px, py, T, T, STONE);
    Color dark = shade(STONE, -0.2f);
    for (int row = 0; row < 4; row++) {
        int y = py + row * 4;
        line(im, px, y, px + T - 1, y, dark);
        for (int x = (row % 2) ? 4 : 0; x < T; x += 8) line(im, px + x, y, px + x, y + 3, dark);
    }
}

static void tile_woodwall(Image *im, int px, int py, int v)
{
    (void)v;
    Color log = { 140, 92, 54, 255 };
    rect(im, px, py, T, T, log);
    for (int y = 0; y < T; y += 4) {
        rect(im, px, py + y, T, 1, shade(log, 0.18f));
        rect(im, px, py + y + 3, T, 1, shade(log, -0.35f));
    }
    rect(im, px, py, 1, T, shade(log, -0.25f));
}

static void window_in(Image *im, int px, int py, Color frame)
{
    rect(im, px + 3, py + 3, 10, 9, frame);
    rect(im, px + 4, py + 4, 8, 7, GLASS);
    rect(im, px + 4, py + 4, 3, 2, shade(GLASS, 0.35f));
    rect(im, px + 7, py + 4, 1, 7, frame);
    rect(im, px + 4, py + 7, 8, 1, frame);
    rect(im, px + 2, py + 12, 12, 2, shade(frame, 0.2f));
}

static void tile_wall_window(Image *im, int px, int py, int v) { tile_wall(im, px, py, v); window_in(im, px, py, (Color){ 90, 60, 40, 255 }); }
static void tile_woodwall_window(Image *im, int px, int py, int v) { tile_woodwall(im, px, py, v); window_in(im, px, py, (Color){ 70, 46, 28, 255 }); }

static void door_in(Image *im, int px, int py)
{
    Color d = { 110, 70, 40, 255 };
    rect(im, px + 2, py, 12, 16, shade(d, -0.3f));
    rect(im, px + 3, py + 1, 10, 15, d);
    for (int x = 5; x < 13; x += 3) rect(im, px + x, py + 1, 1, 15, shade(d, -0.15f));
    rect(im, px + 10, py + 8, 2, 2, GOLD);
}

static void tile_door(Image *im, int px, int py, int v) { tile_wall(im, px, py, v); door_in(im, px, py); }
static void tile_wooddoor(Image *im, int px, int py, int v) { tile_woodwall(im, px, py, v); door_in(im, px, py); }

static void tile_interior_wall(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px, py, T, 11, PLASTER);
    for (int i = 0; i < 6; i++) {
        unsigned h = hash2(i, 77);
        dot(im, px + (int)(h % 16), py + (int)((h >> 5) % 10), shade(PLASTER, -0.06f));
    }
    rect(im, px, py + 10, T, 1, shade(WOOD, -0.3f));
    rect(im, px, py + 11, T, 5, WOOD);
    for (int x = 0; x < T; x += 4) rect(im, px + x, py + 11, 1, 5, shade(WOOD, -0.25f));
    rect(im, px, py + 15, T, 1, shade(WOOD, -0.45f));
}

static void tile_bridge(Image *im, int px, int py, int v)
{
    bool vertical = v == 1;
    for (int i = 0; i < T; i++) {
        Color c = i % 4 == 3 ? shade(PLANK, -0.3f) : (i % 4 == 0 ? shade(PLANK, 0.1f) : PLANK);
        if (vertical) rect(im, px + 1, py + i, 14, 1, c);
        else rect(im, px + i, py + 1, 1, 14, c);
    }
    Color rail = shade(PLANK, -0.45f);
    if (vertical) { rect(im, px, py, 2, T, rail); rect(im, px + 14, py, 2, T, rail); }
    else { rect(im, px, py, T, 2, rail); rect(im, px, py + 14, T, 2, rail); rect(im, px, py + 16 - 3, T, 1, (Color){ 0, 0, 0, 50 }); }
}

static void tile_stairs(Image *im, int px, int py, int v)
{
    (void)v;
    for (int s = 0; s < 4; s++) {
        Color c = shade(STONE, -0.1f * s);
        rect(im, px, py + s * 4, T, 4, c);
        rect(im, px, py + s * 4, T, 1, shade(c, 0.25f));
        rect(im, px, py + s * 4 + 3, T, 1, shade(c, -0.35f));
    }
    rect(im, px, py, 1, T, shade(STONE, -0.4f));
    rect(im, px + 15, py, 1, T, shade(STONE, -0.4f));
}

/* --- decor --- */

static void tile_flowers(Image *im, int px, int py, int v)
{
    Color petals[] = { { 240, 220, 80, 255 }, { 240, 120, 160, 255 }, RAYWHITE, { 150, 120, 230, 255 } };
    int pos[2][5][2] = { { { 2, 3 }, { 10, 2 }, { 6, 8 }, { 12, 11 }, { 3, 12 } },
                         { { 4, 2 }, { 12, 5 }, { 2, 9 }, { 8, 12 }, { 13, 13 } } };
    for (int i = 0; i < 5; i++) {
        int x = px + pos[v][i][0], y = py + pos[v][i][1];
        rect(im, x, y + 2, 1, 2, shade(GRASS, -0.3f));
        rect(im, x - 1, y, 2, 2, petals[(i + v) % 4]);
    }
}

static void tile_tuft(Image *im, int px, int py, int v)
{
    Color dark = shade(GRASS, -0.3f), light = shade(GRASS, 0.18f);
    int spots[2][3][2] = { { { 3, 5 }, { 10, 10 }, { 12, 3 } }, { { 6, 8 }, { 2, 12 }, { 11, 6 } } };
    for (int i = 0; i < 3; i++) {
        int x = px + spots[v][i][0], y = py + spots[v][i][1];
        line(im, x, y, x - 1, y - 3, dark);
        line(im, x + 1, y, x + 1, y - 4, light);
        line(im, x + 2, y, x + 3, y - 3, dark);
    }
}

static void tile_rock(Image *im, int px, int py, int v)
{
    (void)v;
    Color rock = { 140, 136, 130, 255 };
    rect(im, px + 2, py + 12, 12, 3, SHADOW);
    ImageDrawCircle(im, px + 8, py + 9, 6, shade(rock, -0.3f));
    ImageDrawCircle(im, px + 8, py + 8, 5, rock);
    ImageDrawCircle(im, px + 6, py + 6, 2, shade(rock, 0.25f));
    line(im, px + 9, py + 7, px + 11, py + 10, shade(rock, -0.35f));
}

static void tile_bush(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 2, py + 13, 12, 2, SHADOW);
    ImageDrawCircle(im, px + 5, py + 9, 5, LEAF);
    ImageDrawCircle(im, px + 11, py + 9, 5, LEAF);
    ImageDrawCircle(im, px + 8, py + 6, 5, LEAF);
    ImageDrawCircle(im, px + 6, py + 5, 2, LEAF_HI);
    ImageDrawCircle(im, px + 11, py + 8, 2, LEAF_HI);
    dot(im, px + 4, py + 9, (Color){ 210, 50, 60, 255 });
    dot(im, px + 10, py + 11, (Color){ 210, 50, 60, 255 });
}

static void tile_stump(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 3, py + 13, 10, 2, SHADOW);
    rect(im, px + 4, py + 7, 8, 7, BARK);
    rect(im, px + 4, py + 7, 2, 7, shade(BARK, 0.2f));
    ellipse(im, px + 8, py + 7, 4, 2, (Color){ 200, 160, 100, 255 });
    dot(im, px + 8, py + 7, shade(BARK, 0.1f));
    rect(im, px + 3, py + 13, 2, 1, BARK);
    rect(im, px + 11, py + 13, 2, 1, BARK);
}

static void tile_small_tree(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 3, py + 14, 10, 2, SHADOW);
    rect(im, px + 6, py + 11, 4, 5, BARK);
    ImageDrawCircle(im, px + 8, py + 7, 7, LEAF);
    ImageDrawCircle(im, px + 6, py + 5, 3, LEAF_HI);
}

/* Two-tile-tall pieces: drawn on a 16x32 image, then split into top (v=0) and bottom (v=1). */
static void put_half(Image *im, int px, int py, Image tall, int v)
{
    ImageDraw(im, tall, (Rectangle){ 0, (float)(v * T), T, T }, (Rectangle){ (float)px, (float)py, T, T }, WHITE);
    UnloadImage(tall);
}

static void tile_tall_tree(Image *im, int px, int py, int v)
{
    Image tree = GenImageColor(T, T * 2, CLEAR);
    rect(&tree, 4, 30, 8, 2, SHADOW);
    rect(&tree, 6, 18, 4, 13, BARK);
    rect(&tree, 6, 18, 1, 13, shade(BARK, 0.2f));
    ImageDrawCircle(&tree, 8, 12, 8, LEAF);
    ImageDrawCircle(&tree, 5, 9, 4, LEAF_HI);
    ImageDrawCircle(&tree, 11, 15, 2, LEAF_HI);
    put_half(im, px, py, tree, v);
}

static void tile_pine(Image *im, int px, int py, int v)
{
    Image tree = GenImageColor(T, T * 2, CLEAR);
    rect(&tree, 4, 30, 8, 2, SHADOW);
    rect(&tree, 7, 24, 3, 7, BARK);
    for (int tier = 0; tier < 4; tier++) {
        int top = 1 + tier * 6, half = 3 + tier;
        for (int y = 0; y < 8; y++) {
            int w = half * y / 7;
            rect(&tree, 8 - w, top + y, 2 * w + 1, 1, y == 7 ? shade(PINE, -0.3f) : PINE);
            if (w > 0) dot(&tree, 8 - w, top + y, shade(PINE, 0.25f));
        }
    }
    put_half(im, px, py, tree, v);
}

static void tile_lamp(Image *im, int px, int py, int v)
{
    Image lamp = GenImageColor(T, T * 2, CLEAR);
    rect(&lamp, 5, 30, 6, 2, SHADOW);
    rect(&lamp, 7, 10, 2, 21, IRON);
    rect(&lamp, 5, 29, 6, 2, IRON);
    rect(&lamp, 4, 2, 8, 2, IRON);
    rect(&lamp, 5, 4, 6, 6, (Color){ 255, 220, 120, 255 });
    rect(&lamp, 5, 4, 1, 6, IRON);
    rect(&lamp, 10, 4, 1, 6, IRON);
    rect(&lamp, 5, 9, 6, 2, IRON);
    rect(&lamp, 7, 0, 2, 2, IRON);
    put_half(im, px, py, lamp, v);
}

static void tile_fence(Image *im, int px, int py, int v)
{
    Color rail = { 200, 170, 120, 255 }, post = { 170, 136, 90, 255 };
    if (v == 0) {
        rect(im, px, py + 5, T, 2, rail);
        rect(im, px, py + 10, T, 2, rail);
        rect(im, px + 2, py + 3, 3, 11, post);
        rect(im, px + 11, py + 3, 3, 11, post);
    } else {
        rect(im, px + 6, py, 2, T, rail);
        rect(im, px + 9, py, 2, T, rail);
        rect(im, px + 5, py + 2, 7, 4, post);
        rect(im, px + 5, py + 10, 7, 4, post);
    }
}

static void tile_grave(Image *im, int px, int py, int v)
{
    (void)v;
    Color stone = { 160, 160, 168, 255 };
    rect(im, px + 3, py + 14, 10, 2, SHADOW);
    rect(im, px + 4, py + 5, 8, 10, shade(stone, -0.3f));
    ImageDrawCircle(im, px + 8, py + 5, 4, shade(stone, -0.3f));
    rect(im, px + 5, py + 5, 6, 9, stone);
    ImageDrawCircle(im, px + 8, py + 5, 3, stone);
    rect(im, px + 7, py + 4, 2, 6, shade(stone, -0.4f));
    rect(im, px + 6, py + 6, 4, 1, shade(stone, -0.4f));
}

static void tile_wheat(Image *im, int px, int py, int v)
{
    Color stalk = { 170, 150, 60, 255 }, head = { 230, 196, 90, 255 };
    for (int i = 0; i < 5; i++) {
        int x = px + 1 + i * 3 + (v ? 1 : 0), top = py + 2 + (int)(hash2(i, v) % 4);
        line(im, x, top + 3, x, py + 15, stalk);
        rect(im, x - 1, top, 2, 4, head);
        dot(im, x, top, shade(head, 0.2f));
    }
}

static void tile_well(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 1, py + 14, 14, 2, SHADOW);
    /* stone ring, seen from the front */
    rect(im, px + 2, py + 8, 12, 7, STONE);
    for (int y = 8; y < 15; y += 3) {
        rect(im, px + 2, py + y, 12, 1, shade(STONE, -0.25f));
        for (int x = (y / 3) % 2 ? 4 : 7; x < 14; x += 5) rect(im, px + x, py + y, 1, 3, shade(STONE, -0.25f));
    }
    ellipse(im, px + 8, py + 8, 6, 2, shade(STONE, 0.15f));
    ellipse(im, px + 8, py + 8, 4, 1, (Color){ 30, 50, 90, 255 });
    /* posts, roof, bucket */
    rect(im, px + 2, py + 3, 1, 6, BARK);
    rect(im, px + 13, py + 3, 1, 6, BARK);
    for (int y = 0; y < 4; y++) rect(im, px + 4 - y, py + y, 8 + 2 * y, 1, y == 3 ? shade(ROOF, -0.4f) : ROOF);
    rect(im, px + 3, py + 4, 10, 1, shade(BARK, 0.2f));
    rect(im, px + 8, py + 5, 1, 2, (Color){ 200, 180, 140, 255 });
    rect(im, px + 7, py + 6, 3, 2, shade(WOOD, -0.2f));
}

static void tile_barrel(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 3, py + 14, 10, 2, SHADOW);
    rect(im, px + 3, py + 3, 10, 12, WOOD);
    rect(im, px + 4, py + 2, 8, 1, WOOD);
    rect(im, px + 3, py + 3, 2, 12, shade(WOOD, 0.15f));
    rect(im, px + 11, py + 3, 2, 12, shade(WOOD, -0.25f));
    rect(im, px + 3, py + 5, 10, 1, IRON);
    rect(im, px + 3, py + 12, 10, 1, IRON);
    ellipse(im, px + 8, py + 3, 4, 1, shade(WOOD, 0.3f));
}

static void tile_crate(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 2, py + 14, 13, 2, SHADOW);
    Color c = { 190, 140, 80, 255 };
    rect(im, px + 2, py + 3, 12, 12, shade(c, -0.35f));
    rect(im, px + 3, py + 4, 10, 10, c);
    line(im, px + 3, py + 4, px + 12, py + 13, shade(c, -0.25f));
    line(im, px + 3, py + 13, px + 12, py + 4, shade(c, -0.25f));
    rect(im, px + 3, py + 4, 10, 1, shade(c, 0.2f));
}

static void tile_jar(Image *im, int px, int py, int v)
{
    (void)v;
    Color clay = { 190, 110, 70, 255 };
    rect(im, px + 4, py + 14, 8, 2, SHADOW);
    ImageDrawCircle(im, px + 8, py + 10, 5, clay);
    rect(im, px + 6, py + 3, 4, 3, clay);
    rect(im, px + 5, py + 3, 6, 1, shade(clay, 0.2f));
    ImageDrawCircle(im, px + 6, py + 9, 1, shade(clay, 0.3f));
    rect(im, px + 3, py + 11, 10, 1, shade(clay, -0.3f));
}

static void tile_hay(Image *im, int px, int py, int v)
{
    (void)v;
    Color hay = { 222, 190, 96, 255 };
    rect(im, px + 1, py + 13, 14, 3, SHADOW);
    rect(im, px + 1, py + 4, 14, 10, hay);
    for (int x = 2; x < 15; x += 2) line(im, px + x, py + 5, px + x, py + 13, shade(hay, -0.12f));
    rect(im, px + 1, py + 4, 14, 2, shade(hay, 0.15f));
    rect(im, px + 4, py + 4, 1, 10, (Color){ 150, 100, 50, 255 });
    rect(im, px + 11, py + 4, 1, 10, (Color){ 150, 100, 50, 255 });
}

static void tile_lily(Image *im, int px, int py, int v)
{
    (void)v;
    Color pad = { 70, 150, 70, 255 };
    ImageDrawCircle(im, px + 6, py + 7, 4, pad);
    line(im, px + 6, py + 7, px + 10, py + 6, WATER);
    ImageDrawCircle(im, px + 12, py + 12, 2, pad);
    rect(im, px + 5, py + 5, 3, 2, (Color){ 240, 160, 200, 255 });
    dot(im, px + 6, py + 5, RAYWHITE);
}

static void tile_mushrooms(Image *im, int px, int py, int v)
{
    (void)v;
    int spots[3][2] = { { 4, 10 }, { 10, 7 }, { 12, 13 } };
    for (int i = 0; i < 3; i++) {
        int x = px + spots[i][0], y = py + spots[i][1];
        rect(im, x, y, 1, 3, (Color){ 235, 225, 200, 255 });
        rect(im, x - 2, y - 1, 5, 2, (Color){ 200, 50, 40, 255 });
        dot(im, x - 1, y - 1, RAYWHITE);
    }
}

static void tile_firewood(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 1, py + 13, 14, 3, SHADOW);
    for (int row = 0; row < 3; row++)
        for (int i = 0; i < 3 - row; i++) {
            int cx = px + 4 + i * 4 + row * 2, cy = py + 12 - row * 4;
            ImageDrawCircle(im, cx, cy, 2, BARK);
            dot(im, cx, cy, (Color){ 210, 170, 110, 255 });
        }
}

/* --- furniture --- */

static void tile_table(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 1, py + 12, 14, 2, SHADOW);
    rect(im, px + 2, py + 10, 2, 4, shade(WOOD, -0.4f));
    rect(im, px + 12, py + 10, 2, 4, shade(WOOD, -0.4f));
    rect(im, px + 1, py + 2, 14, 9, (Color){ 120, 76, 40, 255 });
    rect(im, px + 1, py + 2, 14, 2, (Color){ 160, 110, 66, 255 });
}

static void tile_chair(Image *im, int px, int py, int v)
{
    (void)v;
    Color c = { 130, 84, 46, 255 };
    rect(im, px + 4, py + 13, 8, 2, SHADOW);
    rect(im, px + 4, py + 2, 8, 6, c);
    rect(im, px + 5, py + 3, 6, 1, shade(c, 0.2f));
    rect(im, px + 3, py + 8, 10, 3, shade(c, 0.15f));
    rect(im, px + 4, py + 11, 2, 3, shade(c, -0.35f));
    rect(im, px + 10, py + 11, 2, 3, shade(c, -0.35f));
}

static void tile_bookshelf(Image *im, int px, int py, int v)
{
    (void)v;
    Color frame = { 110, 70, 40, 255 };
    Color books[] = { { 180, 50, 50, 255 }, { 50, 90, 170, 255 }, { 60, 140, 70, 255 }, { 200, 170, 60, 255 } };
    rect(im, px + 1, py, 14, 16, frame);
    for (int shelf = 0; shelf < 2; shelf++) {
        int y = py + 2 + shelf * 7;
        rect(im, px + 2, y, 12, 5, shade(frame, -0.4f));
        for (int b = 0; b < 5; b++) rect(im, px + 3 + b * 2, y + (b % 2), 2, 5 - (b % 2), books[(b + shelf) % 4]);
    }
}

static void tile_pot(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 4, py + 14, 8, 2, SHADOW);
    rect(im, px + 5, py + 9, 6, 6, (Color){ 180, 90, 50, 255 });
    rect(im, px + 4, py + 9, 8, 2, (Color){ 200, 110, 70, 255 });
    ImageDrawCircle(im, px + 8, py + 5, 4, LEAF);
    ImageDrawCircle(im, px + 7, py + 4, 2, LEAF_HI);
}

static void tile_bed(Image *im, int px, int py, int v)
{
    Image bed = GenImageColor(T, T * 2, CLEAR);
    Color frame = { 120, 76, 44, 255 }, sheet = { 90, 120, 190, 255 };
    rect(&bed, 1, 1, 14, 30, frame);
    rect(&bed, 1, 1, 14, 3, shade(frame, 0.2f));
    rect(&bed, 2, 4, 12, 25, RAYWHITE);
    rect(&bed, 3, 5, 10, 5, (Color){ 235, 235, 240, 255 });
    rect(&bed, 3, 9, 10, 1, (Color){ 200, 200, 210, 255 });
    rect(&bed, 2, 12, 12, 17, sheet);
    rect(&bed, 2, 12, 12, 2, shade(sheet, 0.3f));
    rect(&bed, 2, 28, 12, 1, shade(sheet, -0.3f));
    rect(&bed, 1, 30, 14, 2, shade(frame, -0.3f));
    put_half(im, px, py, bed, v);
}

static void tile_fireplace(Image *im, int px, int py, int v)
{
    Color brick = { 150, 80, 60, 255 };
    rect(im, px, py, T, T, brick);
    for (int y = 0; y < T; y += 3) {
        rect(im, px, py + y, T, 1, shade(brick, -0.3f));
        for (int x = (y / 3) % 2 ? 2 : 5; x < T; x += 6) rect(im, px + x, py + y, 1, 3, shade(brick, -0.3f));
    }
    rect(im, px, py + 2, T, 2, shade(STONE, -0.1f));
    rect(im, px + 3, py + 6, 10, 10, (Color){ 30, 20, 20, 255 });
    rect(im, px + 4, py + 13, 8, 2, BARK);
    Color f1 = { 255, 160, 40, 255 }, f2 = { 255, 230, 120, 255 };
    int h = v ? 5 : 4;
    rect(im, px + 5, py + 13 - h, 6, h, f1);
    rect(im, px + 6 + v, py + 12 - h, 2, 2, f1);
    rect(im, px + 7 - v, py + 13 - h + 2, 2, h - 2, f2);
}

static void tile_dresser(Image *im, int px, int py, int v)
{
    (void)v;
    Color c = { 140, 90, 52, 255 };
    rect(im, px + 1, py + 2, 14, 14, shade(c, -0.35f));
    rect(im, px + 2, py + 3, 12, 12, c);
    rect(im, px + 2, py + 3, 12, 2, shade(c, 0.25f));
    for (int d = 0; d < 3; d++) {
        rect(im, px + 3, py + 6 + d * 3, 10, 2, shade(c, 0.1f));
        rect(im, px + 7, py + 6 + d * 3, 2, 1, GOLD);
    }
}

static void tile_counter(Image *im, int px, int py, int v)
{
    (void)v;
    Color c = { 160, 110, 66, 255 };
    rect(im, px, py + 4, T, 12, shade(c, -0.3f));
    rect(im, px, py + 2, T, 4, c);
    rect(im, px, py + 2, T, 1, shade(c, 0.3f));
    for (int x = 1; x < T; x += 5) rect(im, px + x, py + 7, 3, 7, shade(c, -0.15f));
}

static void tile_cauldron(Image *im, int px, int py, int v)
{
    (void)v;
    rect(im, px + 2, py + 14, 12, 2, SHADOW);
    ImageDrawCircle(im, px + 8, py + 10, 6, IRON);
    rect(im, px + 2, py + 5, 12, 3, shade(IRON, 0.3f));
    rect(im, px + 3, py + 5, 10, 2, (Color){ 100, 190, 90, 255 });
    dot(im, px + 6, py + 5, (Color){ 180, 240, 160, 255 });
    rect(im, px + 4, py + 15, 2, 1, IRON);
    rect(im, px + 10, py + 15, 2, 1, IRON);
}

/* ------------------------------------------------------------------ */
/* Layout                                                             */
/* ------------------------------------------------------------------ */

typedef void (*DrawFn)(Image *im, int px, int py, int v);

typedef struct {
    char ch;              /* 0: section heading (note) */
    const char *opts;     /* tileset options after the index */
    const char *note;
    DrawFn draw;          /* single tiles: called for v = 0..count-1 in consecutive slots */
    int count;
    TerrainFn terrain;    /* autotiles */
    int frames;
    int index;            /* filled in by gen_tileset */
} TileSpec;

#define SECTION(name) { 0, NULL, name, NULL, 0, NULL, 0, 0 }
#define AUTO(c, opts, note, fn, frames) { c, opts, note, NULL, 0, fn, frames, 0 }
#define TILE(c, opts, note, fn, n) { c, opts, note, fn, n, NULL, 0, 0 }

static TileSpec SPECS[] = {
    SECTION("terrain autotiles (paint areas; edges and corners join up by themselves)"),
    AUTO('~', "solid anim 4 0.3", "water with banks", water_fn, 4),
    AUTO('=', "", "dirt path", path_fn, 1),
    AUTO('s', "", "sand", sand_fn, 1),
    AUTO('R', "solid", "red roof", roof_fn, 1),
    AUTO('Q', "solid", "slate roof", slate_fn, 1),
    AUTO('r', "", "rug (decor layer)", rug_fn, 1),
    AUTO('h', "solid", "hedge (decor layer)", hedge_fn, 1),
    AUTO('"', "", "tall grass (decor layer)", tallgrass_fn, 1),
    AUTO('^', "solid", "rocky cliff (decor layer)", rock_fn, 1),
    AUTO('%', "", "tilled soil", tilled_fn, 1),
    AUTO('c', "", "cobblestone", cobble_fn, 1),
    AUTO(':', "", "bare earth", dirt_fn, 1),

    SECTION("ground"),
    TILE('.', "vary 4", "grass", tile_grass, 4),
    TILE('f', "", "wood floor", tile_floor, 1),
    TILE('_', "", "stone floor", tile_stonefloor, 1),
    TILE('S', "", "stone stairs", tile_stairs, 1),

    SECTION("buildings"),
    TILE('#', "solid", "stone wall", tile_wall, 1),
    TILE('w', "solid", "stone wall with window", tile_wall_window, 1),
    TILE('D', "", "door in stone wall", tile_door, 1),
    TILE('n', "solid", "log wall", tile_woodwall, 1),
    TILE('W', "solid", "log wall with window", tile_woodwall_window, 1),
    TILE('d', "", "door in log wall", tile_wooddoor, 1),
    TILE('I', "solid", "interior wall", tile_interior_wall, 1),

    SECTION("decor"),
    TILE(',', "vary 2", "flowers", tile_flowers, 2),
    TILE('\'', "vary 2", "grass tufts", tile_tuft, 2),
    TILE('o', "solid", "rock", tile_rock, 1),
    TILE('b', "solid", "berry bush", tile_bush, 1),
    TILE('k', "solid", "stump", tile_stump, 1),
    TILE('T', "solid", "small tree", tile_small_tree, 1),
    TILE('F', "solid", "fence (horizontal)", tile_fence, 1),
    TILE('E', "solid", "fence (vertical)", NULL, 0),          /* drawn with F's function, v=1 */
    TILE('G', "solid", "gravestone", tile_grave, 1),
    TILE('*', "vary 2", "wheat", tile_wheat, 2),
    TILE('u', "solid", "well", tile_well, 1),
    TILE('K', "solid", "barrel", tile_barrel, 1),
    TILE('x', "solid", "crate", tile_crate, 1),
    TILE('j', "solid", "clay jar", tile_jar, 1),
    TILE('M', "solid", "hay bale", tile_hay, 1),
    TILE('&', "solid", "firewood", tile_firewood, 1),
    TILE('v', "", "lily pad (decor over water)", tile_lily, 1),
    TILE('m', "", "mushrooms", tile_mushrooms, 1),
    TILE('+', "bridge", "bridge, east-west (decor over water)", tile_bridge, 1),
    TILE('|', "bridge", "bridge, north-south (decor over water)", NULL, 0),

    SECTION("two tiles tall: bottom on decor, top on overhead (drawn above characters)"),
    TILE('Y', "solid", "tall tree trunk", NULL, 0),
    TILE('O', "", "tall tree canopy (overhead)", tile_tall_tree, 2),
    TILE('P', "solid", "pine trunk", NULL, 0),
    TILE('A', "", "pine top (overhead)", tile_pine, 2),
    TILE('L', "solid", "lamp post", NULL, 0),
    TILE('l', "", "lamp (overhead)", tile_lamp, 2),

    SECTION("furniture (decor layer)"),
    TILE('X', "solid", "table", tile_table, 1),
    TILE('C', "solid", "chair", tile_chair, 1),
    TILE('B', "solid", "bookshelf", tile_bookshelf, 1),
    TILE('p', "solid", "potted plant", tile_pot, 1),
    TILE('Z', "solid", "bed, head end", tile_bed, 2),
    TILE('z', "solid", "bed, foot end", NULL, 0),
    TILE('V', "solid anim 2 0.2", "fireplace", tile_fireplace, 2),
    TILE('U', "solid", "dresser", tile_dresser, 1),
    TILE('H', "solid", "counter", tile_counter, 1),
    TILE('q', "solid", "cauldron", tile_cauldron, 1),
};
#define SPEC_COUNT ((int)(sizeof SPECS / sizeof SPECS[0]))

static TileSpec *spec(char c)
{
    for (int i = 0; i < SPEC_COUNT; i++) if (SPECS[i].ch == c) return &SPECS[i];
    return NULL;
}

static void write_tileset_file(void)
{
    char path[512];
    snprintf(path, sizeof path, "%s/tilesets/world.tileset", ASSETS_PATH);
    FILE *f = fopen(path, "w");
    if (!f) { fprintf(stderr, "failed to write %s\n", path); return; }
    fprintf(f, "# Generated by assetgen (tools/tilegen.c).\n"
               "# tile <char> <index> [solid] [auto] [bridge] [anim <frames> <seconds>] [vary <n>]\n"
               "#\n"
               "# Indexes count left-to-right, top-to-bottom. '-' and ' ' are reserved for \"empty\".\n"
               "# auto: the index is the top-left of a 2x3 autotile block (see README).\n"
               "image world.png\n"
               "tilesize %d\n", T);
    for (int i = 0; i < SPEC_COUNT; i++) {
        const TileSpec *s = &SPECS[i];
        if (!s->ch) { fprintf(f, "\n# --- %s ---\n", s->note); continue; }
        /* same option order as the editor writes: solid auto bridge anim vary */
        bool solid = !strncmp(s->opts, "solid", 5);
        const char *rest = solid ? s->opts + 5 : s->opts;
        while (*rest == ' ') rest++;
        char opts[64];
        snprintf(opts, sizeof opts, "%s%s%s%s", solid ? "solid " : "", s->terrain ? "auto " : "", rest, "");
        size_t n = strlen(opts);
        while (n && opts[n - 1] == ' ') opts[--n] = '\0';
        char head[96];
        snprintf(head, sizeof head, "tile %c %d%s%s", s->ch, s->index, opts[0] ? " " : "", opts);
        fprintf(f, "%-34s # %s\n", head, s->note);
    }
    fclose(f);
    printf("wrote %s\n", path);
}

void gen_tileset(void)
{
    Image im = GenImageColor(COLS * T, ROWS * T, CLEAR);

    /* autotiles: 2x3 blocks across rows 0-2, then 3-5 */
    int col = 0, row = 0;
    for (int i = 0; i < SPEC_COUNT; i++) {
        TileSpec *s = &SPECS[i];
        if (!s->terrain) continue;
        int frames = s->frames > 0 ? s->frames : 1;
        if (col + 2 * frames > COLS) { col = 0; row += 3; }
        s->index = row * COLS + col;
        for (int f = 0; f < frames; f++) {
            g_waterFrame = f;
            autotile(&im, col + 2 * f, row, s->terrain, f);
        }
        col += 2 * frames;
    }

    /* single tiles from the row after the autotiles */
    int slot = (row + 3) * COLS;
    for (int i = 0; i < SPEC_COUNT; i++) {
        TileSpec *s = &SPECS[i];
        if (s->terrain || !s->draw) continue;
        s->index = slot;
        for (int v = 0; v < s->count; v++, slot++) s->draw(&im, (slot % COLS) * T, (slot / COLS) * T, v);
    }
    /* second halves and alternates share another tile's drawing */
    struct { char ch, from; int offset; DrawFn draw; } extra[] = {
        { 'E', 'F', 1, tile_fence }, { '|', '+', 1, tile_bridge },
    };
    for (int i = 0; i < (int)(sizeof extra / sizeof extra[0]); i++) {
        spec(extra[i].ch)->index = slot;
        extra[i].draw(&im, (slot % COLS) * T, (slot / COLS) * T, extra[i].offset);
        slot++;
    }
    /* two-tile pieces: the top is drawn at index, the bottom right after it */
    spec('Y')->index = spec('O')->index + 1;
    spec('P')->index = spec('A')->index + 1;
    spec('L')->index = spec('l')->index + 1;
    spec('z')->index = spec('Z')->index + 1;

    if (slot > COLS * ROWS) fprintf(stderr, "tileset overflow: %d tiles > %d\n", slot, COLS * ROWS);

    save(im, "tilesets/world.png");
    UnloadImage(im);
    write_tileset_file();
}
