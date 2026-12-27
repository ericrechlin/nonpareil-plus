/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included by the Windows UI. Every snapshot and command runs on its UI thread. */
#include "v41_format.h"
#include "debug_view.h"
#include "debug_capricorn.h"
#include "proc_capricorn.h"
#include "win32_mnemonic_font.h"
#include <ctype.h>
#include "debug_record.h"

enum {
  DB_RUN = 500,
  DB_BREAK,
  DB_INTO,
  DB_OVER,
  DB_OUT,
  DB_CURSOR,
  DB_TOGGLE,
  DB_PC,
  DB_FOLLOW,
  DB_PREV,
  DB_NEXT,
  DB_VALUE,
  DB_WRITE,
  DB_STATUS,
  DB_CODE,
  DB_REGS,
  DB_RAM,
  DB_STACK,
  DB_GROUP,
  DB_EDIT_LABEL = DB_GROUP + 4, DB_FORMAT, DB_DEST, DB_ADDRESS, DB_GO, DB_FORMAT_LABEL,
  DB_CHIPS, DB_ALL_REGS, DB_HISTORY, DB_PROFILE, DB_PROFILE_REPORT, DB_SET_PC, DB_TRANSFERS, DB_DEVICE_BASE, DB_ENABLE = DB_DEVICE_BASE + 4
};
static const struct {
  int id, key;
  const char *name;
} db_actions[] = {{DB_RUN, VK_F5, "Run"},          {DB_BREAK, VK_F11, "Break"},
                  {DB_INTO, VK_F7, "Into"},        {DB_OVER, VK_F8, "Over"},
                  {DB_OUT, VK_F9, "Out"},          {DB_CURSOR, VK_F6, "To cursor"},
                  {DB_TOGGLE, VK_F2, "Breakpoint"}};
static void db_button_caption(int i,char *caption,size_t size) {
  snprintf(caption,size,"%s  F%d",db_actions[i].name,db_actions[i].key - VK_F1 + 1);
}
enum { DB_RAW, DB_NIBBLES, DB_BYTES, DB_FIELDS, DB_ASCII };
enum { DB_LINES = 20, DB_RAM_LINES = 16 };
typedef np_instruction db_instruction;
static struct {
  HWND window;
  sim_t *sim;
  bool browsing, all_regs, history, transfers;
  int chip, chips, edit_chip;
  uint64_t topology, rom_version;
  sim_debug_record *record;
  HWND profile_window, preview;
  HDC paint_dc;
  HBITMAP paint_bitmap, paint_original;
  int paint_width, paint_height;
  sim_history_entry snapshot[SIM_HISTORY_SIZE];
  addr_t origin, memory;
  int count, edit_list, edit_target, format, drag;
  bool stale_target;
  unsigned limit;
  double horizontal, vertical;
  RECT column_bar, row_bar;
  uint64_t start_cycle, start_instructions;
  db_instruction lines[DB_LINES];
  char notice[256];
} debugger;

static void db_layout(void);
static void db_render_preview(void);
static void db_inspect_menu(void);

static HWND db_control(int id) { return GetDlgItem(debugger.window, id); }
static void db_message(const char *s) {
  snprintf(debugger.notice, sizeof debugger.notice, "%s", s);
}
static uint64_t db_cpu_value(const char *name, int index) {
  chip_t *cpu = sim_get_next_chip(app->sim, NULL);
  int reg = sim_find_register(app->sim, cpu, (char *)name);
  uint64_t value = 0;
  if (reg >= 0)
    sim_read_register(app->sim, cpu, reg, index, &value);
  return value;
}
static const struct {unsigned bit; const char *name;} db_events[] = {
  {SIM_TIMER_INTERVAL, "41 interval timer"}, {SIM_TIMER_ALARM, "41 clock alarm"},
  {SIM_WATCH_ALARM, "Watch alarm"}, {SIM_WATCH_WAKE, "Watch wake"}
};
static void db_caption(int id, const char *text) {
  HWND child = db_control(id);
  char old[256];
  GetWindowTextA(child, old, sizeof old);
  if (!strcmp(old, text)) return;
  SetWindowTextA(child, text);
  if (id >= DB_GROUP && id < DB_GROUP + 4) {
    RECT label;
    GetWindowRect(child, &label);
    MapWindowPoints(NULL, debugger.window, (POINT *)&label, 2);
    label.bottom = label.top + 18;
    InvalidateRect(debugger.window, &label, FALSE);
  }
}
static uint64_t db_instructions(void) {
  hp75_t *m = app && np_capricorn(app) ? capricorn_machine(app->sim) : NULL;
  return m ? m->instructions : 0;
}
static void db_status_controls(bool running);
static void db_status(void) {
  if (!app)
    return;
  if (np_capricorn(app)) {
    /* the HP-75 counts instructions; its PC may be in the ROM window */
    addr_t at = 0;
    np_debug_pc(app, &at);
    char where[16], line[448];
    np_capricorn_location(app, at, where, sizeof where);
    uint64_t n = db_instructions();
    const char *name = np_capricorn_symbol(app, at);
    snprintf(line, sizeof line, "%s   |   PC %s%s%s   |   %llu instructions (+%llu)   |   %s",
             sim_running(app->sim) ? "Running (live RAM)" : "Paused", where, *name ? " " : "", name,
             (unsigned long long)n, (unsigned long long)(n >= debugger.start_instructions ? n - debugger.start_instructions : 0),
             debugger.notice);
    db_caption(DB_STATUS, line);
    db_status_controls(sim_running(app->sim));
    return;
  }
  addr_t pc = 0;
  np_debug_pc(app, &pc);
  bool running = sim_running(app->sim);
  char text[448];
  uint64_t cycle = sim_get_cycle_count(app->sim);
  uint64_t delta = cycle >= debugger.start_cycle ? cycle - debugger.start_cycle : 0;
  calcdef_t *def = sim_get_calcdef(app->sim);
  double hz = calcdef_get_clock_frequency(def);
  double ms = hz > 0 ? delta * (1000.0 * get_arch_info(calcdef_get_arch(def))->word_length / hz) : 0;
  snprintf(text, sizeof text, "%s   |   PC %u#%04X   |   Cycle %llu (+%llu, %.3f ms)   |   %s",
           running ? "Running (live RAM)" : "Paused",
           sim_effective_rom_bank(app->sim, pc) + 1, pc,
           (unsigned long long)cycle,
           (unsigned long long)delta, ms, debugger.notice);
  db_caption(DB_STATUS, text);
  db_status_controls(running);
}
static void db_status_controls(bool running) {
  int check = sim_breakpoints_enabled(app->sim) ? BST_CHECKED : BST_UNCHECKED;
  if (IsDlgButtonChecked(debugger.window, DB_ENABLE) != check)
    CheckDlgButton(debugger.window, DB_ENABLE, check);
  int row = (int)SendMessage(db_control(DB_CODE),LB_GETCURSEL,0,0);
  bool selected = !debugger.history && row >= 0 && row < debugger.count && debugger.lines[row].boundary;
  unsigned actions = np_debug_actions(app,false,selected,debugger.count > 0);
  for (size_t i = 0; i < sizeof db_actions / sizeof db_actions[0]; i++) {
    int id = db_actions[i].id;
    bool enabled = (actions & (1u << i)) != 0;
    if (!!IsWindowEnabled(db_control(id)) == enabled) continue;
    EnableWindow(db_control(id), enabled);
    EnableMenuItem(GetMenu(debugger.window), id, MF_BYCOMMAND | (enabled ? MF_ENABLED : MF_GRAYED));
  }
  bool writable = !running && debugger.edit_list != 0 && !debugger.stale_target;
  if (!!IsWindowEnabled(db_control(DB_WRITE)) != writable) EnableWindow(db_control(DB_WRITE), writable);
}
static int db_add(int id, const char *s, int data) {
  HWND list = db_control(id);
  int row;
  if (id == DB_CODE) {
    WCHAR wide[512];
    if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, wide, ARRAYSIZE(wide))) return LB_ERR;
    row = (int)SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)wide);
  } else row = (int)SendMessageA(list, LB_ADDSTRING, 0, (LPARAM)s);
  if (row >= 0)
    SendMessage(list, LB_SETITEMDATA, row, data);
  return row;
}
static void db_extent(HWND list, int longest) {
  HDC dc = GetDC(list);
  HGDIOBJ old = SelectObject(dc, listing_font);
  TEXTMETRIC tm;
  GetTextMetrics(dc, &tm);
  SelectObject(dc, old);
  ReleaseDC(list, dc);
  SendMessage(list, LB_SETHORIZONTALEXTENT, longest * tm.tmAveCharWidth + 6, 0);
}
static void db_history(void) {
  HWND list = db_control(DB_CODE);
  sim_debug_record *r = debugger.record;
  SendMessage(list, LB_RESETCONTENT, 0, 0);
  debugger.count = 0;
  unsigned count = r ? (debugger.transfers ? r->transfer_count : r->count) : 0;
  if (!count) {
    db_add(DB_CODE, r ? "No completed instructions recorded" : "Instruction history unavailable", -1);
    return;
  }
  const sim_history_entry *entries = debugger.transfers ? r->transfers : r->history;
  unsigned next = debugger.transfers ? r->transfer_next : r->next;
  for (unsigned i = 0; i < count; i++) {
    sim_history_entry e = entries[(next + SIM_HISTORY_SIZE - 1 - i) % SIM_HISTORY_SIZE];
    debugger.snapshot[i] = e;
    char line[128];
    if (e.marker) snprintf(line, sizeof line, "--- %s (cycle %llu) ---", e.marker, (unsigned long long)e.cycle);
    else if (np_capricorn(app)) {
      char from[16], to[16];
      np_capricorn_location(app, e.address, from, sizeof from);
      np_capricorn_location(app, e.destination, to, sizeof to);
      if (debugger.transfers)
        snprintf(line, sizeof line, "%-7s  %-6s -> %s %s  cycle %llu", from, e.flow == SIM_FLOW_CALL ? "call" : "return",
                 to, np_capricorn_symbol(app, e.destination), (unsigned long long)e.cycle);
      else
        snprintf(line, sizeof line, "%-7s  %02X  cycle %llu", from, e.words[0], (unsigned long long)e.cycle);
    } else if (debugger.transfers)
      snprintf(line, sizeof line, "%u#%04X  %-10s -> %u#%04X  cycle %llu", e.bank + 1, e.address,
               e.flow == SIM_FLOW_CALL ? "call" : e.flow == SIM_FLOW_RETURN ? "return" : "stack edit",
               e.destination_bank + 1, e.destination, (unsigned long long)e.cycle);
    else {
      char words[24];
      if (e.cycles == 1) snprintf(words, sizeof words, "%03X", e.words[0]);
      else snprintf(words, sizeof words, "%03X %03X%s", e.words[0], e.words[1], e.cycles > 2 ? " ..." : "");
      snprintf(line, sizeof line, "%u#%04X  %-12s  cycle %llu  (+%u)", e.bank + 1, e.address,
               words, (unsigned long long)e.cycle, e.cycles);
    }
    db_add(DB_CODE, line, e.marker ? -1 : (int)i);
  }
  db_extent(list, 56);
}

