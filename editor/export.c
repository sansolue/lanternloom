/* Desktop export: packages the open project with a prebuilt engine runtime into a
 * standalone game that players can run without Lanternloom.
 *
 *   macOS     <out>/<Name>-macos/<Name>.app        (Contents/MacOS/<Name>, Contents/Resources/game.pak)
 *   Windows   <out>/<Name>-windows/<Name>.exe + game.pak
 *   Linux     <out>/<Name>-linux-x64/<Name> + game.pak   (and -linux-arm64)
 * With "loose" data, a game/ folder replaces game.pak.
 *
 * Runtimes are the engine built for each platform against a static raylib
 * (tools/build-runtimes.sh); the editor looks for them in runtimes/<platform>/ next to itself. */
#include "editor.h"
#include "export.h"
#include "util.h"
#include "pack.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define rmdir _rmdir
#else
#include <unistd.h>
#endif

typedef struct {
    const char *id;       /* runtimes/<id>/, and the suffix of the export folder */
    const char *label;
    const char *exe;      /* runtime file name */
    const char *archive;  /* archive extension */
} PlatformInfo;

static const PlatformInfo PLATFORMS[EXPORT_PLATFORM_COUNT] = {
    { "macos",       "macOS (Apple Silicon + Intel)", "lanternloom",     ".zip" },
    { "windows-x64", "Windows (64-bit)",              "lanternloom.exe", ".zip" },
    { "linux-x64",   "Linux (x86-64, Steam Deck)",    "lanternloom",     ".tar.gz" },
    { "linux-arm64", "Linux (ARM64)",                 "lanternloom",     ".tar.gz" },
};

/* Only these project folders are part of a game; saves/, exports and anything else stay behind. */
static const char *GAME_DIRS[] = { "maps", "tilesets", "sprites", "data", "audio" };
/* Editor-only files inside them. */
static const char *EDITOR_ONLY[] = { "data/templates.txt" };

const char *export_platform_label(ExportPlatform p) { return PLATFORMS[p].label; }

bool export_runtime_path(ExportPlatform p, char *out, int size)
{
    /* next to the editor, or in Contents/Resources/ of the macOS app bundle */
    const char *dirs[] = { "", "../Resources/" };
    for (int i = 0; i < 2; i++) {
        snprintf(out, (size_t)size, "%s%sruntimes/%s/%s", GetApplicationDirectory(), dirs[i], PLATFORMS[p].id, PLATFORMS[p].exe);
        if (FileExists(out)) return true;
    }
    snprintf(out, (size_t)size, "%sruntimes/%s/%s", GetApplicationDirectory(), PLATFORMS[p].id, PLATFORMS[p].exe);
    return false;
}

void export_app_name(const GameConfig *c, char *out, int size)
{
    GameConfig tmp = *c;
    tmp.id[0] = '\0';   /* name from the title, not the save id */
    config_game_id(&tmp, out, size);
}

void export_default_dir(const EdProject *p, char *out, int size)
{
    snprintf(out, (size_t)size, "%s/exports", p->root);
}

/* ------------------------------------------------------------------ */
/* File helpers                                                       */
/* ------------------------------------------------------------------ */

static void set_err(char *err, int size, const char *fmt, const char *a)
{
    snprintf(err, (size_t)size, fmt, a);
}

static bool make_dir(const char *path)
{
    return DirectoryExists(path) || MakeDirectory(path) == 0;
}

static bool remove_tree(const char *path)
{
    if (!DirectoryExists(path)) return !FileExists(path) || remove(path) == 0;
    FilePathList list = LoadDirectoryFiles(path);
    bool ok = true;
    for (unsigned i = 0; i < list.count; i++) ok = remove_tree(list.paths[i]) && ok;
    UnloadDirectoryFiles(list);
    return rmdir(path) == 0 && ok;
}

static void make_executable(const char *path)
{
#ifndef _WIN32
    chmod(path, 0755);
#else
    (void)path;
#endif
}

