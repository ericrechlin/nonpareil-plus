/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-41 Modules Browser on Windows. Included by
 * win32_modules.h; UI thread only. The catalog, the filter and the details
 * text are hp41_module_browser.c's, shared with the Web and Android.
 *
 * A port's drop-down starts with "Browse Modules...", which opens this
 * window for that port: a list of the bundled modules (Module Name, Author,
 * Publish Date and a shortened Description) shown by HP, third-party or all,
 * with a search box; below it everything known about the selected module,
 * and a button that opens its manual on literature.hpcalc.org when there is
 * one, else the module's page on hp41.org ("Open manual (hp41.org)") when
 * hp41.org's list links one, or its manual on systemyde.com or calc.fjk.ch. A splitter between the list and the details sizes them,
 * remembered as ModuleBrowserSplit. The window clips its
 * children and moves them in one batch, so a resize paints each once: it
 * flickered when the window painted over the controls before they did. Select (or a double-click, or Enter) puts the module in the port's
 * drop-down, picked, and makes it the most recent third-party module;
 * Cancel (or Escape) closes the window. The HP-41 Modules window waits while
 * it is open.
 */
#include <shellapi.h>
#include "hp41_module_browser.h"
enum { BR_FILTER = 400, BR_SEARCH = 401, BR_LIST = 402, BR_DETAILS = 403, BR_MANUAL = 404,
       BR_SELECT = IDOK, BR_CANCEL = IDCANCEL, BR_SHOW = 405, BR_FIND = 406 };
static HWND module_browser_window;
static int module_browser_port;

/* ---- Recently used third-party modules: HKCU\Software\NonpareilPlus,
   RecentModules (REG_SZ, one bundled file name a line, most recent first). */
