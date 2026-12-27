/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-41 byte decoding and global-chain relocation adapted from V41 R9O.
 * Copyright (c) 1989-2002 Warren Furlow; DecodeUCByte (c) 2000 Leo Duran.
 * Portable integration and bounds checking added for Nonpareil Native.
 * Distributed WITHOUT ANY WARRANTY; see LICENSES/GPL-2.txt and
 * https://hp.giesselink.com/V41/V41R9O-Source.zip.
 */
#include "lite_features.h"
#include "app.h"
#include "hp41_program.h"
#include "hp41_display_table.h"
#include "hp41_listing.h"
#include "program_listing.h"
#include "program_listing.h"
#include "paper_text.h"
#include "platform.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
enum {
  FIRST,
  SINGLE,
  DOUBLE1,
  DOUBLE2,
  TRIPLE1,
  TRIPLE2,
  TRIPLE3,
  TEXT,
  JUMP_TEXT,
  GLOBAL1,
  GLOBAL2,
  GLOBAL_LBL,
  GLOBAL_END,
  GLOBAL_KEYCODE,
  LOCAL1,
  LOCAL2
};
typedef struct {
  int state, text;
} decoder;
static int decode(decoder *d, unsigned b) {
  int s = d->state;
  switch (s) {
  case FIRST:
  case SINGLE:
    if ((b >= 0x90 && b <= 0xb0) || (b >= 0xce && b <= 0xcf))
      s = DOUBLE1;
    else if (b >= 0xb1 && b <= 0xbf)
      s = LOCAL1;
    else if (b >= 0xd0 && b <= 0xef)
      s = TRIPLE1;
    else if (b >= 0xf0) {
      s = TEXT;
      d->text = b & 15;
    } else if (b >= 0x1d && b <= 0x1f)
      s = JUMP_TEXT;
    else if (b >= 0xc0 && b <= 0xcd)
      s = GLOBAL1;
    else
      s = SINGLE;
    break;
  case LOCAL1:
    s = LOCAL2;
    break;
  case DOUBLE1:
    s = DOUBLE2;
    break;
  case TRIPLE1:
    s = TRIPLE2;
    break;
  case TRIPLE2:
    s = TRIPLE3;
    break;
  case TEXT:
  case GLOBAL_KEYCODE:
    if (d->text) {
      d->text--;
      s = TEXT;
      break;
    }
    d->state = FIRST;
    return decode(d, b);
  case JUMP_TEXT:
    if (b > 0xf0) {
      d->text = b & 15;
      s = TEXT;
      break;
    }
    d->state = FIRST;
    return decode(d, b);
  case GLOBAL1:
    s = GLOBAL2;
    break;
  case GLOBAL2:
    if (b >= 0xf0) {
      d->text = b & 15;
      s = GLOBAL_LBL;
    } else
      s = GLOBAL_END;
    break;
  case GLOBAL_LBL:
    if (d->text) {
      d->text--;
      s = GLOBAL_KEYCODE;
      break;
    }
    d->state = FIRST;
    return decode(d, b);
  default:
    d->state = FIRST;
    return decode(d, b);
  }
  return d->state = s;
}
typedef struct {
  uint8_t bytes[1024 * 7];
  bool exists[1024];
} ram_image;
static ram_image *read_ram(np_app *a) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return NULL;
#endif
  if (!a || !a->sim || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return NULL;
  ram_image *r = calloc(1, sizeof(*r));
  if (!r)
    return NULL;
  for (int i = 0; i < 1024; i++) {
    uint64_t value;
    if (!(r->exists[i] = sim_read_ram(a->sim, i, &value)))
      continue;
    for (int j = 0; j < 7; j++)
      r->bytes[i * 7 + j] = (value >> (j * 8)) & 255;
  }
  return r;
}
static bool write_word(np_app *a, int reg, const uint8_t bytes[7]) {
  uint64_t value = 0;
  for (int j = 0; j < 7; j++) value |= (uint64_t)bytes[j] << (8 * j);
  return sim_write_ram(a->sim, reg, &value);
}

/* Both import paths prepare a complete proposed image before writing RAM. */
static bool commit_program(np_app *a, const ram_image *original, const ram_image *updated) {
  for (int reg = 0; reg < 1024; reg++) {
    int offset = reg * 7;
    if (!original->exists[reg] || !memcmp(original->bytes + offset, updated->bytes + offset, 7))
      continue;
    if (!write_word(a, reg, updated->bytes + offset)) {
      for (int prev = 0; prev < reg; prev++)
        if (original->exists[prev] && memcmp(original->bytes + prev*7, updated->bytes + prev*7, 7))
          write_word(a, prev, original->bytes + prev*7);
      return false;
    }
  }
  a->dirty = true;
  return true;
}

static int end_address(const ram_image *r) {
  return r->bytes[13 * 7] | ((r->bytes[13 * 7 + 1] & 15) << 8);
}
static int data_address(const ram_image *r) {
  return (r->bytes[13 * 7 + 2] << 4) | (r->bytes[13 * 7 + 1] >> 4);
}
static bool valid_layout(ram_image *r) {
  int end = end_address(r), data = data_address(r);
  if (end < 0xc0 || data <= end || data > 0x200 || !r->exists[end])
    return false;
  for (int i = end; i < data; i++)
    if (!r->exists[i])
      return false;
  return (r->bytes[end * 7 + 2] & 0xf0) == 0xc0 &&
         (r->bytes[end * 7] & 0x20) != 0;
}
static int free_address(ram_image *r) {
  int i = 0xc0;
  for (; i < end_address(r); i++) {
    if (!r->exists[i])
      break;
    bool empty = true;
    for (int j = 0; j < 7; j++)
      empty &= r->bytes[i * 7 + j] == 0;
    if (empty)
      break;
    if (r->bytes[i * 7 + 6] >> 4 != 15) {
      int len = r->bytes[i * 7 + 5];
      if (!len)
        break;
      i += len - 1;
    }
  }
  return i < end_address(r) ? i : end_address(r);
}
/*
 * RAW classification following V41 R9O HP41File.cpp::GetUserCode (release
 * 9N detection): tracks whether calculated offsets resolve to their labels
 * (hp41_offsets), whether no offset is calculated at all, the HP42S trait of
 * a NULL byte after every number run, and the packed-HP-41 trait of NULLs
 * only between numbers. All states are snapshotted at the last GLOBAL END,
 * so trailing junk after the program is ignored, matching V41's EndProg
 * handling. Offset irregularities make a file FOREIGN (import still
 * succeeds; normalization repairs them) - never INVALID.
 */
static np_raw_kind classify(const uint8_t *code, size_t len, np_raw_info *out) {
  decoder d = {FIRST, 0};
  bool hp41 = true, all_zero = true, null_after = true, packed = true;
  bool hp41_end = true, all_zero_end = true, null_after_end = true,
       packed_end = true;
  unsigned offset = 0, label = 0;
  bool number = false, prev_number = false;
  size_t complete = 0;
  for (size_t i = 0; i < len; i++) {
    prev_number = number;
    int type = decode(&d, code[i]);
    switch (type) {
    case GLOBAL1:
      offset = code[i] & 0xF;
      break;
    case GLOBAL2: /* shares the long-offset arithmetic with TRIPLE2 */
    case TRIPLE2:
      offset = (((offset & 1) << 8) + code[i]) * 7 + (offset >> 1);
      break;
    case GLOBAL_END:
      if (offset != 0) { /* calculated offset must land on a global label */
        long target = (long)i - (long)offset - 2;
        all_zero = false;
        hp41 = hp41 && target >= 0;
        if (hp41) {
          decoder one = {SINGLE, 0};
          hp41 = hp41 && decode(&one, code[target]) == GLOBAL1;
        }
      }
      break;
    case LOCAL1:
      label = code[i] & 0xF;
      break;
    case LOCAL2: { /* short GTO (dbbb rrrr) target check */
      offset = code[i];
      long target = ((offset & 0xF) * 7) + ((offset & 0x70) >> 4);
      if (target != 0) {
        all_zero = false;
        if (offset & 0x80)
          target = -target;
        target = (long)i + target + 1;
        hp41 = hp41 && target >= 0 && target < (long)len;
        if (hp41)
          hp41 = hp41 && label == code[target];
      }
      break;
    }
    case TRIPLE1:
      offset = code[i] & 0xF;
      break;
    case TRIPLE3: { /* long GTO/XEQ target check, 1- and 2-byte labels */
      label = code[i];
      long target = offset;
      if (target != 0) {
        all_zero = false;
        if (label & 0x80)
          target = -target;
        target = (long)i + target - 1;
        hp41 = hp41 && target >= 0 && target < (long)len;
        if (hp41) {
          unsigned data = code[target];
          label &= 0x7F;
          if (data == 0xCF) {
            if (target + 1 < (long)len)
              data = code[target + 1];
          } else
            label++;
          hp41 = hp41 && label == data;
        }
      }
      break;
    }
    }
    number = type == SINGLE && code[i] >= 0x10 && code[i] <= 0x1C;
    if (prev_number && !number)
      null_after = null_after && code[i] == 0;
    if (type == SINGLE && code[i] == 0) {
      unsigned next = i + 1 < len ? code[i + 1] : 0;
      bool next_number = next >= 0x10 && next <= 0x1C;
      packed = packed && prev_number && next_number;
    }
    if (type == GLOBAL_END) { /* snapshot at the last GLOBAL END */
      complete = i + 1;
      hp41_end = hp41;
      all_zero_end = all_zero;
      null_after_end = null_after;
      packed_end = packed;
    }
  }
  out->hp41_offsets = hp41_end;
  out->all_offsets_zero = all_zero_end;
  out->null_after_number = null_after_end;
  out->packed_numbers = packed_end;
  out->program_bytes = complete;
  if (!complete)
    return out->kind = NP_RAW_INVALID; /* no decodable GLOBAL END */
  bool non_native = !hp41_end ||
                    (all_zero_end && (null_after_end || !packed_end));
  return out->kind = non_native ? NP_RAW_FOREIGN : NP_RAW_NATIVE;
}

/* The file extension selects HP-41 mnemonic text or binary interchange. */
static size_t read_program_file(const char *path, uint8_t code[8192], char *error, size_t size) {
  FILE *file = path ? fopen(path, "rb") : NULL;
  const char *extension = path ? strrchr(path, '.') : NULL;
  if (!file) return 0;
  size_t limit = 256 * 1024;
  char *bytes = malloc(limit + 1);
  if (!bytes) {
    fclose(file);
    return 0;
  }
  size_t length = fread(bytes, 1, limit + 1, file);
  bool valid_size = length <= limit && !ferror(file);
  fclose(file);
  size_t used = 0;
  if (valid_size) {
    bool text_file = extension && (!strcasecmp(extension, ".lst") || !strcasecmp(extension, ".txt"));
    bool envelope = length && (bytes[0] == '#' || bytes[0] == ' ' || bytes[0] == '\t' ||
                               bytes[0] == '\r' || bytes[0] == '\n' || (unsigned char)bytes[0] == 0xef ||
                               (unsigned char)bytes[0] == 0xff || (unsigned char)bytes[0] == 0xfe);
    char ignored[128];
    char *decoded = (text_file || envelope) ?
                    np_listing_decode(bytes, length, text_file ? error : ignored,
                                      text_file ? size : sizeof ignored) : NULL;
    if (decoded && (text_file || np_listing_has_model_header(decoded)))
      used = np_hp41_assemble(decoded, code, 8192, error, size);
    else if (!text_file && length <= 8192) {
      memcpy(code, bytes, length);
      used = length;
    }
    free(decoded);
  }
  free(bytes);
  return used;
}

