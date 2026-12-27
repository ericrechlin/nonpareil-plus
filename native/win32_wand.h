/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Modeless HP-41 paper keyboard, included by win32.c. */
#include "hp41_wand.h"

enum { WAND_ENTRY = 11, WAND_NUMBER, WAND_TEXT, WAND_APPEND, WAND_TREE, WAND_STATUS,
       WAND_PROMPT, WAND_HINT };
typedef struct wand_group {
  struct wand_group *next;
  WCHAR text[128];
  bool open;
} wand_group;
static struct {
  HWND entry, tree, status;
  int dpi;
  ULONGLONG clear_at;
  bool superscripts, filtered, expand_matches;
  WCHAR selected[512], first[512];
  wand_group *groups, *matches;
  char *snapshot, *items; /* Tree item tokens point into items. */
} wand;
/* Reopening after a calculator or peripheral change keeps unscanned text. */
static wchar_t wand_draft[129];

static int wand_px(int n) { return MulDiv(n, wand.dpi, 96); }

static void wand_layout(void) {
  if (!wand.tree) return;
  RECT r;
  GetClientRect(wand_window, &r);
  int m = wand_px(8), width = r.right - 2*m, h = wand_px(26);
  int button = (width - 2*m) / 3;
  MoveWindow(GetDlgItem(wand_window, 10), m, m, width, wand_px(20), TRUE);
  MoveWindow(wand.entry, m, m + wand_px(20), width, h, TRUE);
  int prompt = 2*m+h+wand_px(20);
  MoveWindow(wand.status, m, prompt, width, wand_px(20), TRUE);
  MoveWindow(GetDlgItem(wand_window, WAND_HINT), m, prompt, width, wand_px(20), TRUE);
  MoveWindow(GetDlgItem(wand_window, WAND_PROMPT), m, prompt, width, wand_px(20), TRUE);
  for (int i = 0; i < 3; i++)
    MoveWindow(GetDlgItem(wand_window, WAND_NUMBER + i), m+i*(button+m), prompt+wand_px(20), button, h, TRUE);
  int top = prompt+wand_px(20)+(GetWindowTextLengthW(wand.entry) ? h+m : 0);
  MoveWindow(wand.tree, m, top, width, r.bottom-m-top, TRUE);
}

static void wand_entry(char *data, int size) {
  wchar_t input[129];
  GetWindowTextW(wand.entry, input, 129);
  if (!WideCharToMultiByte(CP_UTF8, 0, input, -1, data, size, NULL, NULL)) *data = 0;
}

/* The hint and scan prompt share one line with feedback. Keep the field's
   accessible label in place and never resize the tree for a message. */
static void wand_clear_status(void) {
  wand.clear_at = 0;
  SetWindowTextW(wand.status, L"");
  ShowWindow(wand.status, SW_HIDE);
  bool typing = GetWindowTextLengthW(wand.entry) != 0;
  ShowWindow(GetDlgItem(wand_window, WAND_HINT), typing ? SW_HIDE : SW_SHOWNA);
  ShowWindow(GetDlgItem(wand_window, WAND_PROMPT), typing ? SW_SHOWNA : SW_HIDE);
}

static void wand_actions(void) {
  char input[520];
  wand_entry(input, sizeof input);
  int show = *input ? SW_SHOWNA : SW_HIDE;
  wand_clear_status();
  EnableWindow(GetDlgItem(wand_window, WAND_NUMBER), np_wand_number(input).count != 0);
  for (int i = WAND_NUMBER; i <= WAND_APPEND; i++)
    ShowWindow(GetDlgItem(wand_window, i), show);
}

static void wand_forget_groups(wand_group **groups) {
  while (*groups) {
    wand_group *group = *groups;
    *groups = group->next;
    free(group);
  }
}

/* Include subgroups even when their parent is collapsed during a refresh. */
static HTREEITEM wand_next(HTREEITEM row) {
  HTREEITEM next = TreeView_GetChild(wand.tree, row);
  while (!next && row) {
    next = TreeView_GetNextSibling(wand.tree, row);
    row = TreeView_GetParent(wand.tree, row);
  }
  return next;
}