static void db_code(addr_t pc) {
  db_caption(DB_GROUP, debugger.history && debugger.transfers ? "Calls and returns  (Enter to show in Code)" : debugger.history ? "Last instructions  (Enter to show in Code)" :
             np_capricorn(app) ? "Code  (address, or slot:address in 6000-7FFF; hex)" : "Code  (bank#address, hex)");
  if (debugger.history) {
    db_history();
    return;
  }
  HWND list = db_control(DB_CODE);
  int old = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
  bool keep = old >= 0 && old < debugger.count &&
              debugger.lines[0].addr == (debugger.browsing ? debugger.origin : pc);
  db_instruction cursor = keep ? debugger.lines[old] : (db_instruction){0};
  int selected = 0;
  SendMessage(list, LB_RESETCONTENT, 0, 0);
  addr_t origin = debugger.browsing ? debugger.origin : pc;
  int longest = 0;
  debugger.count = np_debug_code(app, origin, debugger.lines, DB_LINES);
  for (int i = 0; i < debugger.count; i++) {
    db_instruction *r = &debugger.lines[i];
    if (keep && r->addr == cursor.addr && r->bank == cursor.bank) selected = i;
    char row[384];
    if (np_capricorn(app)) {
      /* an assembler listing's columns: address, bytes, label, instruction */
      char where[16];
      np_capricorn_location(app, r->addr, where, sizeof where);
      snprintf(row, sizeof row, "%c%c %-7s  %-23s  %-8s %s", r->addr == pc ? '>' : ' ', np_debug_mark(app, r->bank, r->addr),
               where, r->words, np_debug_symbol(app, r->bank, r->addr), r->mnemonic);
    } else
    snprintf(row, sizeof row, "%c%c %u#%04X  %-7s  %s  %s", r->addr == pc ? '>' : ' ',
             np_debug_mark(app,r->bank,r->addr), r->bank+1,r->addr,r->words,r->mnemonic,
             np_debug_symbol(app,r->bank,r->addr));
    longest = max(longest,(int)strlen(row));
    db_add(DB_CODE,row,i);
  }
  if (debugger.count < DB_LINES && !np_capricorn(app)) {
    char row[64];
    addr_t end = debugger.count ? debugger.lines[debugger.count-1].next : origin;
    snprintf(row,sizeof row,"   %u#%04X   unmapped",sim_effective_rom_bank(app->sim,end)+1,end);
    db_add(DB_CODE,row,-1);
  }
  db_extent(list, longest);
  SendMessage(list, LB_SETCURSEL, selected, 0);
}

static void db_chips(void) {
  HWND tabs = db_control(DB_CHIPS);
  TabCtrl_DeleteAllItems(tabs);
  debugger.chips = 0;
  debugger.chip = 0;
  for (chip_t *c = sim_get_next_chip(app->sim, NULL); c; c = sim_get_next_chip(app->sim, c)) {
    TCITEMA item = {.mask = TCIF_TEXT, .pszText = (char *)np_debug_chip_name(sim_get_chip_info(app->sim, c))};
    SendMessageA(tabs, TCM_INSERTITEMA, debugger.chips++, (LPARAM)&item);
  }
  TabCtrl_SetCurSel(tabs, 0);
  ShowWindow(tabs, debugger.chips > 1 ? SW_SHOWNA : SW_HIDE);
  db_layout();
}

/* Item data identifies both the register and its array element. */
static void db_register_row(int id, const char *label, const char *value, void *context) {
  int *longest = context;
  char line[160];
  if (id < 0) snprintf(line, sizeof line, "%s: %s", label, value);
  else snprintf(line, sizeof line, "%-*s %s", debugger.chip || debugger.all_regs ? 12 : 10, label, value);
  db_add(DB_REGS, line, id);
  *longest = max(*longest, (int)strlen(line));
}
static void db_registers(void) {
  int longest = 0;
  SendMessage(db_control(DB_REGS), LB_RESETCONTENT, 0, 0);
  np_debug_registers(app, debugger.chip, debugger.all_regs && !np_capricorn(app), debugger.format, db_register_row, &longest);
  if (!longest) db_add(DB_REGS, "No exposed registers", -1);
  db_extent(db_control(DB_REGS), longest);
}
static void db_stack_row(int id, const char *label, const char *value, void *context) {
  (void)context;
  char line[96];
  snprintf(line, sizeof line, "%s  %s", label, value);
  db_add(DB_STACK, line, id);
}
static void db_stack(arch_t arch) {
  SendMessage(db_control(DB_STACK), LB_RESETCONTENT, 0, 0);
  if (arch == ARCH_CAPRICORN) {
    /* the R6 stack in RAM, the top word first */
    np_capricorn_returns(app, db_stack_row, NULL);
    return;
  }
  int depth = arch == ARCH_CLASSIC ? 1 : arch == ARCH_NUT ? 4 : 2;
  int sp = (int)db_cpu_value("sp", 0);
  for (int i = 0; i < depth; i++) {
    int index = depth == 2 ? (sp + 1 - i) & 1 : i;
    addr_t ret = (addr_t)db_cpu_value(arch == ARCH_CLASSIC ? "ret_pc" : "stack", index);
    char line[72];
    snprintf(line, sizeof line, "%-6s %0*X%s", i ? "older" : "next", arch == ARCH_CLASSIC ? 2 : 4,
             ret, arch == ARCH_CLASSIC ? "   (offset in ROM)" : "");
    db_add(DB_STACK, line, i);
  }
}
/* The HP-75: its 64 KB as the CPU addresses it, 256 bytes a page. A row's
   item data is its address when the debugger may write it (RAM). */
