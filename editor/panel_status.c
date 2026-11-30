/* Status tab: pages (left), the meters on the selected page (middle), meter properties
 * and a preview of the page as it looks in the game (right). Edits data/status.txt. */
#include "editor.h"
#include "assets.h"
#include "util.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COL1_W 260
#define COL2_W 280

static const Color SWATCHES[] = {
    { 240, 120, 170, 255 }, { 220, 80, 90, 255 }, { 250, 160, 70, 255 }, { 250, 200, 60, 255 },
    { 110, 200, 140, 255 }, { 90, 170, 230, 255 }, { 170, 130, 230, 255 }, { 200, 200, 210, 255 },
};
#define SWATCH_COUNT ((int)(sizeof SWATCHES / sizeof SWATCHES[0]))

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

static bool page_exists(const StatusDb *db, const char *id)
{
    for (int i = 0; i < db->pageCount; i++) if (!strcmp(db->pages[i].id, id)) return true;
    return false;
}

static bool meter_exists(const StatusDb *db, const char *id, int except)
{
    for (int i = 0; i < db->meterCount; i++) if (i != except && !strcmp(db->meters[i].id, id)) return true;
    return false;
}

/* Is this meter listed under the selected page row? The last row is "(no page)". */
static bool on_row(const StatusDb *db, const Meter *m, int row)
{
    if (row < db->pageCount) return !strcmp(m->page, db->pages[row].id);
    return !m->page[0] || !page_exists(db, m->page);
}

static void unique_id(char *out, int size, const char *base, bool (*taken)(const StatusDb *, const char *), const StatusDb *db)
{
    for (int n = 1; n < 1000; n++) {
        snprintf(out, (size_t)size, "%s_%d", base, n);
        if (!taken(db, out)) return;
    }
}

static bool meter_taken(const StatusDb *db, const char *id) { return meter_exists(db, id, -1); }

/* Shows a condition's parse error (if any) under a field. Returns the height used. */
static float condition_note(Rectangle r, const char *text)
{
    if (!text[0]) return 0;
    Condition c;
    char err[128];
    if (condition_parse(text, &c, err, sizeof err)) return 0;
    ui_label(r, err, theme.danger, 0);
    return 20;
}

/* ------------------------------------------------------------------ */
/* Pages column                                                       */
/* ------------------------------------------------------------------ */

