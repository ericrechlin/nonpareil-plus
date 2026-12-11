/* SPDX-License-Identifier: GPL-3.0-only
 * HP-41 ROM images (.ROM) as modules: see hp41_rom.h. The conversion is
 * tools/hp41_rom2mod.py's (tests/hp41_rom_load.c checks a one-page
 * conversion against it byte for byte), with the bank layouts added.
 */
#include "hp41_rom.h"
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#define HEADER_SIZE 729u
#define RECORD_SIZE 5188u
#define PAGE_WORDS 4096u

static bool fail(char *why, size_t size, const char *text) {
  if (why && size) snprintf(why, size, "%s", text);
  return false;
}
bool np_hp41_rom_named(const char *name) {
  size_t n = name ? strlen(name) : 0;
  return n > 4 && name[n - 4] == '.' && tolower((unsigned char)name[n - 3]) == 'r' &&
         tolower((unsigned char)name[n - 2]) == 'o' && tolower((unsigned char)name[n - 1]) == 'm';
}
static unsigned word(const unsigned char *data, unsigned page, unsigned at) {
  const unsigned char *p = data + (size_t)page * NP_HP41_ROM_PAGE_BYTES + 2u * at;
  return (unsigned)p[0] << 8 | p[1];
}
/* tools/hp41_rom2mod.py has_fat: an XROM number (0-31) and 1 to 64 functions. */
static bool has_fat(const unsigned char *data, unsigned page) {
  unsigned w0 = word(data, page, 0), w1 = word(data, page, 1);
  return w0 <= 31 && w1 >= 1 && w1 <= 64;
}
/* Whether the function tables of pages [from, to) all have one XROM number
   (true when none has a table); *xrom gets it, or -1. */
