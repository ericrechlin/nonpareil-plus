/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-41 Modules window. Included by win32.c
 * after its helpers; UI thread only. The rules live in hp41_ports.c.
 *
 * Four port group boxes arranged as on the calculator (HP-41C Owner's
 * Handbook p. 5a: ports 1 and 2 above 3 and 4), each with the module's name
 * or Empty, a drop-down that is blank until a module is picked and lists
 * "Browse Modules...", which opens the HP-41 Modules Browser
 * (win32_module_browser.h), HP's bundled modules valid for that port and
 * model, the third-party module in the port, the ten third-party modules
 * used most recently and "From file...";
 * Load/Replace, Remove and Move to port. From file... takes a .ROM image too,
 * converted to a module file first (modules_rom). Below them the
 * 82104A Card Reader section: Read Card / Write Card for program cards.
 * The drop-down used to show its first module,
 * which read as the one plugged into the port. The
 * lists are filled when a drop-down opens, not with the window.
 */
#include "hp41_ports.h"
#include "hp41_power.h"
#include "hp41_card.h"
#include "hp41_rom.h"
enum { MW_BROWSE = -3,     /* "Browse Modules...": opens the browser */
       MW_IN_PORT = -4,    /* the module in the port, from a file that is not bundled */
       MW_OPEN_BROWSER = WM_APP + 57,  /* posted when port wParam's list closed: Browse Modules... opens the browser */
       MW_LABEL = 200, MW_CHOICE = 210, MW_LOAD = 220, MW_REMOVE = 230, MW_TARGET = 240,
       MW_MOVE = 250, MW_CARD_GROUP = 300, MW_CARD_READ = 301, MW_CARD_WRITE = 302,
       MW_CARD_TEXT = 303, MW_DATA_READ = 304, MW_DATA_WRITE = 305, MW_STATUS = 310, MW_CLOSE = 311 };
static const char modules_card_text[] =
  "Read Card and Write Card handle HP-41 RAW program dumps. Reading a program card replaces the last program "
  "if it has no END. Press GTO . . first to keep it. Use Card Library for HP-67/97 program cards. For WDTA, record one blank track at each prompt.";
static const char modules_no_card_text[] =
  "Tools > Read Card and Write Card need no module. Plug the 82104A Card Reader into port 4 to use its own functions and to "
  "load and translate HP-67/97 programs.";
static void modules_path(const np_standard_module *m, char *out, size_t size) {
  snprintf(out, size, "%s/../modules/%s", calculators_root, m->file);
  if(!np_known_file(out))snprintf(out,size,"%s/modules/%s",calculators_root,m->file);
}
static void modules_status(HWND w, const char *text) { SetDlgItemTextA(w, MW_STATUS, text); }
/* The entries every port's drop-down always has: "Browse Modules..." first,
   "From file..." last. Nothing is picked, so the closed drop-down is blank:
   it used to rest on a "Choose..." entry, which did nothing when picked.
   */
static void modules_fixed(HWND choice) {
  SendMessageA(choice, CB_INSERTSTRING, 0, (LPARAM)"Browse Modules...");
  SendMessageA(choice, CB_SETITEMDATA, 0, (LPARAM)MW_BROWSE);
  LRESULT file = SendMessageA(choice, CB_ADDSTRING, 0, (LPARAM)"From file...");
  SendMessageA(choice, CB_SETITEMDATA, (WPARAM)file, (LPARAM)-1);
  SendMessageA(choice, CB_SETCURSEL, (WPARAM)-1, 0);
}
#include "win32_module_browser.h"
/* What port p's drop-down offers between them (np_module_menu):
   HP's bundled modules that port takes now, the one already in
   the port left out; the third-party module in the port; the recent
   third-party modules the port takes; and a module just picked in the
   browser even when the port does not take it, so Load can say why. A
   conflicting peripheral is kept so Load can explain the conflict. Filled
   when the list opens (CBN_DROPDOWN) and again each time it opens, as the
   configuration may have changed. Before, every refresh read all 63 headers
   for each of the four ports, twice each time the window opened, and the
   window took about a second on Windows. The
   headers come from np_port_module_cached. */
