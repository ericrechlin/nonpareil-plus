/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One bundled HP-41 module on one real calculator (41C,
 * 41CV or 41CX). One module and model per process: a module's own ROM code
 * runs when the calculator is turned on with it plugged in, and a fault in it
 * must not hide which module made it.
 * usage: np-hp41-module-catalog-test <model.kml> <module.mod> <mode> <scratch dir>
 *
 *  1. The MOD file: header, page count and page types (src/mod1_file.c).
 *  2. The port rules accept it and it installs in every port they offer, through
 *     the call the Modules windows use, named as the module lists name it.
 *  3. Every page of the file is in place: its bank, RAM where the file says RAM,
 *     and the position its MOD code asks for. Forth-41 on the 41CX is the one
 *     exception: its file fixes its pages at 04 and 05, the
 *     CX's Time module holds 05, and there its second page is at 07, where the
 *     ROM is documented for the CX.
 *  4. CATALOG 2 lists it as the HP-41CX Owner's Manual vol. 2 describes (section
 *     9 "The Catalogs", appendix H). Mode "os" is the HP-41C/CV catalog: each
 *     ROM page's header, then its functions. Mode "blocks" is the HP-41CX's
 *     (and the CCD module's, which replaces CATALOG 2): the ROM headers until
 *     R/S, then ENTER^ lists the functions of the header displayed.
 *  5. Its XROM numbers as the operating system resolves them (appendix H): XEQ
 *     "name" keyed into a program with the module in is stored as XROM mm,nn.
 *     With ",private" (41Z Complex) program memory is private, so the name is
 *     tried from the keyboard instead.
 *  6. The port rules still hold around it. Forth-41 on the
 *     41CX holds page 07, which the HP-IL module's own pages need, so there the
 *     HP-IL module is refused beside it instead.
 *  7. It moves to another port, and a saved state brings it back with what was
 *     written to its RAM.
 * tools/test_hp41_module_catalog.py runs it for every bundled third-party
 * module on every model with the mode observed there, and says what the other
 * modes are; see doc/native/hp41-third-party-modules.md.
 */
#include "app.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include "hp41_program.h"
#include "mod1_file.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char why[400], xmark[64];
static np_app *a;
static const char *path, *file, *mode;
static double rate;   /* cycles in one second of calculator time */

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s line %d: %s (%s); display=[%s]\n", \
  file, __LINE__, #x, why, a ? np_display_text(a) : ""); exit(1); } } while (0)

/* ---- calculator time and keys (HP-41 user key codes, native/keymaps.txt) ---- */
enum { K_PRGM = 3, K_ALPHA = 4, K_SHIFT = 31, K_XEQ = 32, K_RCL = 34, K_ENTER = 41, K_BACK = 44, K_RS = 84 };
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static bool trace, private_memory;   /* NP_MODULE_CATALOG_TRACE: the display after every key;
                                        mode ",private": the module leaves program memory private */
static void settle(void) {   /* run until the display has stopped changing (0.3 s; 5 s at most): the ROM has acted */
  char text[64] = "";
  for (double t = 0, stable = 0; t < 5 && stable < 0.3; t += 0.02) {
    run(0.02);
    const char *line = np_display_text(a);
    stable = strcmp(line, text) ? 0 : stable + 0.02;
    snprintf(text, sizeof text, "%s", line);
  }
}
static void press(int key) {   /* one key, 0.1 s down */
  sim_key(a->sim, key, true); run(0.1); sim_key(a->sim, key, false); run(0.1);
  if (trace) printf("  key %d: [%s]\n", key, np_display_text(a));
}
static void tap(int key) {   /* a key the calculator has had time to act on */
  press(key);
  settle();
}
/* Run until the ROM has finished with the last key: the CPU asleep and the key
   latch clear (5 s at most). A key pressed before that, while the latch still
   holds the last one, is lost, as on the calculator itself (rollover, not a
   queue: doc/native/keyboard-rollover.md). Naming a function the ROM looks up
   in every FAT can take it over half a second after the display has moved on. */
static void ready(void) {
  nut_reg_t *nut = get_chip_data(a->sim->first_chip);
  for (double t = 0; t < 5 && (nut->awake || nut->key_down || nut->kb_state != KB_IDLE); t += 0.02) run(0.02);
}
static void digit(int d) { np_key(a, '0' + d, true); run(0.1); np_key(a, '0' + d, false); run(0.1); }
static void type(const char *text) {   /* in Alpha mode a digit needs the shift key */
  for (; *text; text++) {
    if (*text >= '0' && *text <= '9') tap(K_SHIFT);
    np_key(a, *text, true); run(0.1); np_key(a, *text, false); run(0.1);
  }
}
static const char *trim(const char *s) {   /* the display without its padding */
  static char out[64];
  snprintf(out, sizeof out, "%s", s);
  size_t n = strlen(out);
  while (n && out[n - 1] == ' ') out[--n] = 0;
  return out;
}
/* The letters and digits of a name, uppercased: how the name in the FAT and
   the display of it are compared (the display marks a ROM program with a
   "raised T" before its name). The result is one of two buffers taken in
   turn, so that two names can be compared in one expression. */
static const char *norm(const char *s) {
  static char out[2][64];
  static unsigned turn;
  char *result = out[turn++ & 1];
  size_t n = 0;
  for (; *s && n + 1 < sizeof out[0]; s++)
    if ((*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9')) result[n++] = *s;
    else if (*s >= 'a' && *s <= 'z') result[n++] = (char)(*s == 'w' ? 'V' : *s - 'a' + 'A');   /* the display draws a lower-case w as v (native/app.c, "v before w") */
  result[n] = 0;
  return result;
}
static const char *base_name(const char *path) {
  const char *base = path, *p;
  for (p = path; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
  return base;
}

/* ---- 1. The MOD file ------------------------------------------------------ */
typedef struct {
  mod1_file_page_t spec;
  unsigned short rom[4096];   /* the unpacked image, for ROM pages */
} mod_page;
static mod1_file_header_t header;
static mod_page pg[255];
static unsigned npages;

static void unpack(const uint8_t *bin, unsigned short *rom) {   /* as src/modutil.c */
  for (int i = 0; i < 5120; i += 5) {
    *rom++ = (unsigned short)(((bin[i + 1] & 0x03) << 8) | bin[i]);
    *rom++ = (unsigned short)(((bin[i + 2] & 0x0f) << 6) | ((bin[i + 1] & 0xfc) >> 2));
    *rom++ = (unsigned short)(((bin[i + 3] & 0x3f) << 4) | ((bin[i + 2] & 0xf0) >> 4));
    *rom++ = (unsigned short)(((bin[i + 4] & 0xff) << 2) | ((bin[i + 3] & 0xc0) >> 6));
  }
}
static unsigned checksum(const unsigned short *rom) {   /* Zenrom pg. 101, src/modutil.c */
  unsigned sum = 0;
  for (int i = 0; i < 0xfff; i++) {
    sum += rom[i] & 0x3ff;
    sum = (sum & 0x3ff) + (sum >> 10);
  }
  return (-sum) & 0x3ff;
}
static const char *position(const mod1_file_page_t *p) {
  switch (p->Page) {
  case POSITION_ANY: return "any port page";
  case POSITION_LOWER: return "the lower page";
  case POSITION_UPPER: return "the upper page";
  case POSITION_EVEN: return "an even page";
  case POSITION_ODD: return "an odd page";
  case POSITION_ORDERED: return "pages in file order";
  default: return "a fixed page";
  }
}
static void read_mod(const char *path) {
  FILE *f = fopen(path, "rb");
  CHECK(f);
  CHECK(mod1_read_file_header(f, &header));
  CHECK(!fseek(f, 0, SEEK_END));
  long size = ftell(f);
  CHECK(size > 0 && !fseek(f, MOD1_HEADER_SIZE, SEEK_SET));
  bool mod2 = !memcmp(header.FileFormat, "MOD2", 4);
  CHECK(mod1_validate_file_header(&header, (size_t)size));
  npages = header.NumPages;
  snprintf(why, sizeof why, "%ld bytes hold %u pages; the header says %u", size - MOD1_HEADER_SIZE,
           (unsigned)((size - MOD1_HEADER_SIZE) / (mod2 ? 8260 : 5188)), npages);
  CHECK((size_t)(size - MOD1_HEADER_SIZE) == npages * (mod2 ? 8260u : 5188u));
  printf("MOD: %s \"%s\", part \"%s\", %s; %u pages, category %u, hardware %u\n", mod2 ? "MOD2" : "MOD1",
         header.Title, header.PartNumber, header.Author, npages, header.Category, header.Hardware);
  for (unsigned i = 0; i < npages; i++) {
    CHECK((mod2 ? mod2_read_page(f, &pg[i].spec) : mod1_read_page(f, &pg[i].spec)) && mod1_validate_page(&pg[i].spec));
    const mod1_file_page_t *p = &pg[i].spec;
    if (p->RAM) {
      printf("  page %u %-20s RAM, bank %u, %s, %s\n", i, p->Name, p->Bank, position(p),
             p->WriteProtect ? "write protected" : "writable");
      continue;
    }
    unpack(p->Image, pg[i].rom);
    unsigned stored = pg[i].rom[0xfff] & 0x3ff, computed = checksum(pg[i].rom);
    printf("  page %u %-20s ROM, bank %u, %s, page group %u, bank group %u; XROM word %u, %u functions; "
           "checksum %03X %s\n", i, p->Name, p->Bank, position(p), p->PageGroup, p->BankGroup,
           pg[i].rom[0] & 0x3ff, pg[i].rom[1] & 0x3ff, stored, stored == computed ? "correct" : "does not verify");
  }
  CHECK(!fclose(f));
}
/* Bank-switched pages: a bank group switches together (one page group) and
   holds banks 1, 2, ...; its pages may sit at two positions, lower and upper. */
static void check_page_types(void) {
  unsigned rom = 0, ram = 0, switched = 0;
  for (unsigned i = 0; i < npages; i++) {
    const mod1_file_page_t *p = &pg[i].spec;
    ram += p->RAM, rom += !p->RAM, switched += p->BankGroup != 0;
    if (!p->BankGroup) continue;
    for (unsigned j = 0; j < i; j++)
      if (pg[j].spec.BankGroup == p->BankGroup) {
        snprintf(why, sizeof why, "file pages %u and %u of bank group %u", j, i, p->BankGroup);
        CHECK(pg[j].spec.PageGroup == p->PageGroup && (pg[j].spec.Page != p->Page || pg[j].spec.Bank != p->Bank));
      }
  }
  for (unsigned group = 1; group <= MAX_BANK_GROUP; group++) {
    unsigned banks = 0;
    for (unsigned i = 0; i < npages; i++) if (pg[i].spec.BankGroup == group) banks |= 1u << (pg[i].spec.Bank - 1);
    if (!banks) continue;
    snprintf(why, sizeof why, "bank group %u holds bank bits %X", group, banks);
    CHECK(!(banks & (banks + 1)));   /* banks 1, 2, ... with none missing */
  }
  CHECK(!switched || switched == rom || header.Hardware == HARDWARE_HEPAX);   /* a module's whole ROM switches, or none */
  if (header.Hardware == HARDWARE_HEPAX) {
    CHECK(ram == (!strcmp(file, "HEPAX.MOD") || !strcmp(file, "HEP-MEM.MOD") ? 2 : 4));
    if (rom) {
      CHECK(rom == 4 && switched == 4);
    } else {
      for (unsigned i = 0; i < npages; i++)
        CHECK(pg[i].spec.Page == POSITION_ORDERED && pg[i].spec.Bank == 1 && !pg[i].spec.WriteProtect);
    }
  }
  printf("page types: %u ROM (%s), %u RAM, %u pages in bank groups\n", rom,
         switched ? "bank-switched" : "not bank-switched", ram, switched);
}

static unsigned span = 1;   /* the ports the module fills: pages that do not bank-switch each need one, and a port has two */
/* ---- The FAT of an XROM page: what CATALOG 2 lists ------------------------ */
typedef struct { unsigned number, prompt; bool user, programmable; char name[16], shown[16]; } fat_function;   /* shown: as CATALOG 2 shows it */
typedef struct { unsigned page, xrom, count, header; fat_function fn[64]; } source;
static source sources[16];
static unsigned nsources;

static const char LCD[] = "@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_ !\"#$%&'()*+{-}/0123456789~;<=>?";
static char lcd_char(unsigned code) {   /* a FAT character: six bits, bit 6 selects the second character set */
  unsigned index = code & 0x3f;
  if (!(code & 0x40)) return index < strlen(LCD) ? LCD[index] : '?';
  /* The lower-case letters of the second set (native/module_info.c's table):
     a-e, then a-o and p-z; its other characters are symbols, which the display
     shows as "?". */
  if ((index >= 0x01 && index <= 0x05) || (index >= 0x21 && index <= 0x2f)) return (char)('a' + (index & 0x0f) - 1);
  return index >= 0x30 && index <= 0x3a ? (char)('p' + index - 0x30) : '?';
}
/* Whether a ROM page starts a FAT the calculator lists: 1 to 64 entries and
   a blank entry after them. The XROM number is the low five bits of word 0. */
static bool has_fat(const unsigned short *rom) {
  unsigned count = rom[1] & 0x3ff;
  return count >= 1 && count <= 0x40 && !(rom[2 * count + 2] & 0x3ff) && !(rom[2 * count + 3] & 0x3ff);
}
/* The functions in the FAT that starts code[0]. An entry's address names the
   page its code is in, counted from the FAT's page: the page itself, the first
   or second page above it (an 8K module's lower page points into its upper
   one, Fun Stuff's into three pages), or the page below (how an upper page
   reaches its lower one). code[1..3] and below are those pages (NULL where
   the module has none). */
static void read_fat(const unsigned short *const code[4], const unsigned short *below, source *s) {
  memset(s, 0, sizeof *s);
  const unsigned short *rom = code[0];
  s->xrom = rom[0] & 0x1f; s->count = rom[1] & 0x3ff;
  for (unsigned k = 0; k < s->count; k++) {
    fat_function *fn = &s->fn[k];
    fn->number = k;
    unsigned pointer = rom[2 + 2 * k], jump = ((pointer & 0xff) << 8) | (rom[3 + 2 * k] & 0xff);
    unsigned selector = (jump >> 12) & 3;   /* bits 4 and 5 of the pointer word */
    const unsigned short *page = selector == 3 ? code[3] ? code[3] : below : code[selector];
    unsigned at = jump & 0xfff, n, i;
    if (!page || !at || at + 6 >= 0x1000) continue;
    fn->programmable = (page[at] & 0x3ff) != 0;   /* a zero first word marks a function that runs at once (V41 R9O: not programmable) */
    if (pointer & 0x200) {   /* a program: the global label it runs */
      fn->user = true;
      for (n = (page[at + 2] & 0xf) - 1, i = 0; i < n && i + 1 < sizeof fn->name; i++) {
        unsigned char c = page[at + 4 + i] & 0x7f;
        fn->name[i] = c >= 32 && c < 127 ? (char)c : '?';
        /* A label's lower-case f-z is drawn as the starburst (read as "?"), a-e
           as letters: DIST7's "t" and "*TRe" on the 41C, 41CV and 41CX. */
        fn->shown[i] = c > 'e' && c <= 'z' ? '?' : fn->name[i];
      }
      fn->name[i] = fn->shown[i] = 0;
    } else {                 /* a function: its name, written backwards from its entry */
      char text[16];
      for (n = 0; at - n > 0 && n < 12 && n + 2 < sizeof text;) {
        unsigned word = page[at - ++n];
        text[n - 1] = lcd_char(word);
        if (word & 0x80) break;   /* the end of the name */
      }
      for (i = 0; i < n && i + 1 < sizeof fn->name; i++) fn->name[i] = fn->shown[i] = text[i];
      fn->name[i] = fn->shown[i] = 0;
      /* A function that asks for its argument (STO ___, FIX ___) leaves XEQ
         "name" in a program waiting for it: read as src/modutil.c reads it. */
      fn->prompt = (page[at - 1] & 0x300) >> 8;
      if (fn->prompt && at >= 2 && !(page[at - 2] & 0x008)) fn->prompt |= (page[at - 2] & 0x300) >> 6;
    }
  }
  /* The HP-41CX lists as a header each name too long for XEQ, more than seven
     characters: the first one is where ENTER^ starts its block. */
  for (s->header = 0; s->header < s->count && strlen(s->fn[s->header].name) <= 7; s->header++);
}
static unsigned placed[255];
/* The module's XROM pages (bank 1, with a FAT) by page address: the order
   CATALOG 2 lists them in. */
static void find_sources(void) {
  static bool taken[255];
  nsources = 0;
  memset(taken, 0, sizeof taken);
  for (unsigned pass = 0; pass < npages; pass++) {
    unsigned best = npages;
    for (unsigned i = 0; i < npages; i++)
      if (pg[i].spec.Bank == 1 && !pg[i].spec.RAM && has_fat(pg[i].rom) && !taken[i] &&
          (best == npages || placed[i] < placed[best]))
        best = i;
    if (best == npages) break;
    taken[best] = true;
    snprintf(why, sizeof why, "%u XROM pages", nsources + 1);
    CHECK(nsources < sizeof sources / sizeof sources[0]);
    sources[nsources].page = best;
    const unsigned short *code[4] = { pg[best].rom, NULL, NULL, NULL }, *below = NULL;   /* the FAT's page, the module's pages above it and the one below */
    for (unsigned j = 0; j < npages; j++) {
      if (pg[j].spec.Bank != pg[best].spec.Bank) continue;
      for (unsigned d = 1; d < 4; d++) if (placed[j] == placed[best] + d) code[d] = pg[j].rom;
      if (placed[j] + 1 == placed[best]) below = pg[j].rom;
    }
    read_fat(code, below, &sources[nsources]);
    nsources++;
  }
  for (unsigned s = 0; s < nsources; s++) {
    printf("  XROM %2u (file page %u), %u functions:", sources[s].xrom, sources[s].page, sources[s].count);
    for (unsigned k = 0; k < sources[s].count; k++) printf(" %s%s%s", k ? "" : "[", sources[s].fn[k].name, k ? "" : "]");
    putchar('\n');
  }
}

/* ---- 2 and 3: install and placement -------------------------------------- */
static plugin_module_t *installed;
/* Forth-41's file fixes its pages at 04 and 05. On the 41CX,
   whose Time module holds 05, its second page takes the placement the ROM is
   documented with there (doc/native/hp41-third-party-modules.md). */
static bool forth_on_cx;
static unsigned documented_page(const mod1_file_page_t *p) { return forth_on_cx && p->Page == 5 ? 7 : p->Page; }

static void module_path(char *out, size_t size, const char *name) {   /* a sibling of the module */
  size_t directory = strlen(path) - strlen(base_name(path));
  snprintf(why, sizeof why, "the path of %s does not fit", name);
  CHECK(directory + strlen(name) + 1 < size);
  memcpy(out, path, directory);
  strcpy(out + directory, name);
}
/* Where file page i comes among the ORDERED pages of its page group. */
static unsigned ordered_index(unsigned i) {
  unsigned n = 0;
  for (unsigned j = 0; j < i; j++)
    n += pg[j].spec.PageGroup == pg[i].spec.PageGroup && pg[j].spec.Page == POSITION_ORDERED && pg[j].spec.RAM == pg[i].spec.RAM;
  return n;
}
static bool upper_or_odd(const mod1_file_page_t *p) { return p->Page == POSITION_UPPER || p->Page == POSITION_ODD; }
static void check_placement(int port) {
  unsigned start = (unsigned)(8 + 2 * (port - 1));
  installed = plugin_module_get_by_port(a->sim, port);
  snprintf(why, sizeof why, "nothing is in port %d", port);
  CHECK(installed);
  CHECK(!strcmp(base_name(plugin_module_get_path(installed)), base_name(file)));
  for (unsigned i = 0; i < npages; i++) {
    unsigned bank, page; bool ram, enable;
    snprintf(why, sizeof why, "the calculator has no page for file page %u", i);
    CHECK(sim_module_page_info(a->sim, installed, i, &bank, &page, &ram, &enable));
    placed[i] = page;
    const mod1_file_page_t *p = &pg[i].spec;
    snprintf(why, sizeof why, "file page %u is at page %X, bank %u", i, page, bank + 1);
    CHECK(bank == (unsigned)(p->Bank - 1) && ram == p->RAM && enable == (p->RAM && !p->WriteProtect));
    printf("  file page %u %-20s at page %X, bank %u, %s\n", i, p->Name, page, bank + 1,
           ram ? enable ? "RAM, writable" : "RAM, write protected" : "ROM");
  }
  for (unsigned i = 0; i < npages; i++) {
    const mod1_file_page_t *p = &pg[i].spec;
    snprintf(why, sizeof why, "file page %u is at page %X", i, placed[i]);
    if (header.Hardware == HARDWARE_HEPAX && !p->RAM) {   /* turned on with the module in: it has moved its ROM out of the port */
      snprintf(why, sizeof why, "HEPAX ROM bank %u is at page %X", p->Bank, placed[i]);
      CHECK(placed[i] == placed[0] && placed[0] < 8);
      if (!i) printf("  HEPAX ROM: banks 1-4 together at page %02X, where the module moves them at power-on "
                     "(05 on the 41C/CV, 06 on the 41CX); its RAM fills the port\n", placed[0]);
      continue;
    }
    if (p->Page < 16) CHECK(placed[i] == documented_page(p));
    else if (!p->PageGroup) CHECK(start <= placed[i] && placed[i] <= start + 2 * span - 1);
    else {
      /* LOWER/UPPER and EVEN/ODD pages share a base page; ORDERED pages run on from one. */
      bool ordered = p->Page == POSITION_ORDERED, parity = p->Page == POSITION_EVEN || p->Page == POSITION_ODD;
      unsigned base = placed[i] - (ordered ? ordered_index(i) : upper_or_odd(p) ? 1 : 0);
      for (unsigned j = 0; j < npages; j++) {
        const mod1_file_page_t *q = &pg[j].spec;
        if (q->PageGroup != p->PageGroup || q->RAM != p->RAM || (q->Page == POSITION_ORDERED) != ordered ||
            (q->Page == POSITION_EVEN || q->Page == POSITION_ODD) != parity)
          continue;
        snprintf(why, sizeof why, "file pages %u and %u of page group %u are not placed together", i, j, p->PageGroup);
        CHECK(placed[j] - (ordered ? ordered_index(j) : upper_or_odd(q) ? 1 : 0) == base);
      }
      snprintf(why, sizeof why, "file page %u is outside port %d", i, port);
      CHECK(start <= placed[i] && placed[i] <= start + 2 * span - 1);
      if (!ordered) {   /* a module of this set fits one port, so its pages start at the port's first */
        snprintf(why, sizeof why, "page group %u starts at page %X, not at port %d's page %X", p->PageGroup, base, port, start);
        CHECK(base == start);
      }
    }
  }
}

/* ---- 4. CATALOG 2 --------------------------------------------------------- */
#define MAX_ENTRIES 700
static char entry[MAX_ENTRIES][64], headers[MAX_ENTRIES][64];
static unsigned nentry, nheaders;

/* The lines the catalog shows, one per settled display, until it ends (the
   calculator shows X again) or more than enough lines are in: a block listing
   goes on past the module's pages, so a block check stops when it has them. */
static void collect(double limit, unsigned enough) {
  char text[64] = ""; double stable = 0; bool blank = true, recorded = false;
  nentry = 0;
  for (double t = 0; t < limit && nentry < MAX_ENTRIES; t += 0.01) {
    run(0.01);
    const char *line = trim(np_display_text(a));
    if (!*line) { blank = true; continue; }
    if (blank || strcmp(line, text)) { snprintf(text, sizeof text, "%s", line); stable = 0; recorded = false; }
    blank = false;
    stable += 0.01;
    if (stable < 0.14 || recorded) continue;
    recorded = true;
    if (!strcmp(text, xmark)) return;
    snprintf(entry[nentry++], sizeof entry[0], "%s", text);
    if (enough && nentry > enough) return;
  }
}
static void start_catalog(void) { tap(K_SHIFT); tap(K_ENTER); press(73); }   /* f CATALOG 2: the listing starts with the 2 */
static void print_entries(const char *what) {
  printf("%s (%u):", what, nentry);
  for (unsigned i = 0; i < nentry; i++) printf(" %s%s%s", i ? "" : "[", entry[i], i ? "" : "]");
  putchar('\n');
}
/* How many lines the module's pages contribute from XROM page from on: the
   rest of that page from function first, then every function of the pages
   after it, function by function. */
static unsigned expected(unsigned from, unsigned first) {
  unsigned n = 0;
  for (unsigned s = from; s < nsources; s++)
    for (unsigned k = s > from ? 0 : first; k < sources[s].count; k++) n++;
  return n;
}
/* The listing must begin with those functions, in FAT order. */
static void check_listing(unsigned from, unsigned first) {
  unsigned at = 0;
  for (unsigned s = from; s < nsources; s++)
    for (unsigned k = s > from ? 0 : first; k < sources[s].count; k++) {
      const char *want = norm(sources[s].fn[k].shown);
      if (!*want) {   /* a function named with symbols only: its line has no letters either */
        if (at < nentry && !*norm(entry[at])) at++;
        continue;
      }
      snprintf(why, sizeof why, "line %u of the listing is \"%s\", not \"%s\" (XROM %u,%02u)", at,
               at < nentry ? entry[at] : "the end of the listing", sources[s].fn[k].name, sources[s].xrom, k);
      CHECK(at < nentry && !strcmp(norm(entry[at]), want));
      at++;
    }
}
static const char *unblanked(const char *s) {
  static char out[2][64];
  static unsigned turn;
  char *result = out[turn++ & 1];
  size_t n = 0;
  for (; *s && n + 1 < sizeof out[0]; s++) if (*s != ' ') result[n++] = *s;
  result[n] = 0;
  return result;
}
/* Whether a catalog line shows a header name: exactly, blanks aside, or else as
   norm() reads them (symbols the display cannot draw), unless the line is
   exactly another of the module's headers. DIST7's " DIST7SURV2" and
   "DIST7SURV-2" are two headers, the same in norm(). */
static bool listed_as(const char *line, const char *name) {
  if (!strcmp(unblanked(line), unblanked(name))) return true;
  for (unsigned s = 0; s < nsources; s++)
    if (sources[s].header < sources[s].count && !strcmp(unblanked(line), unblanked(sources[s].fn[sources[s].header].name)))
      return false;
  return !strcmp(norm(line), norm(name));
}
static unsigned header_at(unsigned s) {   /* where the page's header is among the headers listed */
  if (sources[s].header == sources[s].count) return nheaders;
  const char *name = sources[s].fn[sources[s].header].name;
  for (unsigned i = 0; i < nheaders; i++) if (listed_as(headers[i], name)) return i;
  return nheaders;
}
/* Run the header listing and press R/S while the calculator shows name: the
   catalog stops on it. */
static bool stop_at(const char *name) {
  char text[64] = ""; double stable = 0; bool blank = true;
  for (double t = 0; t < 90; t += 0.01) {
    run(0.01);
    const char *line = trim(np_display_text(a));
    if (!*line) { blank = true; continue; }
    if (blank || strcmp(line, text)) { snprintf(text, sizeof text, "%s", line); stable = 0; }
    blank = false;
    stable += 0.01;
    if (stable < 0.12) continue;
    if (!strcmp(text, xmark)) return false;
    if (!listed_as(text, name)) continue;
    tap(K_RS);
    run(0.3);
    return listed_as(trim(np_display_text(a)), name);
  }
  return false;
}
/* R/S, then <-, ends a catalog that is still running: the calculator shows X again. */
static void leave_catalog(void) {
  char text[64] = ""; double stable = 0;
  if (!strcmp(trim(np_display_text(a)), xmark)) return;
  tap(K_RS);
  tap(K_BACK);
  for (double t = 0; t < 10; t += 0.01) {
    run(0.01);
    const char *line = trim(np_display_text(a));
    stable = strcmp(line, text) ? 0 : stable + 0.01;
    snprintf(text, sizeof text, "%s", line);
    snprintf(why, sizeof why, "the calculator shows \"%s\" after the catalog is ended, not X (\"%s\")", text, xmark);
    if (stable >= 0.3) {
      CHECK(!strcmp(text, xmark));
      return;
    }
  }
  CHECK(false);
}
static void catalog(void) {
  if (!strcmp(mode, "none")) {
    snprintf(why, sizeof why, "the module has %u XROM pages", nsources);
    CHECK(!nsources);
    *why = 0;
    start_catalog(); collect(30, 0);
    print_entries("CATALOG 2 (the module has no XROM page)");
  } else if (!strcmp(mode, "replaced")) {   /* the OS/X module replaces CATALOG 2 with its own */
    start_catalog(); collect(30, 0);
    print_entries("CATALOG 2 as the module replaces it");
    for (unsigned i = 0; i < nentry; i++)
      for (unsigned s = 0; s < nsources; s++)
        for (unsigned k = 1; k < sources[s].count; k++) {
          snprintf(why, sizeof why, "the module's function \"%s\" is listed", sources[s].fn[k].name);
          CHECK(strcmp(norm(entry[i]), norm(sources[s].fn[k].name)));
        }
  } else if (!strcmp(mode, "os")) {   /* the HP-41C/CV catalog: every function, page by page */
    snprintf(why, sizeof why, "the module has no XROM page");
    CHECK(nsources);
    *why = 0;
    start_catalog(); collect(200, 0);
    print_entries("CATALOG 2");
    check_listing(0, 0);
    snprintf(why, sizeof why, "CATALOG 2 lists %u lines; the module's pages have %u functions", nentry, expected(0, 0));
    CHECK(nentry == expected(0, 0));
  } else {   /* blocks, blocks-empty: the HP-41CX catalog */
    snprintf(why, sizeof why, "the module has no XROM page");
    CHECK(nsources);
    *why = 0;
    start_catalog(); collect(90, 0);
    print_entries("CATALOG 2, the ROM headers");
    memcpy(headers, entry, sizeof headers);
    nheaders = nentry;
    snprintf(why, sizeof why, "the headers do not include \"%s\"", sources[0].fn[sources[0].header].name);
    CHECK(header_at(0) < nheaders);
    for (unsigned s = 1, at = header_at(0); s < nsources; s++)
      if (header_at(s) < nheaders) {
        snprintf(why, sizeof why, "\"%s\" is listed out of page order", sources[s].fn[sources[s].header].name);
        CHECK(header_at(s) > at);
        at = header_at(s);
      }
    for (unsigned s = 0; s < nsources; s++) {
      const source *src = &sources[s];
      if (src->header == src->count) {
        printf("  XROM %u: \"%s\" is not a header here, so its functions end the block before it\n",
               src->xrom, src->fn[0].name);
        continue;
      }
      if (src->header)
        printf("  XROM %u: \"%s\" has seven characters or fewer, so the HP-41CX lists no header for it; its first "
               "header is \"%s\" (function %02u), and functions 01-%02u are in no block\n",
               src->xrom, src->fn[0].name, src->fn[src->header].name, src->header, src->header - 1);
      start_catalog();
      snprintf(why, sizeof why, "CATALOG 2 does not show \"%s\" to stop on", src->fn[src->header].name);
      CHECK(stop_at(src->fn[src->header].name));
      *why = 0;
      press(K_ENTER);   /* the functions after the header, then those of the pages after it */
      collect(200, expected(s, src->header + 1));
      leave_catalog();
      if (!strcmp(mode, "blocks-empty")) {
        snprintf(why, sizeof why, "%u lines are listed after ENTER^ on \"%s\"", nentry, src->fn[src->header].name);
        CHECK(!nentry);
        printf("  ENTER^ on \"%s\": no function is listed\n", src->fn[src->header].name);
      } else {
        check_listing(s, src->header + 1);
        printf("  ENTER^ on \"%s\": the %u functions of XROM %u from %02u on are listed, in FAT order\n",
               src->fn[src->header].name, expected(s, src->header + 1) - expected(s + 1, 0), src->xrom, src->header + 1);
      }
    }
  }
}

/* ---- 5. XROM numbers ------------------------------------------------------ */
static char names[4096][64];   /* every function name in the FATs the calculator can see */
static unsigned nnames;
static void read_page(unsigned bank, unsigned page, unsigned short *rom) {
  for (unsigned i = 0; i < 4096; i++) {
    rom_word_t word = 0;
    CHECK(sim_read_rom(a->sim, bank, page * 4096 + i, &word));
    rom[i] = word & 0x3ff;
  }
}
static void collect_names(void) {
  static unsigned short rom[4][4096], lower[4096];
  source s;
  for (unsigned bank = 0; bank < 4; bank++)
    for (unsigned page = 0; page < 16; page++) {
      plugin_module_t *owner; bool ram;
      if (!sim_get_page_info(a->sim, bank, page, &owner, &ram, NULL) || ram) continue;
      read_page(bank, page, rom[0]);
      if (!has_fat(rom[0])) continue;
      const unsigned short *code[4] = { rom[0], NULL, NULL, NULL }, *below = NULL;   /* the FAT's page, the pages above it that exist, and the one below */
      for (unsigned d = 1; d < 4 && page + d < 16; d++)
        if (sim_get_page_info(a->sim, bank, page + d, &owner, &ram, NULL) && !ram) { read_page(bank, page + d, rom[d]); code[d] = rom[d]; }
      if (page > 0 && sim_get_page_info(a->sim, bank, page - 1, &owner, &ram, NULL) && !ram) { read_page(bank, page - 1, lower); below = lower; }
      read_fat(code, below, &s);
      for (unsigned k = 0; k < s.count && nnames < 4096; k++) snprintf(names[nnames++], 64, "%s", norm(s.fn[k].name));
    }
}
static unsigned owners(const char *name) {
  unsigned n = 0;
  for (unsigned i = 0; i < nnames; i++) n += !strcmp(names[i], norm(name));
  return n;
}
static bool typeable(const char *name) {
  size_t n = strlen(name);
  if (!n || n > 7) return false;   /* an Alpha label is at most seven characters */
  for (; *name; name++) if (!((*name >= 'A' && *name <= 'Z') || (*name >= '0' && *name <= '9'))) return false;
  return true;
}
/* The XROM steps in program memory, as (mm, nn) pairs. */
static unsigned read_xrom_steps(unsigned (*steps)[2], unsigned capacity) {
  static uint8_t code[2048];
  np_hp41_listing listing;
  int count = np_hp41_read_program(a, 0, &listing);
  snprintf(why, sizeof why, "the program cannot be read (%d steps)", count);
  CHECK(count > 0);
  size_t bytes = np_hp41_program_bytes(a, 0, code, sizeof code);
  unsigned n = 0;
  for (int i = 0; i < count; i++) {
    unsigned at = listing.step[i].offset;
    if (listing.step[i].length != 2 || at + 1 >= bytes || code[at] < 0xa0 || code[at] > 0xa7) continue;
    snprintf(why, sizeof why, "%u XROM steps in the program", n + 1);
    CHECK(n < capacity);
    steps[n][0] = ((code[at] & 7) << 2) | (code[at + 1] >> 6);
    steps[n][1] = code[at + 1] & 63;
    n++;
  }
  return n;
}
static void xrom_numbers(void) {
  const char *chosen[16];
  unsigned number[16], want[16][2], nchosen = 0, steps[16][2];
  collect_names();
  for (unsigned s = 0; s < nsources; s++)
    for (chosen[s] = NULL, number[s] = 1; number[s] < sources[s].count; number[s]++) {
      const char *name = sources[s].fn[number[s]].name;   /* a function no other ROM here is named too */
      if (sources[s].fn[number[s]].programmable && !sources[s].fn[number[s]].prompt && typeable(name) && owners(name) == 1) { chosen[s] = name; break; }
    }
  tap(K_PRGM); ready();               /* PRGM mode (a long line scrolls first) */
  if (private_memory) {   /* the module leaves program memory private at power-on, so no program can be keyed */
    snprintf(why, sizeof why, "PRGM mode shows \"%s\", not PRIVATE", trim(np_display_text(a)));
    CHECK(!strcmp(trim(np_display_text(a)), "PRIVATE"));
    *why = 0;
    tap(K_PRGM);
    snprintf(why, sizeof why, "no function name can be keyed");
    CHECK(chosen[0]);
    *why = 0;
    tap(K_XEQ); tap(K_ALPHA); type(chosen[0]); tap(K_ALPHA);   /* from the keyboard the name still resolves */
    snprintf(why, sizeof why, "XEQ \"%s\" from the keyboard shows \"%s\"", chosen[0], trim(np_display_text(a)));
    CHECK(!strstr(np_display_text(a), "NONEXISTENT"));
    *why = 0;
    printf("XROM numbers: program memory is PRIVATE (PRGM mode shows it), so no XEQ can be keyed into a program; "
           "XEQ \"%s\" from the keyboard is found\n", chosen[0]);
    return;
  }
  /* PRGM shows "00 REG 46" (219 on the 41CX) on a fresh calculator: the program
     pointer is at the end of program memory, where a new step goes. On the
     41C/CV, CATALOG 2 leaves it in the last user-code program it listed, in the
     module's ROM (AUTOSTRT's MSCOPY), where a step cannot be keyed ("ROM"):
     GTO .. (shift RCL, then . twice) brings it back. */
  if (!strstr(np_display_text(a), "00 REG")) {
    tap(K_PRGM); ready();
    tap(K_SHIFT); ready(); tap(K_RCL); ready();
    for (int i = 0; i < 2; i++) { np_key(a, '.', true); run(0.1); np_key(a, '.', false); run(0.1); ready(); }
    tap(K_PRGM); ready();
    snprintf(why, sizeof why, "after GTO .., PRGM shows \"%s\", not 00 REG", trim(np_display_text(a)));
    CHECK(strstr(np_display_text(a), "00 REG"));
    *why = 0;
  }
  for (unsigned s = 0; s < nsources; s++) {
    if (!chosen[s]) continue;
    tap(K_XEQ); tap(K_ALPHA); type(chosen[s]); tap(K_ALPHA);
    ready();   /* the ROM looks the name up */
    snprintf(why, sizeof why, "\"%s\" stays an XEQ line: the calculator did not find the name", chosen[s]);
    CHECK(!strstr(np_display_text(a), "XEQ"));
    *why = 0;
    want[nchosen][0] = sources[s].xrom; want[nchosen][1] = number[s];
    printf("  XEQ \"%s\" is stored as XROM %u,%02u\n", chosen[s], sources[s].xrom, number[s]);
    nchosen++;
  }
  tap(K_PRGM);
  unsigned n = read_xrom_steps(steps, 16);
  snprintf(why, sizeof why, "%u XROM steps in the program for %u names", n, nchosen);
  CHECK(n == nchosen);
  for (unsigned i = 0; i < n; i++) {
    snprintf(why, sizeof why, "step %u is XROM %u,%02u", i, steps[i][0], steps[i][1]);
    CHECK(steps[i][0] == want[i][0] && steps[i][1] == want[i][1]);
  }
  CHECK(np_module_remove_checked(a, plugin_module_get_port(installed), why, sizeof why));
  n = read_xrom_steps(steps, 16);
  snprintf(why, sizeof why, "%u XROM steps with the module out", n);
  CHECK(n == nchosen);
  for (unsigned i = 0; i < n; i++) {
    snprintf(why, sizeof why, "with the module out, step %u is XROM %u,%02u", i, steps[i][0], steps[i][1]);
    CHECK(steps[i][0] == want[i][0] && steps[i][1] == want[i][1]);
  }
  printf("XROM numbers: %u functions keyed as XEQ \"name\" are stored under the XROM numbers of their pages, "
         "with the module out as well\n", nchosen);
}

int main(int argc, char **argv) {
  if (argc != 5) {
    fprintf(stderr, "usage: %s <model.kml> <module.mod> <os|blocks|blocks-empty|replaced|none>[,private] <scratch dir>\n", argv[0]);
    return 2;
  }
  path = argv[2]; file = base_name(path); mode = argv[3];
  { char *option = strchr(mode, ',');   /* ",private": the module leaves program memory private at power-on */
    if (option) { *option = 0; private_memory = !strcmp(option + 1, "private"); } }
  trace = getenv("NP_MODULE_CATALOG_TRACE") != NULL;
  snprintf(why, sizeof why, "%s is not a bundled module", file);
  const np_standard_module *bundled = np_standard_module_by_file(file);
  CHECK(bundled);
  *why = 0;
  CHECK(!chdir(argv[4]));
  read_mod(argv[2]);
  check_page_types();

  /* 2. The rules, then the Modules windows' own call, in every port they offer. */
  snprintf(why, sizeof why, "cannot open %s", argv[1]);
  a = np_open_for_keyboard(argv[1]);
  CHECK(a);
  *why = 0;
  sim_advance(a->sim, 100000);
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) / get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  np_hp41_model model = np_hp41_model_of(a->kml->model);
  np_port_module candidate, empty[4] = {{0}};
  snprintf(why, sizeof why, "cannot read %s", argv[2]);
  CHECK(np_port_module_read(argv[2], &candidate) && !strcmp(candidate.part, bundled->part));
  *why = 0;
  unsigned offered = 0;
  for (int port = 1; port <= 4; port++) offered += np_port_accepts(model, empty, port, &candidate, why, sizeof why);
  *why = 0;
  printf("%s: the port rules accept it in %u of the four ports\n", a->kml->model, offered);
  forth_on_cx = !strcmp(bundled->name, "Forth-41") && model == NP_HP41_CX;
  if (forth_on_cx)
    printf("Forth-41 on the 41CX: its file fixes its pages at 04 and 05, the Time module holds 05, "
           "and its second page is at 07, where the ROM is documented for the CX\n");
  snprintf(why, sizeof why, "no port takes it");
  CHECK(offered);
  *why = 0;
  { unsigned own = 0;   /* pages that do not bank-switch each need a page of their own, and a port has two */
    for (unsigned i = 0; i < npages; i++) own += !pg[i].spec.BankGroup;
    span = own > 2 ? (own + 1) / 2 : 1; }
  for (int port = 1; port <= 4; port++) {
    if (!np_port_accepts(model, empty, port, &candidate, why, sizeof why)) continue;
    *why = 0;
    if (port + (int)span - 1 > 4) {   /* its pages would run past page F */
      bool taken = np_module_install(a, argv[2], port, why, sizeof why);
      printf("not installed in port %d: \"%s\"\n", port, why);
      size_t used = strlen(why);
      snprintf(why + used, sizeof why - used, " (%s was asked into port %d)", bundled->name, port);
      CHECK(!taken && !plugin_module_get_by_port(a->sim, port));
      continue;
    }
    CHECK(np_module_install(a, argv[2], port, why, sizeof why));
    printf("installed in port %d:\n", port);
    check_placement(port);
    snprintf(why, sizeof why, "it does not come out of port %d", port);
    CHECK(np_module_remove_checked(a, port, why, sizeof why) && !plugin_module_get_by_port(a->sim, port));
  }
  int port = 1;
  while (!np_port_accepts(model, empty, port, &candidate, why, sizeof why)) port++;
  *why = 0;
  CHECK(np_module_install(a, argv[2], port, why, sizeof why));
  printf("installed in port %d:\n", port);
  check_placement(port);
  np_port_module ports[4];
  CHECK(np_ports_current(a, ports) && ports[port - 1].present);
  char label[96]; np_port_module_label(&ports[port - 1], label, sizeof label);
  snprintf(why, sizeof why, "it is named \"%s\"", label);
  CHECK(!strcmp(label, bundled->name));
  *why = 0;
  printf("named \"%s\", as the module lists name it\n", label);
  find_sources();

  /* 4. CATALOG 2. X = 1234 tells the catalog's end: the calculator shows X again. */
  run(1); tap(K_BACK); run(0.5);       /* a fresh calculator shows MEMORY LOST */
  digit(1); digit(2); digit(3); digit(4); tap(K_ENTER);
  run(0.3);
  snprintf(xmark, sizeof xmark, "%s", trim(np_display_text(a)));
  snprintf(why, sizeof why, "X shows \"%s\"", xmark);
  CHECK(strstr(xmark, "1,234"));
  *why = 0;
  catalog();

  /* 5. XROM numbers through the operating system; the module is out afterwards. */
  if (nsources) xrom_numbers();

  /* 6. The port rules around it. */
  CHECK(np_module_install(a, argv[2], port, why, sizeof why));
  char hpil[4096], printer[4096], text[700];
  module_path(hpil, sizeof hpil, "HPIL.MOD");
  module_path(printer, sizeof printer, "82143a.mod");
  int second = port % 4 + 1, third = second % 4 + 1;
  if (span > 1) second = port + (int)span, third = second % 4 + 1;   /* its pages fill the port after it too */
  if (forth_on_cx) {   /* its second page holds 07, one of the HP-IL module's own pages */
    snprintf(why, sizeof why, "the HP-IL module went into port %d beside Forth-41", second);
    CHECK(!np_module_install(a, hpil, second, why, sizeof why) && strstr(why, "HP 82160A HP-IL Module") &&
          strstr(why, "needs page 07") && strstr(why, "Nothing changed") && !plugin_module_get_by_port(a->sim, second));
    *why = 0;
    CHECK(np_module_install(a, printer, third, why, sizeof why) && np_module_remove_checked(a, third, why, sizeof why));
  } else {
    CHECK(np_module_install(a, hpil, second, why, sizeof why));   /* the HP-IL module fits beside it */
    CHECK(!np_module_install(a, printer, third, why, sizeof why) && strstr(why, "HP 82143A Printer") &&
          strstr(why, "HP 82160A HP-IL Module") && strstr(why, "cannot be installed together") &&
          !plugin_module_get_by_port(a->sim, third));
    CHECK(!np_module_change_preview(a, NP_MODULE_INSTALL, third, 0, printer, text, sizeof text) &&
          strstr(text, "HP 82143A Printer") && strstr(text, "HP 82160A HP-IL Module"));
  }
  CHECK(!np_module_install(a, argv[2], third, why, sizeof why) && strstr(why, bundled->name) &&
        strstr(why, "already in port") && !plugin_module_get_by_port(a->sim, third));
  *why = 0;
  if (!forth_on_cx) {
    CHECK(np_module_remove_checked(a, second, why, sizeof why));   /* HP-IL out: the printer fits */
    CHECK(np_module_install(a, printer, third, why, sizeof why) && np_module_remove_checked(a, third, why, sizeof why));
  }
  CHECK(np_ports_current(a, ports) && ports[port - 1].present);
  np_port_module_label(&ports[port - 1], label, sizeof label);
  CHECK(!strcmp(label, bundled->name));
  if (forth_on_cx)
    puts("port rules: the HP-IL module is refused beside it, page 07 named; the printer fits in a free port;\n"
         "  a second copy is refused, its port named; nothing changes on a refusal");
  else
    puts("port rules: the HP-IL module fits beside it; the printer is then refused, both peripherals named;\n"
         "  a second copy is refused, its port named; nothing changes on a refusal");

  /* 7. It moves to another port, and a saved state brings it back. */
  int to = span > 1 ? port + 1 : port == 4 ? 3 : 4;   /* the next port for a module that fills two */
  CHECK(np_module_move_to(a, port, to, why, sizeof why));
  port = to;
  printf("moved to port %d:\n", port);
  check_placement(port);
  unsigned ram = 0;
  for (unsigned i = 0; i < npages; i++) {
    if (!pg[i].spec.RAM) continue;
    ram++;
    for (unsigned offset = 0; offset < 32; offset++) {
      rom_word_t word = (rom_word_t)((i * 4096u + offset * 341u) & 0x3ff), back = 0;
      snprintf(why, sizeof why, "file page %u is not writable RAM", i);
      CHECK(sim_module_page_write(a->sim, installed, i, offset, &word) &&
            sim_module_page_read(a->sim, installed, i, offset, &back) && back == word);
    }
  }
  CHECK(np_state_save(a, "catalog-state.nst"));
  snprintf(why, sizeof why, "cannot open %s again", argv[1]);
  np_app *b = np_open_for_keyboard(argv[1]);
  CHECK(b);
  *why = 0;
  snprintf(why, sizeof why, "the state does not restore: \"%s\"", np_state_notice());
  CHECK(np_state_restore(b, "catalog-state.nst") && !*np_state_notice());
  *why = 0;
  plugin_module_t *restored = plugin_module_get_by_port(b->sim, port);
  snprintf(why, sizeof why, "the module is not in port %d after the restore", port);
  CHECK(restored && !strcmp(base_name(plugin_module_get_path(restored)), base_name(file)));
  *why = 0;
  for (unsigned i = 0; i < npages; i++)
    for (unsigned offset = 0; offset < 4096; offset++) {
      rom_word_t here = 0, there = 0;
      snprintf(why, sizeof why, "file page %u differs at %03X after the restore", i, offset);
      CHECK(sim_module_page_read(a->sim, installed, i, offset, &here) &&
            sim_module_page_read(b->sim, restored, i, offset, &there) && here == there);
    }
  np_close(b);
  remove("catalog-state.nst");
  printf("moved to port %d; the saved state brings it back there, every page as it was%s\n", port,
         ram ? ", RAM included" : "");
  printf("PASS %s on the %s\n", bundled->name, a->kml->model);
  np_close(a);
  return 0;
}
