/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "debug_record.h"
#include "hp41_program.h"
#include "panamatik.h"
#include <string.h>
#include <strings.h>

typedef enum { STEP_25, STEP_TOPCAT, STEP_15C, STEP_41, STEP_55, STEP_65, STEP_29, STEP_33, STEP_34, STEP_38E, STEP_38C, STEP_11, STEP_10, STEP_12, STEP_95 } step_family;
typedef struct step_firmware {
  const char *model;
  step_family family;
  unsigned limit;
  addr_t pc[3];
  rom_word_t opcode[3];
  bank_t bank;
  addr_t idle;
} step_firmware;

/* The second dispatch on the 41 crosses a data-register boundary. The
 * 15C also has a first-step path shared with its program listing. */
static const step_firmware firmware[] = {
  {"55", STEP_55, 49, {0x990}, {0x1e2}, 0, 0x87e},
  {"65", STEP_65, 100, {0x1ee}, {0x2e4}, 0, 0x159},
  {"19C", STEP_29, 98, {0x08d}, {0x09a}, 0, 0x76},
  {"29C", STEP_29, 98, {0x0c9}, {0x09a}, 0, 0x6e},
  {"33e", STEP_33, 49, {0x6c8}, {0x05a}, 0, 0x62d},
  {"33c", STEP_33, 49, {0x6c8}, {0x05a}, 0, 0x62c},
  {"34c", STEP_34, 210, {0x71d}, {0x1b4}, 1, 0x431},
  {"38e", STEP_38E, 99, {0xaf1}, {0x1d5}, 0, 0xbf},
  {"38c", STEP_38C, 99, {0x7b2}, {0x12d}, 1, 0x450},
  /* 95C: get_inst after the keyboard-stop checkpoint. The idle address of the 67, 95C and 97 is in the loop that waits for a
   * key, after the branch for PAUSE. */
  {"95C", STEP_95, 200, {00342}, {00045}, 0, 00170},
  {"10C", STEP_10, 79, {0x1b8}, {0x2dd}},
  {"12C", STEP_12, 99, {0x215}, {0x3f1}},
  {"12C-improved", STEP_12, 99, {0x215}, {0x3f1}},
  {"11C", STEP_11, 203, {0x82f}, {0x20d}},
  {"16C", STEP_11, 203, {0x831}, {0x0e1}},
  {"16C-plus", STEP_11, 203, {0x831}, {0x0e1}},
  {"16C-extended", STEP_11, 999, {0x831}, {0x0e1}},
  {"25", STEP_25, 49, {01757}, {00351}, 0, 0x1e2},
  {"25c", STEP_25, 49, {01757}, {00351}, 0, 0x1e2},
  {"67", STEP_TOPCAT, 224, {00355}, {00045}, 0, 0x7b},
  {"97", STEP_TOPCAT, 224, {00340}, {00045}, 0, 0x80},
  {"15C", STEP_15C, 448, {0x082c,0x0d4f}, {0x101,0x265}},
  {"15C-CE", STEP_15C, 672, {0x082c,0x0d4f}, {0x101,0x265}},
  {"15C-192", STEP_15C, 1344, {0x082c,0x0d4f}, {0x101,0x265}},
  {"41c", STEP_41, NP_HP41_MAX_STEPS, {0x0128,0x0131,0x0137}, {0x270,0x01c,0x1bc}},
  {"41cv", STEP_41, NP_HP41_MAX_STEPS, {0x0128,0x0131,0x0137}, {0x270,0x01c,0x1bc}},
  {"41cx", STEP_41, NP_HP41_MAX_STEPS, {0x0128,0x0131,0x0137}, {0x270,0x01c,0x1bc}}
};

static const step_firmware *profile(sim_t *sim) {
  const char *model = calcdef_get_model_name(sim_get_calcdef(sim));
  if (np_lp_hp55_without_ram(sim))
    return NULL;
  if (np_lp_present(sim))
    model = np_lp_active_model(sim);
  for (unsigned i=0; i<sizeof firmware/sizeof *firmware; i++)
    if (!strcasecmp(model,firmware[i].model)) return &firmware[i];
  return NULL;
}

