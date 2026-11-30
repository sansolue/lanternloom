#ifndef EXPORT_H
#define EXPORT_H

#include "edmodel.h"

typedef enum { EXPORT_MACOS, EXPORT_WINDOWS, EXPORT_LINUX_X64, EXPORT_LINUX_ARM64, EXPORT_PLATFORM_COUNT } ExportPlatform;

const char *export_platform_label(ExportPlatform p);
/* runtimes/<platform>/lanternloom[.exe] next to the editor; false if it isn't there. */
bool export_runtime_path(ExportPlatform p, char *out, int size);
/* Executable / .app name: the title made safe for file names. */
void export_app_name(const GameConfig *c, char *out, int size);
void export_default_dir(const EdProject *p, char *out, int size);   /* <project>/exports */
/* Writes a standalone game for one platform into outDir (plus an archive if asked).
 * pack: game data goes into one game.pak; otherwise loose files in game/.
 * msg receives a one-line result or error. */
bool export_game(const EdProject *p, ExportPlatform plat, const char *outDir, bool archive, bool pack,
                 char *msg, int msgSize);

/* Headless export for scripts/CI; returns the process exit status. */
int export_cli(const char *project, const char *platforms, const char *outDir, bool archive, bool loose);

#endif
