/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-15C's matrices on Stack and Registers, below the
   flags: a scrolling grid of every matrix and, in Edit Mode, a box for the
   selected element. Included by win32_user_registers.h. */
enum { MATRIX_TITLE = 1000, MATRIX_GRID, MATRIX_NAME, MATRIX_EDIT, MATRIX_UNDO, MATRIX_SET };
enum { MATRIX_CELLS = 256, MATRIX_GRID_HEIGHT = 220 };
typedef struct {
  char label[12];
  wchar_t value[48];
  bool writable;
  RECT at; /* in the grid's content, pixels */
} matrix_cell;
static struct {
  struct { int columns, first, cells; wchar_t title[96]; } matrix[5];
  matrix_cell cell[MATRIX_CELLS];
  int matrices, cells;
  int selected; /* a cell, or -1 */
  bool dirty;
  uint64_t shape; /* the sizes the window is laid out for */
  int x, y, width, height, line, head, cell_width; /* scrolling and metrics */
} matrices;

static void matrix_clear(void) { matrices.matrices = matrices.cells = 0; }
/* One M or E record of the report, label and value NUL-terminated. */
static void matrix_record(char kind, const char *label, const char *value, bool writable) {
  if (kind == 'M' && matrices.matrices < 5) {
    int i = matrices.matrices++;
    matrices.matrix[i].columns = atoi(label);
    matrices.matrix[i].first = matrices.cells;
    matrices.matrix[i].cells = 0;
    MultiByteToWideChar(CP_UTF8, 0, value, -1, matrices.matrix[i].title, 96);
  } else if (kind == 'E' && matrices.matrices && matrices.cells < MATRIX_CELLS) {
    matrix_cell *c = &matrices.cell[matrices.cells++];
    matrices.matrix[matrices.matrices - 1].cells++;
    snprintf(c->label, sizeof c->label, "%s", label);
    MultiByteToWideChar(CP_UTF8, 0, value, -1, c->value, 48);
    c->writable = writable;
  }
}
/* Place every cell; the grid's content is width x height. */
static void matrix_measure(HWND grid) {
  HDC dc = GetDC(grid);
  HGDIOBJ old = SelectObject(dc, stack_panel.value_font);
  TEXTMETRICW tm;
  GetTextMetricsW(dc, &tm);
  matrices.line = tm.tmHeight + stack_px(4);
  matrices.head = stack_px(28);
  matrices.cell_width = stack_px(56);
  for (int i = 0; i < matrices.cells; i++) {
    SIZE size;
    GetTextExtentPoint32W(dc, matrices.cell[i].value, (int)wcslen(matrices.cell[i].value), &size);
    if (size.cx + stack_px(14) > matrices.cell_width)
      matrices.cell_width = size.cx + stack_px(14);
  }
  int y = 0, width = 0;
  for (int m = 0; m < matrices.matrices; m++) {
    int columns = matrices.matrix[m].columns > 0 ? matrices.matrix[m].columns : 1;
    y += matrices.line * 2; /* title and column numbers */
    for (int k = 0; k < matrices.matrix[m].cells; k++) {
      int left = matrices.head + (k % columns) * matrices.cell_width,
          top = y + (k / columns) * matrices.line;
      matrices.cell[matrices.matrix[m].first + k].at =
          (RECT){left, top, left + matrices.cell_width, top + matrices.line};
    }
    y += ((matrices.matrix[m].cells + columns - 1) / columns) * matrices.line + stack_px(6);
    if (matrices.head + columns * matrices.cell_width > width)
      width = matrices.head + columns * matrices.cell_width;
    SIZE size;
    GetTextExtentPoint32W(dc, matrices.matrix[m].title, (int)wcslen(matrices.matrix[m].title), &size);
    if (size.cx + stack_px(8) > width)
      width = size.cx + stack_px(8);
  }
  matrices.width = width;
  matrices.height = y;
  SelectObject(dc, old);
  ReleaseDC(grid, dc);
}
static void matrix_scroll_to(HWND grid, int x, int y) {
  RECT r;
  GetClientRect(grid, &r);
  int most_x = max(0, matrices.width - r.right), most_y = max(0, matrices.height - r.bottom);
  matrices.x = x < 0 ? 0 : x > most_x ? most_x : x;
  matrices.y = y < 0 ? 0 : y > most_y ? most_y : y;
  SCROLLINFO s = {sizeof s, SIF_PAGE | SIF_POS | SIF_RANGE, 0, matrices.width - 1, (UINT)r.right,
                  matrices.x, 0};
  SetScrollInfo(grid, SB_HORZ, &s, TRUE);
  s.nMax = matrices.height - 1;
  s.nPage = (UINT)r.bottom;
  s.nPos = matrices.y;
  SetScrollInfo(grid, SB_VERT, &s, TRUE);
  InvalidateRect(grid, NULL, TRUE);
}
/* The box follows the selection unless the user is typing in it. */
static void matrix_show(void) {
  HWND edit = GetDlgItem(user_stack_window, MATRIX_EDIT);
  if (!edit)
    return;
  int i = matrices.selected;
  if (i >= matrices.cells)
    i = matrices.selected = -1;
  if (i < 0)
    matrices.dirty = false;
  bool writable = stack_panel.edit_mode && i >= 0 && matrices.cell[i].writable;
  wchar_t name[16] = L"Element", old[64];
  if (i >= 0)
    MultiByteToWideChar(CP_UTF8, 0, matrices.cell[i].label, -1, name, 16);
  SetDlgItemTextW(user_stack_window, MATRIX_NAME, name);
  if (!matrices.dirty) {
    const wchar_t *value = i >= 0 ? matrices.cell[i].value : L"";
    bool was = stack_panel.updating;
    stack_panel.updating = true;
    GetWindowTextW(edit, old, 64);
    if (wcscmp(old, value))
      SetWindowTextW(edit, value);
    stack_panel.updating = was;
  }
  SendMessage(edit, EM_SETREADONLY, !writable, 0);
  EnableWindow(GetDlgItem(user_stack_window, MATRIX_SET), writable);
  EnableWindow(GetDlgItem(user_stack_window, MATRIX_UNDO), matrices.dirty);
}
static void matrix_select(HWND grid, int i, bool clicked) {
  if (i < 0 || i >= matrices.cells)
    return;
  matrices.selected = i;
  matrices.dirty = false;
  RECT r, at = matrices.cell[i].at;
  GetClientRect(grid, &r);
  int x = matrices.x, y = matrices.y;
  if (at.right - x > r.right)
    x = at.right - r.right;
  if (at.left - matrices.head < x)
    x = at.left - matrices.head;
  if (at.bottom - y > r.bottom)
    y = at.bottom - r.bottom;
  if (at.top < y)
    y = at.top - 2 * matrices.line;
  matrix_scroll_to(grid, x, y);
  matrix_show();
  HWND edit = GetDlgItem(user_stack_window, MATRIX_EDIT);
  if (clicked && edit && !(GetWindowLong(edit, GWL_STYLE) & ES_READONLY)) {
    SetFocus(edit);
    SendMessage(edit, EM_SETSEL, 0, -1);
  }
}
static void matrix_paint(HWND grid) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(grid, &ps);
  RECT r;
  GetClientRect(grid, &r);
  FillRect(dc, &r, GetSysColorBrush(COLOR_WINDOW));
  SetBkMode(dc, TRANSPARENT);
  int y = -matrices.y, pad = stack_px(4);
  for (int m = 0; m < matrices.matrices; m++) {
    int columns = matrices.matrix[m].columns > 0 ? matrices.matrix[m].columns : 1;
    SelectObject(dc, ui_font);
    SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
    TextOutW(dc, pad, y + 2, matrices.matrix[m].title, (int)wcslen(matrices.matrix[m].title));
    y += matrices.line;
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    for (int c = 0; c < columns; c++) {
      wchar_t n[8];
      swprintf(n, 8, L"%d", c + 1);
      TextOutW(dc, matrices.head + c * matrices.cell_width + pad - matrices.x, y + 2, n,
               (int)wcslen(n));
    }
    y += matrices.line;
    SelectObject(dc, stack_panel.value_font);
    for (int k = 0; k < matrices.matrix[m].cells; k++) {
      int i = matrices.matrix[m].first + k;
      RECT at = matrices.cell[i].at;
      OffsetRect(&at, -matrices.x, -matrices.y);
      if (at.bottom < 0 || at.top > r.bottom || at.right < 0 || at.left > r.right)
        continue;
      bool on = i == matrices.selected;
      if (on)
        FillRect(dc, &at, GetSysColorBrush(COLOR_HIGHLIGHT));
      SetTextColor(dc, GetSysColor(on ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
      TextOutW(dc, at.left + pad, at.top + 2, matrices.cell[i].value,
               (int)wcslen(matrices.cell[i].value));
    }
    /* Row numbers stay at the left while the grid scrolls sideways. */
    SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
    int rows = (matrices.matrix[m].cells + columns - 1) / columns;
    for (int row = 0; row < rows; row++) {
      RECT head = {0, y + row * matrices.line, matrices.head, y + (row + 1) * matrices.line};
      FillRect(dc, &head, GetSysColorBrush(COLOR_WINDOW));
      wchar_t n[8];
      swprintf(n, 8, L"%d", row + 1);
      TextOutW(dc, pad, head.top + 2, n, (int)wcslen(n));
    }
    y += rows * matrices.line + stack_px(6);
  }
  EndPaint(grid, &ps);
}
static LRESULT CALLBACK matrix_grid_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_PAINT:
    matrix_paint(w);
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_SIZE:
    matrix_scroll_to(w, matrices.x, matrices.y);
    return 0;
  case WM_VSCROLL:
  case WM_HSCROLL: {
    bool vertical = msg == WM_VSCROLL;
    SCROLLINFO s = {sizeof s, SIF_ALL, 0, 0, 0, 0, 0};
    GetScrollInfo(w, vertical ? SB_VERT : SB_HORZ, &s);
    int pos = s.nPos, step = vertical ? matrices.line : matrices.cell_width;
    switch (LOWORD(wp)) {
    case SB_LINEUP: pos -= step; break;
    case SB_LINEDOWN: pos += step; break;
    case SB_PAGEUP: pos -= (int)s.nPage; break;
    case SB_PAGEDOWN: pos += (int)s.nPage; break;
    case SB_THUMBTRACK: case SB_THUMBPOSITION: pos = s.nTrackPos; break;
    case SB_TOP: pos = 0; break;
    case SB_BOTTOM: pos = s.nMax; break;
    }
    matrix_scroll_to(w, vertical ? matrices.x : pos, vertical ? pos : matrices.y);
    return 0;
  }
  case WM_MOUSEWHEEL:
    matrix_scroll_to(w, matrices.x,
                     matrices.y - GET_WHEEL_DELTA_WPARAM(wp) * 3 * matrices.line / WHEEL_DELTA);
    return 0;
  case WM_LBUTTONDOWN: {
    SetFocus(w);
    POINT p = {(short)LOWORD(lp) + matrices.x, (short)HIWORD(lp) + matrices.y};
    for (int i = 0; i < matrices.cells; i++)
      if (PtInRect(&matrices.cell[i].at, p)) {
        matrix_select(w, i, true);
        break;
      }
    return 0;
  }
  case WM_GETDLGCODE:
    return DLGC_WANTARROWS;
  case WM_KEYDOWN: {
    int i = matrices.selected, columns = 1;
    for (int m = 0; m < matrices.matrices; m++)
      if (i >= matrices.matrix[m].first && i < matrices.matrix[m].first + matrices.matrix[m].cells)
        columns = matrices.matrix[m].columns;
    if (wp == VK_LEFT) i--;
    else if (wp == VK_RIGHT) i++;
    else if (wp == VK_UP) i -= columns;
    else if (wp == VK_DOWN) i += columns;
    else break;
    matrix_select(w, matrices.selected < 0 ? 0 : i, false);
    return 0;
  }
  }
  return DefWindowProcW(w, msg, wp, lp);
}
static HWND stack_control(int id, const wchar_t *cls, DWORD ex, DWORD style, const wchar_t *caption,
                          HFONT font);