static void db_capricorn_memory(bool live) {
  HWND list = db_control(DB_RAM);
  char line[256], title[96];
  unsigned first = debugger.memory & 0xff00;
  if (!live) {
    SendMessage(list, LB_RESETCONTENT, 0, 0);
    snprintf(title, sizeof title, "Memory  |  %04X-%04X  (page %u of 256; RAM 8000 up)", first, first + 255, 1 + (first >> 8));
    db_caption(DB_GROUP + 2, title);
    EnableWindow(db_control(DB_PREV), first > 0);
    EnableWindow(db_control(DB_NEXT), first < 0xff00);
    EnableWindow(db_control(DB_ADDRESS), TRUE);
    EnableWindow(db_control(DB_DEST), TRUE);
    EnableWindow(db_control(DB_GO), TRUE);
  }
  int longest = 0, selected = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
  int top = (int)SendMessage(list, LB_GETTOPINDEX, 0, 0);
  for (unsigned i = 0; i < 16; i++) {
    unsigned at = first + 16 * i;
    np_capricorn_memory_row(app, at, line, sizeof line);
    int data = np_capricorn_writable(app, at) ? (int)at : -1;
    if (!live) {
      longest = max(longest, (int)strlen(line));
      db_add(DB_RAM, line, data);
    } else {
      char old[sizeof line];
      if (SendMessageA(list, LB_GETTEXTLEN, i, 0) < (LRESULT)sizeof old &&
          SendMessageA(list, LB_GETTEXT, i, (LPARAM)old) != LB_ERR && strcmp(old, line)) {
        SendMessage(list, LB_DELETESTRING, i, 0);
        SendMessageA(list, LB_INSERTSTRING, i, (LPARAM)line);
        SendMessage(list, LB_SETITEMDATA, i, data);
        SendMessage(list, LB_SETCURSEL, selected, 0);
        SendMessage(list, LB_SETTOPINDEX, top, 0);
      }
    }
  }
  if (!live) db_extent(list, longest);
}
static void db_memory(bool live) {
  if (np_capricorn(app)) {
    db_capricorn_memory(live);
    return;
  }
  HWND list = db_control(DB_RAM);
  unsigned limit = debugger.limit;
  char line[112];
  int selected = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
  int top = (int)SendMessage(list, LB_GETTOPINDEX, 0, 0);
  if (!live) {
    SendMessage(list, LB_RESETCONTENT, 0, 0);
    char title[80] = "Data memory";
    if (limit)
      snprintf(title, sizeof title, "Data memory  |  page %u of %u", 1 + debugger.memory / DB_RAM_LINES,
               (limit + DB_RAM_LINES - 1) / DB_RAM_LINES);
    db_caption(DB_GROUP + 2, title);
    EnableWindow(db_control(DB_PREV), debugger.memory > 0);
    EnableWindow(db_control(DB_NEXT), debugger.memory + DB_RAM_LINES < limit);
    EnableWindow(db_control(DB_ADDRESS), limit != 0);
    EnableWindow(db_control(DB_DEST), limit != 0);
    EnableWindow(db_control(DB_GO), limit != 0);
    if (!limit) db_add(DB_RAM, "No addressable data RAM", -1);
  }
  int longest = 0;
  for (unsigned a = debugger.memory; a < limit && a < debugger.memory + DB_RAM_LINES; a++) {
    uint64_t v;
    bool installed = sim_read_ram(app->sim, a, &v);
    if (installed) {
      const char *label = np_debug_ram_label(app, a);
      char word[48];
      np_debug_word(v, 14, debugger.format, word);
      snprintf(line, sizeof line, "%03X   %s   %s", a, word, label ? label : "");
    } else {
      snprintf(line, sizeof line, "%03X   uninstalled", a);
    }
    int data = installed ? (int)a : -1;
    if (!live) {
      longest = max(longest, (int)strlen(line));
      db_add(DB_RAM, line, data);
    } else {
      int i = a - debugger.memory;
      char old[sizeof line];
      if (SendMessageA(list, LB_GETTEXT, i, (LPARAM)old) != LB_ERR && strcmp(old, line)) {
        SendMessage(list, LB_DELETESTRING, i, 0);
        SendMessageA(list, LB_INSERTSTRING, i, (LPARAM)line);
        SendMessage(list, LB_SETITEMDATA, i, data);
        SendMessage(list, LB_SETCURSEL, selected, 0);
        SendMessage(list, LB_SETTOPINDEX, top, 0);
      }
    }
  }
  if (!live) db_extent(list, limit ? longest : 23);
}
static void db_cancel_edit(void) {
  debugger.edit_list = 0;
  debugger.stale_target = false;
  SetWindowTextA(db_control(DB_EDIT_LABEL), "Select a register or RAM word to edit");
  SetWindowTextA(db_control(DB_VALUE), "");
  EnableWindow(db_control(DB_VALUE), FALSE);
  EnableWindow(db_control(DB_WRITE), FALSE);
}
static void db_refresh(void) {
  if (!debugger.window || !app || held_draft(debugger.window))
    return;
  addr_t pc;
  if (!np_debug_pc(app, &pc))
    return;
  // Repaint the live listing, register values and memory even when a
  // write is pending. The list boxes lose their selection on rebuild.
  bool editing = debugger.sim && debugger.edit_list && SendMessage(db_control(DB_VALUE), EM_GETMODIFY, 0, 0);
  if (editing && (debugger.sim != app->sim || debugger.topology != np_rr_topology(app) ||
                  (debugger.edit_list == DB_REGS && debugger.chip != debugger.edit_chip)))
    debugger.stale_target = true;
  if (debugger.sim != app->sim) {
    if (!editing) db_cancel_edit();
    if (debugger.profile_window) {
      char *profile = np_debug_report_text(app, false, NP_DB_PROFILE, 0, -1, false);
      SetDlgItemTextA(debugger.profile_window, 1, profile ? profile : "");
      free(profile);
    }
    debugger.sim = app->sim;
    bool changed = debugger.record != NULL;
    debugger.record = sim_record_open(app->sim);
    if (changed) sim_record_mark(app->sim, "Calculator or firmware changed");
    debugger.history = false;
    debugger.count = 0;
    debugger.topology = 0;
    db_inspect_menu();
    debugger.memory = 0;
    debugger.browsing = false;
    debugger.start_cycle = sim_get_cycle_count(app->sim);
  debugger.start_instructions = db_instructions();
    db_message("");
    char model[64], title[96];
    snprintf(model, sizeof model, "%s", app->kml->model);
    for (char *c = model; *c; c++) *c = (char)toupper((unsigned char)*c);
    snprintf(title, sizeof title, "HP-%s Internal Debugger", model);
    SetWindowTextA(debugger.window, title);
    HWND owner = GetWindow(debugger.window, GW_OWNER);
    for (int size = ICON_SMALL; size <= ICON_BIG; size++)
      SendMessage(debugger.window, WM_SETICON, size, SendMessage(owner, WM_GETICON, size, 0));
    const char *formats[] = {"Raw hex", "Nibbles", "Bytes", "BCD fields", "ASCII (HP-41)"};
    int count = np_debug_format_count(app);
    HWND combo = db_control(DB_FORMAT);
    SendMessage(combo, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < count; i++) SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)formats[i]);
    if (debugger.format >= count) debugger.format = DB_RAW;
    SendMessage(combo, CB_SETCURSEL, debugger.format, 0);
    SetWindowTextA(db_control(DB_ADDRESS), "");
    /* the HP-75 can also bring its listing to an address or a name */
    HWND dest = db_control(DB_DEST);
    while (SendMessage(dest, CB_GETCOUNT, 0, 0) > 2) SendMessage(dest, CB_DELETESTRING, 2, 0);
    if (np_capricorn(app)) {
      SendMessageA(dest, CB_ADDSTRING, 0, (LPARAM)"Code (hex or name)");
      SendMessageA(dest, CB_ADDSTRING, 0, (LPARAM)"Watch writes (82CE+2, EDFILE, R52; clear)");
      SendMessage(dest, CB_SETDROPPEDWIDTH, 300, 0);
    }
    SendMessage(dest, CB_SETCURSEL, 0, 0);
    /* the Capricorn's return addresses are in RAM, on the R6 stack, and its
       memory is bytes, which the word formats don't apply to */
    db_caption(DB_GROUP + 3, np_capricorn(app) ? "R6 stack  (the top first: returns and pushed words)" : "Hardware return addresses");
    EnableWindow(db_control(DB_FORMAT), !np_capricorn(app));
  }
  debugger.rom_version = debugger.record ? debugger.record->rom_version : 0;
  uint64_t topology = np_rr_topology(app);
  if (debugger.topology != topology) {
    debugger.topology = topology;
    db_chips();
  }
  arch_t arch = calcdef_get_arch(sim_get_calcdef(app->sim));
  debugger.limit = np_debug_ram_limit(app);
  if (debugger.memory >= debugger.limit) debugger.memory = 0;
  if (!editing) db_cancel_edit();
  for (int id = DB_CODE; id <= DB_STACK; id++) SendMessage(db_control(id), WM_SETREDRAW, FALSE, 0);
  db_code(pc);
  db_registers();
  db_memory(false);
  if (editing) {
    HWND list = db_control(debugger.edit_list);
    int rows = (int)SendMessage(list, LB_GETCOUNT, 0, 0), selected = -1;
    for (int i = 0; !debugger.stale_target && i < rows; ++i)
      if ((int)SendMessage(list, LB_GETITEMDATA, i, 0) == debugger.edit_target) { selected = i; break; }
    SendMessage(list, LB_SETCURSEL, selected, 0);
    if (selected < 0) {
      debugger.stale_target = true;
      db_message("Register changed. Copy the pending value before selecting a new destination.");
    }
  }
  db_stack(arch);
  for (int id = DB_CODE; id <= DB_STACK; id++) {
    SendMessage(db_control(id), WM_SETREDRAW, TRUE, 0);
    InvalidateRect(db_control(id), NULL, TRUE);
  }
  db_status();
}
static void db_calculator_changed(void) {
  last_debug_stop=app ? sim_debug_stop_count(app->sim) : 0;
  pd_calculator_changed();
  debugger.sim = NULL;
  db_refresh();
}
static int db_selection(int id) {
  HWND list = db_control(id);
  int row = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
  return row < 0 ? -1 : (int)SendMessage(list, LB_GETITEMDATA, row, 0);
}
static bool db_edit_row(int id, np_register_row *row) {
  int index = db_selection(id);
  if (index < 0 || sim_running(app->sim))
    return false;
  if (id == DB_RAM) {
    *row = (np_register_row){.kind = NP_RR_RAM, .bits = 56, .index = index};
    snprintf(row->label, sizeof row->label, "RAM %03X (hex)", index);
  } else {
    chip_t *chip = np_rr_chip(app, debugger.chip);
    int reg = index & 0xffff, element = index >> 16;
    if (!chip || reg >= sim_get_reg_count(app->sim, chip)) return false;
    const reg_info_t *info = sim_get_register_info(app->sim, chip, reg);
    if (!info || element >= info->array_element_count || (!debugger.chip && !strcmp(info->name, "ext_flag") && !debugger.all_regs))
      return false;
    *row = (np_register_row){.kind = NP_RR_REGISTER, .bits = info->element_bits, .chip = debugger.chip, .reg = reg, .index = element};
    snprintf(row->label, sizeof row->label, "%s[%d] (hex)", info->name, element);
  }
  return true;
}
static void db_select_value(int id) {
  np_register_row row;
  uint64_t v;
  db_cancel_edit();
  SendMessage(db_control(id == DB_REGS ? DB_RAM : DB_REGS), LB_SETCURSEL, (WPARAM)-1, 0);
  if (np_capricorn(app)) {
    /* a RAM row's 16 bytes; registers are read-only here */
    int at = id == DB_RAM ? db_selection(DB_RAM) : -1;
    if (at < 0 || sim_running(app->sim))
      return;
    char label[48], text[64];
    size_t n = 0;
    for (int i = 0; i < 16; i++)
      n += (size_t)snprintf(text + n, sizeof text - n, i ? " %02X" : "%02X", hp75_peek(capricorn_machine(app->sim), (uint16_t)(at + i)));
    snprintf(label, sizeof label, "Bytes from %04X (hex)", at);
    debugger.edit_list = id;
    debugger.edit_target = at;
    SetWindowTextA(db_control(DB_EDIT_LABEL), label);
    SetWindowTextA(db_control(DB_VALUE), text);
    EnableWindow(db_control(DB_VALUE), TRUE);
    EnableWindow(db_control(DB_WRITE), TRUE);
    return;
  }
  if (!db_edit_row(id, &row) || !np_rr_read(app, &row, &v))
    return;
  debugger.edit_list = id;
  debugger.edit_target = db_selection(id);
  debugger.edit_chip = debugger.chip;
  char text[24];
  snprintf(text, sizeof text, "%0*llX", (row.bits + 3) / 4, (unsigned long long)v);
  SetWindowTextA(db_control(DB_EDIT_LABEL), row.label);
  SetWindowTextA(db_control(DB_VALUE), text);
  EnableWindow(db_control(DB_VALUE), TRUE);
  EnableWindow(db_control(DB_WRITE), TRUE);
}
static void db_pause(HWND owner) {
  np_release(app);
  sim_stop(app->sim);
  paused = true;
  CheckMenuItem(np_main_menu(owner), PAUSE, MF_BYCOMMAND | MF_CHECKED);
}
static void db_execute(HWND owner, int id) {
  bool running = sim_running(app->sim);
  if (id >= DB_RUN && id <= DB_TOGGLE && !IsWindowEnabled(db_control(id))) return;
  if (id == DB_BREAK) {
    db_pause(owner);
    debugger.browsing = false;
    db_message("Manual break");
    db_refresh();
    return;
  }
  if (running)
    return;
  int selection = db_selection(DB_CODE);
  if (debugger.history && (id == DB_FOLLOW || id == DB_CURSOR || id == DB_TOGGLE)) {
    if (id != DB_FOLLOW || selection < 0 || selection >= SIM_HISTORY_SIZE) return;
    sim_history_entry e = debugger.snapshot[selection];
    if (!np_debug_record_mapped(app,&e)) {
      db_message("Recorded code is outside the current ROM mapping");
      db_status();
      return;
    }
    debugger.history = false;
    debugger.browsing = true;
    debugger.count = 0;
    debugger.origin = e.address;
    db_refresh();
    return;
  }
  bool was_history = debugger.history;
  debugger.history = false;
  if (was_history) db_refresh();
  if ((id == DB_CURSOR || id == DB_FOLLOW || id == DB_TOGGLE) &&
      (selection < 0 || selection >= debugger.count))
    return;
  db_instruction selected =
      debugger.lines[selection >= 0 && selection < debugger.count ? selection : 0];
  if (id == DB_SET_PC) {
    if (selection < 0 || selection >= debugger.count || !selected.boundary || !sim_debug_set_pc(app->sim, selected.bank, selected.addr))
      db_message("Select a mapped instruction and stop at an instruction boundary");
    else {
      debugger.browsing = false;
      debugger.count = 0;
      db_message("Program counter set");
    }
    db_refresh();
    return;
  }
  if (id == DB_TOGGLE) {
    if (!selected.boundary) {
      db_message("Select the first word of an instruction");
      db_status();
      return;
    }
    int index = np_breakpoint_cycle(app, selected.bank, selected.addr);
    db_message(index == 1 ? "Breakpoint set" : index == 2 ? "Breakpoint disabled" :
               index == 0 ? "Breakpoint cleared" : "Breakpoint list full");
    db_refresh();
    SendMessage(db_control(DB_CODE), LB_SETCURSEL, selection, 0);
    return;
  }
  if (id == DB_FOLLOW || id == DB_PC) {
    if (id == DB_FOLLOW && !selected.jump) {
      db_message("No resolved target at this instruction");
      db_status();
      return;
    }
    debugger.count = 0;
    debugger.browsing = id == DB_FOLLOW;
    debugger.origin = selected.target;
    db_message("");
    db_refresh();
    return;
  }
  debugger.start_cycle = sim_get_cycle_count(app->sim);
  debugger.start_instructions = db_instructions();
  debugger.browsing = false;
  if (!np_debug_action(app,false,id-DB_RUN,selected.bank,selected.addr))
    db_message("Unable to execute at this instruction");
  else db_message("");
  paused = !sim_running(app->sim);
  CheckMenuItem(np_main_menu(owner), PAUSE, MF_BYCOMMAND | (paused ? MF_CHECKED : MF_UNCHECKED));
  debug_refresh();
}