static void modules_add(HWND choice, const char *text, LPARAM data) {
  LRESULT at = SendMessageA(choice, CB_ADDSTRING, 0, (LPARAM)text);
  SendMessageA(choice, CB_SETITEMDATA, (WPARAM)at, data);
}
static void modules_fill(HWND w, int p) {
  np_port_module ports[4];
  if (!np_ports_current(app, ports)) return;
  np_hp41_model model = np_hp41_model_of(app->kml->model);
  HWND choice = GetDlgItem(w, MW_CHOICE + p);
  SendMessageA(choice, CB_RESETCONTENT, 0, 0);
  char recents[1024];
  modules_recents(recents, sizeof recents);
  int menu[128];
  size_t count = np_module_menu(&ports[p - 1], recents, menu, 127);
  int pending = modules_pending[p];
  bool listed = false;
  for (size_t k = 0; k < count; k++) listed |= menu[k] == pending;
  if (pending >= 0 && !listed) menu[count++] = pending;
  for (size_t k = 0; k < count; k++) {
    int i = menu[k];
    char text[96];
    if (i == NP_MODULE_MENU_IN_PORT) {
      np_port_module_label(&ports[p - 1], text, sizeof text);
      modules_add(choice, text, MW_IN_PORT);
      continue;
    }
    char path[4096]; np_port_module candidate; modules_path(&np_standard_modules[i], path, sizeof path);
    if (!np_port_module_cached(path, &candidate)) continue;
    bool here = ports[p - 1].present && np_same_module(&ports[p - 1], &candidate);
    if (here && np_module_infos[i].hp) continue; /* HP's module already there */
    /* Keep conflicting peripherals selectable so Load can explain the conflict. */
    if (!here && i != pending && !np_port_accepts(model, ports, p, &candidate, NULL, 0) &&
        !np_ports_peripheral_conflict(ports, &candidate, p, NULL, 0)) continue;
    np_port_module_label(&candidate, text, sizeof text);
    modules_add(choice, text, (LPARAM)i);
  }
  modules_fixed(choice);
  /* Measure with the fitted font. Only the open list needs room for the
     longest name, its margins and the scrollbar. */
  HDC dc = GetDC(choice);
  if (dc) {
    HGDIOBJ old = SelectObject(dc, (HFONT)SendMessage(choice, WM_GETFONT, 0, 0));
    int width = 0, items = SendMessageA(choice, CB_GETCOUNT, 0, 0);
    for (int i = 0; i < items; i++) {
      char text[96];
      SIZE size;
      if ((size_t)SendMessageA(choice, CB_GETLBTEXTLEN, i, 0) >= sizeof text) continue;
      int n = SendMessageA(choice, CB_GETLBTEXT, i, (LPARAM)text);
      if (n > 0 && GetTextExtentPoint32A(dc, text, n, &size) && size.cx > width) width = size.cx;
    }
    SelectObject(dc, old);
    ReleaseDC(choice, dc);
    SendMessage(choice, CB_SETDROPPEDWIDTH, width + GetSystemMetrics(SM_CXVSCROLL) + 8, 0);
  }
}
static void modules_refresh(HWND w) {
  np_port_module ports[4];
  np_ports_current(app, ports);
  bool card = false;
  for (int p = 1; p <= 4; p++) {
    np_port_module *m = &ports[p - 1];
    char label[96]; np_port_module_label(m, label, sizeof label);
    SetDlgItemTextA(w, MW_LABEL + p, label);
    card |= m->present && !strcmp(m->part, "82104A");
    HWND choice = GetDlgItem(w, MW_CHOICE + p);
    SendMessageA(choice, CB_RESETCONTENT, 0, 0);
    modules_fixed(choice);
    SetDlgItemTextA(w, MW_LOAD + p, m->present ? "Replace" : "Load");
    EnableWindow(GetDlgItem(w, MW_REMOVE + p), m->present);
    HWND target = GetDlgItem(w, MW_TARGET + p);
    SendMessageA(target, CB_RESETCONTENT, 0, 0);
    for (int q = 1; q <= 4; q++) if (q != p) {
      char text[16]; snprintf(text, sizeof text, "Port %d", q);
      LRESULT at = SendMessageA(target, CB_ADDSTRING, 0, (LPARAM)text);
      SendMessageA(target, CB_SETITEMDATA, (WPARAM)at, (LPARAM)q);
    }
    SendMessageA(target, CB_SETCURSEL, 0, 0);
    EnableWindow(target, m->present);
    EnableWindow(GetDlgItem(w, MW_MOVE + p), m->present);
  }
  ShowWindow(GetDlgItem(w, MW_CARD_READ), card ? SW_SHOW : SW_HIDE);
  ShowWindow(GetDlgItem(w, MW_CARD_WRITE), card ? SW_SHOW : SW_HIDE);
  ShowWindow(GetDlgItem(w, MW_DATA_READ), card ? SW_SHOW : SW_HIDE);
  ShowWindow(GetDlgItem(w, MW_DATA_WRITE), card ? SW_SHOW : SW_HIDE);
  SetDlgItemTextA(w, MW_CARD_TEXT, card ? modules_card_text : modules_no_card_text);
}
/* After any successful change: the calculator, menus and debugger views. */
static void modules_changed(HWND w) {
  HWND owner = GetWindow(w, GW_OWNER);
  np_cl_clear_active(); np_win32_registers_changed();
  capabilities_menu(owner); modules_refresh(w); debug_refresh();
  if (IsWindow(np_pl.window)) np_pl_books();
  InvalidateRect(owner, NULL, FALSE);
}
/* A .ROM image from "From file..." is converted to a MOD1 file in
   %LOCALAPPDATA%\NonpareilPlus\ConvertedROMs (native/hp41_rom.h), and path
   becomes that file, which is then loaded like any module file. When the
   image does not say whether its pages are separate pages or banks, the user
   is asked. false (after saying why) when nothing is to be loaded. */