static bool is_editor_only(const char *rel)
{
    for (size_t i = 0; i < sizeof EDITOR_ONLY / sizeof *EDITOR_ONLY; i++)
        if (!strcmp(rel, EDITOR_ONLY[i])) return true;
    return false;
}

/* The game's files, as paths relative to the project root. */
typedef struct {
    char **paths;
    int count, cap;
} FileList;

static void list_add(FileList *l, const char *rel)
{
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 64;
        l->paths = realloc(l->paths, (size_t)l->cap * sizeof *l->paths);
    }
    size_t n = strlen(rel) + 1;
    l->paths[l->count] = malloc(n);
    memcpy(l->paths[l->count++], rel, n);
}

static void list_free(FileList *l)
{
    for (int i = 0; i < l->count; i++) free(l->paths[i]);
    free(l->paths);
    memset(l, 0, sizeof *l);
}

/* Walks <root>/<rel> recursively, skipping hidden and editor-only files. */
static void collect_tree(const char *root, const char *rel, FileList *out)
{
    char dir[1024];
    snprintf(dir, sizeof dir, "%s/%s", root, rel);
    FilePathList list = LoadDirectoryFiles(dir);
    for (unsigned i = 0; i < list.count; i++) {
        const char *name = GetFileName(list.paths[i]);
        if (name[0] == '.') continue;   /* .DS_Store, .git, ... */
        char sub[512];
        snprintf(sub, sizeof sub, "%s/%s", rel, name);
        if (DirectoryExists(list.paths[i])) collect_tree(root, sub, out);
        else if (!is_editor_only(sub)) list_add(out, sub);
    }
    UnloadDirectoryFiles(list);
}

static void collect_game_files(const EdProject *p, FileList *out)
{
    for (size_t i = 0; i < sizeof GAME_DIRS / sizeof *GAME_DIRS; i++) {
        char from[600];
        snprintf(from, sizeof from, "%s/%s", p->root, GAME_DIRS[i]);
        if (DirectoryExists(from)) collect_tree(p->root, GAME_DIRS[i], out);
    }
}

/* Writes the files into dataDir/: as dataDir/game.pak, or loose under dataDir/game/. */
static bool write_game_data(const EdProject *p, const FileList *files, const char *dataDir, bool pack,
                            char *err, int errSize)
{
    if (pack) {
        char pak[1100];
        snprintf(pak, sizeof pak, "%s/" PACK_FILE_NAME, dataDir);
        return pack_write(pak, p->root, (const char *const *)files->paths, files->count, err, errSize);
    }
    for (int i = 0; i < files->count; i++) {
        char from[1024], to[1200];
        snprintf(from, sizeof from, "%s/%s", p->root, files->paths[i]);
        snprintf(to, sizeof to, "%s/game/%s", dataDir, files->paths[i]);
        if (!copy_file(from, to)) { set_err(err, errSize, "Couldn't copy %s", from); return false; }
    }
    return true;
}

static void shell_quote(char *out, size_t size, const char *s)
{
#ifdef _WIN32
    snprintf(out, size, "\"%s\"", s);
#else
    size_t n = 0;
    if (n < size) out[n++] = '\'';
    for (; *s && n + 5 < size; s++) {
        if (*s == '\'') { memcpy(out + n, "'\\''", 4); n += 4; }
        else out[n++] = *s;
    }
    if (n < size) out[n++] = '\'';
    out[n < size ? n : size - 1] = '\0';
#endif
}

static int run(const char *cmd)
{
    TraceLog(LOG_INFO, "EXPORT: %s", cmd);
    return system(cmd);
}

/* ------------------------------------------------------------------ */
/* macOS bundle                                                       */
/* ------------------------------------------------------------------ */

static void xml_escape(char *out, int size, const char *s)
{
    int n = 0;
    for (; *s && n < size - 7; s++) {
        const char *rep = *s == '&' ? "&amp;" : *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : NULL;
        if (rep) { int l = (int)strlen(rep); memcpy(out + n, rep, (size_t)l); n += l; }
        else out[n++] = *s;
    }
    out[n] = '\0';
}

