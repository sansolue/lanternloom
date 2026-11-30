#include "menu.h"
#include "assets.h"
#include "dialogue.h"
#include "ui.h"
#include "audio.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* Choice menu                                                        */
/* ------------------------------------------------------------------ */

void choice_open(ChoiceMenu *m, const char labels[][OPTION_LEN], int count, int cancelIndex)
{
    memset(m, 0, sizeof *m);
    m->active = count > 0;
    m->count = count < MAX_OPTIONS ? count : MAX_OPTIONS;
    m->cancelIndex = cancelIndex;
    for (int i = 0; i < m->count; i++) snprintf(m->labels[i], OPTION_LEN, "%s", labels[i]);
}

void choice_update(ChoiceMenu *m, float dt)
{
    if (!m->active) return;
    m->time += dt;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { m->cursor = (m->cursor + m->count - 1) % m->count; ui_sound(UI_SND_CURSOR); }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { m->cursor = (m->cursor + 1) % m->count; ui_sound(UI_SND_CURSOR); }

    if (ui_confirm_pressed()) {
        m->result = m->cursor;
        m->active = false;
        ui_sound(UI_SND_CONFIRM);
    } else if (m->cancelIndex >= 0 && ui_cancel_pressed()) {
        m->result = m->cancelIndex;
        m->active = false;
        ui_sound(UI_SND_CANCEL);
    }
}

void choice_draw(const ChoiceMenu *m, bool withDialogue)
{
    if (!m->active) return;
    int w = 0;
    for (int i = 0; i < m->count; i++) {
        int lw = MeasureText(m->labels[i], FONT_SIZE);
        if (lw > w) w = lw;
    }
    w += 24;
    int h = m->count * UI_LINE_H + 10;
    int x = withDialogue ? VIRTUAL_W - 6 - w : (VIRTUAL_W - w) / 2;
    int y = withDialogue ? (int)dialogue_top() - h - 2 : (VIRTUAL_H - h) / 2;

    ui_panel((Rectangle){ (float)x, (float)y, (float)w, (float)h });
    for (int i = 0; i < m->count; i++) {
        int ty = y + 6 + i * UI_LINE_H;
        DrawText(m->labels[i], x + 16, ty, FONT_SIZE, i == m->cursor ? UI_TEXT : UI_DIM);
        if (i == m->cursor) ui_cursor(x + 6, ty + 4, m->time);
    }
}

/* ------------------------------------------------------------------ */
/* Inventory screen                                                   */
/* ------------------------------------------------------------------ */

#define INV_X       8
#define INV_Y       8
#define INV_W       (VIRTUAL_W - 16)
#define LIST_TOP    (INV_Y + 24)
#define ROW_H       18
#define VISIBLE     8
#define DESC_H      44

void inventory_menu_open(InventoryMenu *m)
{
    memset(m, 0, sizeof *m);
    m->open = true;
}

void inventory_menu_toast(InventoryMenu *m, const char *text)
{
    snprintf(m->toast, sizeof m->toast, "%s", text);
    m->toastTimer = 1.5f;
}

int inventory_menu_update(InventoryMenu *m, const Inventory *inv, float dt)
{
    if (!m->open) return -1;
    m->time += dt;
    if (m->toastTimer > 0) m->toastTimer -= dt;

    if (inv->count > 0) {
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { m->cursor = (m->cursor + inv->count - 1) % inv->count; ui_sound(UI_SND_CURSOR); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { m->cursor = (m->cursor + 1) % inv->count; ui_sound(UI_SND_CURSOR); }
    }
    if (m->cursor >= inv->count) m->cursor = inv->count > 0 ? inv->count - 1 : 0;
    if (m->cursor < m->scroll) m->scroll = m->cursor;
    if (m->cursor >= m->scroll + VISIBLE) m->scroll = m->cursor - VISIBLE + 1;

    if (ui_cancel_pressed() || IsKeyPressed(KEY_I) || IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_C)) {
        m->open = false;
        ui_sound(UI_SND_CANCEL);
        return -1;
    }
    if (inv->count > 0 && ui_confirm_pressed()) { ui_sound(UI_SND_CONFIRM); return m->cursor; }
    return -1;
}

static void draw_icon(int icon, int x, int y)
{
    if (icon < 0) return;
    Texture2D tex = assets_texture(ITEM_ICONS);
    int cols = tex.width / 16;
    if (cols <= 0) cols = 1;
    Rectangle src = { (float)((icon % cols) * 16), (float)((icon / cols) * 16), 16, 16 };
    DrawTextureRec(tex, src, (Vector2){ (float)x, (float)y }, WHITE);
}

