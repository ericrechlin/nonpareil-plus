/* SPDX-License-Identifier: GPL-2.0-or-later
 * Portable Win32 presentation policy: menu labels,
 * the Tools windows' common frame. No Windows API here, so host tests
 * (tests/win32_ux_policy.c) check exactly what the frontend shows.
 */
#ifndef NP_WIN32_UX_H
#define NP_WIN32_UX_H
#include "app.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
/* A periodic save waits for the active gesture to finish, but not for ever (np_state_save_free). */
static inline bool np_win32_periodic_autosave_ready(np_app *app, bool clipboard_busy, uint64_t now) {
  return app && !clipboard_busy && np_state_save_free(app, now);
}

/* Edit menu. A shortcut is shown only in the right-hand column
   (after the tab), never inside the label. NULL label = separator.
   The command ids are the frontend's; the table fixes text and order. */
typedef struct { int command; const char *label; } np_ux_menu_item;
enum { NP_UX_EDIT_PAUSE, NP_UX_EDIT_RESET, NP_UX_EDIT_COPY_VALUE, NP_UX_EDIT_COPY_TEXT,
       NP_UX_EDIT_COPY_IMAGE, NP_UX_EDIT_PASTE, NP_UX_EDIT_FACTORY_RESET, NP_UX_EDIT_SEPARATOR = -1 };
static const np_ux_menu_item np_ux_edit_menu[] = {
  {NP_UX_EDIT_PAUSE, "&Pause"},
  {NP_UX_EDIT_RESET, "&Reset..."},
  {NP_UX_EDIT_FACTORY_RESET, "&Factory Reset..."},
  {NP_UX_EDIT_SEPARATOR, NULL},
  {NP_UX_EDIT_COPY_VALUE, "Copy Display as &Value\tCtrl+C"},
  {NP_UX_EDIT_COPY_TEXT, "Copy Display as &Text (visible digits)\tCtrl+Shift+C"},
  {NP_UX_EDIT_COPY_IMAGE, "Copy Display as &Image (rendered calculator)\tCtrl+Alt+C"},
  {NP_UX_EDIT_SEPARATOR, NULL},
  {NP_UX_EDIT_PASTE, "Paste as entry into &X\tCtrl+V"},
};
enum { NP_UX_EDIT_COUNT = sizeof np_ux_edit_menu / sizeof np_ux_edit_menu[0] };

/* 5: Variant moved from File to View — an appearance choice,
   beside Back Faceplate and Overlay (which joins while an HP-41 is open).
   The table fixes the View menu's text and order; two entries are popups
   built by the frontend (Emulation speed, Variant), one a separator, and the
   rest map to the frontend's command ids. */
enum { NP_UX_VIEW_ROTATE, NP_UX_VIEW_LOCK, NP_UX_VIEW_PROPORTIONS,
       NP_UX_VIEW_MAGNIFY, NP_UX_VIEW_COMPACT,
       NP_UX_VIEW_BACK,
       NP_UX_VIEW_COMMANDS,
       NP_UX_VIEW_SEPARATOR = -1, NP_UX_VIEW_POPUP_SPEED = -2,
       NP_UX_VIEW_POPUP_VARIANT = -3,
       NP_UX_VIEW_POPUP_ZOOM = -4 /* np_ux_zoom_menu */ };
static const np_ux_menu_item np_ux_view_menu[] = {
  {NP_UX_VIEW_POPUP_SPEED, "Emulation speed (hold F12 for 16x)"},
  {NP_UX_VIEW_SEPARATOR, NULL},
  {NP_UX_VIEW_ROTATE, "&Rotate Orientation"},
  {NP_UX_VIEW_LOCK, "&Lock Orientation"},
  {NP_UX_VIEW_PROPORTIONS, "&Keep Proportions (adaptive faces; hold Ctrl to switch)"},
  {NP_UX_VIEW_MAGNIFY, "&Magnify Display"},
  {NP_UX_VIEW_COMPACT, "&Compact Mode"},
  {NP_UX_VIEW_SEPARATOR, NULL},
  {NP_UX_VIEW_POPUP_ZOOM, "&Zoom"},
  {NP_UX_VIEW_SEPARATOR, NULL},
  {NP_UX_VIEW_BACK, "&Back Label"},
  {NP_UX_VIEW_POPUP_VARIANT, "Varia&nt"},
};
enum { NP_UX_VIEW_ITEMS = sizeof np_ux_view_menu / sizeof np_ux_view_menu[0] };
/* View > Zoom: Zoom In, Zoom Out and Default Zoom
   (the size it opens at), a separator, then the sizes, from
   np_zoom_step_list (aspect_sizing.h): 0.5x, 0.75x, 1x and
   every 0.5x up to the largest the monitor holds (at least 3x), multiples
   of 1x, 600 px on the long edge at 100%, labelled "%gx". A size whose window would not fit the monitor's work
   area is grayed, and so are Zoom In and Zoom Out with no such size left.
   The shortcuts are a browser's. */
