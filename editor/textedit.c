#include "textedit.h"
#include "eui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GUTTER   40
#define LINE_H   18
#define TEXT_PAD 6

static const char *const KEYWORDS[] = {
    "say", "name", "set", "clear", "var", "give", "take", "warp", "wait",
    "move", "move_nowait", "waitmoves", "stay", "portrait", "notify", "quest", "music", "sound", NULL,
};
static const char *const BLOCK_KEYWORDS[] = {
    "if", "ifnot", "else", "endif", "choice", "option", "endchoice", NULL,
};

/* ------------------------------------------------------------------ */
/* Buffer                                                             */
/* ------------------------------------------------------------------ */

static void reserve(TextEdit *te, int need)
{
    if (need + 1 <= te->cap) return;
    int cap = te->cap ? te->cap : 256;
    while (cap < need + 1) cap *= 2;
    te->text = realloc(te->text, (size_t)cap);
    te->cap = cap;
}

static void clear_undo(TextEdit *te)
{
    for (int i = 0; i < te->undoCount; i++) free(te->undo[i]);
    te->undoCount = te->undoPos = 0;
}

void te_set(TextEdit *te, const char *text)
{
    te->len = 0;
    reserve(te, (int)strlen(text));
    for (const char *p = text; *p; p++) {
        if (*p == '\r') continue;
        if (*p == '\t') { reserve(te, te->len + 2); te->text[te->len++] = ' '; te->text[te->len++] = ' '; continue; }
        te->text[te->len++] = *p;
    }
    te->text[te->len] = '\0';
    te->cursor = te->anchor = 0;
    te->scrollX = te->scrollY = 0;
    te->markCount = 0;
    clear_undo(te);
}

void te_free(TextEdit *te)
{
    clear_undo(te);
    free(te->text);
    *te = (TextEdit){ 0 };
}

const char *te_text(const TextEdit *te) { return te->text ? te->text : ""; }
void te_clear_marks(TextEdit *te) { te->markCount = 0; }

void te_mark_line(TextEdit *te, int line)
{
    if (te->markCount < TE_MAX_MARKS) te->markLines[te->markCount++] = line;
}

static int line_start(const TextEdit *te, int i)
{
    while (i > 0 && te->text[i - 1] != '\n') i--;
    return i;
}

static int line_end(const TextEdit *te, int i)
{
    while (i < te->len && te->text[i] != '\n') i++;
    return i;
}

static int line_count(const TextEdit *te)
{
    int n = 1;
    for (int i = 0; i < te->len; i++) if (te->text[i] == '\n') n++;
    return n;
}

static int line_index_of(const TextEdit *te, int pos)
{
    int n = 0;
    for (int i = 0; i < pos && i < te->len; i++) if (te->text[i] == '\n') n++;
    return n;
}

static int pos_of_line(const TextEdit *te, int line)
{
    int i = 0;
    while (line > 0 && i < te->len) { if (te->text[i++] == '\n') line--; }
    return i;
}

static bool has_sel(const TextEdit *te) { return te->cursor != te->anchor; }
static int sel_min(const TextEdit *te) { return te->cursor < te->anchor ? te->cursor : te->anchor; }
static int sel_max(const TextEdit *te) { return te->cursor > te->anchor ? te->cursor : te->anchor; }

/* Undo: snapshot before an edit, grouping keystrokes typed in quick succession. */
static void snapshot(TextEdit *te, bool forceNewGroup)
{
    double now = GetTime();
    if (!forceNewGroup && now - te->lastEditTime < 0.8 && te->undoPos > 0) { te->lastEditTime = now; return; }
    te->lastEditTime = now;
    for (int i = te->undoPos; i < te->undoCount; i++) free(te->undo[i]); /* drop redo branch */
    te->undoCount = te->undoPos;
    if (te->undoCount == TE_UNDO) {
        free(te->undo[0]);
        memmove(te->undo, te->undo + 1, sizeof te->undo[0] * (TE_UNDO - 1));
        memmove(te->undoCursor, te->undoCursor + 1, sizeof te->undoCursor[0] * (TE_UNDO - 1));
        te->undoCount--;
    }
    te->undo[te->undoCount] = strdup(te_text(te));
    te->undoCursor[te->undoCount] = te->cursor;
    te->undoPos = ++te->undoCount;
}

static void restore(TextEdit *te, int idx)
{
    const char *s = te->undo[idx];
    te->len = (int)strlen(s);
    reserve(te, te->len);
    memcpy(te->text, s, (size_t)te->len + 1);
    te->cursor = te->anchor = te->undoCursor[idx] <= te->len ? te->undoCursor[idx] : te->len;
}

