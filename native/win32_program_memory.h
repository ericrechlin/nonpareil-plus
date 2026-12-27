/* SPDX-License-Identifier: GPL-2.0-or-later
 * Win32 Program Memory window: every program step in
 * memory with its number, key codes and plain-English mnemonic, editable
 * (add, change, remove) through native/program_memory.h.  Reading and
 * applying go through the calculator's own program display and keyboard,
 * exactly as the Program Library's loader does, and a failed apply restores
 * the state snapshot so the running program survives. HP-41 and HP-95C use
 * the same window to select and view their programs. UI thread only. */
#ifndef NP_WIN32_PROGRAM_MEMORY_H
#define NP_WIN32_PROGRAM_MEMORY_H
#include "win32_ux.h"
#include "win32_mnemonic_font.h"
#include "program_mnemonic_catalog.h"
#include "program_editor.h"
#include "program_formats.h"
#include "program_listing.h"
#include <commctrl.h>
#include <wchar.h>

enum {
  NP_PM_EDIT = 2300,
  NP_PM_RELOAD,
  NP_PM_INSERT,
  NP_PM_CHANGE,
  NP_PM_REMOVE,
  NP_PM_APPLY,
  NP_PM_STATUS,
  NP_PM_LIST,
  NP_PM_PROGRAM,
  NP_PM_MNEMONIC,
  NP_PM_TEXT,
  NP_PM_FILE_IN,
  NP_PM_FILE_OUT,
  NP_PM_COPY,
  NP_PM_PASTE,
  NP_PM_ACCEPT,
  NP_PM_ROW_PICKER,
  NP_PM_UNDO,
  NP_PM_REDO,
  NP_PM_EXPORT_ALL,
  NP_PM_CANCEL,
  NP_PM_NEW
};
/* The mockups: the separators between the button groups, top row
   [Edit as Text] | [Import...] [Export...] [Export All...] | [Copy] [Paste]
   and bottom row [Reload] | [Insert Step] [Change Step] [Remove Step] | [Undo] [Redo] | [Apply]. */
enum { NP_PM_SEPARATORS = 5 };
static struct {
  HWND window, owner, list, reload, insert, change, remove, apply, status;
  HWND program_label, catalog, mnemonic_picker;
  HWND listing, inline_edit;
  HWND separator[NP_PM_SEPARATORS];
  int inline_row;
  bool inline_picker, filtering, draft_catalog_item;
  np_program_editor editor;
  HWND tips;
  WCHAR history_tip[2][96];
  HFONT font, value_font;         /* the window's, and the step and key code columns' */
  np_mnemonic_fonts mnemonics;
  np_app **app;

  char model[16];                  /* the model the rows were built for */
  bool changed_under_draft;
  bool ready;                      /* the editor has read the live program */
  unsigned programs_read;          /* np_app's count when it did */
} np_pm;

/* A length of the layout at 100%, in the screen's scale: the text is in the system's font, which grows with it. */
static int np_pm_px(int length) {
  HDC dc = GetDC(NULL);
  int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
  if (dc) ReleaseDC(NULL, dc);
  return MulDiv(length, dpi, 96);
}

/* A window of WIDTH by HEIGHT at 100% in the screen's scale; above 100% also kept on the screen, as tool_scale does. */
static void np_pm_place(int *x, int *y, int *width, int *height) {
  MONITORINFO monitor = {sizeof monitor};
  int design = *width;
  *width = np_pm_px(*width);
  *height = np_pm_px(*height);
  if (*width != design && GetMonitorInfo(MonitorFromPoint((POINT){*x, *y}, MONITOR_DEFAULTTONEAREST), &monitor)) {
    *width = min(*width, monitor.rcWork.right - monitor.rcWork.left);
    *height = min(*height, monitor.rcWork.bottom - monitor.rcWork.top);
    *x = max(monitor.rcWork.left, min(*x, monitor.rcWork.right - *width));
    *y = max(monitor.rcWork.top, min(*y, monitor.rcWork.bottom - *height));
  }
}

/* The list of steps in Program Memory and in the Program Debugger: one kind of control, so that the header, the
   frame and the row height are the same at every scale. The debugger has a column for its marks before the others. */
