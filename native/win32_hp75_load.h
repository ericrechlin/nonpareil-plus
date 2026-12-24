/* SPDX-License-Identifier: GPL-2.0-or-later
 * Tools > Load Program... for the HP-75, and a file dropped
 * on its window. Included by win32.c after the HP-75 HP-IL Devices window,
 * whose controls it shares. It reads the file (native/hp75_load.h): a LIF
 * image lists its files in a checklist, its HP-75 files checked; a file
 * already in the HP-75 asks "Replace?", No by default; then np_hp75_load
 * copies them in and the result is shown.
 */
#include "hp75_load_list.h"
enum { HP75LD_LIST = 700, HP75LD_ABOUT = 701 };
static struct {
  np_hp75_load_set set;
  bool *chosen;
  const char *file;   /* its name, for the dialog */
  HWND list;
} hp75_ld;
static const char hp75_ld_title[] = "Load Program";
static const char hp75_ld_filter[] = "HP-75 files (*.lif, *.dat, *.hpi, *.lex, *.75, *.bas, *.txt)\0"
                                     "*.lif;*.dat;*.hpi;*.lex;*.75;*.bas;*.txt\0All files\0*.*\0\0";

static INT_PTR CALLBACK hp75_ld_dialog(HWND d, UINT msg, WPARAM wp, LPARAM lp) {
  (void)lp;
  if (msg == WM_INITDIALOG) {
    SetWindowTextA(d, hp75_ld_title);
    RECT r = {0, 0, 640, 380};
    AdjustWindowRectEx(&r, (DWORD)GetWindowLongPtr(d, GWL_STYLE), FALSE, (DWORD)GetWindowLongPtr(d, GWL_EXSTYLE));
    SetWindowPos(d, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    char text[400];
    snprintf(text, sizeof text, "%s, %s: check the files to load into the HP-75's memory.", hp75_ld.file,
             hp75_ld.set.source);
    modules_control(d, "STATIC", text, SS_NOPREFIX | SS_PATHELLIPSIS, 12, 10, 616, 20, 0);
    hp75_ld.list = modules_control(d, WC_LISTVIEWA, "", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS |
                                   WS_BORDER | WS_TABSTOP, 12, 36, 616, 276, HP75LD_LIST);
    ListView_SetExtendedListViewStyle(hp75_ld.list, LVS_EX_CHECKBOXES | LVS_EX_FULLROWSELECT);
    static const struct { const char *name; int width; } columns[] = {
        {"Name", 100}, {"Type", 110}, {"Bytes", 64}, {"Date", 116}, {"", 200}};
    for (int c = 0; c < 5; c++) {
      LVCOLUMNA col = {LVCF_TEXT | LVCF_WIDTH | LVCF_FMT};
      col.fmt = c == 2 ? LVCFMT_RIGHT : LVCFMT_LEFT;
      col.cx = columns[c].width;
      col.pszText = (char *)columns[c].name;
      ListView_InsertColumn(hp75_ld.list, c, &col);
    }
    for (size_t i = 0; i < hp75_ld.set.count; i++) {
      const np_hp75_load_file *f = &hp75_ld.set.files[i];
      LVITEMA item = {LVIF_TEXT};
      item.iItem = (int)i;
      item.pszText = (char *)f->name;
      ListView_InsertItem(hp75_ld.list, &item);
      char bytes[16] = "", date[32];
      if (f->kind) snprintf(bytes, sizeof bytes, "%u", f->bytes);
      np_hp75_load_date(f->date, date, sizeof date);
      ListView_SetItemText(hp75_ld.list, (int)i, 1, (char *)(f->kind ? np_hp75_kind_name(f->kind) : "-"));
      ListView_SetItemText(hp75_ld.list, (int)i, 2, bytes);
      ListView_SetItemText(hp75_ld.list, (int)i, 3, date);
      ListView_SetItemText(hp75_ld.list, (int)i, 4, (char *)f->note);
      ListView_SetCheckState(hp75_ld.list, (int)i, f->loadable);
    }
    modules_control(d, "STATIC", "Only the HP-75's files can be loaded; the others are listed unchecked.",
                    0, 12, 320, 616, 20, HP75LD_ABOUT);
    HWND load = modules_control(d, "BUTTON", "Load", BS_DEFPUSHBUTTON | WS_TABSTOP, 428, 344, 96, 28, IDOK);
    modules_control(d, "BUTTON", "Cancel", WS_TABSTOP, 532, 344, 96, 28, IDCANCEL);
    tool_scale(d);
    RECT scaled;
    if (GetWindowRect(hp75_ld.list, &scaled))
      for (int c = 0; c < 5; c++)
        ListView_SetColumnWidth(hp75_ld.list, c, MulDiv(columns[c].width, scaled.right - scaled.left, 616));
    SetFocus(load);
    return FALSE;
  }
  if (msg == WM_NOTIFY && wp == HP75LD_LIST) {
    /* a file the HP-75 cannot take stays unchecked */
    const NMLISTVIEW *n = (const NMLISTVIEW *)lp;
    if (n->hdr.code == LVN_ITEMCHANGING && (n->uChanged & LVIF_STATE) && n->iItem >= 0 &&
        (size_t)n->iItem < hp75_ld.set.count && !hp75_ld.set.files[n->iItem].loadable &&
        ((n->uNewState & LVIS_STATEIMAGEMASK) >> 12) == 2) {
      SetWindowLongPtr(d, DWLP_MSGRESULT, TRUE);
      return TRUE;
    }
  }
  if (msg == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
    if (LOWORD(wp) == IDOK)
      for (size_t i = 0; i < hp75_ld.set.count; i++)
        hp75_ld.chosen[i] = hp75_ld.set.files[i].loadable && ListView_GetCheckState(hp75_ld.list, (int)i);
    EndDialog(d, LOWORD(wp));
    return TRUE;
  }
  return FALSE;
}
/* The checklist, modal; true when Load was chosen. */
static bool hp75_ld_choose(HWND owner) {
  struct { DLGTEMPLATE t; WORD menu, cls, title; } tpl = {{0}, 0, 0, 0};
  tpl.t.style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
  tpl.t.cx = 320;
  tpl.t.cy = 200;
  return DialogBoxIndirectParamA(GetModuleHandle(NULL), &tpl.t, owner, hp75_ld_dialog, 0) == IDOK;
}
static void hp75_load_path(HWND w, const char *path) {
  if (!app || !np_is_hp75(app)) return;
  char why[600];
  np_hp75_load_free(&hp75_ld.set);
  if (!np_hp75_load_read_file(path, &hp75_ld.set, why, sizeof why)) {
    MessageBoxA(w, why, hp75_ld_title, MB_ICONERROR);
    return;
  }
  free(hp75_ld.chosen);
  hp75_ld.chosen = calloc(hp75_ld.set.count, sizeof *hp75_ld.chosen);
  if (!hp75_ld.chosen) return;
  const char *base = path;
  for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/') base = p + 1;
  hp75_ld.file = base;
  bool list = hp75_ld.set.count > 1;
  for (size_t i = 0; i < hp75_ld.set.count; i++) {
    hp75_ld.chosen[i] = hp75_ld.set.files[i].loadable;
    list |= !hp75_ld.set.files[i].loadable;
  }
  if (list && !hp75_ld_choose(w)) return;
  /* a name already in the HP-75: Replace? (No by default) */
  size_t chosen = 0;
  for (size_t i = 0; i < hp75_ld.set.count; i++) {
    if (!hp75_ld.chosen[i]) continue;
    const char *name = hp75_ld.set.files[i].name;
    if (np_hp75_has_file(app, name)) {
      char ask[160];
      snprintf(ask, sizeof ask, "%s is already in the HP-75's memory. Replace it?", name);
      hp75_ld.chosen[i] = MessageBoxA(w, ask, hp75_ld_title, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    }
    chosen += hp75_ld.chosen[i];
  }
  if (!chosen) return;
  HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
  int loaded = np_hp75_load(app, &hp75_ld.set, hp75_ld.chosen, why, sizeof why);
  SetCursor(old);
  InvalidateRect(w, NULL, FALSE);
  MessageBoxA(w, why, hp75_ld_title, loaded > 0 && loaded == (int)chosen ? MB_ICONINFORMATION : MB_ICONERROR);
}
static void hp75_load_choose(HWND w) {
  char path[4096] = "";
  if (choose(w, path, false, hp75_ld_filter)) hp75_load_path(w, path);
}