bool np_hp41_raw_probe(np_app *a, const char *path, np_raw_info *out) {
  if (!out)
    return false;
  memset(out, 0, sizeof *out);
  out->missing_registers = -1;
  uint8_t code[8192];
  size_t len = read_program_file(path, code, NULL, 0);
  if (!len)
    return out->kind = NP_RAW_INVALID, true;
  return np_hp41_probe_bytes(a, code, len, out);
}
bool np_hp41_probe_bytes(np_app *a, const uint8_t *code, size_t len, np_raw_info *out) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return false;
#endif
  if (!out || !code || !len || len > 8192)
    return false;
  memset(out, 0, sizeof *out);
  out->missing_registers = -1;
  classify(code, len, out);
  if (a && out->kind != NP_RAW_INVALID) {
    ram_image *r = read_ram(a);
    if (r) {
      if (valid_layout(r)) {
        int available = (end_address(r) - free_address(r)) * 7;
        if ((int)out->program_bytes > available)
          out->missing_registers =
              ((int)out->program_bytes - available + 6) / 7;
        else
          out->missing_registers = 0;
      }
      free(r);
    }
  }
  return true;
}
int np_hp41_user_registers(np_app *a) {
  ram_image *r = read_ram(a);
  if (!r)
    return -1;
  int n = 0;
  for (int i = 0xc0; i < 0x200 && r->exists[i]; i++)
    n++;
  free(r);
  return n;
}
/* Where the next program begins: the byte below the last instruction, in the register of the permanent .END. at the
   lowest. A null is free only when no instruction owns it: the jump byte of GTO 01 is null until the GTO has run. */
static int append_address(const ram_image *r) {
  int current = end_address(r) * 7 + 2, used = data_address(r) * 7;
  decoder d = {FIRST, 0};
  for (int i = used - 1; i > current; i--) {
    int state = decode(&d, r->bytes[i]);
    if (r->bytes[i] || state != SINGLE)
      used = i;
  }
  while (current % 7 < 6 && current + 1 < used)
    current++;
  return current;
}
/* An HP-41's program memory as it is, in one read of the layout:
   room, the bytes free for programs now (what SIZE, the buffers and the programs in memory
   leave: np_hp41_import_raw's own check is len <= room); most, the bytes free with SIZE 000
   and no other program, the memory's whole room above its buffers; size, the registers SIZE
   allocates to data now (R0 sits at the data curtain, just above the END register (.END.), and
   the data registers run from there to the last register that exists); taken, the registers an
   import of LEN program bytes takes, by np_hp41_import_raw's placement: the END register's
   spare bytes first, then whole registers below it. False when this is not an HP-41 or its
   RAM layout is not inspectable. */
bool np_hp41_room_for(np_app *a, int len, np_hp41_room *out) {
  ram_image *r = read_ram(a);
  if (!r)
    return false;
  bool ok = valid_layout(r);
  if (ok) {
    int end = end_address(r), free = free_address(r), top = end, current = append_address(r);
    while (top + 1 < 0x200 && r->exists[top + 1])
      top++;
    out->room = (end - free) * 7;
    out->most = (top - free) * 7;
    out->size = top - data_address(r) + 1;
    current -= len;
    int reg = current / 7;
    if (current % 7 < 2)
      reg--;
    out->taken = end - reg;
  }
  free(r);
  return ok;
}
bool np_hp41_import_raw(np_app *a, const char *path) {
  uint8_t code[8192];
  size_t len = read_program_file(path, code, NULL, 0);
  return np_hp41_import_raw_bytes(a, code, len);
}
static size_t read_code_open(np_app *a, uint8_t code[8192], bool hold_input, bool *open);
static bool import_code(np_app *a, const uint8_t *code, size_t len, bool write,
                        bool closed_previous, bool replace_last);
static int remove_open_program(ram_image *r, int *previous);
static bool user_program_runs(np_app *a);
bool np_hp41_import_raw_report(np_app *a, const uint8_t *code, size_t len, char *message,
                               size_t size) {
  np_raw_info info;
  np_hp41_probe_bytes(a, code, len, &info);
  size_t before = np_hp41_programs(a, NULL, 0);
  bool ok = false;
  if (!len || info.kind == NP_RAW_INVALID)
    snprintf(message, size, "The file contains no usable HP-41 program.");
  else if (info.missing_registers > 0)
    snprintf(message, size, "Not enough program memory: %d more register(s) needed.",
             info.missing_registers);
  else if (!np_hp41_import_raw_bytes(a, code, len))
    snprintf(message, size,
             "Could not import programs. Check calculator initialization and free memory.");
  else {
    size_t after = np_hp41_programs(a, NULL, 0), added = after > before ? after - before : 0;
    char count[48] = "Programs imported";
    if (added)
      snprintf(count, sizeof count, "Imported %zu program%s", added, added == 1 ? "" : "s");
    snprintf(message, size, "%s.%s", count,
             info.kind == NP_RAW_FOREIGN
                 ? " Non-native user code: jump offsets were normalized, and "
                   "calculator-specific instructions may differ."
                 : "");
    ok = true;
  }
  return ok;
}
/* Compare the bytes the importer stores, independent of relocation and the
   ROM's compiled branch offsets. Text, labels and instruction operands count. */
static void unrelocate(uint8_t *code, size_t n) {
  decoder d = {FIRST, 0};
  for (size_t i = 0; i < n; i++) {
    switch (decode(&d, code[i])) {
    case GLOBAL1: code[i] = 0xc0; break;
    case GLOBAL2: case GLOBAL_KEYCODE: case LOCAL2: case TRIPLE2: code[i] = 0; break;
    case GLOBAL_END: code[i] = 0x0d; break;
    case TRIPLE1: code[i] &= 0xf0; break;
    case TRIPLE3: code[i] &= 0x7f; break;
    }
  }
}
static bool already_loaded(np_app *a, const uint8_t *code, size_t n) {
  uint8_t memory[8192], wanted[8192];
  np_raw_info info;
  if (!n || n > sizeof wanted || classify(code, n, &info) == NP_RAW_INVALID) return false;
  n = info.program_bytes;
  size_t used = read_code_open(a, memory, true, NULL);
  if (used < n) return false;
  memcpy(wanted, code, n);
  unrelocate(wanted, n);
  unrelocate(memory, used);
  decoder d = {FIRST, 0};
  bool start = true;
  for (size_t i = 0; i <= used - n; i++) {
    if (start && !memcmp(memory + i, wanted, n)) return true;
    if (start && !memory[i]) continue;
    start = decode(&d, memory[i]) == GLOBAL_END;
  }
  return false;
}
bool np_hp41_startup_raw(np_app *a, const char *path, bool *changed, char *message, size_t size) {
  uint8_t code[8192];
  char detail[256] = "";
  size_t length = read_program_file(path, code, detail, sizeof detail);
  if (!length && *detail) {
    snprintf(message, size, "%s", detail);
    return false;
  }
  if (changed && already_loaded(a, code, length)) {
    *changed = false;
    return true;
  }
  bool ok = np_hp41_import_raw_report(a, code, length, message, size);
  if (changed) *changed = ok;
  if (ok && *detail && message && size) {
    size_t used = strlen(message);
    snprintf(message + used, size - used, " Warning: %s", detail);
  }
  return ok;
}
bool np_hp41_import_raw_file_report(np_app *a, const char *path, char *message, size_t size) {
  return np_hp41_startup_raw(a, path, NULL, message, size);
}
static bool import_raw_bytes(np_app *a, const uint8_t *code, size_t len, bool write, bool card,
                             bool replace) {
  if (!code || !len || len > 8192)
    return false;
  np_raw_info info;
  classify(code, len, &info);
  /* Foreign signatures still import: normalization repairs the offsets. */
  if (info.kind == NP_RAW_INVALID)
    return false;
  len = info.program_bytes;
  /* The 82104A's ROM turns the END of the program on a card into the permanent .END. */
  if (card)
    len -= 3;
  if (replace)
    return import_code(a, code, len, write, false, true);
  /* As GTO .. does before a card is read, an open last program gets its END first, so the
     imported programs follow it instead of joining it. */
  bool open = false;
  uint8_t *closed = malloc(8192 + 3);
  if (!closed)
    return false;
  read_code_open(a, closed, true, &open);
  if (open) {
    closed[0] = 0xc0;
    closed[1] = 0x00;
    closed[2] = 0x0d;
    memcpy(closed + 3, code, len);
    code = closed;
    len += 3;
  }
  bool ok = import_code(a, code, len, write, open, false);
  free(closed);
  return ok;
}
bool np_hp41_import_raw_bytes(np_app *a, const uint8_t *code, size_t len) {
  return import_raw_bytes(a, code, len, true, false, false);
}
static size_t instruction_bytes(const uint8_t *code, size_t i, size_t length);
static bool global_op(uint8_t op);
/* A card takes the place of the open last program, so it must be whole: a step before its last END, and after it no more
   than padding (null, or the 1A of old file transfers). */
static bool whole_card(const uint8_t *code, size_t len, size_t program) {
  bool step = false;
  for (size_t at = 0, n; at < program && !step; at += n) {
    if (!(n = instruction_bytes(code, at, program)))
      return false;
    step = code[at] && !(global_op(code[at]) && code[at + 2] < 0xf0);
  }
  for (size_t i = program; i < len; i++)
    if (code[i] && code[i] != 0x1a)
      return false;
  return step;
}
const char *np_hp41_card_warning(np_app *a) {
  if (!(np_capabilities(a) & NP_CAP_HP41) || user_program_runs(a)) return NULL;
  uint8_t code[8192];
  bool open;
  read_code_open(a, code, true, &open);
  return open ? "The last program has no END. Reading a card will replace it. "
                "To keep it, cancel and press GTO . . first.\n\nContinue?" : NULL;
}

