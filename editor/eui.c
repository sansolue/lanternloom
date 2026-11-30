#include "eui.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const Theme theme = {
    .bg     = { 28, 30, 36, 255 },
    .panel  = { 37, 40, 47, 255 },
    .panel2 = { 47, 51, 60, 255 },
    .border = { 64, 68, 80, 255 },
    .field  = { 22, 24, 29, 255 },
    .text   = { 226, 229, 236, 255 },
    .dim    = { 148, 153, 168, 255 },
    .accent = { 88, 140, 240, 255 },
    .hover  = { 60, 65, 77, 255 },
    .sel    = { 46, 78, 140, 255 },
    .danger = { 215, 90, 90, 255 },
    .ok     = { 100, 190, 120, 255 },
    .warn   = { 230, 180, 70, 255 },
};

Font uiFont, monoFont;
static bool ownUiFont, ownMonoFont;

#define MAX_DD_ITEMS 128
#define DD_MAX_VISIBLE 14

static struct {
    bool input;
    Vector2 mouse;
    bool pressed, released, dbl, consumed;
    Vector2 pressPos;
    double lastPressTime;
    Vector2 lastPressPos;

    const void *focus;
    bool focusClaimed;
    int cursor;
    bool selectAll;
    float blink;
    float scrollX;
    char numBuf[32];

    int *ddSel;            /* open dropdown, identified by its selection pointer */
    Rectangle ddRect;
    char ddItems[MAX_DD_ITEMS][64];
    int ddCount;
    float ddScroll;
    int *ddChanged;
    int ddChangedValue;

    /* context menu */
    bool menuOpen;
    int menuId;
    Rectangle menuRect;
    char menuItems[16][64];
    bool menuEnabled[16];
    int menuCount;
    int menuResult, menuResultId;

    char tip[256];
    bool tipSet;
    double mouseStill;
    Vector2 lastMouse;

    bool wantIBeam;
    char status[256];
    double statusTime;
} U;

/* ------------------------------------------------------------------ */
/* Setup                                                              */
/* ------------------------------------------------------------------ */

static Font try_fonts(const char *const *paths, int size, bool *owned)
{
    for (int i = 0; paths[i]; i++) {
        if (!FileExists(paths[i])) continue;
        Font f = LoadFontEx(paths[i], size, NULL, 0);
        if (f.texture.id != 0 && f.glyphCount > 0) {
            SetTextureFilter(f.texture, TEXTURE_FILTER_BILINEAR);
            *owned = true;
            return f;
        }
    }
    *owned = false;
    return GetFontDefault();
}

void ui_init(void)
{
    static const char *const sans[] = {
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        NULL,
    };
    static const char *const mono[] = {
        "/System/Library/Fonts/SFNSMono.ttf",
        "/System/Library/Fonts/Monaco.ttf",
        "/System/Library/Fonts/Supplemental/Andale Mono.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "C:/Windows/Fonts/consola.ttf",
        NULL,
    };
    /* Rasterize at 2x so text stays crisp on high-DPI displays. */
    uiFont = try_fonts(sans, UI_FONT_SIZE * 2, &ownUiFont);
    monoFont = try_fonts(mono, UI_MONO_SIZE * 2, &ownMonoFont);
    U.input = true;
    U.menuResult = -1;
}

void ui_shutdown(void)
{
    if (ownUiFont) UnloadFont(uiFont);
    if (ownMonoFont) UnloadFont(monoFont);
}

/* ------------------------------------------------------------------ */
/* Frame                                                              */
/* ------------------------------------------------------------------ */