static void do_undo(TextEdit *te)
{
    if (te->undoPos == 0) return;
    if (te->undoPos == te->undoCount) { /* save current state so redo can come back */
        snapshot(te, true);
        te->undoPos--;
    }
    te->undoPos--;
    restore(te, te->undoPos);
    te->lastEditTime = 0;
}

static void do_redo(TextEdit *te)
{
    if (te->undoPos + 1 >= te->undoCount) return;
    te->undoPos++;
    restore(te, te->undoPos);
    te->lastEditTime = 0;
}

static void delete_range(TextEdit *te, int a, int b)
{
    if (b <= a) return;
    memmove(te->text + a, te->text + b, (size_t)(te->len - b + 1));
    te->len -= b - a;
    te->cursor = te->anchor = a;
}

static void delete_selection(TextEdit *te)
{
    if (has_sel(te)) delete_range(te, sel_min(te), sel_max(te));
}

static void insert(TextEdit *te, const char *s, int n)
{
    delete_selection(te);
    reserve(te, te->len + n);
    memmove(te->text + te->cursor + n, te->text + te->cursor, (size_t)(te->len - te->cursor + 1));
    memcpy(te->text + te->cursor, s, (size_t)n);
    te->len += n;
    te->cursor += n;
    te->anchor = te->cursor;
}

void te_insert(TextEdit *te, const char *text)
{
    if (!te->text) te_set(te, "");
    snapshot(te, true);
    int ls = line_start(te, te->cursor), ind = 0;
    while (ls + ind < te->len && te->text[ls + ind] == ' ') ind++;
    for (const char *p = text; *p; p++) {
        insert(te, p, 1);
        if (*p == '\n') for (int i = 0; i < ind; i++) insert(te, " ", 1);
    }
}

/* ------------------------------------------------------------------ */
/* Input                                                              */
/* ------------------------------------------------------------------ */

static bool key_rep(int key) { return IsKeyPressed(key) || IsKeyPressedRepeat(key); }

static void move_to(TextEdit *te, int pos, bool extend)
{
    if (pos < 0) pos = 0;
    if (pos > te->len) pos = te->len;
    te->cursor = pos;
    if (!extend) te->anchor = pos;
}

static int pos_from_point(const TextEdit *te, Rectangle r, Vector2 p)
{
    float cw = ui_mono_char_width();
    int line = (int)((p.y - r.y - TEXT_PAD + te->scrollY) / LINE_H);
    int lines = line_count(te);
    if (line < 0) return 0;
    if (line >= lines) return te->len;
    int start = pos_of_line(te, line), end = line_end(te, start);
    int col = (int)roundf((p.x - r.x - GUTTER - TEXT_PAD + te->scrollX) / cw);
    if (col < 0) col = 0;
    return start + col < end ? start + col : end;
}

