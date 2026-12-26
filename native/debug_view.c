/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "debug_view.h"
#include "proc_capricorn.h"
#include "debug_capricorn.h"
#include "register_rows.h"
#include "breakpoint.h"
#include "trace.h"
#include "v41_format.h"
#include "module_info.h"
#include "program_memory.h"
#include "program_listing.h"
#include "firmware.h"
#include "panamatik.h"
#include "program_translate.h"
#include "program_mnemonic_catalog.h"
#include "hp41_program.h"
#include <stdarg.h>
#include <ctype.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t cpu_value(np_app *app, const char *name, int index) {
  chip_t *cpu = sim_get_next_chip(app->sim, NULL);
  int reg = sim_find_register(app->sim, cpu, (char *)name);
  uint64_t value = 0;
  if (reg >= 0)
    sim_read_register(app->sim, cpu, reg, index, &value);
  return value;
}
char np_debug_mark(np_app *app, bank_t bank, addr_t address) {
  char wildcard = ' ';
  for (int i = 0; i < sim_breakpoint_count(app->sim); i++) {
    int b;
    addr_t a;
    bool enabled;
    if (!sim_breakpoint_get(app->sim, i, &a, &b, &enabled) || a != address)
      continue;
    char mark = enabled ? '*' : '-';
    if (b == (int)bank)
      return mark;
    if (b == SIM_BP_ANY_BANK)
      wildcard = mark;
  }
  return wildcard;
}
const char *np_debug_symbol(np_app *app, bank_t bank, addr_t address) {
  static char symbol[80];
  if (np_capricorn(app))
    return np_capricorn_symbol(app, address);
  if (np_module_symbol(app, bank, address, symbol, sizeof symbol))
    return symbol;
  const char *s = NULL;
  if (bank == 0 && address < 0x3000 && calcdef_get_platform(sim_get_calcdef(app->sim)) == PLATFORM_COCONUT)
    np_breakpoint_label(address, &s);
  return s ? s : "";
}
unsigned np_debug_code(np_app *app, addr_t at, np_instruction *rows, unsigned capacity) {
  if (np_capricorn(app))
    return np_capricorn_code(app, at, rows, capacity);
  addr_t pc = 0, mask = 0, delayed = 0;
  np_debug_pc(app, &pc);
  arch_t arch = calcdef_get_arch(sim_get_calcdef(app->sim));
  bool live = at == pc;
  bool clear = live && !cpu_value(app, "carry", 0);
  inst_state_t state = live ? (inst_state_t)cpu_value(app, "inst_state", 0) : inst_normal;
  if (live && cpu_value(app, "del_rom_flag", 0)) {
    mask = arch == ARCH_CLASSIC ? 0x700 : 0xf00;
    delayed = (addr_t)cpu_value(app, "del_rom", 0) << 8;
  }
  if (live && cpu_value(app, "del_group_flag", 0)) {
    mask |= 0x800;
    delayed |= (addr_t)cpu_value(app, "del_group", 0) << 11;
  }
  unsigned count = 0;
  for (unsigned i = 0; i < capacity; i++) {
    bank_t bank = sim_effective_rom_bank(app->sim, at), decode_bank = bank, target_bank = bank;
    rom_word_t word;
    if (!sim_read_rom(app->sim, bank, at, &word))
      break;
    np_instruction *r = &rows[count++];
    *r = (np_instruction){.addr = at, .bank = bank, .boundary = state == inst_normal};
    flow_type_t flow = flow_no_branch;
    char format[160] = "", mnemonic[220], words[16];
    snprintf(words, sizeof words, "%03X", word);
    if (!sim_disassemble(app->sim, 0, &decode_bank, &at, &state, &clear, &mask, &delayed, &flow, &target_bank,
                         &r->target, format, sizeof format)) {
      snprintf(mnemonic, sizeof mnemonic, "(raw word)");
      at = (r->addr + 1) & 0xffff;
      state = inst_normal;
    } else {
      r->call = flow == flow_subroutine_call;
      r->jump = flow_type_info[flow].has_target;
      bool indirect = r->addr == pc && sim_debug_live_target(app->sim, &r->target);
      r->jump |= indirect;
      if (r->jump) {
        char target[100];
        const char *name = np_debug_symbol(app, sim_effective_rom_bank(app->sim, r->target), r->target);
        snprintf(target, sizeof target, "%u#%04X%s%s%s", sim_effective_rom_bank(app->sim, r->target) + 1,
                 r->target, *name ? " [" : "", name, *name ? "]" : "");
        if (strstr(format, "%s"))
          snprintf(mnemonic, sizeof mnemonic, format, target);
        else if (indirect)
          snprintf(mnemonic, sizeof mnemonic, "%s -> %s", format, target);
        else
          snprintf(mnemonic, sizeof mnemonic, "%s", format);
      } else
        snprintf(mnemonic, sizeof mnemonic, "%s", format);
      if (at == ((r->addr + 2) & 0xffff) && sim_read_rom(app->sim, bank, (r->addr + 1) & 0xffff, &word))
        snprintf(words + 3, sizeof words - 3, " %03X", word);
    }
    r->next = at;
    snprintf(r->words, sizeof r->words, "%s", words);
    snprintf(r->mnemonic, sizeof r->mnemonic, "%s", mnemonic);
  }
  return count;
}