void inventory_menu_draw(const InventoryMenu *m, const Inventory *inv, const ItemDb *db, int gold)
{
    if (!m->open) return;
    DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 0, 0, 0, 120 });

    int listH = VISIBLE * ROW_H + 6;
    ui_panel((Rectangle){ INV_X, INV_Y, INV_W, (float)(listH + 26) });
    DrawText("Items", INV_X + 8, INV_Y + 7, FONT_SIZE, UI_ACCENT);

    char goldText[32];
    snprintf(goldText, sizeof goldText, "%d G", gold);
    DrawText(goldText, INV_X + INV_W - 8 - MeasureText(goldText, FONT_SIZE), INV_Y + 7, FONT_SIZE, UI_TEXT);
    DrawLine(INV_X + 4, INV_Y + 20, INV_X + INV_W - 4, INV_Y + 20, UI_DIM);

    if (inv->count == 0)
        DrawText("You aren't carrying anything.", INV_X + 16, LIST_TOP + 6, FONT_SIZE, UI_DIM);

    for (int row = 0; row < VISIBLE && m->scroll + row < inv->count; row++) {
        int i = m->scroll + row;
        const InvSlot *slot = &inv->slots[i];
        const ItemDef *def = itemdb_find(db, slot->id);
        int y = LIST_TOP + row * ROW_H;
        bool sel = i == m->cursor;

        if (sel) DrawRectangle(INV_X + 4, y, INV_W - 8, ROW_H - 1, (Color){ 255, 255, 255, 25 });
        if (sel) ui_cursor(INV_X + 8, y + ROW_H / 2, m->time);
        draw_icon(def ? def->icon : -1, INV_X + 18, y + 1);
        DrawText(def ? def->name : slot->id, INV_X + 40, y + 5, FONT_SIZE, sel ? UI_TEXT : UI_DIM);

        char count[16];
        snprintf(count, sizeof count, "x%d", slot->count);
        DrawText(count, INV_X + INV_W - 10 - MeasureText(count, FONT_SIZE), y + 5, FONT_SIZE, sel ? UI_TEXT : UI_DIM);
    }
    if (m->scroll > 0) DrawText("^", INV_X + INV_W / 2, LIST_TOP - 3, FONT_SIZE, UI_DIM);
    if (m->scroll + VISIBLE < inv->count) DrawText("v", INV_X + INV_W / 2, LIST_TOP + listH - 8, FONT_SIZE, UI_DIM);

    Rectangle desc = { INV_X, VIRTUAL_H - 8 - DESC_H, INV_W, DESC_H };
    ui_panel(desc);
    const char *hint = inv->count > 0 ? "Z: use   X: close" : "X: close";
    DrawText(hint, (int)(desc.x + desc.width) - 8 - MeasureText(hint, FONT_SIZE),
             (int)(desc.y + desc.height) - 14, FONT_SIZE, UI_DIM);
    if (m->toastTimer > 0) {
        DrawText(m->toast, (int)desc.x + 8, (int)desc.y + 6, FONT_SIZE, UI_ACCENT);
    } else if (inv->count > 0) {
        const ItemDef *def = itemdb_find(db, inv->slots[m->cursor].id);
        char lines[3][UI_LINE_LEN];
        int n = ui_wrap(def && def->desc[0] ? def->desc : "...", (int)desc.width - 16, lines, 3);
        for (int i = 0; i < n; i++)
            DrawText(lines[i], (int)desc.x + 8, (int)desc.y + 6 + i * UI_LINE_H, FONT_SIZE, UI_TEXT);
    }
}

/* ------------------------------------------------------------------ */
/* Pause menu                                                         */
/* ------------------------------------------------------------------ */

static const char *PAUSE_ITEMS_TEXT[] = { "Items", "Status", "Journal", "Options", "Save", "Load", "Title", "Quit" };
#define PAUSE_COUNT 8

void pause_refresh_slots(PauseMenu *m)
{
    for (int i = 0; i < SAVE_SLOTS; i++) save_read_info(i, &m->slots[i]);
}

void pause_open(PauseMenu *m)
{
    memset(m, 0, sizeof *m);
    m->screen = PAUSE_MAIN;
    pause_refresh_slots(m);
}

void pause_toast(PauseMenu *m, const char *text)
{
    snprintf(m->toast, sizeof m->toast, "%s", text);
    m->toastTimer = 1.8f;
}

static bool up_pressed(void) { return IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W); }
static bool down_pressed(void) { return IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S); }

PauseAction pause_update(PauseMenu *m, float dt, int *slot)
{
    if (m->screen == PAUSE_CLOSED) return PAUSE_NONE;
    m->time += dt;
    if (m->toastTimer > 0) m->toastTimer -= dt;

    if (m->screen == PAUSE_MAIN) {
        if (up_pressed()) { m->cursor = (m->cursor + PAUSE_COUNT - 1) % PAUSE_COUNT; ui_sound(UI_SND_CURSOR); }
        if (down_pressed()) { m->cursor = (m->cursor + 1) % PAUSE_COUNT; ui_sound(UI_SND_CURSOR); }
        if (ui_cancel_pressed()) { m->screen = PAUSE_CLOSED; ui_sound(UI_SND_CANCEL); return PAUSE_NONE; }
        if (!ui_confirm_pressed()) return PAUSE_NONE;
        ui_sound(UI_SND_CONFIRM);
        switch (m->cursor) {
        case 0: return PAUSE_ITEMS;
        case 1: return PAUSE_STATUS;
        case 2: return PAUSE_JOURNAL;
        case 3: return PAUSE_OPTIONS;
        case 4: m->screen = PAUSE_SAVE; m->slot = 0; return PAUSE_NONE;
        case 5: m->screen = PAUSE_LOAD; m->slot = 0; return PAUSE_NONE;
        case 6: m->screen = PAUSE_CLOSED; return PAUSE_TITLE;
        default: return PAUSE_QUIT;
        }
    }

    /* slot picker */
    if (up_pressed()) { m->slot = (m->slot + SAVE_SLOTS - 1) % SAVE_SLOTS; ui_sound(UI_SND_CURSOR); }
    if (down_pressed()) { m->slot = (m->slot + 1) % SAVE_SLOTS; ui_sound(UI_SND_CURSOR); }
    if (ui_cancel_pressed()) { m->screen = PAUSE_MAIN; ui_sound(UI_SND_CANCEL); return PAUSE_NONE; }
    if (!ui_confirm_pressed()) return PAUSE_NONE;
    ui_sound(UI_SND_CONFIRM);
    *slot = m->slot;
    if (m->screen == PAUSE_SAVE) return PAUSE_DO_SAVE;
    if (!m->slots[m->slot].exists) { pause_toast(m, "That slot is empty."); return PAUSE_NONE; }
    return PAUSE_DO_LOAD;
}