unsigned sim_debug_user_step_limit(sim_t *sim) {
  const step_firmware *f = profile(sim);
  if (!f) return 0;
  if (np_lp_present(sim)) return f->limit;
  for (unsigned i=0; i<3 && f->pc[i]; i++) {
    rom_word_t word;
    if (!sim_read_rom(sim,f->bank,f->pc[i],&word) || word != f->opcode[i]) return 0;
  }
  return f->limit;
}

static uint64_t cpu_value(sim_t *sim, const char *name) {
  if (np_lp_present(sim)) return np_lp_act_register(sim, name);
  chip_t *cpu = sim_get_next_chip(sim,NULL);
  int reg = sim_find_register(sim,cpu,(char *)name);
  uint64_t value = 0;
  if (reg >= 0) sim_read_register(sim,cpu,reg,0,&value);
  return value;
}

/* The 15C advances from byte 1 of FF through byte 7, then down one
 * register (27AB..27BD). The low nibble F introduces a two-byte step
 * (2788..278C). Decode the live bytes so edits and branches are honored. */
static unsigned voyager15_line(sim_t *sim) {
  uint64_t pointer;
  if (!sim_read_ram(sim,0x17,&pointer)) return 0;
  unsigned byte = (pointer >> 8) & 15;
  if (!byte || byte > 7) return 0;
  unsigned wanted = (255 - (pointer & 255))*7 + byte-1;
  unsigned line = 0, loaded = ~0u;
  uint64_t word = 0;
  for (unsigned pos=0; pos<=wanted;) {
    unsigned reg = 255 - pos/7;
    if (reg != loaded && !sim_read_ram(sim,reg,&word)) return 0;
    loaded = reg;
    line++;
    if (pos == wanted) return line;
    pos += ((word >> (8*(pos%7))) & 15) == 15 ? 2 : 1;
  }
  return 0;
}

static uint64_t ram(sim_t *sim, addr_t address) {
  if (np_lp_present(sim))
    return np_lp_act_ram(sim, address);
  uint64_t word = 0;
  sim_read_ram(sim, address, &word);
  return word;
}

static unsigned bcd_line(uint64_t value) {
  unsigned digits = value & 255;
  if ((digits & 15) > 9 || (digits >> 4) > 9) return 0;
  return 10*(digits >> 4) + (digits & 15);
}

/* ACT seven-byte registers with the first step in the high byte. */
static unsigned descending_line(unsigned top, unsigned ptr) {
  unsigned reg = ptr & 255, byte = (ptr >> 8) & 15;
  return reg <= top && byte < 7 && ptr ? (top-reg)*7 + 7-byte : 0;
}

/* 38-series and financial Voyager PCs pack the byte number above a
 * four-bit register number. Step one can share the PC storage word. */
static unsigned financial_line(unsigned ptr, unsigned top, unsigned first) {
  unsigned byte = (ptr >> 4) & 15, reg = ptr & 15;
  if (byte > 6 || reg > top) return 0;
  int line = ((int)top-(int)reg)*7 + byte + 1 - first;
  return line > 0 ? (unsigned)line : 0;
}

static unsigned hp65_line(sim_t *sim) {
  chip_t *cpu = sim_get_next_chip(sim,NULL);
  int id = sim_find_register(sim,cpu,"hp65_program");
  unsigned length = cpu_value(sim,"hp65_length");
  if (length != 102 && length != 103) return 0;
  unsigned line = 0, marker = length == 103 ? 57 : 61;
  for (unsigned i=1; i<length; i++) {
    uint64_t word;
    if (!sim_read_register(sim,cpu,id,i,&word)) return 0;
    if (word == marker) return line;
    if (word != 57 && word != 61) line++;
  }
  return 0;
}

