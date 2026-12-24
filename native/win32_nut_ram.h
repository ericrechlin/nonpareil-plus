/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included by the owning UI translation unit (win32.c).
 *
 * The Nut RAM Editor, after NutEmPC's RAM View. A tree of
 * groups from the highest address down; runs of empty registers are listed
 * but collapsed. Clicking a register edits its seven bytes in place: Enter
 * or clicking away saves, Esc cancels. Module RAM pages
 * follow, collapsed, in rows of eight words edited the same way. */
enum { NUT_RAM_TREE = 1, NUT_RAM_HINT = 2, NUT_RAM_START_EDIT = WM_APP + 41,
       NUT_RAM_ERROR = WM_APP + 42, NUT_RAM_REGISTER_TAG = 0x10000,
       /* A word row: the tag, the block from bit 17 and the address below. */
       NUT_RAM_WORDS_TAG = 0x40000000, NUT_RAM_BLOCK_SHIFT = 17 };
static HWND nut_ram_window;
static struct {
  HWND tree, hint;
  int scale;
  char *signature;           /* np_nut_ram_text of the shown tree */
  np_nut_ram_node *nodes;
  HTREEITEM *items;
  size_t count;
  char error[256];
  WNDPROC edit_proc;         /* the tree's own in-place edit */
  bool cancelled;
  bool editing;              /* one TVN_ENDLABELEDIT per edit, however many arrive */
} nut_ram;

static int nut_ram_px(int n) { return MulDiv(n, nut_ram.scale, 96); }

static LPARAM nut_ram_param(const np_nut_ram_node *n) {
  if (n->kind == NP_NUT_RAM_REGISTER)
    return (LPARAM)(NUT_RAM_REGISTER_TAG | n->address);
  if (n->kind == NP_NUT_RAM_WORDS)
    return (LPARAM)(NUT_RAM_WORDS_TAG | (unsigned)n->block << NUT_RAM_BLOCK_SHIFT | (n->address & 0xffff));
  return 0;
}
static bool nut_ram_editable(LPARAM p) { return p & (NUT_RAM_REGISTER_TAG | NUT_RAM_WORDS_TAG); }

static void nut_ram_item_text(const np_nut_ram_node *n, wchar_t *out, int size) {
  char text[320];
  if (n->kind == NP_NUT_RAM_WORDS) {
    char words[40];
    np_nut_ram_words_text(n->words, words);
    snprintf(text, sizeof text, "%04X: %s", n->address & 0xffff, words);
  } else if (n->kind == NP_NUT_RAM_REGISTER) {
    char bytes[24];
    np_nut_ram_bytes(n->value, bytes);
    snprintf(text, sizeof text, "%0*X: %s%s%s", np_nut_ram_digits(app), n->address, bytes,
             n->label[0] ? "   " : "", n->label);
  } else
    snprintf(text, sizeof text, "%s", n->label);
  if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, out, size))
    out[0] = 0;
}

/* Expansion is remembered by title so a rebuild (a new DIM, SIZE or module)
   keeps what the user opened or closed. */
static bool nut_ram_expanded(const char *label, char kind, const np_nut_ram_node *old,
                             const HTREEITEM *items, size_t count) {
  for (size_t i = 0; old && i < count; i++)
    if (old[i].kind == kind && !strcmp(old[i].label, label))
      return TreeView_GetItemState(nut_ram.tree, items[i], TVIS_EXPANDED) & TVIS_EXPANDED;
  return kind == NP_NUT_RAM_GROUP;
}