static void draw_slot_picker(const SaveInfo *slots, int sel, const char *heading, float time)
{
    char buf[48], timeText[32];
    DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 0, 0, 0, 140 });
    int pw = 220, ph = 26 + SAVE_SLOTS * 28, px = (VIRTUAL_W - pw) / 2, py = (VIRTUAL_H - ph) / 2;
    ui_panel((Rectangle){ (float)px, (float)py, (float)pw, (float)ph });
    DrawText(heading, px + 8, py + 7, FONT_SIZE, UI_ACCENT);
    for (int i = 0; i < SAVE_SLOTS; i++) {
        int ry = py + 22 + i * 28;
        bool isSel = i == sel;
        const SaveInfo *si = &slots[i];
        if (isSel) {
            DrawRectangle(px + 4, ry, pw - 8, 26, (Color){ 255, 255, 255, 25 });
            ui_cursor(px + 8, ry + 13, time);
        }
        Color c = isSel ? UI_TEXT : UI_DIM;
        snprintf(buf, sizeof buf, "Slot %d", i + 1);
        DrawText(buf, px + 18, ry + 3, FONT_SIZE, c);
        if (si->exists) {
            format_play_time(si->playTime, timeText, sizeof timeText);
            DrawText(timeText, px + pw - 10 - MeasureText(timeText, FONT_SIZE), ry + 3, FONT_SIZE, c);
            DrawText(si->title, px + 18, ry + 14, FONT_SIZE, c);
        } else {
            DrawText("- empty -", px + 18, ry + 14, FONT_SIZE, UI_DIM);
        }
    }
}

static void draw_toast(const char *text, float timer)
{
    if (timer <= 0) return;
    int tw = MeasureText(text, FONT_SIZE) + 16;
    Rectangle r = { (float)(VIRTUAL_W - tw) / 2, VIRTUAL_H - 30, (float)tw, 18 };
    ui_panel(r);
    DrawText(text, (int)r.x + 8, (int)r.y + 4, FONT_SIZE, UI_ACCENT);
}

void pause_draw(const PauseMenu *m, int gold, float playTime)
{
    if (m->screen == PAUSE_CLOSED) return;
    DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 0, 0, 0, 120 });

    /* Main list, top right */
    int w = 84, x = VIRTUAL_W - 8 - w, y = 8;
    int h = PAUSE_COUNT * UI_LINE_H + 10;
    ui_panel((Rectangle){ (float)x, (float)y, (float)w, (float)h });
    for (int i = 0; i < PAUSE_COUNT; i++) {
        int ty = y + 6 + i * UI_LINE_H;
        bool sel = i == m->cursor;
        DrawText(PAUSE_ITEMS_TEXT[i], x + 16, ty, FONT_SIZE, sel ? UI_TEXT : UI_DIM);
        if (sel && m->screen == PAUSE_MAIN) ui_cursor(x + 6, ty + 4, m->time);
    }

    /* Gold + play time under it */
    char buf[48], timeText[32];

    format_play_time(playTime, timeText, sizeof timeText);
    int iy = y + h + 4;
    ui_panel((Rectangle){ (float)x, (float)iy, (float)w, 36 });
    snprintf(buf, sizeof buf, "%d G", gold);
    DrawText(buf, x + 8, iy + 6, FONT_SIZE, UI_TEXT);
    DrawText(timeText, x + 8, iy + 20, FONT_SIZE, UI_DIM);

    if (m->screen == PAUSE_SAVE || m->screen == PAUSE_LOAD)
        draw_slot_picker(m->slots, m->slot, m->screen == PAUSE_SAVE ? "Save to which slot?" : "Load which slot?", m->time);
    draw_toast(m->toast, m->toastTimer);
}

/* ------------------------------------------------------------------ */
/* Title screen                                                       */
/* ------------------------------------------------------------------ */

enum { TITLE_OPT_CONTINUE, TITLE_OPT_NEW, TITLE_OPT_LOAD, TITLE_OPT_QUIT, TITLE_OPT_COUNT };
static const char *TITLE_OPTIONS[TITLE_OPT_COUNT] = { "Continue", "New Game", "Load", "Quit" };

