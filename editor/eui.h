/* eui: a small immediate-mode UI toolkit for the editor.
 *
 * Call ui_begin() / ui_end() once per frame around all widget calls. Widgets draw
 * immediately and return true when the user changed something. Dropdown popups are
 * drawn in ui_end() so they appear above everything else.
 *
 * Modal layering: draw the background with ui_set_input(false), then the modal
 * with ui_set_input(true). */
#ifndef EUI_H
#define EUI_H

#include "raylib.h"

#include <stdbool.h>

#define UI_FONT_SIZE 15
#define UI_MONO_SIZE 14
#define UI_ROW 24      /* standard widget height */
#define UI_PAD 8

typedef struct {
    Color bg, panel, panel2, border, field, text, dim, accent, hover, sel, danger, ok, warn;
} Theme;

extern const Theme theme;
extern Font uiFont, monoFont;

void ui_init(void);
void ui_shutdown(void);
void ui_begin(void);
void ui_end(void);

/* --- input helpers --- */
void ui_set_input(bool enabled);
bool ui_input_enabled(void);
bool ui_hover(Rectangle r);         /* mouse over r and input not blocked */
bool ui_pressed(Rectangle r);       /* left button went down over r */
bool ui_clicked(Rectangle r);       /* left button released over r after pressing it there */
bool ui_double_clicked(Rectangle r);
bool ui_cmd_down(void);             /* Cmd on macOS, Ctrl elsewhere */
bool ui_text_focused(void);         /* a text field / editor has keyboard focus */
void ui_unfocus(void);
void ui_take_focus(const void *id); /* used by custom widgets (text editor) */
bool ui_has_focus(const void *id);
void ui_request_ibeam(void);        /* show the text cursor this frame */

/* --- text --- */
void ui_text(const char *s, float x, float y, Color c);
void ui_text_mono(const char *s, float x, float y, Color c);
float ui_text_width(const char *s);
float ui_mono_width(const char *s);
float ui_mono_char_width(void);
/* Draws text vertically centered in r; align 0=left 1=center 2=right; clipped to r. */
void ui_label(Rectangle r, const char *s, Color c, int align);
void ui_heading(Rectangle r, const char *s);

/* --- containers --- */
void ui_panel(Rectangle r);
void ui_panel_alt(Rectangle r);
/* Draws a titled panel and returns the content area below the title bar. */
Rectangle ui_window(Rectangle r, const char *title);
void ui_tooltip(Rectangle r, const char *text);

/* --- widgets --- */
bool ui_button(Rectangle r, const char *label);
bool ui_button_ex(Rectangle r, const char *label, bool active, bool enabled);
bool ui_checkbox(Rectangle r, const char *label, bool *value);
bool ui_textfield(Rectangle r, char *buf, int size);
bool ui_intfield(Rectangle r, int *value, int lo, int hi);
bool ui_floatfield(Rectangle r, float *value, float lo, float hi, float step);
bool ui_dropdown(Rectangle r, const char *const *items, int count, int *selected);
/* Scrollable list. Returns true when the selection changed. *activated (optional) is set on double-click. */
bool ui_list(Rectangle r, const char *const *items, int count, int *selected, float *scroll, bool *activated);
/* Mouse-wheel scrolling helper for custom scroll areas; returns the clamped scroll. */
float ui_scroll(Rectangle r, float *scroll, float contentHeight);

/* Context menu (e.g. right-click). Items labelled "-" are separators. The menu is drawn in
 * ui_end(); ui_menu_take(id) returns the chosen index once (or -1). */
void ui_menu_open(int id, Vector2 at, const char *const *items, const bool *enabled, int count);
int ui_menu_take(int id);
bool ui_menu_is_open(void);

/* Status line at the bottom of the window (fades after a few seconds). */
void ui_status(const char *fmt, ...);
const char *ui_status_text(float *alpha);

#endif