static void np_step_list_heading(HWND list, bool marks, bool hp41) {
  LVCOLUMNW column = {.mask = LVCF_TEXT, .pszText = hp41 ? L"Opcode (hex)" : L"Key code"};
  SendMessageW(list, LVM_SETCOLUMNW, marks + 1, (LPARAM)&column);
}
/* The parent draws the rows: it needs its fonts before this. */
static HWND np_step_list_create(HWND parent, int id, bool marks, HFONT value_font, HFONT ui) {
  HWND list = CreateWindowExA(WS_EX_CLIENTEDGE, WC_LISTVIEWA, "",
                              WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | LVS_REPORT | LVS_SHOWSELALWAYS |
                                  LVS_NOSORTHEADER | LVS_OWNERDRAWFIXED | (marks ? LVS_SINGLESEL : 0),
                              0, 0, 0, 0, parent, (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
  SendMessageW(list, CCM_SETUNICODEFORMAT, TRUE, 0);
  ListView_SetExtendedListViewStyle(list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
  static const WCHAR *const names[] = {L"", L"Step", L"Key code", L"Mnemonic"};
  for (int i = marks ? 0 : 1, at = 0; i < 4; i++, at++) {
    LVCOLUMNW column = {.mask = LVCF_TEXT | LVCF_WIDTH, .cx = 46, .pszText = (WCHAR *)names[i]};
    SendMessageW(list, LVM_INSERTCOLUMNW, at, (LPARAM)&column);
  }
  SendMessage(list, WM_SETFONT, (WPARAM)value_font, FALSE);
  SendMessage(ListView_GetHeader(list), WM_SETFONT, (WPARAM)ui, FALSE);
  return list;
}
/* WIDTH: the list's. NAMED: with a choice of programs, whose step numbers can be longer. */
static void np_step_list_columns(HWND list, bool marks, bool named, int width) {
  int mark = marks ? np_pm_px(40) : 0, step = np_pm_px(named ? 66 : 46);
  /* In a narrow window the codes give way to the mnemonics. */
  int code = max(np_pm_px(80), min(np_pm_px(150), width - mark - step - np_pm_px(24 + 100)));
  if (marks) ListView_SetColumnWidth(list, 0, mark);
  ListView_SetColumnWidth(list, marks, step);
  ListView_SetColumnWidth(list, marks + 1, code);
  ListView_SetColumnWidth(list, marks + 2, max(np_pm_px(60), width - mark - step - code - np_pm_px(24)));
}
/* The answer to WM_MEASUREITEM: the taller of the two fonts, and a pixel above and below. */
static int np_step_row_height(HWND window, HFONT value_font, HFONT ui) {
  HDC dc = GetDC(window);
  TEXTMETRIC value = {0}, name = {0};
  HGDIOBJ old = SelectObject(dc, value_font);
  GetTextMetrics(dc, &value);
  SelectObject(dc, ui);
  GetTextMetrics(dc, &name);
  SelectObject(dc, old);
  ReleaseDC(window, dc);
  return max(value.tmHeight, name.tmHeight) + 2;
}
static COLORREF np_step_row_color(bool selected) {
  return selected ? (np_theme.dark ? RGB(52, 70, 85) : RGB(211, 229, 245)) :
         np_theme.dark ? NP_THEME_FIELD : GetSysColor(COLOR_WINDOW);
}
/* The step, the key code and the mnemonic of a row, each under its header, on the ground already painted. */
static void np_step_draw_cells(const DRAWITEMSTRUCT *d, bool marks, HFONT value_font, const np_mnemonic_fonts *mnemonics) {
  HWND header = ListView_GetHeader(d->hwndItem);
  int saved = SaveDC(d->hDC), pad = np_pm_px(6);
  SetBkMode(d->hDC, TRANSPARENT);
  SetTextColor(d->hDC, np_theme.dark ? NP_THEME_TEXT : GetSysColor(COLOR_WINDOWTEXT));
  for (int i = marks; i < marks + 3; i++) {
    WCHAR text[512] = L"";
    LVITEMW item = {.iSubItem = i, .pszText = text, .cchTextMax = ARRAYSIZE(text)};
    int length = (int)SendMessageW(d->hwndItem, LVM_GETITEMTEXTW, d->itemID, (LPARAM)&item);
    RECT cell = {0};
    Header_GetItemRect(header, i, &cell);
    cell.left += d->rcItem.left + pad;
    cell.right += d->rcItem.left - pad;
    cell.top = d->rcItem.top;
    cell.bottom = d->rcItem.bottom;
    if (i == marks + 2) np_mnemonic_select(d->hDC, mnemonics, text, length);
    else SelectObject(d->hDC, value_font);
    if (cell.right > cell.left)
      DrawTextW(d->hDC, text, length, &cell, DT_SINGLELINE | DT_NOPREFIX | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS);
  }
  RestoreDC(d->hDC, saved);
  if (d->itemState & ODS_FOCUS) DrawFocusRect(d->hDC, &d->rcItem);
}

static np_app *np_pm_app(void) { return np_pm.app ? *np_pm.app : NULL; }
static const char *np_pm_model(void) {
  np_app *a = np_pm_app();
  return np_active_model(a);
}
static void np_pm_wide(const char *s, WCHAR *out, int size) {
  if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, out, size)) out[0] = 0;
}
static void np_pm_status(const char *s) {
  WCHAR w[512];
  np_pm_wide(s, w, 512);
  SetWindowTextW(np_pm.status, w);
}

static int np_pm_count(void) { return np_pm.editor.draft ? np_pm.editor.draft->count : 0; }
static const char *np_pm_hp55_shift(const char *model, int at) {
  if (strcmp(model, "55") || at < 1 || at > np_pm_count())
    return NULL;
  const char *code = np_pm.editor.draft->row[at - 1].codes;
  return !strcmp(code, "31") || !strcmp(code, "32") ? code : NULL;
}
static const char *np_pm_label(const np_editor_row *r, const char *previous, char shifted[96]) {
  return previous && np_progmem_hp55_shift_label(r->codes, previous, shifted, 96) ? shifted
                                                                                  : r->mnemonic;
}
static void np_pm_fill_mnemonics(const char *previous) {
  SendMessageW(np_pm.mnemonic_picker, CB_RESETCONTENT, 0, 0);
  SendMessageW(np_pm.mnemonic_picker, CB_ADDSTRING, 0, (LPARAM)L"Choose an instruction…");
  for (int i = 0; i < np_pm.editor.choices.count; i++) {
    np_editor_row *r = &np_pm.editor.choices.row[i];
    char label[240], shifted[96];
    WCHAR wide[240];
    snprintf(label, sizeof label, "%s: %s", r->codes, np_pm_label(r, previous, shifted));
    np_pm_wide(label, wide, 240);
    SendMessageW(np_pm.mnemonic_picker, CB_ADDSTRING, 0, (LPARAM)wide);
  }
  SendMessageW(np_pm.mnemonic_picker, CB_SETCURSEL, 0, 0);
}
static void np_pm_tip(int id, WCHAR *value, UINT msg) {
  TOOLINFOW tip = {.cbSize = sizeof tip,
                   .uFlags = TTF_IDISHWND | TTF_SUBCLASS,
                   .hwnd = np_pm.window,
                   .uId = (UINT_PTR)GetDlgItem(np_pm.window, id),
                   .lpszText = value};
  SendMessageW(np_pm.tips, msg, 0, (LPARAM)&tip);
}
static void np_pm_buttons(void) {
  bool editing = IsWindowVisible(np_pm.listing);
  for (int i = 0; i < 2; i++) {
    const char *action = np_editor_action(&np_pm.editor, i != 0);
    int id = i ? NP_PM_REDO : NP_PM_UNDO;
    EnableWindow(GetDlgItem(np_pm.window, id), !editing && *action);
    char tip[96];
    snprintf(tip, sizeof tip, "%s%s%s", i ? "Redo" : "Undo", *action ? " " : "", action);
    np_pm_wide(tip, np_pm.history_tip[i], 96);
    np_pm_tip(id, np_pm.history_tip[i], TTM_UPDATETIPTEXTW);
  }
  bool selected = ListView_GetNextItem(np_pm.list, -1, LVNI_SELECTED) >= 0;
  EnableWindow(np_pm.change, !editing && np_pm.ready && selected);
  EnableWindow(np_pm.remove, !editing && np_pm.ready && selected);
  EnableWindow(np_pm.apply, !editing && np_pm.ready && !np_pm.changed_under_draft);
  EnableWindow(np_pm.insert, !editing && np_pm.ready);
  EnableWindow(np_pm.mnemonic_picker, !editing && np_pm.ready);
  EnableWindow(np_pm.reload, !editing);
  EnableWindow(GetDlgItem(np_pm.window, NP_PM_TEXT), !editing);
  EnableWindow(GetDlgItem(np_pm.window, NP_PM_EXPORT_ALL),
               np_pm.editor.kind == NP_PROGMEM_HP41_CATALOG);
  EnableWindow(GetDlgItem(np_pm.window, NP_PM_NEW),
               !editing && np_pm.ready && !np_editor_has_edits(&np_pm.editor));
  if (np_pm.catalog) {
    const char *draft_name = np_editor_new_name(&np_pm.editor);
    LRESULT count = SendMessageW(np_pm.catalog, CB_GETCOUNT, 0, 0);
    if (*draft_name && !np_pm.draft_catalog_item) {
      WCHAR name[32];
      np_pm_wide(draft_name, name, ARRAYSIZE(name));
      LRESULT at = SendMessageW(np_pm.catalog, CB_ADDSTRING, 0, (LPARAM)name);
      if (at >= 0) {
        np_pm.draft_catalog_item = true;
        SendMessageW(np_pm.catalog, CB_SETCURSEL, at, 0);
        count++;
      }
    } else if (!*draft_name && np_pm.draft_catalog_item) {
      SendMessageW(np_pm.catalog, CB_DELETESTRING, --count, 0);
      SendMessageW(np_pm.catalog, CB_SETCURSEL, np_pm.editor.index, 0);
      np_pm.draft_catalog_item = false;
    }
    EnableWindow(np_pm.catalog, !editing && !np_editor_has_edits(&np_pm.editor) && count > 0);
  }
}
static void np_pm_rows(void) {
  ListView_DeleteAllItems(np_pm.list);
  for (int i = 0; i < np_pm_count(); i++) {
    np_editor_row *r = &np_pm.editor.draft->row[i];
    WCHAR number[24], codes[3072], name[1024];
    char step[24];
    np_editor_step_number(&np_pm.editor, i, step, sizeof step);
    np_pm_wide(step, number, 24);
    char shifted[96];
    np_pm_wide(r->codes, codes, 3072);
    np_pm_wide(np_pm_label(r, np_pm_hp55_shift(np_pm_model(), i), shifted), name, 1024);
    LVITEMW item = {.mask = LVIF_TEXT, .iItem = i, .pszText = number};
    SendMessageW(np_pm.list, LVM_INSERTITEMW, 0, (LPARAM)&item);
    item.iSubItem = 1;
    item.pszText = codes;
    SendMessageW(np_pm.list, LVM_SETITEMTEXTW, i, (LPARAM)&item);
    item.iSubItem = 2;
    item.pszText = name;
    SendMessageW(np_pm.list, LVM_SETITEMTEXTW, i, (LPARAM)&item);
  }
  np_pm_buttons();
}
static void np_pm_view_selection(void) {
  int index = np_pm.catalog ? (int)SendMessageW(np_pm.catalog, CB_GETCURSEL, 0, 0) : 0;
  np_pm.ready = np_editor_open(&np_pm.editor, np_pm_app(), index < 0 ? 0 : index);
  np_pm_fill_mnemonics(NULL);
  np_pm_rows();
  np_pm_status(np_pm.editor.message);
}
static void np_pm_refresh_catalog(np_app *a, int index) {
  if (index < 0)
    index = np_pm.draft_catalog_item ? np_pm.editor.index : SendMessageW(np_pm.catalog, CB_GETCURSEL, 0, 0);
  np_pm.draft_catalog_item = false;
  SendMessageW(np_pm.catalog, CB_RESETCONTENT, 0, 0);
  size_t count = np_progmem_catalog(a, NULL, 0);
  np_program_info *entries = count ? malloc(count * sizeof *entries) : NULL;
  bool ok = !count || entries;
  if (entries) {
    np_progmem_catalog(a, entries, count);
    for (size_t i = 0; i < count; i++) {
      char label[96];
      if (entries[i].bytes)
        snprintf(label, sizeof label, "%s (%zu bytes)", entries[i].name, entries[i].bytes);
      else
        snprintf(label, sizeof label, "%s", entries[i].name);
      WCHAR wide[96];
      np_pm_wide(label, wide, ARRAYSIZE(wide));
      if (SendMessageW(np_pm.catalog, CB_ADDSTRING, 0, (LPARAM)wide) < 0) {
        ok = false;
        break;
      }
    }
    free(entries);
  }
  if (!ok) {
    SendMessageW(np_pm.catalog, CB_RESETCONTENT, 0, 0);
    ListView_DeleteAllItems(np_pm.list);
    EnableWindow(np_pm.catalog, FALSE);
    np_pm_status("Could not read program memory.");
    return;
  }
  EnableWindow(np_pm.catalog, count > 0);
  if (count)
    SendMessageW(np_pm.catalog, CB_SETCURSEL,
                 index >= 0 && (size_t)index < count ? (WPARAM)index : 0, 0);
  np_pm_view_selection();
}

static void np_pm_finish_inline(bool accept);
static void np_pm_text_mode(bool editing);
static bool np_pm_has_edits(void);
static void np_pm_refresh(bool discard) {
  if (held_draft(np_pm.window) || (!discard && np_pm_has_edits())) return;
  np_pm.changed_under_draft = false;
  np_pm_finish_inline(false);
  if (IsWindowVisible(np_pm.listing)) np_pm_text_mode(false);
  snprintf(np_pm.model, sizeof np_pm.model, "%s", np_pm_model());
  np_pm.programs_read = np_pm_app() ? np_pm_app()->programs_read : 0;
  if (np_pm.catalog)
    np_pm_refresh_catalog(np_pm_app(), -1);
  else
    np_pm_view_selection();
}
/* The program was replaced behind the window: by a Program Library load, a restored state or a card. The steps read before are
   the old program's, and on a model without a program catalog Apply would key them in again. */
static void np_pm_memory_changed(void) {
  if (held_draft(np_pm.window)) return;
  if (!IsWindow(np_pm.window)) return;
  if (np_pm_has_edits()) {
    np_pm.programs_read = np_pm_app()->programs_read;
    np_pm.changed_under_draft = true;
    EnableWindow(np_pm.apply, FALSE);
    np_pm_status("Program memory changed. Copy your edits before choosing Reload.");
    return;
  }
  np_pm_refresh(false);
}
static int np_pm_selected(void) {
  int row = ListView_GetNextItem(np_pm.list, -1, LVNI_SELECTED);
  return row >= 0 && row < np_pm_count() ? row : -1;
}
static void np_pm_updated(bool ok, int row) {
  if (ok) {
    if (row >= np_pm_count())
      row = np_pm_count() - 1;
    np_pm_rows();
    if (row >= 0) {
      ListView_SetItemState(np_pm.list, row, LVIS_SELECTED | LVIS_FOCUSED,
                            LVIS_SELECTED | LVIS_FOCUSED);
      ListView_EnsureVisible(np_pm.list, row, FALSE);
    }
  }
  np_pm_status(np_pm.editor.message);
}
static bool np_pm_apply(void) {
  np_app *a = np_pm_app();
  if (!a || !np_pm.ready || held_draft(np_pm.window) || np_pm.changed_under_draft) return false;
  char path[MAX_PATH] = "";
  if (np_pm.editor.kind == NP_PROGMEM_NO_CATALOG) {
    char dir[MAX_PATH];
    DWORD length = GetTempPathA(sizeof dir, dir);
    if (!length || length >= sizeof dir || !GetTempFileNameA(dir, "npm", 0, path)) {
      np_pm_status("Error: Could not create a recovery snapshot.");
      return false;
    }
  }
  bool ok = np_editor_apply(&np_pm.editor, path);
  /* The keyboard loader retains a failed recovery snapshot. A catalog edit
     never uses the temporary file. */
  if (*path && !np_pm.editor.snapshot_retained)
    DeleteFileA(path);
  if (ok && np_pm.catalog)
    np_pm_refresh_catalog(a, np_pm.editor.index);
  np_pm_updated(ok, -1);
  if (ok)
    SetFocus(np_pm.list);
  return ok;
}

static bool np_pm_show_text(const char *text) {
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
  if (!n || n > 262145)
    return false;
  WCHAR *wide = malloc(sizeof *wide * n * 2);
  if (!wide)
    return false;
  MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, n);
  /* Standard Windows EDIT controls use CRLF. Expand backwards in place. */
  int end = n;
  for (int i = 0; i < n; i++)
    if (wide[i] == L'\n' && (!i || wide[i - 1] != L'\r'))
      end++;
  for (int i = n - 1; i >= 0; i--) {
    wide[--end] = wide[i];
    if (wide[i] == L'\n' && (!i || wide[i - 1] != L'\r'))
      wide[--end] = L'\r';
  }
  BOOL ok = SetWindowTextW(np_pm.listing, wide);
  free(wide);
  return ok;
}