static bool title_option_enabled(const TitleMenu *m, int i)
{
    return (i != TITLE_OPT_CONTINUE && i != TITLE_OPT_LOAD) || m->latest >= 0;
}

void title_menu_open(TitleMenu *m)
{
    memset(m, 0, sizeof *m);
    for (int i = 0; i < SAVE_SLOTS; i++) save_read_info(i, &m->slots[i]);
    m->latest = save_latest_slot(m->slots);
    m->cursor = m->latest >= 0 ? TITLE_OPT_CONTINUE : TITLE_OPT_NEW;
    m->slot = m->latest >= 0 ? m->latest : 0;
}

void title_menu_toast(TitleMenu *m, const char *text)
{
    snprintf(m->toast, sizeof m->toast, "%s", text);
    m->toastTimer = 1.8f;
}

static void title_move(TitleMenu *m, int delta)
{
    do m->cursor = (m->cursor + delta + TITLE_OPT_COUNT) % TITLE_OPT_COUNT;
    while (!title_option_enabled(m, m->cursor));
}

TitleAction title_menu_update(TitleMenu *m, float dt, int *slot)
{
    m->time += dt;
    if (m->toastTimer > 0) m->toastTimer -= dt;

    if (m->screen == TITLE_SCREEN_LOAD) {
        if (up_pressed()) { m->slot = (m->slot + SAVE_SLOTS - 1) % SAVE_SLOTS; ui_sound(UI_SND_CURSOR); }
        if (down_pressed()) { m->slot = (m->slot + 1) % SAVE_SLOTS; ui_sound(UI_SND_CURSOR); }
        if (ui_cancel_pressed()) { m->screen = TITLE_SCREEN_MAIN; ui_sound(UI_SND_CANCEL); return TITLE_NONE; }
        if (!ui_confirm_pressed()) return TITLE_NONE;
        ui_sound(UI_SND_CONFIRM);
        if (!m->slots[m->slot].exists) { title_menu_toast(m, "That slot is empty."); return TITLE_NONE; }
        *slot = m->slot;
        return TITLE_LOAD;
    }

    if (up_pressed()) { title_move(m, -1); ui_sound(UI_SND_CURSOR); }
    if (down_pressed()) { title_move(m, 1); ui_sound(UI_SND_CURSOR); }
    if (!ui_confirm_pressed()) return TITLE_NONE;
    ui_sound(UI_SND_CONFIRM);
    switch (m->cursor) {
    case TITLE_OPT_CONTINUE: *slot = m->latest; return TITLE_LOAD;
    case TITLE_OPT_NEW:      return TITLE_NEW;
    case TITLE_OPT_LOAD:     m->screen = TITLE_SCREEN_LOAD; return TITLE_NONE;
    default:                 return TITLE_QUIT;
    }
}

static void draw_big_text(const char *text, int y, int size, Color color)
{
    int w = MeasureText(text, size);
    int x = (VIRTUAL_W - w) / 2;
    DrawText(text, x + 2, y + 2, size, (Color){ 10, 12, 30, 200 });
    DrawText(text, x, y, size, color);
}

void title_menu_draw(const TitleMenu *m, const char *title, const char *subtitle)
{
    DrawRectangleGradientV(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 10, 12, 30, 90 }, (Color){ 10, 12, 30, 210 });

    int size = MeasureText(title, 30) <= VIRTUAL_W - 20 ? 30 : 20;
    draw_big_text(title, 44, size, UI_ACCENT);
    if (subtitle && subtitle[0]) draw_big_text(subtitle, 44 + size + 8, FONT_SIZE, UI_TEXT);

    int w = 96, h = TITLE_OPT_COUNT * UI_LINE_H + 10;
    int x = (VIRTUAL_W - w) / 2, y = 128;
    ui_panel((Rectangle){ (float)x, (float)y, (float)w, (float)h });
    for (int i = 0; i < TITLE_OPT_COUNT; i++) {
        int ty = y + 6 + i * UI_LINE_H;
        bool sel = i == m->cursor;
        Color c = !title_option_enabled(m, i) ? (Color){ 90, 92, 110, 255 } : sel ? UI_TEXT : UI_DIM;
        DrawText(TITLE_OPTIONS[i], x + 18, ty, FONT_SIZE, c);
        if (sel && m->screen == TITLE_SCREEN_MAIN) ui_cursor(x + 8, ty + 4, m->time);
    }

    if (m->screen == TITLE_SCREEN_LOAD) draw_slot_picker(m->slots, m->slot, "Load which slot?", m->time);
    draw_toast(m->toast, m->toastTimer);
}

/* ------------------------------------------------------------------ */
/* Notifications                                                      */
/* ------------------------------------------------------------------ */

#define NOTE_W      150
#define NOTE_LIFE   3.2f
#define NOTE_SLIDE  0.25f
#define NOTE_FADE   0.5f