bool np_hp41_read_card(np_app *a, const char *path, np_raw_info *info) {
  uint8_t code[8192];
  size_t len = read_program_file(path, code, NULL, 0);
  memset(info, 0, sizeof *info);
  info->kind = NP_RAW_INVALID;
  info->missing_registers = -1;
  if (!np_hp41_probe_bytes(a, code, len, info) || info->kind == NP_RAW_INVALID)
    return false;
  if (!whole_card(code, len, info->program_bytes)) {
    info->kind = NP_RAW_INVALID;
    return false;
  }
  bool replace = !user_program_runs(a);
  if (replace) {
    /* The program that makes way leaves its room too. */
    ram_image *r = read_ram(a);
    if (r && valid_layout(r)) {
      int previous, floor = free_address(r);
      int left = remove_open_program(r, &previous) + 1 - floor * 7;
      int need = (int)info->program_bytes;   /* the last three bytes are .END.'s */
      int over = need - left;
      info->missing_registers = over > 0 ? (over + 6) / 7 : 0;
    }
    free(r);
  }
  if (info->missing_registers > 0 || !import_raw_bytes(a, code, len, true, true, replace)) return false;
  a->programs_read++;
  return true;
}
static bool import_code(np_app *a, const uint8_t *code, size_t len, bool write,
                        bool closed_previous, bool replace_last) {
  ram_image *r = read_ram(a);
  if (!r)
    return false;
  if (!valid_layout(r)) {
    free(r);
    return false;
  }
  ram_image original = *r;
  int end = end_address(r), floor = free_address(r);
  if (!replace_last && (int)len > (end - floor) * 7) {
    free(r);
    return false;
  }
  int current = end * 7 + 2;
  int offset = ((r->bytes[current] & 1) * 256 + r->bytes[current - 1]) * 7 +
               ((r->bytes[current] & 14) >> 1);
  int previous = offset ? current + offset : 0;
  if (previous >= data_address(r) * 7) {
    free(r);
    return false;
  }
  if (replace_last)
    current = remove_open_program(r, &previous);
  else
    current = append_address(r);
  const int start = current + 1 - (closed_previous ? 3 : 0);
  decoder d = {FIRST, 0};
  int link = 0;
  for (size_t i = 0; i < len; i++, current--) {
    unsigned value = code[i];
    int kind = decode(&d, value);
    switch (kind) {
    case GLOBAL1:
      link = previous ? previous - current : 0;
      if (link < 0 || link / 7 > 511) {
        free(r);
        return false;
      }
      previous = current;
      value = 0xc0 | ((link % 7) << 1) | ((link / 7) >> 8);
      break;
    case GLOBAL2:
      value = (link / 7) & 255;
      break;
    case GLOBAL_END:
      value = 0x0d;
      break;
    case GLOBAL_KEYCODE:
    case LOCAL2:
    case TRIPLE2:
      value = 0;
      break;
    case TRIPLE1:
      value &= 0xf0;
      break;
    case TRIPLE3:
      value &= 0x7f;
      break;
    }
    if (current < floor * 7 || !r->exists[current / 7]) {
      free(r);
      return false;
    }
    r->bytes[current] = value;
  }
  if (current < floor * 7 + 2) {   /* no room for .END. */
    free(r);
    return false;
  }
  int reg = current / 7;
  memset(r->bytes + reg * 7, 0, current % 7 + 1);
  if (current % 7 < 2) {
    reg--;
    if (reg < floor) {
      free(r);
      return false;
    }
    memset(r->bytes + reg * 7, 0, 7);
  }
  current = reg * 7 + 2;
  link = previous ? previous - current : 0;
  if (link / 7 > 511) {
    free(r);
    return false;
  }
  r->bytes[current] = 0xc0 | ((link % 7) << 1) | ((link / 7) >> 8);
  r->bytes[current - 1] = (link / 7) & 255;
  r->bytes[current - 2] = 0x2d;
  r->bytes[13 * 7] = reg & 255;
  r->bytes[13 * 7 + 1] = (r->bytes[13 * 7 + 1] & 0xf0) | (reg >> 8);
  /* The HP-41 fetches the next byte below the PC. Point just above the
     imported program and invalidate the cached line and old returns. */
  unsigned pc = start / 7 | (start % 7) << 12;
  memset(r->bytes + 11 * 7, 0, 14);
  r->bytes[12 * 7] = pc & 255;
  r->bytes[12 * 7 + 1] = pc >> 8;
  r->bytes[15 * 7] = 0xff;
  r->bytes[15 * 7 + 1] |= 0x0f;
  if (write)
    np_release(a);
  bool ok = !write || commit_program(a, &original, r);
  free(r);
  return ok;
}
/* HOLD_INPUT: the read-only Program Memory listing is a view and must not
 * disturb held keys; the export paths keep the
 * release, exactly as before. */
/* OPEN, when given, tells whether the last program was open: keyed in up to the permanent
   .END. without an END of its own. */
static size_t read_code_open(np_app *a, uint8_t code[8192], bool hold_input, bool *open) {
  if (open)
    *open = false;
  if (!hold_input)
    np_release(a);
  ram_image *r = read_ram(a);
  if (!r)
    return 0;
  if (!valid_layout(r)) {
    free(r);
    return 0;
  }
  int first = data_address(r) * 7 - 1, last = end_address(r) * 7 + 3;
  size_t n = 0, complete = 0, used = 0;
  decoder d = {FIRST, 0};
  for (int i = first; i >= last; i--) {
    if (!n && !r->bytes[i])
      continue;
    code[n++] = r->bytes[i];
    int state = decode(&d, r->bytes[i]);
    if (state == GLOBAL_END)
      complete = n;
    if (r->bytes[i] || state != SINGLE)
      used = n;
  }
  free(r);
  /* The last program in memory ends at the permanent .END. (outside the
     range read above), not at an END: a program keyed in without GTO ..
     is exactly that. Close it with an END so the catalog lists it and the
     exports carry it as a complete program. */
  if (used > complete && !d.text && used + 3 <= 8192) {
    /* Nulls between the last step and .END. are unused room, not the program's bytes. A
       null that belongs to the last step (the jump byte of GTO 01) is one of its bytes. */
    n = used;
    code[n++] = 0xc0;
    code[n++] = 0x00;
    code[n++] = 0x0d;
    complete = n;
    if (open)
      *open = true;
  }
  return complete;
}
static size_t read_code_held(np_app *a, uint8_t code[8192], bool hold_input) {
  return read_code_open(a, code, hold_input, NULL);
}
bool np_hp41_has_global_label(np_app *a, const char *name) {
  uint8_t code[8192];
  size_t len = read_code_held(a, code, true), name_len = strlen(name);
  decoder d = {FIRST, 0};
  for (size_t i = 0; i < len; i++) {
    if (decode(&d, code[i]) == GLOBAL_LBL && (code[i] & 15u) == name_len + 1 &&
        i + 2 + name_len <= len && !memcmp(code + i + 2, name, name_len))
      return true;
  }
  return false;
}

/* The global labels (at most 7 characters) of RAW bytes, in order; returns how many there are. */
static size_t global_labels(const uint8_t *code, size_t len, char labels[][8], size_t max) {
  decoder d = {FIRST, 0};
  size_t n = 0;
  for (size_t i = 0; i < len; i++) {
    if (decode(&d, code[i]) != GLOBAL_LBL) continue;
    size_t l = (size_t)(code[i] & 15u) - 1;
    if (l == 0 || l > 7 || i + 2 + l > len) continue;
    if (n < max) {
      memcpy(labels[n], code + i + 2, l);
      labels[n][l] = 0;
    }
    n++;
  }
  return n;
}

size_t np_hp41_duplicate_labels(np_app *a, const uint8_t *code, size_t len, char names[][8], size_t max) {
  char found[64][8];
  size_t total = global_labels(code, len, found, 64), n = 0;
  if (total > 64) total = 64;
  for (size_t i = 0; i < total; i++) {
    bool seen = false;
    for (size_t j = 0; j < n && j < max; j++) seen |= !strcmp(names[j], found[i]);
    if (seen || !np_hp41_has_global_label(a, found[i])) continue;
    if (n < max) memcpy(names[n], found[i], 8);
    n++;
  }
  return n < max ? n : max;
}

bool np_hp41_replace_labels(np_app *a, const uint8_t *code, size_t len, bool dry, size_t *removed,
                            int *registers, uint8_t *saved, size_t capacity, size_t *saved_len,
                            char *error, size_t size) {
  char wanted[64][8];
  size_t want = global_labels(code, len, wanted, 64);
  if (want > 64) want = 64;
  size_t count = np_hp41_programs(a, NULL, 0), drop[128], dropped = 0, kept = 0;
  int freed = 0;
  if (count > 128) count = 128;
  for (size_t i = 0; i < count; i++) {
    uint8_t bytes[8192];
    size_t n = np_hp41_program_bytes(a, i, bytes, sizeof bytes);
    char have[64][8];
    size_t labels = n ? global_labels(bytes, n, have, 64) : 0;
    if (labels > 64) labels = 64;
    bool match = false;
    for (size_t j = 0; j < labels && !match; j++)
      for (size_t k = 0; k < want && !match; k++) match = !strcmp(have[j], wanted[k]);
    if (!match) continue;
    drop[dropped++] = i;
    freed += (int)((n + 6) / 7);
    if (saved && kept + n <= capacity) {
      memcpy(saved + kept, bytes, n);
      kept += n;
    }
  }
  if (removed) *removed = dropped;
  if (registers) *registers = freed;
  if (saved_len) *saved_len = kept;
  if (dry) return true;
  for (size_t k = dropped; k > 0; k--)
    if (!np_hp41_delete_program(a, drop[k - 1], error, size)) return false;
  return true;
}

static bool valid_new_label(np_app *a, const uint8_t *code, size_t len,
                            char *error, size_t size) {
  if (len < 8 || code[2] < 0xf2 || code[2] > 0xf8 ||
      code[3] || 3u + (code[2] & 15u) + 3u > len) {
    snprintf(error, size, "Enter a valid HP-41 program name.");
    return false;
  }
  char label[8];
  size_t n = (code[2] & 15) - 1;
  memcpy(label, code + 4, n);
  label[n] = 0;
  if (strlen(label) != n || strspn(label, " ") == n) {
    snprintf(error, size, "Enter a valid HP-41 program name.");
    return false;
  }
  /* HP-41CX Owner's Manual, vol. 2, pp. 157 and 299. The ALPHA
     keyboard's comma, period and colon cannot be used in global labels. */
  const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcde0123456789 %<>$-+*=?/^~\x0d\x1d";
  if (strspn(label, alphabet) != n) {
    snprintf(error, size, "Use HP-41 Alpha characters in the program name.");
    return false;
  }
  if (n == 1 && strchr("ABCDEFGHIJabcde", label[0])) {
    snprintf(error, size, "That single letter is reserved for a local HP-41 label.");
    return false;
  }
  if (np_hp41_has_global_label(a, label)) {
    snprintf(error, size, "That program name is already in use.");
    return false;
  }
  return true;
}

/* New programs share the same append path as RAW imports. A dry run stages
   the RAM image without releasing a key or writing any of that image. */
static bool append_program(np_app *a, const uint8_t *code, size_t len, bool write, bool card,
                           char *error, size_t size) {
  if (!a || !a->sim || !code || len < 3 || len > 8192) {
    snprintf(error, size, "Missing or oversized HP-41 program.");
    return false;
  }
  if (code[0] >= 0xc0 && code[0] <= 0xcd && code[2] >= 0xf0 &&
      !valid_new_label(a, code, len, error, size))
    return false;
  decoder d = {FIRST, 0};
  for (size_t i = 0; i < len; i++) {
    if (decode(&d, code[i]) == GLOBAL_END) {
      if (i + 1 == len && !(code[i] & 0x20))
        goto complete;
      break;
    }
  }
  snprintf(error, size, "Finish the new program with one END.");
  return false;

complete:
  if (write) {
    chip_t *cpu = sim_get_next_chip(a->sim, NULL);
    int reg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
    uint64_t status;
    if (reg < 0 || !sim_read_register(a->sim, cpu, reg, 0, &status) ||
        (status & (1u << 13)) || a->pressed != NP_NO_KEY) {
      snprintf(error, size, "Stop the HP-41 user program and release the keyboard before editing.");
      return false;
    }
  }
  if (import_raw_bytes(a, code, len, write, card, false))
    return true;
  snprintf(error, size, "Cannot append the program. Check that the calculator is initialized and has room.");
  return false;
}
bool np_hp41_append_program(np_app *a, const uint8_t *code, size_t len, bool write,
                            char *error, size_t size) {
  return append_program(a, code, len, write, false, error, size);
}
bool np_hp41_append_card(np_app *a, const uint8_t *code, size_t len, bool write,
                         char *error, size_t size) {
  return append_program(a, code, len, write, true, error, size);
}