static void bundle_id(const char *name, char *out, int size)
{
    int n = snprintf(out, (size_t)size, "com.lanternloom.");
    for (const char *s = name; *s && n < size - 1; s++) {
        char ch = *s;
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out[n++] = ch;
        else if (ch >= 'A' && ch <= 'Z') out[n++] = (char)(ch - 'A' + 'a');
        else if (ch == ' ' || ch == '-' || ch == '_') out[n++] = '-';
    }
    out[n] = '\0';
}

static bool write_info_plist(const char *path, const char *name, const char *title, bool hasIcon)
{
    char eName[256], eTitle[256], id[160];
    xml_escape(eName, sizeof eName, name);
    xml_escape(eTitle, sizeof eTitle, title);
    bundle_id(name, id, sizeof id);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    fprintf(f,
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n<dict>\n"
        "  <key>CFBundleName</key><string>%s</string>\n"
        "  <key>CFBundleDisplayName</key><string>%s</string>\n"
        "  <key>CFBundleExecutable</key><string>%s</string>\n"
        "  <key>CFBundleIdentifier</key><string>%s</string>\n"
        "  <key>CFBundlePackageType</key><string>APPL</string>\n"
        "  <key>CFBundleShortVersionString</key><string>1.0</string>\n"
        "  <key>CFBundleVersion</key><string>1</string>\n"
        "  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>\n"
        "%s"
        "  <key>LSMinimumSystemVersion</key><string>11.0</string>\n"
        "  <key>LSApplicationCategoryType</key><string>public.app-category.role-playing-games</string>\n"
        "  <key>NSHighResolutionCapable</key><true/>\n"
        "</dict>\n</plist>\n",
        eName, eTitle, eName, id, hasIcon ? "  <key>CFBundleIconFile</key><string>AppIcon</string>\n" : "");
    return fclose(f) == 0;
}

#ifdef __APPLE__
/* Square, nearest-neighbour scaled copy of sprites/<icon>.png at side x side. */
static Image icon_image(const EdProject *p, int side)
{
    char path[600];
    snprintf(path, sizeof path, "%s/sprites/%s.png", p->root, p->config.icon);
    Image img = LoadImage(path);
    if (!img.data) return img;
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    int sq = img.width > img.height ? img.width : img.height;
    if (img.width != img.height) ImageResizeCanvas(&img, sq, sq, (sq - img.width) / 2, (sq - img.height) / 2, BLANK);
    /* integer upscale for crisp pixels, then a final resize to the exact size */
    int k = side / sq;
    if (k >= 1) ImageResizeNN(&img, sq * k, sq * k);
    if (img.width != side) ImageResize(&img, side, side);
    return img;
}
#endif

/* Builds Resources/AppIcon.icns with iconutil (macOS only). */
static bool make_icns(const EdProject *p, const char *resources)
{
#ifdef __APPLE__
    if (!p->config.icon[0]) return false;
    char set[1100];
    snprintf(set, sizeof set, "%s/AppIcon.iconset", resources);
    if (!make_dir(set)) return false;
    static const int sizes[] = { 16, 32, 128, 256, 512 };
    bool ok = true;
    for (int i = 0; i < 5 && ok; i++) {
        for (int x2 = 1; x2 <= 2 && ok; x2++) {
            Image img = icon_image(p, sizes[i] * x2);
            if (!img.data) { ok = false; break; }
            char file[1200];
            snprintf(file, sizeof file, "%s/icon_%dx%d%s.png", set, sizes[i], sizes[i], x2 == 2 ? "@2x" : "");
            ok = ExportImage(img, file);
            UnloadImage(img);
        }
    }
    char qSet[1200], qOut[1200], cmd[2600], out[1100];
    snprintf(out, sizeof out, "%s/AppIcon.icns", resources);
    shell_quote(qSet, sizeof qSet, set);
    shell_quote(qOut, sizeof qOut, out);
    snprintf(cmd, sizeof cmd, "iconutil -c icns -o %s %s", qOut, qSet);
    ok = ok && run(cmd) == 0;
    remove_tree(set);
    return ok && FileExists(out);
#else
    (void)p; (void)resources;
    return false;
#endif
}