void notify_push(Notifications *n, const char *text)
{
    if (n->count == MAX_NOTES) { /* drop the oldest */
        memmove(&n->notes[0], &n->notes[1], sizeof n->notes[0] * (MAX_NOTES - 1));
        n->count--;
    }
    Note *note = &n->notes[n->count++];
    memset(note, 0, sizeof *note);
    note->lineCount = ui_wrap(text, NOTE_W - 12, note->lines, 2);
}

void notify_update(Notifications *n, float dt)
{
    for (int i = 0; i < n->count; i++) n->notes[i].age += dt;
    while (n->count > 0 && n->notes[0].age >= NOTE_LIFE) {
        memmove(&n->notes[0], &n->notes[1], sizeof n->notes[0] * (size_t)(n->count - 1));
        n->count--;
    }
}

void notify_draw(const Notifications *n, float top)
{
    float y = top;
    for (int i = 0; i < n->count; i++) {
        const Note *note = &n->notes[i];
        float h = 8 + note->lineCount * UI_LINE_H;
        float slide = note->age < NOTE_SLIDE ? 1 - note->age / NOTE_SLIDE : 0; /* 1 = off screen */
        slide = slide * slide;
        float alpha = note->age > NOTE_LIFE - NOTE_FADE ? (NOTE_LIFE - note->age) / NOTE_FADE : 1;
        float x = VIRTUAL_W - NOTE_W - 6 + slide * (NOTE_W + 10);
        Color bg = UI_BG, border = UI_ACCENT;
        bg.a = (unsigned char)(bg.a * alpha);
        border.a = (unsigned char)(255 * alpha);
        DrawRectangleRec((Rectangle){ x, y, NOTE_W, h }, bg);
        DrawRectangleRec((Rectangle){ x, y, 2, h }, border);
        for (int l = 0; l < note->lineCount; l++)
            DrawText(note->lines[l], (int)x + 8, (int)y + 4 + l * UI_LINE_H, FONT_SIZE, Fade(UI_TEXT, alpha));
        y += h + 4;
    }
}

/* ------------------------------------------------------------------ */
/* Status pages & meters                                              */
/* ------------------------------------------------------------------ */

#define ST_X      8
#define ST_Y      8
#define ST_W      (VIRTUAL_W - 16)
#define ST_H      (VIRTUAL_H - 16)
#define ST_ROW_H  26
#define ST_TOP    (ST_Y + 28)
#define ST_ROWS   ((ST_H - 28 - 22) / ST_ROW_H)

static bool cond_ok(const StatusView *v, bool has, const Condition *c)
{
    return !has || condition_eval(c, v->flags, v->vars, v->inv);
}

bool status_page_visible(const StatusView *v, int page)
{
    const StatusPage *p = &v->db->pages[page];
    return cond_ok(v, p->hasCond, &p->cond);
}

static bool meter_visible(const StatusView *v, const Meter *m)
{
    return cond_ok(v, m->hasCond, &m->cond);
}

/* Meters on a page, in file order. */
static int page_meters(const StatusView *v, int page, const Meter **out)
{
    int n = 0;
    for (int i = 0; i < v->db->meterCount; i++) {
        const Meter *m = &v->db->meters[i];
        if (!strcmp(m->page, v->db->pages[page].id) && meter_visible(v, m)) out[n++] = m;
    }
    return n;
}

static int step_page(const StatusView *v, int from, int dir)
{
    int n = v->db->pageCount;
    for (int k = 1; k <= n; k++) {
        int p = ((from + dir * k) % n + n) % n;
        if (status_page_visible(v, p)) return p;
    }
    return from;
}

bool status_menu_open(StatusMenu *m, const StatusView *v)
{
    memset(m, 0, sizeof *m);
    for (int p = 0; p < v->db->pageCount; p++)
        if (status_page_visible(v, p)) { m->page = p; m->open = true; return true; }
    return false;
}

void status_menu_update(StatusMenu *m, const StatusView *v, float dt)
{
    if (!m->open) return;
    m->time += dt;
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { m->page = step_page(v, m->page, 1); m->scroll = 0; ui_sound(UI_SND_CURSOR); }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { m->page = step_page(v, m->page, -1); m->scroll = 0; ui_sound(UI_SND_CURSOR); }
    const Meter *rows[MAX_METERS];
    int n = page_meters(v, m->page, rows);
    if ((IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) && m->scroll + ST_ROWS < n) m->scroll++;
    if ((IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) && m->scroll > 0) m->scroll--;
    if (ui_cancel_pressed() || ui_confirm_pressed()) { m->open = false; ui_sound(UI_SND_CANCEL); }
}

static void draw_face_thumb(const char *face, float x, float y, float size)
{
    Texture2D tex = assets_texture(TextFormat("sprites/faces/%s.png", face));
    float s = fminf(size / tex.width, size / tex.height);
    DrawRectangleRec((Rectangle){ x, y, size, size }, (Color){ 10, 12, 28, 255 });
    DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                   (Rectangle){ x + (size - tex.width * s) / 2, y + (size - tex.height * s) / 2, tex.width * s, tex.height * s },
                   (Vector2){ 0, 0 }, 0, WHITE);
    DrawRectangleLinesEx((Rectangle){ x, y, size, size }, 1, UI_DIM);
}