static sim_program_position position(sim_t *sim, const step_firmware *f, bool fetch) {
  sim_program_position p = {0};
  unsigned ptr;
  switch (f->family) {
  case STEP_41:
    if (fetch && (cpu_value(sim,"s") & (1u<<10)))
      p.number = np_hp41_rom_step(sim,&p.program,true);
    else {
      p.number = np_hp41_pointer_step(sim,&p.program,fetch);
      if (!fetch && !p.number) p.number = np_hp41_rom_step(sim,&p.program,false);
    }
    break;
  case STEP_25:
    p.number = bcd_line((np_lp_present(sim) ? np_lp_act_m(sim, false) : cpu_value(sim,"m1")) >> 12);
    break;
  case STEP_55: p.number = bcd_line(cpu_value(sim,"c") >> 12); break;
  case STEP_65: p.number = hp65_line(sim); break;
  case STEP_33: p.number = bcd_line(ram(sim,8) >> 12); break;
  case STEP_29:
    p.number = descending_line(0x2d,(np_lp_present(sim) ? np_lp_act_m(sim, true) : cpu_value(sim,"m2")) & 0xfff);
    break;
  case STEP_TOPCAT: case STEP_95:
    p.number = descending_line(0x2f,ram(sim,0x3d) & 0xfff);
    if (f->family == STEP_95) {
      uint64_t slot = ram(sim,0x3a);
      p.program = (slot >> 48) & 3;
      unsigned start = descending_line(0x2f,(slot >> 12) & 0xfff);
      p.number = p.number > start ? p.number-start : 0;
    }
    break;
  case STEP_34: case STEP_11: {
    bool spice = f->family == STEP_34;
    ptr = ram(sim,spice ? 0x2f : 0xff) & 0xfff;
    unsigned top = spice ? 0x1e : 0xfc, reg = ptr & 255, byte = ptr >> 8;
    if (reg <= top && byte >= 1 && byte <= 7 && (!spice || reg!=0x0f))
      p.number = (top-reg-(spice && reg<0x0f))*7 + byte;
    break;
  }
  case STEP_10: p.number = financial_line(ram(sim,0xfb),12,5); break;
  case STEP_12: p.number = financial_line(ram(sim,0xfe),15,6); break;
  case STEP_38C: p.number = financial_line(ram(sim,0x1e),15,6); break;
  case STEP_38E:
    ptr = ram(sim,8) & 255;
    p.number = ptr == 0x10 ? 1 : financial_line(ptr,15,6);
    break;
  case STEP_15C: p.number = voyager15_line(sim); break;
  }
  /* On these ROMs SST advances the stored pointer before dispatch. R/S
   * advances it after dispatch. S12 identifies the SST path. */
  if (fetch && p.number && (f->family==STEP_10 || f->family==STEP_12 ||
      f->family==STEP_38C || f->family==STEP_38E) && (cpu_value(sim,"s") & 0x1000))
    p.number--;
  if (p.number > (p.program>=NP_HP41_ROM_PROGRAM ? 8192 : f->limit)) p.number = 0;
  return p;
}

sim_program_position sim_program_position_now(sim_t *sim) {
  const step_firmware *f = profile(sim);
  return f ? position(sim, f, false) : (sim_program_position){0};
}

sim_debug_record *sim_program_open(sim_t *sim) {
  sim_debug_record *r = sim_record_open(sim);
  if (r && !r->step_firmware && !np_lp_present(sim) && sim_debug_user_step_limit(sim))
    r->step_firmware = profile(sim);
  return r;
}

static int entry(sim_debug_record *r, sim_program_position p) {
  for (unsigned i=0; r && i<r->step_count; i++)
    if (r->steps[i].number == p.number && r->steps[i].program == p.program) return i;
  return -1;
}

int sim_program_breakpoint(sim_t *sim, sim_program_position p) {
  sim_debug_record *r = sim_record_current(sim);
  int i = entry(r,p);
  return i < 0 ? 0 : r->steps[i].enabled ? 1 : 2;
}

