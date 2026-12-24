/* SPDX-License-Identifier: GPL-2.0-or-later */
/* UI thread only. Windows supplies the title bar, menu and control parts.
   Nonpareil supplies the client brushes for its own tool windows. */
#ifndef NP_WIN32_THEME_H
#define NP_WIN32_THEME_H
#include <stdbool.h>
#include <commctrl.h>
#include "win32_about_ids.h"

#define NP_THEME_PANEL RGB(36,36,36)
#define NP_THEME_FIELD RGB(28,28,28)
#define NP_THEME_TEXT  RGB(235,235,235)

static struct {
  bool dark;
  DWORD build;
  HBRUSH panel, field;
  HRESULT (WINAPI *title)(HWND, DWORD, LPCVOID, DWORD);
  HRESULT (WINAPI *theme)(HWND, LPCWSTR, LPCWSTR);
  /* Ordinal 135 changed signatures between 1809 and 1903. */
  bool (WINAPI *allow_app)(bool);
  int (WINAPI *preferred_mode)(int);
  bool (WINAPI *allow_window)(HWND, bool);
  void (WINAPI *flush_menus)(void);
} np_theme;

static bool np_theme_requested(void) {
  HIGHCONTRASTW contrast = {sizeof contrast};
  if (!SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) ||
      (contrast.dwFlags & HCF_HIGHCONTRASTON)) return false;
  HKEY key;
  if (RegOpenKeyExW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return false;
  DWORD type, value, size = sizeof value;
  LONG result = RegQueryValueExW(key, L"AppsUseLightTheme", NULL, &type, (BYTE *)&value, &size);
  RegCloseKey(key);
  return result == ERROR_SUCCESS && type == REG_DWORD && size == sizeof value && value == 0;
}

static void np_theme_mode(bool dark) {
  np_theme.dark = dark;
  if (np_theme.preferred_mode) np_theme.preferred_mode(dark ? 1 : 0); /* AllowDark / Default */
  else if (np_theme.allow_app) np_theme.allow_app(dark);
  if (np_theme.flush_menus) np_theme.flush_menus();
}

static void np_theme_init(void) {
  /* Unsupported loader flags or missing libraries on older Windows leave the
     optional entry points NULL. Never search the application/current directory. */
  HMODULE ux = LoadLibraryExW(L"uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  HMODULE nt = GetModuleHandleW(L"ntdll.dll");
  LONG (WINAPI *version)(OSVERSIONINFOW *) = (void *)GetProcAddress(nt, "RtlGetVersion");
  OSVERSIONINFOW os = {sizeof os};
  if (version && version(&os) == 0 && os.dwMajorVersion == 10)
    np_theme.build = os.dwBuildNumber;
  if (dwm) np_theme.title = (void *)GetProcAddress(dwm, "DwmSetWindowAttribute");
  if (ux) np_theme.theme = (void *)GetProcAddress(ux, "SetWindowTheme");
  if (ux && np_theme.build >= 17763 && !GetProcAddress(nt, "wine_get_version")) {
    if (np_theme.build == 17763)
      np_theme.allow_app = (void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    else if (np_theme.build >= 18362)
      np_theme.preferred_mode = (void *)GetProcAddress(ux, MAKEINTRESOURCEA(135));
    if (np_theme.allow_app || np_theme.preferred_mode) {
      np_theme.allow_window = (void *)GetProcAddress(ux, MAKEINTRESOURCEA(133));
      np_theme.flush_menus = (void *)GetProcAddress(ux, MAKEINTRESOURCEA(136));
    }
  }
  np_theme.panel = CreateSolidBrush(NP_THEME_PANEL);
  np_theme.field = CreateSolidBrush(NP_THEME_FIELD);
  if (np_theme_requested() && np_theme.panel && np_theme.field) np_theme_mode(true);
}

static BOOL CALLBACK np_theme_control(HWND w, LPARAM unused);

static LRESULT CALLBACK np_theme_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp,
                                      UINT_PTR id, DWORD_PTR erase_panel) {
  if (msg == WM_NCDESTROY) RemoveWindowSubclass(w, np_theme_proc, id);
  if (np_theme.dark) {
    switch (msg) {
    case WM_PARENTNOTIFY:
      if (LOWORD(wp) == WM_CREATE) np_theme_control((HWND)lp, 0);
      break;
    case WM_ERASEBKGND:
      if (erase_panel) {
        RECT rect;
        GetClientRect(w, &rect);
        FillRect((HDC)wp, &rect, np_theme.panel);
        return 1;
      }
      break;
    case WM_CTLCOLORDLG:
      return (LRESULT)np_theme.panel;
    case WM_CTLCOLORSTATIC: /* read-only edit controls use this message too */
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLORBTN: {
      WCHAR cls[32];
      GetClassNameW((HWND)lp, cls, ARRAYSIZE(cls));
      bool field = msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORLISTBOX || !lstrcmpiW(cls, L"Edit");
      SetTextColor((HDC)wp, IsWindowEnabled((HWND)lp) ? NP_THEME_TEXT : RGB(160,160,160));
      SetBkColor((HDC)wp, field ? NP_THEME_FIELD : NP_THEME_PANEL);
      return (LRESULT)(field ? np_theme.field : np_theme.panel);
    }
    }
  }
  return DefSubclassProc(w, msg, wp, lp);
}

static void np_theme_subclass(HWND w, bool erase) {
  if (np_theme.dark) SetWindowSubclass(w, np_theme_proc, 1, erase);
  else RemoveWindowSubclass(w, np_theme_proc, 1);
}

/* Group-box captions can use black system text even with DarkMode_Explorer.
   Paint just the frame and caption. The controls inside it are siblings. */
static LRESULT CALLBACK np_theme_group(HWND w, UINT msg, WPARAM wp, LPARAM lp,
                                       UINT_PTR id, DWORD_PTR unused) {
  (void)unused;
  if (msg == WM_NCDESTROY) RemoveWindowSubclass(w, np_theme_group, id);
  if (np_theme.dark && (msg == WM_PAINT || msg == WM_PRINTCLIENT)) {
    PAINTSTRUCT ps;
    HDC dc = msg == WM_PAINT ? BeginPaint(w, &ps) : (HDC)wp;
    int saved = SaveDC(dc);
    HFONT font = (HFONT)SendMessage(w, WM_GETFONT, 0, 0);
    SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    RECT frame;
    GetClientRect(w, &frame);
    frame.top += tm.tmHeight / 2;
    SetDCBrushColor(dc, RGB(110,110,110));
    FrameRect(dc, &frame, (HBRUSH)GetStockObject(DC_BRUSH));
    WCHAR caption[128];
    GetWindowTextW(w, caption, ARRAYSIZE(caption));
    RECT label = {tm.tmAveCharWidth, 0, 0, 0};
    DrawTextW(dc, caption, -1, &label, DT_SINGLELINE | DT_CALCRECT);
    InflateRect(&label, 2, 0);
    FillRect(dc, &label, np_theme.panel);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, NP_THEME_TEXT);
    DrawTextW(dc, caption, -1, &label, DT_SINGLELINE | DT_CENTER);
    RestoreDC(dc, saved);
    if (msg == WM_PAINT) EndPaint(w, &ps);
    return 0;
  }
  return DefSubclassProc(w, msg, wp, lp);
}