static void wand_remember(void) {
  wand_group **groups = wand.filtered ? &wand.matches : &wand.groups;
  wand_forget_groups(groups);
  HTREEITEM first = TreeView_GetFirstVisible(wand.tree), selected = TreeView_GetSelection(wand.tree);
  if (!wand.filtered) wand.first[0] = wand.selected[0] = 0;
  for (HTREEITEM row = TreeView_GetRoot(wand.tree); row; row = wand_next(row)) {
    if (row != first && row != selected && !TreeView_GetChild(wand.tree, row)) continue;
    WCHAR text[512];
    TVITEMW item = {.mask = TVIF_TEXT | TVIF_STATE, .hItem = row, .stateMask = TVIS_EXPANDED,
                    .pszText = text, .cchTextMax = ARRAYSIZE(text)};
    if (!SendMessageW(wand.tree, TVM_GETITEMW, 0, (LPARAM)&item)) continue;
    if (!wand.filtered && row == first) wcscpy(wand.first, text);
    if (!wand.filtered && row == selected) wcscpy(wand.selected, text);
    if (!TreeView_GetChild(wand.tree, row)) continue;
    wand_group *group = malloc(sizeof *group);
    if (!group) break;
    lstrcpynW(group->text, text, ARRAYSIZE(group->text));
    group->open = (item.state & TVIS_EXPANDED) != 0;
    group->next = *groups;
    *groups = group;
  }
}

static void wand_rebuild(bool edited) {
  if (!wand.tree || !app) return;
  char query[520];
  wand_entry(query, sizeof query);
  char *rows = np_wand_tree_for_font(app, query, wand.superscripts);
  if (!rows || (!edited && wand.snapshot && wand.filtered == (*query != 0) && !strcmp(wand.snapshot, rows))) { free(rows); return; }
  char *items = strdup(rows);
  if (!items) { free(rows); return; }
  if (!wand.filtered || !edited) wand_remember();
  if (edited) wand_forget_groups(&wand.matches);
  if (wand.filtered != (*query != 0)) wand_layout();
  wand.filtered = *query != 0;
  SendMessageW(wand.tree, WM_SETREDRAW, FALSE, 0);
  TreeView_DeleteAllItems(wand.tree);
  free(wand.snapshot);
  free(wand.items);
  wand.snapshot = rows;
  wand.items = items;
  HTREEITEM parents[3] = {0};
  HTREEITEM first = NULL, selected = NULL;
  bool expand[3] = {false};
  for (char *p = items; *p;) {
    int level = *p - '0';
    char *name = p + 2, *detail = strchr(name, '\t');
    *detail++ = 0;
    char *token = strchr(detail, '\t');
    *token++ = 0;
    p = strchr(token, '\n');
    *p++ = 0;
    bool group = !strcmp(token, "-");
    char text[512];
    wchar_t label[512];
    snprintf(text, sizeof text, "%s%s%s", name, *detail ? "     " : "", detail);
    MultiByteToWideChar(CP_UTF8, 0, text, -1, label, 512);
    TVINSERTSTRUCTW ins = {.hParent = level ? parents[level-1] : TVI_ROOT, .hInsertAfter = TVI_LAST};
    ins.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE;
    ins.item.pszText = label;
    ins.item.lParam = group ? 0 : (LPARAM)token;
    ins.item.stateMask = TVIS_BOLD;
    ins.item.state = group ? TVIS_BOLD : 0;
    parents[level] = (HTREEITEM)SendMessageW(wand.tree, TVM_INSERTITEMW, 0, (LPARAM)&ins);
    expand[level] = wand.filtered && wand.expand_matches;
    if (group) for (wand_group *g = wand.filtered ? wand.matches : wand.groups; g; g = g->next)
      if (!wcscmp(label, g->text)) { expand[level] = g->open; break; }
    if (!*query) {
      if (!wcscmp(label, wand.selected)) selected = parents[level];
      if (!wcscmp(label, wand.first)) first = parents[level];
    }
    if (level && expand[level-1]) {
      TreeView_Expand(wand.tree, parents[level-1], TVE_EXPAND);
      expand[level-1] = false;
    }
  }
  SendMessageW(wand.tree, WM_SETREDRAW, TRUE, 0);
  /* The tree recalculates its scroll range when redraw resumes. */
  if (selected) TreeView_SelectItem(wand.tree, selected);
  if (first) TreeView_SelectSetFirstVisible(wand.tree, first);
  InvalidateRect(wand.tree, NULL, TRUE);
}

