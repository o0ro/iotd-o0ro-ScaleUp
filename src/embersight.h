/* embersight.h - EmberSight: shared overlay for mods of "The I of the Dragon" (embersight.dll).
 *
 * EmberSight draws panels for any mod in one common look (frame, header with title and
 * version, DE/EN and ZOOM buttons, tabs, footer, tooltips, mouse cursor). Panels can be
 * dragged by their header; positions are stored in embersight-mod\embersight.ini [Panels].
 * Language, zoom, UI scale and mouse speed are shared by all panels ([Overlay]).
 *
 * Loading: the Mod Patcher renames the EXE import "DINPUT8.dll" to "embersight"; embersight.dll
 * forwards DirectInput8Create to the real dinput8.dll. Without the DLL the mods run without panels.
 *
 * Usage (from a thread or a hook that runs after process start; embersight.dll is an EXE import):
 *     HMODULE m = GetModuleHandleA("embersight.dll");
 *     ES_REGISTER reg = m ? (ES_REGISTER)GetProcAddress(m, "ES_Register") : 0;
 *     if (reg) reg(&my_panel);              // my_panel must stay valid (static)
 *
 * The hub: Insert ([Overlay] HubKey) opens EmberSight - dimmed screen, start bar at the top with one button
 * per ESF_HUB panel, the opened panels as windows. While it is open the game is frozen (not in a
 * network game) and the HUD is hidden - EmberSight does both itself. Mods should not open
 * their own menus with their own keys while EmberSight is loaded.
 *
 * The draw callback runs once per frame on the render thread. It draws the content and returns
 * ESP_SHOW (plus ESP_MOUSE while it wants the mouse: game mouse blocked, cursor shown), or 0 to
 * hide the panel this frame. Two ways to fill a panel, freely mixed:
 *   rows    - line/button/toggle/slider/gap/section/tabs: laid out top to bottom at ui->y
 *   free    - rect/text/hit/button_at/toggle_at/slider_at at coordinates in UI space
 *             (content area: x .. x+w, starting at ui->top; ui->y is the layout cursor and may be
 *             set by the caller). Coordinates are UI pixels; the zoom is applied by EmberSight.
 * The panel grows to fit what was drawn (width only for panels with width 0).
 *
 * Compatibility: both structs start with their size; EmberSight only reads the panel fields the
 * caller's size covers, callers only use ES_UI fields that ui->size covers. New fields are only
 * appended. ES_PANEL/ES_UI start with the layout of DG_PANEL/DG_UI of dragon_gfx 1.01
 * (dg_overlay.h), so DG_Register panels keep working.
 * Font: A-Z 0-9 and . : - / % ( ) = < > , + * ! ? ' _ (lower case is drawn as upper case).
 */
#ifndef EMBERSIGHT_H
#define EMBERSIGHT_H

#define ES_API 1

#define ESP_SHOW  1   /* draw the panel this frame */
#define ESP_MOUSE 2   /* panel wants the overlay mouse */
#define ESP_SOLO  4   /* EmberSight 0.06, hub window: while it returns this, only this window is drawn (no dimming,
                         no start bar, other hub windows hidden); HUD hiding and pause stay */

/* ES_PANEL.flags */
#define ESF_CLOSE 1   /* X button in the header while the panel has the mouse (ui->close) */
#define ESF_LANG  2   /* DE/EN button in the header (shared language) */
#define ESF_ZOOM  4   /* ZOOM - nn% + in the header (shared zoom) */
#define ESF_HUB   8   /* window of the EmberSight hub: button in the start bar, drawn only while the hub is open
                         and the user opened it (X closes it); ESF_LANG/ESF_ZOOM are in the start bar instead */
#define ESF_CHILD 16  /* with ESF_HUB: no start bar button; drawn while the hub is open, the callback decides */

/* ES_Render flags (for a host that draws its own overlay, i.e. dragon_gfx) */
#define ESR_INSCENE 1 /* called between BeginScene/EndScene with overlay states set */
#define ESR_SKIP    2 /* host is active but nothing must be drawn this frame (screenshots) */

