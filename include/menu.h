#ifndef MENU_H
#define MENU_H

#include "engine.h"
#include "items.h"
#include "save.h"
#include "state.h"
#include "status.h"
#include "quests.h"
#include "ui.h"

#define MAX_OPTIONS 6
#define OPTION_LEN  48

typedef struct {
    bool active;
    char labels[MAX_OPTIONS][OPTION_LEN];
    int count;
    int cursor;
    int result;     /* chosen index, valid once active becomes false */
    int cancelIndex; /* option picked by X/Esc, or -1 if cancelling isn't allowed */
    float time;
} ChoiceMenu;

void choice_open(ChoiceMenu *m, const char labels[][OPTION_LEN], int count, int cancelIndex);
void choice_update(ChoiceMenu *m, float dt);
/* Drawn above the dialogue box on the right, or centered when no message is showing. */
void choice_draw(const ChoiceMenu *m, bool withDialogue);

typedef struct {
    bool open;
    int cursor;
    int scroll;
    float time;
    char toast[64];   /* short message in the description box, e.g. "Can't use that." */
    float toastTimer;
} InventoryMenu;

void inventory_menu_open(InventoryMenu *m);
/* Returns the inventory index the player chose to use, or -1. */
int inventory_menu_update(InventoryMenu *m, const Inventory *inv, float dt);
void inventory_menu_toast(InventoryMenu *m, const char *text);
void inventory_menu_draw(const InventoryMenu *m, const Inventory *inv, const ItemDb *db, int gold);

/* Notification popups (`notify` command): slide in at the top-right, fade after a few seconds. */
#define MAX_NOTES 5
typedef struct {
    char lines[2][UI_LINE_LEN];
    int lineCount;
    float age;
} Note;

typedef struct {
    Note notes[MAX_NOTES];
    int count;
} Notifications;

void notify_push(Notifications *n, const char *text);
void notify_update(Notifications *n, float dt);
void notify_draw(const Notifications *n, float top);  /* top: y of the first popup */

/* Status screen (Pause > Status): one page at a time, left/right to switch. */
typedef struct {
    const StatusDb *db;
    const Flags *flags;
    const Vars *vars;
    const Inventory *inv;
} StatusView;

typedef struct {
    bool open;
    int page;       /* index into db->pages */
    int scroll;     /* first visible row */
    float time;
} StatusMenu;

bool status_page_visible(const StatusView *v, int page);
/* Opens on the first visible page; returns false (stays closed) if no page is visible. */
bool status_menu_open(StatusMenu *m, const StatusView *v);
void status_menu_update(StatusMenu *m, const StatusView *v, float dt);
void status_menu_draw(const StatusMenu *m, const StatusView *v);
/* Meters marked `hud`, drawn in the top-left corner during play. */
void status_hud_draw(const StatusView *v);

/* Quest journal (Pause > Journal): Active / Completed tabs, list + details. */
typedef struct {
    bool open;
    bool completedTab;
    int cursor;     /* index into the visible list */
    int scroll;
    float time;
} JournalMenu;

void journal_open(JournalMenu *m);
void journal_update(JournalMenu *m, const QuestDb *db, const Vars *vars, float dt);
void journal_draw(const JournalMenu *m, const QuestDb *db, const Vars *vars);

/* Options: music and sound volume. */
typedef struct {
    bool open;
    int row;
} OptionsMenu;

void options_open(OptionsMenu *m);
bool options_update(OptionsMenu *m, float *musicVol, float *sfxVol);
void options_draw(const OptionsMenu *m, float musicVol, float sfxVol);

/* Pause menu (Esc): Items / Status / Save / Load / Title / Quit, with a slot picker for save & load. */
typedef enum { PAUSE_CLOSED, PAUSE_MAIN, PAUSE_SAVE, PAUSE_LOAD } PauseScreen;
typedef enum { PAUSE_NONE, PAUSE_ITEMS, PAUSE_STATUS, PAUSE_JOURNAL, PAUSE_OPTIONS, PAUSE_DO_SAVE, PAUSE_DO_LOAD, PAUSE_TITLE, PAUSE_QUIT } PauseAction;

typedef struct {
    PauseScreen screen;
    int cursor;     /* main list */
    int slot;       /* slot picker */
    SaveInfo slots[SAVE_SLOTS];
    char toast[64];
    float toastTimer;
    float time;
} PauseMenu;

void pause_open(PauseMenu *m);
void pause_refresh_slots(PauseMenu *m);
void pause_toast(PauseMenu *m, const char *text);
/* Returns what the player picked; *slot is set for save/load. */
PauseAction pause_update(PauseMenu *m, float dt, int *slot);
void pause_draw(const PauseMenu *m, int gold, float playTime);

/* Title screen: Continue / New Game / Load / Quit. */
typedef enum { TITLE_NONE, TITLE_NEW, TITLE_LOAD, TITLE_QUIT } TitleAction;
typedef enum { TITLE_SCREEN_MAIN, TITLE_SCREEN_LOAD } TitleScreenKind;

typedef struct {
    TitleScreenKind screen;
    int cursor;
    int slot;
    SaveInfo slots[SAVE_SLOTS];
    int latest;     /* most recent save slot, -1 if none */
    char toast[64];
    float toastTimer;
    float time;
} TitleMenu;

void title_menu_open(TitleMenu *m);
void title_menu_toast(TitleMenu *m, const char *text);
/* TITLE_LOAD sets *slot (Continue = the latest slot). */
TitleAction title_menu_update(TitleMenu *m, float dt, int *slot);
void title_menu_draw(const TitleMenu *m, const char *title, const char *subtitle);

#endif