void np_hp41_free_label(np_app *a, const char prefix[3], unsigned suffix, char label[8]) {
  memcpy(label, prefix, 3);
  label[7] = 0;
  do {
    for (int i = 0; i < 4; i++)
      label[3 + i] = 'A' + ((suffix >> (12 - i * 4)) & 15);
    suffix++;
  } while (np_hp41_has_global_label(a, label));
}

const char *np_hp41_card_entry_keys(const uint8_t *code, size_t length) {
  decoder d = {FIRST, 0};
  for (size_t i = 0; i + 1 < length; i++)
    if (decode(&d, code[i]) == DOUBLE1 && code[i] == 0xcf &&
        code[i + 1] >= 0x6b && code[i + 1] <= 0x6f)
      return "A–J";
  return "A–E";
}

void np_hp41_entry_label(const char label[8], uint8_t bytes[NP_HP41_ENTRY_LABEL_BYTES]) {
  bytes[0] = 0xc0;
  bytes[1] = 0;
  bytes[2] = 0xf8;
  bytes[3] = 0;
  memcpy(bytes + 4, label, 7);
}

static size_t read_code(np_app *a, uint8_t code[8192]) {
  return read_code_held(a, code, false);
}
static bool write_code(const char *path, const uint8_t *code, size_t length) {
  return length && np_write_file_atomic(path, code, length);
}
size_t np_hp41_all_program_bytes(np_app *a, uint8_t *out, size_t capacity) {
  uint8_t code[8192];
  size_t length = read_code(a, code);
  if (length > capacity)
    return 0;
  memcpy(out, code, length);
  return length;
}
bool np_hp41_export_raw(np_app *a, const char *path) {
  uint8_t code[8192];
  size_t length = read_code(a, code);
  return write_code(path, code, length);
}
/* Global labels contain at most fourteen bytes even in imported RAW. */
static void label_text(char out[64], const uint8_t *bytes, size_t n) {
  char *p = out;
  for (size_t i = 0; i < n; i++) {
    unsigned c = bytes[i];
    if (c == 13 || c == 29 || c == 94 || c == 126) {
      const char *glyph = np_hp41_alpha_glyph(c);
      size_t len = strlen(glyph);
      memcpy(p, glyph, len);
      p += len;
    } else
      *p++ = c >= 32 && c < 127 ? (char)c : '?';
  }
  *p = 0;
}

void np_hp41_labels(np_app *a, np_hp41_label_fn visit, void *user) {
  uint8_t code[8192];
  size_t len = read_code_held(a, code, true);
  decoder d = {FIRST, 0};
  for (size_t i = 0; i < len; i++) {
    if (decode(&d, code[i]) != GLOBAL_LBL) continue;
    unsigned n = code[i] & 15;
    if (n < 2 || n > 8 || i + n >= len) continue;
    visit(user, code + i + 2, n - 1);
  }
}

size_t np_hp41_programs(np_app *a, np_program_info *items, size_t capacity) {
  uint8_t code[8192];
  /* The catalog is a pure view, like the listing:
   * read without releasing held keys. The RAW export paths keep their
   * own read_code loops. */
  size_t length = read_code_held(a, code, true), count = 0, start = 0;
  decoder d = {FIRST, 0};
  char name[64] = "";
  for (size_t i = 0; i < length; i++) {
    int state = decode(&d, code[i]);
    if (state == GLOBAL_LBL && !name[0]) {
      size_t n = (code[i] & 15);
      if (n > 1 && i + n < length)
        label_text(name, code + i + 2, n - 1);
    }
    if (state == GLOBAL_END) {
      if (items && count < capacity) {
        if (name[0])
          snprintf(items[count].name, sizeof items[count].name, "%s", name);
        else
          snprintf(items[count].name, sizeof items[count].name, "(unnamed) #%zu", count + 1);
        items[count].bytes = i + 1 - start;
      }
      count++;
      start = i + 1;
      name[0] = 0;
    }
  }
  return count;
}
size_t np_hp41_program_bytes(np_app *a, size_t index, uint8_t *out, size_t capacity) {
  uint8_t code[8192];
  size_t length = read_code_held(a, code, true), count = 0, start = 0;
  decoder d = {FIRST, 0};
  for (size_t i = 0; i < length; i++)
    if (decode(&d, code[i]) == GLOBAL_END) {
      if (count++ == index) {
        size_t bytes = i + 1 - start;
        if (!out || bytes > capacity) return 0;
        memcpy(out, code + start, bytes);
        return bytes;
      }
      start = i + 1;
    }
  return 0;
}

bool np_hp41_export_program(np_app *a, const char *path, size_t index) {
  uint8_t code[8192];
  np_release(a);
  return write_code(path, code, np_hp41_program_bytes(a, index, code, sizeof code));
}

/* ---- Read-only Program Memory listing -------
 *
 * Rendered from the same code stream read_code() takes, with the byte forms
 * of tools/hp41_raw_compile.py inverted through the ROM-derived tables
 * (native/hp41_display_table.h). tests/hp41_program_memory.c checks the
 * text line by line against the real ROM's own SST display (as
 * tests/hp41_listing.c walks it), so the listing stays the firmware's.
 * Reading only walks RAM images; every register, the program pointer and
 * the running mode are untouched. */

/* The register operands the ROM names (tools/hp41_raw_compile.py's STACK
 * and synthetic tables, both ROM-derived); 0x00-0x63 are "00".."99". */
static const char *operand_name(unsigned b) {
  static const char *const names[0x1A] = {
      "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", /* 0x66 */
      "T", "Z", "Y", "X", "L",                           /* 0x70 */
      "M", "N", "O", "P", "Q", "|-",                     /* 0x75 */
      "a", "b", "c", "d", "e",                           /* 0x7B */
  };
  if (b < 0x66 || b > 0x7f)
    return NULL;
  return names[b - 0x66];
}

static void operand_text(unsigned b, char *out, size_t size) {
  bool ind = b & 0x80;
  b &= 0x7f;
  const char *name = operand_name(b);
  if (name)
    snprintf(out, size, "%s%s", ind ? "IND " : "", name);
  else
    snprintf(out, size, "%s%02u", ind ? "IND " : "", b);
}

/* The Nut's local alpha label operands are case-sensitive. Their register
   aliases can use lowercase names in instructions that take a register. */
static void local_label_text(unsigned operand, char *out, size_t size) {
  if (operand >= 0x66 && operand <= 0x6f)
    snprintf(out, size, "%c", 'A' + operand - 0x66);
  else
    operand_text(operand, out, size);
}

/* Bytes of the instruction at I, by the same ranges decode() dispatches on.
 * 0 when the form runs past the stream (the caller renders those bytes). */
static size_t instruction_bytes(const uint8_t *code, size_t i, size_t length) {
  unsigned b = code[i];
  size_t n;
  if ((b >= 0x90 && b <= 0xb0) || (b >= 0xce && b <= 0xcf))
    n = 2;
  else if (b >= 0xb1 && b <= 0xbf)
    n = 2;
  else if (b >= 0xd0 && b <= 0xef)
    n = 3;
  else if (b >= 0xf0)
    n = 1 + (size_t)(b & 15);
  else if (b >= 0x1d && b <= 0x1f)
    n = i + 1 < length && code[i + 1] >= 0xf0 ? 2 + (size_t)(code[i + 1] & 15) : 1;
  else if (b >= 0xc0 && b <= 0xcd) {
    if (i + 2 >= length)
      return 0;
    n = code[i + 2] >= 0xf0 ? 3 + (size_t)(code[i + 2] & 15) : 3;
  } else
    n = 1;
  return i + n <= length ? n : 0;
}

/* A digit run (number entry) is one listing step, as the ROM shows it. */
static bool digit_byte(unsigned b) { return b >= 0x10 && b <= 0x1c; }

/* Decode only the live resident program region. The firmware's register C
 * holds the byte being fetched at the two RAM dispatch sites. Catalog END
 * restarts line numbering. NULL padding and digit continuations have no row. */
unsigned np_hp41_pointer_step(sim_t *sim, unsigned *program, bool exact) {
  *program = 0;
  uint64_t bounds, pointer;
  if (!sim_read_ram(sim, 13, &bounds) || !sim_read_ram(sim, 12, &pointer)) return 0;
  unsigned data = (bounds >> 12) & 0xfff, end = bounds & 0xfff;
  unsigned reg = pointer & 0xfff, byte = (pointer >> 12) & 15;
  if (end < 0xc0 || data > 0x200 || reg < end || reg >= data || byte > 6) return 0;
  uint8_t code[320 * 7];
  unsigned length = 0, wanted = (data - reg - 1)*7 + 6 - byte;
  for (unsigned at = data; at > end;) {
    uint64_t word;
    if (!sim_read_ram(sim, --at, &word)) return 0;
    for (int i = 6; i >= 0; i--) code[length++] = (word >> (8*i)) & 255;
  }
  unsigned line = 0;
  for (unsigned at = 0; at <= wanted && at < length;) {
    if (!code[at]) {at++; continue;}
    size_t n = instruction_bytes(code, at, length);
    if (!n) return 0;
    line++;
    if (at == wanted) return line;
    if (digit_byte(code[at])) {
      while (at+n < length && digit_byte(code[at+n])) n++;
    }
    if (!exact && wanted < at+n) return line;
    if (code[at] >= 0xc0 && code[at] <= 0xcd && code[at+2] < 0xf0) {
      line = 0;
      (*program)++;
    }
    at += n;
  }
  return 0;
}

static void append_bytes(char *out, size_t size, const uint8_t *code, size_t n) {
  for (size_t j = 0; j < n && strlen(out) + 4 < size; j++)
    snprintf(out + strlen(out), size - strlen(out), "%s%02X", j ? " " : "", code[j]);
}

/* The listing text of the step at [start, start+*len): the ROM display
 * forms, with the precise bytes when the form is not one of them. */
static void render_step(const uint8_t *code, size_t length, size_t start,
                        size_t *len, char *out, size_t size) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) {
    if (size) out[0] = 0;
    return;
  }
