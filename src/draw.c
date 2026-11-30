#include "draw.h"
#include "assets.h"

#include <stdio.h>

static Texture2D sprite_texture(const char *name)
{
    char rel[128];
    snprintf(rel, sizeof rel, "sprites/%s.png", name);
    return assets_texture(rel);
}

/* Sprites wider/taller than a tile are centered horizontally and stand on the tile's bottom edge. */
static void draw_region(Texture2D tex, Rectangle src, int x, int y)
{
    Vector2 pos = { x + (TILE_SIZE - src.width) / 2.0f, y + TILE_SIZE - src.height };
    DrawTextureRec(tex, src, pos, WHITE);
}

void draw_character(const char *sprite, int x, int y, Direction dir, int frame)
{
    Texture2D tex = sprite_texture(sprite);
    float fw = tex.width / 3.0f, fh = tex.height / 4.0f;
    /* Sheet rows follow the Direction enum: down, left, right, up. */
    draw_region(tex, (Rectangle){ frame * fw, (int)dir * fh, fw, fh }, x, y);
}

void draw_event_sprite(const Event *e, int x, int y)
{
    switch (e->spriteKind) {
    case SPRITE_CHARACTER:
        draw_character(e->sprite, x, y, e->mv.facing, mover_frame(&e->mv));
        break;
    case SPRITE_IMAGE: {
        Texture2D tex = sprite_texture(e->sprite);
        draw_region(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height }, x, y);
        break;
    }
    case SPRITE_NONE:
        break;
    }
}