/* ------------------------------------------------------------------ */
/* Export                                                             */
/* ------------------------------------------------------------------ */

bool export_game(const EdProject *p, ExportPlatform plat, const char *outDir, bool archive, bool pack,
                 char *msg, int msgSize)
{
    const PlatformInfo *pi = &PLATFORMS[plat];
    char runtime[600];
    if (!export_runtime_path(plat, runtime, sizeof runtime)) {
        snprintf(msg, (size_t)msgSize, "No runtime at %s (run tools/build-runtimes.sh)", runtime);
        return false;
    }
    char name[MAX_IDENT * 2];
    export_app_name(&p->config, name, sizeof name);
    if (!make_dir(outDir)) { snprintf(msg, (size_t)msgSize, "Couldn't create %s", outDir); return false; }

    /* Fresh staging folder: <out>/<Name>-<platform> */
    char stage[1024];
    snprintf(stage, sizeof stage, "%s/%s-%s", outDir, name, plat == EXPORT_WINDOWS ? "windows" : pi->id);
    if (DirectoryExists(stage) && !remove_tree(stage)) {
        snprintf(msg, (size_t)msgSize, "Couldn't clear the old export in %s", stage);
        return false;
    }
    if (!make_dir(stage)) { snprintf(msg, (size_t)msgSize, "Couldn't create %s", stage); return false; }

    char exe[1200], dataDir[1200], top[1100];   /* top = what goes into the archive */
    bool hasIcon = false;
    if (plat == EXPORT_MACOS) {
        char contents[1100], macos[1100], res[1100], plist[1200];
        snprintf(top, sizeof top, "%s/%s.app", stage, name);
        snprintf(contents, sizeof contents, "%s/Contents", top);
        snprintf(macos, sizeof macos, "%s/MacOS", contents);
        snprintf(res, sizeof res, "%s/Resources", contents);
        if (!make_dir(macos) || !make_dir(res)) { snprintf(msg, (size_t)msgSize, "Couldn't create %s", top); return false; }
        snprintf(exe, sizeof exe, "%s/%s", macos, name);
        snprintf(dataDir, sizeof dataDir, "%s", res);
        hasIcon = make_icns(p, res);
        snprintf(plist, sizeof plist, "%s/Info.plist", contents);
        if (!write_info_plist(plist, name, p->config.title, hasIcon)) {
            snprintf(msg, (size_t)msgSize, "Couldn't write %s", plist);
            return false;
        }
    } else {
        snprintf(top, sizeof top, "%s", stage);
        snprintf(exe, sizeof exe, "%s/%s%s", stage, name, plat == EXPORT_WINDOWS ? ".exe" : "");
        snprintf(dataDir, sizeof dataDir, "%s", stage);
    }

    if (!copy_file(runtime, exe)) { snprintf(msg, (size_t)msgSize, "Couldn't copy the runtime to %s", exe); return false; }
    make_executable(exe);
    FileList files = { 0 };
    collect_game_files(p, &files);
    int fileCount = files.count;
    char err[600] = "";
    bool wrote = write_game_data(p, &files, dataDir, pack, err, sizeof err);
    list_free(&files);
    if (!wrote) { snprintf(msg, (size_t)msgSize, "%s", err); return false; }

#ifdef __APPLE__
    if (plat == EXPORT_MACOS) {   /* ad-hoc signature: required to run on Apple Silicon */
        char qTop[1200], cmd[1400];
        shell_quote(qTop, sizeof qTop, top);
        snprintf(cmd, sizeof cmd, "codesign --force --deep --sign - %s > /dev/null 2>&1", qTop);
        if (run(cmd) != 0) TraceLog(LOG_WARNING, "EXPORT: codesign failed for %s", top);
    }
#endif

    char where[1200];
    snprintf(where, sizeof where, "%s", top);
    if (archive) {
        char arc[1100], qArc[1200], qDir[1200], qItem[400], cmd[3000];
        snprintf(arc, sizeof arc, "%s/%s-%s%s", outDir, name, plat == EXPORT_WINDOWS ? "windows" : pi->id, pi->archive);
        remove(arc);
        shell_quote(qArc, sizeof qArc, arc);
        int rc;
        if (plat == EXPORT_MACOS) {
            char qTop[1200];
            shell_quote(qTop, sizeof qTop, top);
#ifdef __APPLE__
            snprintf(cmd, sizeof cmd, "ditto -c -k --sequesterRsrc --keepParent %s %s", qTop, qArc);
#else
            char qStage[1200];
            shell_quote(qStage, sizeof qStage, stage);
            snprintf(cmd, sizeof cmd, "cd %s && zip -qry %s %s.app", qStage, qArc, name);
#endif
            rc = run(cmd);
        } else {
            shell_quote(qDir, sizeof qDir, outDir);
            shell_quote(qItem, sizeof qItem, GetFileName(stage));
            if (!strcmp(pi->archive, ".tar.gz"))
#ifdef __APPLE__
                /* no ._AppleDouble files for extended attributes */
                snprintf(cmd, sizeof cmd, "COPYFILE_DISABLE=1 tar --no-xattrs --no-mac-metadata -czf %s -C %s %s", qArc, qDir, qItem);
#else
                snprintf(cmd, sizeof cmd, "tar -czf %s -C %s %s", qArc, qDir, qItem);
#endif
#ifdef _WIN32
            else snprintf(cmd, sizeof cmd, "tar -a -cf %s -C %s %s", qArc, qDir, qItem);
#else
            else snprintf(cmd, sizeof cmd, "cd %s && zip -qry %s %s", qDir, qArc, qItem);
#endif
            rc = run(cmd);
        }
        if (rc != 0 || !FileExists(arc)) {
            snprintf(msg, (size_t)msgSize, "Exported to %s, but making the archive failed", top);
            return false;
        }
        snprintf(where, sizeof where, "%s", arc);
    }
    snprintf(msg, (size_t)msgSize, "%d files%s -> %s%s", fileCount, pack ? " packed" : "", where,
             plat == EXPORT_MACOS && p->config.icon[0] && !hasIcon ? " (icon skipped)" : "");
    return true;
}