#endif
  unsigned b = code[start];
  out[0] = 0;
  char op[24];
  if (digit_byte(b)) {                     /* "1.5 E-3" as the ROM shows it */
    size_t n = 0;
    while (start + n < length && digit_byte(code[start + n]))
      n++;
    *len = n;
    for (size_t j = 0; j < n; j++) {
      unsigned d = code[start + j];
      const char *s = d == 0x1a ? "." : d == 0x1b ? " E" : d == 0x1c ? "-" : "";
      if (*s)
        snprintf(out + strlen(out), size - strlen(out), "%s", s);
      else
        snprintf(out + strlen(out), size - strlen(out), "%u", d - 0x10);
    }
    return;
  }
  size_t n = instruction_bytes(code, start, length);
  if (!n) {                                /* runs past the stream */
    n = length - start;
    *len = n;
    append_bytes(out, size, code + start, n);
    return;
  }
  *len = n;
  if (n >= 3 && b >= 0xc0 && b <= 0xcd && code[start + 2] >= 0xf0) {
    unsigned count = code[start + 2] & 15;
    const uint8_t *payload = code + start + 3;
    unsigned key = count ? payload[0] : 0;
    const uint8_t *chars = payload + (count ? 1 : 0);
    unsigned nchars = count ? count - 1 : 0;
    char text[64];
    label_text(text, chars, nchars);
    if (key == 0x00 && nchars) {
      snprintf(out, size, "LBL \"%s\"", text);
      return;
    }
    if (code[start + 1] == 0x00 && key == 0x7f && nchars) {
      snprintf(out, size, "\x01\"%s\"", text);   /* appended text line */
      return;
    }
  }
  if (n == 3 && b >= 0xc0 && b <= 0xcd && code[start + 2] < 0xf0) {
    snprintf(out, size, "%s", code[start + 2] & 0x20 ? ".END." : "END"); /* END, however prefixed; a
                                     long GTO/XEQ (0xD0-0xEF) whose label is 0x0D is not */
    return;
  }
  if ((b == 0x1d || b == 0x1e) && n >= 2 && code[start + 1] >= 0xf0) {
    unsigned count = code[start + 1] & 15;
    const uint8_t *chars = code + start + 2;
    char text[16];
    unsigned nchars = count;
    for (unsigned j = 0; j < nchars && j < sizeof text - 1; j++)
      text[j] = chars[j] >= 32 && chars[j] < 127 ? (char)chars[j] : '?';
    text[nchars < sizeof text - 1 ? nchars : sizeof text - 1] = 0;
    snprintf(out, size, "%s \"%s\"", b == 0x1d ? "GTO" : "XEQ", text);
    return;
  }
  if (b >= 0xf0) {
    unsigned count = b & 15;
    const uint8_t *chars = code + start + 1;
    unsigned nchars = count;
    bool append = count && chars[0] == 0x7f;
    if (append)
      chars++, nchars--;
    char text[16];
    for (unsigned j = 0; j < nchars && j < sizeof text - 1; j++)
      text[j] = chars[j] >= 32 && chars[j] < 127 ? (char)chars[j] : '?';
    text[nchars < sizeof text - 1 ? nchars : sizeof text - 1] = 0;
    snprintf(out, size, "%s\"%s\"", append ? "\x01" : "", text);
    return;
  }
  if (n == 2 && b >= 0xa0 && b <= 0xa7) {  /* XROM n,m */
    unsigned xrom = ((b & 7) << 2) | (code[start + 1] >> 6);
    unsigned function = code[start + 1] & 63;
    const char *name = hp41_xrom_fn[xrom][function];
    if (name)
      snprintf(out, size, "%s", name);
    else
      snprintf(out, size, "XROM %02u,%02u", xrom, function);
    return;
  }
  if (n == 2 && b >= 0x90 && b <= 0xb0) {  /* the operand functions */
    static const char *const operand_fn[] = {
        "RCL",   "STO",   "ST+",   "ST-",   "ST*",   "ST/",   "ISG",   "DSE",
        "VIEW",  "SIGREG", "ASTO", "ARCL",  "FIX",   "SCI",   "ENG",   "TONE", /* 0x90 */
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,                     /* 0xA0: XROM */
        "SF",    "CF",    "FS?C",  "FC?C",  "FS?",   "FC?",   "GTO",   "XEQ",  /* 0xA8 */
    };
    const char *name = NULL;
    if (b - 0x90 < sizeof operand_fn / sizeof *operand_fn)
      name = operand_fn[b - 0x90];
    if (!name || !*name) {                   /* unknown lead: the bytes */
      append_bytes(out, size, code + start, n);
      return;
    }
    unsigned operand = code[start + 1];
    if (b == 0xae) {        /* GTO IND and XEQ IND share the byte: bit 7 says which */
      operand_text(operand & 0x7f, op, sizeof op);
      snprintf(out, size, "%s IND %s", operand & 0x80 ? "XEQ" : "GTO", op);
      return;
    }
    if (b >= 0x9c && b <= 0x9f && !(operand & 0x80) && (operand & 0x7f) < 10)
      snprintf(out, size, "%s %u", name ? name : "?FN", operand);  /* FIX 4 */
    else {
      operand_text(operand, op, sizeof op);
      snprintf(out, size, "%s %s", name ? name : "?FN", op);
    }
    return;
  }
  if (n == 2 && b == 0xce) {
    operand_text(code[start + 1], op, sizeof op);
    snprintf(out, size, "X<> %s", op);
    return;
  }
  if (n == 2 && b == 0xcf) {
    local_label_text(code[start + 1], op, sizeof op);
    snprintf(out, size, "LBL %s", op);
    return;
  }
  if (n == 2 && b >= 0xb1 && b <= 0xbf) {
    snprintf(out, size, "GTO %02u", b - 0xb1);
    return;
  }
  if (n == 3 && b >= 0xd0 && b <= 0xef) {
    /* The lead's low nibble packs offset bits (its bit 0 the direction, per
     * the same arithmetic as classify() above); the label byte's bit 7 is
     * the packed direction. The listing shows the label operand alone. */
    local_label_text(code[start + 2] & 0x7f, op, sizeof op);
    snprintf(out, size, "%s %s", (b & 0xf0) == 0xd0 ? "GTO" : "XEQ", op);
    return;
  }
  if (n == 1) {
    const char *shown = hp41_rom_display[b];
    if (shown && *shown) {
      const char *canonical = hp41_canonical[b];
      if (strchr(shown, '?') && canonical && *canonical)
        shown = canonical;        /* '?' is the display's undecoded glyph */
      snprintf(out, size, "%s", shown);
      return;
    }
  }
  append_bytes(out, size, code + start, n);  /* the precise bytes */
}

/* Read the physical program arena in execution order, including the real
   permanent END. RAW interchange deliberately excludes that register. */
typedef struct {
  uint8_t bytes[0x200 * 7];
  int length, start, limit, previous_global;
} resident_program;

static bool global_op(uint8_t op) {
  return op >= 0xc0 && op <= 0xcd;
}

static bool locate_program(const ram_image *r, size_t index, resident_program *p) {
  int top = data_address(r) * 7 - 1;
  p->length = top - end_address(r) * 7 + 1;
  for (int i = 0; i < p->length; i++)
    p->bytes[i] = r->bytes[top - i];
  int start = 0, preceding = INT_MIN;
  for (int at = 0; at < p->length;) {
    int n = instruction_bytes(p->bytes, at, p->length);
    if (!n)
      return false;
    if (global_op(p->bytes[at]) && p->bytes[at + 2] < 0xf0) {
      if (!index) {
        if (start && at == p->length - 3) {
          int first = start;
          while (first < at && !p->bytes[first])
            first++;
          if (first == at)
            return false; /* empty .END. after the last program */
        }
        p->start = start;
        p->limit = at + n;
        p->previous_global = preceding == INT_MIN ? INT_MIN : preceding - start;
        return true;
      }
      index--;
      start = at + n;
      preceding = at;
    }
    at += n;
  }
  return false;
}

int np_hp41_read_program_with_bytes(np_app *a,size_t index,np_hp41_listing *out,uint8_t *bytes,size_t capacity) {
  if (!out || !a || !a->sim)
    return -1;
  memset(out, 0, sizeof *out);
  resident_program p;
  ram_image *r = read_ram(a);
  bool found = r && valid_layout(r) && locate_program(r, index, &p);
  free(r);
  if (!found)
    return -1;
  /* RAW drops leading holes before the first program. Keep offsets suitable
     for callers that associate these rows with np_hp41_program_bytes. */
  if (!index)
    while (p.start < p.limit && !p.bytes[p.start])
      p.start++;
  if (p.limit - p.start == 3 && (p.bytes[p.start + 2] & 0x20))
    return -1;
  out->bytes = p.limit - p.start;
  if (bytes) {
    if ((size_t)out->bytes>capacity) return -1;
    memcpy(bytes,p.bytes+p.start,out->bytes);
  }
  for (int at = p.start; at < p.limit;) {
    if (!p.bytes[at]) {
      at++;
      continue;
    }
    if (out->count == NP_HP41_MAX_STEPS)
      return -1;
    np_hp41_step *row = &out->step[out->count++];
    row->number = out->count;
    row->offset = at - p.start;
    size_t width;
    render_step(p.bytes, p.limit, at, &width, row->display, sizeof row->display);
    row->length = width;
    const uint8_t *code = p.bytes + at;
    size_t from = 0, count = 0;
    if (code[0] >= 0xf1)
      from = 1, count = code[0] & 15;
    else if ((code[0] == 0x1d || code[0] == 0x1e) && width > 2)
      from = 2, count = code[1] & 15;
    else if (global_op(code[0]) && width > 4 && code[2] >= 0xf2)
      from = 4, count = (code[2] & 15) - 1;
    if (from == 1 && count && code[1] == 0x7f)
      from++, count--;
    row->alpha_count = from + count <= width && count <= sizeof row->alpha ? (uint8_t)count : 0;
    memcpy(row->alpha, code + from, row->alpha_count);
    if (!out->name[0] && global_op(p.bytes[at]) && p.bytes[at + 2] >= 0xf2) {
      int chars = (p.bytes[at + 2] & 15) - 1;
      label_text(out->name, p.bytes + at + 4, chars);
    }
    at += width;
  }
  if (!out->name[0])
    strcpy(out->name, "(unnamed)");
  return out->count;
}

int np_hp41_read_program(np_app *a,size_t index,np_hp41_listing *out) {
  return np_hp41_read_program_with_bytes(a,index,out,NULL,0);
}

/* Running a program compiles the distance to the label into each numeric GTO and
   XEQ. A short GTO keeps it in its second byte, a long GTO or XEQ in the low
   digit of the first byte, the second byte and the high bit of the label. */
static bool same_apart_from_distance(const uint8_t *a, const uint8_t *b, size_t n) {
  if (n == 2 && a[0] >= 0xb1 && a[0] <= 0xbf)
    return a[0] == b[0];
  if (n == 3 && a[0] >= 0xd0 && a[0] <= 0xef)
    return !((a[0] ^ b[0]) & 0xf0) && !((a[2] ^ b[2]) & 0x7f);
  return !memcmp(a, b, n);
}

/* Prefer the ROM's mnemonic whenever it assembles to the original bytes.
   This also disambiguates synthetic registers, assigned global keys, and
   nonprinting ALPHA characters. DISTANCES keeps a compiled branch as BYTES. */
static char *disassemble(const uint8_t *code, size_t length, bool resident, int previous_global,
                         bool unlinked, bool distances, const int *byte_lines, int *step_lines) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return NULL;