void ui_begin(void)
{
    U.input = true;
    U.mouse = GetMousePosition();
    U.pressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    U.released = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
    U.consumed = false;
    U.focusClaimed = false;
    U.tipSet = false;
    U.wantIBeam = false;
    U.blink += GetFrameTime();

    double now = GetTime();
    U.dbl = false;
    if (U.pressed) {
        U.dbl = now - U.lastPressTime < 0.35 &&
                fabsf(U.mouse.x - U.lastPressPos.x) < 4 && fabsf(U.mouse.y - U.lastPressPos.y) < 4;
        U.lastPressTime = U.dbl ? 0 : now;
        U.lastPressPos = U.mouse;
        U.pressPos = U.mouse;
    }
    if (U.mouse.x != U.lastMouse.x || U.mouse.y != U.lastMouse.y) U.mouseStill = now;
    U.lastMouse = U.mouse;

    /* A click outside an open menu closes it and is swallowed. */
    if (U.menuOpen && (IsKeyPressed(KEY_ESCAPE) ||
                       ((U.pressed || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) && !CheckCollisionPointRec(U.mouse, U.menuRect)))) {
        U.menuOpen = false;
        if (U.pressed) U.consumed = true;
    }
    /* A click outside an open dropdown closes it and is swallowed. */
    if (U.ddSel && (IsKeyPressed(KEY_ESCAPE) || (U.pressed && !CheckCollisionPointRec(U.mouse, U.ddRect)))) {
        U.ddSel = NULL;
        if (U.pressed) U.consumed = true;
    }
}

static void draw_dropdown_popup(void)
{
    if (!U.ddSel) return;
    Rectangle r = U.ddRect;
    DrawRectangleRec((Rectangle){ r.x + 3, r.y + 3, r.width, r.height }, (Color){ 0, 0, 0, 90 });
    DrawRectangleRec(r, theme.panel2);
    DrawRectangleLinesEx(r, 1, theme.border);

    float content = U.ddCount * (float)UI_ROW;
    if (CheckCollisionPointRec(U.mouse, r)) {
        U.ddScroll -= GetMouseWheelMoveV().y * UI_ROW * 2;
        float max = content - r.height;
        if (U.ddScroll > max) U.ddScroll = max;
        if (U.ddScroll < 0) U.ddScroll = 0;
    }

    BeginScissorMode((int)r.x, (int)r.y, (int)r.width, (int)r.height);
    for (int i = 0; i < U.ddCount; i++) {
        Rectangle row = { r.x, r.y + i * UI_ROW - U.ddScroll, r.width, UI_ROW };
        if (row.y + row.height < r.y || row.y > r.y + r.height) continue;
        bool hot = CheckCollisionPointRec(U.mouse, row);
        if (i == *U.ddSel) DrawRectangleRec(row, theme.sel);
        else if (hot) DrawRectangleRec(row, theme.hover);
        ui_text(U.ddItems[i], row.x + 8, row.y + (UI_ROW - UI_FONT_SIZE) / 2.0f, theme.text);
        if (hot && U.pressed) {
            U.ddChanged = U.ddSel;
            U.ddChangedValue = i;
        }
    }
    EndScissorMode();
    if (U.ddChanged == U.ddSel && U.pressed) U.ddSel = NULL;
}

static float menu_item_h(int i) { return strcmp(U.menuItems[i], "-") ? (float)UI_ROW : 9.0f; }

void ui_menu_open(int id, Vector2 at, const char *const *items, const bool *enabled, int count)
{
    if (count > 16) count = 16;
    U.menuOpen = true;
    U.menuId = id;
    U.menuCount = count;
    float w = 0, h = 4;
    for (int i = 0; i < count; i++) {
        snprintf(U.menuItems[i], sizeof U.menuItems[i], "%s", items[i]);
        U.menuEnabled[i] = enabled ? enabled[i] : true;
        float tw = ui_text_width(items[i]) + 32;
        if (tw > w) w = tw;
        h += menu_item_h(i);
    }
    if (w < 170) w = 170;
    h += 4;
    if (at.x + w > GetScreenWidth() - 4) at.x = GetScreenWidth() - 4 - w;
    if (at.y + h > GetScreenHeight() - 4) at.y = GetScreenHeight() - 4 - h;
    U.menuRect = (Rectangle){ at.x, at.y, w, h };
    U.consumed = true; /* the opening click doesn't also act on what's below */
}

int ui_menu_take(int id)
{
    if (U.menuResultId != id || U.menuResult < 0) return -1;
    int r = U.menuResult;
    U.menuResult = -1;
    return r;
}

bool ui_menu_is_open(void) { return U.menuOpen; }

