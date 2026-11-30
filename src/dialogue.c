#include "dialogue.h"
#include "assets.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define BOX_MARGIN  6
#define BOX_PAD     8
#define BOX_H       (DLG_LINES_PER_PAGE * UI_LINE_H + BOX_PAD * 2)
#define TEXT_SPEED  45.0f /* chars per second */
#define FACE_SIZE   48    /* portrait box inside the message box */
#define FACE_SPACE  (FACE_SIZE + 6)

float dialogue_top(void) { return VIRTUAL_H - BOX_H - BOX_MARGIN; }

static int page_count(const Dialogue *d)
{
    return (d->lineCount + DLG_LINES_PER_PAGE - 1) / DLG_LINES_PER_PAGE;
}

static int page_char_count(const Dialogue *d)
{
    int total = 0, first = d->page * DLG_LINES_PER_PAGE;
    for (int i = first; i < first + DLG_LINES_PER_PAGE && i < d->lineCount; i++)
        total += (int)strlen(d->lines[i]);
    return total;
}

static bool page_done(const Dialogue *d) { return (int)d->shown >= page_char_count(d); }
static bool last_page(const Dialogue *d) { return d->page + 1 >= page_count(d); }

void dialogue_open(Dialogue *d, const char *speaker, const char *portrait, const char *text, bool hold)
{
    memset(d, 0, sizeof *d);
    d->active = true;
    d->hold = hold;
    snprintf(d->speaker, sizeof d->speaker, "%s", speaker ? speaker : "");
    snprintf(d->portrait, sizeof d->portrait, "%s", portrait ? portrait : "");
    int width = VIRTUAL_W - BOX_MARGIN * 2 - BOX_PAD * 2 - (d->portrait[0] ? FACE_SPACE : 0);
    d->lineCount = ui_wrap(text, width, d->lines, DLG_MAX_LINES);
}

bool dialogue_busy(const Dialogue *d)
{
    if (!d->active) return false;
    return !(d->hold && last_page(d) && page_done(d));
}

void dialogue_update(Dialogue *d, float dt)
{
    if (!d->active) return;
    int total = page_char_count(d);
    int before = (int)d->shown;
    d->shown += dt * TEXT_SPEED * (IsKeyDown(KEY_X) ? 3.0f : 1.0f);
    if (d->shown > total) d->shown = (float)total;
    /* typing blip: every third character revealed */
    if ((int)d->shown / 3 != before / 3 && (int)d->shown < total) ui_sound(UI_SND_TEXT);
    d->blink += dt;

    if (!ui_confirm_pressed()) return;
    if (page_done(d) && !(d->hold && last_page(d))) ui_sound(UI_SND_CONFIRM);
    if (!page_done(d)) {
        d->shown = (float)total;
    } else if (!last_page(d)) {
        d->page++;
        d->shown = 0;
    } else if (!d->hold) {
        d->active = false;
    }
}

void dialogue_draw(const Dialogue *d)
{
    if (!d->active) return;

    Rectangle box = { BOX_MARGIN, dialogue_top(), VIRTUAL_W - BOX_MARGIN * 2, BOX_H };

    if (d->speaker[0]) {
        int w = MeasureText(d->speaker, FONT_SIZE) + 12;
        Rectangle tag = { box.x + 4, box.y - 14, (float)w, 15 };
        ui_panel(tag);
        DrawText(d->speaker, (int)tag.x + 6, (int)tag.y + 3, FONT_SIZE, UI_ACCENT);
    }
    ui_panel(box);

    int textX = (int)box.x + BOX_PAD;
    if (d->portrait[0]) {
        /* fit the image into a square frame, keeping its aspect */
        Texture2D tex = assets_texture(d->portrait);
        Rectangle frame = { box.x + 4, box.y + (box.height - FACE_SIZE) / 2, FACE_SIZE, FACE_SIZE };
        DrawRectangleRec(frame, (Color){ 10, 12, 28, 255 });
        float s = fminf(FACE_SIZE / (float)tex.width, FACE_SIZE / (float)tex.height);
        Rectangle dst = { frame.x + (FACE_SIZE - tex.width * s) / 2, frame.y + (FACE_SIZE - tex.height * s) / 2, tex.width * s, tex.height * s };
        DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height }, dst, (Vector2){ 0, 0 }, 0, WHITE);
        DrawRectangleLinesEx(frame, 1, UI_DIM);
        textX += FACE_SPACE - 2;
    }

    int remaining = (int)d->shown;
    int first = d->page * DLG_LINES_PER_PAGE;
    char buf[UI_LINE_LEN];
    for (int i = 0; i < DLG_LINES_PER_PAGE && first + i < d->lineCount && remaining > 0; i++) {
        const char *line = d->lines[first + i];
        int len = (int)strlen(line);
        int n = remaining < len ? remaining : len;
        memcpy(buf, line, (size_t)n);
        buf[n] = '\0';
        DrawText(buf, textX, (int)box.y + BOX_PAD + i * UI_LINE_H, FONT_SIZE, UI_TEXT);
        remaining -= n;
    }

    bool waitingForKey = page_done(d) && !(d->hold && last_page(d));
    if (waitingForKey && fmodf(d->blink, 0.8f) < 0.5f) {
        float x = box.x + box.width - 12, y = box.y + box.height - 9;
        DrawTriangle((Vector2){ x, y }, (Vector2){ x + 3, y + 4 }, (Vector2){ x + 6, y }, UI_TEXT);
    }
}