static void draw_bar(float x, float y, float w, float h, const Meter *m, int value)
{
    float range = (float)(m->max - m->min);
    float t = range > 0 ? (value - m->min) / range : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    DrawRectangleRec((Rectangle){ x, y, w, h }, (Color){ 10, 12, 28, 255 });
    DrawRectangleRec((Rectangle){ x, y, w * t, h }, m->color);
    DrawRectangleRec((Rectangle){ x, y, w * t, 1 }, ColorBrightness(m->color, 0.35f));
    DrawRectangleLinesEx((Rectangle){ x - 1, y - 1, w + 2, h + 2 }, 1, UI_DIM);
}

void status_menu_draw(const StatusMenu *m, const StatusView *v)
{
    if (!m->open) return;
    DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 0, 0, 0, 120 });
    ui_panel((Rectangle){ ST_X, ST_Y, ST_W, ST_H });

    /* header: < Title >  and page count */
    const StatusPage *page = &v->db->pages[m->page];
    int visiblePages = 0, pageNo = 0;
    for (int p = 0; p < v->db->pageCount; p++)
        if (status_page_visible(v, p)) { visiblePages++; if (p == m->page) pageNo = visiblePages; }
    int tw = MeasureText(page->title, FONT_SIZE);
    DrawText(page->title, (VIRTUAL_W - tw) / 2, ST_Y + 8, FONT_SIZE, UI_ACCENT);
    if (visiblePages > 1) {
        DrawText("<", ST_X + 8, ST_Y + 8, FONT_SIZE, UI_TEXT);
        DrawText(">", ST_X + ST_W - 14, ST_Y + 8, FONT_SIZE, UI_TEXT);
        const char *count = TextFormat("%d/%d", pageNo, visiblePages);
        DrawText(count, ST_X + ST_W - 22 - MeasureText(count, FONT_SIZE), ST_Y + 8, FONT_SIZE, UI_DIM);
    }
    DrawLine(ST_X + 4, ST_Y + 22, ST_X + ST_W - 4, ST_Y + 22, UI_DIM);

    const Meter *rows[MAX_METERS];
    int n = page_meters(v, m->page, rows);
    if (n == 0) DrawText("Nothing here yet.", ST_X + 16, ST_TOP + 6, FONT_SIZE, UI_DIM);
    for (int r = 0; r < ST_ROWS && m->scroll + r < n; r++) {
        const Meter *mt = rows[m->scroll + r];
        int value = var_get(v->vars, mt->id);
        float y = ST_TOP + r * ST_ROW_H;
        float x = ST_X + 10;
        if (mt->face[0]) { draw_face_thumb(mt->face, x, y + 2, 20); x += 26; }
        DrawText(mt->label, (int)x, (int)y + 8, FONT_SIZE, UI_TEXT);
        const char *num = mt->style == METER_BAR ? TextFormat("%d/%d", value, mt->max) : TextFormat("%d", value);
        int nw = MeasureText(num, FONT_SIZE);
        DrawText(num, ST_X + ST_W - 10 - nw, (int)y + 8, FONT_SIZE, UI_TEXT);
        if (mt->style == METER_BAR) draw_bar(ST_X + 130, y + 10, ST_W - 130 - 20 - 46, 6, mt, value);
        if (r < ST_ROWS - 1 && m->scroll + r + 1 < n)
            DrawLine(ST_X + 8, (int)(y + ST_ROW_H - 1), ST_X + ST_W - 8, (int)(y + ST_ROW_H - 1), (Color){ 60, 64, 90, 255 });
    }
    if (m->scroll > 0) DrawText("^", VIRTUAL_W / 2, ST_TOP - 4, FONT_SIZE, UI_DIM);
    if (m->scroll + ST_ROWS < n) DrawText("v", VIRTUAL_W / 2, ST_Y + ST_H - 24, FONT_SIZE, UI_DIM);
    const char *hint = visiblePages > 1 ? "<- ->: pages    X: back" : "X: back";
    DrawText(hint, ST_X + ST_W - 8 - MeasureText(hint, FONT_SIZE), ST_Y + ST_H - 14, FONT_SIZE, UI_DIM);
}

void status_hud_draw(const StatusView *v)
{
    float y = 6;
    for (int i = 0; i < v->db->meterCount; i++) {
        const Meter *m = &v->db->meters[i];
        if (!m->hud || !meter_visible(v, m)) continue;
        int value = var_get(v->vars, m->id);
        const char *num = TextFormat("%d", value);
        int lw = MeasureText(m->label, FONT_SIZE), nw = MeasureText(num, FONT_SIZE);
        float w = 8 + lw + 6 + (m->style == METER_BAR ? 44 : 0) + nw + 8, h = 14;
        DrawRectangleRec((Rectangle){ 6, y, w, h }, UI_BG);
        DrawRectangleRec((Rectangle){ 6, y, 2, h }, m->color);
        DrawText(m->label, 12, (int)y + 2, FONT_SIZE, UI_DIM);
        float x = 12 + lw + 6;
        if (m->style == METER_BAR) { draw_bar(x, y + 5, 38, 4, m, value); x += 44; }
        DrawText(num, (int)x, (int)y + 2, FONT_SIZE, UI_TEXT);
        y += h + 3;
    }
}