#define MODULES_KEY "Software\\NonpareilPlus"
#define MODULES_RECENT_VALUE "RecentModules"
#define MODULES_SPLIT_VALUE "ModuleBrowserSplit"
static void modules_recents(char *out, size_t size) {
  HKEY key;
  DWORD type = 0, n = (DWORD)size - 1;
  out[0] = 0;
  if (RegOpenKeyExA(HKEY_CURRENT_USER, MODULES_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return;
  if (RegQueryValueExA(key, MODULES_RECENT_VALUE, NULL, &type, (BYTE *)out, &n) != ERROR_SUCCESS || type != REG_SZ)
    out[0] = 0;
  else
    out[n < size ? n : size - 1] = 0;
  RegCloseKey(key);
}
/* index (np_standard_modules) was used: loaded, or picked in the browser. */
static void modules_recent_use(int index) {
  if (index < 0 || (unsigned)index >= np_standard_module_count || np_module_infos[index].hp) return;
  char list[1024];
  modules_recents(list, sizeof list);
  np_module_recents_add(list, np_standard_modules[index].file, list, sizeof list);
  HKEY key;
  if (RegCreateKeyExA(HKEY_CURRENT_USER, MODULES_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS) return;
  RegSetValueExA(key, MODULES_RECENT_VALUE, 0, REG_SZ, (const BYTE *)list, (DWORD)strlen(list) + 1);
  RegCloseKey(key);
}

/* ---- The splitter: the list's share, in thousandths, of the height the list
   and the details share; REG_DWORD ModuleBrowserSplit. */
#define BROWSER_SPLIT_DEFAULT 550
#define BROWSER_SPLIT_GAP 8      /* the splitter: the gap between the list and the details */
static int browser_split = -1;   /* read from the registry when the window opens */
static bool browser_dragging;
static int browser_split_read(void) {
  HKEY key;
  DWORD type = 0, value = 0, n = sizeof value;
  int split = BROWSER_SPLIT_DEFAULT;
  if (RegOpenKeyExA(HKEY_CURRENT_USER, MODULES_KEY, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return split;
  if (RegQueryValueExA(key, MODULES_SPLIT_VALUE, NULL, &type, (BYTE *)&value, &n) == ERROR_SUCCESS && type == REG_DWORD &&
      value >= 50 && value <= 950)
    split = (int)value;
  RegCloseKey(key);
  return split;
}
static void browser_split_save(void) {
  HKEY key;
  DWORD value = (DWORD)browser_split;
  if (RegCreateKeyExA(HKEY_CURRENT_USER, MODULES_KEY, 0, NULL, 0, KEY_SET_VALUE, NULL, &key, NULL) != ERROR_SUCCESS) return;
  RegSetValueExA(key, MODULES_SPLIT_VALUE, 0, REG_DWORD, (const BYTE *)&value, sizeof value);
  RegCloseKey(key);
}
/* The part of the client area the list and the details share (y from top to
   bottom), and where the splitter is in it. */
static void browser_split_area(HWND w, int *top, int *bottom, int *list_bottom) {
  RECT r;
  GetClientRect(w, &r);
  *top = 44;
  *bottom = r.bottom - 50;
  int room = *bottom - *top - BROWSER_SPLIT_GAP, low = 60, list = room * browser_split / 1000;
  if (list > room - low) list = room - low;  /* each keeps 60 pixels */
  if (list < low) list = low;
  *list_bottom = *top + list;
}
/* The splitter's rectangle: the gap, across the window. */
static bool browser_on_splitter(HWND w, int y) {
  int top, bottom, list_bottom;
  browser_split_area(w, &top, &bottom, &list_bottom);
  return y >= list_bottom && y < list_bottom + BROWSER_SPLIT_GAP;
}

/* ---- The window -------------------------------------------------------- */
static void browser_wide(const char *s, WCHAR *out, int size) {
  if (!MultiByteToWideChar(CP_UTF8, 0, s ? s : "", -1, out, size)) out[0] = 0;
  out[size - 1] = 0;
}
/* The selected row's catalog index, or -1. */
static int browser_selected(void) {
  HWND list = GetDlgItem(module_browser_window, BR_LIST);
  int row = ListView_GetNextItem(list, -1, LVNI_SELECTED);
  if (row < 0) return -1;
  LVITEMW item = {0};
  item.mask = LVIF_PARAM;
  item.iItem = row;
  return ListView_GetItem(list, &item) ? (int)item.lParam : -1;
}
static void browser_details(void) {
  HWND w = module_browser_window;
  int i = browser_selected();
  if (i < 0) {
    SetDlgItemTextW(w, BR_DETAILS, L"");
    EnableWindow(GetDlgItem(w, BR_MANUAL), FALSE);
    EnableWindow(GetDlgItem(w, BR_SELECT), FALSE);
    return;
  }
  size_t n = np_module_details((unsigned)i, NULL, 0);
  char *text = malloc(n + 1), *crlf = malloc(2 * n + 1);
  WCHAR *wide = malloc((2 * n + 1) * sizeof *wide);
  if (text && crlf && wide) {
    np_module_details((unsigned)i, text, n + 1);
    size_t k = 0;
    for (const char *p = text; *p; p++) {
      if (*p == '\n') crlf[k++] = '\r';
      crlf[k++] = *p;
    }
    crlf[k] = 0;
    browser_wide(crlf, wide, (int)(2 * n + 1));
    SetDlgItemTextW(w, BR_DETAILS, wide);
  }
  free(text); free(crlf); free(wide);
  const char *site = np_module_manual_site(&np_module_infos[i]);
  /* the manual's site: literature.hpcalc.org, else hp41.org, systemyde.com or calc.fjk.ch */
  wchar_t label[64];
  swprintf(label, sizeof label / sizeof label[0], L"Open manual (%hs)", site ? site : "literature.hpcalc.org");
  SetDlgItemTextW(w, BR_MANUAL, label);
  EnableWindow(GetDlgItem(w, BR_MANUAL), site != NULL);
  /* a module of hp41.org's list with no file: shown, not selectable */
  EnableWindow(GetDlgItem(w, BR_SELECT), np_module_infos[i].available);
}
static np_module_filter browser_filter(void) {
  LRESULT sel = SendDlgItemMessageW(module_browser_window, BR_FILTER, CB_GETCURSEL, 0, 0);
  return sel == 1 ? NP_MODULE_FILTER_HP : sel == 2 ? NP_MODULE_FILTER_ALL : NP_MODULE_FILTER_THIRD_PARTY;
}
/* The rows the filter and the search show, keeping the selection when it is
   still shown, else selecting the first. */
static void browser_fill(void) {
  HWND w = module_browser_window, list = GetDlgItem(w, BR_LIST);
  int keep = browser_selected();
  WCHAR wsearch[128];
  char search[384];
  GetDlgItemTextW(w, BR_SEARCH, wsearch, 128);
  if (!WideCharToMultiByte(CP_UTF8, 0, wsearch, -1, search, sizeof search, NULL, NULL)) search[0] = 0;
  np_module_filter filter = browser_filter();
  SendMessageW(list, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(list);
  int select = 0;
  for (unsigned i = 0; i < np_module_info_count; i++) {
    if (!np_module_browser_shows(i, filter, search)) continue;
    const np_module_info *m = &np_module_infos[i];
    WCHAR text[512];
    char brief[512];
    LVITEMW item = {0};
    item.mask = LVIF_TEXT | LVIF_PARAM;
    item.iItem = ListView_GetItemCount(list);
    item.lParam = (LPARAM)i;
    browser_wide(m->name, text, 512);
    item.pszText = text;
    int row = (int)SendMessageW(list, LVM_INSERTITEMW, 0, (LPARAM)&item);
    if ((int)i == keep) select = row;
    const char *cells[] = {m->author, m->date, NULL};
    np_module_description_short(m->description, 70, brief, sizeof brief);
    cells[2] = brief;
    for (int c = 0; c < 3; c++) {
      LVITEMW sub = {0};
      browser_wide(cells[c], text, 512);
      sub.iSubItem = c + 1;
      sub.pszText = text;
      SendMessageW(list, LVM_SETITEMTEXTW, (WPARAM)row, (LPARAM)&sub);
    }
  }
  if (ListView_GetItemCount(list)) {
    ListView_SetItemState(list, select, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_EnsureVisible(list, select, FALSE);
  }
  SendMessageW(list, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(list, NULL, TRUE);
  browser_details();
}
/* Every control moved in one batch (DeferWindowPos), each painted once. */
static void browser_layout(HWND w) {
  RECT r;
  GetClientRect(w, &r);
  int width = r.right - 24, bottom = r.bottom, top, area_bottom, list_bottom;
  browser_split_area(w, &top, &area_bottom, &list_bottom);
  struct { int id, x, y, cx, cy; } place[] = {
    {BR_SHOW, 12, 15, 44, 22}, {BR_FILTER, 60, 11, 190, 200}, {BR_FIND, 266, 15, 54, 22},
    {BR_SEARCH, 322, 11, width - 310, 26}, {BR_LIST, 12, top, width, list_bottom - top},
    {BR_DETAILS, 12, list_bottom + BROWSER_SPLIT_GAP, width, area_bottom - list_bottom - BROWSER_SPLIT_GAP},
    {BR_MANUAL, 12, bottom - 40, 250, 30}, {BR_SELECT, r.right - 12 - 196, bottom - 40, 94, 30},
    {BR_CANCEL, r.right - 12 - 94, bottom - 40, 94, 30}};
  HDWP batch = BeginDeferWindowPos((int)(sizeof place / sizeof place[0]));
  for (size_t k = 0; batch && k < sizeof place / sizeof place[0]; k++)
    batch = DeferWindowPos(batch, GetDlgItem(w, place[k].id), NULL, place[k].x, place[k].y, place[k].cx, place[k].cy,
                           SWP_NOZORDER | SWP_NOACTIVATE);
  if (batch) EndDeferWindowPos(batch);
  else  /* out of memory: one at a time */
    for (size_t k = 0; k < sizeof place / sizeof place[0]; k++)
      MoveWindow(GetDlgItem(w, place[k].id), place[k].x, place[k].y, place[k].cx, place[k].cy, TRUE);
  /* the splitter's grip: an etched line in the middle of the gap */
  RECT gap = {0, list_bottom, r.right, list_bottom + BROWSER_SPLIT_GAP};
  InvalidateRect(w, &gap, TRUE);
}
/* The splitter moved to y (client coordinates): the list ends there. */
static void browser_split_to(HWND w, int y) {
  int top, bottom, list_bottom;
  browser_split_area(w, &top, &bottom, &list_bottom);
  int room = bottom - top - BROWSER_SPLIT_GAP;
  if (room <= 0) return;
  int split = (y - top) * 1000 / room;
  browser_split = split < 50 ? 50 : split > 950 ? 950 : split;
  browser_layout(w);
}
static void modules_fill(HWND w, int p);
static int modules_pending[5] = {-1, -1, -1, -1, -1};  /* picked in the browser, per port */
/* Select: the module goes in the port's drop-down, picked. */
static void browser_select(void) {
  int i = browser_selected(), port = module_browser_port;
  if (i < 0 || !np_module_infos[i].available) return;
  modules_recent_use(i);
  modules_pending[port] = i;
  DestroyWindow(module_browser_window);
  if (!IsWindow(module_window)) return;
  modules_fill(module_window, port);
  HWND choice = GetDlgItem(module_window, MW_CHOICE + port);
  LRESULT count = SendMessageA(choice, CB_GETCOUNT, 0, 0);
  for (LRESULT k = 0; k < count; k++)
    if (SendMessageA(choice, CB_GETITEMDATA, (WPARAM)k, 0) == i) { SendMessageA(choice, CB_SETCURSEL, (WPARAM)k, 0); break; }
  char message[160];
  snprintf(message, sizeof message, "%s is picked for port %d: Load plugs it in.", np_module_infos[i].name, port);
  modules_status(module_window, message);
  SetFocus(GetDlgItem(module_window, MW_LOAD + port));
}
static void browser_manual(void) {
  int i = browser_selected();
  if (i < 0 || !np_module_manual_site(&np_module_infos[i])) return;
  WCHAR url[256];
  browser_wide(np_module_infos[i].manual_url, url, 256);
  ShellExecuteW(module_browser_window, L"open", url, NULL, NULL, SW_SHOWNORMAL);
}
/* The columns fill the list as it opens, less its vertical
   scroll bar, so no horizontal one shows; Description takes what the other
   three leave. The scroll bar is measured at the window's DPI. */
static void browser_fit_description(HWND list) {
  typedef UINT (WINAPI *window_dpi_fn)(HWND);
  typedef int (WINAPI *metrics_dpi_fn)(int, UINT);
  HMODULE user = GetModuleHandleA("user32.dll");
  window_dpi_fn window_dpi = (window_dpi_fn)(void *)GetProcAddress(user, "GetDpiForWindow");
  metrics_dpi_fn metrics_dpi = (metrics_dpi_fn)(void *)GetProcAddress(user, "GetSystemMetricsForDpi");
  int bar = window_dpi && metrics_dpi ? metrics_dpi(SM_CXVSCROLL, window_dpi(list)) : GetSystemMetrics(SM_CXVSCROLL);
  RECT client;
  GetClientRect(list, &client);
  int rest = client.right - bar;
  for (int c = 0; c < 3; c++) rest -= ListView_GetColumnWidth(list, c);
  ListView_SetColumnWidth(list, 3, rest < 200 ? 200 : rest);
}
static LRESULT CALLBACK module_browser_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    module_browser_window = w;
    HINSTANCE instance = GetModuleHandle(NULL);
    CreateWindowW(L"STATIC", L"Show:", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, w, (HMENU)BR_SHOW, instance, NULL);
    HWND filter = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, 0, 0, 10, 10, w,
                                (HMENU)BR_FILTER, instance, NULL);
    SendMessageW(filter, CB_ADDSTRING, 0, (LPARAM)L"Third-party modules");
    SendMessageW(filter, CB_ADDSTRING, 0, (LPARAM)L"HP modules");
    SendMessageW(filter, CB_ADDSTRING, 0, (LPARAM)L"All modules");
    SendMessageW(filter, CB_SETCURSEL, 0, 0);
    CreateWindowW(L"STATIC", L"Search:", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, w, (HMENU)BR_FIND, instance, NULL);
    CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, w,
                    (HMENU)BR_SEARCH, instance, NULL);
    HWND list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT |
                                LVS_SINGLESEL | LVS_SHOWSELALWAYS, 0, 0, 10, 10, w, (HMENU)BR_LIST, instance, NULL);
    ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const WCHAR *columns[] = {L"Module Name", L"Author", L"Publish Date", L"Description"};
    /* Description is sized to the list below (browser_fit_description). */
    const int widths[] = {190, 190, 96, 418};
    for (int c = 0; c < 4; c++) {
      LVCOLUMNW column = {0};
      column.mask = LVCF_TEXT | LVCF_WIDTH;
      column.cx = widths[c];
      column.pszText = (WCHAR *)columns[c];
      SendMessageW(list, LVM_INSERTCOLUMNW, (WPARAM)c, (LPARAM)&column);
    }
    CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE |
                    ES_READONLY | ES_AUTOVSCROLL, 0, 0, 10, 10, w, (HMENU)BR_DETAILS, instance, NULL);
    CreateWindowW(L"BUTTON", L"Open manual (literature.hpcalc.org)", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, w,
                  (HMENU)BR_MANUAL, instance, NULL);
    CreateWindowW(L"BUTTON", L"Select", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 0, 0, 10, 10, w,
                  (HMENU)BR_SELECT, instance, NULL);
    CreateWindowW(L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 10, 10, w, (HMENU)BR_CANCEL, instance, NULL);
    for (HWND child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
      SendMessage(child, WM_SETFONT, (WPARAM)ui_font, FALSE);
    browser_split = browser_split_read();
    browser_layout(w);
    browser_fit_description(list);
    browser_fill();
    return 0;
  }
  if (msg == WM_SIZE) { browser_layout(w); return 0; }
  /* The splitter: the cursor, a drag with the left button, the grip. */
  if (msg == WM_SETCURSOR && (HWND)wp == w && LOWORD(lp) == HTCLIENT) {
    POINT at;
    GetCursorPos(&at);
    ScreenToClient(w, &at);
    if (browser_dragging || browser_on_splitter(w, at.y)) { SetCursor(LoadCursor(NULL, IDC_SIZENS)); return TRUE; }
  }
  if (msg == WM_LBUTTONDOWN && browser_on_splitter(w, (short)HIWORD(lp))) {
    browser_dragging = true;
    SetCapture(w);
    return 0;
  }
  if (msg == WM_MOUSEMOVE && browser_dragging) { browser_split_to(w, (short)HIWORD(lp) - BROWSER_SPLIT_GAP / 2); return 0; }
  if ((msg == WM_LBUTTONUP || msg == WM_CAPTURECHANGED) && browser_dragging) {
    browser_dragging = false;
    if (msg == WM_LBUTTONUP) ReleaseCapture();
    browser_split_save();
    return 0;
  }
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    int top, bottom, list_bottom;
    browser_split_area(w, &top, &bottom, &list_bottom);
    RECT r, grip;
    GetClientRect(w, &r);
    grip.left = r.right / 2 - 20; grip.right = r.right / 2 + 20;
    grip.top = list_bottom + BROWSER_SPLIT_GAP / 2 - 1; grip.bottom = grip.top + 2;
    DrawEdge(dc, &grip, EDGE_ETCHED, BF_TOP);
    EndPaint(w, &ps);
    return 0;
  }
  if (msg == WM_GETMINMAXINFO) {
    MINMAXINFO *info = (MINMAXINFO *)lp;
    info->ptMinTrackSize.x = 600;
    info->ptMinTrackSize.y = 420;
    return 0;
  }
  if (msg == WM_COMMAND) {
    int id = LOWORD(wp);
    if (id == BR_FILTER && HIWORD(wp) == CBN_SELCHANGE) { browser_fill(); return 0; }
    if (id == BR_SEARCH && HIWORD(wp) == EN_CHANGE) { browser_fill(); return 0; }
    if (id == BR_SELECT) { browser_select(); return 0; }
    if (id == BR_CANCEL) { DestroyWindow(w); return 0; }
    if (id == BR_MANUAL) { browser_manual(); return 0; }
  }
  if (msg == WM_NOTIFY) {
    NMHDR *h = (NMHDR *)lp;
    if (h->idFrom == BR_LIST && h->code == LVN_ITEMCHANGED) {
      NMLISTVIEW *change = (NMLISTVIEW *)lp;
      if ((change->uChanged & LVIF_STATE) && ((change->uNewState ^ change->uOldState) & LVIS_SELECTED)) browser_details();
      return 0;
    }
    if (h->idFrom == BR_LIST && h->code == NM_DBLCLK && browser_selected() >= 0) { browser_select(); return 0; }
  }
  if (msg == WM_CLOSE) { DestroyWindow(w); return 0; }
  if (msg == WM_DESTROY) {
    module_browser_window = NULL;
    if (IsWindow(module_window)) { EnableWindow(module_window, TRUE); SetForegroundWindow(module_window); }
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
/* Opens the browser for port's drop-down; the Modules window waits. */
static void module_browser_open(HWND owner, int port) {
  if (IsWindow(module_browser_window)) { SetForegroundWindow(module_browser_window); return; }
  static bool registered;
  if (!registered) {
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = module_browser_proc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = L"NonpareilModuleBrowser";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    registered = RegisterClassW(&wc) != 0;
  }
  module_browser_port = port;
  WCHAR title[64];
  browser_wide(NP_MODULE_BROWSER_TITLE, title, 64);
  RECT r = {0, 0, 940, 620};
  AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, WS_EX_DLGMODALFRAME);
  RECT o;
  GetWindowRect(owner, &o);
  HWND w = CreateWindowExW(WS_EX_DLGMODALFRAME, L"NonpareilModuleBrowser", title,
                           (WS_OVERLAPPEDWINDOW & ~WS_MINIMIZEBOX) | WS_CLIPCHILDREN, o.left + 30, o.top + 30, r.right - r.left,
                           r.bottom - r.top, owner, NULL, GetModuleHandle(NULL), NULL);
  if (!w) return;
  EnableWindow(owner, FALSE);
  ShowWindow(w, SW_SHOW);
  SetFocus(GetDlgItem(w, BR_LIST));
}
static bool module_browser_message(MSG *msg) {
  return IsWindow(module_browser_window) && IsDialogMessageW(module_browser_window, msg);
}
