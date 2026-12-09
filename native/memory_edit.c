/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Structured HP-41 memory editing, adapted from V41 R9O's RAM Viewer
 * (Christoph Giesselink, https://hp.giesselink.com/v41.htm):
 *   - raw register view/edit: Dialogs.cpp OnEndlabeleditRamviewTree
 *     (7-byte register, full-value write, invalid text rejected)
 *   - flags: status RAM register 14 (Dialogs.cpp:1910 "register d
 *     (flags)"; HP41Kernel.cpp GetFlag reads the status RAM)
 *   - ALPHA layout: registers M N O P (5..8); M/N/O bytes 6..0, P
 *     bytes 2..0 (Dialogs.cpp: nReg from 6, or 2 for P, down to 0)
 *   - X-Memory file chain and program checksum: CreateXmFileList
 * Every operation validates before it writes; reports never mutate.
 */
#include "memory_edit.h"
#include "arch.h"
#include "platform.h"
#include <stdarg.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

const char *np_mem_status_text(np_mem_status status) {
  switch (status) {
  case NP_MEM_OK:
    return "ok";
  case NP_MEM_UNSUPPORTED:
    return "not supported by this calculator";
  case NP_MEM_BAD_INDEX:
    return "register not installed or out of range";
  case NP_MEM_BAD_VALUE:
    return "value not representable";
  case NP_MEM_BAD_STATE:
    return "memory structure is corrupt";
  case NP_MEM_NO_ROOM:
    return "too many entries for the output buffer";
  }
  return "unknown status";
}

static bool is_coconut(np_app *a) {
  return a && a->sim &&
         calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT;
}

/* --- raw registers --------------------------------------------------- */

np_mem_status np_mem_register_exists(np_app *a, unsigned index, bool *exists) {
  if (!a || !a->sim || !exists)
    return NP_MEM_BAD_INDEX;
  uint64_t value;
  *exists = index < (unsigned)sim_get_max_ram_addr(a->sim) &&
            sim_read_ram(a->sim, (addr_t)index, &value);
  return NP_MEM_OK;
}

np_mem_status np_mem_max_register(np_app *a, unsigned *count) {
  if (!a || !a->sim || !count)
    return NP_MEM_BAD_INDEX;
  *count = (unsigned)sim_get_max_ram_addr(a->sim);
  return NP_MEM_OK;
}

np_mem_status np_mem_read_register(np_app *a, unsigned index,
                                   uint64_t *value) {
  if (!a || !a->sim || !value)
    return NP_MEM_BAD_INDEX;
  if (index >= (unsigned)sim_get_max_ram_addr(a->sim) ||
      !sim_read_ram(a->sim, (addr_t)index, value))
    return NP_MEM_BAD_INDEX;
  return NP_MEM_OK;
}

np_mem_status np_mem_write_register(np_app *a, unsigned index,
                                    uint64_t value) {
  if (!a || !a->sim)
    return NP_MEM_BAD_INDEX;
  if (index >= (unsigned)sim_get_max_ram_addr(a->sim))
    return NP_MEM_BAD_INDEX;
  /* exactly 56 bits: anything above is not an HP-41 register value */
  if (value & ~UINT64_C(0x00ffffffffffffff))
    return NP_MEM_BAD_VALUE;
  uint64_t current;
  if (!sim_read_ram(a->sim, (addr_t)index, &current))
    return NP_MEM_BAD_INDEX;
  if (!sim_write_ram(a->sim, (addr_t)index, &value))
    return NP_MEM_BAD_STATE;
  return NP_MEM_OK;
}

/* --- flags ------------------------------------------------------------ */

/* User flags live in status RAM register 14 (V41 RAM Viewer, "register
 * d (flags)").  Flag 0 is bit 55 (the viewer counts Reg[6].bit7 first),
 * flag 55 bit 0.  The 14-bit Nut CPU "s" register is a different thing
 * and is never touched here. */
#define NP_MEM_FLAG_REGISTER 14

np_mem_status np_mem_flag_read(np_app *a, unsigned flag, bool *set) {
  if (!a || !a->sim || !set)
    return NP_MEM_BAD_INDEX;
  if (!is_coconut(a))
    return NP_MEM_UNSUPPORTED;
  if (flag > 55)
    return NP_MEM_BAD_INDEX;
  uint64_t status;
  if (!sim_read_ram(a->sim, (addr_t)NP_MEM_FLAG_REGISTER, &status))
    return NP_MEM_BAD_STATE;
  *set = (status >> (55 - flag)) & 1;
  return NP_MEM_OK;
}

np_mem_status np_mem_flag_write(np_app *a, unsigned flag, bool set) {
  if (!a || !a->sim)
    return NP_MEM_BAD_INDEX;
  if (!is_coconut(a))
    return NP_MEM_UNSUPPORTED;
  if (flag > 55)
    return NP_MEM_BAD_INDEX;
  uint64_t status = 0;
  if (!sim_read_ram(a->sim, (addr_t)NP_MEM_FLAG_REGISTER, &status))
    return NP_MEM_BAD_STATE;
  uint64_t mask = UINT64_C(1) << (55 - flag);
  uint64_t next = set ? (status | mask) : (status & ~mask);
  if (next != status && !sim_write_ram(a->sim, (addr_t)NP_MEM_FLAG_REGISTER,
                                       &next))
    return NP_MEM_BAD_STATE;
  return NP_MEM_OK;
}

/* --- ALPHA register ---------------------------------------------------- */

static uint8_t reg_byte(uint64_t value, unsigned i) {
  return (uint8_t)((value >> (8 * i)) & 0xff);
}

/* The 24-character ALPHA field, verified byte-for-byte against the
 * live 41CX ROM: slot order P2 P1 P0 O6..O0 N6..N0 M6..M0, with ROM
 * entry inserting at M0 and shifting toward P.  A string of length n
 * therefore occupies the LAST n slots, ending at M byte 0.  Register P
 * bytes 6..3 lie outside the field and are preserved by edits. */
static const struct {
  unsigned reg;
  int byte;
} alpha_slot[24] = {
    {8, 2}, {8, 1}, {8, 0},                      /* P  */
    {7, 6}, {7, 5}, {7, 4}, {7, 3}, {7, 2}, {7, 1}, {7, 0}, /* O */
    {6, 6}, {6, 5}, {6, 4}, {6, 3}, {6, 2}, {6, 1}, {6, 0}, /* N */
    {5, 6}, {5, 5}, {5, 4}, {5, 3}, {5, 2}, {5, 1}, {5, 0}  /* M */
};

np_mem_status np_mem_alpha_read(np_app *a, char out[NP_MEM_ALPHA_CAPACITY + 1]) {
  if (!a || !a->sim || !out)
    return NP_MEM_BAD_INDEX;
  if (!is_coconut(a))
    return NP_MEM_UNSUPPORTED;
  uint64_t regs[4];
  for (unsigned r = 5; r <= 8; r++)
    if (!sim_read_ram(a->sim, (addr_t)r, &regs[r - 5]))
      return NP_MEM_BAD_STATE;
  unsigned pos = 0;
  for (unsigned slot = 0; slot < 24; slot++) {
    uint8_t byte = reg_byte(regs[alpha_slot[slot].reg - 5],
                            (unsigned)alpha_slot[slot].byte);
    if (byte != 0)
      out[pos++] = (char)byte;
  }
  out[pos] = '\0';
  return NP_MEM_OK;
}

np_mem_status np_mem_alpha_write(np_app *a, const char *text) {
  if (!a || !a->sim)
    return NP_MEM_BAD_INDEX;
  if (!is_coconut(a))
    return NP_MEM_UNSUPPORTED;
  size_t len = text ? strlen(text) : 0;
  if (len > NP_MEM_ALPHA_CAPACITY)
    return NP_MEM_BAD_VALUE;
  /* stage all four registers, then write: an invalid input never
   * leaves a partial edit behind.  Text is placed exactly like ROM
   * entry: the string ends at M byte 0, so future ROM appending
   * continues seamlessly.  Field slots before the string clear. */
  uint64_t staged[4];
  for (unsigned r = 5; r <= 8; r++)
    if (!sim_read_ram(a->sim, (addr_t)r, &staged[r - 5]))
      return NP_MEM_BAD_STATE;
  for (unsigned slot = 0; slot < 24; slot++) {
    unsigned index = alpha_slot[slot].reg - 5;
    int b = alpha_slot[slot].byte;
    unsigned shift = 8 * (unsigned)b;
    uint8_t byte = slot >= 24 - len ? (uint8_t)text[slot - (24 - len)] : 0;
    staged[index] = (staged[index] & ~((uint64_t)0xff << shift)) |
                    ((uint64_t)byte << shift);
  }
  for (unsigned r = 5; r <= 8; r++)
    if (!sim_write_ram(a->sim, (addr_t)r, &staged[r - 5]))
      return NP_MEM_BAD_STATE;
  return NP_MEM_OK;
}

/* --- X-Memory chain ----------------------------------------------------- */

#define XM_LINK_BASE 0x040
#define XM_LINK_MOD1 0x201
#define XM_LINK_MOD2 0x301
#define XM_BLOCK_REGS 238
#define XM_TOP_BASE 0x0bf

static const int xm_link_addresses[3] = {XM_LINK_BASE, XM_LINK_MOD1,
                                         XM_LINK_MOD2};

static bool xm_ram(np_app *a, int address, uint64_t *value) {
  if (address < 0 ||
      (unsigned)address >= (unsigned)sim_get_max_ram_addr(a->sim))
    return false;
  return sim_read_ram(a->sim, (addr_t)address, value);
}

static bool xm_register_empty(uint64_t value) {
  return (value & UINT64_C(0x00ffffffffffffff)) == 0;
}

static void xm_link_decode(uint64_t value, int *id, int *next) {
  *id = ((reg_byte(value, 1) & 0xf) << 8) | reg_byte(value, 0);
  *next = (reg_byte(value, 2) << 4) | (reg_byte(value, 1) >> 4);
}

/* A single cursor traverses both headers and payload registers. Link
 * registers are metadata, never file data. The three-bit visited mask
 * bounds malformed cycles without depending on payload lengths. */
typedef struct {
  np_app *a;
  int id[3], next[3];
  unsigned visited;
  int block, address;
  bool ended;
} xm_cursor;

static bool xm_cursor_init(xm_cursor *c, np_app *a) {
  memset(c, 0, sizeof *c);
  c->a = a;
  c->visited = 1;
  c->address = XM_TOP_BASE;
  for (unsigned i = 0; i < 3; i++) {
    c->id[i] = c->next[i] = -1;
    uint64_t value;
    if (xm_ram(a, xm_link_addresses[i], &value))
      xm_link_decode(value, &c->id[i], &c->next[i]);
  }
  uint64_t value;
  return c->id[0] >= 0 && xm_ram(a, XM_TOP_BASE, &value);
}

/* 1 = next register, 0 = chain ended, -1 = corrupt/missing RAM. */
static int xm_take(xm_cursor *c, uint64_t *value, unsigned *address) {
  if (c->ended)
    return 0;
  if (c->address <= xm_link_addresses[c->block]) {
    int next = -1;
    for (int i = 1; i < 3; i++) {
      if (c->id[i] >= 0 && c->next[c->block] == c->id[i]) {
        if (next >= 0 || (c->visited & (1u << i)))
          return -1; /* ambiguous ID or repeated block */
        next = i;
      }
    }
    if (next < 0) {
      c->ended = true;
      return 0;
    }
    c->block = next;
    c->visited |= 1u << next;
    c->address = xm_link_addresses[next] + XM_BLOCK_REGS;
  }
  if (!xm_ram(c->a, c->address, value))
    return -1;
  if (address)
    *address = (unsigned)c->address;
  c->address--;
  return 1;
}

static void xm_name(uint64_t value, char out[8]) {
  unsigned n = 0;
  for (int b = 6; b >= 0; b--) {
    uint8_t ch = reg_byte(value, (unsigned)b);
    if (ch)
      out[n++] = (char)ch;
  }
  while (n && out[n - 1] == ' ')
    n--;
  out[n] = 0;
}

static unsigned xm_block_bit(unsigned address) {
  for (unsigned b = 0; b < SIM_HP41_RAM_BLOCKS; b++)
    if (address >= sim_hp41_ram_block_base[b] && address < sim_hp41_ram_block_base[b] + sim_hp41_ram_block_size[b])
      return 1u << b;
  return 0;
}

np_mem_status np_mem_xm_report(np_app *a, np_mem_xm_file *files,
                               unsigned max_files, unsigned *count) {
  if (count)
    *count = 0;
  if (!a || !a->sim || !count || (!files && max_files))
    return NP_MEM_BAD_INDEX;
  if (!is_coconut(a))
    return NP_MEM_UNSUPPORTED;
  xm_cursor cursor;
  if (!xm_cursor_init(&cursor, a))
    return NP_MEM_UNSUPPORTED;

  for (;;) {
    uint64_t value;
    unsigned address;
    int result = xm_take(&cursor, &value, &address);
    if (result < 0)
      return NP_MEM_BAD_STATE;
    if (!result || xm_register_empty(value) ||
        value == UINT64_C(0xffffffffffffff))
      break; /* empty/uninitialized area or explicit end-of-partition */
    np_mem_xm_file file = {0};
    file.register_address = address;
    file.blocks |= xm_block_bit(address);
    xm_name(value, file.name);
    if (xm_take(&cursor, &value, &address) != 1)
      return NP_MEM_BAD_STATE;
    file.blocks |= xm_block_bit(address);
    file.type = reg_byte(value, 6) >> 4;
    file.length = ((reg_byte(value, 1) & 0xf) << 8) | reg_byte(value, 0);
    file.is_program = file.type == 1;
    unsigned registers = file.length;
    if (file.is_program) {
      file.data_bytes = ((reg_byte(value, 2) << 4) |
                         (reg_byte(value, 1) >> 4)) + 1;
      registers = (file.data_bytes + 6) / 7;
    }
    unsigned remaining = file.data_bytes, sum = 0;
    for (unsigned r = 0; r < registers; r++) {
      if (xm_take(&cursor, &value, &address) != 1)
        return NP_MEM_BAD_STATE;
      file.blocks |= xm_block_bit(address);
      if (!file.is_program)
        continue;
      for (int b = 6; b >= 0 && remaining; b--) {
        unsigned byte = reg_byte(value, (unsigned)b);
        if (--remaining)
          sum = (sum + byte) & 0xff;
        else {
          file.stored_checksum = (unsigned char)byte;
          file.computed_checksum = (unsigned char)sum;
          file.checksum_ok = byte == sum;
          file.checksum_register = address;
          file.checksum_byte = b;
        }
      }
    }
    if (*count < max_files)
      files[*count] = file;
    ++*count;
  }
  /* A NULL/zero-capacity call is a successful sizing operation. */
  return files && *count > max_files ? NP_MEM_NO_ROOM : NP_MEM_OK;
}

np_mem_status np_mem_xm_repair_checksum(np_app *a, unsigned register_address) {
  unsigned count = 0;
  np_mem_status status = np_mem_xm_report(a, NULL, 0, &count);
  if (status != NP_MEM_OK)
    return status;
  if (!count)
    return NP_MEM_BAD_INDEX;
  np_mem_xm_file *files = calloc(count, sizeof *files);
  if (!files)
    return NP_MEM_NO_ROOM;
  unsigned actual = 0;
  status = np_mem_xm_report(a, files, count, &actual);
  if (status != NP_MEM_OK) {
    free(files);
    return status;
  }
  status = NP_MEM_BAD_INDEX;
  for (unsigned i = 0; i < actual; i++) {
    if (files[i].register_address != register_address)
      continue;
    status = NP_MEM_BAD_STATE;
    if (!files[i].is_program)
      break;
    uint64_t value;
    if (!sim_read_ram(a->sim, (addr_t)files[i].checksum_register, &value))
      break;
    unsigned shift = 8u * (unsigned)files[i].checksum_byte;
    uint64_t next = (value & ~((uint64_t)0xff << shift)) |
                   ((uint64_t)files[i].computed_checksum << shift);
    if (sim_write_ram(a->sim, (addr_t)files[i].checksum_register, &next))
      status = NP_MEM_OK;
    break;
  }
  free(files);
  return status;
}

/* --- formatted read-only report ---------------------------------------- */

/* bounded append: snprintf returns the untruncated length, so pos must
 * be clamped to len before every use of out + pos */
static void report_append(char *out, size_t len, size_t *pos,
                          const char *fmt, ...) {
  if (*pos >= len)
    return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(out + *pos, len - *pos, fmt, ap);
  va_end(ap);
  if (n > 0)
    *pos += (size_t)n;
  if (*pos > len)
    *pos = len;
}

np_mem_status np_mem_report(np_app *a, char *out, size_t len) {
  if (out && len)
    out[0] = '\0';
  if (!a || !a->sim || !out || !len)
    return NP_MEM_BAD_INDEX;
  if (!is_coconut(a))
    return NP_MEM_UNSUPPORTED;
  size_t pos = 0;
  report_append(out, len, &pos, "HP-41 memory report\r\n");

  /* flags currently set */
  report_append(out, len, &pos, "Flags set:");
  for (unsigned f = 0; f < 56; f++) {
    bool set = false;
    if (np_mem_flag_read(a, f, &set) == NP_MEM_OK && set)
      report_append(out, len, &pos, " %u", f);
  }
  report_append(out, len, &pos, "\r\n");

  /* ALPHA data */
  char alpha[NP_MEM_ALPHA_CAPACITY + 1];
  if (np_mem_alpha_read(a, alpha) == NP_MEM_OK)
    report_append(out, len, &pos, "ALPHA: \"%s\"\r\n", alpha);

  /* Size first so the formatted view includes the entire catalog. */
  unsigned count = 0;
  np_mem_status st = np_mem_xm_report(a, NULL, 0, &count);
  np_mem_xm_file *files = NULL;
  if (st == NP_MEM_OK && count) {
    files = calloc(count, sizeof *files);
    if (!files) {
      report_append(out, len, &pos, "X-Memory: out of memory\r\n");
      return NP_MEM_NO_ROOM;
    }
    unsigned capacity = count;
    st = np_mem_xm_report(a, files, capacity, &count);
  }
  if (st != NP_MEM_OK)
    report_append(out, len, &pos, "X-Memory: %s\r\n", np_mem_status_text(st));
  else {
    if (!count)
      report_append(out, len, &pos, "X-Memory: no files\r\n");
    for (unsigned i = 0; i < count; i++) {
      static const char *type_names[] = {"@.", "P", "D", "A"};
      const char *type = files[i].type >= 0 && files[i].type <= 3
                             ? type_names[files[i].type] : "@";
      report_append(out, len, &pos, "X-Memory %03x: %-7s %s %u regs",
                    files[i].register_address, files[i].name, type,
                    files[i].length);
      if (files[i].is_program)
        report_append(out, len, &pos, ", checksum %02x=%02x%s",
                      files[i].computed_checksum, files[i].stored_checksum,
                      files[i].checksum_ok ? " ok" : " MISMATCH");
      report_append(out, len, &pos, "\r\n");
    }
  }
  free(files);
  out[len - 1] = '\0';
  return pos >= len ? NP_MEM_NO_ROOM : NP_MEM_OK;
}

/* --- source-verified HP-41 RAM block view ------------------------------ */
typedef struct {
  char *out;
  size_t size, required;
} block_writer;
static void block_put(block_writer *w, const char *format, ...) {
  size_t available = w->out && w->required < w->size
                         ? w->size - w->required : 0;
  va_list ap;
  va_start(ap, format);
  int n = vsnprintf(available ? w->out + w->required : NULL, available, format, ap);
  va_end(ap);
  if (n > 0)
    w->required += (size_t)n;
}
const char *const np_mem_block_names[NP_MEM_BLOCK_COUNT] = {
  "Unknown", "Status", "IR-Memory", "X-Functions", "Buffer",
  "Free Registers", "PRGM", "Data", "X-Memory 1", "X-Memory 2"
};
static const char *const buffer_names[16] = {
  "Ladybug", "David Assembler", "David Assembler", "Eramco RSU-1B",
  "Eramco RSU-1A", "CCD / Advantage", "Extended IL / Formula Eval",
  "PK3e & PK3f / Extended IL / Formula Eval", "41Z",
  "SandMath / PowerCL / VoRaNoGe", "TIME", "Plotter / HPIL-DIAG",
  "CMT-200 / HPIL-DEV", "CMT-300 / FORTH", "Advantage / SandMath", "OS4"
};
const char *np_mem_buffer_name(unsigned id) { return buffer_names[id & 15]; }

bool np_mem_layout_read(np_app *a, np_mem_layout *l) {
  memset(l, 0, sizeof *l);
  if (!is_coconut(a))
    return false;
  for (unsigned address = 0; address < 1024; address++) {
    l->present[address] = sim_read_ram(a->sim, address, &l->ram[address]);
    if (!l->present[address])
      continue;
    if (address <= 0x00f) l->kind[address] = NP_MEM_BLOCK_STATUS;
    else if (address >= 0x020 && address <= 0x02f) l->kind[address] = NP_MEM_BLOCK_IR;
    else if (address >= 0x040 && address <= 0x0bf) l->kind[address] = NP_MEM_BLOCK_XFUNCTIONS;
    else if (address >= 0x201 && address <= 0x2ef) l->kind[address] = NP_MEM_BLOCK_XMEM1;
    else if (address >= 0x301 && address <= 0x3ef) l->kind[address] = NP_MEM_BLOCK_XMEM2;
  }
  /* ShowMemCfgTree reads the two 12-bit curtains from register c (00D).
     The data curtain may point one register past main RAM (SIZE 0). */
  unsigned main_end = 0x0c0;
  while (main_end < 0x200 && l->present[main_end]) main_end++;
  unsigned data = (reg_byte(l->ram[0x00d], 2) << 4) | (reg_byte(l->ram[0x00d], 1) >> 4);
  unsigned end = ((reg_byte(l->ram[0x00d], 1) & 15) << 8) | reg_byte(l->ram[0x00d], 0);
  bool curtains = l->present[0x00d] && main_end > 0x0c0 &&
                  data >= 0x0c0 && data <= main_end && end >= 0x0c0 && end <= data;
  unsigned buffer_end = 0x0c0;
  bool buffers = curtains;
  if (curtains) {
    /* GetRamBufferEnd: F0 is a one-register key assignment; other headers
       carry their inclusive register length in byte 5. Never traverse into
       program memory, missing RAM, or past the installed main-memory top. */
    while (buffer_end < end) {
      if (!l->present[buffer_end]) { buffers = false; break; }
      uint64_t header = l->ram[buffer_end];
      if (!header) break;
      unsigned length = reg_byte(header, 6) == 0xf0 ? 1 : reg_byte(header, 5);
      if (!length || length > end - buffer_end) { buffers = false; break; }
      for (unsigned at = buffer_end; at < buffer_end + length; at++)
        if (!l->present[at]) buffers = false;
      if (!buffers) break;
      l->buffer_length[buffer_end] = length;
      buffer_end += length;
    }
    for (unsigned address = 0x0c0; address < main_end; address++)
      l->kind[address] = address >= data ? NP_MEM_BLOCK_DATA : address >= end ? NP_MEM_BLOCK_PRGM
                      : !buffers ? NP_MEM_BLOCK_UNKNOWN : address >= buffer_end ? NP_MEM_BLOCK_FREE
                      : NP_MEM_BLOCK_BUFFER;
  }
  l->main_end = main_end;
  l->data = data;
  l->end = end;
  l->buffer_end = buffer_end;
  l->curtains = curtains;
  l->buffers = buffers;
  return true;
}

size_t np_mem_blocks(np_app *a, bool hide_zero_registers, char *out, size_t size) {
  block_writer w = {out, size, 0};
  if (out && size)
    out[0] = 0;
  np_mem_layout *layout = is_coconut(a) ? malloc(sizeof *layout) : NULL;
  if (!layout || !np_mem_layout_read(a, layout)) {
    free(layout);
    block_put(&w, "RAM block reports apply to HP-41 (Coconut) models.\r\n");
    return w.required;
  }
  const uint64_t *ram = layout->ram;
  const bool *present = layout->present;
  const unsigned char *kind = layout->kind;
  const unsigned *buffer_length = layout->buffer_length;
  unsigned main_end = layout->main_end, data = layout->data, end = layout->end;
  unsigned buffer_end = layout->buffer_end;
  bool curtains = layout->curtains, buffers = layout->buffers;
  block_put(&w, "HP-41 RAM blocks%s\r\n", hide_zero_registers ? " (zero registers hidden; Status retained)" : "");
  block_put(&w, "Curtains: Data=%03X END=%03X; installed main RAM=", data, end);
  if (main_end > 0x0c0) block_put(&w, "0C0..%03X\r\n", main_end - 1);
  else block_put(&w, "none\r\n");
  if (!curtains)
    block_put(&w, "Unknown main-memory layout: invalid or uninitialized curtain pointers.\r\n");
  else if (!buffers)
    block_put(&w, "Unknown buffer/free layout: invalid buffer length or boundary.\r\n");
  else
    block_put(&w, "First free register after buffers: %03X\r\n", buffer_end);
  /* Reuse the checked file walker for annotations, without altering any RAM. */
  unsigned file_count = 0;
  np_mem_status files_status = np_mem_xm_report(a, NULL, 0, &file_count);
  np_mem_xm_file *files = NULL;
  if (files_status == NP_MEM_OK && file_count) {
    files = calloc(file_count, sizeof *files);
    if (files) {
      unsigned capacity = file_count;
      files_status = np_mem_xm_report(a, files, capacity, &file_count);
    } else
      files_status = NP_MEM_NO_ROOM;
  }
  if (files_status != NP_MEM_OK && files_status != NP_MEM_UNSUPPORTED)
    block_put(&w, "X-Memory labels unavailable: %s.\r\n", np_mem_status_text(files_status));
  unsigned omitted = 0;
  for (int high = 1023; high >= 0;) {
    if (!present[high]) { high--; continue; }
    int low = high;
    while (low > 0 && present[low - 1] && kind[low - 1] == kind[high]) low--;
    block_put(&w, "\r\n[%s %03X..%03X]\r\n", np_mem_block_names[kind[high]], low, high);
    if (kind[high] == NP_MEM_BLOCK_IR)
      block_put(&w, "IR RAM: %s\r\n", present[0x02e] ? (ram[0x02e] & 0x40 ? "enabled" : "disabled") : "enable state unknown");
    for (int address = high; address >= low; address--) {
      if (hide_zero_registers && !ram[address] && kind[address] != NP_MEM_BLOCK_STATUS) { omitted++; continue; }
      block_put(&w, "%03X: %014llX", address, (unsigned long long)ram[address]);
      if (kind[address] == NP_MEM_BLOCK_STATUS)
        block_put(&w, " (%c)", "TZYXLMNOPQRabcde"[address]);
      else if (kind[address] == NP_MEM_BLOCK_DATA)
        block_put(&w, " (R%02u)", (unsigned)address - data);
      else if (kind[address] == NP_MEM_BLOCK_BUFFER && buffer_length[address]) {
        unsigned id = reg_byte(ram[address], 6);
        if (id == 0xf0) block_put(&w, " (Key assignment)");
        else block_put(&w, " (buffer ID %02X: %s; %u regs)", id,
                       buffer_names[id & 15], buffer_length[address]);
      }
      if (files && files_status == NP_MEM_OK)
        for (unsigned f = 0; f < file_count; f++) {
          if (files[f].register_address == (unsigned)address)
            block_put(&w, " (X-Memory file %s; type %d; %u regs)", files[f].name, files[f].type, files[f].length);
          if (files[f].is_program && files[f].checksum_register == (unsigned)address)
            block_put(&w, " (checksum %02X=%02X%s)", files[f].computed_checksum,
                      files[f].stored_checksum, files[f].checksum_ok ? " ok" : " MISMATCH");
        }
      block_put(&w, "\r\n");
    }
    high = low - 1;
  }
  if (hide_zero_registers)
    block_put(&w, "\r\n%u zero registers hidden.\r\n", omitted);
  free(files);
  free(layout);
  return w.required;
}