static char *np_pm_get_text(void) {
  int n = GetWindowTextLengthW(np_pm.listing) + 1;
  WCHAR *wide = calloc(n, sizeof *wide);
  if (!wide)
    return NULL;
  GetWindowTextW(np_pm.listing, wide, n);
  int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, NULL, 0, NULL, NULL);
  char *text = bytes && bytes <= 262145 ? malloc(bytes) : NULL;
  if (text)
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, text, bytes, NULL, NULL);
  free(wide);
  return text;
}

static void np_pm_layout(void);
/* Edit as Text (was Edit listing...) is disabled while the listing is edited, and a bar of its own,
   [Cancel] [Convert Text to Steps], sits above the text until either is picked. */
static void np_pm_text_mode(bool editing) {
  HWND focus = GetFocus();
  ShowWindow(np_pm.listing, editing ? SW_SHOW : SW_HIDE);
  ShowWindow(np_pm.list, editing ? SW_HIDE : SW_SHOW);
  ShowWindow(GetDlgItem(np_pm.window, NP_PM_CANCEL), editing ? SW_SHOW : SW_HIDE);
  ShowWindow(GetDlgItem(np_pm.window, NP_PM_ACCEPT), editing ? SW_SHOW : SW_HIDE);
  np_pm_layout();
  np_pm_buttons();
  if (editing && np_pm.editor.kind == NP_PROGMEM_HP41_CATALOG)
    np_pm_status("Text line \"ABC\", append |-\"ABC\", raw bytes BYTES F2 41 42.");
  if (editing)
    SetFocus(np_pm.listing);
  else if (!focus || !IsWindowVisible(focus) || !IsWindowEnabled(focus))
    SetFocus(np_pm.list);
}

static bool np_pm_import(const char *text, bool editing) {
  bool ok = editing ? np_editor_convert(&np_pm.editor, text)
                    : np_editor_import(&np_pm.editor, text);
  if (ok)
    np_pm_text_mode(false);
  np_pm_updated(ok, -1);
  const char *errors = np_editor_errors(&np_pm.editor);
  if (!ok && *errors) {   /* the status line holds the first; here are all of them */
    int size = MultiByteToWideChar(CP_UTF8, 0, errors, -1, NULL, 0);
    WCHAR *list = size > 0 ? malloc(sizeof *list * size) : NULL;
    if (list) {
      np_pm_wide(errors, list, size);
      MessageBoxW(np_pm.window, list, L"Listing errors", MB_OK | MB_ICONWARNING);
      free(list);
    }
  }
  return ok;
}

/* Import and Export also take HP-41 .raw program files on the 41 series, and
   Export All writes every program in calculator memory as one .raw file (what File's Get and
   Put HP-41 User Programs did). Paths stay wide; the core gets the bytes. */
static bool np_pm_hp41(void) { return np_pm.editor.kind == NP_PROGMEM_HP41_CATALOG; }
static bool np_pm_raw_path(const WCHAR *path) {
  const WCHAR *dot = wcsrchr(path, L'.');
  return dot && !_wcsicmp(dot, L".raw");
}
/* The save filters in the order the dialog lists them: ours, the other programs'
   formats, and for the HP-41 its .raw file. */