#endif
  if (!code || !length || length > 8192)
    return NULL;
  size_t capacity = length * 64 + 1, used = 0, at = 0;
  char *text = malloc(capacity);
  if (!text)
    return NULL;
  unsigned step = 0;
  bool last_digit = false, last_literal = false;
  while (at < length) {
    bool separator = resident && !code[at] && last_digit;
    if (resident) {
      while (at < length && !code[at])
        at++;
      if (at == length)
        break;
    }
    char shown[128], candidate[130];
    size_t n = 1;
    render_step(code, length, at, &n, shown, sizeof shown);
    if (!n || n > length - at) {
      free(text);
      return NULL;
    }
    snprintf(candidate, sizeof candidate, "%s", shown);
    if ((unsigned char)candidate[0] == 1)
      snprintf(candidate, sizeof candidate, "|-%s", shown + 1);
    uint8_t trial[1024];
    char err[128];
    size_t compiled = resident
                          ? np_hp41_assemble_editor(candidate, trial, sizeof trial, err, sizeof err)
                          : np_hp41_assemble(candidate, trial, sizeof trial, err, sizeof err);
    bool exact = (compiled == n || compiled == n + 3) &&
                 (distances ? !memcmp(trial, code + at, n) : same_apart_from_distance(trial, code + at, n));
    if (resident && n >= 3 && code[at] >= 0xc0 && code[at] <= 0xcd) {
      int distance = previous_global == INT_MIN ? 0 : (int)at - previous_global;
      unsigned link = ((code[at] & 1) * 256 + code[at + 1]) * 7 + ((code[at] & 14) >> 1);
      bool link_ok = link == (unsigned)distance || (unlinked && !link);
      /* Keyed-in ENDs read x9 to xF (PACK and DCPL bits aside); the ROM's MEMORY LOST writes
         the permanent .END. as C0 00 20, with no low bits. Either is END or .END. by name; a
         listing written back gives it a keyed-in END's bits. */
      if (link_ok && ((code[at + 2] & ~0x26) == 0x09 || (code[at + 2] & ~0x2f) == 0)) {
        strcpy(candidate, code[at + 2] & 0x20 ? ".END." : "END");
        exact = true;
      } else if (link_ok && code[at + 2] >= 0xf2 && !code[at + 3]) {
        /* Name-only global labels also acquire a link when placed in memory. */
        exact = compiled == n + 3 && !memcmp(trial + 2, code + at + 2, n - 2);
      } else
        exact = false;
      previous_global = (int)at;
    }
    /* The assembler separates consecutive number mnemonics automatically.
       Preserve the physical separator explicitly when either side is a
       synthetic digit run that requires literal bytes. */
    bool literal = !exact || strchr(candidate, ';');
    bool explicit_separator = separator && digit_byte(code[at]) && (last_literal || literal);
    if (step_lines) step_lines[step] = byte_lines[at];
    used += snprintf(text + used, capacity - used, "%02u ", ++step);
    if (!literal && !explicit_separator)
      used += snprintf(text + used, capacity - used, "%s\n", candidate);
    else {
      /* Break a long malformed digit run into bounded BYTES lines. */
      n = n > 128 ? 128 : n;
      used += snprintf(text + used, capacity - used, "%s", explicit_separator ? "BYTES 00" : "BYTES");
      for (size_t i = 0; i < n; i++)
        used += snprintf(text + used, capacity - used, " %02X", code[at + i]);
      if (code[at] >= 0xc0 && code[at] <= 0xcd && n >= 3)
        used += snprintf(text + used, capacity - used, " ; %s",
                         code[at + 2] < 0xf0 ? "END" : "global label");
      text[used++] = '\n';
      text[used] = 0;
    }
    last_literal = literal || explicit_separator;
    last_digit = digit_byte(code[at]);
    at += n;
  }
  return text;
}

char *np_hp41_disassemble(const uint8_t *code, size_t length) {
  return disassemble(code, length, false, INT_MIN, false, true, NULL, NULL);
}

bool np_hp41_single_instruction(const uint8_t *bytes, size_t n) {
  if (!n)
    return false;
  if (digit_byte(bytes[0])) {
    for (size_t i = 1; i < n; i++)
      if (!digit_byte(bytes[i]))
        return false;
    return true;
  }
  return instruction_bytes(bytes, 0, n) == n;
}

char *np_hp41_compile_editor_listing(const char *text, int *step_lines, char *error, size_t size) {
  uint8_t bytes[8192];
  int byte_lines[sizeof bytes];
  size_t length = np_hp41_assemble_editor_lines(text, bytes, sizeof bytes, error, size, byte_lines);
  return length ? disassemble(bytes, length, true, INT_MIN, true, false, byte_lines, step_lines) : NULL;
}

static char *resident_text(np_app *a, size_t index, bool distances) {
  ram_image *r = read_ram(a);
  resident_program p;
  char *text = NULL;
  if (r && valid_layout(r) && locate_program(r, index, &p)) {
    text = disassemble(p.bytes + p.start, p.limit - p.start, true, p.previous_global, false, distances,
                       NULL, NULL);
  }
  free(r);
  return text;
}

char *np_hp41_resident_text(np_app *a, size_t index) {
  return resident_text(a, index, false);
}

/* The same listing with each compiled branch as BYTES, as version 1.0 wrote it. */
char *np_hp41_resident_text_exact(np_app *a, size_t index) {
  return resident_text(a, index, true);
}

/* ROM DCPL45 clears the 12-bit magnitude, leaving the operand (including
   its direction bit) intact. DCPL55 clears the entire short-GTO link. */
static void decompile(uint8_t *code, int length) {
  for (int i = 0; i < length;) {
    int n = instruction_bytes(code, i, length);
    if (code[i] >= 0xb0 && code[i] <= 0xbf)
      code[i + 1] = 0;
    if (code[i] >= 0xd0 && code[i] <= 0xef) {
      code[i] &= 0xf0;
      code[i + 1] = 0;
    }
    i += n;
  }
}

static void set_link(uint8_t *op, int distance) {
  int registers = distance / 7;
  op[0] = 0xc0 | ((distance % 7) << 1) | (registers >> 8);
  op[1] = registers;
}

static int resident_step_bytes(const uint8_t *code, int at, int length) {
  if (!digit_byte(code[at]))
    return instruction_bytes(code, at, length);
  int end = at + 1;
  while (end < length && digit_byte(code[end]))
    end++;
  return end - at;
}

/* Compare program instructions without their resident global link, compiled
   branch distance or the ROM-maintained PACK/DECOMPILE bits. A RAM PC points
   to the last byte of the current instruction, or the byte preceding line one
   for line zero. */
static bool same_step(const uint8_t *a, const uint8_t *b, int width) {
  if (global_op(a[0]) && global_op(b[0])) {
    if (width == 3 && a[2] < 0xf0 && b[2] < 0xf0)
      return ((a[2] ^ b[2]) & ~6) == 0;
    return !memcmp(a + 2, b + 2, width - 2);
  }
  return same_apart_from_distance(a, b, width);
}

/* The bytes of the unchanged steps before and after an edit. */
static void unchanged_steps(const resident_program *p, const uint8_t *replacement, int n, int *before,
                            int *after) {
  const uint8_t *original = p->bytes + p->start;
  int old = p->limit - p->start, prefix = 0;
  while (prefix < old && prefix < n) {
    int width = resident_step_bytes(original, prefix, old);
    if (width != (int)resident_step_bytes(replacement, prefix, n) ||
        !same_step(original + prefix, replacement + prefix, width))
      break;
    prefix += width;
  }
  /* Align the two suffixes at complete instruction boundaries. */
  int src = prefix, dst = prefix, suffix = 0;
  while (src < old && dst < n) {
    int a = resident_step_bytes(original, src, old), b = resident_step_bytes(replacement, dst, n);
    if (old - src == n - dst && a == b) {
      suffix = same_step(original + src, replacement + dst, a) ? suffix + a : 0;
      src += a;
      dst += b;
    } else if (old - src > n - dst) {
      src += a;
      suffix = 0;
    } else {
      dst += b;
      suffix = 0;
    }
  }
  *before = prefix;
  *after = suffix;
}

static int edit_offset(int pc, const resident_program *p, const uint8_t *replacement, int n) {
  int prefix, suffix, old = p->limit - p->start;
  if (pc < p->start)
    return pc;
  if (pc >= p->limit)
    return pc + n - old;
  unchanged_steps(p, replacement, n, &prefix, &suffix);
  if (pc < p->start + prefix)
    return pc;
  if (pc >= p->limit - suffix)
    return pc + n - old;
  return p->start + prefix - 1;
}

/* The listing leaves out the direction of a compiled GTO or XEQ. The ROM keeps it
   when it clears the distance, so an unchanged step keeps it too. */
static void keep_directions(const resident_program *p, uint8_t *replacement, int n) {
  int prefix, suffix, old = p->limit - p->start;
  unchanged_steps(p, replacement, n, &prefix, &suffix);
  for (int part = 0; part < 2; part++) {
    const uint8_t *from = p->bytes + p->start + (part ? old - suffix : 0);
    uint8_t *to = replacement + (part ? n - suffix : 0);
    int length = part ? suffix : prefix;
    for (int at = 0; at < length; at += instruction_bytes(to, at, length))
      if (to[at] >= 0xd0 && to[at] <= 0xef)
        to[at + 2] = (to[at + 2] & 0x7f) | (from[at + 2] & 0x80);
  }
}

/* PKIOAS packs the area below .END. before counting room for programs.
   A live I/O buffer moves as a whole, including any zero data registers. */
static int pack_buffers(ram_image *r) {
  const int end = end_address(r);
  int dest = end;
  while (dest > 0xc0 && r->exists[dest - 1])
    dest--;
  const uint8_t empty[7] = {0};
  for (int src = dest; src < end;) {
    const uint8_t *reg = r->bytes + src * 7;
    if (!memcmp(reg, empty, 7))
      break;
    bool assignment = (reg[6] >> 4) == 15;
    int count = assignment ? 1 : reg[5];
    if (!count || count > end - src)
      return -1;
    bool live = assignment ? reg[0] || reg[3] : reg[6] >> 4;
    if (live) {
      memmove(r->bytes + dest * 7, reg, count * 7);
      dest += count;
    }
    src += count;
  }
  return dest;
}

/* Pack only at instruction boundaries. Zero operands and ALPHA bytes are
   data. A gap between two digit runs needs exactly one separating NULL. */