static bool set_step(sim_t *sim, sim_program_position p, bool add) {
  unsigned limit=sim_debug_user_step_limit(sim);
  if (limit && p.program>=NP_HP41_ROM_PROGRAM) limit=8192;
  if (!p.number || p.number > limit) return false;
  sim_debug_record *r = sim_program_open(sim);
  if (!r || !r->step_firmware) return false;
  int index = entry(r,p);
  if (index >= 0) {
    if (add) r->steps[index].enabled = true;
    else {
      r->step_count--;
      memmove(r->steps+index,r->steps+index+1,(r->step_count-index)*sizeof r->steps[0]);
    }
    return true;
  }
  if (!add || r->step_count == SIM_BP_MAX) return false;
  unsigned i=0;
  while (i < r->step_count && (r->steps[i].program < p.program ||
        (r->steps[i].program == p.program && r->steps[i].number < p.number))) i++;
  memmove(r->steps+i+1,r->steps+i,(r->step_count-i)*sizeof r->steps[0]);
  r->steps[i].number = p.number;
  r->steps[i].program = p.program;
  r->steps[i].enabled = true;
  r->step_count++;
  return true;
}

void sim_program_remove_module(sim_t *sim,plugin_module_t *module) {
  sim_debug_record *r=sim_record_current(sim);
  unsigned kept=0;
  if (!r) return;
  for (unsigned i=0;i<r->step_count;i++) {
    unsigned key=r->steps[i].program;
    plugin_module_t *owner=NULL;
    if (key>=NP_HP41_ROM_PROGRAM && sim_get_page_info(sim,key/NP_HP41_ROM_PROGRAM-1,
        (key&0xffff)>>12,&owner,NULL,NULL) && owner==module) continue;
    r->steps[kept++]=r->steps[i];
  }
  r->step_count=kept;
}

bool sim_debug_user_step_set(sim_t *sim, unsigned number, bool add) {
  return set_step(sim,(sim_program_position){0,number},add);
}

bool sim_program_cycle(sim_t *sim, sim_program_position p) {
  sim_debug_record *r = sim_record_current(sim);
  int i = entry(r,p);
  if (i >= 0 && r->steps[i].enabled) {
    r->steps[i].enabled = false;
    return true;
  }
  return set_step(sim,p,i < 0);
}

static unsigned packed_depth(uint64_t word, unsigned bits) {
  unsigned depth = 0;
  while (word) { depth++; word >>= bits; }
  return depth;
}

/* After three full 12-bit return addresses, the fourth straddles a
 * register boundary. Its nonzero byte selector occupies the highest
 * nibble of the preceding register and shifts down 12 bits per call. */
static unsigned extended_depth(sim_t *sim,addr_t reg) {
  uint64_t spill=ram(sim,reg-1);
  for (unsigned bit=16;bit<=52;bit+=12)
    if ((spill>>bit)&15) return 4+(52-bit)/12;
  return packed_depth(ram(sim,reg)>>12,12);
}

static unsigned program_depth(sim_t *sim, const step_firmware *f) {
  switch (f->family) {
  case STEP_65: return cpu_value(sim,"hp65_length") == 103;
  case STEP_29: return packed_depth((cpu_value(sim,"m2") >> 12) & 0xfffffffffULL,12);
  case STEP_95: case STEP_TOPCAT: return packed_depth((ram(sim,0x3d) >> 12) & 0xfffffffffULL,12);
  case STEP_41: {
    uint64_t c = ram(sim,12) >> 16, b = ram(sim,11);
    /* Six saved two-byte PCs follow the live PC in registers C and B. */
    unsigned depth = 0;
    for (unsigned i=0;i<6;i++) {
      if (c & 0xffff) depth++;
      c = (c >> 16) | ((b & 0xffff) << 24);
      b >>= 16;
    }
    return depth;
  }
  /* Four levels, all in one register. The next one has the seed of RAN# on the HP-11C and other data on the 16C. */
  case STEP_11: return packed_depth(ram(sim,0xff) >> 12,12);
  case STEP_15C: return extended_depth(sim,0x17);
  case STEP_34: return extended_depth(sim,0x2f);
  case STEP_33: return packed_depth((ram(sim,8) >> 20) & 0xffffff,8);
  default: return 0;
  }
}