static void np_pm_save_filter(WCHAR *filter, size_t size, const np_program_format *format, int formats) {
  size_t used = 0;
  for (int i = 0; i < formats + (np_pm_hp41() ? 1 : 0); i++) {
    const char *label = i == formats ? "HP-41 program" : i ? format[i].label : "Nonpareil program listing";
    const char *extension = i == formats ? "raw" : format[i].extension;
    WCHAR wide[96], end[16];
    np_pm_wide(label, wide, 96);
    np_pm_wide(extension, end, 16);
    int n = swprintf(filter + used, size - used - 1, L"%ls (*.%ls)", wide, end);
    used += (n > 0 ? (size_t)n : 0) + 1;
    n = swprintf(filter + used, size - used - 1, L"*.%ls", end);
    used += (n > 0 ? (size_t)n : 0) + 1;
  }
  filter[used] = 0;
}
static bool np_pm_choose(bool save, bool all, WCHAR path[MAX_PATH], const WCHAR *filter, int *chosen) {
  OPENFILENAMEW of = {0};
  of.lStructSize = sizeof of;
  of.hwndOwner = np_pm.window;
  of.lpstrFile = path;
  of.nMaxFile = MAX_PATH;
  if (all)
    of.lpstrFilter = L"HP-41 programs (*.raw)\0*.raw\0";
  else if (save)
    of.lpstrFilter = filter;
  else if (!np_pm_hp41())
    of.lpstrFilter = L"Program listings\0*.txt;*.lst;*.prog;*.10c;*.11c;*.12c;*.15c;*.16c;*.19c;*.25;*.25c;*.29c;*.33c;*.33e;*.34c;*.38c;*.38e;*.55;*.65;*.67;*.95c;*.97;*.10Clst;*.11Clst;"
                     L"*.12Clst;*.15Clst;*.16Clst\0All files\0*.*\0";
  else
    of.lpstrFilter = L"Program listings and HP-41 programs (*.lst, *.txt, *.prog, *.raw)\0"
                     L"*.lst;*.txt;*.prog;*.raw\0Program listings (*.lst, *.txt, *.prog)\0"
                     L"*.lst;*.txt;*.prog\0HP-41 programs (*.raw)\0*.raw\0All files\0*.*\0";
  /* With a default extension set, the dialog adds the chosen filter's. */
  of.lpstrDefExt = all ? L"raw" : L"txt";
  of.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  unsigned owner = calculator_number;
  bool ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
  if (owner != calculator_number || !IsWindow(np_pm.window)) return false;
  if (ok && chosen)
    *chosen = (int)of.nFilterIndex - 1;
  return ok;
}
static bool np_pm_write(const WCHAR *path, const void *data, size_t length) {
  WCHAR temp[MAX_PATH], dir[MAX_PATH];
  wcscpy(dir, path);
  WCHAR *slash = wcsrchr(dir, L'\\');
  if (!slash)
    return false;
  slash[1] = 0;
  if (!GetTempFileNameW(dir, L"npm", 0, temp))
    return false;
  FILE *f = _wfopen(temp, L"wb");
  bool ok = f && fwrite(data, 1, length, f) == length;
  if (f && fclose(f))
    ok = false;
  if (ok)
    ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
  if (!ok)
    DeleteFileW(temp);
  return ok;
}
static void np_pm_saved(const WCHAR *path) {
  const WCHAR *name = wcsrchr(path, L'\\');
  WCHAR line[MAX_PATH + 16];
  swprintf(line, MAX_PATH + 16, L"Saved %ls.", name ? name + 1 : path);
  SetWindowTextW(np_pm.status, line);
}
/* A .raw file holds programs as calculator memory has them, so a draft must be applied first. */
static bool np_pm_raw_blocked(void) {
  if (!np_pm.changed_under_draft && !IsWindowVisible(np_pm.listing) && !np_pm_has_edits())
    return false;
  np_pm_status("Apply or Reload first: a .raw file holds the programs as they are in calculator "
               "memory.");
  return true;
}
/* A pasted or imported listing takes the place of text typed in Edit as Text: ask first. */
static bool np_pm_replace_text(void) {
  if (!IsWindowVisible(np_pm.listing) || !SendMessageW(np_pm.listing, EM_GETMODIFY, 0, 0)) return true;
  np_app *a = np_pm_app();
  unsigned owner = calculator_number;
  return MessageBoxW(np_pm.window, L"This discards the unapplied edits here. Continue?", L"Program Memory",
                     MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) == IDOK && owner == calculator_number && np_pm_app() == a && IsWindow(np_pm.window);
}
static void np_pm_import_raw(const uint8_t *code, size_t length) {
  np_app *a = np_pm_app();
  unsigned owner = calculator_number;
  if ((np_editor_has_edits(&np_pm.editor) || IsWindowVisible(np_pm.listing)) &&
      MessageBoxW(np_pm.window,
                  L"Importing a .raw file adds its programs to calculator memory and discards "
                  L"the unapplied edits here. Continue?",
                  L"Program Memory", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
    return;
  if (owner != calculator_number || !a || np_pm_app() != a || !IsWindow(np_pm.window)) return;
  /* Imported programs go to the bottom of memory: the first is listed after the old ones. */
  int count = (int)SendMessageW(np_pm.catalog, CB_GETCOUNT, 0, 0);
  char message[256];
  bool ok = np_hp41_import_raw_report(a, code, length, message, sizeof message);
  if (ok) {
    np_pm_text_mode(false);
    int index = np_progmem_catalog(a, NULL, 0) > (size_t)count ? count : -1;
    np_pm_refresh_catalog(a, index);
  }
  np_pm_status(message);
}
static void np_pm_file_in(void) {
  WCHAR path[MAX_PATH] = L"";
  if (!np_pm_choose(false, false, path, NULL, NULL))
    return;
  FILE *f = _wfopen(path, L"rb");
  char *bytes = f ? malloc(262145) : NULL;
  size_t n = bytes ? fread(bytes, 1, 262145, f) : 0;
  bool ok = bytes && !ferror(f);
  if (f)
    fclose(f);
  if (ok && np_pm_hp41() && np_pm_raw_path(path)) {
    if (n > 8192)
      np_pm_status("The file is too large for HP-41 program memory.");
    else
      np_pm_import_raw((const uint8_t *)bytes, n);
  } else if (ok && n <= 262144) {
    char error[256];
    char *listing = np_listing_decode(bytes, n, error, sizeof error);
    if (!listing) np_pm_status(error);
    else if (np_pm_replace_text()) np_pm_import(listing, false);
    free(listing);
  } else
    np_pm_status("Cannot read the UTF-8 listing.");
  free(bytes);
}
/* A UTF-8 string as UTF-16LE with a byte order mark. */
static bool np_pm_write_utf16(const WCHAR *path, const char *text) {
  int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
  WCHAR *wide = n > 0 ? malloc((size_t)(n + 1) * sizeof *wide) : NULL;
  if (!wide)
    return false;
  wide[0] = 0xfeff;
  MultiByteToWideChar(CP_UTF8, 0, text, -1, wide + 1, n);
  bool ok = np_pm_write(path, wide, (size_t)n * sizeof *wide);
  free(wide);
  return ok;
}
/* text is our listing; typed is set when it comes from Edit as Text. */
static void np_pm_file_out(const char *text, const char *typed) {
  WCHAR path[MAX_PATH] = L"";
  if (np_pm_hp41()) {
    /* The program's own name suggests the file name. */
    WCHAR name[96] = L"";
    GetWindowTextW(np_pm.catalog, name, 96);
    WCHAR *end = wcsstr(name, L" (");
    if (end)
      *end = 0;
    for (WCHAR *c = name; *c; c++)
      if (wcschr(L"\\/:*?\"<>|", *c) || *c < 32)
        *c = L'_';
    if (wcscmp(name, L".END."))
      wcscpy(path, name);
  }
  np_program_format format[NP_PROGRAM_FORMATS];
  int formats = np_program_formats(np_firmware_listing_model(np_pm_app()), format), chosen = 0;
  WCHAR filter[640];
  np_pm_save_filter(filter, 640, format, formats);
  if (!np_pm_choose(true, false, path, filter, &chosen))
    return;
  if (chosen > 0 && chosen < formats && !np_pm_raw_path(path)) {
    char *other = typed ? np_editor_export_edited_as(&np_pm.editor, format[chosen].id, typed)
                        : np_editor_export_as(&np_pm.editor, format[chosen].id);
    if (!other)
      np_pm_status(np_pm.editor.message);
    else if (format[chosen].utf16 ? !np_pm_write_utf16(path, other)
                                  : !np_pm_write(path, other, strlen(other)))
      np_pm_status("Could not export the program.");
    else
      np_pm_saved(path);
    free(other);
    return;
  }
  if (np_pm_hp41() && np_pm_raw_path(path)) {
    if (np_pm_raw_blocked())
      return;
    np_app *a = np_pm_app();
    uint8_t code[8192];
    LRESULT index = SendMessageW(np_pm.catalog, CB_GETCURSEL, 0, 0);
    np_release(a);
    size_t n = index < 0 ? 0 : np_hp41_program_bytes(a, (size_t)index, code, sizeof code);
    if (!n)
      np_pm_status("This program cannot be written as .raw.");
    else if (!np_pm_write(path, code, n))
      np_pm_status("Could not export the program.");
    else
      np_pm_saved(path);
    return;
  }
  if (!np_pm_write(path, text, strlen(text)))
    np_pm_status("Could not export the listing.");
  else
    np_pm_saved(path);
}
static void np_pm_export_all(void) {
  if (!np_pm_hp41() || np_pm_raw_blocked())
    return;
  np_app *a = np_pm_app();
  uint8_t code[8192];
  np_release(a);
  size_t n = np_hp41_all_program_bytes(a, code, sizeof code);
  if (!n) {
    np_pm_status("No HP-41 programs to export.");
    return;
  }
  WCHAR path[MAX_PATH] = L"programs";
  if (!np_pm_choose(true, true, path, NULL, NULL))
    return;
  if (!np_pm_write(path, code, n))
    np_pm_status("Could not export the programs.");
  else
    np_pm_saved(path);
}

static void np_pm_transfer(WORD id) {
  bool editing = IsWindowVisible(np_pm.listing);
  if ((id == NP_PM_TEXT && editing) || (id == NP_PM_ACCEPT && !editing))
    return;
  if (id == NP_PM_CANCEL) {
    np_pm_text_mode(false);
    return;
  }
  if (id == NP_PM_FILE_IN) {
    np_pm_file_in();
    return;
  }
  if (id == NP_PM_EXPORT_ALL) {
    np_pm_export_all();
    return;
  }
  if (id == NP_PM_PASTE) {
    if (!OpenClipboard(np_pm.window)) {
      np_pm_status("Clipboard busy.");
      return;
    }
    HGLOBAL data = GetClipboardData(CF_UNICODETEXT);
    WCHAR *w = data ? GlobalLock(data) : NULL;
    size_t cap = data ? GlobalSize(data) / sizeof(WCHAR) : 0;
    const WCHAR *end = w ? wmemchr(w, 0, cap) : NULL;
    int n = end && end - w <= 262144
                ? WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, NULL, 0, NULL, NULL)
                : 0;
    char *value = n && n <= 262145 ? malloc(n) : NULL;
    if (value)
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, -1, value, n, NULL, NULL);
    if (w)
      GlobalUnlock(data);
    CloseClipboard();
    if (value) {
      if (np_pm_replace_text()) np_pm_import(value, true);
      free(value);
    } else
      np_pm_status("The clipboard text could not be read as a listing.");
    return;
  }
  char *text = editing ? np_pm_get_text() : id == NP_PM_TEXT || id == NP_PM_COPY
                  ? np_editor_text(&np_pm.editor) : np_editor_export_file(&np_pm.editor);
  if (!text && id == NP_PM_TEXT && np_progmem_catalog_for(np_pm_app()) == NP_PROGMEM_HP41_CATALOG &&
      !np_hp41_programs(np_pm_app(), NULL, 0))
    text = strdup("");
  if (!text) {
    np_pm_status(np_editor_unread_message(&np_pm.editor));
    return;
  }
  if (id == NP_PM_TEXT) {
    if (np_pm_show_text(text))
      np_pm_text_mode(true);
    else
      np_pm_status("Could not open the listing editor.");
  }
  if (id == NP_PM_ACCEPT)
    np_pm_import(text, true);
  if (id == NP_PM_COPY) {
    if (!editing && !np_pm_show_text(text)) {
      free(text);
      np_pm_status("Could not copy the listing.");
      return;
    }
    SendMessageW(np_pm.listing, EM_SETSEL, 0, -1);
    SendMessageW(np_pm.listing, WM_COPY, 0, 0);
  }
  if (id == NP_PM_FILE_OUT) {
    if (!editing)
      np_pm_file_out(text, NULL);
    else {
      char *listing = np_editor_export_edited_text(&np_pm.editor, text);
      if (listing) np_pm_file_out(listing, text);
      else np_pm_status("Could not export the listing. Check the edited steps.");
      free(listing);
    }
  }
  free(text);
}

