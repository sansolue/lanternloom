/* game.pak: an exported game's data in one file.
 *
 * Files are DEFLATE-compressed when that helps and scrambled with a keystream derived from a
 * key built into Lanternloom plus a random per-pack salt. This keeps players from casually
 * reading or copying the game's files; it is not real protection (the key ships in the game).
 *
 * Layout (little-endian):
 *   "LLPK"  u32 version  u64 salt  u32 count  u32 indexSize
 *   index (scrambled): count x { u16 pathLen, path, u32 offset, u32 storedSize, u32 rawSize, u8 flags }
 *   data  (each entry scrambled on its own)
 * Paths are relative to the project root with '/' separators, e.g. "maps/village.map". */
#ifndef PACK_H
#define PACK_H

#include <stdbool.h>

#define PACK_FILE_NAME "game.pak"

/* --- reading (engine) --- */

/* Opens a pack and serves its files to raylib's loaders (LoadFileText, LoadImage, LoadSound,
 * ...) for any path under mountRoot/ (normally project_root()). Other paths load from disk. */
bool pack_mount(const char *pakPath, const char *mountRoot);
void pack_unmount(void);
bool pack_mounted(void);
/* True if the file is in the mounted pack or on disk. Use instead of FileExists for game data. */
bool asset_exists(const char *path);

/* --- writing (editor export) --- */

/* Packs <srcRoot>/<relPaths[i]> into outPath. */
bool pack_write(const char *outPath, const char *srcRoot, const char *const *relPaths, int count,
                char *err, int errSize);

#endif