static void db_place(HDWP *batch, int id, int x, int y, int w, int h) {
  UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS;
  if (*batch) *batch = DeferWindowPos(*batch, db_control(id), NULL, x, y, w, h, flags);
  else SetWindowPos(db_control(id), NULL, x, y, w, h, flags);
}
static void db_layout(void) {
  RECT rc;
  GetClientRect(debugger.window, &rc);
  int w = rc.right, h = rc.bottom;
  int room = h - 108, left = (int)(debugger.horizontal * w);
  int upper = (int)(debugger.vertical * room);
  left = max(352, min(left, w - 150));
  upper = max(64, min(upper, room - 94));
  debugger.column_bar = (RECT){left - 3, 43, left + 3, h - 56};
  debugger.row_bar = (RECT){8, 43 + upper, w - 8, 51 + upper};
  HDWP batch = BeginDeferWindowPos(30);
  for (int i = 0; i < 7; i++)
    db_place(&batch, db_actions[i].id, 10 + i * 99, 8, 95, 29);
  for (int i = 0; i < 4; i++) {
    int x = i % 2 ? left + 4 : 8, y = i >= 2 ? 51 + upper : 43;
    int width = i % 2 ? w - left - 12 : left - 12, height = i >= 2 ? room - upper : upper;
    db_place(&batch, DB_GROUP + i, x, y, width, height);
    int tab_height = i == 1 && debugger.chips > 1 ? 25 : 0;
    if (tab_height) db_place(&batch, DB_CHIPS, x + 8, y + 17, width - 16, tab_height);
    db_place(&batch, DB_CODE + i, x + 8, y + 18 + tab_height, width - 16, height - (i == 2 ? 52 : 25) - tab_height);
  }
  int bottom = h - 57;
  db_place(&batch, DB_PREV, 16, bottom - 30, 34, 23);
  db_place(&batch, DB_NEXT, 53, bottom - 30, 34, 23);
  db_place(&batch, DB_DEST, 94, bottom - 30, 125, 130);
  db_place(&batch, DB_ADDRESS, 224, bottom - 30, 66, 23);
  db_place(&batch, DB_GO, 295, bottom - 30, 40, 23);
  db_place(&batch, DB_EDIT_LABEL, 10, bottom + 6, 240, 22);
  db_place(&batch, DB_VALUE, 255, bottom + 2, 165, 24);
  db_place(&batch, DB_WRITE, 428, bottom + 2, 74, 24);
  db_place(&batch, DB_FORMAT_LABEL, w - 214, bottom + 6, 50, 22);
  db_place(&batch, DB_FORMAT, w - 162, bottom + 2, 150, 180);
  db_place(&batch, DB_STATUS, 10, h - 23, w - 178, 21);
  db_place(&batch, DB_ENABLE, w - 159, h - 25, 150, 23);
  if (batch) EndDeferWindowPos(batch);
  if (debugger.preview) db_render_preview();
  else RedrawWindow(debugger.window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}
static int db_bar(POINT pt) {
  if (PtInRect(&debugger.row_bar, pt)) return 2;
  return PtInRect(&debugger.column_bar, pt) ? 1 : 0;
}
/* Frame rectangles are layout anchors. Painting them on the parent avoids
 * overlapping a group-box window with list boxes, tabs and buttons. */
static void db_paint_panel(HDC dc, RECT client) {
  HBRUSH brush = np_theme.dark ? np_theme.panel : GetSysColorBrush(COLOR_BTNFACE);
  FillRect(dc, &client, brush);
  SelectObject(dc, ui_font);
  TEXTMETRIC tm;
  GetTextMetrics(dc, &tm);
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, np_theme.dark ? NP_THEME_TEXT : GetSysColor(COLOR_BTNTEXT));
  for (int i = 0; i < 4; i++) {
    RECT r;
    HWND group = db_control(DB_GROUP+i);
    GetWindowRect(group, &r);
    MapWindowPoints(NULL, debugger.window, (POINT *)&r, 2);
    RECT label = {r.left+8, r.top, 0, 0};
    r.top += tm.tmHeight/2;
    FrameRect(dc, &r, GetSysColorBrush(COLOR_BTNSHADOW));
    char title[100];
    GetWindowTextA(group, title, sizeof title);
    DrawTextA(dc, title, -1, &label, DT_CALCRECT | DT_SINGLELINE);
    InflateRect(&label, 2, 0);
    FillRect(dc, &label, brush);
    DrawTextA(dc, title, -1, &label, DT_CENTER | DT_SINGLELINE);
  }
  RECT bar = debugger.column_bar;
  DrawEdge(dc, &bar, EDGE_ETCHED, BF_LEFT);
  bar = debugger.row_bar;
  DrawEdge(dc, &bar, EDGE_ETCHED, BF_TOP);
}