static INT_PTR CALLBACK np_pm_new_dialog(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  (void)lp;
  enum { NAME = 10, ERROR_TEXT };
  if (msg == WM_INITDIALOG) {
    SetWindowLongPtr(w, DWLP_USER, calculator_number);
    SetWindowTextW(w, L"New Program");
    RECT frame = {0, 0, 314, 150};
    AdjustWindowRectEx(&frame, GetWindowLong(w, GWL_STYLE), FALSE, GetWindowLong(w, GWL_EXSTYLE));
    SetWindowPos(w, NULL, 0, 0, frame.right - frame.left, frame.bottom - frame.top,
                 SWP_NOMOVE | SWP_NOZORDER);
    const struct {
      const WCHAR *class_name, *text;
      DWORD ex, style;
      int x, y, width, height, id;
    } controls[] = {
        {L"STATIC", L"Program name (optional)", 0, 0, 12, 12, 290, 20, 0},
        {L"EDIT", L"", WS_EX_CLIENTEDGE, ES_AUTOHSCROLL | WS_TABSTOP, 12, 34, 290, 25, NAME},
        {L"STATIC", L"", 0, SS_NOPREFIX, 12, 65, 290, 42, ERROR_TEXT},
        {L"BUTTON", L"Create", 0, BS_DEFPUSHBUTTON | WS_TABSTOP, 122, 111, 86, 27, IDOK},
        {L"BUTTON", L"Cancel", 0, WS_TABSTOP, 216, 111, 86, 27, IDCANCEL},
    };
    for (unsigned i = 0; i < sizeof controls / sizeof controls[0]; i++) {
      HWND child = CreateWindowExW(controls[i].ex, controls[i].class_name, controls[i].text,
                                   WS_CHILD | WS_VISIBLE | controls[i].style, controls[i].x,
                                   controls[i].y, controls[i].width, controls[i].height,
                                   w, (HMENU)(INT_PTR)controls[i].id, GetModuleHandle(NULL), NULL);
      SendMessage(child, WM_SETFONT, (WPARAM)np_pm.font, FALSE);
    }
    return TRUE;
  }
  if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
    if ((unsigned)GetWindowLongPtr(w, DWLP_USER) != calculator_number) {
      EndDialog(w, IDCANCEL);
      return TRUE;
    }
    WCHAR wide[64];
    char name[256];
    const char *input = NULL;
    if (GetWindowTextLengthW(GetDlgItem(w, NAME)) < ARRAYSIZE(wide)) {
      GetDlgItemTextW(w, NAME, wide, ARRAYSIZE(wide));
      if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, name, sizeof name, NULL, NULL))
        input = name;
    }
    if (np_editor_new_program(&np_pm.editor, input))
      EndDialog(w, IDOK);
    else {
      WCHAR error[320];
      np_pm_wide(np_pm.editor.message, error, ARRAYSIZE(error));
      SetDlgItemTextW(w, ERROR_TEXT, error);
    }
    return TRUE;
  }
  if (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) {
    EndDialog(w, IDCANCEL);
    return TRUE;
  }
  return FALSE;
}

static void np_pm_new(void) {
  struct { DLGTEMPLATE t; WORD menu, cls, title; } tpl = {{0}, 0, 0, 0};
  tpl.t.style = DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU;
  tpl.t.cx = 170;
  tpl.t.cy = 100;
  if (DialogBoxIndirectParamW(GetModuleHandle(NULL), &tpl.t, np_pm.window, np_pm_new_dialog, 0) == IDOK) {
    np_pm_updated(true, 1);
    SendMessageW(np_pm.mnemonic_picker, CB_SETCURSEL, 0, 0);
    SetFocus(np_pm.list);
  }
}

static void np_pm_command(WORD id) {
  if (held_draft(np_pm.window) || (np_pm.changed_under_draft && id == NP_PM_APPLY)) return;
  np_app *a = np_pm_app();
  if (!a) return;
  if (strcmp(np_pm.model, np_pm_model()) && id != NP_PM_RELOAD) {
    np_pm_refresh(false);     /* another calculator was opened */
    return;
  }
  np_pm_finish_inline(false);
  int row = np_pm_selected();
  if (id == NP_PM_NEW)
    np_pm_new();
  else if (id == NP_PM_UNDO || id == NP_PM_REDO) {
    np_pm_updated(np_editor_history(&np_pm.editor, id == NP_PM_REDO), row);
  } else if ((id >= NP_PM_TEXT && id <= NP_PM_ACCEPT) || id == NP_PM_EXPORT_ALL || id == NP_PM_CANCEL)
    np_pm_transfer(id);
  else if (id == NP_PM_RELOAD)
    np_pm_refresh(true);
  else if (np_pm.ready) {
    if (id == NP_PM_APPLY)
      np_pm_apply();
    if (id == NP_PM_REMOVE)
      np_pm_updated(np_editor_edit(&np_pm.editor, "delete", row, ""), row);
    if (id == NP_PM_INSERT || id == NP_PM_CHANGE) {
      int choice = (int)SendMessageW(np_pm.mnemonic_picker, CB_GETCURSEL, 0, 0) - 1;
      if (choice < 0 || choice >= np_pm.editor.choices.count) {
        np_pm_status("Choose an instruction.");
        return;
      }
      if (id == NP_PM_INSERT && row < 0)
        row = np_pm_count();
      np_pm_updated(np_editor_edit(&np_pm.editor, id == NP_PM_INSERT ? "insert" : "replace", row,
                                   np_pm.editor.choices.row[choice].codes),
                    row);
    }
  }
}

/* A row of buttons: WEIGHT[i] shares of the width each, MARGIN between neighbors and a
   separator line centered in a wider gap where GROUP[i] (after button i) is set. */
static void np_pm_button_row(HWND *buttons, const int *weight, const bool *group, int count,
                             HWND *separators, int left, int right, int y, int row) {
  int margin = np_pm_px(6), gap = np_pm_px(17), total = 0, gaps = 0;
  for (int i = 0; i < count; i++) {
    total += weight[i];
    if (i + 1 < count)
      gaps += group[i] ? gap : margin;
  }
  int room = right - left - gaps, x = left, used = 0, separator = 0;
  for (int i = 0; i < count; i++) {
    int width = room * (used + weight[i]) / total - room * used / total;
    used += weight[i];
    MoveWindow(buttons[i], x, y, width, row, TRUE);
    x += width;
    if (i + 1 < count) {
      if (group[i]) {
        MoveWindow(separators[separator++], x + gap / 2 - 1, y + 3, 2, row - 6, TRUE);
        x += gap;
      } else
        x += margin;
    }
  }
}

static void np_pm_layout(void) {
  RECT c;
  if (!np_pm.list || !GetClientRect(np_pm.window, &c)) return;
  int margin = np_pm_px(6), row = np_pm_px(24), text = np_pm_px(16);
  int y = margin;
  if (np_pm.catalog) {
    int label = np_pm_px(52), fresh = np_pm_px(76), dropped = np_pm_px(250);
    int width = c.right - label - 3 * margin;
    HWND new_button = GetDlgItem(np_pm.window, NP_PM_NEW);
    if (new_button) {
      width -= fresh + margin;
      MoveWindow(new_button, c.right - fresh - margin, y, fresh, row, TRUE);
    }
    if (width < 50) width = 50;
    MoveWindow(np_pm.program_label, margin, y, label, row, TRUE);
    MoveWindow(np_pm.catalog, label + 2 * margin, y, width, dropped, TRUE);
    y += row + margin;
  }
  /* [Edit as Text] | [Import...] [Export...] [Export All...] | [Copy] [Paste] */
  HWND top[] = {GetDlgItem(np_pm.window, NP_PM_TEXT),     GetDlgItem(np_pm.window, NP_PM_FILE_IN),
                GetDlgItem(np_pm.window, NP_PM_FILE_OUT), GetDlgItem(np_pm.window, NP_PM_EXPORT_ALL),
                GetDlgItem(np_pm.window, NP_PM_COPY),     GetDlgItem(np_pm.window, NP_PM_PASTE)};
  static const int top_weight[] = {1, 1, 1, 1, 1, 1};
  static const bool top_group[] = {true, false, false, true, false};
  np_pm_button_row(top, top_weight, top_group, 6, np_pm.separator, margin, c.right - margin, y, row);
  int button = (c.right - 2 * margin - 2 * np_pm_px(17) - 3 * margin) / 6;
  y += row + margin;
  /* While the listing is edited: [Cancel] at the left, [Convert Text to Steps] at the right,
     wide enough for its words. */
  if (IsWindowVisible(np_pm.listing)) {
    HWND accept = GetDlgItem(np_pm.window, NP_PM_ACCEPT);
    int accept_width = button;
    char label[64];
    int length = GetWindowTextA(accept, label, sizeof label);
    HDC dc = GetDC(accept);
    HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessage(accept, WM_GETFONT, 0, 0));
    SIZE extent;
    if (GetTextExtentPoint32A(dc, label, length, &extent) && extent.cx + 2 * margin > accept_width)
      accept_width = extent.cx + 2 * margin;
    SelectObject(dc, old);
    ReleaseDC(accept, dc);
    MoveWindow(GetDlgItem(np_pm.window, NP_PM_CANCEL), margin, y, button, row, TRUE);
    MoveWindow(accept, c.right - margin - accept_width, y, accept_width, row, TRUE);
    y += row + margin;
  }
  /* From the bottom: the status line, the buttons, the instruction list. */
  int status_y = c.bottom - margin / 2 - text;
  int buttons_y = status_y - margin / 2 - row;
  int picker_y = buttons_y - margin - row;
  MoveWindow(np_pm.status, margin, status_y, c.right - 2 * margin, text, TRUE);
  MoveWindow(np_pm.mnemonic_picker, margin, picker_y, c.right - 2 * margin, np_pm_px(250), TRUE);
  /* [Reload] | [Insert Step] [Change Step] [Remove Step] | [Undo] [Redo] | [Apply] */
  HWND bottom[] = {np_pm.reload, np_pm.insert, np_pm.change, np_pm.remove,
                   GetDlgItem(np_pm.window, NP_PM_UNDO), GetDlgItem(np_pm.window, NP_PM_REDO),
                   np_pm.apply};
  static const int bottom_weight[] = {72, 91, 91, 91, 58, 58, 75};
  static const bool bottom_group[] = {true, false, false, true, false, true};
  np_pm_button_row(bottom, bottom_weight, bottom_group, 7, np_pm.separator + 2, margin,
                   c.right - margin, buttons_y, row);
  int height = picker_y - margin - y;
  if (height < 40) height = 40;
  MoveWindow(np_pm.listing, margin, y, c.right - 2 * margin, height, TRUE);
  MoveWindow(np_pm.list, margin, y, c.right - 2 * margin, height, TRUE);
  np_step_list_columns(np_pm.list, false, np_pm.catalog != NULL, c.right - 2 * margin);
}

