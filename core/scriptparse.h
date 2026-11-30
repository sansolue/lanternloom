#ifndef SCRIPTPARSE_H
#define SCRIPTPARSE_H

#include "script.h"

/* Shared parser for script commands (used by map events and item `use` blocks). */

typedef struct {
    const char *file;  /* for messages, e.g. "village" or "items" */
    int lineNo;
} ParseCtx;

#define PARSE_WARN(ctx, ...) do { \
    char _msg[256]; snprintf(_msg, sizeof _msg, __VA_ARGS__); \
    TraceLog(LOG_WARNING, "%s:%d: %s", (ctx)->file, (ctx)->lineNo, _msg); \
} while (0)

typedef enum { BLOCK_IF, BLOCK_CHOICE } BlockKind;

/* Open if/choice blocks while parsing, for resolving jumps. */
typedef struct {
    BlockKind kind[16];
    int index[16];  /* command index of the if/else or choice */
    int depth;
} BlockStack;

/* Parses one command line (keyword + rest) into e->cmds.
 * Returns false if `kw` isn't a script command, so callers can handle their own keywords. */
bool script_parse_command(Event *e, BlockStack *blocks, ParseCtx *ctx, const char *kw, char *rest);
/* Appends a blank command (NULL if the event is full). */
Command *script_add_command(Event *e, ParseCtx *ctx, CommandType type);
/* Warns about unclosed if/choice blocks. */
void script_parse_finish(const Event *e, const BlockStack *blocks, ParseCtx *ctx);
/* Parses a condition, reporting errors; sets *ok on success. */
void script_parse_condition(Condition *out, bool *ok, ParseCtx *ctx, const char *text);

#endif
