/* Audio tab: music tracks (audio/music) and sound effects (audio/sfx) with preview
 * playback, import, and where each one is used. */
#include "editor.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

static const char *EXTS[] = { ".ogg", ".mp3", ".wav", ".qoa", NULL };

static bool find_audio(const char *sub, const char *name, char *out, int size)
{
    for (int i = 0; EXTS[i]; i++) {
        project_path(out, size, "audio/%s/%s%s", sub, name, EXTS[i]);
        if (FileExists(out)) return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Preview player                                                     */
/* ------------------------------------------------------------------ */

static struct {
    bool music;           /* what's loaded */
    bool loaded;
    char name[MAX_IDENT];
    Music track;
    Sound sound;
    float length;
} P;

void preview_stop(void)
{
    if (!P.loaded) return;
    if (P.music) { StopMusicStream(P.track); UnloadMusicStream(P.track); }
    else { StopSound(P.sound); UnloadSound(P.sound); }
    P.loaded = false;
    P.name[0] = '\0';
}

void preview_play(const char *name, bool music)
{
    preview_stop();
    if (!IsAudioDeviceReady() || !name[0]) return;
    char path[512];
    if (!find_audio(music ? "music" : "sfx", name, path, sizeof path)) { ui_status("Can't find audio for '%s'.", name); return; }
    if (music) {
        P.track = LoadMusicStream(path);
        if (!IsMusicValid(P.track)) { ui_status("Couldn't play %s", GetFileName(path)); return; }
        P.track.looping = true;
        P.length = GetMusicTimeLength(P.track);
        PlayMusicStream(P.track);
    } else {
        P.sound = LoadSound(path);
        if (!IsSoundValid(P.sound)) { ui_status("Couldn't play %s", GetFileName(path)); return; }
        Wave w = LoadWave(path);
        P.length = w.sampleRate ? (float)w.frameCount / w.sampleRate : 0;
        UnloadWave(w);
        PlaySound(P.sound);
    }
    P.loaded = true;
    P.music = music;
    str_copy(P.name, name, sizeof P.name);
}

void preview_update(void)
{
    if (!P.loaded) return;
    if (P.music) UpdateMusicStream(P.track);
    else if (!IsSoundPlaying(P.sound)) preview_stop();   /* sounds stop by themselves */
}

bool preview_is_playing(const char *name, bool music)
{
    return P.loaded && P.music == music && !strcmp(P.name, name);
}

/* ------------------------------------------------------------------ */
/* Usage scan                                                         */
/* ------------------------------------------------------------------ */

/* Does the script use `music <name>` / `sound <name>`? */
static bool script_uses(const char *script, const char *kw, const char *name)
{
    if (!script) return false;
    size_t kl = strlen(kw), nl = strlen(name);
    for (const char *line = script; *line;) {
        while (*line == ' ') line++;
        if (!strncmp(line, kw, kl) && line[kl] == ' ') {
            const char *t = line + kl;
            while (*t == ' ') t++;
            if (!strncmp(t, name, nl) && (t[nl] == '\0' || t[nl] == ' ' || t[nl] == '\n')) return true;
        }
        const char *eol = strchr(line, '\n');
        if (!eol) break;
        line = eol + 1;
    }
    return false;
}

static void used_by(const EdProject *p, const char *name, bool music, Rectangle r)
{
    const char *kw = music ? "music" : "sound";
    float y = r.y;
    int shown = 0;
#define LINE(...) do { if (shown < 14) ui_label((Rectangle){ r.x, y, r.width, 20 }, TextFormat(__VA_ARGS__), theme.text, 0); y += 20; shown++; } while (0)
    const GameConfig *c = &p->config;
    if (music && !strcmp(c->titleMusic, name)) LINE("Title screen");
    if (!music) {
        if (!strcmp(c->soundText, name)) LINE("Text blip (Game tab)");
        if (!strcmp(c->soundCursor, name)) LINE("Menu cursor (Game tab)");
        if (!strcmp(c->soundConfirm, name)) LINE("Menu confirm (Game tab)");
        if (!strcmp(c->soundCancel, name)) LINE("Menu cancel (Game tab)");
    }
    for (int i = 0; i < p->mapCount; i++) {
        const EdMap *m = p->maps[i];
        if (music && !strcmp(m->music, name)) LINE("Map %s (plays on arrival)", m->id);
        for (int e = 0; e < m->eventCount; e++)
            if (script_uses(m->events[e].script, kw, name)) LINE("%s / %s", m->id, m->events[e].name);
        if (script_uses(m->onEnter, kw, name)) LINE("%s / On enter", m->id);
        if (script_uses(m->onLeave, kw, name)) LINE("%s / On leave", m->id);
    }
    for (int i = 0; i < p->itemCount; i++)
        if (script_uses(p->items[i].use, kw, name)) LINE("item %s", p->items[i].id);
#undef LINE
    if (!shown) ui_label((Rectangle){ r.x, r.y, r.width, 20 }, "Not used yet.", theme.dim, 0);
}

/* ------------------------------------------------------------------ */
/* Panel                                                              */
/* ------------------------------------------------------------------ */

void panel_audio(Editor *ed, Rectangle r)
{
    EdProject *p = &ed->project;
    bool sfx = ed->audioShowSounds;
    Rectangle left = { r.x, r.y, 260, r.height };
    ui_panel(left);
    float x = left.x + UI_PAD, w = left.width - UI_PAD * 2, y = left.y + UI_PAD;
    float hw = (w - 4) / 2;
    if (ui_button_ex((Rectangle){ x, y, hw, UI_ROW }, "Music", !sfx, true) && sfx) { ed->audioShowSounds = false; ed->audioSel = 0; ed->audioListScroll = 0; }
    if (ui_button_ex((Rectangle){ x + hw + 4, y, hw, UI_ROW }, "Sounds", sfx, true) && !sfx) { ed->audioShowSounds = true; ed->audioSel = 0; ed->audioListScroll = 0; }
    sfx = ed->audioShowSounds;
    y += UI_ROW + 6;
    ui_heading((Rectangle){ x, y, w, 20 }, sfx ? "Sound effects  (audio/sfx)" : "Music tracks  (audio/music)");
    y += 22;
    int count = sfx ? p->soundCount : p->musicCount;
    const char *items[MAX_PROJECT_SPRITES];
    for (int i = 0; i < count; i++) items[i] = sfx ? p->sounds[i] : p->music[i];
    bool activated = false;
    float listH = left.height - 200;
    if (ed->audioSel >= count) ed->audioSel = count - 1;
    ui_list((Rectangle){ x, y, w, listH }, items, count, &ed->audioSel, &ed->audioListScroll, &activated);
    if (activated && ed->audioSel >= 0) preview_play(items[ed->audioSel], !sfx);
    y += listH + 8;
    ui_label((Rectangle){ x, y, w, 20 }, "Import .ogg / .mp3 / .wav / .qoa (path):", theme.dim, 0);
    y += 20;
    ui_textfield((Rectangle){ x, y, w, UI_ROW }, ed->audioImportPath, sizeof ed->audioImportPath);
    y += UI_ROW + 4;
    float bw = (w - 4) / 2;
    if (ui_button((Rectangle){ x, y, bw, UI_ROW }, "Import")) {
        char err[256], name[128];
        if (project_import_audio(p, ed->audioImportPath, !sfx, name, sizeof name, err, sizeof err)) {
            ui_status("Imported %s into audio/%s/", name, sfx ? "sfx" : "music");
            ed->audioImportPath[0] = '\0';
        } else ui_status("%s", err);
    }
    if (ui_button((Rectangle){ x + bw + 4, y, bw, UI_ROW }, "Rescan folder")) {
        preview_stop();
        project_scan_audio(p);
        ui_status("Found %d music tracks and %d sounds.", p->musicCount, p->soundCount);
    }
    y += UI_ROW + 6;
    ui_label((Rectangle){ x, y, w, 20 }, "Or drag audio files onto the window.", theme.dim, 0);

    /* --- details --- */
    Rectangle main = { r.x + 260, r.y, r.width - 260, r.height };
    DrawRectangleRec(main, theme.bg);
    if (!IsAudioDeviceReady()) ui_label((Rectangle){ main.x + 20, main.y + main.height - 30, 600, 20 }, "No audio device: previews are unavailable.", theme.warn, 0);
    if (ed->audioSel < 0 || ed->audioSel >= count) {
        ui_label(main, sfx ? "No sounds yet. Add files to audio/sfx/." : "No music yet. Add files to audio/music/.", theme.dim, 1);
        return;
    }
    const char *name = items[ed->audioSel];
    char path[512];
    find_audio(sfx ? "sfx" : "music", name, path, sizeof path);
    x = main.x + 20;
    y = main.y + 18;
    ui_label((Rectangle){ x, y, 700, 24 }, TextFormat("%s   (%s)", name, GetFileName(path)), theme.text, 0);
    y += 26;
    ui_label((Rectangle){ x, y, 700, 20 },
             sfx ? TextFormat("Use in scripts:  sound %s", name) : TextFormat("Use in scripts:  music %s     or set it as a map's Music", name), theme.dim, 0);
    y += 34;

    bool playing = preview_is_playing(name, !sfx);
    if (ui_button_ex((Rectangle){ x, y, 110, 32 }, playing ? "Stop" : "Play", playing, IsAudioDeviceReady())) {
        if (playing) preview_stop(); else preview_play(name, !sfx);
    }
    /* progress */
    Rectangle bar = { x + 124, y + 12, 420, 8 };
    DrawRectangleRec(bar, theme.field);
    if (playing && P.length > 0) {
        float t = P.music ? GetMusicTimePlayed(P.track) / P.length : 1.0f;
        if (t > 1) t = 1;
        DrawRectangleRec((Rectangle){ bar.x, bar.y, bar.width * t, bar.height }, theme.accent);
        ui_label((Rectangle){ bar.x + bar.width + 12, y, 160, 32 },
                 P.music ? TextFormat("%.1f / %.1f s", GetMusicTimePlayed(P.track), P.length) : TextFormat("%.2f s", P.length), theme.dim, 0);
    }
    DrawRectangleLinesEx(bar, 1, theme.border);
    y += 46;
    if (!sfx) ui_label((Rectangle){ x, y, 700, 20 }, "Tracks loop. Double-click a name in the list to play it.", theme.dim, 0);
    y += 36;

    ui_heading((Rectangle){ x, y, 400, 20 }, "Used by");
    y += 24;
    used_by(p, name, !sfx, (Rectangle){ x, y, 600, main.y + main.height - y - 40 });
}