static void draw_menu(void)
{
    if (!U.menuOpen) return;
    Rectangle r = U.menuRect;
    DrawRectangleRec((Rectangle){ r.x + 3, r.y + 3, r.width, r.height }, (Color){ 0, 0, 0, 100 });
    DrawRectangleRec(r, theme.panel2);
    DrawRectangleLinesEx(r, 1, theme.border);
    float y = r.y + 4;
    for (int i = 0; i < U.menuCount; i++) {
        float h = menu_item_h(i);
        if (h < UI_ROW) {
            DrawRectangleRec((Rectangle){ r.x + 6, y + 4, r.width - 12, 1 }, theme.border);
            y += h;
            continue;
        }
        Rectangle row = { r.x + 2, y, r.width - 4, h };
        bool hot = U.menuEnabled[i] && CheckCollisionPointRec(U.mouse, row);
        if (hot) DrawRectangleRec(row, theme.sel);
        ui_text(U.menuItems[i], row.x + 12, row.y + (UI_ROW - UI_FONT_SIZE) / 2.0f, U.menuEnabled[i] ? theme.text : theme.border);
        if (hot && (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || U.pressed)) {
            U.menuResult = i;
            U.menuResultId = U.menuId;
            U.menuOpen = false;
        }
        y += h;
    }
}

void ui_end(void)
{
    U.input = true;
    draw_dropdown_popup();
    draw_menu();

    if (U.tipSet && GetTime() - U.mouseStill > 0.6) {
        float w = ui_text_width(U.tip) + 12;
        float x = U.mouse.x + 12, y = U.mouse.y + 18;
        if (x + w > GetScreenWidth()) x = GetScreenWidth() - w - 4;
        if (y + 22 > GetScreenHeight()) y = U.mouse.y - 26;
        DrawRectangleRec((Rectangle){ x, y, w, 22 }, theme.panel2);
        DrawRectangleLinesEx((Rectangle){ x, y, w, 22 }, 1, theme.border);
        ui_text(U.tip, x + 6, y + 3, theme.text);
    }

    if (U.pressed && !U.focusClaimed) U.focus = NULL;
    SetMouseCursor(U.wantIBeam ? MOUSE_CURSOR_IBEAM : MOUSE_CURSOR_DEFAULT);
}

/* ------------------------------------------------------------------ */
/* Input helpers                                                      */
/* ------------------------------------------------------------------ */

void ui_set_input(bool enabled) { U.input = enabled; }
void ui_request_ibeam(void) { U.wantIBeam = true; }
bool ui_input_enabled(void) { return U.input; }

bool ui_hover(Rectangle r)
{
    if (!U.input || U.consumed) return false;
    if (U.menuOpen && CheckCollisionPointRec(U.mouse, U.menuRect)) return false;
    if (U.ddSel && CheckCollisionPointRec(U.mouse, U.ddRect)) return false;
    return CheckCollisionPointRec(U.mouse, r);
}

bool ui_pressed(Rectangle r) { return U.pressed && ui_hover(r); }
bool ui_double_clicked(Rectangle r) { return U.pressed && U.dbl && ui_hover(r); }

bool ui_clicked(Rectangle r)
{
    return U.released && ui_hover(r) && CheckCollisionPointRec(U.pressPos, r);
}

bool ui_cmd_down(void)
{
#ifdef __APPLE__
    return IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
#else
    return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
#endif
}

bool ui_text_focused(void) { return U.focus != NULL; }
void ui_unfocus(void) { U.focus = NULL; }
bool ui_has_focus(const void *id) { return U.focus == id; }

void ui_take_focus(const void *id)
{
    U.focus = id;
    U.focusClaimed = true;
    U.blink = 0;
}

static bool key_rep(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }

/* ------------------------------------------------------------------ */
/* Text                                                               */
/* ------------------------------------------------------------------ */

void ui_text(const char *s, float x, float y, Color c)
{
    DrawTextEx(uiFont, s, (Vector2){ roundf(x), roundf(y) }, UI_FONT_SIZE, 0, c);
}