static void wand_fill(void) { wand_rebuild(false); }

static void wand_send(const char *action) {
  char data[520];
  wand_entry(data, sizeof data);
  const char *error = np_wand_send(app, action, data);
  wchar_t text[256];
  const char *name = strchr(action, ':');
  char note[256];
  snprintf(note, sizeof note, "Scanned %s", name ? name + 1 : action);
  MultiByteToWideChar(CP_UTF8, 0, *error ? error : note, -1, text, 256);
  ShowWindow(GetDlgItem(wand_window, WAND_HINT), SW_HIDE);
  ShowWindow(GetDlgItem(wand_window, WAND_PROMPT), SW_HIDE);
  SetWindowTextW(wand.status, text);
  ShowWindow(wand.status, SW_SHOWNA);
  NotifyWinEvent(EVENT_SYSTEM_ALERT, wand.status, OBJID_CLIENT, CHILDID_SELF);
  wand.clear_at = *error ? 0 : GetTickCount64() + 3000;
}

static void wand_activate(HTREEITEM item) {
  TVITEMW node = {.mask = TVIF_PARAM, .hItem = item};
  if (!item || !SendMessageW(wand.tree, TVM_GETITEMW, 0, (LPARAM)&node)) return;
  if (node.lParam && *(const char *)node.lParam == '!') return;
  if (node.lParam) wand_send((const char *)node.lParam);
  else {
    wand_clear_status();
    TreeView_Expand(wand.tree, item, TVE_TOGGLE);
  }
}

static LRESULT CALLBACK wand_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_SIZE:
    if (wp != SIZE_MINIMIZED) wand_layout();
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){wand_px(350), wand_px(270)};
    return 0;
  case WM_NOTIFY: {
    NMHDR *h = (NMHDR *)lp;
    if (h->idFrom != WAND_TREE) break;
    if (h->code == NM_CUSTOMDRAW) {
      NMTVCUSTOMDRAW *cd = (NMTVCUSTOMDRAW *)lp;
      if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
      if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT && cd->nmcd.lItemlParam &&
          *(const char *)cd->nmcd.lItemlParam == '!')
        cd->clrText = GetSysColor(COLOR_GRAYTEXT);
      return CDRF_DODEFAULT;
    }
    if (h->code == NM_CLICK) {
      TVHITTESTINFO hit = {0};
      GetCursorPos(&hit.pt);
      ScreenToClient(wand.tree, &hit.pt);
      HTREEITEM item = TreeView_HitTest(wand.tree, &hit);
      if (item && (hit.flags & TVHT_ONITEMBUTTON)) wand_clear_status();
      if (item && (hit.flags & TVHT_ONITEM)) wand_activate(item);
    }
    if (h->code == TVN_KEYDOWN) {
      if (((NMTVKEYDOWN *)h)->wVKey == VK_RETURN) wand_activate(TreeView_GetSelection(wand.tree));
      else wand_clear_status();
    }
    break;
  }
  case WM_TIMER:
    if (!app || !sim_wand_present(app->sim)) DestroyWindow(w);
    else {
      if (wand.clear_at && GetTickCount64() >= wand.clear_at) wand_clear_status();
      wand_fill();
    }
    return 0;
  case WM_COMMAND:
    if (LOWORD(wp) == WAND_ENTRY && HIWORD(wp) == EN_CHANGE) {
      wand_actions();
      wand.expand_matches = wand.tree != NULL;
      wand_rebuild(true);
      HTREEITEM root = TreeView_GetRoot(wand.tree);
      if (wand.filtered && root) TreeView_SelectSetFirstVisible(wand.tree, root);
    }
    if (LOWORD(wp) == WAND_NUMBER) wand_send("number");
    if (LOWORD(wp) == WAND_TEXT) wand_send("text");
    if (LOWORD(wp) == WAND_APPEND) wand_send("append");
    if (LOWORD(wp) == IDCANCEL) DestroyWindow(w);
    return 0;
  case WM_DESTROY:
    KillTimer(w, 1);
    GetWindowTextW(wand.entry, wand_draft, 129);
    wand_forget_groups(&wand.groups);
    wand_forget_groups(&wand.matches);
    free(wand.snapshot);
    free(wand.items);
    memset(&wand, 0, sizeof wand);
    wand_window = NULL;
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}