/* Present one complete frame during a live drag. Standard controls can paint
 * their borders, text and descendants into the supplied DC using WM_PRINT.
 * The preview is a single opaque child above the moving controls. */
static LRESULT CALLBACK db_preview_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCHITTEST) return HTTRANSPARENT;
  if (msg == WM_ERASEBKGND) return 1;
  if (msg == WM_PAINT) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT r = ps.rcPaint;
    if (debugger.paint_dc)
      BitBlt(dc, r.left, r.top, r.right-r.left, r.bottom-r.top,
             debugger.paint_dc, r.left, r.top, SRCCOPY);
    EndPaint(w, &ps);
    return 0;
  }
  return DefWindowProcA(w, msg, wp, lp);
}
static void db_end_preview(void) {
  if (!debugger.preview) return;
  DestroyWindow(debugger.preview);
  debugger.preview = NULL;
  if (debugger.paint_bitmap) {
    SelectObject(debugger.paint_dc, debugger.paint_original);
    DeleteObject(debugger.paint_bitmap);
  }
  DeleteDC(debugger.paint_dc);
  debugger.paint_dc = NULL;
  debugger.paint_bitmap = NULL;
  debugger.paint_width = debugger.paint_height = 0;
  RedrawWindow(debugger.window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}
/* Draw the three signs directly so the debugger also works with the stock
 * fixed-pitch fonts on Windows and Wine that lack the Unicode glyphs.
 * Paints the row's ground too. LARGEST is the greatest size of a sign.
 * Returns the place after the signs. */
static int db_row_marks(DRAWITEMSTRUCT *d, bool current, char mark, int largest) {
  HDC dc = d->hDC;
  RECT box = d->rcItem;
  int saved = SaveDC(dc);
  COLORREF bg = np_step_row_color((d->itemState & ODS_SELECTED) != 0);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(DC_PEN));
  SetDCBrushColor(dc, bg);
  FillRect(dc, &box, GetStockObject(DC_BRUSH));
  int x = box.left + 3*largest/12, h = box.bottom - box.top;
  int size = max(6, min(h-4, largest)), y = box.top + (h-size)/2;
  if (current) {
    POINT triangle[] = {{x,y},{x+size,y+size/2},{x,y+size}};
    COLORREF green = np_theme.dark ? RGB(93,188,122) : RGB(27,118,66);
    SetDCPenColor(dc, green);
    SetDCBrushColor(dc, green);
    Polygon(dc, triangle, 3);
  }
  x += size + 5*largest/12;
  if (mark == '*' || mark == '-') {
    COLORREF red = np_theme.dark ? RGB(222,106,101) : RGB(166,42,49);
    SetDCPenColor(dc, red);
    SetDCBrushColor(dc, mark == '*' ? red : bg);
    Ellipse(dc, x, y, x+size, y+size);
  }
  RestoreDC(dc, saved);
  return x + size + 6;
}
static void db_marked_row(DRAWITEMSTRUCT *d, const WCHAR *text, bool current, char mark) {
  int left = db_row_marks(d, current, mark, 12), saved = SaveDC(d->hDC);
  HFONT font=(HFONT)SendMessage(d->hwndItem,WM_GETFONT,0,0);
  SelectObject(d->hDC, font ? font : listing_font);
  SetBkMode(d->hDC, TRANSPARENT);
  SetTextColor(d->hDC, np_theme.dark ? NP_THEME_TEXT : GetSysColor(COLOR_WINDOWTEXT));
  TextOutW(d->hDC,left,d->rcItem.top,text,lstrlenW(text));
  if (d->itemState & ODS_FOCUS) DrawFocusRect(d->hDC, &d->rcItem);
  RestoreDC(d->hDC, saved);
}
static void db_draw_row(DRAWITEMSTRUCT *d) {
  if (d->CtlID == DB_CODE) {
    WCHAR line[512] = L"";
    if (d->itemID != (UINT)-1)
      SendMessageW(d->hwndItem, LB_GETTEXT, d->itemID, (LPARAM)line);
    bool markers = !debugger.history && lstrlenW(line) >= 3;
    db_marked_row(d, markers ? line+3 : line, markers && line[0] == '>', markers ? (char)line[1] : ' ');
    return;
  }
  bool selected = (d->itemState & ODS_SELECTED) != 0;
  COLORREF bg = selected ? GetSysColor(COLOR_HIGHLIGHT) :
                np_theme.dark ? NP_THEME_FIELD : GetSysColor(COLOR_WINDOW);
  COLORREF fg = selected ? GetSysColor(COLOR_HIGHLIGHTTEXT) :
                np_theme.dark ? NP_THEME_TEXT : GetSysColor(COLOR_WINDOWTEXT);
  int saved = SaveDC(d->hDC);
  SetDCBrushColor(d->hDC, bg);
  FillRect(d->hDC, &d->rcItem, (HBRUSH)GetStockObject(DC_BRUSH));
  if (d->itemID != (UINT)-1) {
    char line[256] = "";
    SendMessageA(d->hwndItem, LB_GETTEXT, d->itemID, (LPARAM)line);
    int n = (int)strcspn(line, " ");
    if ((d->CtlID == DB_RAM && !debugger.limit) || !strcmp(line, "No exposed registers")) n = 0;
    int x = d->rcItem.left + 2;
    SetBkMode(d->hDC, TRANSPARENT);
    SelectObject(d->hDC, listing_font);
    COLORREF muted = RGB((2*GetRValue(fg)+GetRValue(bg))/3,
                         (2*GetGValue(fg)+GetGValue(bg))/3,
                         (2*GetBValue(fg)+GetBValue(bg))/3);
    SetTextColor(d->hDC, selected ? fg : muted);
    TextOutA(d->hDC, x, d->rcItem.top, line, n);
    SIZE size;
    GetTextExtentPoint32A(d->hDC, line, n, &size);
    SetTextColor(d->hDC, fg);
    TextOutA(d->hDC, x + size.cx, d->rcItem.top, line+n, (int)strlen(line+n));
  }
  if (d->itemState & ODS_FOCUS) DrawFocusRect(d->hDC, &d->rcItem);
  RestoreDC(d->hDC, saved);
}

static void db_print_child(HWND child, HDC dc, int width, int height) {
  int id = GetDlgCtrlID(child);
  RECT area = {0, 0, width, height};
  if (id == DB_CODE || id == DB_RAM || id == DB_REGS) {
    FillRect(dc, &area, np_theme.dark ? np_theme.field : GetSysColorBrush(COLOR_WINDOW));
    int row_height = (int)SendMessage(child, LB_GETITEMHEIGHT, 0, 0);
    int count = (int)SendMessage(child, LB_GETCOUNT, 0, 0);
    int selected = (int)SendMessage(child, LB_GETCURSEL, 0, 0);
    int index = (int)SendMessage(child, LB_GETTOPINDEX, 0, 0);
    int scroll = GetScrollPos(child, SB_HORZ);
    RECT client;
    GetClientRect(child, &client);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, 1, 1, client.right+1, client.bottom+1);
    for (int y = 1; row_height > 0 && index < count && y < height; y += row_height, index++) {
      DRAWITEMSTRUCT row = {.CtlID = id, .itemID = index, .itemState = index == selected ? ODS_SELECTED : 0,
                            .hwndItem = child, .hDC = dc, .rcItem = {1-scroll,y,width,y+row_height}};
      db_draw_row(&row);
    }
    RestoreDC(dc, saved);
    FrameRect(dc, &area, GetSysColorBrush(COLOR_BTNSHADOW));
  } else if (id == DB_STATUS || id == DB_EDIT_LABEL || id == DB_FORMAT_LABEL) {
    char text[256];
    GetWindowTextA(child, text, sizeof text);
    DrawTextA(dc, text, -1, &area, DT_SINGLELINE | DT_NOPREFIX | (id == DB_FORMAT_LABEL ? DT_RIGHT : DT_LEFT));
  } else {
    SendMessage(child, WM_PRINT, (WPARAM)dc, PRF_NONCLIENT | PRF_CLIENT | PRF_CHILDREN | PRF_ERASEBKGND);
    if (id == DB_CODE || id == DB_STACK) FrameRect(dc, &area, GetSysColorBrush(COLOR_BTNSHADOW));
  }
}

