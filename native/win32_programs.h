/* SPDX-License-Identifier: GPL-2.0-or-later
 * Win32 Program Library window: HP's application books for
 * the program loader, browsed book -> program and keyed in through the
 * calculator's keyboard. Only the listings the current calculator's model
 * accepts are offered (native/program_library.h): the 19C sees the 19C
 * listings, the 29C the 29C ones, the 25 and 25C the HP-25 book. A program
 * too large for the calculator's memory as it is is listed with what it needs
 * and refused with the reason. UI thread only. */
#ifndef NP_WIN32_PROGRAMS_H
#define NP_WIN32_PROGRAMS_H
#include "win32_ux.h"
#include "program_library.h"
enum { NP_PL_BOOK = 2200, NP_PL_LIST, NP_PL_INFO, NP_PL_LOAD, NP_PL_STATUS, NP_PL_BOOK_LABEL, NP_PL_ALL, NP_PL_SPLIT, NP_PL_CARD_LIBRARY, NP_PL_ROWS = 2048 };
static const WCHAR np_pl_hp65_note[] = L"The HP-65's own programs are in the Card Library. These are programs from other calculators that can be translated.";
static struct {
  HWND window, owner, books, list, info, load, status, all, split, hp65_note, card_library;
  HFONT font;
  np_app **app;
  np_program_library *library;
  bool searched;
  bool every, every65;         /* Separate HP-65 and other-model filter preferences. */
  char model[16];              /* the model the rows were built for */
  int room;                    /* the HP-41's free program memory the rows were built for (-1: another model) */
  int text_h;                  /* the listing text area's height: dragged through the separator (210) */
  int line;                    /* one text line of the window font */
  int book_of_choice[256];      /* combo index -> library book */
  int entry_of_row[NP_PL_ROWS];/* list row -> library entry */
  int rows;
} np_pl = {.every65 = true};
static void np_pl_layout(HWND w);

static np_app *np_pl_app(void) { return np_pl.app ? *np_pl.app : NULL; }
static const char *np_pl_model(void) {
  np_app *a = np_pl_app();
  return a && a->kml && a->kml->model ? np_firmware_listing_model(a) : "";
}
/* What the rows were built for besides the model: an HP-41's free program memory changes with
   SIZE and with every import, and so does what each program lacks. */
static int np_pl_room(void) {
  np_app *a = np_pl_app();
  np_hp41_room m;
  return a && a->kml && np_hp41_room_for(a, 0, &m) ? m.room : -1;
}
static void np_pl_wide(const char *s, WCHAR *out, int size) {
  if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, out, size)) out[0] = 0;
}
static void np_pl_status(const char *s) {
  WCHAR w[512]; np_pl_wide(s, w, 512); SetWindowTextW(np_pl.status, w);
}
/* The programs the window offers: the calculator's own, or every model's when all models are
   shown. Size is no part of it: np_pl_details and np_pl_rows say what a
   program lacks. */
static bool np_pl_fits(size_t i) {
  return (!strcmp(np_pl.model, "65") ? np_pl.every65 : np_pl.every) || np_program_library_offers_active(np_pl.library, i, np_pl_app());
}

static bool np_pl_converts(const np_program_entry *entry) {
  return entry && !np_program_entry_hp41(entry) && !np_program_entry_hp75(entry) &&
         (np_capabilities(np_pl_app()) & NP_CAP_HP41);
}