/* ------------------------------------------------------------------ */
/* Dialog                                                             */
/* ------------------------------------------------------------------ */

void open_export_dialog(Editor *ed)
{
    if (!ed->hasProject) return;
    if (!ed->exportDir[0]) export_default_dir(&ed->project, ed->exportDir, sizeof ed->exportDir);
    bool any = false;
    for (int i = 0; i < EXPORT_PLATFORM_COUNT; i++) {
        char rt[600];
        bool have = export_runtime_path((ExportPlatform)i, rt, sizeof rt);
        if (!have) ed->exportSel[i] = false;
        any = any || ed->exportSel[i];
    }
    if (!any) {   /* first time: tick the platforms we can build */
        for (int i = 0; i < EXPORT_PLATFORM_COUNT; i++) {
            char rt[600];
            ed->exportSel[i] = export_runtime_path((ExportPlatform)i, rt, sizeof rt);
        }
    }
    for (int i = 0; i < EXPORT_PLATFORM_COUNT; i++) ed->exportResult[i][0] = '\0';
    ed->exportPending = 0;
    ed->dialog = DLG_EXPORT;
}

static void open_folder(const char *dir)
{
    char q[1200], cmd[1400];
    shell_quote(q, sizeof q, dir);
#if defined(__APPLE__)
    snprintf(cmd, sizeof cmd, "open %s", q);
#elif defined(_WIN32)
    snprintf(cmd, sizeof cmd, "explorer %s", q);
#else
    snprintf(cmd, sizeof cmd, "xdg-open %s > /dev/null 2>&1 &", q);
#endif
    if (system(cmd) != 0) ui_status("Couldn't open %s", dir);
}

