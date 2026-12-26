/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#define WinMain hp41_library_application_main
#include "../native/win32.c"
#undef WinMain

static void select_listing(size_t index) {
  const np_program_entry *entry = np_program_library_entry(np_pl.library, index);
  int choices = (int)SendMessageW(np_pl.books, CB_GETCOUNT, 0, 0);
  int book = 0;
  while (book < choices && np_pl.book_of_choice[book] != (int)entry->book) book++;
  assert(book < choices);
  SendMessageW(np_pl.books, CB_SETCURSEL, book, 0);
  np_pl_rows();
  int row = 0;
  while (row < np_pl.rows && np_pl.entry_of_row[row] != (int)index) row++;
  assert(row < np_pl.rows);
  ListView_SetItemState(np_pl.list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  np_pl_details();
  WCHAR name[64];
  assert(IsWindowVisible(np_pl.load));
  GetWindowTextW(np_pl.load, name, sizeof name / sizeof name[0]);
  assert(!wcscmp(name, L"Load into HP-41"));
}

int main(int argc, char **argv) {
  assert(argc == 5);
  INITCOMMONCONTROLSEX controls = {sizeof controls, ICC_STANDARD_CLASSES | ICC_LISTVIEW_CLASSES};
  assert(InitCommonControlsEx(&controls));
  app = np_open(argv[1]);
  assert(app);
  sim_advance(app->sim, 100000);
  np_pl.library = np_program_library_open(argv[2]);
  assert(np_pl.library);
  np_pl.searched = true;
  size_t kepler = 0, quadratic = 0;
  for (size_t i = 0; i < np_program_library_count(np_pl.library); i++) {
    const np_program_entry *entry = np_program_library_entry(np_pl.library, i);
    if (!strcmp(entry->model, "67") && !strcmp(entry->title, "Kepler's Equation")) kepler = i;
    if (!strcmp(entry->file, "hp25-applications/HP25-AP02.txt")) quadratic = i;
  }
  assert(kepler && quadratic);
  HFONT font = GetStockObject(DEFAULT_GUI_FONT);
  np_pl_show(NULL, &app, font);
  assert(np_pl.window && SendMessageW(np_pl.books, CB_GETCOUNT, 0, 0) == 40);
  assert(!np_pl_fits(kepler));
  np_pl.every = true;
  np_pl_books();
  select_listing(quadratic);
  np_pl.every = false;

  char path[256];
  /* The HP-41 list filter changes when a reader is present. The card
     format belongs to the entry, independently of that filter. */
  np_cl.app = &app;
  assert(np_cl_kind() == 4);
  assert(np_module_load(app, argv[3]));
  assert(np_cl_kind() == 3);
  np_pl_books();
  assert(SendMessageW(np_pl.books, CB_GETCOUNT, 0, 0) == 82);
  select_listing(kepler);
  assert(np_program_library_hp41_preview(app, np_pl.library, kepler, path, sizeof path) &&
         strstr(path, "82104A") && strstr(path, "2 card tracks"));
  np_card_library *cards = np_card_library_open(argv[4]);
  assert(cards);
  for (size_t i = 0; i < np_card_count(cards); i++) {
    const np_card_entry *entry = np_card_entry_at(cards, i);
    if (strcmp(entry->card, "STD01-1")) continue;
    assert(entry->kind == NP_CARD_HP67_XML);
    assert(np_cl_compatible(entry));
    assert(np_card_load_report(app, cards, i, path, sizeof path) && strstr(path, "2 tracks"));
    assert(np_hp41_programs(app, NULL, 0) == 1);
    break;
  }
  assert(np_hp41_programs(app, NULL, 0) == 1);
  assert(!np_hp41_data_track(app, "unused.xml", true, path, sizeof path) && strstr(path, "WDTA"));
  np_card_library_close(cards);
  np_pl_close();
  np_close(app);
  puts("PASS Win32 HP-41 library filters, load action, two-track card and WDTA guard");
  return 0;
}