static void np_pl_details(void) {
  int row = ListView_GetNextItem(np_pl.list, -1, LVNI_SELECTED);
  EnableWindow(np_pl.load, row >= 0);
  ShowWindow(np_pl.load, SW_SHOW);
  SetWindowTextW(np_pl.load, L"Load");
  if (row < 0 || row >= np_pl.rows) { SetWindowTextW(np_pl.info, L""); return; }
  const np_program_entry *e = np_program_library_entry(np_pl.library, (size_t)np_pl.entry_of_row[row]);
  const np_program_book *b = np_program_library_book(np_pl.library, e->book);
  char name[256];
  np_program_entry_name(e, name, sizeof name);
  static char text[8192];
  /* A RAW program (125, HP-41 Users' Library): its SIZE and the modules it needs. */
  char raw[256] = "";
  if (np_program_entry_hp41(e)) {
    char length[48] = "";
    if (e->bytes) snprintf(length, sizeof length, "\r\nLength: %u bytes", e->bytes);
    snprintf(raw, sizeof raw, "\r\nFormat: HP-41 program, imported into program memory\r\nSIZE: %s%s%s%s",
             *e->size ? e->size : "none", length, *e->modules ? "\r\nModules: " : "", e->modules);
  }
  char steps[160] = "";
  if (!strcmp(e->format, "listing") && e->steps)
    snprintf(steps, sizeof steps, "\r\nSteps: %u", e->steps);
  else if (np_program_entry_hp75_raw(e))   /* an HP-75 LEX file, copied in by Load Program */
    snprintf(steps, sizeof steps, "\r\nFormat: HP-75 LEX file, loaded as the file %s\r\nLength: %u bytes",
             e->name, e->bytes);
  else if (np_program_entry_hp75(e))   /* an HP-75 BASIC program, typed in as a file */
    snprintf(steps, sizeof steps, "\r\nFormat: HP-75 BASIC program, typed in as the file %s\r\nLines: %u",
             e->name, e->steps);
  /* What the program lacks if the calculator cannot hold it now. */
  np_program_capacity cap;
  np_program_library_capacity(np_pl.library, (size_t)np_pl.entry_of_row[row], np_pl_app(), &cap);
  char why[320] = "";
  if (*cap.text) snprintf(why, sizeof why, "\r\n\r\n%s", cap.text);
  /* An HP-75 LEX file is HP's file itself: its book's link is the manual, and it has no example. */
  bool file = np_program_entry_hp75_raw(e);
  int n = snprintf(text, sizeof text, "%s\r\n\r\nBook: %s\r\nHP part number: %s\r\nEdition: %s\r\n%s%s%s"
                   "Credit: %s\r\n%s: %s\r\nListing: %s (for the %s)%s%s%s%s",
                   name, b->title, b->part, b->edition,
                   file ? "" : *e->page ? "Worked example: page " : "No worked example in the book",
                   file ? "" : e->page, file ? "" : "\r\n",
                   b->credit, file ? "Manual" : "Transcription", b->source, e->file, e->model, e->as_printed ? "\r\nRemark: As printed by HP" : "",
                   steps, raw, why);
  if (n > 0 && (size_t)n < sizeof text && *e->note)
    snprintf(text + n, sizeof text - (size_t)n, "\r\n\r\nNote: %s", e->note);
  if (np_pl_converts(e)) {
    char preview[1500];
    bool ready = np_program_library_hp41_preview(np_pl_app(), np_pl.library,
        (size_t)np_pl.entry_of_row[row], preview, sizeof preview);
    SetWindowTextW(np_pl.load, L"Load into HP-41");
    ShowWindow(np_pl.load, ready ? SW_SHOW : SW_HIDE);
    if (!ready) {
      size_t end = strlen(text);
      snprintf(text + end, sizeof text - end, "\r\n\r\n%s", preview);
    }
  }
  static WCHAR w[8192];
  np_pl_wide(text, w, 8192);
  SetWindowTextW(np_pl.info, w);
}