typedef struct ES_UI ES_UI;
struct ES_UI {
    int size;          /* sizeof(ES_UI) known to EmberSight */
    int api;           /* ES_API of EmberSight */
    int en;            /* 1 = English UI language */
    int mouse;         /* 1 = overlay mouse active this frame */
    int close;         /* 1 = header X clicked this frame */
    /* rows, top to bottom; argb 0 = default colour (dragon_gfx 1.01 compatible part) */
    void (__stdcall *line)(ES_UI *ui, const char *text, unsigned argb);
    int  (__stdcall *button)(ES_UI *ui, const char *label);             /* 1 = clicked */
    int  (__stdcall *toggle)(ES_UI *ui, const char *label, int on);     /* returns the new state */
    int  (__stdcall *slider)(ES_UI *ui, const char *label, int step, int nsteps); /* returns new step */
    void (__stdcall *gap)(ES_UI *ui);                                   /* small vertical space */
    /* ---- EmberSight api 1 ---- */
    int s;             /* pixel unit: glyph 5x7 in a 6s x 7s cell, row height 10s */
    int x, w;          /* content area: left edge and width */
    int top;           /* content area: top (below the header) */
    int y;             /* layout cursor for rows (read/write) */
    int mx, my;        /* mouse in UI space (-32768 if this panel does not have the mouse) */
    int btn, click;    /* left button held / pressed this frame (0 without mouse focus) */
    int wheel;         /* wheel notches this frame (+ = up) */
    int drag;          /* drag id of this panel (read/write, 0 = none); cleared after the button is released */
    void (__stdcall *rect)(ES_UI *ui, int x, int y, int w, int h, unsigned argb);
    void (__stdcall *text)(ES_UI *ui, int x, int y, const char *t, unsigned argb);
    int  (__stdcall *hit)(ES_UI *ui, int x, int y, int w, int h);       /* mouse over the area */
    int  (__stdcall *button_at)(ES_UI *ui, int x, int y, int w, int h, const char *label, int enabled);
    int  (__stdcall *toggle_at)(ES_UI *ui, int x, int y, int w, const char *label, int on); /* row 11s high, switch right */
    int  (__stdcall *slider_at)(ES_UI *ui, int id, int x, int y, int w, int nsteps, int cur); /* id != 0, unique in the panel */
    void (__stdcall *section)(ES_UI *ui, const char *title);            /* row: title + line */
    int  (__stdcall *tabs)(ES_UI *ui, const char *const *names, const char *const *tips, int n, int cur); /* row(s): returns new cur */
    int  (__stdcall *hbutton)(ES_UI *ui, const char *label, int lit);   /* extra header button (left of DE/EN), 1 = clicked */
    void (__stdcall *footer)(ES_UI *ui, const char *text, unsigned argb); /* footer line at the bottom */
    void (__stdcall *tooltip)(ES_UI *ui, const char *text);             /* help box below the panel this frame */
};

typedef struct ES_PANEL {
    int size;              /* sizeof(ES_PANEL) */
    const char *id;        /* unique, letters/digits, used as INI key */
    const char *title;     /* header, e.g. "NETWING" */
    const char *version;   /* e.g. "0.12" (shown as V0.12), may be 0 */
    int (__stdcall *draw)(ES_UI *ui, void *user);   /* returns ESP_* flags */
    void *user;
    /* ---- EmberSight api 1 ---- */
    int flags;             /* ESF_* */
    int width;             /* content width in glyph cells (6s), 0 = fit content */
    int height;            /* minimal content height in rows (10s), 0 = fit content */
    int ax, ay;            /* default position: 0 = left/top, 500 = centre, 1000 = right/bottom */
} ES_PANEL;

/* embersight.dll exports */
typedef struct ES_STATE {
    int size;              /* sizeof(ES_STATE), set by the caller */
    int api, en;
    int mouse;             /* overlay mouse active */
    int mx, my, btn;       /* cursor in render pixels (not zoomed) */
    int rw, rh;            /* size of the last render pass */
    void *mousedev;        /* EmberSight's own DirectInput mouse device (exclude it from mouse blocking) */
    int over;              /* cursor is over a panel */
    int hub;               /* EmberSight hub is open */
    int hudoff;            /* EmberSight hides the game HUD (hub open; information only) */
    int frozen;            /* EmberSight pauses the game (hub open; information only) */
    int hubmode;           /* EmberSight 0.07: 1 = hub mode (Insert opens the hub), 0 = single mode: mods open
                              their ESF_HUB windows with their own keys through ES_Show */
} ES_STATE;
typedef int  (__stdcall *ES_REGISTER)(const ES_PANEL *panel);   /* returns ES_API or 0; same id replaces */
typedef int  (__stdcall *ES_GETSTATE)(ES_STATE *st);            /* returns ES_API */
typedef void (__stdcall *ES_RENDER)(void *d3ddev8, int w, int h, int flags);
/* EmberSight 0.05 (optional exports, look them up with GetProcAddress):
 *   ES_DrawPass(1) .. ES_DrawPass(0) around a mod's own screen displays: never hidden as game HUD while the hub is open.
 *   ES_KeepHud() every frame: the game HUD stays visible although the hub is open (e.g. preview of minimap settings).
 *   ES_Show(id, show) (1.6): open (1), close (0) or toggle (-1) the ESF_HUB window with this id; returns the new state
 *   (or -1 for an unknown id). In single mode ([Overlay] Mode=0) open windows are drawn without the hub. */
typedef int  (__stdcall *ES_SHOW)(const char *id, int show);
typedef void (__stdcall *ES_DRAWPASS)(int on);
typedef void (__stdcall *ES_KEEPHUD)(void);

#endif