void ui_text_mono(const char *s, float x, float y, Color c)
{
    DrawTextEx(monoFont, s, (Vector2){ roundf(x), roundf(y) }, UI_MONO_SIZE, 0, c);
}

float ui_text_width(const char *s) { return MeasureTextEx(uiFont, s, UI_FONT_SIZE, 0).x; }
float ui_mono_width(const char *s) { return MeasureTextEx(monoFont, s, UI_MONO_SIZE, 0).x; }
float ui_mono_char_width(void) { return MeasureTextEx(monoFont, "M", UI_MONO_SIZE, 0).x; }

void ui_label(Rectangle r, const char *s, Color c, int align)
{
    char buf[256];
    snprintf(buf, sizeof buf, "%s", s);
    float avail = r.width - 4;
    float w = ui_text_width(buf);
    if (w > avail) {
        size_t n = strlen(buf);
        while (n > 0 && w > avail) {
            n--;
            snprintf(buf + n, sizeof buf - n, "..");
            w = ui_text_width(buf);
        }
    }
    float x = align == 1 ? r.x + (r.width - w) / 2 : align == 2 ? r.x + r.width - w - 2 : r.x + 2;
    ui_text(buf, x, r.y + (r.height - UI_FONT_SIZE) / 2.0f, c);
}

void ui_heading(Rectangle r, const char *s)
{
    ui_label(r, s, theme.dim, 0);
}

/* ------------------------------------------------------------------ */
/* Containers                                                         */
/* ------------------------------------------------------------------ */

void ui_panel(Rectangle r)
{
    DrawRectangleRec(r, theme.panel);
    DrawRectangleLinesEx(r, 1, theme.border);
}

void ui_panel_alt(Rectangle r)
{
    DrawRectangleRec(r, theme.panel2);
    DrawRectangleLinesEx(r, 1, theme.border);
}

Rectangle ui_window(Rectangle r, const char *title)
{
    DrawRectangleRec((Rectangle){ r.x + 6, r.y + 6, r.width, r.height }, (Color){ 0, 0, 0, 110 });
    DrawRectangleRec(r, theme.panel);
    DrawRectangleRec((Rectangle){ r.x, r.y, r.width, 30 }, theme.panel2);
    DrawRectangleLinesEx(r, 1, theme.border);
    ui_label((Rectangle){ r.x + 10, r.y, r.width - 20, 30 }, title, theme.text, 0);
    return (Rectangle){ r.x + UI_PAD, r.y + 30 + UI_PAD, r.width - UI_PAD * 2, r.height - 30 - UI_PAD * 2 };
}

void ui_tooltip(Rectangle r, const char *text)
{
    if (!ui_hover(r)) return;
    snprintf(U.tip, sizeof U.tip, "%s", text);
    U.tipSet = true;
}

/* ------------------------------------------------------------------ */
/* Widgets                                                            */
/* ------------------------------------------------------------------ */

bool ui_button_ex(Rectangle r, const char *label, bool active, bool enabled)
{
    bool hot = enabled && ui_hover(r);
    Color bg = active ? theme.sel : hot ? theme.hover : theme.panel2;
    DrawRectangleRec(r, bg);
    DrawRectangleLinesEx(r, 1, active ? theme.accent : theme.border);
    ui_label(r, label, enabled ? theme.text : theme.border, 1);
    return enabled && ui_clicked(r);
}

bool ui_button(Rectangle r, const char *label) { return ui_button_ex(r, label, false, true); }

bool ui_checkbox(Rectangle r, const char *label, bool *value)
{
    Rectangle box = { r.x, r.y + (r.height - 16) / 2, 16, 16 };
    bool hot = ui_hover(r);
    DrawRectangleRec(box, hot ? theme.hover : theme.field);
    DrawRectangleLinesEx(box, 1, *value ? theme.accent : theme.border);
    if (*value) DrawRectangleRec((Rectangle){ box.x + 4, box.y + 4, 8, 8 }, theme.accent);
    ui_label((Rectangle){ r.x + 22, r.y, r.width - 22, r.height }, label, theme.text, 0);
    if (ui_clicked(r)) {
        *value = !*value;
        return true;
    }
    return false;
}