static void nut_ram_refresh(bool force) {
  if (!nut_ram_window || !app || TreeView_GetEditControl(nut_ram.tree))
    return;
  char *text = np_nut_ram_text(app);
  if (!text)
    text = strdup("");
  if (!force && nut_ram.signature && text && !strcmp(text, nut_ram.signature)) {
    free(text);
    return;
  }
  size_t count = 0;
  np_nut_ram_node *nodes = np_nut_ram_read(app, &count);
  bool same = nodes && nut_ram.nodes && count == nut_ram.count;
  for (size_t i = 0; same && i < count; i++)
    same = nodes[i].kind == nut_ram.nodes[i].kind && nodes[i].depth == nut_ram.nodes[i].depth &&
           nodes[i].address == nut_ram.nodes[i].address && nodes[i].block == nut_ram.nodes[i].block &&
           (nodes[i].kind == NP_NUT_RAM_REGISTER || nodes[i].kind == NP_NUT_RAM_WORDS ||
            !strcmp(nodes[i].label, nut_ram.nodes[i].label));
  wchar_t w[320];
  if (same) {
    /* Values changed: update the rows in place. */
    for (size_t i = 0; i < count; i++)
      if (nodes[i].value != nut_ram.nodes[i].value || strcmp(nodes[i].label, nut_ram.nodes[i].label) ||
          memcmp(nodes[i].words, nut_ram.nodes[i].words, sizeof nodes[i].words)) {
        nut_ram_item_text(&nodes[i], w, 320);
        TVITEMW item = {.mask = TVIF_TEXT, .hItem = nut_ram.items[i], .pszText = w};
        SendMessageW(nut_ram.tree, TVM_SETITEMW, 0, (LPARAM)&item);
      }
    free(nut_ram.nodes);
    nut_ram.nodes = nodes;
  } else {
    HTREEITEM *items = nodes && count ? calloc(count, sizeof *items) : NULL;
    LPARAM selected = 0;
    HTREEITEM sel = TreeView_GetSelection(nut_ram.tree);
    if (sel) {
      TVITEMW item = {.mask = TVIF_PARAM, .hItem = sel};
      SendMessageW(nut_ram.tree, TVM_GETITEMW, 0, (LPARAM)&item);
      if (nut_ram_editable(item.lParam)) selected = item.lParam;
    }
    bool *open = count ? calloc(count, sizeof *open) : NULL;
    for (size_t i = 0; open && i < count; i++)
      open[i] = nodes[i].kind != NP_NUT_RAM_REGISTER && nodes[i].kind != NP_NUT_RAM_WORDS &&
                nut_ram_expanded(nodes[i].label, nodes[i].kind, nut_ram.nodes, nut_ram.items, nut_ram.count);
    SendMessageW(nut_ram.tree, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(nut_ram.tree);
    HTREEITEM parent[3] = {TVI_ROOT, TVI_ROOT, TVI_ROOT}, select = NULL;
    for (size_t i = 0; items && i < count; i++) {
      nut_ram_item_text(&nodes[i], w, 320);
      int depth = nodes[i].depth < 0 ? 0 : nodes[i].depth > 2 ? 2 : nodes[i].depth;
      TVINSERTSTRUCTW in = {.hParent = parent[depth], .hInsertAfter = TVI_LAST};
      in.item.mask = TVIF_TEXT | TVIF_PARAM;
      in.item.pszText = w;
      in.item.lParam = nut_ram_param(&nodes[i]);
      if (nodes[i].kind == NP_NUT_RAM_GROUP || nodes[i].kind == NP_NUT_RAM_MODULE) {
        in.item.mask |= TVIF_STATE;
        in.item.stateMask = TVIS_BOLD;
        in.item.state = TVIS_BOLD;
      }
      items[i] = (HTREEITEM)SendMessageW(nut_ram.tree, TVM_INSERTITEMW, 0, (LPARAM)&in);
      if (depth < 2)
        parent[depth + 1] = items[i];
      if (selected && in.item.lParam == selected)
        select = items[i];
    }
    for (size_t i = 0; items && open && i < count; i++)
      if (open[i])
        TreeView_Expand(nut_ram.tree, items[i], TVE_EXPAND);
    if (select)
      TreeView_SelectItem(nut_ram.tree, select);
    SendMessageW(nut_ram.tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(nut_ram.tree, NULL, TRUE);
    free(open);
    free(nut_ram.nodes);
    free(nut_ram.items);
    nut_ram.nodes = nodes;
    nut_ram.items = items;
    nut_ram.count = items ? count : 0;
  }
  free(nut_ram.signature);
  nut_ram.signature = text;
}

/* Esc cancels whatever the common control passes back with it. */
static LRESULT CALLBACK nut_ram_edit_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if ((msg == WM_KEYDOWN && wp == VK_ESCAPE) || (msg == WM_CHAR && wp == 27))
    nut_ram.cancelled = true;
  return CallWindowProcW(nut_ram.edit_proc, w, msg, wp, lp);
}

/* The hint takes the height of its text at the window's width: one line,
   or two when the window is too narrow for one. */
static void nut_ram_layout(void) {
  RECT c;
  GetClientRect(nut_ram_window, &c);
  int margin = nut_ram_px(4), width = c.right - nut_ram_px(16);
  wchar_t text[160];
  GetWindowTextW(nut_ram.hint, text, 160);
  RECT r = {0, 0, width > 1 ? width : 1, 0};
  HDC dc = GetDC(nut_ram.hint);
  HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessageW(nut_ram.hint, WM_GETFONT, 0, 0));
  DrawTextW(dc, text, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
  SelectObject(dc, old);
  ReleaseDC(nut_ram.hint, dc);
  int hint = margin + r.bottom + margin;
  MoveWindow(nut_ram.hint, nut_ram_px(8), margin, width, r.bottom, TRUE);
  MoveWindow(nut_ram.tree, 0, hint, c.right, c.bottom - hint, TRUE);
}

static LRESULT nut_ram_notify(NMHDR *h) {
  if (h->idFrom != NUT_RAM_TREE)
    return 0;
  switch (h->code) {
  case NM_CLICK: {
    /* A click on a register edits it at once (NutEmPC needs a second). */
    TVHITTESTINFO hit = {0};
    GetCursorPos(&hit.pt);
    ScreenToClient(nut_ram.tree, &hit.pt);
    HTREEITEM item = TreeView_HitTest(nut_ram.tree, &hit);
    if (item && (hit.flags & TVHT_ONITEM)) {
      TVITEMW t = {.mask = TVIF_PARAM, .hItem = item};
      SendMessageW(nut_ram.tree, TVM_GETITEMW, 0, (LPARAM)&t);
      if (nut_ram_editable(t.lParam)) {
        TreeView_SelectItem(nut_ram.tree, item);
        PostMessageW(nut_ram_window, NUT_RAM_START_EDIT, 0, (LPARAM)item);
      }
    }
    return 0;
  }
  case TVN_KEYDOWN:
    /* Enter or F2 edits the selected register, like NutEmPC. */
    if (((NMTVKEYDOWN *)h)->wVKey == VK_RETURN || ((NMTVKEYDOWN *)h)->wVKey == VK_F2) {
      HTREEITEM item = TreeView_GetSelection(nut_ram.tree);
      if (item) PostMessageW(nut_ram_window, NUT_RAM_START_EDIT, 0, (LPARAM)item);
    }
    return 0;
  case TVN_BEGINLABELEDITW: {
    NMTVDISPINFOW *d = (NMTVDISPINFOW *)h;
    if (!nut_ram_editable(d->item.lParam))
      return TRUE; /* groups and runs are not edited */
    char bytes[40];
    wchar_t w[40];
    if (d->item.lParam & NUT_RAM_WORDS_TAG) {
      uint16_t words[NP_NUT_RAM_ROW_WORDS];
      if (!np_nut_ram_row(app, (int)((d->item.lParam & ~NUT_RAM_WORDS_TAG) >> NUT_RAM_BLOCK_SHIFT),
                          (unsigned)(d->item.lParam & 0xffff), words))
        return TRUE;
      np_nut_ram_words_text(words, bytes);
    } else {
      uint64_t value = 0;
      if (!sim_read_ram(app->sim, (addr_t)(d->item.lParam & 0xffff), &value))
        return TRUE;
      np_nut_ram_bytes(value, bytes);
    }
    MultiByteToWideChar(CP_UTF8, 0, bytes, -1, w, 40);
    HWND edit = TreeView_GetEditControl(nut_ram.tree);
    nut_ram.cancelled = false;
    nut_ram.editing = true;
    nut_ram.edit_proc = (WNDPROC)SetWindowLongPtrW(edit, GWLP_WNDPROC, (LONG_PTR)nut_ram_edit_proc);
    SetWindowTextW(edit, w);
    SendMessageW(edit, EM_LIMITTEXT, 64, 0);
    SendMessageW(edit, EM_SETSEL, 0, -1);
    return FALSE;
  }
  case TVN_ENDLABELEDITW: {
    NMTVDISPINFOW *d = (NMTVDISPINFOW *)h;
    if (!nut_ram.editing)
      return FALSE;
    nut_ram.editing = false;
    if (!d->item.pszText || nut_ram.cancelled || !app)
      return FALSE; /* Esc */
    char text[128], why[256] = "";
    WideCharToMultiByte(CP_UTF8, 0, d->item.pszText, -1, text, sizeof text, NULL, NULL);
    bool saved = d->item.lParam & NUT_RAM_WORDS_TAG
                     ? np_nut_ram_set_words(app, (int)((d->item.lParam & ~NUT_RAM_WORDS_TAG) >> NUT_RAM_BLOCK_SHIFT),
                                            (unsigned)(d->item.lParam & 0xffff), text, why, sizeof why)
                     : np_nut_ram_set(app, (unsigned)(d->item.lParam & 0xffff), text, why, sizeof why);
    if (!saved) {
      snprintf(nut_ram.error, sizeof nut_ram.error, "%s", why);
      PostMessageW(nut_ram_window, NUT_RAM_ERROR, 0, 0);
    } else
      app->dirty = true;
    PostMessageW(nut_ram_window, WM_TIMER, 0, 0);
    return FALSE; /* the refresh draws the stored value */
  }
  }
  return 0;
}

static LRESULT CALLBACK nut_ram_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_SIZE:
    if (wp != SIZE_MINIMIZED) nut_ram_layout();
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){nut_ram_px(300), nut_ram_px(240)};
    return 0;
  case WM_NOTIFY:
    return nut_ram_notify((NMHDR *)lp);
  case WM_TIMER:
    nut_ram_refresh(true);
    return 0;
  case NUT_RAM_START_EDIT:
    SetFocus(nut_ram.tree);
    TreeView_EditLabel(nut_ram.tree, (HTREEITEM)lp);
    return 0;
  case NUT_RAM_ERROR: {
    wchar_t text[256];
    MultiByteToWideChar(CP_UTF8, 0, nut_ram.error, -1, text, 256);
    MessageBoxW(w, text, L"Nut RAM Editor", MB_OK | MB_ICONWARNING);
    return 0;
  }
  case WM_DESTROY:
    free(nut_ram.signature);
    free(nut_ram.nodes);
    free(nut_ram.items);
    memset(&nut_ram, 0, sizeof nut_ram);
    nut_ram_window = NULL;
    return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}