static BOOL CALLBACK np_theme_control(HWND w, LPARAM unused) {
  (void)unused;
  WCHAR cls[64];
  GetClassNameW(w, cls, ARRAYSIZE(cls));
  bool list = !lstrcmpiW(cls, WC_LISTVIEWW);
  bool combo = !lstrcmpiW(cls, L"ComboBox");
  if (!(list || combo || !lstrcmpiW(cls, L"Button") || !lstrcmpiW(cls, L"Edit") ||
        !lstrcmpiW(cls, L"ListBox") || !lstrcmpiW(cls, L"ScrollBar"))) return TRUE;
  if (np_theme.allow_window) np_theme.allow_window(w, np_theme.dark);
  if (np_theme.theme) np_theme.theme(w, np_theme.dark ? L"DarkMode_Explorer" : NULL, NULL);
  if (!lstrcmpiW(cls, L"Button") && (GetWindowLongW(w, GWL_STYLE) & BS_TYPEMASK) == BS_GROUPBOX) {
    if (np_theme.dark) SetWindowSubclass(w, np_theme_group, 1, 0);
    else RemoveWindowSubclass(w, np_theme_group, 1);
  }
  if (list) {
    COLORREF bg = np_theme.dark ? NP_THEME_FIELD : GetSysColor(COLOR_WINDOW);
    ListView_SetBkColor(w, bg);
    ListView_SetTextBkColor(w, bg);
    ListView_SetTextColor(w, np_theme.dark ? NP_THEME_TEXT : GetSysColor(COLOR_WINDOWTEXT));
  }
  if (list || combo) np_theme_subclass(w, false);
  return TRUE;
}

/* Shell file pickers own their control trees. Only color a system dialog
   body when all of its children are standard message-box labels/buttons. */
static bool np_theme_message_box(HWND w) {
  bool button = false;
  for (HWND child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
    WCHAR cls[32];
    GetClassNameW(child, cls, ARRAYSIZE(cls));
    if (!lstrcmpiW(cls, L"Button")) button = true;
    else if (lstrcmpiW(cls, L"Static")) return false;
  }
  return button;
}

static BOOL CALLBACK np_theme_window(HWND w, LPARAM unused) {
  (void)unused;
  WCHAR cls[64];
  GetClassNameW(w, cls, ARRAYSIZE(cls));
  bool ours = !wcsncmp(cls, L"Nonpareil", 9);
  if (!ours && lstrcmpW(cls, L"#32770")) return TRUE;
  BOOL dark = np_theme.dark;
  if (np_theme.title && np_theme.build >= 17763)
    np_theme.title(w, np_theme.build >= 18985 ? 20 : 19, &dark, sizeof dark);
  if (ours || GetDlgItem(w, NP_ABOUT_TEXT) || np_theme_message_box(w)) {
    if (np_theme.allow_window) np_theme.allow_window(w, dark);
    if (np_theme.theme) np_theme.theme(w, dark ? L"DarkMode_Explorer" : NULL, NULL);
    bool painted = !lstrcmpW(cls, L"NonpareilNative") || !lstrcmpW(cls, L"NonpareilPaper") ||
                   !lstrcmpW(cls, L"NonpareilBackLabel") || !lstrcmpW(cls, L"NonpareilDebugger");
    np_theme_subclass(w, !painted);
    EnumChildWindows(w, np_theme_control, 0);
  }
  RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
  return TRUE;
}

/* HCBT_ACTIVATE includes owned tool windows and modal dialogs, even when a
   native modal loop owns the message pump. Leave a light startup untouched. */
static void np_theme_activate(HWND w) {
  DWORD_PTR data;
  if (np_theme.dark && !GetWindowSubclass(w, np_theme_proc, 1, &data)) np_theme_window(w, 0);
}

static void np_theme_refresh(void) {
  bool dark = np_theme.panel && np_theme.field && np_theme_requested();
  if (dark != np_theme.dark) {
    np_theme_mode(dark);
    EnumThreadWindows(GetCurrentThreadId(), np_theme_window, 0);
  }
}
#endif