static void do_export(Editor *ed)
{
    char err[256];
    if (project_save(&ed->project, err, sizeof err) < 0) {
        snprintf(ed->exportResult[0], sizeof ed->exportResult[0], "Save failed: %s", err);
        ed->exportOk[0] = false;
        return;
    }
    int done = 0, failed = 0;
    for (int i = 0; i < EXPORT_PLATFORM_COUNT; i++) {
        ed->exportResult[i][0] = '\0';
        if (!ed->exportSel[i]) continue;
        ed->exportOk[i] = export_game(&ed->project, (ExportPlatform)i, ed->exportDir, ed->exportArchive,
                                      !ed->exportLoose, ed->exportResult[i], sizeof ed->exportResult[i]);
        if (ed->exportOk[i]) done++; else failed++;
    }
    if (failed) ui_status("Export: %d done, %d failed.", done, failed);
    else ui_status("Exported %d platform%s to %s", done, done == 1 ? "" : "s", ed->exportDir);
}

void export_dialog(Editor *ed)
{
    EdProject *p = &ed->project;
    float w = 700, h = 580;
    Rectangle box = { (GetScreenWidth() - w) / 2, (GetScreenHeight() - h) / 2, w, h };
    Rectangle in = ui_window(box, "Export Game");
    float x = in.x, y = in.y;

    char name[MAX_IDENT * 2], id[MAX_IDENT];
    export_app_name(&p->config, name, sizeof name);
    config_game_id(&p->config, id, sizeof id);
    ui_label((Rectangle){ x, y, in.width, 20 }, TextFormat("Builds \"%s\" as a standalone game. Players don't need Lanternloom.", p->config.title), theme.text, 0);
    y += 22;
    ui_label((Rectangle){ x, y, in.width, 20 }, TextFormat("App name: %s     Save folder: %s  (set Title / Game ID on the Game tab)", name, id), theme.dim, 0);
    y += 32;

    ui_heading((Rectangle){ x, y, in.width, 20 }, "Platforms");
    y += 26;
    bool anyMissing = false, anySel = false;
    for (int i = 0; i < EXPORT_PLATFORM_COUNT; i++) {
        char rt[600];
        bool have = export_runtime_path((ExportPlatform)i, rt, sizeof rt);
        if (have) ui_checkbox((Rectangle){ x, y, 260, UI_ROW }, PLATFORMS[i].label, &ed->exportSel[i]);
        else {
            bool off = false;
            ed->exportSel[i] = false;
            ui_set_input(false);
            ui_checkbox((Rectangle){ x, y, 260, UI_ROW }, PLATFORMS[i].label, &off);
            ui_set_input(true);
            anyMissing = true;
        }
        anySel = anySel || ed->exportSel[i];
        Rectangle note = { x + 270, y, in.width - 270, UI_ROW };
        if (ed->exportResult[i][0]) ui_label(note, ed->exportResult[i], ed->exportOk[i] ? theme.ok : theme.danger, 0);
        else if (!have) ui_label(note, "runtime not built", theme.dim, 0);
        else ui_label(note, "ready", theme.dim, 0);
        if (ed->exportResult[i][0]) ui_tooltip(note, ed->exportResult[i]);
        y += UI_ROW + 6;
    }
    if (anyMissing) {
        ui_label((Rectangle){ x, y, in.width, 20 }, "Missing runtimes: run tools/build-runtimes.sh (Windows/Linux need podman or docker).", theme.warn, 0);
        y += 22;
    }
    y += 12;

    ui_heading((Rectangle){ x, y, in.width, 20 }, "Output");
    y += 26;
    ui_label((Rectangle){ x, y, 60, UI_ROW }, "Folder", theme.text, 0);
    ui_textfield((Rectangle){ x + 60, y, in.width - 60 - 170, UI_ROW }, ed->exportDir, sizeof ed->exportDir);
    if (ui_button((Rectangle){ x + in.width - 164, y, 80, UI_ROW }, "Default")) export_default_dir(p, ed->exportDir, sizeof ed->exportDir);
    if (ui_button_ex((Rectangle){ x + in.width - 80, y, 80, UI_ROW }, "Open", false, DirectoryExists(ed->exportDir))) open_folder(ed->exportDir);
    y += UI_ROW + 8;
    ui_checkbox((Rectangle){ x, y, in.width, UI_ROW }, "Also make .zip / .tar.gz archives ready to upload (e.g. itch.io)", &ed->exportArchive);
    y += UI_ROW + 4;
    bool packData = !ed->exportLoose;
    if (ui_checkbox((Rectangle){ x, y, in.width, UI_ROW }, "Pack game data into one game.pak (compressed, not readable as plain files)", &packData))
        ed->exportLoose = !packData;
    ui_tooltip((Rectangle){ x, y, in.width, UI_ROW }, "Off: ships maps, scripts and art as loose files in game/ (easy to mod)");
    y += UI_ROW + 8;
    ui_label((Rectangle){ x, y, in.width, 20 }, "Saves go to the player's user folder (Application Support / %APPDATA% / ~/.local/share).", theme.dim, 0);
    y += 20;
    ui_label((Rectangle){ x, y, in.width, 20 }, "The project's saves/ folder and editor templates are not included.", theme.dim, 0);
    y += 20;
    if (!ed->exportLoose) ui_label((Rectangle){ x, y, in.width, 20 }, "Packing deters casual browsing; a determined player can still extract the data.", theme.dim, 0);

    float by = in.y + in.height - UI_ROW;
    if (ed->exportPending > 0) {
        ui_label((Rectangle){ x, by, 300, UI_ROW }, "Exporting...", theme.accent, 0);
        if (--ed->exportPending == 0) do_export(ed);
    }
    bool canExport = anySel && ed->exportDir[0] && ed->exportPending == 0;
    if (ui_button_ex((Rectangle){ x + in.width - 220, by, 120, UI_ROW }, "Export", false, canExport)
        || (canExport && IsKeyPressed(KEY_ENTER) && !ui_text_focused()))
        ed->exportPending = 2;   /* draw "Exporting..." for a frame before blocking */
    if (ui_button((Rectangle){ x + in.width - 92, by, 92, UI_ROW }, "Close") || IsKeyPressed(KEY_ESCAPE))
        ed->dialog = DLG_NONE;
}