/* ------------------------------------------------------------------ */
/* Quest journal                                                      */
/* ------------------------------------------------------------------ */

#define JR_X      8
#define JR_Y      8
#define JR_W      (VIRTUAL_W - 16)
#define JR_H      (VIRTUAL_H - 16)
#define JR_LIST_W 112
#define JR_ROW    14
#define JR_TOP    (JR_Y + 30)
#define JR_ROWS   ((JR_H - 30 - 20) / JR_ROW)

static int quest_progress(const Vars *vars, const Quest *q)
{
    char var[MAX_IDENT];
    quest_var_name(q->id, var, sizeof var);
    return var_get(vars, var);
}

/* Quests on the current tab, main quests first (file order otherwise). */
static int journal_list(const JournalMenu *m, const QuestDb *db, const Vars *vars, const Quest **out)
{
    int n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < db->count; i++) {
            const Quest *q = &db->quests[i];
            if (q->main != (pass == 0)) continue;
            int p = quest_progress(vars, q);
            bool done = p >= QUEST_DONE;
            if (p > 0 && done == m->completedTab) out[n++] = q;
        }
    return n;
}

void journal_open(JournalMenu *m)
{
    memset(m, 0, sizeof *m);
    m->open = true;
}

void journal_update(JournalMenu *m, const QuestDb *db, const Vars *vars, float dt)
{
    if (!m->open) return;
    m->time += dt;
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_D)) {
        m->completedTab = !m->completedTab;
        m->cursor = m->scroll = 0;
        ui_sound(UI_SND_CURSOR);
    }
    const Quest *list[MAX_QUESTS];
    int n = journal_list(m, db, vars, list);
    if (n > 0) {
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { m->cursor = (m->cursor + n - 1) % n; ui_sound(UI_SND_CURSOR); }
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { m->cursor = (m->cursor + 1) % n; ui_sound(UI_SND_CURSOR); }
    }
    if (m->cursor >= n) m->cursor = n > 0 ? n - 1 : 0;
    if (m->cursor < m->scroll) m->scroll = m->cursor;
    if (m->cursor >= m->scroll + JR_ROWS) m->scroll = m->cursor - JR_ROWS + 1;
    if (ui_cancel_pressed()) { m->open = false; ui_sound(UI_SND_CANCEL); }
}

/* Draws wrapped text; returns the y below it. */
static int draw_wrapped(const char *text, int x, int y, int width, Color c, int maxLines)
{
    char lines[8][UI_LINE_LEN];
    int n = ui_wrap(text, width, lines, maxLines < 8 ? maxLines : 8);
    for (int i = 0; i < n; i++) DrawText(lines[i], x, y + i * 12, FONT_SIZE, c);
    return y + n * 12;
}

void journal_draw(const JournalMenu *m, const QuestDb *db, const Vars *vars)
{
    if (!m->open) return;
    DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 0, 0, 0, 120 });
    ui_panel((Rectangle){ JR_X, JR_Y, JR_W, JR_H });

    /* tabs */
    const char *tabs[2] = { "Active", "Completed" };
    int tx = JR_X + 8;
    for (int t = 0; t < 2; t++) {
        bool on = m->completedTab == (t == 1);
        int w = MeasureText(tabs[t], FONT_SIZE) + 12;
        if (on) DrawRectangle(tx, JR_Y + 6, w, 15, (Color){ 255, 255, 255, 30 });
        DrawText(tabs[t], tx + 6, JR_Y + 9, FONT_SIZE, on ? UI_ACCENT : UI_DIM);
        tx += w + 4;
    }
    DrawText("Journal", JR_X + JR_W - 8 - MeasureText("Journal", FONT_SIZE), JR_Y + 9, FONT_SIZE, UI_DIM);
    DrawLine(JR_X + 4, JR_Y + 24, JR_X + JR_W - 4, JR_Y + 24, UI_DIM);
    DrawLine(JR_X + JR_LIST_W, JR_Y + 28, JR_X + JR_LIST_W, JR_Y + JR_H - 20, (Color){ 60, 64, 90, 255 });

    const Quest *list[MAX_QUESTS];
    int n = journal_list(m, db, vars, list);
    if (n == 0) {
        DrawText(m->completedTab ? "Nothing finished yet." : "No quests right now.", JR_X + 10, JR_TOP + 4, FONT_SIZE, UI_DIM);
    }
    for (int r = 0; r < JR_ROWS && m->scroll + r < n; r++) {
        int i = m->scroll + r;
        const Quest *q = list[i];
        int y = JR_TOP + r * JR_ROW;
        bool sel = i == m->cursor;
        if (sel) {
            DrawRectangle(JR_X + 4, y - 2, JR_LIST_W - 8, JR_ROW, (Color){ 255, 255, 255, 25 });
            ui_cursor(JR_X + 7, y + 4, m->time);
        }
        char name[UI_LINE_LEN];
        snprintf(name, sizeof name, "%s", q->title);
        while (MeasureText(name, FONT_SIZE) > JR_LIST_W - 30 && strlen(name) > 3) {
            size_t len = strlen(name);
            name[len - 3] = '\0';
            strcat(name, "..");
        }
        if (q->main) DrawText("!", JR_X + 14, y, FONT_SIZE, UI_ACCENT);
        DrawText(name, JR_X + 20, y, FONT_SIZE, sel ? UI_TEXT : UI_DIM);
    }

    /* details */
    if (n > 0) {
        const Quest *q = list[m->cursor];
        int p = quest_progress(vars, q);
        int x = JR_X + JR_LIST_W + 8, w = JR_W - JR_LIST_W - 16, y = JR_TOP;
        y = draw_wrapped(q->title, x, y, w, UI_ACCENT, 2) + 2;
        DrawText(q->main ? "Main quest" : "Side quest", x, y, FONT_SIZE, UI_DIM);
        y += 16;
        if (q->desc[0]) y = draw_wrapped(q->desc, x, y, w, UI_TEXT, 4) + 6;
        int maxY = JR_Y + JR_H - 22;
        if (p >= QUEST_DONE) {
            if (q->doneText[0]) y = draw_wrapped(q->doneText, x, y, w, (Color){ 140, 220, 150, 255 }, 3) + 6;
            else { DrawText("Completed.", x, y, FONT_SIZE, (Color){ 140, 220, 150, 255 }); y += 18; }
        } else if (p >= 1 && p <= q->stageCount) {
            DrawText("Now:", x, y, FONT_SIZE, UI_ACCENT);
            y = draw_wrapped(q->stages[p - 1], x + 28, y, w - 28, UI_TEXT, 3) + 6;
        }
        /* earlier steps, most recent first */
        int last = p >= QUEST_DONE ? q->stageCount : p - 1;
        for (int s = last; s >= 1 && y < maxY - 10; s--) {
            DrawText("+", x, y, FONT_SIZE, UI_DIM);
            y = draw_wrapped(q->stages[s - 1], x + 10, y, w - 10, UI_DIM, 2) + 2;
        }
    }
    const char *hint = "<- ->: tabs   X: back";
    DrawText(hint, JR_X + JR_W - 8 - MeasureText(hint, FONT_SIZE), JR_Y + JR_H - 14, FONT_SIZE, UI_DIM);
}