/* Character index nearest to pixel offset x within s. */
static int index_at(const char *s, float x)
{
    char tmp[512];
    int n = (int)strlen(s);
    float prev = 0;
    for (int i = 1; i <= n && i < (int)sizeof tmp; i++) {
        memcpy(tmp, s, (size_t)i);
        tmp[i] = '\0';
        float w = ui_text_width(tmp);
        if (x < (prev + w) / 2) return i - 1;
        prev = w;
    }
    return n;
}

static float prefix_width(const char *s, int n)
{
    char tmp[512];
    if (n > (int)sizeof tmp - 1) n = (int)sizeof tmp - 1;
    memcpy(tmp, s, (size_t)n);
    tmp[n] = '\0';
    return ui_text_width(tmp);
}

static void insert_text(char *buf, int size, const char *text)
{
    int len = (int)strlen(buf), add = 0;
    while (text[add] && text[add] != '\n' && text[add] != '\r') add++;
    if (len + add >= size) add = size - 1 - len;
    if (add <= 0) return;
    memmove(buf + U.cursor + add, buf + U.cursor, (size_t)(len - U.cursor + 1));
    memcpy(buf + U.cursor, text, (size_t)add);
    U.cursor += add;
}

/* Shared single-line editing. `id` identifies focus; buf is edited in place. */
static bool edit_line(Rectangle r, char *buf, int size, const void *id, bool selectAllOnFocus)
{
    bool changed = false;
    bool focused = U.focus == id;
    Rectangle inner = { r.x + 6, r.y, r.width - 12, r.height };

    if (ui_hover(r)) U.wantIBeam = true;
    if (ui_pressed(r)) {
        if (!focused) {
            U.selectAll = selectAllOnFocus;
            U.scrollX = 0;
        } else {
            U.selectAll = false;
        }
        U.focus = id;
        focused = true;
        U.blink = 0;
        U.cursor = index_at(buf, U.mouse.x - inner.x + U.scrollX);
    }
    if (U.focus == id) U.focusClaimed = U.focusClaimed || (U.pressed && ui_hover(r));

    if (focused && U.input) {
        int len = (int)strlen(buf);
        if (U.cursor > len) U.cursor = len;
        if (ui_cmd_down() && IsKeyPressed(KEY_A)) U.selectAll = true;
        if (ui_cmd_down() && IsKeyPressed(KEY_C)) SetClipboardText(buf);
        if (ui_cmd_down() && IsKeyPressed(KEY_X)) { SetClipboardText(buf); buf[0] = '\0'; U.cursor = 0; U.selectAll = false; changed = true; }
        if (ui_cmd_down() && IsKeyPressed(KEY_V)) {
            const char *clip = GetClipboardText();
            if (clip) {
                if (U.selectAll) { buf[0] = '\0'; U.cursor = 0; U.selectAll = false; }
                insert_text(buf, size, clip);
                changed = true;
            }
        }
        int ch;
        while ((ch = GetCharPressed()) != 0) {
            if (ch < 32 || ch > 126) continue;
            if (U.selectAll) { buf[0] = '\0'; U.cursor = 0; U.selectAll = false; }
            char s[2] = { (char)ch, 0 };
            insert_text(buf, size, s);
            changed = true;
        }
        len = (int)strlen(buf);
        if (key_rep(KEY_BACKSPACE)) {
            if (U.selectAll) { buf[0] = '\0'; U.cursor = 0; U.selectAll = false; changed = true; }
            else if (U.cursor > 0) {
                memmove(buf + U.cursor - 1, buf + U.cursor, (size_t)(len - U.cursor + 1));
                U.cursor--;
                changed = true;
            }
        }
        if (key_rep(KEY_DELETE)) {
            if (U.selectAll) { buf[0] = '\0'; U.cursor = 0; U.selectAll = false; changed = true; }
            else if (U.cursor < len) {
                memmove(buf + U.cursor, buf + U.cursor + 1, (size_t)(len - U.cursor));
                changed = true;
            }
        }
        len = (int)strlen(buf);
        if (key_rep(KEY_LEFT)) { U.cursor = U.selectAll ? 0 : (U.cursor > 0 ? U.cursor - 1 : 0); U.selectAll = false; U.blink = 0; }
        if (key_rep(KEY_RIGHT)) { U.cursor = U.selectAll ? len : (U.cursor < len ? U.cursor + 1 : len); U.selectAll = false; U.blink = 0; }
        if (IsKeyPressed(KEY_HOME)) { U.cursor = 0; U.selectAll = false; }
        if (IsKeyPressed(KEY_END)) { U.cursor = len; U.selectAll = false; }
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB))
            U.focus = NULL;
    }

    DrawRectangleRec(r, theme.field);
    DrawRectangleLinesEx(r, 1, focused ? theme.accent : ui_hover(r) ? theme.dim : theme.border);

    float scroll = 0;
    if (focused) {
        float caret = prefix_width(buf, U.cursor);
        if (caret - U.scrollX > inner.width - 2) U.scrollX = caret - inner.width + 2;
        if (caret - U.scrollX < 0) U.scrollX = caret;
        scroll = U.scrollX;
    }
    float ty = r.y + (r.height - UI_FONT_SIZE) / 2.0f;
    BeginScissorMode((int)inner.x, (int)r.y, (int)inner.width + 1, (int)r.height);
    if (focused && U.selectAll && buf[0])
        DrawRectangleRec((Rectangle){ inner.x - scroll, ty - 1, ui_text_width(buf), UI_FONT_SIZE + 2 }, theme.sel);
    ui_text(buf, inner.x - scroll, ty, theme.text);
    if (focused && fmodf(U.blink, 1.0f) < 0.6f) {
        float cx = inner.x + prefix_width(buf, U.cursor) - scroll;
        DrawRectangleRec((Rectangle){ cx, ty - 1, 1, UI_FONT_SIZE + 2 }, theme.text);
    }
    EndScissorMode();
    return changed;
}