static bool one_xrom(const unsigned char *data, unsigned from, unsigned to, int *xrom) {
  *xrom = -1;
  for (unsigned i = from; i < to; i++)
    if (has_fat(data, i)) {
      if (*xrom >= 0 && *xrom != (int)word(data, i, 0)) return false;
      *xrom = (int)word(data, i, 0);
    }
  return true;
}
static void answers(np_rom_plan *plan) {
  snprintf(plan->pages_answer, sizeof plan->pages_answer, "%s",
           plan->pages == 2 ? "A lower and an upper page" : "Separate pages");
  snprintf(plan->banks_answer, sizeof plan->banks_answer, "%s",
           plan->banks == NP_ROM_BANKED_PAIR ? "Banks of a lower and an upper page" : "Banks of one page");
}
bool np_hp41_rom_plan(const unsigned char *data, size_t size, np_rom_hint hint, np_rom_plan *plan,
                      char *why, size_t why_size) {
  memset(plan, 0, sizeof *plan);
  char text[200];
  if (!data || !size || size % NP_HP41_ROM_PAGE_BYTES) {
    snprintf(text, sizeof text, "This ROM image is %zu bytes: a .ROM file is whole 4K pages of 8192 bytes each. "
             "Nothing changed.", size);
    return fail(why, why_size, text);
  }
  unsigned n = (unsigned)(size / NP_HP41_ROM_PAGE_BYTES);
  if (size / NP_HP41_ROM_PAGE_BYTES > NP_HP41_ROM_MAX_PAGES) {
    snprintf(text, sizeof text, "This ROM image has %zu pages; a module holds %u at most (the ports' pages 8 to F). "
             "Nothing changed.", size / NP_HP41_ROM_PAGE_BYTES, NP_HP41_ROM_MAX_PAGES);
    return fail(why, why_size, text);
  }
  for (size_t i = 0; i < size; i += 2)
    if (data[i] > 3)
      return fail(why, why_size, "This file is not an HP-41 ROM image: its words must be big-endian ten-bit "
                                 "numbers (0 to 3FF). Nothing changed.");
  plan->pages = n;
  np_rom_layout pages = n == 1 ? NP_ROM_ONE_PAGE : n == 2 ? NP_ROM_PAGE_PAIR : NP_ROM_ORDERED;
  /* The bank layouts the pages fit: one page, every table with one XROM
     number; a lower and an upper page, each half its own. */
  int x, lower, upper;
  bool single = n >= 2 && n <= 4 && one_xrom(data, 0, n, &x);
  bool pair = !single && n % 2 == 0 && n / 2 >= 2 && n / 2 <= 4 && one_xrom(data, 0, n / 2, &lower) &&
              one_xrom(data, n / 2, n, &upper) && lower >= 0 && upper >= 0 && lower != upper;
  bool fits = single || pair;
  plan->banks = pair ? NP_ROM_BANKED_PAIR : NP_ROM_BANKED_PAGE;
  if (hint == NP_ROM_HINT_PAGES || n == 1) { plan->layout = pages; return true; }
  if (hint == NP_ROM_HINT_BANKS) {
    if (!fits && n > 4) {
      snprintf(text, sizeof text, "These %u pages cannot be banks: a page has 4 banks at most, and their function "
               "tables do not split into a lower and an upper page. Nothing changed.", n);
      return fail(why, why_size, text);
    }
    plan->layout = fits ? plan->banks : NP_ROM_BANKED_PAGE;
    return true;
  }
  /* Two function tables with one XROM number cannot both be visible: banks. */
  bool same = false;
  for (unsigned i = 0; i < n; i++)
    for (unsigned j = i + 1; j < n; j++)
      same |= has_fat(data, i) && has_fat(data, j) && word(data, i, 0) == word(data, j, 0);
  if (same) { plan->layout = fits ? plan->banks : pages; return true; }
  /* A later page starting with two zero words (no XROM number, no table)
     after a first page with a table: a bank (IR-PRINT.MOD's second) or a
     page of its own. Ask. */
  bool blank = false;
  for (unsigned i = 1; i < n; i++) blank |= !word(data, i, 0) && !word(data, i, 1);
  plan->layout = pages;
  if (fits && blank && has_fat(data, 0)) {
    plan->ask = true;
    answers(plan);
    snprintf(plan->question, sizeof plan->question,
             "This ROM image has %u pages, and the pages do not say how they are laid out: a page with no "
             "function table may be another bank of a page rather than a page of its own. Load them as:", n);
  }
  return true;
}