static void db_render_preview(void) {
  RECT client;
  GetClientRect(debugger.window, &client);
  if (client.right <= 0 || client.bottom <= 0) return;
  HDC dc = debugger.paint_dc;
  if (!debugger.paint_bitmap || debugger.paint_width < client.right || debugger.paint_height < client.bottom) {
    HDC screen = GetDC(debugger.window);
    int width = max(client.right, debugger.paint_width), height = max(client.bottom, debugger.paint_height);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, width, height);
    ReleaseDC(debugger.window, screen);
    if (!bitmap) { db_end_preview(); return; }
    HBITMAP previous = SelectObject(dc, bitmap);
    if (debugger.paint_bitmap) DeleteObject(previous);
    else debugger.paint_original = previous;
    debugger.paint_bitmap = bitmap;
    debugger.paint_width = width;
    debugger.paint_height = height;
  }
  db_paint_panel(dc, client);
  for (HWND child = GetWindow(debugger.window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
    if (child == debugger.preview || !(GetWindowLong(child, GWL_STYLE) & WS_VISIBLE)) continue;
    RECT r;
    GetWindowRect(child, &r);
    MapWindowPoints(NULL, debugger.window, (POINT *)&r, 2);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
    SetViewportOrgEx(dc, r.left, r.top, NULL);
    db_print_child(child, dc, r.right-r.left, r.bottom-r.top);
    RestoreDC(dc, saved);
  }
  SetWindowPos(debugger.preview, HWND_TOP, 0, 0, client.right, client.bottom,
               SWP_NOACTIVATE | SWP_NOREDRAW | SWP_SHOWWINDOW | SWP_NOCOPYBITS);
  RedrawWindow(debugger.preview, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
}
static void db_begin_preview(void) {
  if (debugger.preview) return;
  debugger.paint_dc = CreateCompatibleDC(NULL);
  if (!debugger.paint_dc) return;
  debugger.preview = CreateWindowExA(WS_EX_NOACTIVATE, "NonpareilDragPreview", "",
                                     WS_CHILD, 0, 0, 0, 0, debugger.window, NULL, GetModuleHandle(NULL), NULL);
  if (debugger.preview) db_render_preview();
  else { DeleteDC(debugger.paint_dc); debugger.paint_dc = NULL; }
}

static void db_child(const char *type, const char *caption, int id, DWORD style) {
  HWND c = CreateWindowA(type, caption, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | style, 0, 0, 0, 0, debugger.window,
                         (HMENU)(INT_PTR)id, GetModuleHandle(NULL), NULL);
  SendMessage(c, WM_SETFONT, (WPARAM)(!strcmp(type, "LISTBOX") ? listing_font : ui_font), FALSE);
}
static HMENU db_menu(void) {
  HMENU menu = CreateMenu(), run = CreatePopupMenu(), bp = CreatePopupMenu(),
        trace = CreatePopupMenu(), inspect = CreatePopupMenu();
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)run, "&Execution");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)bp, "&Breakpoints");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)trace, "&Trace");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)inspect, "&Inspect");
  for (int i = 0; i < 6; i++) {
    char caption[64];
    snprintf(caption, sizeof caption, "%s\tF%d", db_actions[i].name, db_actions[i].key - VK_F1 + 1);
    AppendMenuA(run, MF_STRING, db_actions[i].id, caption);
  }
  AppendMenuA(run, MF_STRING, STEP_MULTIPLE, "Step multiple...");
  AppendMenuA(bp, MF_STRING, DB_TOGGLE, "Toggle at cursor\tF2");
  AppendMenuA(bp, MF_STRING, BREAKPOINTS, "Manage breakpoints...");
  AppendMenuA(trace, MF_STRING, TRACE_STEPS, "Instruction trace...");
  AppendMenuA(trace, MF_STRING, DB_HISTORY, "Last instructions");
  AppendMenuA(trace, MF_STRING, DB_TRANSFERS, "Calls and returns");
  AppendMenuA(trace, MF_STRING, DB_PROFILE, "Start new profile");
  AppendMenuA(trace, MF_STRING, DB_PROFILE_REPORT, "View profile...");
  return menu;
}
static void db_inspect_menu(void) {
  HMENU inspect = GetSubMenu(GetMenu(debugger.window), 3);
  while (GetMenuItemCount(inspect) > 0) DeleteMenu(inspect, 0, MF_BYPOSITION);
  AppendMenuA(inspect, MF_STRING, DB_PC, "Show program counter\tHome");
  AppendMenuA(inspect, MF_STRING, DB_FOLLOW, "Follow selected address\tEnter");
  AppendMenuA(inspect, MF_STRING | (debugger.history || sim_running(app->sim) ? MF_GRAYED : 0), DB_SET_PC, "Set PC at cursor");
  /* The HP-75's register view is the whole CPU; its raw fields are the
     emulator's saved state, not registers. */
  if (!np_capricorn(app))
    AppendMenuA(inspect, MF_STRING | (debugger.all_regs ? MF_CHECKED : 0), DB_ALL_REGS, "Show all CPU register fields");
  const struct { int id; const char *text; } tools[] = {
    {MEMORY, "RAM listing..."}, {USER_STACK, "User stack and registers..."},
    {PROGRAM_MEMORY, "Program memory..."}, {MEMORY_EDIT, "HP-41 memory editor..."}, {MODULE_PAGES, "ROM pages..."}
  };
  unsigned cap = np_capabilities(app);
  bool rule = false;
  for (size_t i = 0; i < ARRAYSIZE(tools); i++)
    if ((tools[i].id != MEMORY || np_debug_ram_limit(app)) && menu_capable(tools[i].id, NULL, cap)) {
      /* a separator only above tools there are: none on the HP-75 */
      if (!rule) AppendMenuA(inspect, MF_SEPARATOR, 0, NULL);
      rule = true;
      AppendMenuA(inspect, MF_STRING, tools[i].id, tools[i].text);
    }
}
static void db_profile_report(HWND owner) {
  char *text=np_debug_report_text(app,false,NP_DB_PROFILE,0,-1,false);
  if (text) {
    HWND frame=listing_open(owner,&debugger.profile_window,"Instruction profile",150,150,730,500,false,WS_HSCROLL|ES_AUTOHSCROLL);
    if (frame) SetDlgItemTextA(frame,1,text);
    free(text);
  }
}