static void np_pl_rows(void) {
  ListView_DeleteAllItems(np_pl.list);
  np_pl.rows = 0;
  int choice = (int)SendMessageW(np_pl.books, CB_GETCURSEL, 0, 0);
  if (choice < 0 || !np_pl.library) { np_pl_details(); return; }
  int book = np_pl.book_of_choice[choice];
  for (size_t i = 0; i < np_program_library_count(np_pl.library) && np_pl.rows < NP_PL_ROWS; i++) {
    const np_program_entry *e = np_program_library_entry(np_pl.library, i);
    if ((int)e->book != book || !np_pl_fits(i)) continue;
    char name[256], line[320];
    np_program_entry_name(e, name, sizeof name);
    /* A program the calculator cannot hold now keeps its row, tagged. */
    np_program_capacity cap;
    np_program_library_capacity(np_pl.library, i, np_pl_app(), &cap);
    snprintf(line, sizeof line, "%s%s%s", name, *cap.row ? " \xe2\x80\x94 " : "", cap.row);
    /* The program's length in its own unit - the stored
       steps of a listing, the bytes of a RAW program - so the user can see
       whether it fits in memory. */
    bool raw = np_program_entry_hp41(e) || np_program_entry_hp75_raw(e);
    unsigned length = raw ? e->bytes : e->steps;
    char count[32] = "";
    if (length) snprintf(count, sizeof count, "%u %s", length, raw ? "bytes" : np_program_entry_hp75(e) ? "lines" : "steps");
    WCHAR title[384], size[32], page[32];
    np_pl_wide(line, title, 384); np_pl_wide(count, size, 32); np_pl_wide(e->page, page, 32);
    LVITEMW item = {0};
    item.mask = LVIF_TEXT; item.iItem = np_pl.rows; item.pszText = title;
    int at = (int)SendMessageW(np_pl.list, LVM_INSERTITEMW, 0, (LPARAM)&item);
    LVITEMW sub = {0};
    sub.iSubItem = 1; sub.pszText = size; SendMessageW(np_pl.list, LVM_SETITEMTEXTW, (WPARAM)at, (LPARAM)&sub);
    sub.iSubItem = 2; sub.pszText = page; SendMessageW(np_pl.list, LVM_SETITEMTEXTW, (WPARAM)at, (LPARAM)&sub);
    np_pl.entry_of_row[np_pl.rows++] = (int)i;
  }
  if (np_pl.rows) ListView_SetItemState(np_pl.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  np_pl_details();
}

/* Rebuild the book choices for the current calculator. */
static void np_pl_books(void) {
  const char *model = np_pl_model();
  snprintf(np_pl.model, sizeof np_pl.model, "%s", model);
  np_pl.room = np_pl_room();
  bool hp65 = !strcmp(model, "65");
  bool every = hp65 ? np_pl.every65 : np_pl.every;
  SendMessageW(np_pl.all, BM_SETCHECK, every ? BST_CHECKED : BST_UNCHECKED, 0);
  ShowWindow(np_pl.hp65_note, hp65 ? SW_SHOW : SW_HIDE);
  ShowWindow(np_pl.card_library, hp65 ? SW_SHOW : SW_HIDE);
  np_pl_layout(np_pl.window);
  SendMessageW(np_pl.books, CB_RESETCONTENT, 0, 0);
  int choices = 0, listings = 0, lacking = 0;
  for (size_t b = 0; np_pl.library && b < np_program_library_books(np_pl.library) && choices < (int)(sizeof np_pl.book_of_choice / sizeof np_pl.book_of_choice[0]); b++) {
    int fits = 0;
    for (size_t i = 0; i < np_program_library_count(np_pl.library); i++) {
      if (np_program_library_entry(np_pl.library, i)->book != b || !np_pl_fits(i)) continue;
      np_program_capacity cap;
      np_program_library_capacity(np_pl.library, i, np_pl_app(), &cap);
      fits++;
      lacking += cap.lacking > 0;
    }
    if (!fits) continue;
    WCHAR title[128];
    np_pl_wide(np_program_library_book(np_pl.library, b)->title, title, 128);
    SendMessageW(np_pl.books, CB_ADDSTRING, 0, (LPARAM)title);
    np_pl.book_of_choice[choices++] = (int)b;
    listings += fits;
  }
  SendMessageW(np_pl.books, CB_SETCURSEL, choices ? 0 : (WPARAM)-1, 0);
  np_pl_rows();
  char line[256], more[80] = "";
  /* What is listed is the model's own programs, all of them. */
  if (lacking) snprintf(more, sizeof more, ", %d of them too large for its memory as it is", lacking);
  if (!np_pl.library)
    snprintf(line, sizeof line, "No Program Library found beside nonpareil.exe (programs\\library.xml).");
  else if (!choices && !every && hp65)
    snprintf(line, sizeof line, "Select Show programs for all models to browse compatible listings.");
  else if (!choices)
    snprintf(line, sizeof line, "The library has no listings for this calculator.");
  else
    snprintf(line, sizeof line, "%d book%s, %d programs for %s%s.", choices, choices == 1 ? "" : "s", listings,
             every ? "all models" : "this calculator", more);
  np_pl_status(line);
}

static void np_pm_memory_changed(void);   /* win32_program_memory.h */
static void np_pl_load(HWND w) {
  const unsigned owner = calculator_number;
  int row = ListView_GetNextItem(np_pl.list, -1, LVNI_SELECTED);
  np_app *a = np_pl_app();
  if (row < 0 || row >= np_pl.rows || !a) return;
  size_t index = (size_t)np_pl.entry_of_row[row];
  const np_program_entry *e = np_program_library_entry(np_pl.library, index);
  /* Too large for the calculator's memory as it is. Refused with the
     reason before any question: nothing changes. (np_program_library_load refuses the same
     way if it is asked.) */
  np_program_capacity cap;
  np_program_library_capacity(np_pl.library, index, a, &cap);
  /* A program whose name is already in memory may fit once that one is replaced: the question below comes first
     and the core says what is still missing. */
  char same_name[128];
  if (cap.lacking > 0 && !np_program_library_duplicates(a, np_pl.library, index, same_name, sizeof same_name)) {
    WCHAR why[256];
    np_pl_wide(cap.text, why, 256);
    MessageBoxW(w, why, L"Program Library", MB_OK | MB_ICONWARNING);
    np_pl_status("The program was not loaded; see the message.");
    return;
  }
  static char question[512];
  snprintf(question, sizeof question, "Key in \"%s\"?\n\nClear program memory before keying in the listing?\n\n"
           "Yes: clear first.  No: key it in at the top of program memory.", e->title);
  WCHAR wq[768];
  np_pl_wide(question, wq, 512);
  int choice;
  bool replace = false;
  char model[sizeof np_pl.model];
  snprintf(model, sizeof model, "%s", np_pl_model());
  if (np_pl_converts(e)) {
    char preview[1500];
    bool ready = np_program_library_hp41_preview(a, np_pl.library, index, preview, sizeof preview);
    WCHAR proposal[1500];
    np_pl_wide(preview, proposal, 1500);
    if (!ready) {
      MessageBoxW(w, proposal, L"Program Library", MB_OK | MB_ICONWARNING);
      return;
    }
    if (MessageBoxW(w, proposal, L"Load into HP-41", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    if (owner != calculator_number) return;
    char current[1500];
    if (np_pl_app() != a || !np_program_library_hp41_preview(a, np_pl.library, index, current, sizeof current) ||
        strcmp(preview, current)) {
      np_pl_status("Calculator memory or modules changed. Review the listing again.");
      return;
    }
    choice = IDNO;
  } else if (np_program_entry_hp41(e)) {
    /* A RAW program imports into program memory; CLEAR PRGM does not apply to it. The HP-41 takes two programs of
       one name but runs only the last one: when one of this program's names is already there, ask. */
    static char import[768], same[128];
    if (np_program_library_duplicates(a, np_pl.library, index, same, sizeof same)) {
      snprintf(import, sizeof import, "%s already in program memory.\n\nThe HP-41 runs only one of two programs with the "
               "same name.\n\nYes: replace it with \"%s\".  No: keep both.", same, e->title);
      np_pl_wide(import, wq, 768);
      int answer = MessageBoxW(w, wq, L"Program Library", MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON1);
      choice = answer == IDYES ? IDYES : answer == IDNO ? IDNO : IDCANCEL;
      replace = answer == IDYES;
    } else {
      snprintf(import, sizeof import, "Import \"%s\" into program memory?\n\nSIZE %s; the program is appended to the catalog.",
               e->title, *e->size ? e->size : "none");
      np_pl_wide(import, wq, 768);
      choice = MessageBoxW(w, wq, L"Program Library", MB_OKCANCEL | MB_ICONQUESTION) == IDOK ? IDNO : IDCANCEL;
    }
  } else if (np_program_entry_hp75_raw(e)) {
    /* An HP-75 LEX file goes in as the file it names, as Load Program copies it. */
    snprintf(question, sizeof question, "Load \"%s\" into the HP-75 as the file %s?\n\n"
             "A file named %s in the HP-75 is replaced.", e->title, e->name, e->name);
    np_pl_wide(question, wq, 512);
    choice = MessageBoxW(w, wq, L"Program Library", MB_OKCANCEL | MB_ICONQUESTION) == IDOK ? IDNO : IDCANCEL;
  } else if (np_program_entry_hp75(e)) {
    /* An HP-75 BASIC program is typed in as a file; CLEAR PRGM does not apply. */
    snprintf(question, sizeof question, "Type \"%s\" into the HP-75 as the file %s?\n\n"
             "A file named %s in the HP-75 is replaced.", e->title, e->name, e->name);
    np_pl_wide(question, wq, 512);
    choice = MessageBoxW(w, wq, L"Program Library", MB_OKCANCEL | MB_ICONQUESTION) == IDOK ? IDNO : IDCANCEL;
  } else if (!strcmp(np_pl_model(), "65")) {
    snprintf(question, sizeof question, "Load \"%s\" on the HP-65?\n\nSet the calculator to RUN. Loading replaces its entire program memory.", e->title);
    np_pl_wide(question, wq, 512);
    choice = MessageBoxW(w, wq, L"Program Library", MB_OKCANCEL | MB_ICONQUESTION) == IDOK ? IDYES : IDCANCEL;
  } else
    choice = MessageBoxW(w, wq, L"Program Library", MB_YESNOCANCEL | MB_ICONQUESTION);
  if (choice == IDCANCEL || owner != calculator_number) return;
  /* The question leaves the main window usable: it may have closed this calculator, or the library with it. */
  if (np_pl_app() != a || strcmp(model, np_pl_model())) {
    np_pl_status("Calculator memory or modules changed. Review the listing again.");
    return;
  }
  static np_prog_report result;
  HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
  int status = np_program_entry_hp41(e) && !np_pl_converts(e)
    ? np_program_library_load_dup(a, np_pl.library, index, false, replace ? NP_DUP_REPLACE : NP_DUP_KEEP_BOTH, &result)
    : np_program_library_load(a, np_pl.library, index, choice == IDYES, &result);
  if (status == NP_PROG_OK || *result.readback) np_pm_memory_changed();
  SetCursor(old);
  InvalidateRect(np_pl.owner, NULL, FALSE);
  static char message[NP_PROG_MAX_STEPS * 24 + 512];
  snprintf(message, sizeof message, "%s%s%s", result.message,
           status != NP_PROG_OK && *result.readback ? "\n\nRead back from the calculator:\n" : "",
           status == NP_PROG_OK ? "" : result.readback);
  np_pl_status(status == NP_PROG_OK ? result.message : "The listing was not keyed in; see the message.");
  static WCHAR wm[NP_PROG_MAX_STEPS * 24 + 512];
  np_pl_wide(message, wm, (int)(sizeof wm / sizeof wm[0]));
  MessageBoxW(w, wm, L"Program Library", status == NP_PROG_OK ? MB_ICONINFORMATION : MB_ICONERROR);
  /* The import may have changed the room: say again what each program lacks. */
  np_pl.room = np_pl_room();
  np_pl_rows();
}

static void np_pl_layout(HWND w) {
  RECT r; GetClientRect(w, &r);
  int width = r.right, height = r.bottom, top = 68;
  /* The listing text area keeps the height the separator
     was dragged to (or its default), while both panes stay usable: the
     text is never shorter than three lines, the list never shorter than
     its header and three rows. */
  int note_h = 0;
  if (np_pl.hp65_note && !strcmp(np_pl.model, "65")) {
    RECT note = {0,0,width - 172,0};
    HDC dc = GetDC(w);
    HGDIOBJ old = SelectObject(dc, np_pl.font);
    DrawTextW(dc, np_pl_hp65_note, -1, &note, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    if (old) SelectObject(dc, old);
    ReleaseDC(w, dc);
    note_h = (note.bottom > 28 ? note.bottom : 28) + 8;
  }
  int least = 3 * np_pl.line;
  int most = height - top - 54 - note_h - (4 * np_pl.line + 8);
  if (most < least) most = least;
  if (np_pl.text_h > most) np_pl.text_h = most;
  if (np_pl.text_h < least) np_pl.text_h = least;
  int info = np_pl.text_h;
  MoveWindow(GetDlgItem(w, NP_PL_BOOK_LABEL), 10, 14, 50, 20, TRUE);
  MoveWindow(np_pl.books, 64, 10, width - 74, 300, TRUE);
  MoveWindow(np_pl.all, 10, 40, width - 20, 22, TRUE);
  int list_bottom = height - info - 54 - note_h;
  MoveWindow(np_pl.list, 10, top, width - 20, list_bottom - top, TRUE);
  if (note_h) {
    MoveWindow(np_pl.hp65_note, 10, list_bottom + 4, width - 172, note_h - 8, TRUE);
    MoveWindow(np_pl.card_library, width - 152, list_bottom + 4, 142, 28, TRUE);
  }
  /* Columns follow the list's width, so no horizontal scrolling at any scale. */
  RECT lr; GetClientRect(np_pl.list, &lr);
  int page = lr.right / 8, size = lr.right / 7;
  ListView_SetColumnWidth(np_pl.list, 0, lr.right - page - size);
  ListView_SetColumnWidth(np_pl.list, 1, size);
  ListView_SetColumnWidth(np_pl.list, 2, page);
  MoveWindow(np_pl.split, 10, height - info - 54, width - 20, 8, TRUE);
  MoveWindow(np_pl.info, 10, height - info - 46, width - 20, info, TRUE);
  MoveWindow(np_pl.load, 10, height - 38, 120, 28, TRUE);
  MoveWindow(np_pl.status, 140, height - 38, width - 150, 32, TRUE);
  /* The old list and separator can cover the note's new bounds during resize. */
  if (note_h) InvalidateRect(np_pl.hp65_note, NULL, TRUE);
}

/* The separator between the program list and the listing
   text.  A plain static (not a tab stop, so keyboard focus stays in the
   list) that reports the sizing cursor and, while the mouse is held, moves
   the split relative to where the press began: the pane follows the
   pointer's own motion, so repeated messages of one place agree.
   np_pl_layout's clamps keep both panes usable. */
static WNDPROC np_pl_split_base;
static POINT np_pl_split_at;   /* the press, in the window's coordinates */
static int np_pl_split_h;      /* the text pane's height at the press */
static void np_pl_split_point(HWND split, int x, int y, POINT *p) {
  *p = (POINT){x, y};
  MapWindowPoints(split, GetParent(split), p, 1);
}
static LRESULT CALLBACK np_pl_split_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_SETCURSOR) { SetCursor(LoadCursor(NULL, IDC_SIZENS)); return TRUE; }
  if (msg == WM_LBUTTONDOWN) {
    SetCapture(w);
    np_pl_split_point(w, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp), &np_pl_split_at);
    np_pl_split_h = np_pl.text_h;
    return 0;
  }
  if (msg == WM_MOUSEMOVE && GetCapture() == w) {
    POINT p; np_pl_split_point(w, (int)(short)LOWORD(lp), (int)(short)HIWORD(lp), &p);
    np_pl.text_h = np_pl_split_h + np_pl_split_at.y - p.y;
    np_pl_layout(GetParent(w));
    return 0;
  }
  if ((msg == WM_LBUTTONUP || msg == WM_CANCELMODE) && GetCapture() == w) { ReleaseCapture(); return 0; }
  return CallWindowProcW(np_pl_split_base, w, msg, wp, lp);
}

static LRESULT CALLBACK np_pl_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_SIZE) { np_pl_layout(w); return 0; }
  if (msg == WM_GETMINMAXINFO) { MINMAXINFO *m = (MINMAXINFO *)lp; m->ptMinTrackSize.x = 560; m->ptMinTrackSize.y = 420; return 0; }
  if (msg == WM_NOTIFY) {
    NMHDR *h = (NMHDR *)lp;
    if (h->idFrom == NP_PL_LIST && h->code == LVN_ITEMCHANGED) { np_pl_details(); return 0; }
    if (h->idFrom == NP_PL_LIST && h->code == NM_DBLCLK) { np_pl_load(w); return 0; }
  }
  if (msg == WM_COMMAND) {
    if (LOWORD(wp) == NP_PL_BOOK && HIWORD(wp) == CBN_SELCHANGE) np_pl_rows();
    if (LOWORD(wp) == NP_PL_ALL && HIWORD(wp) == BN_CLICKED) {
      bool checked = SendMessageW(np_pl.all, BM_GETCHECK, 0, 0) == BST_CHECKED;
      if (!strcmp(np_pl.model, "65")) np_pl.every65 = checked;
      else np_pl.every = checked;
      np_pl_books();
    }
    if (LOWORD(wp) == NP_PL_CARD_LIBRARY) SendMessageW(np_pl.owner, WM_COMMAND, CARD_LIBRARY, 0);
    if (LOWORD(wp) == NP_PL_LOAD || LOWORD(wp) == IDOK) np_pl_load(w);
    return 0;
  }
  if (msg == WM_CLOSE) { ShowWindow(w, SW_HIDE); return 0; }
  if (msg == WM_DESTROY) { np_pl.window = NULL; return 0; }
  return DefWindowProcA(w, msg, wp, lp);
}