static addr_t return_address(np_app *app, int age) {
  arch_t arch = calcdef_get_arch(sim_get_calcdef(app->sim));
  if (arch == ARCH_CAPRICORN)
    return capricorn_return_address(app->sim, age);
  if (arch == ARCH_CLASSIC) {
    addr_t pc;
    np_debug_pc(app, &pc);
    return (pc & ~0xffu) | cpu_value(app, "ret_pc", 0);
  }
  int index = arch == ARCH_NUT ? age : (cpu_value(app, "sp", 0) + 1 - age) & 1;
  return cpu_value(app, "stack", index);
}

void np_program_elapsed_text(sim_t *sim, char out[80]) {
  uint64_t us, cycles;
  sim_program_time_read(sim, &us, &cycles);
  snprintf(out, 80, "%llu.%03u ms (%llu cycles)", (unsigned long long)(us / 1000),
           (unsigned)(us % 1000), (unsigned long long)cycles);
}

static bool executing(np_app *app, bool program) {
  sim_debug_record *r = sim_record_current(app->sim);
  return sim_running(app->sim) && (!program || (r && r->program_executing));
}

unsigned np_debug_actions(np_app *app, bool program, bool selected, bool has_rows) {
  sim_t *sim = app->sim;
  if (program && (!sim_debug_user_step_limit(sim) || np_lp_present(sim)))
    return 0;
  unsigned mask = 1u << NP_DB_MASTER;
  if (selected)
    mask |= 1u << NP_DB_BREAKPOINT;
  if (executing(app, program))
    return (program ? mask : 1u << NP_DB_MASTER) | (1u << NP_DB_BREAK);
  if (program && !has_rows)
    return mask;
  mask |= 1u << NP_DB_RUN;
  if (!program) {
    arch_t arch = calcdef_get_arch(sim_get_calcdef(sim));
    hp75_t *hp75 = arch == ARCH_CAPRICORN ? capricorn_machine(sim) : NULL;
    if ((arch == ARCH_NUT && !cpu_value(app, "awake", 0)) ||
        (arch == ARCH_CRICKET && cpu_value(app, "sleeping", 0)) ||
        (hp75 && (hp75->light_sleep || hp75->deep_sleep)))
      return mask | (selected << NP_DB_CURSOR);
  }
  mask |= (1u << NP_DB_INTO) | (1u << NP_DB_OVER);
  if (program ? sim_program_has_return(sim) : return_address(app, 0) != 0)
    mask |= 1u << NP_DB_OUT;
  return mask | (selected << NP_DB_CURSOR);
}

static unsigned available_events(np_app *app) {
  if (calcdef_get_arch(sim_get_calcdef(app->sim)) == ARCH_CRICKET)
    return SIM_WATCH_ALARM | SIM_WATCH_WAKE;
  return sim_find_chip(app->sim, "Phineas clock", 0) ? SIM_TIMER_ALARM | SIM_TIMER_INTERVAL : 0;
}

bool np_debug_action(np_app *app, bool program, int action, unsigned scope, int address) {
  if (!app || action < NP_DB_RUN || action > NP_DB_EVENT)
    return false;
  sim_t *sim = app->sim;
  sim_debug_record *r = program ? sim_program_open(sim) : sim_record_open(sim);
  if (!r || (program && !r->step_firmware))
    return false;
  sim_program_position target = {scope, address};
  if (!program && action == NP_DB_SET_PC)
    return address >= 0 && sim_debug_set_pc(sim, scope, address);
  if (!program && action == NP_DB_PROFILE_RECORD) {
    if (address)
      return sim_profile_start(sim);
    r->profiling = false;
    return true;
  }
  if (!program && action == NP_DB_EVENT && scope && !(scope & ~available_events(app))) {
    if (address)
      r->event_mask |= scope;
    else
      r->event_mask &= ~scope;
    return true;
  }
  if (action > NP_DB_MASTER)
    return false;
  if (action == NP_DB_MASTER) {
    if (program)
      r->program_disabled = !address;
    else
      sim_breakpoints_enable(sim, address != 0);
    return true;
  }
  if (!(np_debug_actions(app, program, address >= 0, true) & (1u << action)))
    return false;
  if (action <= NP_DB_CURSOR && action != NP_DB_BREAK)
    r->command_cycle = sim_get_cycle_count(sim);
  if (action == NP_DB_BREAK) {
    np_release(app);
    sim_stop(sim);
    return true;
  }
  if (action == NP_DB_BREAKPOINT)
    return program ? sim_program_cycle(sim, target) : np_breakpoint_cycle(app, scope, address) >= 0;
  if (program) {
    static const sim_program_command commands[] = {SIM_PROGRAM_RUN,  SIM_PROGRAM_RUN, SIM_PROGRAM_INTO,
                                                   SIM_PROGRAM_OVER, SIM_PROGRAM_OUT, SIM_PROGRAM_CURSOR};
    return np_program_debug_execute(app, commands[action], target);
  }
  addr_t pc = 0;
  np_debug_pc(app, &pc);
  if (action == NP_DB_CURSOR) {
    if ((addr_t)address != pc || scope != sim_effective_rom_bank(sim, pc))
      sim_run_to(sim, scope, address);
  } else if (action == NP_DB_RUN)
    sim_debug_resume(sim);
  else if (action == NP_DB_OUT) {
    addr_t ret = return_address(app, 0);
    sim_debug_until_return(sim, sim_effective_rom_bank(sim, ret), ret);
  } else {
    np_instruction instruction;
    bool call = action == NP_DB_OVER && np_debug_code(app, pc, &instruction, 1) && instruction.call;
    bank_t caller_bank = call ? sim_effective_rom_bank(sim, instruction.next) : 0;
    if (!np_debug_steps(app, 1))
      return false;
    if (call && r->pending.flow == SIM_FLOW_CALL && !sim_breakpoint_matches_current(sim))
      sim_debug_until_return(sim, caller_bank, instruction.next);
  }
  return true;
}