enum { NP_UX_ZOOM_IN, NP_UX_ZOOM_OUT, NP_UX_ZOOM_DEFAULT, NP_UX_ZOOM_COMMANDS,
       NP_UX_ZOOM_SEPARATOR = -1, NP_UX_ZOOM_SIZES = -2 /* np_zoom_step_list */ };
static const np_ux_menu_item np_ux_zoom_menu[] = {
  {NP_UX_ZOOM_IN, "Zoom &In\tCtrl+="},
  {NP_UX_ZOOM_OUT, "Zoom &Out\tCtrl+-"},
  {NP_UX_ZOOM_DEFAULT, "&Default Zoom\tCtrl+0"},
  {NP_UX_ZOOM_SEPARATOR, NULL},
  {NP_UX_ZOOM_SIZES, NULL},
};
enum { NP_UX_ZOOM_MENU_ITEMS = sizeof np_ux_zoom_menu / sizeof np_ux_zoom_menu[0] };

/* 5: the chosen emulation speed is remembered per model
   (registry on Windows, preferences on Android, local storage on the web);
   a model with no saved speed runs at the default, 1x (normal). 0 is
   Maximum: no emulated-frequency cap. The labels are the menu's words. */
static const double np_ux_speed_values[] = {0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 0.0};
static const char *const np_ux_speed_labels[] = {
  "0.25x", "0.5x", "1x (normal)", "2x", "4x", "8x", "Maximum (as fast as possible)"
};
enum { NP_UX_SPEED_COUNT = 7, NP_UX_SPEED_DEFAULT = 2 };
/* Index of a speed in the set, or -1 when it is not offered. */
static inline int np_ux_speed_index(double ratio) {
  for (int i = 0; i < NP_UX_SPEED_COUNT; i++)
    if (ratio == np_ux_speed_values[i]) return i;
  return -1;
}
/* A saved speed's text form; an unoffered ratio is the default's. */
static inline const char *np_ux_speed_text(double ratio) {
  static const char *const texts[] = {"0.25", "0.5", "1", "2", "4", "8", "0"};
  int i = np_ux_speed_index(ratio);
  return texts[i >= 0 ? i : NP_UX_SPEED_DEFAULT];
}
/* A saved value, or the default when the text is absent, malformed, or no
   longer offered (a stale entry from an older release never overrides the
   default). */
static inline double np_ux_speed_parse(const char *text) {
  char *end = NULL;
  double value = text ? strtod(text, &end) : 0.0;
  if (!text || !*text || *end) return np_ux_speed_values[NP_UX_SPEED_DEFAULT];
  int i = np_ux_speed_index(value);
  return i >= 0 ? value : np_ux_speed_values[NP_UX_SPEED_DEFAULT];
}

/* Every Tools window has the same frame: a tool-window caption with
   only a close button (no system-menu icon, no minimize or maximize),
   resizable when its content is a listing. Titles use the menu's words. */