/* Preserve the dispatched row at an SST stop, including ROMs that already
 * advanced their pointer. Once the settled pointer moves, follow it directly. */
sim_program_position sim_program_display_position(sim_t *sim) {
  sim_debug_record *r = sim_record_current(sim);
  sim_program_position now = sim_program_position_now(sim);
  if (r && r->fetch_cycle && (r->program_executing || r->program_stopped ||
      (!r->follow_idle_pointer && now.program == r->idle_pointer.program && now.number == r->idle_pointer.number)))
    return r->current_step;
  if (r) r->follow_idle_pointer = true;
  return now;
}

bool sim_program_has_return(sim_t *sim) {
  sim_debug_record *r = sim_record_current(sim);
  return r && r->step_firmware && program_depth(sim,r->step_firmware);
}

bool sim_program_arm(sim_t *sim, sim_program_command command, sim_program_position target) {
  sim_debug_record *r = sim_program_open(sim);
  if (!r || !r->step_firmware) return false;
  unsigned depth = program_depth(sim,r->step_firmware);
  if (command == SIM_PROGRAM_OUT && !depth) return false;
  bool entered = r->program_executing || r->program_stopped;
  sim_debug_resume(sim);
  sim_program_time_start(sim);
  r->skip_first_step = !entered && command == SIM_PROGRAM_OVER;
  r->program_stopped = false;
  r->initial_depth = depth;
  r->target_step = target;
  r->program_command = command;
  return true;
}

/* The firmware is about to carry out a program step: PC is where it dispatches one. */
static bool dispatching(sim_t *sim, const step_firmware *f, addr_t pc) {
  if (!f || !pc) return false;
  int site = pc==f->pc[0] ? 0 : pc==f->pc[1] ? 1 : pc==f->pc[2] ? 2 : -1;
  if (site < 0 || sim_effective_rom_bank(sim,pc)!=f->bank) return false;
  rom_word_t word;
  if (!sim_read_rom(sim,f->bank,pc,&word) || word != f->opcode[site])
    return false;
  unsigned family = f->family;
  return (family != STEP_11 && family != STEP_15C && family != STEP_34) ||
         (cpu_value(sim,"s") & 7) == 2 || (cpu_value(sim,"s") & 7) == 4;
}

/* From the processor alone, so it also holds for a state saved at a breakpoint and opened again. */
bool sim_program_at_step(sim_t *sim) {
  addr_t pc;
  return !np_lp_present(sim) && sim_current_pc(sim,&pc) && dispatching(sim,profile(sim),pc);
}

static sim_program_position fetched(sim_t *sim, addr_t pc) {
  sim_debug_record *r = sim_record_current(sim);
  const step_firmware *f = r ? r->step_firmware : NULL;
  return dispatching(sim,f,pc) ? position(sim,f,true) : (sim_program_position){0};
}

unsigned sim_debug_user_step_hit(sim_t *sim, addr_t pc) {
  sim_debug_record *r = sim_record_current(sim);
  sim_program_position p = fetched(sim,pc);
  return r && !r->program_disabled && p.number && sim_program_breakpoint(sim,p)==1 ? p.number : 0;
}