/* HP-41 display text and catalogue names are calculator bytes. Escape
 * separators from user labels before crossing the line-oriented UI bridge. */
static void display_utf8(const char *bytes, char *out, size_t size) {
  size_t n = 0;
  for (const unsigned char *p = (const unsigned char *)bytes; *p && n + 2 < size; p++) {
    if (*p >= 128) {
      out[n++] = 0xc0 | (*p >> 6);
      out[n++] = 0x80 | (*p & 63);
    } else
      out[n++] = *p < 32 ? ' ' : *p;
  }
  out[n] = 0;
}

int np_debug_program_rows(np_app *app, unsigned program, np_debug_row_fn visit, void *ctx) {
  np_progmem_catalog_kind kind = np_progmem_catalog_for(app);
  const char *model = np_firmware_listing_model(app);
  if (kind == NP_PROGMEM_HP41_CATALOG && program < NP_HP41_ROM_PROGRAM) {
    np_hp41_listing *listing = malloc(sizeof *listing);
    if (!listing)
      return -1;
    uint8_t bytes[8192];
    int count = np_hp41_read_program_with_bytes(app, program, listing, bytes, sizeof bytes);
    int longest = 0;
    for (int i = 0; i < count; i++)
      if (listing->step[i].length > longest)
        longest = listing->step[i].length;
    char *codes = calloc((size_t)longest * 3 + 1, 1);
    if (!codes)
      count = -1;
    for (int i = 0; i < count; i++) {
      np_hp41_step *step = &listing->step[i];
      char name[256], shown[24];
      np_listing_step_number(shown, sizeof shown, model, 0, step->number, count);
      for (int j = 0; j < step->length; j++)
        sprintf(codes + 3 * j, "%02X%s", bytes[step->offset + j], j + 1 < step->length ? " " : "");
      display_utf8(step->display, name, sizeof name);
      visit(step->number, shown, name, codes, ctx);
    }
    free(codes);
    free(listing);
    return count;
  }
  char *rows = program >= NP_HP41_ROM_PROGRAM ? np_hp41_rom_listing_codes(app->sim, program, true)
               : kind                         ? np_progmem_view(app, program)
                      : np_program_debug_readback(app, sim_debug_user_step_limit(app->sim));
  if (!rows)
    return -1;
  /* The steps that count for the width of the number, as in Program Memory. */
  const char *filler_name = NULL, *filler = np_progmem_filler(model, &filler_name);
  int total = 0, lines = 0;
  for (const char *line = rows; *line; line += strcspn(line, "\n"), line += *line == '\n') {
    const char *codes = line + strspn(line, "0123456789");
    codes += strspn(codes, " ");
    size_t length = filler ? strlen(filler) : 0;
    lines++;
    if (!filler || strncmp(codes, filler, length) || (codes[length] && codes[length] != '\n'))
      total = lines;
  }
  int count = 0;
  char previous[64] = "", *save;
  for (char *line = strtok_r(rows, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
    if (kind == NP_PROGMEM_HP95C_SLOTS && line[1] == '-')
      line += 2;
    char *codes, shown[24];
    long number = strtol(line, &codes, 10);
    if (number <= 0 || codes == line)
      continue;
    while (*codes == ' ')
      codes++;
    char name[256] = "";
    if (kind == NP_PROGMEM_HP41_CATALOG) {
      char *bytes = strrchr(codes, '\t');
      if (bytes)
        *bytes++ = 0;
      display_utf8(codes, name, sizeof name);
      codes = bytes ? bytes : "";
    } else {
      char copy[64], *token_save;
      snprintf(copy, sizeof copy, "%s", codes);
      np_progmem_step step = {0};
      for (char *t = strtok_r(copy, " ,", &token_save); t; t = strtok_r(NULL, " ,", &token_save)) {
        if (!strcmp(t, "u"))
          step.user = true;
        else if (step.count < NP_PROG_MAX_CODES)
          snprintf(step.code[step.count++], sizeof step.code[0], "%s", t);
      }
      if (kind == NP_PROGMEM_HP95C_SLOTS) {
        np_prog_step stored = {.count = step.count};
        for (int i = 0; i < step.count; i++)
          snprintf(stored.code[i], sizeof stored.code[i], "%s", step.code[i]);
        np_hp95c_label(&stored, name);
      } else if (kind == NP_PROGMEM_HP65_MEMORY && filler && !strcmp(codes, filler)) {
        snprintf(name, sizeof name, "%s", filler_name); /* NOP without its g, as in Program Memory */
      } else if (strcmp(np_active_model(app), "55") ||
                 !np_progmem_hp55_shift_label(codes, previous, name, sizeof name))
        np_progmem_mnemonic_label(np_active_model(app), &step, name, sizeof name);
      snprintf(previous, sizeof previous, "%s", codes);
    }
    np_listing_step_number(shown, sizeof shown, model, kind == NP_PROGMEM_HP95C_SLOTS ? (char)('A' + program) : 0,
                           (int)number, total);
    visit(number, shown, name, codes, ctx);
    count++;
  }
  free(rows);
  return count;
}

unsigned np_debug_ram_limit(np_app *app) {
  calcdef_t *def = sim_get_calcdef(app->sim);
  /* the Capricorn's 64 KB address space, as bytes */
  if (calcdef_get_arch(def) == ARCH_CAPRICORN)
    return capricorn_machine(app->sim) && capricorn_reg(app->sim)->rom_ok ? 0x10000 : 0;
  /* Classic allocates compatibility backing even on the RAM-less 35/80. */
  if (calcdef_get_arch(def) == ARCH_CLASSIC)
    return calcdef_data_limit(def);
  unsigned limit = sim_get_max_ram_addr(app->sim);
  if (calcdef_get_arch(def) == ARCH_NUT) {
    uint64_t word;
    while (limit && !sim_read_ram(app->sim, limit - 1, &word))
      limit--;
  }
  return limit;
}
/* Keep every digit visible, including padding, signs and non-BCD values. */
void np_debug_word(uint64_t value, int digits, int format, char out[48]) {
  char raw[17];
  snprintf(raw, sizeof raw, "%0*llX", digits, (unsigned long long)value);
  int n = 0;
  for (int i = 0; i < digits; i++) {
    bool space = format == 1 || (format == 2 && i % 2 == 0) ||
                 (format == 3 && digits == 14 && (i == 1 || i == 11 || i == 12));
    if (i && space)
      out[n++] = ' ';
    out[n++] = raw[i];
  }
  if (format == 4) {
    out[n++] = ' ';
    out[n++] = '|';
    for (int i = digits / 2 - 1; i >= 0; i--) {
      unsigned c = (value >> (8 * i)) & 255;
      out[n++] = c >= 32 && c < 127 ? (char)c : '.';
    }
    out[n++] = '|';
  }
  out[n] = 0;
}
static int db_profile_order(const void *left, const void *right) {
  const sim_profile_entry *a = left, *b = right;
  if (a->cycles != b->cycles)
    return a->cycles > b->cycles ? -1 : 1;
  if (a->port != b->port)
    return a->port - b->port;
  if (a->bank != b->bank)
    return a->bank - b->bank;
  return (int)a->address - (int)b->address;
}
static char *profile_report(sim_debug_record *r) {
  if (!r || !r->profile)
    return strdup("No recorded profile");
  size_t count = r->profile_count;
  sim_profile_entry *rows = calloc(count + 1, sizeof *rows);
  size_t cap = 256 + count * 160;
  char *text = malloc(cap);
  if (rows && text) {
    size_t n = 0;
    for (unsigned i = 0; i < SIM_PROFILE_SLOTS; i++)
      if (r->profile[i].instructions)
        rows[n++] = r->profile[i];
    qsort(rows, count, sizeof *rows, db_profile_order);
    size_t pos = snprintf(text, cap,
                          "%s  |  %zu addresses  |  %llu sleep ticks\r\n"
                          "Bank#PC    Instructions       Cycles  Module\r\n",
                          r->profiling      ? "Recording"
                          : r->profile_stop ? r->profile_stop
                                            : "Stopped",
                          count, (unsigned long long)r->sleep_ticks);
    for (size_t i = 0; i < count; i++) {
      sim_profile_entry *p = &rows[i];
      char module[96] = "Built-in";
      if (p->port)
        snprintf(module, sizeof module, "Port %d  %s", p->port, r->modules[p->port]);
      pos += snprintf(text + pos, cap - pos, "%u#%04X  %14llu %12llu  %s\r\n", p->bank + 1, p->address,
                      (unsigned long long)p->instructions, (unsigned long long)p->cycles, module);
    }
  } else {
    free(text);
    text = NULL;
  }
  free(rows);
  return text;
}

typedef struct {
  char *data;
  size_t used, capacity;
  bool failed;
} report_buffer;
static void append(report_buffer *b, const char *format, ...) {
  if (b->failed)
    return;
  va_list args;
  va_start(args, format);
  int n = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (n < 0) {
    b->failed = true;
    return;
  }
  size_t need = b->used + n + 1;
  if (need > b->capacity) {
    size_t capacity = need * 2;
    char *data = realloc(b->data, capacity);
    if (!data) {
      b->failed = true;
      return;
    }
    b->data = data;
    b->capacity = capacity;
  }
  va_start(args, format);
  vsnprintf(b->data + b->used, b->capacity - b->used, format, args);
  va_end(args);
  b->used += n;
}
static void program_row(unsigned line, const char *step, const char *op, const char *codes, void *ctx) {
  append(ctx, "%u\t%s\t%s\t%s\t1\n", line, step, op, codes);
}
static void catalog_entry(unsigned key, const char *name, void *ctx) {
  char utf8[180];
  display_utf8(name, utf8, sizeof utf8);
  if (key >= NP_HP41_ROM_PROGRAM)
    append(ctx, "%u\t%s (ROM %u#%04X)\n", key, utf8, key / NP_HP41_ROM_PROGRAM, key & 0xffff);
  else
    append(ctx, "%u\t%s\n", key, utf8);
}
unsigned np_debug_format_count(np_app *app) {
  calcdef_t *def = sim_get_calcdef(app->sim);
  return calcdef_get_arch(def) == ARCH_CRICKET ? 3 : calcdef_get_platform(def) == PLATFORM_COCONUT ? 5 : 4;
}
const char *np_debug_chip_name(const chip_info_t *chip) {
  switch (chip->type) {
  case CHIP_NUT_CPU: case CHIP_CLASSIC_CTC: case CHIP_CLASSIC_ARC: case CHIP_CRICKET_ACT:
  case CHIP_SPICE_ACT: case CHIP_WOODSTOCK_ACT: return "CPU";
  case CHIP_COCONUT_LCD: case CHIP_VOYAGER_R2D2: return "LCD";
  case CHIP_PHINEAS: return "Clock";
  case CHIP_HELIOS: case CHIP_WOODSTOCK_PICK: return "Printer";
  case CHIP_HYSTER: case CHIP_WOODSTOCK_CRC: return "Card Reader";
  case CHIP_BLINKY: return "Infrared";
  case CHIP_GRAPENUTS: return "HP-IL";
  case CHIP_CHESHIRE: return "Wand";
  case CHIP_HEPAX: return "HEPAX";
  case CHIP_CLASSIC_CLOCK_DRIVER: return "Clock Driver";
  case CHIP_CLASSIC_ANODE_DRIVER: return "Anode Driver";
  case CHIP_CLASSIC_CATHODE_DRIVER: case CHIP_WOODSTOCK_CATHODE_DRIVER_12:
  case CHIP_WOODSTOCK_CATHODE_DRIVER_14: return "Cathode Driver";
  case CHIP_WOODSTOCK_ROM_ANODE_DRIVER: return "ROM / Anode";
  case CHIP_CLASSIC_ROM: case CHIP_CRICKET_ROM: case CHIP_NUT_ROM: return "ROM";
  case CHIP_CLASSIC_RAM: case CHIP_WOODSTOCK_RAM: case CHIP_NUT_RAM: return "RAM";
  case CHIP_WOODSTOCK_ROM_RAM: return "ROM / RAM";
  case CHIP_CLASSIC_PROGRAM_MEMORY: return "Program Memory";
  default: return chip->name;
  }
}
void np_debug_registers(np_app *app, unsigned chip_index, bool all, int format,
                        np_debug_register_fn visit, void *context) {
  chip_t *chip = np_rr_chip(app, chip_index);
  if (!chip) return;
  if (chip_index || all) {
    for (int reg = 0; reg < sim_get_reg_count(app->sim, chip); reg++) {
      const reg_info_t *info = sim_get_register_info(app->sim, chip, reg);
      for (int i = 0; i < info->array_element_count; i++) {
        char label[96], value[48];
        uint64_t v;
        if (info->array_element_count > 1) snprintf(label, sizeof label, "%s[%d]", info->name, i);
        else snprintf(label, sizeof label, "%s", info->name);
        if (!sim_read_register(app->sim, chip, reg, i, &v)) strcpy(value, "unavailable");
        else if (info->element_bits == 56 || info->element_bits == 48) np_debug_word(v, info->element_bits / 4, format, value);
        else snprintf(value, sizeof value, "%0*llX", (info->element_bits + 3) / 4, (unsigned long long)v);
        visit(reg | (i << 16), label, value, context);
      }
    }
    return;
  }
  if (np_capricorn(app)) {
    np_capricorn_registers(app, visit, context);
    return;
  }
  chip_t *cpu = chip;
  arch_t arch = calcdef_get_arch(sim_get_calcdef(app->sim));
  unsigned limit = np_debug_ram_limit(app);
  static const char *const classic[] = {
      "a",        "b", "c",     "d",     "e",   "f",  "m",
      "p",        "s", "carry", "group", "rom", "pc", "display_enable",
      "ram_addr", NULL};
  static const char *const act[] = {
      "a", "b", "c", "y",     "z",       "t",  "m1",       "m2",
      "p", "f", "s", "carry", "decimal", "pc", "ram_addr", "display_enable",
      NULL};
  static const char *const nut[] = {
      "a",     "b",       "c",  "m",        "n",  "g",        "p",       "q",       "q_sel", "s",
      "carry", "decimal", "fo", "ext_flag", "pc", "ram_addr", "key_buf", "pf_addr", NULL};
  static const char *const cricket[] = {"a",     "b",  "c",        "d",          "m", "dsp",
                                        "cl",    "sw", "al",       "p",          "f", "s",
                                        "carry", "pc", "rom_page", "display_on", "sleeping", NULL};
  const char *const *names = arch == ARCH_CLASSIC   ? classic
                             : arch == ARCH_NUT     ? nut
                             : arch == ARCH_CRICKET ? cricket
                                                    : act;
  for (; *names; names++) {
    const char *name = *names;
    if (!strcmp(name, "ram_addr") && !limit)
      continue;
    if (!strcmp(name, "pf_addr") && !(np_capabilities(app) & NP_CAP_HP41))
      continue;
    int reg = sim_find_register(app->sim, cpu, (char *)name);
    uint64_t value;
    if (reg < 0 || !sim_read_register(app->sim, cpu, reg, 0, &value))
      continue;
    const reg_info_t *info = sim_get_register_info(app->sim, cpu, reg);
    const char *label = name, *detail = "";
    if (!strcmp(name, "q_sel")) {
      label = "pointer";
      detail = value ? "  (Q)" : "  (P)";
    }
    if (!strcmp(name, "decimal"))
      detail = value ? "  (decimal)" : "  (hex)";
    if (!strcmp(name, "ext_flag"))
      label = "FI";
    if (!strcmp(name, "s"))
      label = "ST";
    char word[64];
    if (info->element_bits == 56 || info->element_bits == 48)
      np_debug_word(value, info->element_bits / 4, format, word);
    else
      snprintf(word, sizeof word, "%0*llX%s", (info->element_bits + 3) / 4, (unsigned long long)value, detail);
    if (!strcmp(name, "s") || !strcmp(name, "ext_flag")) {
      char bits[24];
      np_v41_bits((unsigned)value, info->element_bits - 1, 0, bits);
      snprintf(word, sizeof word, "%0*llX  %s", (info->element_bits + 3) / 4,
               (unsigned long long)value, bits);
    }
    visit(reg, label, word, context);
  }
  char bk[64];
  if (calcdef_get_platform(sim_get_calcdef(app->sim)) == PLATFORM_COCONUT &&
      np_v41_bk(app, bk, sizeof bk)) {
    visit(-1, "BK", bk + 4, context);
  }
}
static void return_row(int id, const char *label, const char *value, void *context) {
  (void)id;
  append(context, "%s  %s\n", label, value);
}
static void register_report(int id, const char *label, const char *value, void *context) {
  append(context, "%d\t%s\t%s\n", id, label, value);
}
char *np_debug_report_text(np_app *app, bool program, int report, unsigned scope, int selected, bool has_rows) {
  if (!app)
    return NULL;
  sim_t *sim = app->sim;
  if (report == NP_DB_FORMATS) {
    char count[8];
    snprintf(count, sizeof count, "%u", np_debug_format_count(app));
    return strdup(count);
  }
  if (report == NP_DB_CHIPS || report == NP_DB_REGISTERS) {
    report_buffer b = {0};
    if (report == NP_DB_CHIPS) {
      for (chip_t *c = sim_get_next_chip(sim, NULL); c; c = sim_get_next_chip(sim, c))
        append(&b, "%s\n", np_debug_chip_name(sim_get_chip_info(sim, c)));
    } else
      np_debug_registers(app, scope, has_rows, selected, register_report, &b);
    if (b.failed) { free(b.data); return NULL; }
    return b.data ? b.data : strdup("");
  }
  sim_debug_record *r = program ? sim_program_open(sim) : sim_record_open(sim);
  if (!r || (program && !sim_debug_user_step_limit(sim)))
    return NULL;
  if (program && r->step_firmware)
    r->program_view = true;
  report_buffer b = {0};
  addr_t pc = 0;
  np_debug_pc(app, &pc);
  bank_t bank = sim_effective_rom_bank(sim, pc);
  if (report == NP_DB_STATE) {
    uint64_t cycles = sim_get_cycle_count(sim);
    const char *reason = "";
    if (!sim_running(sim)) {
      if (program && r->program_stopped && !r->program_disabled &&
          sim_program_breakpoint(sim, r->current_step) == 1)
        reason = "Breakpoint hit";
      if (!program && sim_breakpoint_matches_current(sim))
        reason = "Breakpoint hit";
      if (!program && r->stop_reason)
        reason = r->stop_reason;
    }
    sim_program_position here = program ? sim_program_display_position(sim) : (sim_program_position){bank, pc};
    uint64_t version = program ? sim_program_storage_version(sim) : r->rom_version;
    append(&b, "%u\t%u\t%llu\t%u\t%d\t%d\t%llu\t%llu\t%llu\t%s", here.program, here.number,
           (unsigned long long)version, np_debug_actions(app, program, selected >= 0, has_rows),
           program ? !r->program_disabled : sim_breakpoints_enabled(sim), executing(app, program),
           (unsigned long long)sim_debug_stop_count(sim), (unsigned long long)cycles,
           (unsigned long long)(cycles >= r->command_cycle ? cycles - r->command_cycle : 0), reason);
    if (program) {
      char elapsed[80];
      np_program_elapsed_text(sim, elapsed);
      append(&b, "\t%s", elapsed);
    } else if (np_capricorn(app)) {
      /* where the PC is, as the listing shows it, and its name */
      char where[16];
      np_capricorn_location(app, pc, where, sizeof where);
      const char *name = np_capricorn_symbol(app, pc);
      append(&b, "\t%s%s%s", where, *name ? " " : "", name);
    } else {
      append(&b, "\t%u#%04X", bank + 1, pc);
    }
  } else if (report == NP_DB_ROWS && program) {
    if (np_debug_program_rows(app, scope, program_row, &b) < 0)
      b.failed = true;
  } else if (report == NP_DB_ROWS || report == NP_DB_BROWSE) {
    np_instruction rows[20];
    unsigned count = np_debug_code(app, report == NP_DB_BROWSE ? scope : pc, rows, 20);
    for (unsigned i = 0; i < count; i++) {
      np_instruction *v = rows + i;
      char location[16];
      if (np_capricorn(app))
        np_capricorn_location(app, v->addr, location, sizeof location);
      else
        snprintf(location, sizeof location, "%u#%04X", v->bank + 1, v->addr);
      append(&b, "%u\t%s\t%s %s\t%s\t%d\t%u\t%c\t%d\n", v->addr, location, v->mnemonic,
             np_debug_symbol(app, v->bank, v->addr), v->words, v->boundary, v->bank,
             np_debug_mark(app, v->bank, v->addr), v->jump ? (int)v->target : -1);
    }
  } else if (report == NP_DB_CATALOG && program) {
    np_progmem_catalog_kind kind = np_progmem_catalog_for(app);
    if (kind == NP_PROGMEM_HP41_CATALOG || kind == NP_PROGMEM_HP95C_SLOTS) {
      size_t n = np_progmem_catalog(app, NULL, 0);
      np_program_info *items = calloc(n, sizeof *items);
      if (items) {
        np_progmem_catalog(app, items, n);
        for (size_t i = 0; i < n; i++)
          catalog_entry(i, items[i].name, &b);
        free(items);
      }
      if (kind == NP_PROGMEM_HP41_CATALOG)
        np_hp41_rom_catalog(sim, catalog_entry, &b);
    }
  } else if (report == NP_DB_RETURNS && np_capricorn(app)) {
    append(&b, "R6 stack, the top first (return addresses and pushed data):\n");
    np_capricorn_returns(app, return_row, &b);
  } else if (report == NP_DB_RETURNS) {
    arch_t arch = calcdef_get_arch(sim_get_calcdef(sim));
    int depth = arch == ARCH_NUT ? 4 : arch == ARCH_CLASSIC ? 1 : 2;
    for (int i = 0; i < depth; i++)
      append(&b, "%s  %04X\n", i ? "Older" : "Next ", return_address(app, i));
  } else if (report == NP_DB_HISTORY_ADDRESS) {
    unsigned count = scope ? r->transfer_count : r->count, next = scope ? r->transfer_next : r->next;
    if (selected >= 0 && (unsigned)selected < count && !sim_running(sim)) {
      unsigned index = (next + SIM_HISTORY_SIZE - 1 - selected) % SIM_HISTORY_SIZE;
      sim_history_entry *e = scope ? &r->transfers[index] : &r->history[index];
      if (np_debug_record_mapped(app, e))
        append(&b, "%u", e->address);
    }
  } else if (report == NP_DB_PROFILE)
    return profile_report(r);
  else if (report == NP_DB_OPTIONS)
    append(&b, "%u\t%u\t%d\t%u\t%u", available_events(app), r->event_mask, r->profiling, np_debug_ram_limit(app),
           np_debug_memory_page(app));
  else if (report == NP_DB_HISTORY || report == NP_DB_TRANSFERS) {
    bool transfers = report == NP_DB_TRANSFERS;
    unsigned count = transfers ? r->transfer_count : r->count;
    unsigned next = transfers ? r->transfer_next : r->next;
    for (unsigned i = 0; i < count; i++) {
      unsigned index = (next + SIM_HISTORY_SIZE - 1 - i) % SIM_HISTORY_SIZE;
      sim_history_entry e = transfers ? r->transfers[index] : r->history[index];
      if (e.marker)
        append(&b, "— %s (cycle %llu)\n", e.marker, (unsigned long long)e.cycle);
      else if (transfers && np_capricorn(app)) {
        char from[16], to[16];
        np_capricorn_location(app, e.address, from, sizeof from);
        np_capricorn_location(app, e.destination, to, sizeof to);
        append(&b, "%s  %s → %s %s  cycle %llu\n", from, e.flow == SIM_FLOW_CALL ? "call" : "return", to,
               np_capricorn_symbol(app, e.destination), (unsigned long long)e.cycle);
      } else if (np_capricorn(app)) {
        char at[16];
        np_capricorn_location(app, e.address, at, sizeof at);
        append(&b, "%s  %02X  cycle %llu\n", at, e.words[0], (unsigned long long)e.cycle);
      } else if (transfers)
        append(&b, "%u#%04X  %s → %u#%04X  cycle %llu\n", e.bank + 1, e.address,
               e.flow == SIM_FLOW_CALL     ? "call"
               : e.flow == SIM_FLOW_RETURN ? "return"
                                           : "stack edit",
               e.destination_bank + 1, e.destination, (unsigned long long)e.cycle);
      else {
        append(&b, "%u#%04X  %03X", e.bank + 1, e.address, e.words[0]);
        if (e.cycles > 1)
          append(&b, " %03X", e.words[1]);
        append(&b, "  cycle %llu (+%u)\n", (unsigned long long)e.cycle, e.cycles);
      }
    }
    if (!count)
      append(&b, "No completed instructions recorded");
  } else if (report == NP_DB_MEMORY && np_capricorn(app)) {
    for (unsigned row = 0; row < 16; row++) {
      char line[256];
      np_capricorn_memory_row(app, ((scope & ~15u) + 16 * row) & 0xffff, line, sizeof line);
      append(&b, "%s\n", line);
    }
  } else if (report == NP_DB_MEMORY) {
    unsigned limit = np_debug_ram_limit(app);
    if (!limit)
      append(&b, "No addressable data RAM");
    else if (scope >= limit)
      append(&b, "Address outside data memory");
    for (unsigned at = scope & ~15u; scope < limit && at < limit && at - (scope & ~15u) < 16; at++) {
      uint64_t value;
      char word[48] = "uninstalled";
      if (sim_read_ram(sim, at, &value))
        np_debug_word(value, 14, selected, word);
      const char *label = np_debug_ram_label(app, at);
      append(&b, "%03X  %s  %s\n", at, word, label ? label : "");
    }
  } else if (report == NP_DB_MARKS && program) {
    for (unsigned i = 0; i < r->step_count; i++)
      if (scope == r->steps[i].program)
        append(&b, "%u\t%c\n", r->steps[i].number, r->steps[i].enabled ? '*' : '-');
  }
  if (b.failed) {
    free(b.data);
    return NULL;
  }
  return b.data ? b.data : strdup("");
}

bool np_debug_watch(np_app *app, const char *text, char *msg, size_t size) {
  if (app && text && np_capricorn(app))
    return np_capricorn_watch(app, text, msg, size);
  snprintf(msg, size, "Write watches are available on the HP-75C");
  return false;
}
void np_debug_watch_clear(np_app *app) {
  if (np_capricorn(app))
    np_capricorn_watch_clear(app);
}
void np_debug_watch_list(np_app *app, char *out, size_t size) {
  if (np_capricorn(app))
    np_capricorn_watches(app, out, size);
  else
    snprintf(out, size, "none");
}

bool np_debug_watch_command(np_app *app, const char *text, char *msg, size_t size) {
  while (text && *text == ' ')
    text++;
  bool ok;
  if (text && !strncasecmp(text, "clear", 5)) {
    np_debug_watch_clear(app);
    snprintf(msg, size, "Write watches cleared");
    ok = true;
  } else
    ok = np_debug_watch(app, text ? text : "", msg, size);
  if (np_capricorn(app)) {
    char list[160];
    np_debug_watch_list(app, list, sizeof list);
    size_t n = strlen(msg);
    snprintf(msg + n, size - n, " (watched: %s)", list);
  }
  return ok;
}

unsigned np_debug_memory_page(np_app *app) { return np_capricorn(app) ? 256 : 16; }

bool np_debug_resolve(np_app *app, const char *text, unsigned *address) {
  if (!app || !text || !address)
    return false;
  if (np_capricorn(app))
    return np_capricorn_resolve(app, text, address);
  /* elsewhere: 1-4 hex digits; the caller checks the range */
  char *end;
  unsigned long v = strtoul(text, &end, 16);
  if (end == text || *end || end - text > 4 || !isxdigit((unsigned char)*text))
    return false;
  *address = (unsigned)v;
  return true;
}

bool np_debug_write_ram(np_app *app, int address, const char *value) {
  if (np_capricorn(app))
    return address >= 0 && value && np_capricorn_write(app, (unsigned)address, value);
  if (!app || sim_running(app->sim) || address < 0 || (unsigned)address >= np_debug_ram_limit(app))
    return false;
  np_register_row row = {.kind = NP_RR_RAM, .index = address, .bits = 56};
  return np_rr_write(app, &row, value);
}

/* The low bit identifies the debugger to reveal on a new stop. */
unsigned np_debug_stop_event(np_app *app) {
  if (!app)
    return 0;
  sim_debug_record *r = sim_record_current(app->sim);
  return (unsigned)(sim_debug_stop_count(app->sim) << 1) | (r && r->program_stopped);
}

bool np_debug_record_mapped(np_app *app, const sim_history_entry *e) {
  sim_debug_record *r = sim_record_current(app->sim);
  rom_word_t word;
  return r && !e->marker && e->rom_version == r->rom_version &&
         sim_effective_rom_bank(app->sim, e->address) == e->bank &&
         sim_read_rom(app->sim, e->bank, e->address, &word) && word == e->words[0];
}