static bool pack_image(ram_image *r, uint8_t *code, int length, int edit_start, int edit_limit, int *pc,
                       char *error, size_t size) {
  int top = data_address(r) * 7 - 1;
  int floor = pack_buffers(r) * 7;
  if (floor < 0) {
    snprintf(error, size, "Invalid HP-41 I/O buffer length below program memory.");
    return false;
  }
  int dst = 0, previous = -1, program = 0, mapped = *pc;
  int gap = 0;
  bool digit = false, changed = false;
  for (int src = 0; src < length;) {
    int n = instruction_bytes(code, src, length);
    if (!n) {
      snprintf(error, size, "Truncated HP-41 instruction at byte %d.", src + 1);
      return false;
    }
    unsigned op = code[src];
    if (!op) {
      if (*pc == src)
        mapped = dst - 1;
      gap++;
      src++;
      continue;
    }
    bool global = global_op(op);
    bool end = global && code[src + 2] < 0xf0;
    bool final = src + n == length;
    if (final && !end) {
      snprintf(error, size, "The listing must end with END.");
      return false;
    }
    if (gap && digit && digit_byte(op)) {
      code[dst++] = 0;
      gap--;
    }
    if (gap && !end && dst > program)
      changed = true;
    gap = 0;
    digit = digit_byte(op);
    uint8_t flags = end ? code[src + 2] : 0;
    if (end) {
      bool standard = (flags & ~0x66) == 9;
      if (changed || (src >= edit_start && src < edit_limit) || (standard && (flags & 2)))
        decompile(code + program, dst - program);
      if (standard)
        flags &= ~6; /* PACK and DCPL are complete. */
    }
    if (final) {
      /* Permanent .END. occupies bytes 2,1,0 of its register. Put the
         alignment padding in RAM after compacting the scratch stream. */
      int address = top - dst;
      if (address - 2 < floor) {
        snprintf(error, size,
                 "Program memory needs %d more register(s). Reduce SIZE or shorten the listing.",
                 (floor + 2 - address + 6) / 7);
        return false;
      }
      int final_reg = (address - 2) / 7;
      int final_offset = top - (final_reg * 7 + 2);

      memset(r->bytes + floor, 0, top - floor + 1);
      for (int i = 0; i < dst; i++)
        r->bytes[top - i] = code[i];
      uint8_t link[2];
      set_link(link, previous < 0 ? 0 : final_offset - previous);
      r->bytes[final_reg * 7 + 2] = link[0];
      r->bytes[final_reg * 7 + 1] = link[1];
      r->bytes[final_reg * 7] = flags | 0x20;
      r->bytes[13 * 7] = final_reg;
      r->bytes[13 * 7 + 1] = (r->bytes[13 * 7 + 1] & 0xf0) | (final_reg >> 8);
      if (*pc >= src)
        mapped = final_offset + (*pc - src);
      *pc = mapped;
      return true;
    }
    if (*pc >= src && *pc < src + n)
      mapped = dst + (*pc - src);
    memmove(code + dst, code + src, n);
    if (global) {
      set_link(code + dst, previous < 0 ? 0 : dst - previous);
      previous = dst;
    }
    if (end) {
      code[dst + 2] = flags;
      program = dst + n;
      changed = false;
    }
    dst += n;
    src += n;
  }
  snprintf(error, size, "Missing HP-41 END.");
  return false;
}

/* TBITMA uses one bit per row and column in RAM registers 10 and 15. */
static void keymap_bit(ram_image *r, unsigned key, bool set) {
  if (!key || key > 80)
    return;
  unsigned k = key - 1, nibble = 5 + 2 * (k / 16) + (k % 8) / 4;
  if (nibble >= 14)
    return;
  unsigned bit = 4 * nibble + k % 4;
  uint8_t *byte = &r->bytes[(k & 8 ? 15 : 10) * 7 + bit / 8];
  if (set)
    *byte |= 1u << (bit % 8);
  else
    *byte &= ~(1u << (bit % 8));
}

/* Applying an assigned label replaces the previous assignment for that key.
   Within an imported sequence the last assignment wins, as with ASN. */
static void assigned_labels(const uint8_t *bytes, int length, int keys[81]) {
  for (int i = 0; i < length;) {
    int n = instruction_bytes(bytes, i, length);
    if (!n)
      break;
    if (global_op(bytes[i]) && bytes[i + 2] >= 0xf1) {
      unsigned key = bytes[i + 3];
      if (key && key <= 80)
        keys[key] = i + 3;
    }
    i += n;
  }
}

static void update_assignments(ram_image *r, const resident_program *p, uint8_t *stream, int length,
                               int replacement_length) {
  int before[81] = {0}, replacement[81] = {0};
  assigned_labels(p->bytes + p->start, p->limit - p->start, before);
  assigned_labels(stream + p->start, replacement_length, replacement);
  for (int i = 0; i < length;) {
    int width = instruction_bytes(stream, i, length);
    if (!width)
      return; /* pack_image reports the malformed instruction. */
    if (global_op(stream[i]) && stream[i + 2] >= 0xf1) {
      unsigned key = stream[i + 3];
      if (key && key <= 80 && replacement[key] && i + 3 != p->start + replacement[key])
        stream[i + 3] = 0;
    }
    i += width;
  }
  int after[81] = {0};
  assigned_labels(stream, length, after);
  for (unsigned k = 1; k <= 80; k++) {
    if (!before[k] && !replacement[k])
      continue;
    bool assigned = after[k] != 0;
    for (int reg = 0xc0; reg < end_address(r) && (r->bytes[reg * 7 + 6] >> 4) == 15; reg++) {
      for (int slot = 0; slot <= 3; slot += 3) {
        if (r->bytes[reg * 7 + slot] != k)
          continue;
        if (replacement[k])
          memset(r->bytes + reg * 7 + slot, 0, 3);
        else
          assigned = true;
      }
    }
    keymap_bit(r, k, assigned);
  }
}

/* Take the last program, open up to the permanent .END., out of the image, as the 82104A does
   before it reads a program card. Its room is cleared down to .END.'s register. Returns the first
   free byte, the one after the last END, with that END's address in *PREVIOUS (0 without one). */
static int remove_open_program(ram_image *r, int *previous) {
  const int top = data_address(r) * 7 - 1;
  resident_program p = {0};
  p.length = top - end_address(r) * 7 + 1;
  for (int i = 0; i < p.length; i++)
    p.bytes[i] = r->bytes[top - i];
  p.limit = p.length;
  *previous = 0;
  for (int at = 0, n; at < p.length && (n = instruction_bytes(p.bytes, at, p.length)); at += n)
    if (global_op(p.bytes[at]) && p.bytes[at + 2] < 0xf0 && at + n < p.length) {
      p.start = at + n;
      *previous = top - at;
    }
  update_assignments(r, &p, p.bytes, p.start, 0);
  memset(r->bytes + end_address(r) * 7, 0, p.length - p.start);
  return top - p.start;
}

/* Status bit 13: a program is running, also while a function of it waits for a card. */
static bool user_program_runs(np_app *a) {
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int reg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
  uint64_t status;
  return reg >= 0 && sim_read_register(a->sim, cpu, reg, 0, &status) && (status & (1u << 13));
}

static bool edit_program(np_app *a, size_t index, const uint8_t *code, size_t n, char *error,
                          size_t size) {
  bool remove = !code && !n;
  if (!a || !a->sim || (!remove && (!code || !n || n > 8192))) {
    snprintf(error, size, "Missing or oversized HP-41 program.");
    return false;
  }
  ram_image *r = read_ram(a);
  resident_program p;
  bool ok = false;
  uint8_t *stream = NULL;
  if (!r || !valid_layout(r) || !locate_program(r, index, &p)) {
    snprintf(error, size, "Cannot locate this program in HP-41 RAM.");
    goto done;
  }
  /* A listing can contain several END-delimited programs. Check every
     instruction before looking at operands or writing any register. */
  bool end = false;
  for (size_t at = 0; at < n;) {
    size_t width = instruction_bytes(code, at, n);
    if (!width) {
      snprintf(error, size, "Truncated HP-41 instruction at byte %zu.", at + 1);
      goto done;
    }
    end = global_op(code[at]) && code[at + 2] < 0xf0;
    if (end && (code[at + 2] & 0x20) && at + width != n) {
      snprintf(error, size, "The permanent .END. must be last in memory.");
      goto done;
    }
    at += width;
  }
  if (!remove && n == (size_t)(p.limit - p.start) && !memcmp(p.bytes + p.start, code, n)) {
    ok = true;
    goto done;
  }
  if (!remove && !end) {
    snprintf(error, size, "The listing must finish with END.");
    goto done;
  }
  if (!remove) {
    char *old_text =
        disassemble(p.bytes + p.start, p.limit - p.start, true, p.previous_global, false, false, NULL, NULL);
    uint8_t exported[8192];
    if (old_text) {
      size_t old = np_hp41_assemble_editor(old_text, exported, sizeof exported, error, size);
      free(old_text);
      if (old == n && !memcmp(code, exported, n)) {
        ok = true;
        goto done;
      }
    }
  }
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  uint64_t status;
  int status_reg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
  if (status_reg < 0 || !sim_read_register(a->sim, cpu, status_reg, 0, &status)) {
    snprintf(error, size, "Cannot read the HP-41 execution state.");
    goto done;
  }
  if ((status & (1u << 13)) || a->pressed != NP_NO_KEY) {
    snprintf(error, size, "Stop the HP-41 user program and release the keyboard before editing.");
    goto done;
  }

  ram_image original = *r;
  int suffix = p.limit;
  /* A final .END. can replace an ordinary last END plus the empty .END.
     Elsewhere the next program must still have an ordinary END before it. */
  bool permanent_end = !remove && (code[n - 1] & 0x20);
  if (permanent_end && suffix <= p.length - 3) {
    int at = suffix;
    while (at < p.length - 3 && !p.bytes[at])
      at++;
    if (at != p.length - 3) {
      snprintf(error, size,
               "Another program follows this one. Use END here and .END. at the end of memory.");
      goto done;
    }
    suffix = p.length;
  }
  bool append_dot = suffix == p.length && !permanent_end;
  int length = p.start + (int)n + p.length - suffix + (append_dot ? 3 : 0);
  stream = malloc(length);
  if (!stream) {
    snprintf(error, size, "Out of memory preparing HP-41 edit.");
    goto done;
  }
  memcpy(stream, p.bytes, p.start);
  if (n) {
    memcpy(stream + p.start, code, n);
    keep_directions(&p, stream + p.start, (int)n);
  }
  memcpy(stream + p.start + n, p.bytes + suffix, p.length - suffix);
  if (append_dot)
    memcpy(stream + length - 3, "\xc0\x00\x2d", 3);

  const int top = data_address(r) * 7 - 1;
  unsigned pcword = r->bytes[12 * 7] + 256u * r->bytes[12 * 7 + 1];
  int address = (pcword & 0xfff) * 7 + (pcword >> 12);
  int pc = edit_offset(top - address, &p, code, n);
  if (suffix != p.limit && top - address >= p.limit)
    pc = length - 1;
  update_assignments(r, &p, stream, length, n);
  if (!pack_image(r, stream, length, p.start, p.start + n, &pc, error, size))
    goto done;
  /* DCPLRT clears the seven user return addresses (11 and 12) and
     restores the relocated PC. PUTPCF invalidates the cached line number. */
  if (!(status & (1u << 10)) && address >= end_address(&original) * 7 && address <= top + 1) {
    address = top - pc;
    pcword = (address / 7) | ((address % 7) << 12);
  }
  memset(r->bytes + 11 * 7, 0, 14);
  r->bytes[12 * 7] = pcword;
  r->bytes[12 * 7 + 1] = pcword >> 8;
  r->bytes[15 * 7] = 0xff;
  r->bytes[15 * 7 + 1] |= 0x0f;
  ok = commit_program(a, &original, r);
  if (!ok)
    snprintf(error, size, "HP-41 RAM write failed; the prior image was restored.");
done:
  free(stream);
  free(r);
  return ok;
}