static HWND wand_child(int id, const wchar_t *cls, const wchar_t *label, DWORD style) {
  HWND c = CreateWindowExW(id == WAND_TREE || id == WAND_ENTRY ? WS_EX_CLIENTEDGE : 0,
                           cls, label, WS_CHILD | WS_VISIBLE | style, 0, 0, 1, 1, wand_window,
                           (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)ui_font, FALSE);
  return c;
}

static void show_wand(HWND owner) {
  if (!app || !sim_wand_present(app->sim)) return;
  if (!wand_window) {
    WNDCLASSW cls = {.lpfnWndProc = wand_proc, .hInstance = GetModuleHandle(NULL),
                     .hCursor = LoadCursor(NULL, IDC_ARROW), .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1),
                     .lpszClassName = L"NonpareilWand"};
    RegisterClassW(&cls);
    HDC dc = GetDC(owner);
    wand.dpi = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(owner, dc);
    wand_window = tool_create(owner, NP_UX_WAND, "NonpareilWand", NULL, 140, 140,
                              wand_px(465), wand_px(515), 0, NULL);
    if (!wand_window) return;
    wand_child(10, L"STATIC", L"Search, or type your own data", SS_NOPREFIX);
    wand.entry = wand_child(WAND_ENTRY, L"EDIT", wand_draft, ES_AUTOHSCROLL | WS_TABSTOP);
    SendMessageW(wand.entry, EM_SETLIMITTEXT, 128, 0);
    wand.status = wand_child(WAND_STATUS, L"STATIC", L"", SS_NOPREFIX | SS_ENDELLIPSIS);
    wand_child(WAND_HINT, L"STATIC", L"Click a key or function below to scan it.", SS_NOPREFIX);
    wand_child(WAND_PROMPT, L"STATIC", L"Scan what you typed as:", SS_NOPREFIX);
    wand_child(WAND_NUMBER, L"BUTTON", L"Number", WS_TABSTOP);
    wand_child(WAND_TEXT, L"BUTTON", L"ALPHA text", WS_TABSTOP);
    wand_child(WAND_APPEND, L"BUTTON", L"Append to ALPHA", WS_TABSTOP);
    wand_actions();
    wand.tree = wand_child(WAND_TREE, WC_TREEVIEWW, L"", WS_TABSTOP | TVS_HASBUTTONS |
                            TVS_LINESATROOT | TVS_HASLINES | TVS_SHOWSELALWAYS);
    dc = GetDC(wand.tree);
    HGDIOBJ previous = SelectObject(dc, ui_font);
    WORD glyphs[5];
    wand.superscripts = GetGlyphIndicesW(dc, L"⁻¹²³⁴", 5, glyphs, GGI_MARK_NONEXISTING_GLYPHS) == 5;
    for (int i = 0; wand.superscripts && i < 5; i++)
      if (!glyphs[i] || glyphs[i] == 0xffff) wand.superscripts = false;
    SelectObject(dc, previous);
    ReleaseDC(wand.tree, dc);
    SendMessageW(wand.tree, TVM_SETITEMHEIGHT, wand_px(22), 0);
    wand_layout();
    SetTimer(wand_window, 1, 1000, NULL);
  }
  wand_fill();
  ShowWindow(wand_window, SW_SHOW);
  SetForegroundWindow(wand_window);
}