/* The library beside nonpareil.exe: programs\library.xml. */
static void np_pl_discover(void) {
  np_pl.searched = true;
  char path[4096];
  DWORD n = GetModuleFileNameA(NULL, path, sizeof path);
  char *slash = n && n < sizeof path ? strrchr(path, '\\') : NULL;
  if (!slash || (size_t)(slash - path) + sizeof "\\programs\\library.xml" > sizeof path) return;
  strcpy(slash, "\\programs\\library.xml");
  np_pl.library = np_program_library_open(path);
}

static void np_pl_show(HWND owner, np_app **current, HFONT font) {
  np_pl.owner = owner; np_pl.app = current; np_pl.font = font;
  if (!np_pl.searched) np_pl_discover();
  if (np_pl.window) {
    if (strcmp(np_pl.model, np_pl_model()) || np_pl.room != np_pl_room()) np_pl_books();
    ShowWindow(np_pl.window, SW_SHOW); SetForegroundWindow(np_pl.window);
    return;
  }
  WNDCLASSA wc = {0};
  wc.lpfnWndProc = np_pl_proc; wc.hInstance = GetModuleHandle(NULL); wc.lpszClassName = "NonpareilProgramLibrary";
  wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  RegisterClassA(&wc);
  np_pl.window = CreateWindowExA((DWORD)np_ux_tool_ex_style(), wc.lpszClassName, np_ux_tools[NP_UX_PROGRAM_LIBRARY].title,
                                 (DWORD)np_ux_tool_style(np_ux_tools[NP_UX_PROGRAM_LIBRARY].frame),
                                 CW_USEDEFAULT, CW_USEDEFAULT, 720, 560, owner, NULL, wc.hInstance, NULL);
  HWND w = np_pl.window;
  if (!w) return;
  CreateWindowA("STATIC", "Book:", WS_CHILD | WS_VISIBLE, 0, 0, 50, 20, w, (HMENU)NP_PL_BOOK_LABEL, NULL, NULL);
  np_pl.books = CreateWindowW(L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                              0, 0, 400, 300, w, (HMENU)NP_PL_BOOK, NULL, NULL);
  np_pl.list = CreateWindowW(WC_LISTVIEWW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | LVS_REPORT | LVS_SINGLESEL |
                             LVS_SHOWSELALWAYS, 0, 0, 600, 300, w, (HMENU)NP_PL_LIST, NULL, NULL);
  ListView_SetExtendedListViewStyle(np_pl.list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
  const WCHAR *columns[] = {L"Program", L"Size", L"Page"};
  const int widths[] = {320, 100, 90};
  for (int i = 0; i < 3; i++) {
    LVCOLUMNW c = {0};
    c.mask = LVCF_TEXT | LVCF_WIDTH; c.cx = widths[i]; c.pszText = (WCHAR *)columns[i];
    SendMessageW(np_pl.list, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
  }
  /* The draggable separator between the list and the text. */
  np_pl.split = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_NOTIFY | SS_ETCHEDHORZ,
                              0, 0, 100, 8, w, (HMENU)NP_PL_SPLIT, NULL, NULL);
  np_pl_split_base = (WNDPROC)SetWindowLongPtrW(np_pl.split, GWLP_WNDPROC, (LONG_PTR)np_pl_split_proc);
  { /* One text line of the window font: the panes' minimum sizes, and the
       text pane's default - one line taller than the fixed pane it had. */
    np_pl.line = 16;
    HDC dc = GetDC(w);
    HGDIOBJ old = SelectObject(dc, font);
    TEXTMETRICW tm;
    if (old && GetTextMetricsW(dc, &tm)) np_pl.line = tm.tmHeight;
    if (old) SelectObject(dc, old);
    ReleaseDC(w, dc);
  }
  if (!np_pl.text_h) np_pl.text_h = 150 + np_pl.line;
  np_pl.info = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | WS_VSCROLL | ES_MULTILINE |
                             ES_READONLY | ES_AUTOVSCROLL, 0, 0, 600, 150, w, (HMENU)NP_PL_INFO, NULL, NULL);
  np_pl.load = CreateWindowA("BUTTON", "Load", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                             0, 0, 120, 28, w, (HMENU)NP_PL_LOAD, NULL, NULL);
  np_pl.all = CreateWindowW(L"BUTTON", L"Show programs for all models", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                            0, 0, 260, 22, w, (HMENU)NP_PL_ALL, NULL, NULL);
  np_pl.status = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 400, 32, w, (HMENU)NP_PL_STATUS, NULL, NULL);
  np_pl.hp65_note = CreateWindowW(L"STATIC", np_pl_hp65_note, WS_CHILD | SS_NOPREFIX,
                                  0, 0, 0, 0, w, NULL, NULL, NULL);
  np_pl.card_library = CreateWindowW(L"BUTTON", L"Open Card Library", WS_CHILD | WS_TABSTOP,
                                     0, 0, 0, 0, w, (HMENU)NP_PL_CARD_LIBRARY, NULL, NULL);
  for (HWND child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
    SendMessage(child, WM_SETFONT, (WPARAM)font, TRUE);
  np_pl_books();
  ShowWindow(w, SW_SHOW); SetForegroundWindow(w);
}

/* After the calculator changes: offer the new model's listings, or hide the
   window on a model the loader does not support. */
static void np_pl_sync(unsigned cap) {
  if (!np_pl.window || !IsWindowVisible(np_pl.window)) return;
  if (!(cap & NP_CAP_PROGRAM_LIBRARY)) { ShowWindow(np_pl.window, SW_HIDE); return; }
  if (strcmp(np_pl.model, np_pl_model()) || np_pl.room != np_pl_room()) np_pl_books();
}
static bool np_pl_message(MSG *msg) {
  return np_pl.window && IsWindowVisible(np_pl.window) && IsDialogMessage(np_pl.window, msg);
}
static void np_pl_close(void) {
  if (np_pl.window) DestroyWindow(np_pl.window);
  np_program_library_close(np_pl.library);
  memset(&np_pl, 0, sizeof np_pl);
}
#endif