static bool handle_keys(TextEdit *te)
{
    bool changed = false;
    bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    bool cmd = ui_cmd_down();

    if (cmd && IsKeyPressed(KEY_Z)) {
        if (shift) do_redo(te); else do_undo(te);
        return true;
    }
    if (cmd && IsKeyPressed(KEY_Y)) { do_redo(te); return true; }
    if (cmd && IsKeyPressed(KEY_A)) { te->anchor = 0; te->cursor = te->len; }
    if (cmd && (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_X)) && has_sel(te)) {
        int a = sel_min(te), b = sel_max(te);
        char saved = te->text[b];
        te->text[b] = '\0';
        SetClipboardText(te->text + a);
        te->text[b] = saved;
        if (IsKeyPressed(KEY_X)) { snapshot(te, true); delete_selection(te); changed = true; }
    }
    if (cmd && IsKeyPressed(KEY_V)) {
        const char *clip = GetClipboardText();
        if (clip && *clip) {
            snapshot(te, true);
            for (const char *p = clip; *p; p++) {
                if (*p == '\r') continue;
                if (*p == '\t') insert(te, "  ", 2);
                else insert(te, p, 1);
            }
            changed = true;
        }
    }

    int ch;
    while ((ch = GetCharPressed()) != 0) {
        if (ch < 32 || ch > 126) continue;
        snapshot(te, false);
        char c = (char)ch;
        insert(te, &c, 1);
        changed = true;
    }

    if (key_rep(KEY_ENTER) || key_rep(KEY_KP_ENTER)) {
        snapshot(te, true);
        /* auto-indent: keep the current line's indentation */
        int ls = line_start(te, sel_min(te)), ind = 0;
        while (ls + ind < te->len && te->text[ls + ind] == ' ') ind++;
        insert(te, "\n", 1);
        for (int i = 0; i < ind; i++) insert(te, " ", 1);
        changed = true;
    }
    if (key_rep(KEY_TAB)) {
        snapshot(te, true);
        if (shift) {
            int ls = line_start(te, te->cursor), n = 0;
            while (n < 2 && ls + n < te->len && te->text[ls + n] == ' ') n++;
            if (n) { int c = te->cursor; delete_range(te, ls, ls + n); move_to(te, c - n >= ls ? c - n : ls, false); }
        } else {
            insert(te, "  ", 2);
        }
        changed = true;
    }
    if (key_rep(KEY_BACKSPACE)) {
        snapshot(te, false);
        if (has_sel(te)) delete_selection(te);
        else if (te->cursor > 0) {
            /* delete a whole indent step when in leading spaces */
            int ls = line_start(te, te->cursor), n = 1;
            bool allSpaces = true;
            for (int i = ls; i < te->cursor; i++) if (te->text[i] != ' ') allSpaces = false;
            if (allSpaces && te->cursor - ls >= 2 && (te->cursor - ls) % 2 == 0) n = 2;
            delete_range(te, te->cursor - n, te->cursor);
        }
        changed = true;
    }
    if (key_rep(KEY_DELETE)) {
        snapshot(te, false);
        if (has_sel(te)) delete_selection(te);
        else if (te->cursor < te->len) delete_range(te, te->cursor, te->cursor + 1);
        changed = true;
    }

    int ls = line_start(te, te->cursor);
    int col = te->cursor - ls;
    if (key_rep(KEY_LEFT)) {
        if (has_sel(te) && !shift) move_to(te, sel_min(te), false);
        else move_to(te, te->cursor - 1, shift);
        te->preferredCol = te->cursor - line_start(te, te->cursor);
    }
    if (key_rep(KEY_RIGHT)) {
        if (has_sel(te) && !shift) move_to(te, sel_max(te), false);
        else move_to(te, te->cursor + 1, shift);
        te->preferredCol = te->cursor - line_start(te, te->cursor);
    }
    if (key_rep(KEY_UP)) {
        if (cmd) move_to(te, 0, shift);
        else if (ls > 0) {
            int prev = line_start(te, ls - 1), pe = ls - 1;
            int c = te->preferredCol > col ? te->preferredCol : col;
            move_to(te, prev + c < pe ? prev + c : pe, shift);
        } else move_to(te, 0, shift);
    }
    if (key_rep(KEY_DOWN)) {
        int le = line_end(te, te->cursor);
        if (cmd) move_to(te, te->len, shift);
        else if (le < te->len) {
            int next = le + 1, ne = line_end(te, next);
            int c = te->preferredCol > col ? te->preferredCol : col;
            move_to(te, next + c < ne ? next + c : ne, shift);
        } else move_to(te, te->len, shift);
    }
    if (IsKeyPressed(KEY_HOME) || (cmd && key_rep(KEY_LEFT))) { move_to(te, ls, shift); te->preferredCol = 0; }
    if (IsKeyPressed(KEY_END) || (cmd && key_rep(KEY_RIGHT))) { move_to(te, line_end(te, te->cursor), shift); te->preferredCol = 1 << 20; }
    if (IsKeyPressed(KEY_ESCAPE)) ui_unfocus();
    return changed;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                            */
/* ------------------------------------------------------------------ */

static bool in_list(const char *word, const char *const *list)
{
    for (int i = 0; list[i]; i++) if (!strcmp(word, list[i])) return true;
    return false;
}

static void draw_line_text(const char *s, int n, float x, float y)
{
    char buf[512];
    if (n > (int)sizeof buf - 1) n = (int)sizeof buf - 1;
    memcpy(buf, s, (size_t)n);
    buf[n] = '\0';

    int i = 0;
    while (buf[i] == ' ') i++;
    float cw = ui_mono_char_width();
    if (buf[i] == '#') { ui_text_mono(buf + i, x + i * cw, y, theme.dim); return; }

    int w = i;
    while (buf[w] && buf[w] != ' ') w++;
    char word[32] = "";
    if (w - i < (int)sizeof word) { memcpy(word, buf + i, (size_t)(w - i)); word[w - i] = '\0'; }
    Color kc = in_list(word, BLOCK_KEYWORDS) ? (Color){ 200, 140, 240, 255 }
             : in_list(word, KEYWORDS) ? (Color){ 110, 170, 255, 255 } : theme.text;
    char saved = buf[w];
    buf[w] = '\0';
    ui_text_mono(buf + i, x + i * cw, y, kc);
    buf[w] = saved;
    if (buf[w]) ui_text_mono(buf + w, x + w * cw, y, theme.text);
}