/* tools/hp41_rom2mod.py pack: four ten-bit words in five bytes. */
static void pack(const unsigned char *data, unsigned page, unsigned char *out) {
  for (unsigned k = 0; k < PAGE_WORDS; k += 4, out += 5) {
    unsigned w0 = word(data, page, k), w1 = word(data, page, k + 1), w2 = word(data, page, k + 2),
             w3 = word(data, page, k + 3);
    out[0] = (unsigned char)(w0 & 0xff);
    out[1] = (unsigned char)((w0 >> 8) | ((w1 << 2) & 0xfc));
    out[2] = (unsigned char)((w1 >> 6) | ((w2 << 4) & 0xf0));
    out[3] = (unsigned char)((w2 >> 4) | ((w3 << 6) & 0xc0));
    out[4] = (unsigned char)(w3 >> 2);
  }
}
static const char lcd[] = "@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_ !\"#$%&'()*+,-./0123456789:;<=>?";
unsigned char *np_hp41_rom_to_mod(const unsigned char *data, size_t size, np_rom_layout layout,
                                  const char *title, size_t *out_size) {
  np_rom_plan plan;
  if (!np_hp41_rom_plan(data, size, NP_ROM_HINT_PAGES, &plan, NULL, 0)) return NULL;
  unsigned n = plan.pages;
  if ((layout == NP_ROM_ONE_PAGE && n != 1) || (layout == NP_ROM_PAGE_PAIR && n != 2) ||
      (layout == NP_ROM_BANKED_PAGE && (n < 2 || n > 4)) ||
      (layout == NP_ROM_BANKED_PAIR && (n % 2 || n < 4 || n > 8)))
    return NULL;
  size_t total = HEADER_SIZE + (size_t)n * RECORD_SIZE;
  unsigned char *out = calloc(1, total);
  if (!out) return NULL;
  const char *t = title && *title ? title : "ROM";
  memcpy(out, "MOD1", 4);
  strncpy((char *)out + 5, t, 49);          /* Title[50]; Version .. Comments stay empty */
  unsigned char *h = out + 690;             /* Category Hardware MemModules XMemModules Original AppAutoUpdate NumPages */
  h[0] = 5; h[4] = 1; h[6] = (unsigned char)n;
  for (unsigned i = 0; i < n; i++) {
    unsigned char *r = out + HEADER_SIZE + (size_t)i * RECORD_SIZE;
    strncpy((char *)r, t, 19);              /* Name[20] */
    for (unsigned k = 0; k < 4; k++) r[20 + k] = (unsigned char)lcd[word(data, i, 0xffe - k) & 0x3f];   /* ID[9] */
    unsigned position = 0x1f, group = 0, bank = 1, bank_group = 0;
    switch (layout) {
    case NP_ROM_ONE_PAGE: break;
    case NP_ROM_PAGE_PAIR: position = i ? 0x3f : 0x2f; group = 1; break;
    case NP_ROM_ORDERED: position = 0x6f; group = 1; break;
    case NP_ROM_BANKED_PAGE: bank = i + 1; bank_group = 1; break;
    case NP_ROM_BANKED_PAIR:
      position = i < n / 2 ? 0x2f : 0x3f; group = 1; bank = i % (n / 2) + 1; bank_group = 1; break;
    }
    r[29] = (unsigned char)position; r[30] = (unsigned char)group; r[31] = (unsigned char)bank;
    r[32] = (unsigned char)bank_group;      /* RAM 0, WriteProtect 0 */
    r[35] = has_fat(data, i);
    pack(data, i, r + 36);
  }
  *out_size = total;
  return out;
}

