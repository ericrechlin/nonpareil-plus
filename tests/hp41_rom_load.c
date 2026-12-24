/* SPDX-License-Identifier: GPL-2.0-or-later
 * An HP-41 ROM image (.ROM) loads from the HP-41 Modules window's
 * "From file..." (native/hp41_rom.h). .ROM images are made here from bundled
 * modules' own words, in their records' order, and converted:
 *  - the layout inferred is the bundled module's: one page, a lower and an
 *    upper page, banks of one page (OSX_BS4X, HP-16C_BS, GJM_2E, HELPSYS),
 *    banks of a lower and an upper page (41Z_BS_2X2, SMATH44_4x4,
 *    SNDMATRX4_BS) or ordered pages (GASPROP_p, APAC, ADVENTURE): the same
 *    words, the same banks, the records grouped into the same pages;
 *  - IR-PRINT (a page and a bank with no function table) asks, and the
 *    answer is followed;
 *  - a one-page and a two-page conversion are byte for byte what
 *    tools/hp41_rom2mod.py writes for the same header fields;
 *  - the same image converts to the same file, another image of the same
 *    name to a new one, never over the first;
 *  - sizes that are not whole 8192-byte pages, more than 8 pages and words
 *    above 0x3FF are refused and nothing changes;
 *  - SANDBOX.ROM, converted, plugs into a 41CV and 2 XEQ "SINH" gives 3.6269;
 *    SMATH44.ROM (eight pages: banks) with Library 4 gives 27 XEQ "CBRT" 3.0000.
 * usage: np-hp41-rom-load-test <41cv.kml> <modules dir> <python> <hp41_rom2mod.py> <scratch dir>
 */
#include "app.h"
#include "arch.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include "hp41_rom.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static np_app *a;
static double rate;
static char why[600];
static int checks;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr, "FAIL line %d: %s (%s)\n", __LINE__, #x, why); exit(1); } } while (0)

static unsigned char *slurp(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  unsigned char *d = malloc((size_t)n + 1);
  *size = fread(d, 1, (size_t)n, f);
  fclose(f);
  return d;
}
static void spit(const char *path, const unsigned char *d, size_t n) {
  FILE *f = fopen(path, "wb");
  CHECK(f && fwrite(d, 1, n, f) == n);
  fclose(f);
}
/* A MOD1 file's records: the image as .ROM bytes (tools/hp41_rom2mod.py mod_words). */
typedef struct { unsigned char *mod, *rom; size_t mod_size, rom_size; unsigned pages; } module;
static module load_module(const char *dir, const char *file) {
  char path[4096]; module m = {0};
  snprintf(path, sizeof path, "%s/%s", dir, file);
  m.mod = slurp(path, &m.mod_size);
  snprintf(why, sizeof why, "%s", path);
  CHECK(m.mod && !memcmp(m.mod, "MOD1", 4));
  m.pages = m.mod[696];
  m.rom_size = (size_t)m.pages * 8192;
  m.rom = malloc(m.rom_size);
  for (unsigned i = 0; i < m.pages; i++) {
    const unsigned char *img = m.mod + 729 + (size_t)i * 5188 + 36;
    unsigned char *out = m.rom + (size_t)i * 8192;
    for (unsigned k = 0; k < 1024; k++) {
      const unsigned char *p = img + 5 * k;
      unsigned w[4] = {p[0] | (p[1] & 3u) << 8, (p[1] >> 2) | (p[2] & 0xfu) << 6, (p[2] >> 4) | (p[3] & 0x3fu) << 4,
                       (p[3] >> 6) | (unsigned)p[4] << 2};
      for (unsigned j = 0; j < 4; j++) { out[8 * k + 2 * j] = (unsigned char)(w[j] >> 8); out[8 * k + 2 * j + 1] = (unsigned char)w[j]; }
    }
  }
  return m;
}
static const unsigned char *record(const unsigned char *mod, unsigned i) { return mod + 729 + (size_t)i * 5188; }
static const char *layout_name(np_rom_layout l) {
  static const char *names[] = {"one page", "lower and upper page", "ordered pages", "banks of one page",
                                "banks of a lower and an upper page"};
  return names[l];
}
/* The converted module against the bundled one: the same words and banks
   (FAT flags are the words' own, as tools/hp41_rom2mod.py sets them), records grouped into the same pages (by position code). */