/* The report control's built-in label editor suppresses subitem zero while
   editing. Use an independent child over subitem one so Step stays visible. */
static void np_pm_finish_inline(bool accept) {
  HWND field = np_pm.inline_edit;
  if (!field)
    return;
  int row = np_pm.inline_row;
  np_pm.inline_edit = NULL;
  bool picker = np_pm.inline_picker;
  np_pm.inline_picker = false;
  LRESULT choice = picker ? SendMessage(field, CB_GETCURSEL, 0, 0) : CB_ERR;
  LRESULT index = choice == CB_ERR ? CB_ERR : SendMessage(field, CB_GETITEMDATA, choice, 0);
  char codes[3072];
  WCHAR wide[3072];
  GetWindowTextW(field, wide, 3072);
  if (!WideCharToMultiByte(CP_UTF8, 0, wide, -1, codes, sizeof codes, NULL, NULL))
    codes[0] = 0;
  if (!accept || row < 0 || row >= np_pm_count() || strcmp(np_pm.model, np_pm_model())) {
    DestroyWindow(field);
    return;
  }
  const char *value = codes;
  char mnemonic[sizeof codes + 1];
  if (picker) {
    if (index != CB_ERR && index >= 0 && index < np_pm.editor.choices.count)
      value = np_pm.editor.choices.row[index].codes;
    else if (np_pm.editor.kind == NP_PROGMEM_HP41_CATALOG) {
      snprintf(mnemonic, sizeof mnemonic, "=%s", codes);
      value = mnemonic;
    } else {
      np_pm_status("Choose an instruction from the filtered list.");
      value = NULL;
    }
  }
  bool ok = value && np_editor_edit(&np_pm.editor, "replace", row, value);
  if (value) np_pm_updated(ok, row);
  if (asking_tool && !ok) {
    np_pm.inline_edit = field;
    np_pm.inline_picker = picker;
    SetFocus(field);
  } else DestroyWindow(field);
}

static LRESULT CALLBACK np_pm_cell_proc(HWND field, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id,
                                        DWORD_PTR data) {
  if (msg == WM_GETDLGCODE)
    return DLGC_WANTALLKEYS;
  if (held_draft(np_pm.window) && (msg == WM_KEYDOWN || msg == WM_KILLFOCUS))
    return DefSubclassProc(field, msg, wp, lp);
  if (msg == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_ESCAPE || wp == VK_TAB)) {
    np_pm_finish_inline(wp != VK_ESCAPE);
    SetFocus(np_pm.list);
    return 0;
  }
  if (msg == WM_KILLFOCUS && !asking_tool && np_pm.inline_edit == field) {
    np_pm_finish_inline(true);
    return 0;
  }
  return DefSubclassProc(field, msg, wp, lp);
}

/* The main picker already contains the model- and shift-specific vocabulary.
   Store its catalog index on each match so filtering never changes identity. */
static void np_pm_filter_picker(HWND combo, const WCHAR *query) {
  np_pm.filtering = true;
  SendMessage(combo, CB_SHOWDROPDOWN, FALSE, 0);
  SendMessage(combo, CB_RESETCONTENT, 0, 0);
  int count = (int)SendMessage(np_pm.mnemonic_picker, CB_GETCOUNT, 0, 0);
  for (int i = 1; i < count; i++) {
    WCHAR label[240];
    SendMessageW(np_pm.mnemonic_picker, CB_GETLBTEXT, i, (LPARAM)label);
    if (*query && FindNLSStringEx(LOCALE_NAME_INVARIANT, FIND_FROMSTART | NORM_IGNORECASE,
                                 label, -1, query, -1, NULL, NULL, NULL, 0) < 0) continue;
    LRESULT at = SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)label);
    if (at >= 0) SendMessage(combo, CB_SETITEMDATA, at, i - 1);
  }
  SendMessage(combo, CB_SHOWDROPDOWN, TRUE, 0);
  SetWindowTextW(combo, query);
  int end = (int)wcslen(query);
  SendMessage(combo, CB_SETEDITSEL, 0, MAKELPARAM(end, end));
  InvalidateRect(combo, NULL, TRUE);
  np_pm.filtering = false;
}