/* ------------------------------------------------------------------ */
/* Options (volumes)                                                  */
/* ------------------------------------------------------------------ */

void options_open(OptionsMenu *m)
{
    m->open = true;
    m->row = 0;
}

/* Returns true when the menu closes (so the caller can save the settings). */
bool options_update(OptionsMenu *m, float *musicVol, float *sfxVol)
{
    if (!m->open) return false;
    if (up_pressed() || down_pressed()) { m->row = 1 - m->row; ui_sound(UI_SND_CURSOR); }
    float *v = m->row == 0 ? musicVol : sfxVol;
    int step = 0;
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || IsKeyPressedRepeat(KEY_LEFT)) step = -1;
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || IsKeyPressedRepeat(KEY_RIGHT)) step = 1;
    if (step) {
        int pct = (int)(*v * 10 + 0.5f) + step;
        if (pct < 0) pct = 0;
        if (pct > 10) pct = 10;
        *v = pct / 10.0f;
        audio_set_volumes(*musicVol, *sfxVol);
        ui_sound(UI_SND_CURSOR);   /* lets you hear the new sound volume */
    }
    if (ui_cancel_pressed() || ui_confirm_pressed()) {
        m->open = false;
        ui_sound(UI_SND_CANCEL);
        return true;
    }
    return false;
}

void options_draw(const OptionsMenu *m, float musicVol, float sfxVol)
{
    if (!m->open) return;
    DrawRectangle(0, 0, VIRTUAL_W, VIRTUAL_H, (Color){ 0, 0, 0, 120 });
    Rectangle r = { (VIRTUAL_W - 200) / 2.0f, (VIRTUAL_H - 86) / 2.0f, 200, 86 };
    ui_panel(r);
    DrawText("Options", (int)r.x + 8, (int)r.y + 7, FONT_SIZE, UI_ACCENT);
    const char *labels[2] = { "Music", "Sound" };
    float vals[2] = { musicVol, sfxVol };
    for (int i = 0; i < 2; i++) {
        int y = (int)r.y + 26 + i * 20;
        bool sel = i == m->row;
        if (sel) ui_cursor((int)r.x + 8, y + 4, m->row == i ? (float)GetTime() : 0);
        DrawText(labels[i], (int)r.x + 18, y, FONT_SIZE, sel ? UI_TEXT : UI_DIM);
        for (int k = 0; k < 10; k++) {
            Color c = k < (int)(vals[i] * 10 + 0.5f) ? (sel ? UI_ACCENT : UI_DIM) : (Color){ 50, 54, 80, 255 };
            DrawRectangle((int)r.x + 66 + k * 9, y + 1, 7, 8, c);
        }
        DrawText(TextFormat("%d%%", (int)(vals[i] * 100 + 0.5f)), (int)r.x + 160, y, FONT_SIZE, sel ? UI_TEXT : UI_DIM);
    }
    DrawText("<- ->: adjust   X: back", (int)r.x + 8, (int)(r.y + r.height) - 14, FONT_SIZE, UI_DIM);
}
