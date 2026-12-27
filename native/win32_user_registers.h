/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included by the owning UI translation unit. IDs are local to this window. */
/* The HP-15C in Complex mode has ten stack rows: X to T, LAST X and their imaginary parts. */
enum { STACK_ROWS = 10 };
enum { STACK_LIST = 1, STACK_STORAGE_TITLE, STACK_FLAGS_TITLE, STACK_NOTE, STACK_COPY,
       STACK_REG_EDIT, STACK_REG_SET, STACK_EDIT_MODE,
       STACK_LABEL = 10, STACK_EDIT = 20, STACK_FLAG = 30, STACK_COLUMN = 90, STACK_ROW = 100,
       STACK_SET = 120, STACK_UNDO = 130, STACK_REGISTER_ROWS = 512 };
/* The fields are editable. Each stack edit has Set, and
   Undo while it differs from the calculator; flags toggle when clicked; the
   selected register is edited below the list.
   Only in Edit Mode (the checkbox beside Copy to
   Clipboard, off by default and remembered). Without it the stack is read
   only, Undo, Set and the register editor are gone, the window is narrower
   and the list takes the editor's place. In Edit Mode each Undo is always
   shown, enabled while its field differs from the calculator. */
static struct {
  char *report;
  HFONT value_font;
  int stack, flags, scale, first_flag, list_width, registers;
  bool grid, storage, updating, edit_mode;
  int note; /* its lines, 0 for none */
  bool stack_dirty[STACK_ROWS], register_dirty;
  unsigned owner;            /* calculator_number of the calculator the fields belong to */
  char stack_label[STACK_ROWS][32], flag_label[64][8], (*register_label)[32];
  bool stack_writable[STACK_ROWS], flag_writable[64], *register_writable;
  SIZE minimum;
  HWND tips;                 /* each flag's purpose (flag_info.h) */
} stack_panel;

static int stack_px(int n) { return MulDiv(n, stack_panel.scale, 96); }
#include "win32_matrices.h"

/* Edit Mode is remembered in HKCU\Software\NonpareilPlus\StackEditMode. */
static bool stack_edit_mode_load(void) {
  HKEY key;
  DWORD value = 0, type = 0, size = sizeof value;
  if (RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus",0,KEY_QUERY_VALUE,&key) != ERROR_SUCCESS)
    return false;
  bool on = RegQueryValueExA(key,"StackEditMode",NULL,&type,(BYTE*)&value,&size) == ERROR_SUCCESS &&
            type == REG_DWORD && size == sizeof value && value == 1;
  RegCloseKey(key);
  return on;
}
static void stack_edit_mode_save(bool on) {
  HKEY key;
  DWORD value = on;
  if (RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL) == ERROR_SUCCESS) {
    RegSetValueExA(key,"StackEditMode",0,REG_DWORD,(BYTE*)&value,sizeof value);
    RegCloseKey(key);
  }
}

/* Hovering a flag shows what the calculator uses it for,
   from the owner's handbook, or "User Flag". */
static void stack_flag_tip(HWND control, const char *label) {
  np_flag_info info;
  if (!app || !np_flag_describe(app, np_flag_number(label), &info))
    return;
  if (!stack_panel.tips) {
    stack_panel.tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP,
                                       CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                                       user_stack_window, NULL, GetModuleHandle(NULL), NULL);
    SendMessageW(stack_panel.tips, TTM_SETMAXTIPWIDTH, 0, stack_px(360));
    SendMessageW(stack_panel.tips, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);
  }
  wchar_t text[640];
  MultiByteToWideChar(CP_UTF8, 0, info.purpose, -1, text, 640);
  TOOLINFOW tip = {.cbSize = sizeof tip, .uFlags = TTF_IDISHWND | TTF_SUBCLASS, .hwnd = user_stack_window,
                   .uId = (UINT_PTR)control, .lpszText = text};
  SendMessageW(stack_panel.tips, TTM_ADDTOOLW, 0, (LPARAM)&tip);
}
/* Flags with side effects, and the calculator's internal flags, ask first
   (No is the default). */