static void same_structure(const char *file, const unsigned char *ours, const unsigned char *theirs, unsigned n,
                           bool banked) {
  for (unsigned i = 0; i < n; i++) {
    const unsigned char *r = record(ours, i), *t = record(theirs, i);
    snprintf(why, sizeof why, "%s record %u", file, i);
    CHECK(!memcmp(r + 36, t + 36, 5120));     /* the image */
    CHECK(r[31] == t[31]);                    /* Bank */
    CHECK(!r[32] == !t[32]);                  /* in a bank group or not */
    for (unsigned j = 0; j < n; j++)
      if (ours[729 + (size_t)i * 5188 + 29] != 0x6f)
        CHECK((r[29] == record(ours, j)[29]) == (t[29] == record(theirs, j)[29]));
  }
}

static struct { const char *file; np_rom_layout layout; } layouts[] = {
  {"DISASM4E.MOD", NP_ROM_ONE_PAGE},
  {"SANDBOX.MOD", NP_ROM_PAGE_PAIR},
  {"JMB-MATH.MOD", NP_ROM_PAGE_PAIR},
  {"AECROM.MOD", NP_ROM_PAGE_PAIR},        /* the upper page has no function table of its own */
  {"OSX_BS4X.MOD", NP_ROM_BANKED_PAGE},
  {"HP-16C_BS.MOD", NP_ROM_BANKED_PAGE},
  {"GJM_2E.MOD", NP_ROM_BANKED_PAGE},
  {"HELPSYS.MOD", NP_ROM_BANKED_PAGE},
  {"41Z_BS_2X2.MOD", NP_ROM_BANKED_PAIR},
  {"SMATH44_4x4.MOD", NP_ROM_BANKED_PAIR},
  {"SNDMATRX4_BS.MOD", NP_ROM_BANKED_PAIR},
  {"GASPROP_p.MOD", NP_ROM_ORDERED},
  {"APAC.MOD", NP_ROM_ORDERED},
  {"ADVENTURE.MOD", NP_ROM_ORDERED},
};

static unsigned files_in(const char *dir) {
  DIR *d = opendir(dir); unsigned n = 0;
  if (!d) return 0;
  for (struct dirent *e; (e = readdir(d));) n += e->d_name[0] != '.';
  closedir(d);
  return n;
}

enum { K_SHIFT = 31, K_XEQ = 32, K_ALPHA = 4, K_ENTER = 41, K_BACK = 44 };
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void settle(void) {
  char text[64] = "";
  for (double t = 0, stable = 0; t < 10 && stable < 0.3; t += 0.02) {
    run(0.02);
    const char *line = np_display_text(a);
    stable = strcmp(line, text) ? 0 : stable + 0.02;
    snprintf(text, sizeof text, "%s", line);
  }
}
static void tap(int key) { sim_key(a->sim, key, true); run(0.1); sim_key(a->sim, key, false); run(0.1); settle(); }
static void type(const char *text) {
  for (; *text; text++) { np_key(a, *text, true); run(0.1); np_key(a, *text, false); run(0.1); }
  settle();
}