bool te_draw(TextEdit *te, Rectangle r)
{
    if (!te->text) te_set(te, "");
    bool changed = false;
    bool focused = ui_has_focus(te);
    float cw = ui_mono_char_width();
    Rectangle textArea = { r.x + GUTTER, r.y, r.width - GUTTER, r.height };

    /* mouse */
    if (ui_hover(textArea)) ui_request_ibeam();
    if (ui_pressed(r)) {
        ui_take_focus(te);
        focused = true;
        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        move_to(te, pos_from_point(te, r, GetMousePosition()), shift);
        te->dragging = true;
        te->preferredCol = te->cursor - line_start(te, te->cursor);
    }
    if (te->dragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) move_to(te, pos_from_point(te, r, GetMousePosition()), true);
        else te->dragging = false;
    }
    if (focused) ui_take_focus(te); /* keep focus claimed while active */
    if (focused && ui_input_enabled()) changed = handle_keys(te);

    /* scrolling */
    int lines = line_count(te);
    float contentH = lines * LINE_H + TEXT_PAD * 2;
    ui_scroll(r, &te->scrollY, contentH);
    if (focused && (changed || IsKeyDown(KEY_UP) || IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_RIGHT) || te->dragging)) {
        int cl = line_index_of(te, te->cursor);
        float cy = cl * LINE_H;
        if (cy < te->scrollY) te->scrollY = cy;
        if (cy + LINE_H > te->scrollY + r.height - TEXT_PAD * 2) te->scrollY = cy + LINE_H - r.height + TEXT_PAD * 2;
        float cx = (te->cursor - line_start(te, te->cursor)) * cw;
        if (cx < te->scrollX) te->scrollX = cx;
        if (cx > te->scrollX + textArea.width - TEXT_PAD * 2 - cw) te->scrollX = cx - textArea.width + TEXT_PAD * 2 + cw;
    }

    /* background */
    DrawRectangleRec(r, theme.field);
    DrawRectangleRec((Rectangle){ r.x, r.y, GUTTER, r.height }, theme.panel);
    DrawRectangleLinesEx(r, 1, focused ? theme.accent : theme.border);

    BeginScissorMode((int)r.x + 1, (int)r.y + 1, (int)r.width - 2, (int)r.height - 2);
    int first = (int)(te->scrollY / LINE_H);
    int smin = sel_min(te), smax = sel_max(te);
    int pos = pos_of_line(te, first);
    for (int line = first; line < lines; line++) {
        float y = r.y + TEXT_PAD + line * LINE_H - te->scrollY;
        if (y > r.y + r.height) break;
        int end = line_end(te, pos);

        for (int m = 0; m < te->markCount; m++)
            if (te->markLines[m] == line + 1)
                DrawRectangleRec((Rectangle){ r.x + GUTTER, y - 1, r.width - GUTTER, LINE_H }, (Color){ 140, 40, 40, 90 });

        if (has_sel(te) && smin <= end && smax >= pos) {
            int a = smin > pos ? smin : pos, b = smax < end ? smax : end;
            float x0 = textArea.x + TEXT_PAD + (a - pos) * cw - te->scrollX;
            float w = (b - a) * cw + (smax > end ? cw * 0.5f : 0);
            DrawRectangleRec((Rectangle){ x0, y - 1, w, LINE_H }, theme.sel);
        }

        char num[16];
        snprintf(num, sizeof num, "%d", line + 1);
        ui_text_mono(num, r.x + GUTTER - 8 - ui_mono_width(num), y, theme.border);

        BeginScissorMode((int)textArea.x, (int)r.y + 1, (int)textArea.width - 1, (int)r.height - 2);
        draw_line_text(te->text + pos, end - pos, textArea.x + TEXT_PAD - te->scrollX, y);
        if (focused && te->cursor >= pos && te->cursor <= end && fmodf((float)GetTime(), 1.0f) < 0.6f) {
            float cx = textArea.x + TEXT_PAD + (te->cursor - pos) * cw - te->scrollX;
            DrawRectangleRec((Rectangle){ cx, y - 1, 2, LINE_H }, theme.text);
        }
        BeginScissorMode((int)r.x + 1, (int)r.y + 1, (int)r.width - 2, (int)r.height - 2);
        pos = end + 1;
    }
    EndScissorMode();
    return changed;
}