bool np_hp41_edit_program(np_app *a, size_t index, const uint8_t *code, size_t n, char *error,
                          size_t size) {
  if (!code) {
    snprintf(error, size, "Missing HP-41 program.");
    return false;
  }
  return edit_program(a, index, code, n, error, size);
}

static int listing_target(np_app *a, const uint8_t *name, size_t length) {
  uint8_t code[8192];
  size_t size = read_code_held(a, code, true);
  int index = 0, match = -1;
  bool named = false;
  for (size_t at = 0; at < size;) {
    size_t width = instruction_bytes(code, at, size);
    if (!width)
      return -2;
    if (global_op(code[at])) {
      if (code[at + 2] < 0xf0) {
        index++;
        named = false;
      } else if (!named && width >= 5) {
        named = true;
        if (width - 4 == length && !memcmp(code + at + 4, name, length)) {
          if (match >= 0)
            return -2;
          match = index;
        }
      }
    }
    at += width;
  }
  return match;
}

bool np_hp41_import_listing(np_app *a, uint8_t *code, size_t length, int *index, int *targets,
                            char *error, size_t size) {
  if (!a || !a->sim || !code || !length || !index) {
    snprintf(error, size, "Missing HP-41 program listing.");
    return false;
  }
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int reg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
  uint64_t status;
  if (reg < 0 || !sim_read_register(a->sim, cpu, reg, 0, &status) ||
      (status & (1u << 13)) || a->pressed != NP_NO_KEY) {
    snprintf(error, size, "Stop the HP-41 user program and release the keyboard before editing.");
    return false;
  }
  ram_image *original = read_ram(a);
  if (!original || !valid_layout(original)) {
    free(original);
    snprintf(error, size, "Cannot read the HP-41 program memory.");
    return false;
  }
  int first = -1, imported = 0;
  size_t start = 0, name_length = 0;
  const uint8_t *name = NULL;
  bool dirty = a->dirty;
  bool ok = true;
  for (size_t at = 0; ok && at < length;) {
    size_t width = instruction_bytes(code, at, length);
    if (!width) break;
    size_t next = at + width;
    if (global_op(code[at])) {
      if (code[at + 2] < 0xf0) {
        /* A permanent END by itself describes an empty tail. The importer
           maintains its own permanent END after the last program. */
        if (at != start || !(code[at + 2] & 0x20)) {
          int target = name ? listing_target(a, name, name_length) : -1;
          if (target < -1) {
            snprintf(error, size, "More than one HP-41 program has the imported name.");
            ok = false;
            break;
          }
          code[at + 2] &= ~0x20;
          if (target < 0) {
            target = (int)np_hp41_programs(a, NULL, 0);
            ok = np_hp41_import_raw_bytes(a, code + start, next - start);
            if (!ok) snprintf(error, size, "Cannot append the HP-41 program. Check the available memory.");
          } else {
            ok = edit_program(a, target, code + start, next - start, error, size);
          }
          if (ok) {
            if (first < 0) first = target;
            targets[imported++] = target;
          }
        }
        start = next;
        name = NULL;
      } else if (!name && width >= 5) {
        name = code + at + 4;
        name_length = width - 4;
      }
    }
    at = next;
  }
  if (ok && start != length) {
    snprintf(error, size, "The listing must finish with END.");
    ok = false;
  }
  if (!ok && first >= 0) {
    ram_image *current = read_ram(a);
    if (!current || !commit_program(a, current, original))
      snprintf(error, size, "Could not restore the prior HP-41 program memory.");
    else
      a->dirty = dirty;
    free(current);
  }
  if (ok && first >= 0) *index = first;
  free(original);
  return ok;
}

bool np_hp41_delete_program(np_app *a, size_t index, char *error, size_t size) {
  if (index >= np_hp41_programs(a, NULL, 0)) {
    snprintf(error, size, "No HP-41 program selected.");
    return false;
  }
  return edit_program(a, index, NULL, 0, error, size);
}

/* A FAT can describe user code on its own page or on the second page
 * of the same module. The high two bits of a ROM word are FAT flags. */
static void rom_entries(sim_t *sim, unsigned bank, unsigned page,
                        np_hp41_rom_entry_fn visit, void *data) {
  unsigned base = page << 12;
  rom_word_t id,count,hi,lo;
  if (!sim_read_rom(sim,bank,base,&id) || id>31 ||
      !sim_read_rom(sim,bank,base+1,&count) || !count || count>64 ||
      !sim_read_rom(sim,bank,base+2+2*count,&hi) || hi ||
      !sim_read_rom(sim,bank,base+3+2*count,&lo) || lo) return;
  for (unsigned i=0;i<count;i++) {
    if (!sim_read_rom(sim,bank,base+2+i*2,&hi) || !(hi&0x200) ||
        !sim_read_rom(sim,bank,base+3+i*2,&lo)) continue;
    unsigned offset=((hi&255)<<8)|(lo&255);
    if (offset & 0x8000) offset=0x1000+(offset & 0xfff);
    if (offset>=0x2000 || base+offset>0xffff) continue;
    if (offset>=0x1000) {
      plugin_module_t *first=NULL,*second=NULL;
      if (!sim_get_page_info(sim,bank,page,&first,NULL,NULL) ||
          !sim_get_page_info(sim,bank,page+1,&second,NULL,NULL) || !first || first!=second) continue;
    }
    unsigned addr=base+offset;
    rom_word_t op, length;
    if (!sim_read_rom(sim,bank,addr,&op) || !global_op(op&255) ||
        !sim_read_rom(sim,bank,addr+2,&length) || (length&0xf0)!=0xf0 || (length&15)<2) continue;
    char name[16];
    unsigned n=(length&15)-1;
    for (unsigned j=0;j<n;j++) {
      rom_word_t ch;
      if (!sim_read_rom(sim,bank,addr+4+j,&ch)) {n=j;break;}
      name[j]=(ch&255)>=32 && (ch&255)<127 ? (char)(ch&255) : '?';
    }
    if (n!=(length&15)-1) continue;
    name[n]=0;
    visit(NP_HP41_ROM_PROGRAM*(1+bank)+addr,name,data);
  }
}

void np_hp41_rom_catalog(sim_t *sim, np_hp41_rom_entry_fn visit, void *data) {
  for (int bank=0;bank<sim_get_max_rom_bank(sim);bank++)
    for (unsigned page=3;page<16;page++) rom_entries(sim,bank,page,visit,data);
}

typedef struct { unsigned address, first, end; } rom_span;
static void bound_entry(unsigned key,const char *name,void *ref) {
  rom_span *span=ref;
  unsigned addr=key&0xffff;
  if (addr<=span->address && addr>span->first) span->first=addr;
  if (addr>span->address && addr<span->end) span->end=addr;
}

static rom_span rom_bounds(sim_t *sim,unsigned bank,unsigned addr) {
  unsigned page=addr>>12;
  rom_span span={addr,0,(page+1)<<12};
  plugin_module_t *owner=NULL, *adjacent=NULL;
  sim_get_page_info(sim,bank,page,&owner,NULL,NULL);
  if (page>3 && owner && sim_get_page_info(sim,bank,page-1,&adjacent,NULL,NULL) && owner==adjacent)
    rom_entries(sim,bank,page-1,bound_entry,&span);
  if (page<15 && owner && sim_get_page_info(sim,bank,page+1,&adjacent,NULL,NULL) && owner==adjacent) {
    span.end=(page+2)<<12;
    rom_entries(sim,bank,page+1,bound_entry,&span);
  }
  rom_entries(sim,bank,page,bound_entry,&span);
  return span;
}

/* Read a bounded instruction, including labels, text and grouped digits.
 * The same byte widths drive the listing and the execution lookup. */
static size_t rom_instruction(sim_t *sim,unsigned bank,unsigned at,unsigned end,
                              char *text,size_t size,bool *last) {
  uint8_t bytes[32];
  size_t count=0;
  while (count<sizeof bytes && at+count<end) {
    rom_word_t word;
    if (!sim_read_rom(sim,bank,at+count,&word)) break;
    bytes[count++]=word&255;
  }
  if (!count) return 0;
  size_t n=instruction_bytes(bytes,0,count);
  if (!n) return 0;
  *last=global_op(bytes[0]) && bytes[2]<0xf0;
  if (text) render_step(bytes,count,0,&n,text,size);
  else if (digit_byte(bytes[0])) while (n<count && digit_byte(bytes[n])) n++;
  if (digit_byte(bytes[0]) && n==count) {
    rom_word_t word;
    while (at+n<end && sim_read_rom(sim,bank,at+n,&word) && digit_byte(word&255)) n++;
  }
  return n;
}

unsigned np_hp41_rom_step(sim_t *sim,unsigned *program,bool exact) {
  uint64_t pc;
  if (!sim_read_ram(sim,12,&pc)) return 0;
  unsigned address=pc&0xffff, bank=sim_effective_rom_bank(sim,address);
  rom_span span=rom_bounds(sim,bank,address);
  if (!span.first) return 0;
  unsigned line=0;
  for (unsigned at=span.first;at<=address;) {
    rom_word_t word;
    if (!sim_read_rom(sim,bank,at,&word)) break;
    if (!(word&255)) {at++;continue;}
    bool last;
    size_t n=rom_instruction(sim,bank,at,span.end,NULL,0,&last);
    if (!n) break;
    line++;
    if (at==address || (!exact && address<at+n)) {
      *program=NP_HP41_ROM_PROGRAM*(bank+1)+span.first;
      return line;
    }
    if (last) break;
    at+=n;
  }
  return 0;
}

char *np_hp41_rom_listing_codes(sim_t *sim,unsigned key,bool include_codes) {
  unsigned bank=key/NP_HP41_ROM_PROGRAM-1, address=key&0xffff;
  rom_span span=rom_bounds(sim,bank,address);
  if (!span.first || span.first!=address) return NULL;
  size_t capacity=(span.end-address)*(include_codes?124:120)+1, used=0;
  char *rows=calloc(capacity,1);
  if (!rows) return NULL;
  unsigned line=0;
  for (unsigned at=address;at<span.end;) {
    rom_word_t word;
    if (!sim_read_rom(sim,bank,at,&word)) break;
    if (!(word&255)) {at++;continue;}
    char text[96];
    bool last;
    size_t n=rom_instruction(sim,bank,at,span.end,text,sizeof text,&last);
    if (!n) break;
    used+=(size_t)snprintf(rows+used,capacity-used,"%u  %s",++line,text);
    if (include_codes) {
      rows[used++]='\t';
      for (size_t i=0;i<n;i++) {
        sim_read_rom(sim,bank,at+i,&word);
        used+=(size_t)snprintf(rows+used,capacity-used,"%s%02X",i?" ":"",word&255);
      }
    }
    rows[used++]='\n';
    rows[used]=0;
    if (last) break;
    at+=n;
  }
  return rows;
}

char *np_hp41_rom_listing(sim_t *sim,unsigned key) {
  return np_hp41_rom_listing_codes(sim,key,false);
}
