#include "status.h"
#include "pack.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void status_meter_defaults(Meter *m, const char *id)
{
    memset(m, 0, sizeof *m);
    str_copy(m->id, id, sizeof m->id);
    str_copy(m->label, id, sizeof m->label);
    m->min = 0;
    m->max = 100;
    m->color = (Color){ 240, 120, 170, 255 };
    m->style = METER_BAR;
}

static bool parse_cond(const char *text, Condition *c, bool *has, const char *what)
{
    *has = false;
    if (!text[0]) return true;
    char err[128];
    if (condition_parse(text, c, err, sizeof err)) { *has = true; return true; }
    TraceLog(LOG_WARNING, "STATUS: %s showif: %s", what, err);
    return false;
}

bool status_parse_conditions(StatusDb *db)
{
    bool ok = true;
    for (int i = 0; i < db->pageCount; i++)
        ok &= parse_cond(db->pages[i].showIf, &db->pages[i].cond, &db->pages[i].hasCond, db->pages[i].id);
    for (int i = 0; i < db->meterCount; i++)
        ok &= parse_cond(db->meters[i].showIf, &db->meters[i].cond, &db->meters[i].hasCond, db->meters[i].id);
    return ok;
}

bool status_load(StatusDb *db)
{
    memset(db, 0, sizeof *db);
    char path[512];
    project_path(path, sizeof path, "data/status.txt");
    if (!asset_exists(path)) return false;
    char *text = LoadFileText(path);
    if (!text) return false;

    StatusPage *page = NULL;
    Meter *meter = NULL;
    int lineNo = 0;
    char *cursor = text, *raw;
    while ((raw = str_next_line(&cursor))) {
        lineNo++;
        char *line = str_trim(raw);
        if (!*line || line[0] == '#') continue;
        char kw[32];
        char *rest = str_split_word(line, kw, sizeof kw);

        /* inside a meter block, "page <id>" assigns the meter; elsewhere it starts a page */
        if (!strcmp(kw, "page") && !meter) {
            if (db->pageCount >= MAX_STATUS_PAGES) { TraceLog(LOG_WARNING, "STATUS:%d: too many pages", lineNo); page = NULL; continue; }
            page = &db->pages[db->pageCount++];
            memset(page, 0, sizeof *page);
            str_copy(page->id, rest, sizeof page->id);
            str_copy(page->title, rest, sizeof page->title);
        } else if (!strcmp(kw, "meter")) {
            page = NULL;
            if (db->meterCount >= MAX_METERS) { TraceLog(LOG_WARNING, "STATUS:%d: too many meters", lineNo); meter = NULL; continue; }
            meter = &db->meters[db->meterCount++];
            status_meter_defaults(meter, rest);
        } else if (!strcmp(kw, "end")) {
            page = NULL;
            meter = NULL;
        } else if (page) {
            if (!strcmp(kw, "title")) str_copy(page->title, rest, sizeof page->title);
            else if (!strcmp(kw, "showif")) str_copy(page->showIf, rest, sizeof page->showIf);
            else TraceLog(LOG_WARNING, "STATUS:%d: unknown page keyword '%s'", lineNo, kw);
        } else if (meter) {
            if (!strcmp(kw, "label")) str_copy(meter->label, rest, sizeof meter->label);
            else if (!strcmp(kw, "page")) str_copy(meter->page, rest, sizeof meter->page);
            else if (!strcmp(kw, "min")) meter->min = atoi(rest);
            else if (!strcmp(kw, "max")) meter->max = atoi(rest);
            else if (!strcmp(kw, "color")) {
                int r = 255, g = 255, b = 255;
                sscanf(rest, "%d %d %d", &r, &g, &b);
                meter->color = (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, 255 };
            }
            else if (!strcmp(kw, "face")) str_copy(meter->face, rest, sizeof meter->face);
            else if (!strcmp(kw, "style")) meter->style = !strcmp(rest, "number") ? METER_NUMBER : METER_BAR;
            else if (!strcmp(kw, "hud")) meter->hud = true;
            else if (!strcmp(kw, "showif")) str_copy(meter->showIf, rest, sizeof meter->showIf);
            else TraceLog(LOG_WARNING, "STATUS:%d: unknown meter keyword '%s'", lineNo, kw);
        } else {
            TraceLog(LOG_WARNING, "STATUS:%d: '%s' outside a page or meter block", lineNo, kw);
        }
    }
    UnloadFileText(text);
    status_parse_conditions(db);
    return true;
}

bool status_save(const StatusDb *db)
{
    char path[512], dir[512];
    project_path(dir, sizeof dir, "data");
    if (!DirectoryExists(dir)) MakeDirectory(dir);
    project_path(path, sizeof path, "data/status.txt");
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# Status pages (Pause > Status) and the meters shown on them.\n");
    fprintf(f, "# A meter shows the variable with the same name: var <meter> += 10\n");
    for (int i = 0; i < db->pageCount; i++) {
        const StatusPage *p = &db->pages[i];
        fprintf(f, "\npage %s\n  title %s\n", p->id, p->title);
        if (p->showIf[0]) fprintf(f, "  showif %s\n", p->showIf);
        fprintf(f, "end\n");
    }
    for (int i = 0; i < db->meterCount; i++) {
        const Meter *m = &db->meters[i];
        fprintf(f, "\nmeter %s\n  label %s\n", m->id, m->label);
        if (m->page[0]) fprintf(f, "  page %s\n", m->page);
        if (m->min != 0) fprintf(f, "  min %d\n", m->min);
        fprintf(f, "  max %d\n", m->max);
        fprintf(f, "  color %d %d %d\n", m->color.r, m->color.g, m->color.b);
        if (m->face[0]) fprintf(f, "  face %s\n", m->face);
        if (m->style == METER_NUMBER) fprintf(f, "  style number\n");
        if (m->hud) fprintf(f, "  hud\n");
        if (m->showIf[0]) fprintf(f, "  showif %s\n", m->showIf);
        fprintf(f, "end\n");
    }
    return fclose(f) == 0;
}
