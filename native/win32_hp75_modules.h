/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-75 Modules window. Included by win32.c after its
 * helpers, like the HP-41 Modules window (win32_modules.h), whose layout it
 * follows: a group box per port with the module's name or Empty, a
 * drop-down that says "Choose..." until a module is picked and then lists
 * the plug-in ROMs that come with the HP-75's own plus "From file...", Load or
 * Replace, and Remove. The HP-75C's three front ports are side by side, as
 * on the calculator. Below them, the memory slot: the 8 KB memory module,
 * Add or Remove; then the Expansion Pod (HP 82718A), which takes port 3:
 * its memory, 32 or 64 KB, and Attach or Take Away. The rules live in
 * hp75_ports.c.
 */
#include "hp75_ports.h"
#include "proc_capricorn.h"
enum { H75_CHOOSE = -2, H75_LABEL = 400, H75_CHOICE = 410, H75_LOAD = 420,
       H75_REMOVE = 430, H75_STATUS = 440, H75_CLOSE = 441, H75_MEMORY_LABEL = 450,
       H75_MEMORY = 451, H75_POD_LABEL = 460, H75_POD_SIZE = 461, H75_POD = 462 };
static HWND hp75_module_window;
static void hp75_modules_status(HWND w, const char *text) { SetDlgItemTextA(w, H75_STATUS, text); }
static void hp75_modules_fill(HWND w, int p) {
  HWND choice = GetDlgItem(w, H75_CHOICE + p);
  SendMessageA(choice, CB_RESETCONTENT, 0, 0);
  SendMessageA(choice, CB_ADDSTRING, 0, (LPARAM)"Choose...");
  SendMessageA(choice, CB_SETITEMDATA, 0, (LPARAM)H75_CHOOSE);
  for (unsigned i = 0; i < np_hp75_module_count; i++) {
    if (!np_hp75_module_available(app, i)) continue;
    LRESULT at = SendMessageA(choice, CB_ADDSTRING, 0, (LPARAM)np_hp75_modules[i].name);
    SendMessageA(choice, CB_SETITEMDATA, (WPARAM)at, (LPARAM)i);
  }
  LRESULT file = SendMessageA(choice, CB_ADDSTRING, 0, (LPARAM)"From file...");
  SendMessageA(choice, CB_SETITEMDATA, (WPARAM)file, (LPARAM)-1);
  SendMessageA(choice, CB_SETCURSEL, 0, 0);
}
static void hp75_modules_refresh(HWND w) {
  for (int p = 1; p <= NP_HP75_PORTS; p++) {
    char label[96]; np_hp75_port_label(app, p, label, sizeof label);
    SetDlgItemTextA(w, H75_LABEL + p, label);
    bool present = strcmp(label, "Empty") != 0;
    bool pod = p == NP_HP75_POD_PORT && np_hp75_pod(app);
    SetDlgItemTextA(w, H75_LOAD + p, present ? "Replace" : "Load");
    EnableWindow(GetDlgItem(w, H75_LOAD + p), !pod);
    EnableWindow(GetDlgItem(w, H75_CHOICE + p), !pod);
    EnableWindow(GetDlgItem(w, H75_REMOVE + p), present && !pod);
    hp75_modules_fill(w, p);
  }
  int pod = np_hp75_pod(app);
  char pod_text[160];
  if (pod)
    snprintf(pod_text, sizeof pod_text, "Attached, in port 3: its ROM and %d KB of electronic disc (\":XMEM\").", pod);
  else if (!np_hp75_pod_available(app))
    snprintf(pod_text, sizeof pod_text, "Not attached. Its ROM (EXPPOD.BIN) is not in the ROM folder.");
  else
    snprintf(pod_text, sizeof pod_text, "Not attached. It takes port 3, which must be empty.");
  SetDlgItemTextA(w, H75_POD_LABEL, pod_text);
  SetDlgItemTextA(w, H75_POD, pod ? "Take Away" : "Attach");
  EnableWindow(GetDlgItem(w, H75_POD), pod || np_hp75_pod_available(app));
  EnableWindow(GetDlgItem(w, H75_POD_SIZE), !pod);
  if (pod) SendDlgItemMessageA(w, H75_POD_SIZE, CB_SETCURSEL, pod == 64 ? 1 : 0, 0);
  bool in = np_hp75_ram_module(app);
  SetDlgItemTextA(w, H75_MEMORY_LABEL, in ? "In: 24 KB of memory (16 KB built in and the 8 KB module)."
                                          : "Empty: 16 KB of memory, built in.");
  SetDlgItemTextA(w, H75_MEMORY, in ? "Remove" : "Add");
}
static void hp75_modules_changed(HWND w) {
  HWND owner = GetWindow(w, GW_OWNER);
  hp75_modules_refresh(w); debug_refresh();
  InvalidateRect(owner, NULL, FALSE);
}
static void hp75_modules_load(HWND w, int port) {
  HWND choice = GetDlgItem(w, H75_CHOICE + port);
  LRESULT sel = SendMessageA(choice, CB_GETCURSEL, 0, 0);
  if (sel < 0) return;
  LRESULT index = SendMessageA(choice, CB_GETITEMDATA, (WPARAM)sel, 0);
  const char *title = np_ux_tools[NP_UX_HP75_MODULES].title;
  char path[4096] = "", message[700], why[400], label[96];
  if (index == H75_CHOOSE) {
    snprintf(message, sizeof message, "Choose a module for port %d first.", port);
    hp75_modules_status(w, message); return;
  }
  if (index < 0) { if (!choose(w, path, false, "HP-75 ROM image (*.bin)\0*.bin\0All files\0*.*\0\0")) return; }
  else snprintf(path, sizeof path, "%s", np_hp75_modules[index].file);
  np_hp75_port_label(app, port, label, sizeof label);
  bool replacing = strcmp(label, "Empty") != 0;
  const char *name = index >= 0 ? np_hp75_modules[index].name : path;
  if (hp75_is_diagnostic_rom(path)) {
    if (ask_calculator(w, "Start the Diagnostic ROM? It takes over the calculator and uses its memory for tests. "
                    "Removing it restores the memory from before the tests.",
                    title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
  } else if (replacing && !hp75_is_diagnostic_rom(capricorn_port(app->sim, port))) {
    snprintf(message, sizeof message, "Replace %s in port %d with %s?\n\nThe HP-75 is turned off for the "
             "change and on again, as a real one must be. Its memory is kept.", label, port, name);
    if (ask_calculator(w, message, title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  }
  hp75_modules_status(w, "Turning the HP-75 off for the change...");
  UpdateWindow(w);
  if (!np_hp75_port_change(app, port, path, why, sizeof why)) {
    MessageBoxA(w, why, title, MB_ICONERROR);
    hp75_modules_status(w, why);
    hp75_modules_changed(w);
    return;
  }
  np_hp75_port_label(app, port, label, sizeof label);
  snprintf(message, sizeof message, "%s is in port %d.", label, port);
  hp75_modules_status(w, message);
  hp75_modules_changed(w);
}
static void hp75_modules_remove(HWND w, int port) {
  const char *title = np_ux_tools[NP_UX_HP75_MODULES].title;
  char message[600], why[400], label[96];
  np_hp75_port_label(app, port, label, sizeof label);
  snprintf(message, sizeof message, "Remove %s from port %d?\n\n%s", label, port,
           hp75_is_diagnostic_rom(capricorn_port(app->sim, port))
           ? "The HP-75 restarts in normal mode."
           : "The HP-75 is turned off for the change and on again, as a real one must be. Its memory is kept.");
  if (ask_calculator(w, message, title, MB_YESNO | MB_ICONQUESTION) != IDYES) return;
  if (!np_hp75_port_change(app, port, NULL, why, sizeof why)) {
    MessageBoxA(w, why, title, MB_ICONERROR);
    hp75_modules_status(w, why);
    return;
  }
  snprintf(message, sizeof message, "Port %d is empty.", port);
  hp75_modules_status(w, message);
  hp75_modules_changed(w);
}
static void hp75_modules_memory(HWND w) {
  const char *title = np_ux_tools[NP_UX_HP75_MODULES].title;
  char why[400];
  bool in = !np_hp75_ram_module(app);
  if (!in && ask_calculator(w, "Take the 8 KB memory module out?\n\nThe HP-75 loses its memory, as a real one "
                         "does: its programs and files are cleared, and it starts again and asks for the time.",
                         title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
  hp75_modules_status(w, "Turning the HP-75 off for the change...");
  UpdateWindow(w);
  if (!np_hp75_ram_change(app, in, why, sizeof why)) {
    MessageBoxA(w, why, title, MB_ICONERROR);
    hp75_modules_status(w, why);
    hp75_modules_changed(w);
    return;
  }
  hp75_modules_status(w, in ? "The 8 KB memory module is in: the HP-75 has 24 KB of memory."
                            : "The memory module is out: the HP-75 has 16 KB of memory, cleared.");
  hp75_modules_changed(w);
}
static void hp75_modules_pod(HWND w) {
  const char *title = np_ux_tools[NP_UX_HP75_MODULES].title;
  char why[400], message[200];
  int kb = 0;
  if (!np_hp75_pod(app)) {
    kb = SendDlgItemMessageA(w, H75_POD_SIZE, CB_GETCURSEL, 0, 0) == 1 ? 64 : 32;
  } else if (ask_calculator(w, "Take the Expansion Pod away?\n\nThe files on its electronic disc (\":XMEM\") are lost. "
                         "The HP-75's own memory is kept.", title, MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
    return;
  hp75_modules_status(w, "Turning the HP-75 off for the change...");
  UpdateWindow(w);
  if (!np_hp75_pod_change(app, kb, why, sizeof why)) {
    MessageBoxA(w, why, title, MB_ICONERROR);
    hp75_modules_status(w, why);
    hp75_modules_changed(w);
    return;
  }
  if (kb)
    snprintf(message, sizeof message, "The Expansion Pod is attached with %d KB. INITIALIZE \":XMEM\" prepares its disc.", kb);
  else
    snprintf(message, sizeof message, "The Expansion Pod is away: port 3 is empty.");
  hp75_modules_status(w, message);
  hp75_modules_changed(w);
}
static LRESULT CALLBACK hp75_moduleproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    modules_control(w, "STATIC", "The HP-75C's three front ports, left to right.", 0, 12, 8, 692, 24, 0);
    for (int p = 1; p <= NP_HP75_PORTS; p++) {
      int gx = 12 + (p - 1) * 234, gy = 36;
      char name[16]; snprintf(name, sizeof name, "Port %d", p);
      modules_control(w, "BUTTON", name, BS_GROUPBOX, gx, gy, 224, 150, 0);
      modules_control(w, "STATIC", "Empty", SS_ENDELLIPSIS, gx + 12, gy + 26, 200, 24, H75_LABEL + p);
      modules_control(w, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, gx + 12, gy + 56, 200, 300, H75_CHOICE + p);
      modules_control(w, "BUTTON", "Load", WS_TABSTOP, gx + 12, gy + 100, 96, 28, H75_LOAD + p);
      modules_control(w, "BUTTON", "Remove", WS_TABSTOP, gx + 116, gy + 100, 96, 28, H75_REMOVE + p);
    }
    modules_control(w, "BUTTON", "Memory slot: 8 KB memory module", BS_GROUPBOX, 12, 196, 692, 66, 0);
    modules_control(w, "STATIC", "Empty", SS_ENDELLIPSIS, 24, 226, 560, 24, H75_MEMORY_LABEL);
    modules_control(w, "BUTTON", "Add", WS_TABSTOP, 596, 220, 96, 28, H75_MEMORY);
    modules_control(w, "BUTTON", "Expansion Pod (HP 82718A)", BS_GROUPBOX, 12, 272, 692, 66, 0);
    modules_control(w, "STATIC", "Not attached", SS_ENDELLIPSIS, 24, 302, 456, 24, H75_POD_LABEL);
    modules_control(w, "COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP, 488, 298, 100, 200, H75_POD_SIZE);
    SendDlgItemMessageA(w, H75_POD_SIZE, CB_ADDSTRING, 0, (LPARAM)"32 KB");
    SendDlgItemMessageA(w, H75_POD_SIZE, CB_ADDSTRING, 0, (LPARAM)"64 KB");
    SendDlgItemMessageA(w, H75_POD_SIZE, CB_SETCURSEL, 0, 0);
    modules_control(w, "BUTTON", "Attach", WS_TABSTOP, 596, 296, 96, 28, H75_POD);
    modules_control(w, "STATIC", "Changes are made with the HP-75 off, as on a real one: it is turned off "
                    "(SHIFT ATTN) for the change and on again. Its memory is kept, unless the memory module comes out.", 0, 12, 350, 596, 44, H75_STATUS);
    modules_control(w, "BUTTON", "Close", WS_TABSTOP, 616, 354, 88, 30, H75_CLOSE);
    hp75_modules_refresh(w);
    return 0;
  }
  if (msg == WM_SHOWWINDOW && wp) hp75_modules_refresh(w);
  if (msg == WM_COMMAND && app) {
    int id = LOWORD(wp);
    if (id == H75_CLOSE || id == IDCANCEL) { DestroyWindow(w); return 0; }
    if (id == H75_MEMORY) { hp75_modules_memory(w); return 0; }
    if (id == H75_POD && HIWORD(wp) == BN_CLICKED) { hp75_modules_pod(w); return 0; }
    if (id > H75_LOAD && id <= H75_LOAD + NP_HP75_PORTS) { hp75_modules_load(w, id - H75_LOAD); return 0; }
    if (id > H75_REMOVE && id <= H75_REMOVE + NP_HP75_PORTS) { hp75_modules_remove(w, id - H75_REMOVE); return 0; }
  }
  if (msg == WM_DESTROY) { hp75_module_window = NULL; return 0; }
  return DefWindowProc(w, msg, wp, lp);
}
static void hp75_modules_show(HWND owner) {
  if (!IsWindow(hp75_module_window)) {
    RECT r = {0, 0, 716, 396};
    AdjustWindowRectEx(&r, (DWORD)np_ux_tool_style(np_ux_tools[NP_UX_HP75_MODULES].frame), FALSE, (DWORD)np_ux_tool_ex_style());
    hp75_module_window = tool_create(owner, NP_UX_HP75_MODULES, "NonpareilHp75Modules", NULL, 160, 160,
                                     r.right - r.left, r.bottom - r.top, WS_VISIBLE, NULL);
  }
  ShowWindow(hp75_module_window, SW_SHOW);
  SetForegroundWindow(hp75_module_window);
  SetFocus(GetNextDlgTabItem(hp75_module_window, NULL, FALSE));
}