bool ui_textfield(Rectangle r, char *buf, int size)
{
    return edit_line(r, buf, size, buf, false);
}

static bool number_field(Rectangle r, const void *id, char *display, double *value, double lo, double hi, double step, bool integer)
{
    bool changed = false;
    float bw = 18;
    Rectangle field = { r.x, r.y, r.width - bw * 2, r.height };
    Rectangle minus = { r.x + r.width - bw * 2, r.y, bw, r.height };
    Rectangle plus = { r.x + r.width - bw, r.y, bw, r.height };

    if (U.focus == id) {
        if (edit_line(field, U.numBuf, sizeof U.numBuf, id, true)) {
            char *end;
            double v = strtod(U.numBuf, &end);
            if (end != U.numBuf && v >= lo && v <= hi) {
                *value = integer ? floor(v) : v;
                changed = true;
            }
        }
    } else {
        if (ui_pressed(field)) snprintf(U.numBuf, sizeof U.numBuf, "%s", display);
        edit_line(field, display, 32, id, true);
    }
    if (ui_button(minus, "-")) { *value = fmax(lo, *value - step); changed = true; U.focus = NULL; }
    if (ui_button(plus, "+")) { *value = fmin(hi, *value + step); changed = true; U.focus = NULL; }
    return changed;
}

bool ui_intfield(Rectangle r, int *value, int lo, int hi)
{
    char display[32];
    snprintf(display, sizeof display, "%d", *value);
    double v = *value;
    bool changed = number_field(r, value, display, &v, lo, hi, 1, true);
    if (changed) *value = (int)v;
    return changed;
}

bool ui_floatfield(Rectangle r, float *value, float lo, float hi, float step)
{
    char display[32];
    snprintf(display, sizeof display, "%g", *value);
    double v = *value;
    bool changed = number_field(r, value, display, &v, lo, hi, step, false);
    if (changed) *value = (float)v;
    return changed;
}