static unsigned char *read_all(const char *path, size_t limit, size_t *size, bool *too_big) {
  *too_big = false;
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  unsigned char *data = NULL;
  size_t used = 0, room = 0;
  for (;;) {
    if (used == room) {
      if (room > limit) { *too_big = true; free(data); fclose(f); return NULL; }
      room = room ? room * 2 : 65536;
      unsigned char *next = realloc(data, room + 1);
      if (!next) { free(data); fclose(f); return NULL; }
      data = next;
    }
    size_t got = fread(data + used, 1, room - used, f);
    used += got;
    if (!got) break;
  }
  bool bad = ferror(f);
  fclose(f);
  if (bad) { free(data); return NULL; }
  *size = used;
  return data ? data : calloc(1, 1);
}
/* Whether the file at path holds exactly bytes. */
static bool holds(const char *path, const unsigned char *bytes, size_t size) {
  size_t got; bool too_big;
  unsigned char *data = read_all(path, size + 1, &got, &too_big);
  bool same = data && got == size && !memcmp(data, bytes, size);
  free(data);
  return same;
}
static bool exists(const char *path) { struct stat st; return !stat(path, &st); }
int np_hp41_rom_convert_file(const char *rom_path, const char *name, const char *dir, np_rom_hint hint,
                             char *out, size_t out_size, np_rom_plan *plan_out, char *why, size_t why_size) {
  np_rom_plan local, *plan = plan_out ? plan_out : &local;
  memset(plan, 0, sizeof *plan);
  if (out && out_size) *out = 0;
  if (!rom_path || !dir || !out || !out_size) { fail(why, why_size, "No ROM image was given. Nothing changed."); return NP_ROM_FAILED; }
  size_t size = 0; bool too_big;
  unsigned char *data = read_all(rom_path, (size_t)NP_HP41_ROM_MAX_PAGES * NP_HP41_ROM_PAGE_BYTES, &size, &too_big);
  if (!data) {
    if (too_big) {
      char text[160];
      snprintf(text, sizeof text, "This ROM image has more than %u pages; a module holds %u at most (the ports' "
               "pages 8 to F). Nothing changed.", NP_HP41_ROM_MAX_PAGES, NP_HP41_ROM_MAX_PAGES);
      fail(why, why_size, text);
    } else fail(why, why_size, "The ROM image could not be read. Nothing changed.");
    return NP_ROM_FAILED;
  }
  if (!np_hp41_rom_plan(data, size, hint, plan, why, why_size)) { free(data); return NP_ROM_FAILED; }
  if (plan->ask) { free(data); if (why && why_size) snprintf(why, why_size, "%s", plan->question); return NP_ROM_ASK; }
  /* The stem of the name picked: the Title as it is (printable ASCII), the
     file name with only letters, digits, '_', and '-' and '.' after the
     first (the Web's rule for a module it keeps, web/app.js
     retainDependencies). */
  const char *base = name && *name ? name : rom_path;
  for (const char *p = base; *p; p++)
    if (*p == '/' || *p == '\\') base = p + 1;
  char title[50], stem[40];
  size_t n = 0;
  for (const char *p = base; *p && n + 1 < sizeof title; p++) title[n++] = *p >= 32 && *p < 127 ? *p : '_';
  title[n] = 0;
  char *dot = strrchr(title, '.');
  if (dot && dot != title) *dot = 0;
  if (!*title) snprintf(title, sizeof title, "ROM");
  n = 0;
  for (const char *p = title; *p && n + 1 < sizeof stem; p++) {
    bool kept = isalnum((unsigned char)*p) || *p == '_' || ((*p == '-' || *p == '.') && n > 0);
    stem[n] = kept ? *p : '_';
    n++;
  }
  stem[n] = 0;
  size_t mod_size;
  unsigned char *mod = np_hp41_rom_to_mod(data, size, plan->layout, title, &mod_size);
  free(data);
  if (!mod) { fail(why, why_size, "The ROM image could not be converted. Nothing changed."); return NP_ROM_FAILED; }
#ifdef _WIN32
  if (_mkdir(dir) && errno != EEXIST) {
#else
  if (mkdir(dir, 0777) && errno != EEXIST) {
#endif
    free(mod);
    fail(why, why_size, "The folder for converted ROM images could not be made. Nothing changed.");
    return NP_ROM_FAILED;
  }
  /* <stem>.MOD, or the first <stem>-k.MOD that holds these bytes or is free:
     a module converted before (perhaps plugged in) is never overwritten. */
  char path[4096];
  int result = NP_ROM_FAILED;
  for (unsigned k = 1; k <= 99; k++) {
    char suffix[8] = "";
    if (k > 1) snprintf(suffix, sizeof suffix, "-%u", k);
#ifdef _WIN32
    int used = snprintf(path, sizeof path, "%s\\%s%s.MOD", dir, stem, suffix);
#else
    int used = snprintf(path, sizeof path, "%s/%s%s.MOD", dir, stem, suffix);
#endif
    if (used < 0 || (size_t)used >= sizeof path || (size_t)used >= out_size) break;
    if (exists(path)) {
      if (holds(path, mod, mod_size)) { result = NP_ROM_CONVERTED; break; }
      continue;
    }
    FILE *f = fopen(path, "wb");
    if (!f) break;
    bool ok = fwrite(mod, 1, mod_size, f) == mod_size;
    ok = !fclose(f) && ok;
    if (!ok) { remove(path); break; }
    result = NP_ROM_CONVERTED;
    break;
  }
  free(mod);
  if (result != NP_ROM_CONVERTED) {
    fail(why, why_size, "The converted module could not be written. Nothing changed.");
    return NP_ROM_FAILED;
  }
  snprintf(out, out_size, "%s", path);
  return NP_ROM_CONVERTED;
}