static void pages_column(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    StatusDb *db = &p->status;
    ui_panel(r);
    float x = r.x + UI_PAD, w = r.width - UI_PAD * 2, y = r.y + UI_PAD;
    ui_heading((Rectangle){ x, y, w, 20 }, "Pages  (Pause > Status)");
    y += 22;

    static char labels[MAX_STATUS_PAGES + 1][MAX_IDENT * 2 + 8];
    const char *items[MAX_STATUS_PAGES + 1];
    for (int i = 0; i < db->pageCount; i++) {
        snprintf(labels[i], sizeof labels[i], "%s  (%s)", db->pages[i].title, db->pages[i].id);
        items[i] = labels[i];
    }
    items[db->pageCount] = "(no page: HUD only)";
    if (ed->statusPage > db->pageCount) ed->statusPage = db->pageCount;
    if (ui_list((Rectangle){ x, y, w, 180 }, items, db->pageCount + 1, &ed->statusPage, &ed->statusPageScroll, NULL))
        ed->statusMeter = -1;
    y += 186;

    float bw = (w - 12) / 4;
    bool real = ed->statusPage < db->pageCount;
    if (ui_button_ex((Rectangle){ x, y, bw, UI_ROW }, "New", false, db->pageCount < MAX_STATUS_PAGES)) {
        StatusPage *pg = &db->pages[db->pageCount];
        memset(pg, 0, sizeof *pg);
        unique_id(pg->id, sizeof pg->id, "page", page_exists, db);
        str_copy(pg->title, "New Page", sizeof pg->title);
        ed->statusPage = db->pageCount++;
        ed->statusMeter = -1;
        p->statusDirty = true;
    }
    if (ui_button_ex((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Delete", false, real))
        editor_confirm(ed, CONFIRM_DELETE_PAGE, ed->statusPage, "Delete page '%s'? Its meters move to (no page).", db->pages[ed->statusPage].title);
    if (ui_button_ex((Rectangle){ x + 2 * (bw + 4), y, bw, UI_ROW }, "Up", false, real && ed->statusPage > 0)) {
        StatusPage t = db->pages[ed->statusPage];
        db->pages[ed->statusPage] = db->pages[ed->statusPage - 1];
        db->pages[--ed->statusPage] = t;
        p->statusDirty = true;
    }
    if (ui_button_ex((Rectangle){ x + 3 * (bw + 4), y, bw, UI_ROW }, "Down", false, real && ed->statusPage < db->pageCount - 1)) {
        StatusPage t = db->pages[ed->statusPage];
        db->pages[ed->statusPage] = db->pages[ed->statusPage + 1];
        db->pages[++ed->statusPage] = t;
        p->statusDirty = true;
    }
    ui_tooltip((Rectangle){ x + 2 * (bw + 4), y, bw * 2 + 4, UI_ROW }, "Order of the pages in the game");
    y += UI_ROW + 16;

    if (!real) {
        ui_label((Rectangle){ x, y, w, 20 }, "Meters here aren't on any page.", theme.dim, 0);
        ui_label((Rectangle){ x, y + 18, w, 20 }, "Mark them HUD to show them on screen.", theme.dim, 0);
        return;
    }
    StatusPage *pg = &db->pages[ed->statusPage];
    ui_heading((Rectangle){ x, y, w, 20 }, "Page properties");
    y += 24;
    float lw = 64;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "ID", theme.text, 0);
    char before[MAX_IDENT];
    str_copy(before, pg->id, sizeof before);
    if (ui_textfield((Rectangle){ x + lw, y, w - lw, UI_ROW }, pg->id, sizeof pg->id)) {
        sanitize_ident(pg->id);
        for (int m = 0; m < db->meterCount; m++)   /* meters follow their page */
            if (!strcmp(db->meters[m].page, before)) str_copy(db->meters[m].page, pg->id, sizeof db->meters[m].page);
        p->statusDirty = true;
    }
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Title", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, w - lw, UI_ROW }, pg->title, sizeof pg->title)) p->statusDirty = true;
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, lw, UI_ROW }, "Show if", theme.text, 0);
    if (ui_textfield((Rectangle){ x + lw, y, w - lw, UI_ROW }, pg->showIf, sizeof pg->showIf)) p->statusDirty = true;
    ui_tooltip((Rectangle){ x + lw, y, w - lw, UI_ROW }, "e.g.  has_farm   /   day >= 3   (empty = always)");
    y += UI_ROW + 2;
    y += condition_note((Rectangle){ x + lw, y, w - lw, 20 }, pg->showIf);
    ui_label((Rectangle){ x, y + 6, w, 20 }, "Hidden pages are skipped in the game.", theme.dim, 0);
}

/* ------------------------------------------------------------------ */
/* Meters column                                                      */
/* ------------------------------------------------------------------ */

