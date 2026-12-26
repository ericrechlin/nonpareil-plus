/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_DEBUG_VIEW_H
#define NP_DEBUG_VIEW_H
#include "app.h"
#include "debug_record.h"

typedef struct {
  bank_t bank;
  addr_t addr, next, target;
  bool call, jump, boundary;
  char words[40], mnemonic[240];
} np_instruction;
unsigned np_debug_code(np_app *app, addr_t origin, np_instruction *rows, unsigned capacity);
char np_debug_mark(np_app *app, bank_t bank, addr_t address);
const char *np_debug_symbol(np_app *app, bank_t bank, addr_t address);
enum np_debug_action {
  NP_DB_RUN,
  NP_DB_BREAK,
  NP_DB_INTO,
  NP_DB_OVER,
  NP_DB_OUT,
  NP_DB_CURSOR,
  NP_DB_BREAKPOINT,
  NP_DB_MASTER,
  NP_DB_SET_PC,
  NP_DB_PROFILE_RECORD,
  NP_DB_EVENT
};
void np_program_elapsed_text(sim_t *sim, char out[80]);
unsigned np_debug_actions(np_app *app, bool program, bool selected, bool has_rows);
bool np_debug_action(np_app *app, bool program, int action, unsigned scope, int address);
/* STEP is the number as the program listing writes it. */
typedef void (*np_debug_row_fn)(unsigned line, const char *step, const char *operation, const char *codes, void *context);
int np_debug_program_rows(np_app *app, unsigned program, np_debug_row_fn visit, void *context);
/* UTF-8, newline-delimited rows with tab-separated fields. Caller frees the result. */
enum np_debug_report {
  NP_DB_STATE,
  NP_DB_ROWS,
  NP_DB_CATALOG,
  NP_DB_MARKS,
  NP_DB_BROWSE,
  NP_DB_HISTORY,
  NP_DB_TRANSFERS,
  NP_DB_PROFILE,
  NP_DB_MEMORY,
  NP_DB_OPTIONS,
  NP_DB_HISTORY_ADDRESS,
  NP_DB_RETURNS,
  NP_DB_CHIPS,
  NP_DB_REGISTERS,
  NP_DB_FORMATS
};
char *np_debug_report_text(np_app *app, bool program, int report, unsigned scope, int selected, bool has_rows);
bool np_debug_record_mapped(np_app *app, const sim_history_entry *entry);
unsigned np_debug_stop_event(np_app *app);
unsigned np_debug_format_count(np_app *app);
const char *np_debug_chip_name(const chip_info_t *chip);
typedef void (*np_debug_register_fn)(int id, const char *label, const char *value, void *context);
void np_debug_registers(np_app *app, unsigned chip, bool all, int format,
                        np_debug_register_fn visit, void *context);
unsigned np_debug_ram_limit(np_app *app);
/* Bytes a memory page shows: 16 words, or 256 bytes on the HP-75. */
unsigned np_debug_memory_page(np_app *app);
/* A typed address: 1-4 hex digits, or on the HP-75 also a name (its symbols). */
bool np_debug_resolve(np_app *app, const char *text, unsigned *address);
/* Write watches (the HP-75 only): add one from text, clear them all, or
   list them; msg says what was armed, or why not. */
bool np_debug_watch(np_app *app, const char *text, char *msg, size_t size);
void np_debug_watch_clear(np_app *app);
void np_debug_watch_list(np_app *app, char *out, size_t size);
/* What the frontends call: "clear" clears; anything else arms a watch.
   The message ends with the watches now armed. */
bool np_debug_watch_command(np_app *app, const char *text, char *msg, size_t size);
void np_debug_word(uint64_t value, int digits, int format, char out[48]);
bool np_debug_write_ram(np_app *app, int address, const char *value);
#endif