static bool settings_directory(const char *variable, char *out, size_t size);
static bool modules_rom(HWND w, char *path, size_t size) {
  char folder[4096], converted[4096], why[600];
  int n = settings_directory("LOCALAPPDATA", folder, sizeof folder) ? (int)strlen(folder) : -1;
  if (n < 0 || snprintf(folder + n, sizeof folder - (size_t)n, "\\ConvertedROMs") >= (int)(sizeof folder - (size_t)n)) {
    MessageBoxA(w, "There is no folder for converted ROM images. Nothing changed.", np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    return false;
  }
  np_rom_plan plan;
  int r = np_hp41_rom_convert_file(path, NULL, folder, NP_ROM_HINT_AUTO, converted, sizeof converted, &plan, why, sizeof why);
  if (r == NP_ROM_ASK) {
    char question[1000];
    snprintf(question, sizeof question, "%s\n\nYes: %s.\nNo: %s.\nCancel: do not load it.", plan.question,
             plan.pages_answer, plan.banks_answer);
    int answer = ask_calculator(w, question, "Load ROM Image", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer != IDYES && answer != IDNO) return false;
    r = np_hp41_rom_convert_file(path, NULL, folder, answer == IDYES ? NP_ROM_HINT_PAGES : NP_ROM_HINT_BANKS,
                                 converted, sizeof converted, &plan, why, sizeof why);
  }
  if (r != NP_ROM_CONVERTED) {
    MessageBoxA(w, why, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, why);
    return false;
  }
  snprintf(path, size, "%s", converted);
  return true;
}
static void modules_load(HWND w, int port) {
  HWND choice = GetDlgItem(w, MW_CHOICE + port);
  LRESULT sel = SendMessageA(choice, CB_GETCURSEL, 0, 0);
  /* The blank drop-down is where it rests until a module is picked. */
  if (sel < 0) {
    char message[80]; snprintf(message, sizeof message, "Choose a module for port %d first.", port);
    modules_status(w, message); return;
  }
  LRESULT index = SendMessageA(choice, CB_GETITEMDATA, (WPARAM)sel, 0);
  char path[4096] = "";
  if (index == MW_BROWSE) { module_browser_open(w, port); return; }
  if (index == MW_IN_PORT) {
    plugin_module_t *in = plugin_module_get_by_port(app->sim, port);
    const char *from = in ? plugin_module_get_path(in) : NULL;
    if (!from) return;
    snprintf(path, sizeof path, "%s", from);
  }
  else if (index < 0) {
    if (!choose(w, path, false, "HP-41 module or ROM image (*.mod, *.rom)\0*.mod;*.rom\0HP-41 module (*.mod)\0*.mod\0"
                                "HP-41 ROM image (*.rom)\0*.rom\0\0")) return;
    if (np_hp41_rom_named(path) && !modules_rom(w, path, sizeof path)) return;
  }
  else modules_path(&np_standard_modules[index], path, sizeof path);
  np_port_module candidate; char label[96], message[1000], why[600];
  if (!np_port_module_read(path, &candidate)) {
    MessageBoxA(w, "This file is not an HP-41 module (MOD1 or MOD2).", np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    return;
  }
  np_port_module_label(&candidate, label, sizeof label);
  /* 0.16: the change is made with the calculator off; say what it loses. */
  char loss[700];
  if (!np_module_change_preview(app, NP_MODULE_INSTALL, port, 0, path, loss, sizeof loss)) {
    MessageBoxA(w, loss, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, loss);
    return;
  }
  bool replacing = plugin_module_get_by_port(app->sim, port) != NULL;
  if (replacing || strcmp(loss, "Nothing in memory is lost.")) {
    if (replacing) snprintf(message, sizeof message, "Replace the module in port %d with %s?", port, label);
    else snprintf(message, sizeof message, "Plug %s into port %d?", label, port);
    size_t used = strlen(message);
    snprintf(message + used, sizeof message - used, "\n\n%s\n\nThe calculator is turned off for the change and on "
             "again, as on a real HP-41.", loss);
    if (ask_calculator(w, message, np_ux_tools[NP_UX_MODULES].title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  }
  if (!np_module_install(app, path, port, why, sizeof why)) {
    MessageBoxA(w, why, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, why);
    return;
  }
  snprintf(message, sizeof message, "%s is in port %d.", label, port);
  modules_status(w, message);
  /* a third-party module used: the most recent in every drop-down */
  modules_recent_use(np_standard_module_index(&candidate));
  modules_pending[port] = -1;
  modules_changed(w);
}
static void modules_remove(HWND w, int port) {
  char message[1000], loss[700], why[600];
  if (!np_module_change_preview(app, NP_MODULE_REMOVE, port, 0, NULL, loss, sizeof loss)) {
    MessageBoxA(w, loss, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, loss);
    return;
  }
  snprintf(message, sizeof message, "Remove the module in port %d?\n\n%s\n\nThe calculator is turned off for the "
           "change and on again, as on a real HP-41.", port, loss);
  if (ask_calculator(w, message, np_ux_tools[NP_UX_MODULES].title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  if (!np_module_remove_checked(app, port, why, sizeof why)) {
    MessageBoxA(w, why, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, why);
    return;
  }
  snprintf(message, sizeof message, "Port %d is empty.", port);
  modules_status(w, message);
  modules_changed(w);
}
static void modules_move(HWND w, int port) {
  HWND target = GetDlgItem(w, MW_TARGET + port);
  LRESULT sel = SendMessageA(target, CB_GETCURSEL, 0, 0);
  if (sel < 0) return;
  int to = (int)SendMessageA(target, CB_GETITEMDATA, (WPARAM)sel, 0);
  char message[1000], why[600], loss[700];
  if (!np_module_change_preview(app, NP_MODULE_MOVE, port, to, NULL, loss, sizeof loss)) {
    MessageBoxA(w, loss, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, loss);
    return;
  }
  snprintf(message, sizeof message, "Move the module in port %d to port %d%s?\n\n%s\n\nThe calculator is turned "
           "off for the change and on again, as on a real HP-41.", port, to,
           plugin_module_get_by_port(app->sim, to) ? " (the two modules swap ports)" : "", loss);
  if (ask_calculator(w, message, np_ux_tools[NP_UX_MODULES].title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  if (!np_module_move_to(app, port, to, why, sizeof why)) {
    MessageBoxA(w, why, np_ux_tools[NP_UX_MODULES].title, MB_ICONERROR);
    modules_status(w, why);
    return;
  }
  snprintf(message, sizeof message, "Moved from port %d to port %d.", port, to);
  modules_status(w, message);
  modules_changed(w);
}
/* Program cards, through the tested RAW import and export. They move the card's
   program bytes in and out of program memory directly, not through the emulated reader, so they are
   offered on any HP-41, with or without the 82104A. */
static bool card41_confirm(HWND w, const char *warning) {
  return !warning || MessageBoxA(w, warning, "Read Card", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK;
}
static void card41_read(HWND w) {
  char path[4096] = "";
  if (!app || !(np_capabilities(app) & NP_CAP_HP41)) return;
  const char *title = "Read Card";
  np_app *target = app;
  sim_t *sim = app->sim;
  const char *warning = np_hp41_card_warning(app);
  if (!card41_confirm(w, warning) || target != app || sim != app->sim) return;
  choose_title = title;
  if (!choose(w, path, false, "HP-41 program card dump (*.raw)\0*.raw\0All files\0*.*\0\0")) return;
  if (target != app || sim != app->sim) return;
  /* A running program can stop while the picker is open. */
  if (!warning && !card41_confirm(w, np_hp41_card_warning(app))) return;
  if (target != app || sim != app->sim) return;
  np_raw_info info; bool read = np_hp41_read_card(app, path, &info);
  if (info.kind == NP_RAW_INVALID) { MessageBoxA(w, "This file holds no complete HP-41 program. Only program cards can be read.", title, MB_ICONERROR); return; }
  if (info.missing_registers > 0) {
    char message[160]; snprintf(message, sizeof message, "Not enough program memory: %d more register(s) needed.", info.missing_registers);
    MessageBoxA(w, message, title, MB_ICONERROR); return;
  }
  if (!read) { MessageBoxA(w, "The program could not be added to memory.", title, MB_ICONERROR); return; }
  np_cl_clear_active(); np_win32_registers_changed(); card_tools_changed();
  if (IsWindow(module_window)) modules_status(module_window, "Program card read into program memory.");
  if (info.kind == NP_RAW_FOREIGN)
    MessageBoxA(w, "Read a program written by another calculator or tool; its jump offsets were normalized.", title, MB_OK);
}
static void card41_write(HWND w) {
  if (!app || !(np_capabilities(app) & NP_CAP_HP41)) return;
  size_t count = np_hp41_programs(app, NULL, 0);
  if (!count) { MessageBoxA(w, "There are no programs in memory to write to a card.", "Write Card", MB_ICONINFORMATION); return; }
  if (count > 1) {
    /* Program Memory chooses the program and exports its .raw card dump. */
    SendMessage(GetWindow(w, GW_OWNER) ? GetWindow(w, GW_OWNER) : w, WM_COMMAND, PROGRAM_MEMORY, 0);
    if (IsWindow(np_pm.window))
      np_pm_status("Several programs: choose one, then Export... it as an HP-41 program (*.raw).");
    return;
  }
  char path[4096] = "";
  if (choose(w, path, true, "HP-41 program card dump (*.raw)\0*.raw\0\0") && !np_hp41_export_program(app, path, 0))
    MessageBoxA(w, "The card dump could not be written.", "Write Card", MB_ICONERROR);
  else if (path[0] && IsWindow(module_window)) modules_status(module_window, "Program written to a card dump.");
}
static void card41_data(HWND w, bool write) {
  char path[4096] = "";
  if (!choose(w, path, write, "Magnetic data track (*.xml)\0*.xml\0\0")) return;
  char result[256];
  bool ok = np_hp41_data_track(app, path, write, result, sizeof result);
  modules_status(w, result);
  if (!ok) MessageBoxA(w, result, "Data track", MB_ICONERROR);
  HWND owner = GetWindow(w, GW_OWNER);
  InvalidateRect(owner, NULL, FALSE);
}
/* The 82104A group holds its buttons and one of its two
   notes, never more (results go to the status line below it), so the note's
   box is as tall as the longer note in the dialog font, and the group, the
   status line, Close and the window follow it. */
static int modules_note_height(void) {
  HDC dc = GetDC(NULL);
  HGDIOBJ old = SelectObject(dc, ui_font);
  int height = 0, dpi = GetDeviceCaps(dc, LOGPIXELSX);
  const char *notes[] = {modules_card_text, modules_no_card_text};
  if (dpi < 96) dpi = 96;
  for (int k = 0; k < 2; k++) {
    RECT r = {0, 0, MulDiv(668, dpi, 96), 0};
    DrawTextA(dc, notes[k], -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    if (r.bottom > height) height = r.bottom;
  }
  SelectObject(dc, old);
  ReleaseDC(NULL, dc);
  /* In the layout's own measure: the window is given the screen's scale after it is laid out (tool_scale). */
  return MulDiv(height, 96, dpi) + 4;
}
static HWND modules_control(HWND w, const char *kind, const char *text, DWORD style, int x, int y, int width, int height, int id) {
  HWND c = CreateWindowExA(0, kind, text, WS_CHILD | WS_VISIBLE | style, x, y, width, height, w,
                           (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
  SendMessage(c, WM_SETFONT, (WPARAM)ui_font, FALSE);
  return c;
}
static LRESULT CALLBACK moduleproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    modules_control(w, "STATIC", "Ports as on the top of the HP-41: 1 and 2 above 3 and 4.", 0, 12, 8, 692, 24, 0);
    for (int p = 1; p <= 4; p++) {
      int gx = 12 + ((p - 1) % 2) * 352, gy = 36 + ((p - 1) / 2) * 160;
      char title[16]; snprintf(title, sizeof title, "Port %d", p);
      modules_control(w, "BUTTON", title, BS_GROUPBOX, gx, gy, 340, 150, 0);
      modules_control(w, "STATIC", "Empty", SS_ENDELLIPSIS, gx + 12, gy + 26, 316, 24, MW_LABEL + p);
      modules_control(w, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, gx + 12, gy + 56, 222, 300, MW_CHOICE + p);
      modules_control(w, "BUTTON", "Load", WS_TABSTOP, gx + 240, gy + 55, 88, 28, MW_LOAD + p);
      modules_control(w, "BUTTON", "Remove", WS_TABSTOP, gx + 12, gy + 100, 88, 28, MW_REMOVE + p);
      modules_control(w, "STATIC", "Move to", 0, gx + 106, gy + 105, 76, 24, 0);
      modules_control(w, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP, gx + 184, gy + 101, 80, 200, MW_TARGET + p);
      modules_control(w, "BUTTON", "Move", WS_TABSTOP, gx + 270, gy + 100, 58, 28, MW_MOVE + p);
    }
    int note = modules_note_height(), below = 428 + note + 22;
    modules_control(w, "BUTTON", "82104A Card Reader", BS_GROUPBOX, 12, 364, 692, below - 10 - 364, MW_CARD_GROUP);
    modules_control(w, "BUTTON", "Read Card...", WS_TABSTOP, 24, 390, 130, 30, MW_CARD_READ);
    modules_control(w, "BUTTON", "Write Card...", WS_TABSTOP, 164, 390, 130, 30, MW_CARD_WRITE);
    modules_control(w, "BUTTON", "Insert data track...", WS_TABSTOP, 304, 390, 170, 30, MW_DATA_READ);
    modules_control(w, "BUTTON", "Record blank track...", WS_TABSTOP, 484, 390, 198, 30, MW_DATA_WRITE);
    modules_control(w, "STATIC", "", 0, 24, 428, 668, note, MW_CARD_TEXT);
    modules_control(w, "STATIC", "Changes are made with the calculator off, as on a real HP-41: memory is kept "
                    "except what a removed or moved module held.", 0, 12, below, 596, 44, MW_STATUS);
    modules_control(w, "BUTTON", "Close", WS_TABSTOP, 616, below + 4, 88, 30, MW_CLOSE);
    modules_refresh(w);
    return 0;
  }
  if (msg == WM_SHOWWINDOW && wp) modules_refresh(w);
  if (msg == WM_COMMAND && app) {
    int id = LOWORD(wp);
    /* A port's drop-down, as its list opens: fill it. */
    if (HIWORD(wp) == CBN_DROPDOWN && id >= MW_CHOICE + 1 && id <= MW_CHOICE + 4) { modules_fill(w, id - MW_CHOICE); return 0; }
    /* "Browse Modules..." picked in the open list: once the list has closed
       (the selection is final then; Escape puts it back), the drop-down goes
       back to blank and the browser opens. Arrowing through the closed
       drop-down passes over it, as it is first: Load opens the browser then. */
    if (HIWORD(wp) == CBN_CLOSEUP && id >= MW_CHOICE + 1 && id <= MW_CHOICE + 4) {
      PostMessageA(w, MW_OPEN_BROWSER, (WPARAM)(id - MW_CHOICE), 0);
      return 0;
    }
    if (id == MW_CLOSE || id == IDCANCEL) { DestroyWindow(w); return 0; }
    if (id > MW_LOAD && id <= MW_LOAD + 4) { modules_load(w, id - MW_LOAD); return 0; }
    if (id > MW_REMOVE && id <= MW_REMOVE + 4) { modules_remove(w, id - MW_REMOVE); return 0; }
    if (id > MW_MOVE && id <= MW_MOVE + 4) { modules_move(w, id - MW_MOVE); return 0; }
    if (id == MW_CARD_READ) { card41_read(w); return 0; }
    if (id == MW_CARD_WRITE) { card41_write(w); return 0; }
    if (id == MW_DATA_READ || id == MW_DATA_WRITE) { card41_data(w, id == MW_DATA_WRITE); return 0; }
  }
  if (msg == MW_OPEN_BROWSER && wp >= 1 && wp <= 4) {
    HWND choice = GetDlgItem(w, MW_CHOICE + (int)wp);
    LRESULT sel = SendMessageA(choice, CB_GETCURSEL, 0, 0);
    if (sel >= 0 && SendMessageA(choice, CB_GETITEMDATA, (WPARAM)sel, 0) == MW_BROWSE) {
      SendMessageA(choice, CB_SETCURSEL, (WPARAM)-1, 0);
      module_browser_open(w, (int)wp);
    }
    return 0;
  }
  if (msg == WM_DESTROY) {
    if (IsWindow(module_browser_window)) DestroyWindow(module_browser_window);
    module_window = NULL;
    return 0;
  }
  return DefWindowProc(w, msg, wp, lp);
}
static void modules_show(HWND owner) {
  if (!IsWindow(module_window)) {
    RECT r = {0, 0, 716, 428 + modules_note_height() + 22 + 46};
    AdjustWindowRectEx(&r, (DWORD)np_ux_tool_style(np_ux_tools[NP_UX_MODULES].frame), FALSE, (DWORD)np_ux_tool_ex_style());
    module_window = tool_create(owner, NP_UX_MODULES, "NonpareilModules", NULL, 160, 160,
                                r.right - r.left, r.bottom - r.top, WS_VISIBLE, NULL);
  }
  ShowWindow(module_window, SW_SHOW);
  SetForegroundWindow(module_window);
  SetFocus(GetNextDlgTabItem(module_window, NULL, FALSE));
}