static void meters_column(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    StatusDb *db = &p->status;
    ui_panel(r);
    float x = r.x + UI_PAD, w = r.width - UI_PAD * 2, y = r.y + UI_PAD;
    bool real = ed->statusPage < db->pageCount;
    ui_heading((Rectangle){ x, y, w, 20 }, real ? TextFormat("Meters on '%s'", db->pages[ed->statusPage].title) : "Meters on no page");
    y += 22;

    static int idx[MAX_METERS];
    static char labels[MAX_METERS][MAX_IDENT * 2 + 16];
    const char *items[MAX_METERS];
    int n = 0, sel = -1;
    for (int i = 0; i < db->meterCount; i++) {
        const Meter *m = &db->meters[i];
        if (!on_row(db, m, ed->statusPage)) continue;
        snprintf(labels[n], sizeof labels[n], "%s  (%s)%s", m->label, m->id, m->hud ? "  HUD" : "");
        items[n] = labels[n];
        if (i == ed->statusMeter) sel = n;
        idx[n++] = i;
    }
    float listH = r.height - 22 - UI_ROW - UI_PAD * 3 - 44;
    if (ui_list((Rectangle){ x, y, w, listH }, items, n, &sel, &ed->statusMeterScroll, NULL) && sel >= 0) ed->statusMeter = idx[sel];
    y += listH + 6;

    float bw = (w - 12) / 4;
    if (ui_button_ex((Rectangle){ x, y, bw, UI_ROW }, "New", false, db->meterCount < MAX_METERS)) {
        Meter *m = &db->meters[db->meterCount];
        char id[MAX_IDENT];
        unique_id(id, sizeof id, "meter", meter_taken, db);
        status_meter_defaults(m, id);
        str_copy(m->label, "New meter", sizeof m->label);
        if (real) str_copy(m->page, db->pages[ed->statusPage].id, sizeof m->page);
        m->color = SWATCHES[db->meterCount % SWATCH_COUNT];
        ed->statusMeter = db->meterCount++;
        p->statusDirty = true;
    }
    bool has = sel >= 0;
    if (ui_button_ex((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Delete", false, has))
        editor_confirm(ed, CONFIRM_DELETE_METER, ed->statusMeter, "Delete meter '%s'? (The variable %s itself is kept.)", db->meters[ed->statusMeter].label, db->meters[ed->statusMeter].id);
    /* reorder within this page: swap with the previous/next meter on the same page */
    if (ui_button_ex((Rectangle){ x + 2 * (bw + 4), y, bw, UI_ROW }, "Up", false, has && sel > 0)) {
        int a = idx[sel], b = idx[sel - 1];
        Meter t = db->meters[a]; db->meters[a] = db->meters[b]; db->meters[b] = t;
        ed->statusMeter = b;
        p->statusDirty = true;
    }
    if (ui_button_ex((Rectangle){ x + 3 * (bw + 4), y, bw, UI_ROW }, "Down", false, has && sel < n - 1)) {
        int a = idx[sel], b = idx[sel + 1];
        Meter t = db->meters[a]; db->meters[a] = db->meters[b]; db->meters[b] = t;
        ed->statusMeter = b;
        p->statusDirty = true;
    }
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, w, 20 }, "A meter shows the variable with its ID:", theme.dim, 0);
    ui_label((Rectangle){ x, y + 18, w, 20 }, "var <id> += 10", theme.dim, 0);
}

/* ------------------------------------------------------------------ */
/* Meter properties + preview                                         */
/* ------------------------------------------------------------------ */

static void preview_page(const EdProject *p, int page, Rectangle area)
{
    const StatusDb *db = &p->status;
    /* drawn at 2x the game's 320x240 layout */
    float s = 2, W = (VIRTUAL_W - 16) * s, H = (float)fminf(area.height, (VIRTUAL_H - 16) * s);
    Rectangle box = { area.x, area.y, W, H };
    DrawRectangleRec(box, (Color){ 20, 24, 48, 255 });
    DrawRectangleLinesEx(box, 2, (Color){ 220, 220, 240, 255 });
    const char *title = page < db->pageCount ? db->pages[page].title : "(no page)";
    int tw = MeasureText(title, 20);
    DrawText(title, (int)(box.x + (W - tw) / 2), (int)box.y + 16, 20, (Color){ 255, 203, 0, 255 });
    DrawRectangleRec((Rectangle){ box.x + 8, box.y + 44, W - 16, 2 }, (Color){ 150, 155, 180, 255 });

    float y = box.y + 56;
    int shown = 0;
    for (int i = 0; i < db->meterCount && y + 52 <= box.y + H; i++) {
        const Meter *m = &db->meters[i];
        if (!on_row(db, m, page)) continue;
        int value = m->min + (int)((m->max - m->min) * 0.6f);  /* sample value */
        float x = box.x + 20;
        if (m->face[0]) {
            Texture2D tex = assets_texture(TextFormat("sprites/faces/%s.png", m->face));
            float fs = fminf(40.0f / tex.width, 40.0f / tex.height);
            DrawRectangleRec((Rectangle){ x, y + 4, 40, 40 }, (Color){ 10, 12, 28, 255 });
            DrawTexturePro(tex, (Rectangle){ 0, 0, (float)tex.width, (float)tex.height },
                           (Rectangle){ x + (40 - tex.width * fs) / 2, y + 4 + (40 - tex.height * fs) / 2, tex.width * fs, tex.height * fs }, (Vector2){ 0, 0 }, 0, WHITE);
            x += 52;
        }
        DrawText(m->label, (int)x, (int)y + 16, 20, RAYWHITE);
        const char *num = m->style == METER_BAR ? TextFormat("%d/%d", value, m->max) : TextFormat("%d", value);
        DrawText(num, (int)(box.x + W - 20 - MeasureText(num, 20)), (int)y + 16, 20, RAYWHITE);
        if (m->style == METER_BAR) {
            float bx = box.x + 260, bw = W - 260 - 40 - 92;
            float t = m->max > m->min ? (value - m->min) / (float)(m->max - m->min) : 0;
            DrawRectangleRec((Rectangle){ bx, y + 20, bw, 12 }, (Color){ 10, 12, 28, 255 });
            DrawRectangleRec((Rectangle){ bx, y + 20, bw * t, 12 }, m->color);
            DrawRectangleLinesEx((Rectangle){ bx - 2, y + 18, bw + 4, 16 }, 2, (Color){ 150, 155, 180, 255 });
        }
        y += 52;
        shown++;
    }
    if (!shown) DrawText("Nothing here yet.", (int)box.x + 30, (int)box.y + 70, 20, (Color){ 150, 155, 180, 255 });
}

static void meter_properties(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    StatusDb *db = &p->status;
    DrawRectangleRec(r, theme.bg);
    float x = r.x + 16, y = r.y + 12, lw = 90, fw = 300;
    bool has = ed->statusMeter >= 0 && ed->statusMeter < db->meterCount;

    if (has) {
        Meter *m = &db->meters[ed->statusMeter];
        bool dirty = false;
        ui_heading((Rectangle){ x, y, 400, 20 }, "Meter");
        y += 24;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Variable", theme.text, 0);
        if (ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, m->id, sizeof m->id)) { sanitize_ident(m->id); dirty = true; }
        ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "The variable this meter shows. Change it in scripts with: var <name> += 10");
        if (meter_exists(db, m->id, ed->statusMeter))
            ui_label((Rectangle){ x + lw + fw + 8, y, 260, UI_ROW }, "Another meter shows this variable", theme.warn, 0);
        y += UI_ROW + 6;
        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Label", theme.text, 0);
        dirty |= ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, m->label, sizeof m->label);
        y += UI_ROW + 6;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Page", theme.text, 0);
        const char *pages[MAX_STATUS_PAGES + 1];
        int psel = db->pageCount;
        for (int i = 0; i < db->pageCount; i++) { pages[i] = db->pages[i].title; if (!strcmp(m->page, db->pages[i].id)) psel = i; }
        pages[db->pageCount] = "(no page: HUD only)";
        Rectangle pageR = { x + lw, y, fw, UI_ROW };
        y += UI_ROW + 6;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Range", theme.text, 0);
        dirty |= ui_intfield((Rectangle){ x + lw, y, 140, UI_ROW }, &m->min, -999999, m->max - 1);
        ui_label((Rectangle){ x + lw + 140, y, 20, UI_ROW }, "to", theme.dim, 1);
        dirty |= ui_intfield((Rectangle){ x + lw + 160, y, 140, UI_ROW }, &m->max, m->min + 1, 999999);
        y += UI_ROW + 6;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Style", theme.text, 0);
        static const char *styles[2] = { "Bar", "Number only" };
        int style = (int)m->style;
        Rectangle styleR = { x + lw, y, 150, UI_ROW };
        dirty |= ui_checkbox((Rectangle){ x + lw + 166, y, 150, UI_ROW }, "Show on HUD", &m->hud);
        ui_tooltip((Rectangle){ x + lw + 166, y, 150, UI_ROW }, "Also draw it in the top-left corner while playing");
        y += UI_ROW + 6;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Colour", theme.text, 0);
        for (int i = 0; i < SWATCH_COUNT; i++) {
            Rectangle sw = { x + lw + i * 28, y + 2, 22, 20 };
            DrawRectangleRec(sw, SWATCHES[i]);
            bool same = SWATCHES[i].r == m->color.r && SWATCHES[i].g == m->color.g && SWATCHES[i].b == m->color.b;
            DrawRectangleLinesEx(sw, same ? 2 : 1, same ? WHITE : theme.border);
            if (ui_pressed(sw)) { m->color = SWATCHES[i]; dirty = true; }
        }
        y += UI_ROW + 4;
        int rgb[3] = { m->color.r, m->color.g, m->color.b };
        for (int c = 0; c < 3; c++) {
            if (ui_intfield((Rectangle){ x + lw + c * 104, y, 96, UI_ROW }, &rgb[c], 0, 255)) dirty = true;
        }
        m->color = (Color){ (unsigned char)rgb[0], (unsigned char)rgb[1], (unsigned char)rgb[2], 255 };
        y += UI_ROW + 6;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Face", theme.text, 0);
        const char *faces[MAX_PROJECT_SPRITES + 1];
        int fsel = 0;
        faces[0] = "(none)";
        for (int i = 0; i < p->faceCount; i++) { faces[i + 1] = p->faces[i]; if (!strcmp(m->face, p->faces[i])) fsel = i + 1; }
        Rectangle faceR = { x + lw, y, fw, UI_ROW };
        y += UI_ROW + 6;

        ui_label((Rectangle){ x, y, lw, UI_ROW }, "Show if", theme.text, 0);
        dirty |= ui_textfield((Rectangle){ x + lw, y, fw, UI_ROW }, m->showIf, sizeof m->showIf);
        ui_tooltip((Rectangle){ x + lw, y, fw, UI_ROW }, "e.g.  met_mia   /   mia_affection > 0   (empty = always)");
        y += UI_ROW + 2;
        y += condition_note((Rectangle){ x + lw, y, fw + 200, 20 }, m->showIf);
        y += 10;

        /* dropdowns last so their popups sit above the fields below them */
        if (ui_dropdown(faceR, faces, p->faceCount + 1, &fsel)) {
            str_copy(m->face, fsel > 0 ? p->faces[fsel - 1] : "", sizeof m->face);
            dirty = true;
        }
        if (ui_dropdown(styleR, styles, 2, &style)) { m->style = (MeterStyle)style; dirty = true; }
        if (ui_dropdown(pageR, pages, db->pageCount + 1, &psel)) {
            str_copy(m->page, psel < db->pageCount ? db->pages[psel].id : "", sizeof m->page);
            ed->statusPage = psel;   /* follow the meter to its new page */
            dirty = true;
        }
        if (dirty) { p->statusDirty = true; status_parse_conditions(db); }
    } else {
        ui_label((Rectangle){ x, y, 500, 20 }, "Select a meter, or click New to add one to this page.", theme.dim, 0);
        y += 34;
    }

    ui_heading((Rectangle){ x, y, 400, 20 }, "Preview  (sample values, 2x)");
    y += 24;
    preview_page(p, ed->statusPage, (Rectangle){ x, y, r.width - 32, r.y + r.height - y - 12 });
}

void panel_status(Editor *ed, Rectangle r)
{
    pages_column(ed, (Rectangle){ r.x, r.y, COL1_W, r.height });
    meters_column(ed, (Rectangle){ r.x + COL1_W, r.y, COL2_W, r.height });
    meter_properties(ed, (Rectangle){ r.x + COL1_W + COL2_W, r.y, r.width - COL1_W - COL2_W, r.height });
}