bool sim_program_observe(sim_t *sim, addr_t pc) {
  sim_debug_record *r = sim_record_current(sim);
  if (!r->step_firmware) return false;
  /* The program has ended when the firmware waits for a key. The other bank of the HP-34C and 38C has a part of the
   * arithmetic at that address. */
  if (pc == r->step_firmware->idle && r->program_executing &&
      sim_effective_rom_bank(sim,pc) == r->step_firmware->bank) {
    r->follow_idle_pointer = !r->single_dispatch;
    r->idle_pointer = position(sim,r->step_firmware,false);
    if (!r->resume_sst) sim_program_time_stop(sim);
    r->program_executing = false;
    r->single_dispatch = false;
    if (!r->resume_sst) r->program_command = SIM_PROGRAM_RUN;
  }
  sim_program_position p = fetched(sim,pc);
  if (!p.number) return false;
  if (r->resume_sst) r->resume_sst = r->single_dispatch = false;
  if (!r->program_timing) sim_program_time_start(sim);
  r->program_executing = true;
  r->current_step = p;
  r->fetch_cycle = sim_get_cycle_count(sim);
  bool stop = !r->program_disabled && sim_program_breakpoint(sim,p) == 1;
  switch (r->program_command) {
  case SIM_PROGRAM_CURSOR: stop |= p.program == r->target_step.program && p.number == r->target_step.number; break;
  case SIM_PROGRAM_INTO: stop = true; break;
  case SIM_PROGRAM_OVER: stop |= !r->skip_first_step && program_depth(sim,r->step_firmware) <= r->initial_depth; break;
  case SIM_PROGRAM_OUT: stop |= program_depth(sim,r->step_firmware) < r->initial_depth; break;
  default: break;
  }
  r->skip_first_step = false;
  r->program_stopped = stop;
  return stop;
}

/* Watch the storage behind the listing. PC, stack and display writes should
 * not cause an expensive ROM readback of the same program. */
uint64_t sim_program_storage_version(sim_t *sim) {
  sim_debug_record *r = sim_record_current(sim);
  bool board = np_lp_present(sim);
  const step_firmware *f = board ? profile(sim) : r ? r->step_firmware : NULL;
  if (!f) return 0;
  unsigned low=0, high=0;
  uint64_t hash=board ? (unsigned)np_lp_running(sim) + 1 : 1, extra=0;
  switch (f->family) {
  case STEP_41: {
    uint64_t layout = ram(sim,13);
    low = layout & 0xfff; high = (layout >> 12) & 0xfff;
    if (low < 0xc0 || high > 0x200) return 0;
    extra = r->rom_version;
    break;
  }
  case STEP_65: {
    chip_t *cpu = sim_get_next_chip(sim,NULL);
    int id = sim_find_register(sim,cpu,"hp65_program");
    for (unsigned i=1; i<cpu_value(sim,"hp65_length") && i<103; i++) {
      uint64_t v;
      if (sim_read_register(sim,cpu,id,i,&v) && v!=57 && v!=61) hash = hash*257+v;
    }
    return hash;
  }
  case STEP_55: low=0x23; high=0x2a; break;
  case STEP_25: case STEP_33: low=9; high=16; break;
  case STEP_29: low=0x20; high=0x2e; break;
  case STEP_95:
    extra = ram(sim,0x31) + (ram(sim,0x32)<<12) + (ram(sim,0x39)<<24) + (ram(sim,0x3c)<<36);
    /* fall through */
  case STEP_TOPCAT: low=0x10; high=0x30; break;
  case STEP_34: low=ram(sim,0x1f)&255; high=0x1f; break;
  case STEP_38C: case STEP_38E: low=0x10; high=0x1e;
    extra = ram(sim,f->family==STEP_38C ? 0x1e : 8) >> 48; break;
  case STEP_10: low=0xf0; high=0xfb; extra=ram(sim,0xfb)>>40; break;
  case STEP_12: low=0xf0; high=0xfe; extra=ram(sim,0xfe)>>48; break;
  case STEP_11: low=ram(sim,0xfe)&255; high=0xfd; break;
  case STEP_15C: low=ram(sim,0x16)&255; high=0x100; break;
  }
  for (unsigned i=low; i<high; i++) hash=(hash ^ ram(sim,i))*UINT64_C(1099511628211);
  return hash ^ extra;
}