static void matrix_create(void) {
  static bool registered;
  if (!registered) {
    WNDCLASSW cls = {.lpfnWndProc = matrix_grid_proc, .hInstance = GetModuleHandle(NULL),
                     .hCursor = LoadCursor(NULL, IDC_ARROW),
                     .lpszClassName = L"NonpareilMatrixGrid"};
    registered = RegisterClassW(&cls) != 0;
  }
  matrices.x = matrices.y = 0;
  matrices.selected = -1;
  matrices.dirty = false;
  stack_control(MATRIX_TITLE, L"STATIC", 0, 0, L"Matrices", ui_font);
  stack_control(MATRIX_GRID, L"NonpareilMatrixGrid", WS_EX_CLIENTEDGE,
                WS_VSCROLL | WS_HSCROLL | WS_TABSTOP, L"", ui_font);
  stack_control(MATRIX_NAME, L"STATIC", 0, 0, L"Element", ui_font);
  stack_control(MATRIX_EDIT, L"EDIT", WS_EX_CLIENTEDGE, ES_AUTOHSCROLL | WS_TABSTOP, L"",
                stack_panel.value_font);
  stack_control(MATRIX_UNDO, L"BUTTON", 0, BS_PUSHBUTTON | WS_TABSTOP, L"Undo", ui_font);
  stack_control(MATRIX_SET, L"BUTTON", 0, BS_PUSHBUTTON | WS_TABSTOP, L"Set", ui_font);
}
/* The grid's height, at 96 dpi: all of it, up to a limit that scrolls. */
static int matrix_grid_height(void) {
  int all = MulDiv(matrices.height, 96, stack_panel.scale) + 24;
  return all < MATRIX_GRID_HEIGHT ? all : MATRIX_GRID_HEIGHT;
}