static bool stack_flag_confirmed(const char *label, bool set) {
  char question[1024];
  if (!app || !np_flag_question(app, np_flag_number(label), set, question, sizeof question))
    return true;
  wchar_t text[1024];
  MultiByteToWideChar(CP_UTF8, 0, question, -1, text, 1024);
  const unsigned asked = calculator_number;   /* see ask_calculator */
  return MessageBoxW(user_stack_window, text, L"Stack and Registers",
                     MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES && asked == calculator_number;
}

static HWND stack_control(int id, const wchar_t *cls, DWORD ex, DWORD style,
                          const wchar_t *caption, HFONT font) {
  HWND child = CreateWindowExW(ex, cls, caption, WS_CHILD | WS_VISIBLE | style,
                               0, 0, 1, 1, user_stack_window, (HMENU)(INT_PTR)id,
                               GetModuleHandle(NULL), NULL);
  SendMessageW(child, WM_SETFONT, (WPARAM)font, FALSE);
  return child;
}

static void stack_move(int id, int x, int y, int width, int height) {
  MoveWindow(GetDlgItem(user_stack_window,id), stack_px(x), stack_px(y),
             stack_px(width), stack_px(height), TRUE);
}

/* The left column determines the full client height including the last
   row of flags. Only the list expands vertically. fit sizes the window to
   its contents; keep_extra keeps the width the user added beyond the
   minimum (Edit Mode changing the minimum). */
enum { STACK_KEEP_SIZE, STACK_FIT, STACK_KEEP_EXTRA };
/* The width of the stack's label column, in the 96 dpi units of the layout: 46, which holds LAST X, or as
   wide as the longest label ("Accumulator", "Auto decimal") needs in the window's font. */
static int stack_label_width(void) {
  int width = 46;
  HDC dc = GetDC(user_stack_window);
  HFONT old = (HFONT)SelectObject(dc, ui_font);
  for (int i = 0; i < stack_panel.stack; i++) {
    wchar_t label[64];
    SIZE size;
    if (!MultiByteToWideChar(CP_UTF8, 0, stack_panel.stack_label[i], -1, label, 64) ||
        !GetTextExtentPoint32W(dc, label, (int)wcslen(label), &size))
      continue;
    int need = MulDiv(size.cx, 96, stack_panel.scale) + 6;
    if (need > width) width = need;
  }
  SelectObject(dc, old);
  ReleaseDC(user_stack_window, dc);
  return width;
}
static void stack_layout(int how) {
  bool fit = how == STACK_FIT, edit_mode = stack_panel.edit_mode;
  int label = stack_label_width(), x0 = 12 + label + 2;
  int y = 12, edit = stack_panel.grid ? 242 : 204, left = edit + label + 2 + (edit_mode ? 104 : 0);
  if (left < 150+10+96) left = 150+10+96; /* Copy to Clipboard and Edit Mode */
  for (int i = 0; i < stack_panel.stack; i++) {
    stack_move(STACK_LABEL+i, 12, y+4, label, 22);
    bool alpha = !strcmp(stack_panel.stack_label[i], "Alpha");
    stack_move(STACK_EDIT+i, x0, y, alpha && edit_mode ? edit+104 : edit, 24);
    stack_move(STACK_UNDO+i, x0+edit+4, y, 52, 24);
    stack_move(STACK_SET+i, x0+edit+60, y, 44, 24);
    y += 30;
  }
  if (stack_panel.note) {
    stack_move(STACK_NOTE, 12, y, left, 6+16*stack_panel.note);
    y += 6+16*stack_panel.note;
  }
  if (stack_panel.flags) {
    stack_move(STACK_FLAGS_TITLE, 12, y+4, left, 20);
    y += 28;
    if (stack_panel.grid) {
      for (int i = 0; i < 10; i++)
        stack_move(STACK_COLUMN+i, 44+i*26, y, 16, 20);
      y += 22;
      for (int i = 0; i < (stack_panel.flags+9)/10; i++)
        stack_move(STACK_ROW+i, 12, y+22*i, 28, 20);
    }
    int cols = stack_panel.grid ? 10 : 5;
    for (int i = 0; i < stack_panel.flags; i++)
      stack_move(STACK_FLAG+i, stack_panel.grid ? 45+i%cols*26 : 12+i%cols*48,
                 y+22*(i/cols), stack_panel.grid ? 16 : 44, 19);
    y += 22*((stack_panel.flags+cols-1)/cols);
  }
  if (matrices.matrices) {
    int height = matrix_grid_height();
    stack_move(MATRIX_TITLE, 12, y+4, left, 20);
    stack_move(MATRIX_GRID, 12, y+26, left, height);
    y += 26+height+4;
    if (edit_mode) {
      stack_move(MATRIX_NAME, 12, y+4, 46, 22);
      stack_move(MATRIX_EDIT, 60, y, left-48-112, 24);
      stack_move(MATRIX_UNDO, 12+left-108, y, 56, 24);
      stack_move(MATRIX_SET, 12+left-48, y, 48, 24);
      y += 28;
    }
  }
  stack_move(STACK_COPY, 12, y+10, 150, 26);
  stack_move(STACK_EDIT_MODE, 12+150+10, y+13, 96, 20);
  y += 42;
  int list_x = 12+left+16;
  int client_width = stack_panel.storage ? stack_px(list_x)+stack_panel.list_width+stack_px(12)
                                         : stack_px(left+24);
  int minimum_width = stack_px(stack_panel.storage ? list_x+196+12 : left+24);
  if (stack_panel.storage && y < 200) y = 200; /* room for the list and its editor */
  RECT frame = {0, 0, minimum_width, stack_px(y+8)};
  AdjustWindowRectEx(&frame, GetWindowLong(user_stack_window,GWL_STYLE), FALSE,
                     GetWindowLong(user_stack_window,GWL_EXSTYLE));
  SIZE was = stack_panel.minimum;
  stack_panel.minimum = (SIZE){frame.right-frame.left, frame.bottom-frame.top};
  RECT current;
  GetWindowRect(user_stack_window, &current);
  int width = current.right-current.left, height = current.bottom-current.top;
  if (how == STACK_KEEP_EXTRA && was.cx)
    width = stack_panel.minimum.cx + max(0, width-was.cx);
  if (fit || how == STACK_KEEP_EXTRA || width < stack_panel.minimum.cx || height < stack_panel.minimum.cy)
    SetWindowPos(user_stack_window, NULL, 0, 0,
                 fit ? stack_panel.minimum.cx + max(0, client_width-minimum_width) : max(width, stack_panel.minimum.cx),
                 fit || height < stack_panel.minimum.cy ? stack_panel.minimum.cy : height,
                 SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
  if (stack_panel.storage) {
    RECT r;
    GetClientRect(user_stack_window, &r);
    int x = stack_px(list_x), w = r.right-x-stack_px(12);
    MoveWindow(GetDlgItem(user_stack_window,STACK_STORAGE_TITLE), x, stack_px(12), w, stack_px(20), TRUE);
    /* Without Edit Mode the list takes the editor's place. */
    MoveWindow(GetDlgItem(user_stack_window,STACK_LIST), x, stack_px(36), w,
               r.bottom-stack_px(edit_mode ? 84 : 48), TRUE);
    MoveWindow(GetDlgItem(user_stack_window,STACK_REG_EDIT), x, r.bottom-stack_px(38), w-stack_px(50), stack_px(26), TRUE);
    MoveWindow(GetDlgItem(user_stack_window,STACK_REG_SET), x+w-stack_px(44), r.bottom-stack_px(38), stack_px(44), stack_px(26), TRUE);
  }
}

static void refresh_user_stack(void);
/* The value of storage record index (the list's order) in the last report. */
static bool stack_register_value(int index, wchar_t *out, int size) {
  int i = 0;
  for (char *p = stack_panel.report ? strstr(stack_panel.report, "\nR\t") : NULL; p; p = strstr(p+1, "\nR\t"), i++) {
    if (i != index) continue;
    char *value = strchr(p+3,'\t'), *end = value ? strchr(value,'\n') : NULL;
    if (!end) return false;
    int n = MultiByteToWideChar(CP_UTF8,0,value+1,(int)(end-value-1),out,size-1);
    out[n > 0 ? n : 0] = 0;
    return true;
  }
  return false;
}
/* The editor below the list follows the selection unless the user is typing. */
static void stack_register_show(void) {
  HWND edit = GetDlgItem(user_stack_window,STACK_REG_EDIT);
  if (!edit || stack_panel.register_dirty) return;
  int sel = (int)SendDlgItemMessage(user_stack_window,STACK_LIST,LB_GETCURSEL,0,0);
  wchar_t value[192] = L"";
  bool selected = sel >= 0 && stack_register_value(sel,value,192);
  bool writable = stack_panel.edit_mode && selected && sel < stack_panel.registers &&
                  stack_panel.register_writable[sel];
  bool was = stack_panel.updating;
  stack_panel.updating = true;
  wchar_t old[192];
  GetWindowTextW(edit,old,192);
  if (wcscmp(old,value)) SetWindowTextW(edit,value);
  stack_panel.updating = was;
  SendMessage(edit,EM_SETREADONLY,!writable,0);
  EnableWindow(GetDlgItem(user_stack_window,STACK_REG_SET),writable);
}
/* Re-read everything now: the next refresh rebuilds no layout. */
static void stack_reread(void) {
  free(stack_panel.report);
  stack_panel.report = strdup("");
  refresh_user_stack();
}
static void stack_error(const char *message) {
  wchar_t text[256];
  MultiByteToWideChar(CP_UTF8,0,message,-1,text,256);
  MessageBoxW(user_stack_window,text,L"Stack and Registers",MB_OK|MB_ICONERROR);
}
/* Set (or Enter) on stack row i, or on the selected register (i < 0). */
static void stack_set(int i) {
  if (!app || !stack_panel.edit_mode) return;
  char text[512], message[160];
  wchar_t wide[256];
  int sel = -1;
  if (i >= 0) {
    if (i >= stack_panel.stack || !stack_panel.stack_writable[i]) return;
    GetDlgItemTextW(user_stack_window,STACK_EDIT+i,wide,256);
  } else {
    sel = (int)SendDlgItemMessage(user_stack_window,STACK_LIST,LB_GETCURSEL,0,0);
    if (sel < 0 || sel >= stack_panel.registers || !stack_panel.register_writable[sel]) return;
    GetDlgItemTextW(user_stack_window,STACK_REG_EDIT,wide,256);
  }
  WideCharToMultiByte(CP_UTF8,0,wide,-1,text,sizeof text,NULL,NULL);
  if (!np_register_set(app, i >= 0 ? 'S' : 'R', i >= 0 ? stack_panel.stack_label[i] : stack_panel.register_label[sel],
                       text, message, sizeof message)) {
    stack_error(message);
    return;
  }
  if (i >= 0) {
    stack_panel.stack_dirty[i] = false;
    EnableWindow(GetDlgItem(user_stack_window,STACK_UNDO+i),FALSE);
  } else
    stack_panel.register_dirty = false;
  stack_reread();
}
static void stack_undo(int i) {
  stack_panel.stack_dirty[i] = false;
  EnableWindow(GetDlgItem(user_stack_window,STACK_UNDO+i),FALSE);
  stack_reread();
}
/* Show or hide the editing controls for Edit Mode. Leaving it drops any
   edit not yet Set. */
static void stack_apply_edit_mode(void) {
  bool on = stack_panel.edit_mode;
  for (int i = 0; i < stack_panel.stack && i < STACK_ROWS; i++) {
    if (!on) stack_panel.stack_dirty[i] = false;
    SendDlgItemMessage(user_stack_window,STACK_EDIT+i,EM_SETREADONLY,!(on && stack_panel.stack_writable[i]),0);
    HWND undo = GetDlgItem(user_stack_window,STACK_UNDO+i);
    EnableWindow(undo,stack_panel.stack_dirty[i]);
    int show = on && strcmp(stack_panel.stack_label[i], "Alpha") ? SW_SHOW : SW_HIDE;
    ShowWindow(undo,show);
    ShowWindow(GetDlgItem(user_stack_window,STACK_SET+i),show);
  }
  if (!on) stack_panel.register_dirty = matrices.dirty = false;
  for (int id = MATRIX_NAME; id <= MATRIX_SET; id++)
    ShowWindow(GetDlgItem(user_stack_window,id), on ? SW_SHOW : SW_HIDE);
  ShowWindow(GetDlgItem(user_stack_window,STACK_REG_EDIT),on && stack_panel.storage ? SW_SHOW : SW_HIDE);
  ShowWindow(GetDlgItem(user_stack_window,STACK_REG_SET),on && stack_panel.storage ? SW_SHOW : SW_HIDE);
  CheckDlgButton(user_stack_window,STACK_EDIT_MODE,on ? BST_CHECKED : BST_UNCHECKED);
}
static void stack_toggle_edit_mode(void) {
  stack_panel.edit_mode = IsDlgButtonChecked(user_stack_window,STACK_EDIT_MODE) == BST_CHECKED;
  stack_edit_mode_save(stack_panel.edit_mode);
  stack_apply_edit_mode();
  stack_layout(STACK_KEEP_EXTRA);
  stack_reread();
  stack_register_show();
  matrix_show();
  /* Resizing can copy parts of the old memory note and Registers heading
     over the controls in their new positions. Paint the finished layout. */
  RedrawWindow(user_stack_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}
/* In Edit Mode a click on a register puts its value, selected, in
   the box below, ready to be typed over. The arrow keys only fill the box. */
static void stack_register_select(bool clicked) {
  stack_panel.register_dirty = false;
  stack_register_show();
  HWND edit = GetDlgItem(user_stack_window,STACK_REG_EDIT);
  if (!stack_panel.edit_mode || !edit) return;
  SendMessage(edit,EM_SETSEL,0,-1);
  if (clicked && !(GetWindowLong(edit,GWL_STYLE) & ES_READONLY)) SetFocus(edit);
}
static LRESULT CALLBACK stack_list_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
  (void)id; (void)data;
  LRESULT result = DefSubclassProc(w,msg,wp,lp);
  if (msg == WM_LBUTTONUP && SendMessage(w,LB_GETCURSEL,0,0) >= 0) stack_register_select(true);
  return result;
}
/* Set (or Enter) on the selected matrix element. */
static void matrix_set(void) {
  int i = matrices.selected;
  if (!app || !stack_panel.edit_mode || i < 0 || i >= matrices.cells || !matrices.cell[i].writable)
    return;
  wchar_t wide[256];
  char text[512], message[160];
  GetDlgItemTextW(user_stack_window,MATRIX_EDIT,wide,256);
  WideCharToMultiByte(CP_UTF8,0,wide,-1,text,sizeof text,NULL,NULL);
  if (!np_register_set(app, 'E', matrices.cell[i].label, text, message, sizeof message)) {
    stack_error(message);
    return;
  }
  matrices.dirty = false;
  stack_reread();
  matrix_show();
}
static void matrix_undo(void) {
  matrices.dirty = false;
  stack_reread();
  matrix_show();
}
static void stack_copy(void) {
  char *text = app ? np_register_clipboard(app) : NULL;
  int count = text ? MultiByteToWideChar(CP_UTF8,0,text,-1,NULL,0) : 0;
  HGLOBAL block = count ? GlobalAlloc(GMEM_MOVEABLE,(size_t)count*sizeof(wchar_t)) : NULL;
  bool ok = false;
  wchar_t *out = block ? GlobalLock(block) : NULL;
  if (out) {
    MultiByteToWideChar(CP_UTF8,0,text,-1,out,count);
    GlobalUnlock(block);
    if (clipboard_open_and_empty(user_stack_window)) {
      ok = SetClipboardData(CF_UNICODETEXT,block) != NULL;
      CloseClipboard();
    }
  }
  if (!ok && block) GlobalFree(block);
  free(text);
  if (!ok) stack_error("Could not copy to the clipboard.");
}
static void stack_command(WPARAM wp) {
  int id = LOWORD(wp), code = HIWORD(wp);
  if (code == BN_CLICKED && stack_panel.owner != calculator_number) {   /* the window still shows the calculator before */
    refresh_user_stack();
    return;
  }
  HWND focus = GetFocus();
  int focused = focus && GetParent(focus) == user_stack_window ? GetDlgCtrlID(focus) : 0;
  if (id >= STACK_EDIT && id < STACK_EDIT+STACK_ROWS && code == EN_CHANGE && !stack_panel.updating) {
    stack_panel.stack_dirty[id-STACK_EDIT] = true;
    EnableWindow(GetDlgItem(user_stack_window,STACK_UNDO+id-STACK_EDIT),TRUE);
  } else if (id >= STACK_SET && id < STACK_SET+STACK_ROWS && code == BN_CLICKED) {
    stack_set(id-STACK_SET);
  } else if (id >= STACK_UNDO && id < STACK_UNDO+STACK_ROWS && code == BN_CLICKED) {
    stack_undo(id-STACK_UNDO);
  } else if (id >= STACK_FLAG && id < STACK_FLAG+64 && code == BN_CLICKED) {
    int i = id-STACK_FLAG;
    char message[256];
    bool set = IsDlgButtonChecked(user_stack_window,id) != BST_CHECKED;
    if (app && stack_panel.flag_writable[i] && stack_flag_confirmed(stack_panel.flag_label[i], set) &&
        !np_register_set(app,'F',stack_panel.flag_label[i],set ? "1" : "0",message,sizeof message))
      stack_error(message);
    stack_reread();
  } else if (id == STACK_LIST && code == LBN_SELCHANGE) {
    stack_register_select(false);
  } else if (id == STACK_EDIT_MODE && code == BN_CLICKED) {
    stack_toggle_edit_mode();
  } else if (id == STACK_REG_EDIT && code == EN_CHANGE && !stack_panel.updating) {
    stack_panel.register_dirty = true;
  } else if (id == STACK_REG_SET && code == BN_CLICKED) {
    stack_set(-1);
  } else if (id == MATRIX_EDIT && code == EN_CHANGE && !stack_panel.updating) {
    matrices.dirty = true;
    EnableWindow(GetDlgItem(user_stack_window,MATRIX_UNDO),TRUE);
  } else if (id == MATRIX_SET && code == BN_CLICKED) {
    matrix_set();
  } else if (id == MATRIX_UNDO && code == BN_CLICKED) {
    matrix_undo();
  } else if (id == STACK_COPY && code == BN_CLICKED) {
    stack_copy();
  } else if (id == IDOK && code == BN_CLICKED) { /* Enter in an edit. The list has the same ID (1): its focus and
                                                     selection notices are no Enter, and would write the shown,
                                                     rounded value into the register. */
    if (focused >= STACK_EDIT && focused < STACK_EDIT+STACK_ROWS) stack_set(focused-STACK_EDIT);
    else if (focused == STACK_REG_EDIT) stack_set(-1);
    else if (focused == MATRIX_EDIT) matrix_set();
  } else if (id == IDCANCEL) { /* Escape */
    if (focused >= STACK_EDIT && focused < STACK_EDIT+STACK_ROWS && stack_panel.stack_dirty[focused-STACK_EDIT])
      stack_undo(focused-STACK_EDIT);
    else if (focused == MATRIX_EDIT)
      matrix_undo();
    else if (focused == STACK_REG_EDIT) {
      stack_panel.register_dirty = false;
      stack_register_show();
    }
  }
}

/* What is typed and not yet Set, while the window is laid out anew for the same calculator: the HP-15C's Complex mode
   adds and takes rows. Kept by the rows' names. */
typedef struct {
  char stack[STACK_ROWS][32], reg[32];
  wchar_t stack_text[STACK_ROWS][192], reg_text[192];
  int focus;
  DWORD from, to;
} stack_draft;
static void stack_draft_take(stack_draft *d) {
  memset(d, 0, sizeof *d);
  if (stack_panel.owner != calculator_number) return;
  HWND focus = GetFocus();
  for (int i = 0; i < stack_panel.stack && i < STACK_ROWS; i++) {
    if (!stack_panel.stack_dirty[i]) continue;
    HWND edit = GetDlgItem(user_stack_window,STACK_EDIT+i);
    strcpy(d->stack[i], stack_panel.stack_label[i]);
    GetWindowTextW(edit,d->stack_text[i],192);
    if (edit && edit == focus) d->focus = STACK_EDIT+i;
  }
  int sel = (int)SendDlgItemMessage(user_stack_window,STACK_LIST,LB_GETCURSEL,0,0);
  if (stack_panel.register_dirty && sel >= 0 && sel < stack_panel.registers) {
    HWND edit = GetDlgItem(user_stack_window,STACK_REG_EDIT);
    strcpy(d->reg, stack_panel.register_label[sel]);
    GetWindowTextW(edit,d->reg_text,192);
    if (edit && edit == focus) d->focus = STACK_REG_EDIT;
  }
  if (d->focus) SendMessage(focus,EM_GETSEL,(WPARAM)&d->from,(LPARAM)&d->to);
}
static void stack_draft_give(const stack_draft *d) {
  int focus = 0;
  for (int k = 0; k < STACK_ROWS; k++)
    for (int i = 0; *d->stack[k] && i < stack_panel.stack && i < STACK_ROWS; i++) {
      if (strcmp(d->stack[k], stack_panel.stack_label[i]) || !stack_panel.stack_writable[i]) continue;
      SetDlgItemTextW(user_stack_window,STACK_EDIT+i,d->stack_text[k]);
      stack_panel.stack_dirty[i] = true;
      if (d->focus == STACK_EDIT+k) focus = STACK_EDIT+i;
    }
  for (int i = 0; *d->reg && i < stack_panel.registers; i++) {
    if (strcmp(d->reg, stack_panel.register_label[i]) || !stack_panel.register_writable[i]) continue;
    SendDlgItemMessage(user_stack_window,STACK_LIST,LB_SETCURSEL,i,0);
    SetDlgItemTextW(user_stack_window,STACK_REG_EDIT,d->reg_text);
    stack_panel.register_dirty = true;
    if (d->focus == STACK_REG_EDIT) focus = STACK_REG_EDIT;
    break;
  }
  if (!focus) return;
  SetFocus(GetDlgItem(user_stack_window,focus));
  SendDlgItemMessage(user_stack_window,focus,EM_SETSEL,d->from,d->to);
}

static void refresh_user_stack(void) {
  if (held_draft(user_stack_window)) return;
  char *fields = np_register_fields(app);
  bool other = stack_panel.owner != calculator_number;   /* what was typed for the one before goes */
  if (!fields || (!other && stack_panel.report && !strcmp(stack_panel.report, fields))) {
    free(fields);
    return;
  }
  /* R records form a contiguous suffix. Updating X alone must not disturb
     the storage list, selection or scroll position. */
  char *registers = strstr(fields, "\nR\t");
  char *old_registers = stack_panel.report ? strstr(stack_panel.report, "\nR\t") : NULL;
  bool new_list = registers && (other || !old_registers || strcmp(old_registers, registers));
  bool first = !stack_panel.report;
  int stacks = 0, flags = 0, first_flag = -1, matrix_count = 0;
  uint64_t shape = 0; /* every matrix's size */
  int note = 0;
  bool grid = false;
  for (char *p = fields; *p; p = strchr(p,'\n')+1) {
    stacks += *p == 'S';
    if (*p == 'F' && flags++ == 0) first_flag = atoi(p+2);
    if (*p == 'F' && p[3] != '\t') grid = true; /* Two-digit HP-41 flag labels. */
    if (*p == 'N') note = ((int)strcspn(p, "\n") + 36) / 40; /* 40 characters fit on a line */
    if (*p == 'M') matrix_count++;
    if (*p == 'M' || *p == 'E') shape = shape * 131 + (*p == 'M' ? 1000 + atoi(p+2) : 1);
  }
  bool layout = first || other || stacks != stack_panel.stack || flags != stack_panel.flags ||
                first_flag != stack_panel.first_flag || grid != stack_panel.grid || !!registers != stack_panel.storage || note != stack_panel.note;
  /* The matrices: their section appearing or going rebuilds the window; a
     change of size only lays it out again. */
  layout = layout || !!shape != !!matrices.shape;
  bool resized = shape != matrices.shape;
  if (!other && (layout || resized) && matrices.dirty) { free(fields); return; }
  matrices.shape = shape;
  char *mask = np_register_writable(app);
  stack_draft draft = {0};
  bool rebuilt = layout;
  if (layout) {
    stack_draft_take(&draft);
    stack_panel.owner = calculator_number;
    HWND child;
    while ((child = GetWindow(user_stack_window, GW_CHILD))) DestroyWindow(child);
    if (stack_panel.tips) DestroyWindow(stack_panel.tips);
    stack_panel.tips = NULL;
    memset(stack_panel.stack_dirty, 0, sizeof stack_panel.stack_dirty);
    stack_panel.register_dirty = false;
    stack_control(STACK_COPY,L"BUTTON",0,BS_PUSHBUTTON|WS_TABSTOP,L"Copy to Clipboard",ui_font);
    stack_control(STACK_EDIT_MODE,L"BUTTON",0,BS_AUTOCHECKBOX|WS_TABSTOP,L"Edit Mode",ui_font);
    stack_panel.stack = stacks;
    stack_panel.flags = flags;
    stack_panel.first_flag = first_flag;
    stack_panel.grid = grid;
    stack_panel.storage = registers != NULL;
    stack_panel.note = note;
    if (matrix_count) matrix_create();
    else matrices.selected = -1;
    if (flags) stack_control(STACK_FLAGS_TITLE,L"STATIC",0,0,L"Flags",ui_font);
    if (grid) {
      wchar_t label[8];
      for (int i = 0; i < 10; i++) {
        swprintf(label,8,L"%d",i);
        stack_control(STACK_COLUMN+i,L"STATIC",0,SS_CENTER,label,ui_font);
      }
      for (int i = 0; i < flags; i += 10) {
        swprintf(label,8,L"%02d",i);
        stack_control(STACK_ROW+i/10,L"STATIC",0,0,label,ui_font);
      }
    }
    if (registers) {
      stack_control(STACK_STORAGE_TITLE,L"STATIC",0,0,L"Registers",ui_font);
      stack_control(STACK_LIST,L"LISTBOX",WS_EX_CLIENTEDGE,
                    WS_VSCROLL|WS_HSCROLL|WS_TABSTOP|LBS_NOINTEGRALHEIGHT|LBS_USETABSTOPS|LBS_NOTIFY,L"",stack_panel.value_font);
      SetWindowSubclass(GetDlgItem(user_stack_window,STACK_LIST),stack_list_proc,0,0);
      int tab = 48;
      SendDlgItemMessage(user_stack_window,STACK_LIST,LB_SETTABSTOPS,1,(LPARAM)&tab);
      stack_control(STACK_REG_EDIT,L"EDIT",WS_EX_CLIENTEDGE,ES_AUTOHSCROLL|WS_TABSTOP,L"",stack_panel.value_font);
      stack_control(STACK_REG_SET,L"BUTTON",0,BS_PUSHBUTTON|WS_TABSTOP,L"Set",ui_font);
      SendDlgItemMessageW(user_stack_window,STACK_REG_EDIT,EM_SETCUEBANNER,TRUE,(LPARAM)L"Select a register");
      new_list = true;
    }
  }
  if (new_list) {
    stack_panel.registers = 0;
    free(stack_panel.register_label);
    free(stack_panel.register_writable);
    stack_panel.register_label = calloc(STACK_REGISTER_ROWS, sizeof *stack_panel.register_label);
    stack_panel.register_writable = calloc(STACK_REGISTER_ROWS, sizeof *stack_panel.register_writable);
  }
  HWND list = GetDlgItem(user_stack_window,STACK_LIST);
  int top = 0, sel = -1, extent = 0, tab_width = 0;
  HDC dc = NULL;
  HGDIOBJ old_font = NULL;
  if (new_list) {
    top = SendMessage(list,LB_GETTOPINDEX,0,0);
    sel = SendMessage(list,LB_GETCURSEL,0,0);
    SendMessage(list,WM_SETREDRAW,FALSE,0);
    SendMessage(list,LB_RESETCONTENT,0,0);
    dc = GetDC(list);
    old_font = SelectObject(dc,stack_panel.value_font);
    TEXTMETRICW metrics;
    GetTextMetricsW(dc,&metrics);
    tab_width = 12 * metrics.tmAveCharWidth; /* 48 quarter-character units */
    /* Reserve the full register format even while the calculator holds zero.
       The 16C prints the whole word, a space and its base marker in storage. */
    wchar_t sample[140] = L"R00\t";
    wchar_t *value = sample + wcslen(sample);
    if (!strcmp(app->kml->model, "16c")) {
      int bits = !strcmp(calcdef_get_model_name(sim_get_calcdef(app->sim)), "16C-plus") ? 128 : 64;
      wmemset(value, L'1', bits);
      wcscpy(value+bits, L" b");
    } else {
      wcscpy(value, L"-9.999999999 -99");
    }
    extent = LOWORD(GetTabbedTextExtentW(dc,sample,wcslen(sample),1,&tab_width));
  }
  int stack = 0, flag = 0, record = 0;
  stack_panel.updating = true;
  matrix_clear();
  for (char *p = fields, *end; *p; p = end+1, record++) {
    end = strchr(p,'\n');
    bool writable = mask && (size_t)record < strlen(mask) && mask[record] == '1';
    if (*p == 'R' && !new_list) break;
    char *separator = strchr(p+2,'\t');
    *end = *separator = 0;
    wchar_t label[64], value[192];
    MultiByteToWideChar(CP_UTF8,0,p+2,-1,label,64);
    MultiByteToWideChar(CP_UTF8,0,separator+1,-1,value,192);
    switch (*p) {
    case 'S': {
      if (layout && stack < STACK_ROWS) {
        snprintf(stack_panel.stack_label[stack],32,"%s",p+2);
        stack_panel.stack_writable[stack] = writable;
        stack_control(STACK_LABEL+stack,L"STATIC",0,0,label,ui_font);
        stack_control(STACK_EDIT+stack,L"EDIT",WS_EX_CLIENTEDGE,
                      (writable && stack_panel.edit_mode ? 0 : ES_READONLY)|ES_AUTOHSCROLL|WS_TABSTOP,L"",stack_panel.value_font);
        stack_control(STACK_UNDO+stack,L"BUTTON",0,BS_PUSHBUTTON|WS_TABSTOP|WS_DISABLED,L"Undo",ui_font);
        HWND set = stack_control(STACK_SET+stack,L"BUTTON",0,BS_PUSHBUTTON|WS_TABSTOP,L"Set",ui_font);
        EnableWindow(set,writable);
      }
      if (stack >= STACK_ROWS) break;
      HWND edit = GetDlgItem(user_stack_window,STACK_EDIT+stack);
      /* The HP-41's X is the display, not a register, during entry. */
      if (stack_panel.stack_writable[stack] != writable) {
        stack_panel.stack_writable[stack] = writable;
        SendMessage(edit,EM_SETREADONLY,!(writable && stack_panel.edit_mode),0);
        EnableWindow(GetDlgItem(user_stack_window,STACK_SET+stack),writable);
      }
      wchar_t old[192];
      GetWindowTextW(edit,old,192);
      /* An edit the user is changing keeps its text until Set or Undo. */
      if (!stack_panel.stack_dirty[stack] && wcscmp(old,value)) SetWindowTextW(edit,value);
      stack++;
      break;
    }
    case 'F': {
      /* The small grid controls have visible row/column headers and a
         full accessible name. BS_CHECKBOX only changes via BM_SETCHECK. */
      if (layout && flag < 64) {
        wchar_t caption[80];
        swprintf(caption,80,grid ? L"Flag %ls" : L"%ls",label);
        snprintf(stack_panel.flag_label[flag],8,"%s",p+2);
        stack_panel.flag_writable[flag] = writable;
        HWND box = stack_control(STACK_FLAG+flag,L"BUTTON",0,(writable ? WS_TABSTOP : WS_DISABLED)|BS_CHECKBOX,caption,ui_font);
        stack_flag_tip(box, stack_panel.flag_label[flag]);
      }
      CheckDlgButton(user_stack_window,STACK_FLAG+flag++,*value == '1' ? BST_CHECKED : BST_UNCHECKED);
      break;
    }
    case 'R': {
      if (stack_panel.registers < STACK_REGISTER_ROWS && stack_panel.register_label) {
        snprintf(stack_panel.register_label[stack_panel.registers],32,"%s",p+2);
        stack_panel.register_writable[stack_panel.registers++] = writable;
      }
      wchar_t line[260];
      swprintf(line,260,L"%ls\t%ls",label,value);
      SendMessageW(list,LB_ADDSTRING,0,(LPARAM)line);
      int width = LOWORD(GetTabbedTextExtentW(dc,line,wcslen(line),1,&tab_width));
      if (width > extent) extent = width;
      break;
    }
    case 'M':
    case 'E':
      matrix_record(*p, p+2, separator+1, writable);
      break;
    case 'N':
      if (layout) stack_control(STACK_NOTE,L"STATIC",0,SS_NOPREFIX,value,ui_font);
      else {
        wchar_t old[260];
        if (GetDlgItemTextW(user_stack_window,STACK_NOTE,old,260), wcscmp(old,value)) SetDlgItemTextW(user_stack_window,STACK_NOTE,value);
      }
      break;
    }
    *separator = '\t';
    *end = '\n';
  }
  if (new_list) {
    SelectObject(dc,old_font);
    ReleaseDC(list,dc);
    extent += stack_px(6);
    SendMessage(list,LB_SETHORIZONTALEXTENT,extent,0);
    int width = extent + GetSystemMetrics(SM_CXVSCROLL) + 2*GetSystemMetrics(SM_CXEDGE);
    if (width != stack_panel.list_width) {
      stack_panel.list_width = width;
      layout = true;
    }
    SendMessage(list,LB_SETCURSEL,sel,0);
    SendMessage(list,LB_SETTOPINDEX,top,0);
    SendMessage(list,WM_SETREDRAW,TRUE,0);
    InvalidateRect(list,NULL,TRUE);
  }
  free(stack_panel.report);
  stack_panel.report = fields;
  free(mask);
  if (rebuilt) stack_draft_give(&draft);
  if (layout) stack_apply_edit_mode();
  if (new_list) stack_register_show();
  stack_panel.updating = false;
  HWND grid_window = GetDlgItem(user_stack_window,MATRIX_GRID);
  if (grid_window)
    matrix_measure(grid_window);
  if (layout || resized) stack_layout(first ? STACK_FIT : STACK_KEEP_SIZE);
  if (grid_window) {
    matrix_scroll_to(grid_window, matrices.x, matrices.y);
    matrix_show();
  }
}

static LRESULT CALLBACK user_stack_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_GETMINMAXINFO:
    if (stack_panel.minimum.cx) {
      ((MINMAXINFO*)lp)->ptMinTrackSize = (POINT){stack_panel.minimum.cx,stack_panel.minimum.cy};
      return 0;
    }
    break;
  case WM_SIZE:
    if (wp != SIZE_MINIMIZED && stack_panel.report) stack_layout(STACK_KEEP_SIZE);
    return 0;
  case WM_COMMAND:
    if (held_draft(w)) return 0;
    stack_command(wp);
    return 0;
  case WM_CLOSE:
    if (!tool_may_close(w, NP_EDIT_STACK)) return 0;
    break;
  case WM_DESTROY:
    free(stack_panel.report);
    free(stack_panel.register_label);
    free(stack_panel.register_writable);
    if (stack_panel.value_font != listing_font) DeleteObject(stack_panel.value_font);
    memset(&stack_panel,0,sizeof stack_panel);
    user_stack_window = NULL;
    return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}

static void show_user_stack(HWND owner) {
  if (!user_stack_window) {
    WNDCLASSA cls = {.lpfnWndProc=user_stack_proc,.hInstance=GetModuleHandle(NULL),
                     .hCursor=LoadCursor(NULL,IDC_ARROW),.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1),
                     .lpszClassName="NonpareilUserRegisters"};
    RegisterClassA(&cls);
    user_stack_window = tool_create(owner,NP_UX_STACK,cls.lpszClassName,NULL,120,120,320,240,0,NULL);
    if (!user_stack_window) return;
    HDC dc = GetDC(user_stack_window);
    stack_panel.scale = GetDeviceCaps(dc,LOGPIXELSX);
    ReleaseDC(user_stack_window,dc);
    stack_panel.value_font = calculator_value_font();
    stack_panel.edit_mode = stack_edit_mode_load();
  }
  refresh_user_stack();
  ShowWindow(user_stack_window,SW_SHOW);
  SetForegroundWindow(user_stack_window);
}