static void show_nut_ram(HWND owner) {
  if (!nut_ram_window) {
    WNDCLASSW cls = {.lpfnWndProc = nut_ram_proc, .hInstance = GetModuleHandle(NULL),
                     .hCursor = LoadCursor(NULL, IDC_ARROW), .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1),
                     .lpszClassName = L"NonpareilNutRam"};
    RegisterClassW(&cls);
    HDC dc = GetDC(owner);
    nut_ram.scale = GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(owner, dc);
    nut_ram_window = CreateWindowExW(np_ux_tool_ex_style(), L"NonpareilNutRam", L"Nut RAM Editor",
                                     (DWORD)np_ux_tool_style(np_ux_tools[NP_UX_NUT_RAM].frame), 140, 140,
                                     nut_ram_px(600), nut_ram_px(620), owner, NULL, GetModuleHandle(NULL), NULL);
    if (!nut_ram_window) return;
    nut_ram.hint = CreateWindowExW(0, L"STATIC",
                                   L"Click a row to edit it. Enter or clicking away saves; Esc cancels.",
                                   WS_CHILD | WS_VISIBLE, 0, 0, 1, 1, nut_ram_window, (HMENU)NUT_RAM_HINT,
                                   GetModuleHandle(NULL), NULL);
    SendMessageW(nut_ram.hint, WM_SETFONT, (WPARAM)ui_font, FALSE);
    nut_ram.tree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | TVS_HASBUTTONS | TVS_HASLINES |
                                       TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_EDITLABELS,
                                   0, 0, 1, 1, nut_ram_window, (HMENU)NUT_RAM_TREE, GetModuleHandle(NULL), NULL);
    SendMessageW(nut_ram.tree, WM_SETFONT, (WPARAM)listing_font, FALSE);
    nut_ram_layout();
  }
  nut_ram_refresh(true);
  ShowWindow(nut_ram_window, SW_SHOW);
  SetForegroundWindow(nut_ram_window);
}
