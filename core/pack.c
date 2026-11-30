#include "pack.h"
#include "raylib.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PACK_MAGIC   "LLPK"
#define PACK_VERSION 1u
#define FLAG_DEFLATE 1u
#define HEADER_SIZE  24
#define MAX_PATH_LEN 400

/* Built into every Lanternloom build; mixed with each pack's random salt. */
static const uint64_t PACK_KEY = 0x6C616E7465726E6CULL ^ 0x9A3F1C5D27E84B61ULL;

/* ------------------------------------------------------------------ */
/* Scrambling: XOR with a splitmix64 keystream                        */
/* ------------------------------------------------------------------ */

static uint64_t splitmix64(uint64_t *s)
{
    uint64_t z = (*s += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/* nonce 0 = the index, i + 1 = entry i */
static void scramble(unsigned char *d, uint32_t n, uint64_t salt, uint64_t nonce)
{
    uint64_t s = PACK_KEY ^ salt ^ (nonce * 0xD1B54A32D192ED03ULL);
    for (uint32_t i = 0; i < n; i += 8) {
        uint64_t k = splitmix64(&s);
        for (uint32_t j = 0; j < 8 && i + j < n; j++) d[i + j] ^= (unsigned char)(k >> (8 * j));
    }
}

static void put32(unsigned char *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static void put64(unsigned char *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (unsigned char)(v >> (8 * i)); }
static uint32_t get32(const unsigned char *p) { uint32_t v = 0; for (int i = 3; i >= 0; i--) v = (v << 8) | p[i]; return v; }
static uint64_t get64(const unsigned char *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | p[i]; return v; }

/* ------------------------------------------------------------------ */
/* Reading                                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    char *path;
    uint32_t offset, stored, raw;
    unsigned char flags;
} Entry;

static struct {
    bool mounted;
    char file[1024];
    char root[1024];
    size_t rootLen;
    uint64_t salt;
    Entry *entries;
    int count;
} P;

static bool path_eq(const char *a, const char *b)
{
    /* case-insensitive and '\' == '/', matching how the game behaved on macOS/Windows disks */
    for (;; a++, b++) {
        char x = *a == '\\' ? '/' : *a, y = *b == '\\' ? '/' : *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
        if (!x) return true;
    }
}

/* Returns the entry for a full path under the mount root, or NULL. */
static const Entry *find(const char *path)
{
    if (!P.mounted || !path) return NULL;
    if (strncmp(path, P.root, P.rootLen) != 0 || (path[P.rootLen] != '/' && path[P.rootLen] != '\\')) return NULL;
    const char *rel = path + P.rootLen + 1;
    while (rel[0] == '.' && (rel[1] == '/' || rel[1] == '\\')) rel += 2;
    for (int i = 0; i < P.count; i++)
        if (path_eq(P.entries[i].path, rel)) return &P.entries[i];
    return NULL;
}

/* Reads and decodes an entry. Returns MemAlloc'd data with one extra 0 byte (for text). */
static unsigned char *read_entry(const Entry *e, int *size)
{
    FILE *f = fopen(P.file, "rb");
    if (!f) return NULL;
    unsigned char *buf = MemAlloc(e->stored + 1);
    bool ok = buf && fseek(f, (long)e->offset, SEEK_SET) == 0 && fread(buf, 1, e->stored, f) == e->stored;
    fclose(f);
    if (!ok) { MemFree(buf); return NULL; }
    scramble(buf, e->stored, P.salt, (uint64_t)(e - P.entries) + 1);
    if (!(e->flags & FLAG_DEFLATE)) { buf[e->stored] = 0; *size = (int)e->stored; return buf; }

    int n = 0;
    unsigned char *raw = DecompressData(buf, (int)e->stored, &n);
    MemFree(buf);
    if (!raw || (uint32_t)n != e->raw) { MemFree(raw); return NULL; }
    unsigned char *out = MemAlloc((unsigned)n + 1);   /* room for the text terminator */
    if (out) { memcpy(out, raw, (size_t)n); out[n] = 0; }
    MemFree(raw);
    *size = n;
    return out;
}

/* Plain disk read, for paths outside the pack (raylib would otherwise call us again). */
static unsigned char *read_disk(const char *path, int *size, bool text)
{
    FILE *f = fopen(path, "rb");
    if (!f) { TraceLog(LOG_WARNING, "FILEIO: [%s] Failed to open file", path); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *buf = n >= 0 ? MemAlloc((unsigned)n + 1) : NULL;
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { MemFree(buf); buf = NULL; }
    fclose(f);
    if (!buf) return NULL;
    buf[n] = 0;
    if (text) {   /* match LoadFileText: drop '\r' from Windows line endings */
        long w = 0;
        for (long r = 0; r < n; r++) if (buf[r] != '\r') buf[w++] = buf[r];
        buf[w] = 0;
        n = w;
    }
    *size = (int)n;
    return buf;
}

static unsigned char *load_data_cb(const char *fileName, int *dataSize)
{
    *dataSize = 0;
    const Entry *e = find(fileName);
    unsigned char *d = e ? read_entry(e, dataSize) : read_disk(fileName, dataSize, false);
    if (e && !d) TraceLog(LOG_WARNING, "PACK: couldn't read %s", fileName);
    return d;
}

static char *load_text_cb(const char *fileName)
{
    int n = 0;
    const Entry *e = find(fileName);
    if (!e) return (char *)read_disk(fileName, &n, true);
    unsigned char *d = read_entry(e, &n);
    if (!d) { TraceLog(LOG_WARNING, "PACK: couldn't read %s", fileName); return NULL; }
    int w = 0;   /* drop '\r' like LoadFileText */
    for (int r = 0; r < n; r++) if (d[r] != '\r') d[w++] = d[r];
    d[w] = 0;
    return (char *)d;
}

void pack_unmount(void)
{
    for (int i = 0; i < P.count; i++) free(P.entries[i].path);
    free(P.entries);
    memset(&P, 0, sizeof P);
    SetLoadFileDataCallback(NULL);
    SetLoadFileTextCallback(NULL);
}

bool pack_mount(const char *pakPath, const char *mountRoot)
{
    pack_unmount();
    FILE *f = fopen(pakPath, "rb");
    if (!f) return false;
    unsigned char h[HEADER_SIZE];
    unsigned char *index = NULL;
    bool ok = fread(h, 1, HEADER_SIZE, f) == HEADER_SIZE && !memcmp(h, PACK_MAGIC, 4) && get32(h + 4) == PACK_VERSION;
    uint32_t count = ok ? get32(h + 16) : 0, indexSize = ok ? get32(h + 20) : 0;
    ok = ok && count < 100000 && indexSize < (64u << 20);
    if (ok) {
        index = malloc(indexSize ? indexSize : 1);
        ok = index && fread(index, 1, indexSize, f) == indexSize;
    }
    fclose(f);
    if (!ok) { free(index); TraceLog(LOG_WARNING, "PACK: %s is not a valid game.pak", pakPath); return false; }

    P.salt = get64(h + 8);
    scramble(index, indexSize, P.salt, 0);
    P.entries = calloc(count ? count : 1, sizeof *P.entries);
    uint32_t pos = 0;
    for (uint32_t i = 0; i < count && ok; i++) {
        if (pos + 2 > indexSize) { ok = false; break; }
        uint32_t len = (uint32_t)index[pos] | ((uint32_t)index[pos + 1] << 8);
        pos += 2;
        if (len == 0 || len > MAX_PATH_LEN || pos + len + 13 > indexSize) { ok = false; break; }
        Entry *e = &P.entries[i];
        e->path = malloc(len + 1);
        memcpy(e->path, index + pos, len);
        e->path[len] = 0;
        pos += len;
        e->offset = get32(index + pos);
        e->stored = get32(index + pos + 4);
        e->raw = get32(index + pos + 8);
        e->flags = index[pos + 12];
        pos += 13;
        P.count = (int)i + 1;
    }
    free(index);
    if (!ok) { TraceLog(LOG_WARNING, "PACK: %s has a damaged index", pakPath); pack_unmount(); return false; }

    snprintf(P.file, sizeof P.file, "%s", pakPath);
    snprintf(P.root, sizeof P.root, "%s", mountRoot);
    P.rootLen = strlen(P.root);
    P.mounted = true;
    SetLoadFileDataCallback(load_data_cb);
    SetLoadFileTextCallback(load_text_cb);
    TraceLog(LOG_DEBUG, "PACK: mounted %s (%d files)", pakPath, P.count);
    return true;
}

bool pack_mounted(void) { return P.mounted; }

bool asset_exists(const char *path)
{
    return find(path) != NULL || FileExists(path);
}

/* ------------------------------------------------------------------ */
/* Writing                                                            */
/* ------------------------------------------------------------------ */

static void set_err(char *err, int size, const char *fmt, const char *a)
{
    if (err) snprintf(err, (size_t)size, fmt, a);
}

bool pack_write(const char *outPath, const char *srcRoot, const char *const *relPaths, int count,
                char *err, int errSize)
{
    uint64_t salt = ((uint64_t)time(NULL) << 32) ^ (uint64_t)clock() ^ (uint64_t)(uintptr_t)&salt;
    { uint64_t s = salt; salt = splitmix64(&s); }

    /* index size first, so data offsets are known */
    uint32_t indexSize = 0;
    for (int i = 0; i < count; i++) {
        size_t len = strlen(relPaths[i]);
        if (len == 0 || len > MAX_PATH_LEN) { set_err(err, errSize, "Path too long: %s", relPaths[i]); return false; }
        indexSize += 2 + (uint32_t)len + 13;
    }
    unsigned char *index = calloc(indexSize ? indexSize : 1, 1);
    FILE *f = fopen(outPath, "wb");
    if (!index || !f) { free(index); if (f) fclose(f); set_err(err, errSize, "Couldn't write %s", outPath); return false; }

    unsigned char h[HEADER_SIZE] = { 0 };
    memcpy(h, PACK_MAGIC, 4);
    put32(h + 4, PACK_VERSION);
    put64(h + 8, salt);
    put32(h + 16, (uint32_t)count);
    put32(h + 20, indexSize);
    bool ok = fwrite(h, 1, HEADER_SIZE, f) == HEADER_SIZE && fwrite(index, 1, indexSize, f) == indexSize;  /* placeholder */

    uint32_t offset = HEADER_SIZE + indexSize, pos = 0;
    for (int i = 0; i < count && ok; i++) {
        char src[1024];
        snprintf(src, sizeof src, "%s/%s", srcRoot, relPaths[i]);
        int rawSize = 0;
        unsigned char *raw = read_disk(src, &rawSize, false);
        if (!raw) { set_err(err, errSize, "Couldn't read %s", src); ok = false; break; }

        /* compress when it saves at least 5% (PNG/OGG/MP3 usually don't shrink) */
        unsigned char *stored = raw, *comp = NULL;
        int storedSize = rawSize, compSize = 0;
        unsigned char flags = 0;
        if (rawSize > 64) {
            comp = CompressData(raw, rawSize, &compSize);
            if (comp && compSize > 0 && compSize < rawSize - rawSize / 20) {
                stored = comp; storedSize = compSize; flags = FLAG_DEFLATE;
            }
        }
        scramble(stored, (uint32_t)storedSize, salt, (uint64_t)i + 1);
        ok = fwrite(stored, 1, (size_t)storedSize, f) == (size_t)storedSize;
        if (!ok) set_err(err, errSize, "Couldn't write %s", outPath);

        uint32_t len = (uint32_t)strlen(relPaths[i]);
        index[pos] = (unsigned char)len;
        index[pos + 1] = (unsigned char)(len >> 8);
        memcpy(index + pos + 2, relPaths[i], len);
        for (uint32_t k = 0; k < len; k++) if (index[pos + 2 + k] == '\\') index[pos + 2 + k] = '/';
        pos += 2 + len;
        put32(index + pos, offset);
        put32(index + pos + 4, (uint32_t)storedSize);
        put32(index + pos + 8, (uint32_t)rawSize);
        index[pos + 12] = flags;
        pos += 13;
        offset += (uint32_t)storedSize;
        MemFree(raw);
        MemFree(comp);
    }
    if (ok) {   /* now the real index */
        scramble(index, indexSize, salt, 0);
        ok = fseek(f, HEADER_SIZE, SEEK_SET) == 0 && fwrite(index, 1, indexSize, f) == indexSize;
        if (!ok) set_err(err, errSize, "Couldn't write %s", outPath);
    }
    free(index);
    if (fclose(f) != 0) ok = false;
    if (!ok) remove(outPath);
    return ok;
}