static LRESULT CALLBACK db_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  HWND owner = GetWindow(w, GW_OWNER);
  switch (msg) {
  case WM_CREATE: {
    debugger.window = w;
    const char *groups[] = {"Code  (bank#address, hex)", "CPU registers  (hex)",
                            "Data memory  (register words)", "Hardware return addresses"};
    for (int i = 0; i < 4; i++) {
      db_child("STATIC", groups[i], DB_GROUP + i, 0);
      ShowWindow(db_control(DB_GROUP+i), SW_HIDE);
      db_child("LISTBOX", "", DB_CODE + i,
               WS_BORDER | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY |
                   LBS_NOINTEGRALHEIGHT | ((i <= 2) ? LBS_OWNERDRAWFIXED | LBS_HASSTRINGS : 0));
    }
    db_child(WC_TABCONTROLA, "", DB_CHIPS, WS_TABSTOP | TCS_SINGLELINE);
    for (int i = 0; i < 7; i++) {
      char caption[64];
      db_button_caption(i,caption,sizeof caption);
      db_child("BUTTON", caption, db_actions[i].id, WS_TABSTOP);
    }
    db_child("BUTTON", "Enable breakpoints", DB_ENABLE, BS_AUTOCHECKBOX | WS_TABSTOP);
    db_child("BUTTON", "<", DB_PREV, WS_TABSTOP);
    db_child("BUTTON", ">", DB_NEXT, WS_TABSTOP);
    db_child("COMBOBOX", "", DB_DEST, CBS_DROPDOWNLIST | WS_TABSTOP);
    SendMessageA(db_control(DB_DEST), CB_ADDSTRING, 0, (LPARAM)"Address (hex)");
    SendMessageA(db_control(DB_DEST), CB_ADDSTRING, 0, (LPARAM)"Page (decimal)");
    SendMessage(db_control(DB_DEST), CB_SETCURSEL, 0, 0);
    db_child("EDIT", "", DB_ADDRESS, WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL);
    SendMessage(db_control(DB_ADDRESS), EM_SETLIMITTEXT, 24, 0);  /* hex, or an HP-75 name */
    db_child("BUTTON", "Go", DB_GO, WS_TABSTOP);
    db_child("STATIC", "Format", DB_FORMAT_LABEL, SS_RIGHT);
    db_child("COMBOBOX", "", DB_FORMAT, CBS_DROPDOWNLIST | WS_TABSTOP);
    db_child("STATIC", "", DB_EDIT_LABEL, SS_NOPREFIX);
    db_child("EDIT", "", DB_VALUE, WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP);
    SendMessage(db_control(DB_VALUE), EM_SETLIMITTEXT, 32, 0);
    db_child("BUTTON", "Write", DB_WRITE, WS_TABSTOP);
    db_child("STATIC", "", DB_STATUS, SS_NOPREFIX);
    /* Size from the actual list-box font, including room for scrollbars. */
    int row = (int)SendMessage(db_control(DB_CODE), LB_GETITEMHEIGHT, 0, 0);
    int upper = DB_LINES * row + 28 + GetSystemMetrics(SM_CYHSCROLL);
    int lower = DB_RAM_LINES * row + 55 + GetSystemMetrics(SM_CYHSCROLL);
    debugger.vertical = (upper + 0.5) / (upper + lower);
    debugger.horizontal = 0.57;
    RECT frame = {0, 0, 910, upper + lower + 108};
    AdjustWindowRectEx(&frame, WS_OVERLAPPEDWINDOW, TRUE, WS_EX_CONTROLPARENT);
    MONITORINFO monitor = {sizeof monitor};
    GetMonitorInfo(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor);
    RECT area = monitor.rcWork;
    int width = min(frame.right - frame.left, area.right - area.left);
    int height = min(frame.bottom - frame.top, area.bottom - area.top);
    SetWindowPos(w, NULL, area.left + (area.right - area.left - width) / 2,
                 area.top + (area.bottom - area.top - height) / 2, width, height, SWP_NOZORDER);
    db_refresh();
    SetTimer(w, 1, 250, NULL);
    return 0;
  }
  case WM_MEASUREITEM: {
    MEASUREITEMSTRUCT *item = (MEASUREITEMSTRUCT *)lp;
    if (item->CtlType != ODT_LISTBOX) break;
    HDC dc = GetDC(w);
    HGDIOBJ old = SelectObject(dc, listing_font);
    TEXTMETRIC tm;
    GetTextMetrics(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(w, dc);
    item->itemHeight = tm.tmHeight;
    return TRUE;
  }
  case WM_DRAWITEM: {
    DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
    if (d->CtlID != DB_CODE && d->CtlID != DB_RAM && d->CtlID != DB_REGS) break;
    db_draw_row(d);
    return TRUE;
  }
  case WM_NOTIFY:
    if (((NMHDR *)lp)->idFrom == DB_CHIPS && ((NMHDR *)lp)->code == TCN_SELCHANGE && app) {
      debugger.chip = TabCtrl_GetCurSel(db_control(DB_CHIPS));
      db_refresh();
    }
    return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)lp)->ptMinTrackSize = (POINT){730, 365};
    return 0;
  case WM_SIZE:
    if (wp != SIZE_MINIMIZED) db_layout();
    return 0;
  case WM_SETCURSOR: {
    POINT pt;
    GetCursorPos(&pt);
    ScreenToClient(w, &pt);
    int bar = debugger.drag ? debugger.drag : db_bar(pt);
    if (LOWORD(lp) == HTCLIENT && bar) {
      SetCursor(LoadCursor(NULL, bar == 1 ? IDC_SIZEWE : IDC_SIZENS));
      return TRUE;
    }
    break;
  }
  case WM_LBUTTONDOWN: {
    POINT pt = {(short)LOWORD(lp), (short)HIWORD(lp)};
    debugger.drag = db_bar(pt);
    if (debugger.drag) { SetCapture(w); db_begin_preview(); }
    return 0;
  }
  case WM_MOUSEMOVE:
    if (debugger.drag) {
      RECT rc;
      GetClientRect(w, &rc);
      if (debugger.drag == 1)
        debugger.horizontal = (double)max(352, min((short)LOWORD(lp), rc.right - 150)) / rc.right;
      else
        debugger.vertical = (double)max(64, min((short)HIWORD(lp) - 47, rc.bottom - 202)) / (rc.bottom - 108);
      db_layout();
    }
    return 0;
  case WM_LBUTTONUP:
    if (GetCapture() == w) ReleaseCapture();
    return 0;
  case WM_SIZING:
    db_begin_preview();
    break;
  case WM_EXITSIZEMOVE:
    db_end_preview();
    return 0;
  case WM_CAPTURECHANGED:
    if (debugger.drag) db_end_preview();
    debugger.drag = 0;
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT client;
    GetClientRect(w, &client);
    db_paint_panel(dc, client);
    EndPaint(w, &ps);
    return 0;
  }
  case WM_TIMER:
    if (held_draft(w)) return 0;
    if (app && app->sim != debugger.sim)
      db_refresh();
    else {
      if (app && (np_rr_topology(app) != debugger.topology ||
                  (debugger.record && debugger.rom_version != debugger.record->rom_version))) db_refresh();
      if (app && sim_running(app->sim)) {
        db_memory(true);
        addr_t pc;
        if (!debugger.history && !debugger.browsing && np_debug_pc(app, &pc) &&
            (!debugger.count || pc != debugger.lines[0].addr ||
             sim_effective_rom_bank(app->sim, pc) != debugger.lines[0].bank)) {
          HWND list = db_control(DB_CODE);
          int previous_rows = (int)SendMessage(list, LB_GETCOUNT, 0, 0);
          SendMessage(list, WM_SETREDRAW, FALSE, 0);
          db_code(pc);
          SendMessage(list, WM_SETREDRAW, TRUE, 0);
          /* LISTBOX paints each text row opaquely. Erase exposed space
             only when the new listing has fewer rows. */
          InvalidateRect(list, NULL, SendMessage(list, LB_GETCOUNT, 0, 0) < previous_rows);
        }
      }
      db_status();
    }
    return 0;
  case WM_INITMENUPOPUP:
    if (app && (HMENU)wp == GetSubMenu(GetMenu(w), 1)) {
      HMENU bp = (HMENU)wp;
      while (GetMenuItemCount(bp) > 2) DeleteMenu(bp, 2, MF_BYPOSITION);
      sim_debug_record *r = debugger.record;
      if (!r) return 0;
      bool clock = sim_find_chip(app->sim, "Phineas clock", 0) != NULL;
      bool watch = calcdef_get_arch(sim_get_calcdef(app->sim)) == ARCH_CRICKET;
      for (unsigned i = 0; i < ARRAYSIZE(db_events); i++)
        if (i < 2 ? clock : watch)
          AppendMenuA(bp, MF_STRING | (r->event_mask & db_events[i].bit ? MF_CHECKED : 0),
                      DB_DEVICE_BASE+i, db_events[i].name);

    }
    if (app && (HMENU)wp == GetSubMenu(GetMenu(w), 3)) db_inspect_menu();
    if (app && (HMENU)wp == GetSubMenu(GetMenu(w), 2)) {
      sim_debug_record *r = debugger.record;
      ModifyMenuA((HMENU)wp, DB_PROFILE, MF_BYCOMMAND | MF_STRING, DB_PROFILE,
                  r && r->profiling ? "Stop profile" : "Start new profile");
      EnableMenuItem((HMENU)wp, DB_PROFILE_REPORT, MF_BYCOMMAND | (r && r->profile ? MF_ENABLED : MF_GRAYED));
    }
    return 0;
  case WM_COMMAND: {
    if (held_draft(w)) return 0;
    int id = LOWORD(wp), event = HIWORD(wp);
    if (!app)
      return 0;
    if (debugger.sim != app->sim) {
      db_refresh();
      return 0;
    }
    if ((id == DB_REGS || id == DB_RAM) && event == LBN_SELCHANGE) {
      db_select_value(id);
      return 0;
    }
    if (id == DB_CODE && event == LBN_SELCHANGE) { db_status(); return 0; }
    if (id == DB_CODE && event == LBN_DBLCLK)
      id = DB_FOLLOW;
    if (id >= DB_DEVICE_BASE && id < DB_ENABLE && debugger.record) {
      debugger.record->event_mask ^= db_events[id - DB_DEVICE_BASE].bit;
      return 0;
    }
    if (id == DB_ENABLE) {
      sim_breakpoints_enable(app->sim, IsDlgButtonChecked(w, DB_ENABLE) == BST_CHECKED);
      if (breakpoint_window) breakpoint_refresh(breakpoint_window);
      return 0;
    }
    if (id == DB_SET_PC && debugger.history) return 0;
    if ((id >= DB_RUN && id <= DB_FOLLOW) || id == DB_SET_PC) {
      db_execute(owner, id);
      return 0;
    }
    if (id == DB_ALL_REGS) {
      debugger.all_regs = !debugger.all_regs;
      db_refresh();
      return 0;
    }
    if (id == DB_HISTORY || id == DB_TRANSFERS) {
      debugger.transfers = id == DB_TRANSFERS;
      db_pause(owner);
      debugger.history = true;
      db_refresh();
      return 0;
    }
    if (id == DB_PROFILE) {
      if (debugger.record && debugger.record->profiling) {
        debugger.record->profiling = false;
        db_message("Profile stopped");
      } else if (sim_profile_start(app->sim)) {
        debugger.record = sim_record_open(app->sim);
        db_message("Profiling");
      } else db_message("Unable to allocate profile");
      db_status();
      return 0;
    }
    if (id == DB_PROFILE_REPORT) {
      db_profile_report(w);
      return 0;
    }
    if (id == DB_FORMAT && event == CBN_SELCHANGE) {
      debugger.format = (int)SendMessage(db_control(DB_FORMAT), CB_GETCURSEL, 0, 0);
      db_refresh();
      return 0;
    }
    if (id == DB_GO && np_capricorn(app)) {
      /* an address, a name (TOS, EDFILE, DISP), or a page 1-256 */
      char input[32], *end;
      GetWindowTextA(db_control(DB_ADDRESS), input, sizeof input);
      int dest = (int)SendMessage(db_control(DB_DEST), CB_GETCURSEL, 0, 0);
      bool page = dest == 1;
      unsigned address;
      unsigned long n = strtoul(input, &end, 10);
      if (dest == 3) {
        char note[256];
        np_debug_watch_command(app, input, note, sizeof note);
        db_message(note);
        db_status();
        return 0;
      }
      if (dest == 2) {
        if (!np_debug_resolve(app, input, &address)) {
          db_message("Enter a hex address or a known name");
        } else {
          debugger.history = false;
          debugger.browsing = true;
          debugger.count = 0;
          debugger.origin = address;
          db_refresh();
          char note[64];
          const char *name = np_capricorn_symbol(app, address);
          snprintf(note, sizeof note, "Code at %04X%s%s", address, *name ? "  " : "", name);
          db_message(note);
        }
        db_status();
        return 0;
      }
      if (page ? *end || n < 1 || n > 256 : !np_debug_resolve(app, input, &address)) {
        db_message(page ? "Enter a decimal page from 1 to 256" : "Enter a hex address or a known name");
      } else {
        if (page) address = (unsigned)(n - 1) << 8;
        debugger.memory = address & 0xff00;
        db_cancel_edit();
        db_memory(false);
        SendMessage(db_control(DB_RAM), LB_SETCURSEL, (address & 0xff) >> 4, 0);
        db_select_value(DB_RAM);
        char note[64];
        snprintf(note, sizeof note, "%04X", address);
        db_message(note);
      }
      db_status();
      return 0;
    }
    if (id == DB_GO) {
      char input[16], *end;
      GetWindowTextA(db_control(DB_ADDRESS), input, sizeof input);
      bool page = SendMessage(db_control(DB_DEST), CB_GETCURSEL, 0, 0) == 1;
      unsigned long n = strtoul(input, &end, page ? 10 : 16);
      unsigned pages = (debugger.limit + DB_RAM_LINES - 1) / DB_RAM_LINES;
      if (!isxdigit((unsigned char)input[0]) || *end ||
          (page ? n < 1 || n > pages : n >= debugger.limit)) {
        db_message(page ? "Enter a decimal page in the displayed range" : "Address outside data memory (hex)");
      } else {
        unsigned address = page ? (n - 1) * DB_RAM_LINES : n;
        debugger.memory = address / DB_RAM_LINES * DB_RAM_LINES;
        db_cancel_edit();
        db_memory(false);
        SendMessage(db_control(DB_RAM), LB_SETCURSEL, address - debugger.memory, 0);
        db_select_value(DB_RAM);
        db_message("");
      }
      db_status();
      return 0;
    }
    if ((id == DB_PREV || id == DB_NEXT) && np_capricorn(app)) {
      unsigned first = debugger.memory & 0xff00;
      if (id == DB_PREV && first) debugger.memory = first - 0x100;
      if (id == DB_NEXT && first < 0xff00) debugger.memory = first + 0x100;
      db_cancel_edit();
      db_memory(false);
      return 0;
    }
    if (id == DB_PREV || id == DB_NEXT) {
      if (id == DB_PREV && debugger.memory >= DB_RAM_LINES)
        debugger.memory -= DB_RAM_LINES;
      if (id == DB_NEXT && debugger.memory + DB_RAM_LINES < debugger.limit)
        debugger.memory += DB_RAM_LINES;
      db_cancel_edit();
      db_memory(false);
      return 0;
    }
    if (id == DB_WRITE && debugger.edit_list &&
        (debugger.stale_target || db_selection(debugger.edit_list) != debugger.edit_target ||
         debugger.topology != np_rr_topology(app))) return 0;
    if (id == DB_WRITE && debugger.edit_list && np_capricorn(app)) {
      char value[80];
      GetWindowTextA(db_control(DB_VALUE), value, sizeof value);
      int at = db_selection(DB_RAM);
      if (at >= 0 && np_debug_write_ram(app, at, value)) {
        SendMessage(db_control(DB_VALUE),EM_SETMODIFY,FALSE,0);
        db_message("Bytes written");
        debug_refresh();
        InvalidateRect(owner, NULL, FALSE);
      } else
        db_message("Write rejected: hex bytes, into RAM, while stopped");
      return 0;
    }
    if (id == DB_WRITE && debugger.edit_list) {
      char value[40];
      np_register_row row;
      GetWindowTextA(db_control(DB_VALUE), value, sizeof value);
      if (db_edit_row(debugger.edit_list, &row) && np_rr_write(app, &row, value)) {
        SendMessage(db_control(DB_VALUE),EM_SETMODIFY,FALSE,0);
        db_message("Value written");
        debug_refresh();
        InvalidateRect(owner, NULL, FALSE);
      } else {
        db_message("Write rejected: check the hexadecimal value and register range");
        db_status();
      }
      return 0;
    }
    switch (id) {
    case MEMORY:
    case TRACE_STEPS:
    case STEP_MULTIPLE:
    case BREAKPOINTS:
    case PROGRAM_MEMORY:
    case USER_STACK:
    case MEMORY_EDIT:
    case MODULE_PAGES:
      if (menu_capable(id, NULL, np_capabilities(app)))
        SendMessage(owner, WM_COMMAND, id, 0);
      return 0;
    }
    break;
  }
  case WM_CLOSE:
    if (!tool_may_close(w, NP_EDIT_DEBUGGER)) return 0;
    break;
  case WM_DESTROY:
    KillTimer(w, 1);
    db_end_preview();
    if (app) {
      sim_cancel_machine_run_to(app->sim);
      sim_debug_record *r = sim_record_current(app->sim);
      if (r && (r->event_mask || r->step_count || r->program_view || r->program_command || r->program_disabled)) r->profiling = false;
      else sim_record_close(app->sim);
    }
    memset(&debugger, 0, sizeof debugger);
    return 0;
  }
  return DefWindowProcA(w, msg, wp, lp);
}
static void db_show(HWND owner) {
  db_pause(owner);
  if (debugger.window) {
    ShowWindow(debugger.window, SW_RESTORE);
    SetForegroundWindow(debugger.window);
    db_refresh();
    return;
  }
  WNDCLASSA cls = {0};
  cls.hInstance = GetModuleHandle(NULL);
  cls.lpszClassName = "NonpareilDebugger";
  cls.lpfnWndProc = db_proc;
  cls.hIcon = (HICON)GetClassLongPtr(owner, GCLP_HICON);
  cls.hCursor = LoadCursor(NULL, IDC_ARROW);

  RegisterClassA(&cls);
  WNDCLASSA preview = cls;
  preview.lpszClassName = "NonpareilDragPreview";
  preview.lpfnWndProc = db_preview_proc;
  RegisterClassA(&preview);
  CreateWindowExA(WS_EX_CONTROLPARENT, cls.lpszClassName, "Internal Debugger",
                  WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 910, 740, owner,
                  db_menu(), cls.hInstance, NULL);
}
static bool db_shortcut(HWND w, const MSG *msg) {
  /* With no keyboard focus (for example, after Run disables its own
     button), Windows sends WM_SYSKEYDOWN to the active window. Bit 29
     distinguishes that case from an Alt shortcut. */
  if (msg->message != WM_KEYDOWN &&
      !(msg->message == WM_SYSKEYDOWN && !(msg->lParam & (1L << 29))))
    return false;
  for (unsigned i = 0; i < ARRAYSIZE(db_actions); i++) {
    if (msg->wParam == (WPARAM)db_actions[i].key) {
      SendMessage(w, WM_COMMAND, db_actions[i].id, 0);
      return true;
    }
  }
  return false;
}
static bool db_translate(MSG *msg) {
  HWND w = debugger.window;
  if (!w || (msg->hwnd != w && !IsChild(w, msg->hwnd)))
    return false;
  if (db_shortcut(w, msg))
    return true;
  if (msg->message == WM_KEYDOWN) {
    int id = 0;
    if (msg->hwnd == db_control(DB_CODE)) {
      if (msg->wParam == VK_HOME)
        id = DB_PC;
      if (msg->wParam == VK_RETURN)
        id = DB_FOLLOW;
    }
    if (msg->hwnd == db_control(DB_ADDRESS) && msg->wParam == VK_RETURN)
      id = DB_GO;
    if (msg->hwnd == db_control(DB_VALUE) && msg->wParam == VK_RETURN)
      id = DB_WRITE;
    if (id) {
      SendMessage(w, WM_COMMAND, id, 0);
      return true;
    }
  }
  return IsDialogMessage(w, msg) != 0;
}