int main(int argc, char **argv) {
  if (argc != 6) {
    fprintf(stderr, "usage: %s <41cv.kml> <modules dir> <python> <hp41_rom2mod.py> <scratch dir>\n", argv[0]);
    return 2;
  }
  const char *modules = argv[2], *python = argv[3], *tool = argv[4], *scratch = argv[5];
  char command[16384], path[4096], out[4096], other[4096], dir[4096], dir2[4096];
  snprintf(command, sizeof command, "rm -rf '%s' && mkdir -p '%s'", scratch, scratch);
  CHECK(!system(command));
  snprintf(dir, sizeof dir, "%s/converted", scratch);

  /* 1. Layouts inferred from bundled modules' words */
  for (size_t c = 0; c < sizeof layouts / sizeof layouts[0]; c++) {
    module m = load_module(modules, layouts[c].file);
    np_rom_plan plan;
    snprintf(why, sizeof why, "%s", layouts[c].file);
    CHECK(np_hp41_rom_plan(m.rom, m.rom_size, NP_ROM_HINT_AUTO, &plan, why, sizeof why));
    printf("%-17s %u page(s): %s%s\n", layouts[c].file, plan.pages, layout_name(plan.layout), plan.ask ? " (asks)" : "");
    snprintf(why, sizeof why, "%s: %s, not %s", layouts[c].file, layout_name(plan.layout), layout_name(layouts[c].layout));
    CHECK(plan.layout == layouts[c].layout && !plan.ask && plan.pages == m.pages);
    size_t size;
    unsigned char *mod = np_hp41_rom_to_mod(m.rom, m.rom_size, plan.layout, "T", &size);
    CHECK(mod && size == 729 + (size_t)m.pages * 5188);
    bool banked = plan.layout == NP_ROM_BANKED_PAGE || plan.layout == NP_ROM_BANKED_PAIR;
    same_structure(layouts[c].file, mod, m.mod, m.pages, banked);
    if (banked) {   /* the bundled module's page codes, where both say the same */
      for (unsigned i = 0; i < m.pages; i++) {
        unsigned ours = record(mod, i)[29], theirs = record(m.mod, i)[29];
        bool lower = theirs == 0x2f || theirs == 0x4f, upper = theirs == 0x3f || theirs == 0x5f;
        if (plan.layout == NP_ROM_BANKED_PAIR) CHECK((ours == 0x2f) == lower && (ours == 0x3f) == upper);
      }
    }
    free(mod); free(m.mod); free(m.rom);
  }
  /* 2. Ambiguous: IR-PRINT's second bank has no XROM number and no table */
  {
    module m = load_module(modules, "IR-PRINT.MOD");
    np_rom_plan plan;
    CHECK(np_hp41_rom_plan(m.rom, m.rom_size, NP_ROM_HINT_AUTO, &plan, why, sizeof why));
    printf("IR-PRINT.MOD      %u page(s): asks \"%s\" [%s] / [%s]\n", plan.pages, plan.question, plan.pages_answer,
           plan.banks_answer);
    CHECK(plan.ask && plan.banks == NP_ROM_BANKED_PAGE && plan.layout == NP_ROM_PAGE_PAIR &&
          !strcmp(plan.pages_answer, "A lower and an upper page") && !strcmp(plan.banks_answer, "Banks of one page"));
    snprintf(path, sizeof path, "%s/IR-PRINT.ROM", scratch);
    spit(path, m.rom, m.rom_size);
    CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, &plan, why, sizeof why) == NP_ROM_ASK &&
          !*out && files_in(dir) == 0 && strstr(why, "Load them as"));
    CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_BANKS, out, sizeof out, &plan, why, sizeof why) == NP_ROM_CONVERTED);
    size_t size; unsigned char *mod = slurp(out, &size);
    same_structure("IR-PRINT.MOD", mod, m.mod, 2, true);
    CHECK(record(mod, 0)[29] == 0x1f && record(mod, 1)[29] == 0x1f && record(mod, 1)[31] == 2);
    free(mod);
    CHECK(np_hp41_rom_convert_file(path, "IR-PAGES.ROM", dir, NP_ROM_HINT_PAGES, out, sizeof out, &plan, why, sizeof why) == NP_ROM_CONVERTED);
    mod = slurp(out, &size);
    CHECK(record(mod, 0)[29] == 0x2f && record(mod, 1)[29] == 0x3f && record(mod, 1)[31] == 1);
    printf("IR-PRINT answered: banks of one page -> IR-PRINT.MOD, a lower and an upper page -> IR-PAGES.MOD\n");
    free(mod); free(m.mod); free(m.rom);
  }
  /* 3. Byte for byte tools/hp41_rom2mod.py's, for the same header fields */
  const char *python_cases[] = {"DISASM4E.MOD", "SANDBOX.MOD"};
  for (unsigned c = 0; c < 2; c++) {
    module m = load_module(modules, python_cases[c]);
    char stem[64]; snprintf(stem, sizeof stem, "%.*s", (int)(strlen(python_cases[c]) - 4), python_cases[c]);
    snprintf(path, sizeof path, "%s/%s.ROM", scratch, stem);
    spit(path, m.rom, m.rom_size);
    snprintf(other, sizeof other, "%s/%s-python.MOD", scratch, stem);
    snprintf(command, sizeof command, "'%s' '%s' '%s' '%s' --title '%s' > /dev/null", python, tool, path, other, stem);
    snprintf(why, sizeof why, "%s", command);
    CHECK(!system(command));
    CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why) == NP_ROM_CONVERTED);
    size_t ours_size, theirs_size;
    unsigned char *ours = slurp(out, &ours_size), *theirs = slurp(other, &theirs_size);
    snprintf(why, sizeof why, "%s against %s", out, other);
    CHECK(ours && theirs && ours_size == theirs_size && !memcmp(ours, theirs, ours_size));
    printf("%s.ROM: %zu bytes, identical to tools/hp41_rom2mod.py --title %s\n", stem, ours_size, stem);
    free(ours); free(theirs); free(m.mod); free(m.rom);
  }
  /* 4. The same image, the same file; another image of that name, another file */
  snprintf(path, sizeof path, "%s/DISASM4E.ROM", scratch);
  unsigned before = files_in(dir);
  CHECK(np_hp41_rom_convert_file(path, "DISASM4E.ROM", dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why) == NP_ROM_CONVERTED);
  snprintf(other, sizeof other, "%s/DISASM4E.MOD", dir);
  CHECK(!strcmp(out, other) && files_in(dir) == before);
  size_t first_size; unsigned char *first = slurp(other, &first_size);
  {
    size_t size; unsigned char *rom = slurp(path, &size);
    rom[2 * 0x800 + 1] ^= 1;   /* one word changed */
    snprintf(dir2, sizeof dir2, "%s/elsewhere", scratch);
    snprintf(command, sizeof command, "mkdir -p '%s'", dir2); CHECK(!system(command));
    snprintf(path, sizeof path, "%s/DISASM4E.ROM", dir2);
    spit(path, rom, size);
    free(rom);
  }
  CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why) == NP_ROM_CONVERTED);
  snprintf(other, sizeof other, "%s/DISASM4E-2.MOD", dir);
  CHECK(!strcmp(out, other) && files_in(dir) == before + 1);
  CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why) == NP_ROM_CONVERTED &&
        !strcmp(out, other) && files_in(dir) == before + 1);
  {
    size_t size; snprintf(other, sizeof other, "%s/DISASM4E.MOD", dir);
    unsigned char *now = slurp(other, &size);
    CHECK(size == first_size && !memcmp(now, first, size));
    free(now);
  }
  free(first);
  printf("DISASM4E.ROM again: DISASM4E.MOD reused; a changed DISASM4E.ROM: DISASM4E-2.MOD, the first kept\n");

  /* 5. A 41CV: bad images refused with nothing changed; SANDBOX.ROM runs */
  a = np_open(argv[1]);
  CHECK(a);
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) / get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  run(1); tap(K_BACK); run(0.5);
  np_port_module ports_before[4], ports_after[4];
  CHECK(np_ports_current(a, ports_before));
  struct { size_t size; int bad_word; const char *says; } bad[] = {
    {8191, 0, "8191 bytes"}, {0, 0, "0 bytes"}, {8192 + 4096, 0, "12288 bytes"},
    {9 * 8192, 0, "9 pages"}, {64 * 8192, 0, "more than 8 pages"}, {8192, 1, "ten-bit"},
  };
  before = files_in(dir);
  for (size_t c = 0; c < sizeof bad / sizeof bad[0]; c++) {
    unsigned char *rom = calloc(1, bad[c].size + 1);
    if (bad[c].bad_word) rom[100] = 0x04;   /* word 0x400 */
    snprintf(path, sizeof path, "%s/BAD.ROM", scratch);
    spit(path, rom, bad[c].size);
    free(rom);
    *why = 0;
    int r = np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why);
    printf("bad image (%s): \"%s\"\n", bad[c].says, why);
    CHECK(r == NP_ROM_FAILED && strstr(why, bad[c].says) && strstr(why, "Nothing changed.") && !*out);
    CHECK(files_in(dir) == before);
  }
  CHECK(np_ports_current(a, ports_after));
  for (int p = 0; p < 4; p++) CHECK(ports_after[p].present == ports_before[p].present);

  module sandbox = load_module(modules, "SANDBOX.MOD");
  snprintf(path, sizeof path, "%s/SANDBOX.ROM", scratch);
  spit(path, sandbox.rom, sandbox.rom_size);
  CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why) == NP_ROM_CONVERTED);
  np_port_module header; char label[96];
  CHECK(np_port_module_read(out, &header) && header.pages == 2 && !strcmp(header.title, "SANDBOX") && !header.part[0]);
  np_port_module_label(&header, label, sizeof label);
  *why = 0;
  CHECK(np_module_install(a, out, 1, why, sizeof why));
  settle();
  CHECK(np_ports_current(a, ports_after) && ports_after[0].present && !strcmp(ports_after[0].title, "SANDBOX"));
  plugin_module_t *in = plugin_module_get_by_port(a->sim, 1);
  CHECK(in && plugin_module_get_path(in) && !strcmp(plugin_module_get_path(in), out));
  type("2"); tap(K_ENTER);
  tap(K_XEQ); tap(K_ALPHA); type("SINH"); tap(K_ALPHA);
  for (double t = 0; t < 10; t += 0.05) { const char *s = np_display_text(a); while (*s == ' ') s++; if (*s && strncmp(s, "XEQ", 3)) break; run(0.05); }
  settle();
  snprintf(why, sizeof why, "display [%s]", np_display_text(a));
  CHECK(strstr(np_display_text(a), "3.6269"));
  printf("SANDBOX.ROM -> %s, \"%s\" in port 1: 2 XEQ \"SINH\" -> \"%s\"\n", strrchr(out, '/') + 1, label, np_display_text(a));
  CHECK(np_module_remove_checked(a, 1, why, sizeof why));
  tap(K_BACK); settle();
  free(sandbox.mod); free(sandbox.rom);
  /* A bank-switched image: SandMath's eight pages, banks of a lower and an
     upper page, with Library 4 (page 04) in port 2 as its browser entry
     says; 27 XEQ "CBRT" gives 3.0000. */
  module smath = load_module(modules, "SMATH44_4x4.MOD");
  snprintf(path, sizeof path, "%s/SMATH44.ROM", scratch);
  spit(path, smath.rom, smath.rom_size);
  CHECK(np_hp41_rom_convert_file(path, NULL, dir, NP_ROM_HINT_AUTO, out, sizeof out, NULL, why, sizeof why) == NP_ROM_CONVERTED);
  snprintf(other, sizeof other, "%s/LIBRARY4.MOD", modules);
  CHECK(np_module_install(a, other, 2, why, sizeof why));
  settle();
  CHECK(np_module_install(a, out, 1, why, sizeof why));
  settle();
  type("27"); tap(K_ENTER);
  tap(K_XEQ); tap(K_ALPHA); type("CBRT"); tap(K_ALPHA);
  for (double t = 0; t < 10; t += 0.05) { const char *s = np_display_text(a); while (*s == ' ') s++; if (*s && strncmp(s, "XEQ", 3)) break; run(0.05); }
  settle();
  snprintf(why, sizeof why, "display [%s]", np_display_text(a));
  CHECK(strstr(np_display_text(a), "3.0000"));
  printf("SMATH44.ROM -> %s (banks of a lower and an upper page) with LIBRARY4.MOD: 27 XEQ \"CBRT\" -> \"%s\"\n",
         strrchr(out, '/') + 1, np_display_text(a));
  free(smath.mod); free(smath.rom);
  np_close(a);
  printf("hp41 rom load: %d checks passed\n", checks);
  return 0;
}
