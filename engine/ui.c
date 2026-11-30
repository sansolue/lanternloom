#include "ui.h"
#include "audio.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void ui_panel(Rectangle r)
{
    DrawRectangleRec(r, UI_BG);
    DrawRectangleLinesEx(r, 1, UI_BORDER);
}

static void push(char out[][UI_LINE_LEN], int *n, int max, const char *s)
{
    if (*n < max) snprintf(out[(*n)++], UI_LINE_LEN, "%s", s);
}

int ui_wrap(const char *text, int maxWidth, char out[][UI_LINE_LEN], int maxLines)
{
    int n = 0;
    char current[UI_LINE_LEN] = "", word[UI_LINE_LEN];
    const char *p = text;

    while (*p) {
        if (p[0] == '\\' && p[1] == 'n') {
            push(out, &n, maxLines, current);
            current[0] = '\0';
            p += 2;
            continue;
        }
        if (*p == ' ') { p++; continue; }

        size_t len = 0;
        while (*p && *p != ' ' && !(p[0] == '\\' && p[1] == 'n')) {
            if (len + 1 < sizeof word) word[len++] = *p;
            p++;
        }
        word[len] = '\0';

        char candidate[UI_LINE_LEN * 2];
        snprintf(candidate, sizeof candidate, "%s%s%s", current, current[0] ? " " : "", word);
        if (current[0] && MeasureText(candidate, FONT_SIZE) > maxWidth) {
            push(out, &n, maxLines, current);
            snprintf(current, sizeof current, "%s", word);
        } else {
            snprintf(current, sizeof current, "%.*s", UI_LINE_LEN - 1, candidate);
        }
    }
    if (current[0] || n == 0) push(out, &n, maxLines, current);
    return n;
}

void ui_cursor(int x, int y, float time)
{
    float bob = sinf(time * 8) > 0 ? 1 : 0;
    float fx = x + bob;
    DrawTriangle((Vector2){ fx, (float)y - 3 }, (Vector2){ fx, (float)y + 3 }, (Vector2){ fx + 4, (float)y }, UI_ACCENT);
}

static char uiSounds[UI_SND_COUNT][MAX_IDENT];

void ui_set_sound(UiSound which, const char *name)
{
    snprintf(uiSounds[which], sizeof uiSounds[which], "%s", name ? name : "");
}

void ui_sound(UiSound which)
{
    if (uiSounds[which][0]) audio_play_sound(uiSounds[which]);
}

bool ui_confirm_pressed(void)
{
    return IsKeyPressed(KEY_Z) || IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_ENTER);
}

bool ui_cancel_pressed(void)
{
    return IsKeyPressed(KEY_X) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE);
}