/* ------------------------------------------------------------------ */
/* Command line: lanternloom-editor <project> --export <platforms>    */
/* ------------------------------------------------------------------ */

int export_cli(const char *project, const char *platforms, const char *outDir, bool archive, bool loose)
{
    static EdProject p;   /* large */
    char err[256], out[512];
    if (!project) { fprintf(stderr, "--export needs a project folder\n"); return 2; }
    SetTraceLogLevel(LOG_WARNING);
    if (!project_open(&p, project, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 2; }
    if (outDir) str_copy(out, outDir, sizeof out);
    else export_default_dir(&p, out, sizeof out);

    bool want[EXPORT_PLATFORM_COUNT] = { 0 }, any = false;
    char list[256];
    str_copy(list, platforms, sizeof list);
    for (char *tok = strtok(list, ", "); tok; tok = strtok(NULL, ", ")) {
        bool found = false;
        for (int i = 0; i < EXPORT_PLATFORM_COUNT; i++) {
            bool match = !strcmp(tok, "all") || !strcmp(tok, PLATFORMS[i].id)
                      || (!strcmp(tok, "windows") && i == EXPORT_WINDOWS)
                      || (!strcmp(tok, "linux") && (i == EXPORT_LINUX_X64 || i == EXPORT_LINUX_ARM64));
            if (match) { want[i] = true; found = any = true; }
        }
        if (!found) { fprintf(stderr, "Unknown platform '%s' (macos, windows, linux-x64, linux-arm64, linux, all)\n", tok); return 2; }
    }
    int failed = 0;
    for (int i = 0; i < EXPORT_PLATFORM_COUNT && any; i++) {
        if (!want[i]) continue;
        char msg[700];
        bool ok = export_game(&p, (ExportPlatform)i, out, archive, !loose, msg, sizeof msg);
        printf("%-12s %s  %s\n", PLATFORMS[i].id, ok ? "ok    " : "FAILED", msg);
        if (!ok) failed++;
    }
    project_close(&p);
    return failed ? 1 : 0;
}