static void np_pm_start_picker(int row) {
  RECT cell;
  if (row < 0 || row >= np_pm_count() || np_pm.inline_edit || !np_pm.mnemonic_picker)
    return;
  ListView_EnsureVisible(np_pm.list, row, FALSE);
  if (!ListView_GetSubItemRect(np_pm.list, row, 2, LVIR_BOUNDS, &cell)) return;
  MapWindowPoints(np_pm.list, np_pm.window, (POINT *)&cell, 2);
  HWND combo = CreateWindowExW(0, L"COMBOBOX", NULL, WS_CHILD | WS_VISIBLE | WS_VSCROLL |
      CBS_DROPDOWN | CBS_AUTOHSCROLL | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
      cell.left, cell.top, cell.right - cell.left, 230, np_pm.window,
      (HMENU)NP_PM_ROW_PICKER, GetModuleHandle(NULL), NULL);
  if (!combo) return;
  COMBOBOXINFO info = {.cbSize = sizeof info};
  if (!GetComboBoxInfo(combo, &info) || !SetWindowSubclass(info.hwndItem, np_pm_cell_proc, 1, 0)) {
    DestroyWindow(combo);
    return;
  }
  np_pm.inline_edit = combo;
  np_pm.inline_picker = true;
  np_pm.inline_row = row;
  SendMessage(combo, WM_SETFONT, (WPARAM)np_pm.font, TRUE);
  SendMessage(combo, CB_SETITEMHEIGHT, -1, cell.bottom - cell.top - 4);
  SendMessage(combo, CB_LIMITTEXT, 120, 0);
  SetWindowPos(combo, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
  SetFocus(info.hwndItem);
  np_pm_filter_picker(combo, L"");
  int current = (int)SendMessageW(np_pm.mnemonic_picker, CB_GETCURSEL, 0, 0) - 1;
  if (current >= 0)
    SendMessage(combo, CB_SETCURSEL, current, 0);
  SendMessage(combo, CB_SETEDITSEL, 0, MAKELPARAM(0, -1));
}

static void np_pm_start_inline(int row) {
  RECT cell;
  if (row < 0 || row >= np_pm_count() || np_pm.inline_edit)
    return;
  ListView_EnsureVisible(np_pm.list, row, FALSE);
  if (!ListView_GetSubItemRect(np_pm.list, row, 1, LVIR_BOUNDS, &cell))
    return;
  const char *codes = np_pm.editor.draft->row[row].codes;
  HWND field = CreateWindowExA(0, "EDIT", codes, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                               cell.left, cell.top, cell.right - cell.left, cell.bottom - cell.top,
                               np_pm.list, NULL, GetModuleHandle(NULL), NULL);
  if (!field)
    return;
  if (!SetWindowSubclass(field, np_pm_cell_proc, 1, 0)) {
    DestroyWindow(field);
    return;
  }
  np_pm.inline_row = row;
  np_pm.inline_edit = field;
  SendMessage(field, WM_SETFONT, (WPARAM)np_pm.font, TRUE);
  SendMessage(field, EM_SETLIMITTEXT, 3071, 0);
  SetFocus(field);
  SendMessage(field, EM_SETSEL, 0, -1);
}

static bool np_pm_apply_pending(void) {
  if (np_pm.changed_under_draft || strcmp(np_pm.model, np_pm_model())) return false;
  np_pm_finish_inline(true);
  if (np_pm.inline_edit) return false;
  if (IsWindowVisible(np_pm.listing) && SendMessageW(np_pm.listing, EM_GETMODIFY, 0, 0)) {
    char *text = np_pm_get_text();
    if (!text) {
      np_pm_status("Error: Could not read the listing.");
      return false;
    }
    bool converted = np_pm_import(text, true);
    free(text);
    if (!converted) return false;
  }
  return !np_editor_has_edits(&np_pm.editor) || np_pm_apply();
}

static LRESULT CALLBACK np_pm_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (held_draft(w) && (msg == WM_COMMAND || msg == WM_NOTIFY)) return 0;
  switch (msg) {
  case WM_DRAWITEM: {
    DRAWITEMSTRUCT *item = (DRAWITEMSTRUCT *)lp;
    if (item->CtlID == NP_PM_LIST) {
      SetDCBrushColor(item->hDC, np_step_row_color((item->itemState & ODS_SELECTED) != 0));
      FillRect(item->hDC, &item->rcItem, GetStockObject(DC_BRUSH));
      np_step_draw_cells(item, false, np_pm.value_font, &np_pm.mnemonics);
      return TRUE;
    }
    if (item->CtlID != NP_PM_ROW_PICKER) break;
    int saved = SaveDC(item->hDC);
    bool selected = (item->itemState & ODS_SELECTED) != 0;
    FillRect(item->hDC, &item->rcItem, GetSysColorBrush(selected ? COLOR_HIGHLIGHT : COLOR_WINDOW));
    if (item->itemID != (UINT)-1) {
      WCHAR label[240];
      SendMessageW(item->hwndItem, CB_GETLBTEXT, item->itemID, (LPARAM)label);
      SetTextColor(item->hDC, GetSysColor(selected ? COLOR_HIGHLIGHTTEXT : COLOR_WINDOWTEXT));
      SetBkMode(item->hDC, TRANSPARENT);
      RECT r = item->rcItem;
      r.left += 3;
      DrawTextW(item->hDC, label, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }
    if (item->itemState & ODS_FOCUS) DrawFocusRect(item->hDC, &item->rcItem);
    RestoreDC(item->hDC, saved);
    return TRUE;
  }
  case WM_MEASUREITEM:
    if (wp == NP_PM_ROW_PICKER) {
      ((MEASUREITEMSTRUCT *)lp)->itemHeight = np_pm_px(20);
      return TRUE;
    }
    if (wp == NP_PM_LIST) {
      ((MEASUREITEMSTRUCT *)lp)->itemHeight = np_step_row_height(w, np_pm.value_font, np_pm.font);
      return TRUE;
    }
    break;
  case WM_APP + 94:
    if (!asking_tool && np_pm.inline_edit == (HWND)lp && np_pm.inline_picker) np_pm_finish_inline(wp != 0);
    return 0;
  case WM_GETMINMAXINFO:
    if (np_pm.mnemonic_picker) {
      MINMAXINFO *limits = (MINMAXINFO *)lp;
      limits->ptMinTrackSize.x = np_pm_px(460);
      limits->ptMinTrackSize.y = np_pm_px(220);
      return 0;
    }
    break;
  case WM_SIZE:
    np_pm_finish_inline(true);
    np_pm_layout();
    return 0;
  case WM_SETFOCUS:
    SetFocus(np_pm.catalog && IsWindowEnabled(np_pm.catalog) ? np_pm.catalog : np_pm.list);
    return 0;
  case WM_ACTIVATE:
    /* The calculator can have been switched while the window was open. */
    if (LOWORD(wp) != WA_INACTIVE && np_pm.list && strcmp(np_pm.model, np_pm_model()))
      np_pm_refresh(false);
    return 0;
  case WM_COMMAND:
    if (LOWORD(wp) == NP_PM_ROW_PICKER && (HWND)lp == np_pm.inline_edit && !np_pm.filtering) {
      if (HIWORD(wp) == CBN_EDITCHANGE) {
        WCHAR query[144];
        GetWindowTextW((HWND)lp, query, 144);
        np_pm_filter_picker((HWND)lp, query);
      } else if (HIWORD(wp) == CBN_SELENDOK || HIWORD(wp) == CBN_KILLFOCUS)
        PostMessage(w, WM_APP + 94, HIWORD(wp) == CBN_SELENDOK, lp);
      return 0;
    }
    if (LOWORD(wp) == NP_PM_PROGRAM && HIWORD(wp) == CBN_SELCHANGE) {
      np_pm_view_selection();
      return 0;
    }
    if (HIWORD(wp) == BN_CLICKED) {
      np_pm_command(LOWORD(wp));
      return 0;
    }
    break;
  case WM_NOTIFY: {
    NMHDR *h = (NMHDR *)lp;
    if (np_pm.ready && h->idFrom == NP_PM_LIST) {
      if (h->code == NM_DBLCLK || (h->code == LVN_KEYDOWN && ((NMLVKEYDOWN *)lp)->wVKey == VK_F2)) {
        if (h->code == NM_DBLCLK && ((NMITEMACTIVATE *)lp)->iSubItem == 2)
          np_pm_start_picker(((NMITEMACTIVATE *)lp)->iItem);
        else np_pm_start_inline(np_pm_selected());
        return 0;
      }
      if (h->code == LVN_BEGINSCROLL && np_pm.inline_edit)
        np_pm_finish_inline(true);
    }
    if (h->idFrom == NP_PM_LIST && h->code == LVN_ITEMCHANGED) {
      int at = np_pm_selected();
      if (np_pm.mnemonic_picker) {
        const NMLISTVIEW *change = (const NMLISTVIEW *)lp;
        if ((change->uChanged & LVIF_STATE) && ((change->uOldState ^ change->uNewState) & LVIS_SELECTED)) {
          const char *model = np_pm_model();
          if (!strcmp(model, "55"))
            np_pm_fill_mnemonics(np_pm_hp55_shift(model, at < 0 ? np_pm_count() : at));
          int choice = 0;
          if (at >= 0)
            for (int i = 0; i < np_pm.editor.choices.count; i++) {
              if (!strcmp(np_pm.editor.choices.row[i].codes, np_pm.editor.draft->row[at].codes)) {
                choice = i + 1;
                break;
              }
            }
          SendMessageW(np_pm.mnemonic_picker, CB_SETCURSEL, choice, 0);
        }
      }
      EnableWindow(np_pm.change, at >= 0);
      EnableWindow(np_pm.remove, at >= 0);
    }
    break;
  }
  case WM_CLOSE:
    if (!tool_may_close(w, NP_EDIT_PROGRAM)) return 0;
    break;
  case WM_DESTROY:
    np_pm.inline_picker = false;
    np_pm.window = np_pm.list = np_pm.status = NULL;
    np_pm.reload = np_pm.insert = np_pm.change = np_pm.remove = np_pm.apply = NULL;
    np_pm.program_label = np_pm.catalog = np_pm.mnemonic_picker = NULL;
    np_pm.draft_catalog_item = false;
    np_editor_close(&np_pm.editor);
    np_mnemonic_fonts_close(&np_pm.mnemonics);
    if (np_pm.value_font != listing_font) DeleteObject(np_pm.value_font);
    np_pm.value_font = NULL;
    np_pm.tips = NULL;
    np_pm.listing = np_pm.inline_edit = NULL;
    memset(np_pm.separator, 0, sizeof np_pm.separator);
    np_pm.model[0] = 0;
    np_pm.ready = false;
    return 0;
  }
  return DefWindowProcA(w, msg, wp, lp);
}

static bool np_win32_program_memory_message(MSG *message) {
  if (!IsWindowVisible(np_pm.window) ||
      (message->hwnd != np_pm.window && !IsChild(np_pm.window, message->hwnd)))
    return false;
  if (message->message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000) && !np_pm.inline_edit &&
      !IsWindowVisible(np_pm.listing) && (message->wParam == 'Z' || message->wParam == 'Y')) {
    np_pm_command(message->wParam == 'Z' ? NP_PM_UNDO : NP_PM_REDO);
    return true;
  }
  return IsDialogMessageW(np_pm.window, message);
}

static void np_win32_program_memory_close(void) {
  if (IsWindow(np_pm.window)) DestroyWindow(np_pm.window);
}

/* The program editor's fixed-width font: DejaVu Sans Mono, embedded as resource 3 and loaded for this
   process only, at the size of the window's font. It has the symbols the listings use (R⬇, x≠0, ↔)
   that the system's fixed fonts lack, so the step numbers, braces and columns line up. */
static HFONT np_pm_mono_font(HFONT base) {
  static int state; /* 0 unknown, 1 loaded, -1 unavailable */
  static HFONT mono;
  if (!state) {
    HRSRC r = FindResourceA(NULL, MAKEINTRESOURCEA(3), MAKEINTRESOURCEA(10)); /* RT_RCDATA */
    HGLOBAL g = r ? LoadResource(NULL, r) : NULL;
    void *data = g ? LockResource(g) : NULL;
    DWORD fonts = 0;
    LOGFONTW face = {0};
    if (data && AddFontMemResourceEx(data, SizeofResource(NULL, r), NULL, &fonts) && fonts &&
        GetObjectW(base, sizeof face, &face)) {
      wcscpy(face.lfFaceName, L"DejaVu Sans Mono");
      face.lfWidth = 0;
      face.lfWeight = FW_NORMAL;
      face.lfItalic = 0;
      face.lfCharSet = DEFAULT_CHARSET;
      face.lfPitchAndFamily = FIXED_PITCH | FF_MODERN;
      mono = CreateFontIndirectW(&face);
    }
    state = mono ? 1 : -1;
  }
  return mono ? mono : base;
}