typedef enum { NP_UX_TOOL_FIXED, NP_UX_TOOL_SIZABLE } np_ux_tool_frame;
typedef struct { const char *menu, *title; np_ux_tool_frame frame; } np_ux_tool;
enum {
  NP_UX_REGISTERS, NP_UX_TRACE, NP_UX_BREAKPOINTS, NP_UX_DISASSEMBLY, NP_UX_EDIT_REGISTER,
  NP_UX_HPIL, NP_UX_INFRARED, NP_UX_MODULES, NP_UX_ROM_PAGES, NP_UX_MODULE_INFO,
  NP_UX_MEMORY_EDITOR, NP_UX_THERMAL_UDP, NP_UX_PILBOX_SERIAL, NP_UX_THERMAL_SERIAL,
  NP_UX_CARD_LIBRARY, NP_UX_PAPER, NP_UX_PROGRAM_LIBRARY,
  NP_UX_PROGRAM_MEMORY, NP_UX_STACK, NP_UX_NUT_RAM, NP_UX_HP75_MODULES, NP_UX_HP75_HPIL, NP_UX_WAND, NP_UX_TOOL_COUNT
};
static const np_ux_tool np_ux_tools[NP_UX_TOOL_COUNT] = {
  [NP_UX_REGISTERS] = {"Internal &Registers...", "Internal Registers", NP_UX_TOOL_SIZABLE},
  [NP_UX_TRACE] = {"&Instruction Trace...", "Instruction Trace", NP_UX_TOOL_FIXED},
  [NP_UX_BREAKPOINTS] = {"&Breakpoints...", "Breakpoints", NP_UX_TOOL_FIXED},
  [NP_UX_DISASSEMBLY] = {"&Disassembly Listing", "Disassembly Listing", NP_UX_TOOL_SIZABLE},
  [NP_UX_EDIT_REGISTER] = {"&Edit Register...", "Edit Register", NP_UX_TOOL_FIXED},
  [NP_UX_HPIL] = {"Virtual HP-IL...", "Virtual HP-IL", NP_UX_TOOL_FIXED},
  [NP_UX_INFRARED] = {"Infrared Printer UDP...", "Infrared Printer UDP", NP_UX_TOOL_FIXED},
  [NP_UX_WAND] = {"82153A Barcode Wand...", "82153A Barcode Wand", NP_UX_TOOL_SIZABLE},
  [NP_UX_MODULES] = {"HP-41 Modules...", "HP-41 Modules", NP_UX_TOOL_FIXED},
  [NP_UX_ROM_PAGES] = {"HP-41 ROM Page View...", "HP-41 ROM Page View", NP_UX_TOOL_SIZABLE},
  [NP_UX_MODULE_INFO] = {"HP-41 Module Information...", "HP-41 Module Information", NP_UX_TOOL_SIZABLE},
  [NP_UX_MEMORY_EDITOR] = {"HP-41 Memory Editor...", "HP-41 Memory Editor", NP_UX_TOOL_FIXED},
  [NP_UX_THERMAL_UDP] = {"82143A Printer UDP...", "82143A Printer UDP", NP_UX_TOOL_FIXED},
  [NP_UX_PILBOX_SERIAL] = {"PIL-Box Serial Connection...", "PIL-Box Serial Connection", NP_UX_TOOL_FIXED},
  [NP_UX_THERMAL_SERIAL] = {"82143A Serial Connection...", "82143A Serial Connection", NP_UX_TOOL_FIXED},
  [NP_UX_CARD_LIBRARY] = {"&Card Library...", "Card Library", NP_UX_TOOL_SIZABLE},
  [NP_UX_PAPER] = {"Printer Paper", "Printer Paper", NP_UX_TOOL_SIZABLE},
  [NP_UX_PROGRAM_LIBRARY] = {"Program &Library...", "Program Library", NP_UX_TOOL_SIZABLE},
  /* The friendly program-memory viewer/editor. */
  [NP_UX_STACK] = {"&Stack and Registers...", "Stack and Registers", NP_UX_TOOL_SIZABLE},
  [NP_UX_PROGRAM_MEMORY] = {"Program &Memory...", "Program Memory", NP_UX_TOOL_SIZABLE},
  /* The HP-41 and Voyager RAM tree. */
  [NP_UX_NUT_RAM] = {"&Nut RAM Editor...", "Nut RAM Editor", NP_UX_TOOL_SIZABLE},
  /* The HP-75C's front-port ROM modules. */
  [NP_UX_HP75_MODULES] = {"HP-75 Modules...", "HP-75 Modules", NP_UX_TOOL_FIXED},
  /* The HP-75C's HP-IL drives, printer and DOSLINK. */
  [NP_UX_HP75_HPIL] = {"HP-75 HP-IL Devices...", "HP-75 HP-IL Devices", NP_UX_TOOL_FIXED},
};
/* Window styles as plain numbers (winuser.h values) so the host test checks
   the same bits the frontend passes to CreateWindowEx. */
enum { NP_UX_WS_CAPTION = 0x00C00000, NP_UX_WS_SYSMENU = 0x00080000,
       NP_UX_WS_THICKFRAME = 0x00040000, NP_UX_WS_MINIMIZEBOX = 0x00020000,
       NP_UX_WS_MAXIMIZEBOX = 0x00010000, NP_UX_WS_EX_TOOLWINDOW = 0x00000080 };
static inline unsigned long np_ux_tool_style(np_ux_tool_frame frame) {
  return NP_UX_WS_CAPTION | NP_UX_WS_SYSMENU | (frame == NP_UX_TOOL_SIZABLE ? NP_UX_WS_THICKFRAME : 0);
}
static inline unsigned long np_ux_tool_ex_style(void) { return NP_UX_WS_EX_TOOLWINDOW; }
#endif