bool ui_dropdown(Rectangle r, const char *const *items, int count, int *selected)
{
    bool changed = false;
    if (U.ddChanged == selected) {
        *selected = U.ddChangedValue;
        U.ddChanged = NULL;
        changed = true;
    }

    bool open = U.ddSel == selected;
    bool hot = ui_hover(r);
    DrawRectangleRec(r, hot || open ? theme.hover : theme.field);
    DrawRectangleLinesEx(r, 1, open ? theme.accent : theme.border);
    const char *cur = (*selected >= 0 && *selected < count) ? items[*selected] : "";
    ui_label((Rectangle){ r.x + 6, r.y, r.width - 26, r.height }, cur, theme.text, 0);
    float ax = r.x + r.width - 14, ay = r.y + r.height / 2;
    DrawTriangle((Vector2){ ax - 4, ay - 2 }, (Vector2){ ax, ay + 3 }, (Vector2){ ax + 4, ay - 2 }, theme.dim);

    if (ui_pressed(r) && count > 0) {
        U.ddSel = selected;
        U.ddScroll = 0;
        U.consumed = true;
        open = true;
        int visible = count < DD_MAX_VISIBLE ? count : DD_MAX_VISIBLE;
        float h = visible * (float)UI_ROW + 2;
        float y = r.y + r.height;
        if (y + h > GetScreenHeight() - 4) y = r.y - h;
        U.ddRect = (Rectangle){ r.x, y, fmaxf(r.width, 120), h };
        if (*selected >= DD_MAX_VISIBLE) U.ddScroll = (*selected - DD_MAX_VISIBLE / 2) * (float)UI_ROW;
    }
    if (open) {
        U.ddCount = count < MAX_DD_ITEMS ? count : MAX_DD_ITEMS;
        for (int i = 0; i < U.ddCount; i++) snprintf(U.ddItems[i], sizeof U.ddItems[i], "%s", items[i]);
    }
    return changed;
}

float ui_scroll(Rectangle r, float *scroll, float contentHeight)
{
    if (ui_hover(r)) *scroll -= GetMouseWheelMoveV().y * UI_ROW * 2;
    float max = contentHeight - r.height;
    if (*scroll > max) *scroll = max;
    if (*scroll < 0) *scroll = 0;
    return *scroll;
}

bool ui_list(Rectangle r, const char *const *items, int count, int *selected, float *scroll, bool *activated)
{
    bool changed = false;
    DrawRectangleRec(r, theme.field);
    DrawRectangleLinesEx(r, 1, theme.border);
    Rectangle in = { r.x + 1, r.y + 1, r.width - 2, r.height - 2 };
    float content = count * (float)UI_ROW;
    ui_scroll(in, scroll, content);

    BeginScissorMode((int)in.x, (int)in.y, (int)in.width, (int)in.height);
    for (int i = 0; i < count; i++) {
        Rectangle row = { in.x, in.y + i * UI_ROW - *scroll, in.width, UI_ROW };
        if (row.y + row.height < in.y || row.y > in.y + in.height) continue;
        bool hot = ui_hover(row) && CheckCollisionPointRec(U.mouse, in);
        if (i == *selected) DrawRectangleRec(row, theme.sel);
        else if (hot) DrawRectangleRec(row, theme.hover);
        ui_label((Rectangle){ row.x + 8, row.y, row.width - 12, row.height }, items[i], theme.text, 0);
        if (hot && U.pressed) {
            if (*selected != i) changed = true;
            *selected = i;
            if (U.dbl && activated) *activated = true;
        }
    }
    EndScissorMode();

    if (content > in.height) {
        float bar = in.height * in.height / content;
        float pos = in.y + (*scroll / (content - in.height)) * (in.height - bar);
        DrawRectangleRec((Rectangle){ in.x + in.width - 4, pos, 3, bar }, theme.border);
    }
    return changed;
}

/* ------------------------------------------------------------------ */
/* Status                                                             */
/* ------------------------------------------------------------------ */

void ui_status(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(U.status, sizeof U.status, fmt, ap);
    va_end(ap);
    U.statusTime = GetTime();
}

const char *ui_status_text(float *alpha)
{
    double age = GetTime() - U.statusTime;
    *alpha = age < 4 ? 1.0f : age < 5 ? (float)(5 - age) : 0.0f;
    return U.status;
}