/* A catalog and New button belong to the calculator, not to the frame. */
static void np_pm_controls(np_progmem_catalog_kind kind) {
  HFONT font = np_pm.font;
  if (np_pm.catalog) {
    DestroyWindow(np_pm.catalog);
    DestroyWindow(np_pm.program_label);
    np_pm.catalog = np_pm.program_label = NULL;
  }
  HWND create = GetDlgItem(np_pm.window, NP_PM_NEW);
  if (create) DestroyWindow(create);
  np_pm.draft_catalog_item = false;
  if (kind == NP_PROGMEM_HP41_CATALOG || kind == NP_PROGMEM_HP95C_SLOTS) {
    np_pm.program_label = CreateWindowExW(0, L"STATIC", L"Program",
                                         WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
                                         0, 0, 0, 0, np_pm.window,
                                         NULL, GetModuleHandle(NULL), NULL);
    np_pm.catalog = CreateWindowExW(0, L"COMBOBOX", NULL,
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                    WS_VSCROLL | CBS_DROPDOWNLIST,
                                    0, 0, 0, 0, np_pm.window,
                                    (HMENU)NP_PM_PROGRAM, GetModuleHandle(NULL), NULL);
  }
  if (kind == NP_PROGMEM_HP41_CATALOG) {
    HWND new_button = CreateWindowExW(0, L"BUTTON", L"New...", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                       0, 0, 0, 0, np_pm.window, (HMENU)NP_PM_NEW,
                                       GetModuleHandle(NULL), NULL);
    SendMessage(new_button, WM_SETFONT, (WPARAM)font, FALSE);
  }
  if (np_pm.catalog) {
    SendMessage(np_pm.catalog, WM_SETFONT, (WPARAM)font, FALSE);
    SendMessage(np_pm.program_label, WM_SETFONT, (WPARAM)font, FALSE);
  }
}

static bool np_pm_has_edits(void) {
  return np_pm.window && (np_pm.inline_edit || np_editor_has_edits(&np_pm.editor) ||
         (IsWindowVisible(np_pm.listing) && SendMessageW(np_pm.listing, EM_GETMODIFY, 0, 0)));
}

static void np_pm_follow(void) {
  bool discarded = np_pm_has_edits();
  np_pm_finish_inline(false);
  if (IsWindowVisible(np_pm.listing)) np_pm_text_mode(false);
  SetWindowTextW(np_pm.listing, L"");
  np_editor_close(&np_pm.editor);
  np_pm.ready = false;
  np_progmem_catalog_kind kind = np_progmem_catalog_for(np_pm_app());
  np_pm_controls(kind);
  np_step_list_heading(np_pm.list, false, kind == NP_PROGMEM_HP41_CATALOG);
  np_pm_layout();
  np_pm_refresh(true);
  if (discarded && np_pm.ready) np_pm_status("Program memory changed; the unapplied edits were discarded.");
}

static void np_win32_program_memory_show(HWND owner, np_app **app, HFONT font,
                                         int x, int y) {
  if (IsWindow(np_pm.window)) {
    ShowWindow(np_pm.window, SW_SHOW);
    if (strcmp(np_pm.model, np_pm_model())) np_pm_refresh(false);
    return;
  }
  np_pm.app = app;
  np_pm.font = font;
  np_pm.owner = owner;
  np_progmem_catalog_kind kind = np_progmem_catalog_for(np_pm_app());
  int width = 640, height = 460;
  np_pm_place(&x, &y, &width, &height);
  np_pm.window =
      tool_create(owner, NP_UX_PROGRAM_MEMORY, "NonpareilProgramMemory", NULL, x, y, width, height, 0, NULL);
  if (!np_pm.window) return;
  np_pm_controls(kind);
  /* Created in tab order, top to bottom. */
  HINSTANCE instance = GetModuleHandle(NULL);
  const struct { const char *label; int id; } transfer[] = {
      {"Edit as Text", NP_PM_TEXT}, {"Import...", NP_PM_FILE_IN},
      {"Export...", NP_PM_FILE_OUT},   {"Export All...", NP_PM_EXPORT_ALL},
      {"Copy", NP_PM_COPY},            {"Paste", NP_PM_PASTE},
      {"Cancel", NP_PM_CANCEL},        {"Convert Text to Steps", NP_PM_ACCEPT}};
  for (unsigned i = 0; i < sizeof transfer / sizeof transfer[0]; i++) {
    bool bar = transfer[i].id == NP_PM_CANCEL || transfer[i].id == NP_PM_ACCEPT;
    HWND btn = CreateWindowExA(0, "BUTTON", transfer[i].label,
                               WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON | (bar ? 0 : WS_VISIBLE), 0, 0,
                               0, 0, np_pm.window, (HMENU)(INT_PTR)transfer[i].id, instance, NULL);
    SendMessage(btn, WM_SETFONT, (WPARAM)font, FALSE);
  }
  DWORD tabstop = WS_TABSTOP;
  np_pm.value_font = calculator_value_font();
  np_mnemonic_fonts_open(&np_pm.mnemonics, font);
  np_pm.list = np_step_list_create(np_pm.window, NP_PM_LIST, false, np_pm.value_font, font);
  np_step_list_heading(np_pm.list, false, kind == NP_PROGMEM_HP41_CATALOG);
  np_pm.listing = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                  WS_CHILD | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_WANTRETURN |
                                      ES_AUTOVSCROLL,
                                  0, 0, 0, 0, np_pm.window, NULL, instance, NULL);
  SendMessageW(np_pm.listing, EM_SETLIMITTEXT, 262144, 0);
  np_pm.mnemonic_picker = CreateWindowExW(0, L"COMBOBOX", NULL,
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                          WS_VSCROLL | CBS_DROPDOWNLIST,
                                          0, 0, 0, 0, np_pm.window,
                                          (HMENU)NP_PM_MNEMONIC, instance, NULL);
  struct { const char *label; int id;
  } buttons[] = {{"&Reload", NP_PM_RELOAD},      {"&Insert Step", NP_PM_INSERT},
                 {"&Change Step", NP_PM_CHANGE}, {"Re&move Step", NP_PM_REMOVE},
                 {"&Undo", NP_PM_UNDO},          {"Red&o", NP_PM_REDO},
                 {"&Apply", NP_PM_APPLY}};
  for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; i++) {
    CreateWindowExA(0, "BUTTON", buttons[i].label,
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | tabstop, 0, 0, 0, 0,
                    np_pm.window, (HMENU)(INT_PTR)buttons[i].id, instance, NULL);
  }
  np_pm.reload = GetDlgItem(np_pm.window, NP_PM_RELOAD);
  np_pm.insert = GetDlgItem(np_pm.window, NP_PM_INSERT);
  np_pm.change = GetDlgItem(np_pm.window, NP_PM_CHANGE);
  np_pm.remove = GetDlgItem(np_pm.window, NP_PM_REMOVE);
  np_pm.apply = GetDlgItem(np_pm.window, NP_PM_APPLY);
  np_pm.status = CreateWindowExA(0, "STATIC", "",
                                 WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP | SS_ENDELLIPSIS | SS_NOPREFIX,
                                 0, 0, 0, 0, np_pm.window,
                                 (HMENU)NP_PM_STATUS, instance, NULL);
  for (int i = 0; i < NP_PM_SEPARATORS; i++)
    np_pm.separator[i] = CreateWindowExW(0, L"STATIC", NULL, WS_CHILD | WS_VISIBLE | SS_ETCHEDVERT,
                                         0, 0, 0, 0, np_pm.window, NULL, instance, NULL);
  HWND children[] = {GetDlgItem(np_pm.window, NP_PM_UNDO),
                     GetDlgItem(np_pm.window, NP_PM_REDO),
                     np_pm.reload,
                     np_pm.insert,
                     np_pm.change,
                     np_pm.remove,
                     np_pm.apply,
                     np_pm.status,
                     np_pm.catalog,
                     np_pm.program_label,
                     np_pm.mnemonic_picker};
  for (unsigned i = 0; i < sizeof children / sizeof children[0]; i++)
    if (children[i]) SendMessage(children[i], WM_SETFONT, (WPARAM)font, FALSE);
  SendMessage(np_pm.listing, WM_SETFONT, (WPARAM)np_pm_mono_font(font), FALSE);
  np_pm.tips = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                               np_pm.window, NULL, GetModuleHandle(NULL), NULL);
  np_pm_tip(NP_PM_UNDO, np_pm.history_tip[0], TTM_ADDTOOLW);
  np_pm_tip(NP_PM_REDO, np_pm.history_tip[1], TTM_ADDTOOLW);
  np_pm_tip(NP_PM_RELOAD, L"Discard all unapplied changes and reread from the calculator",
            TTM_ADDTOOLW);
  np_pm_layout();
  np_pm_refresh(false);
  ShowWindow(np_pm.window, SW_SHOW);
}
#endif /* NP_WIN32_PROGRAM_MEMORY_H */
