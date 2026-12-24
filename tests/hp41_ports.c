/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-41 port rules (native/hp41_ports.c) on the
 * real bundled MOD headers, and port-addressed installs and moves on the
 * real 41C, 41CV and 41CX ROMs.
 * usage: np-hp41-ports-test <calculators root (with modules/)>
 */
#include "test_model_face.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <utime.h>
#ifdef _WIN32
#include <share.h>
#endif
#include <unistd.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s (%s)\n", __LINE__, #x, why); exit(1); } } while (0)
static char why[200], root[4096];
static np_port_module mod[512];   /* by np_standard_modules index (424) */
static const char *path_of(const char *part) {
  static char path[4096];
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].part, part)) {
      snprintf(path, sizeof path, "%s/modules/%s", root, np_standard_modules[i].file);
      return path;
    }
  fprintf(stderr, "no %s\n", part); exit(2);
}
static np_port_module M(const char *part) {
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].part, part)) return mod[i];
  exit(2);
}
/* A bundled module's path and header, by its file name and by its display
   name (third-party headers often give no part number). */
static const char *file_of(const char *file) {
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].file, file)) {
      static char path[4096];
      snprintf(path, sizeof path, "%s/modules/%s", root, file);
      return path;
    }
  fprintf(stderr, "no %s\n", file); exit(2);
}
static np_port_module named(const char *name) {
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].name, name)) return mod[i];
  fprintf(stderr, "no %s\n", name); exit(2);
}
static const np_port_module E = {0};
static bool valid(np_hp41_model model, np_port_module a, np_port_module b, np_port_module c, np_port_module d) {
  np_port_module p[4] = {a, b, c, d};
  return np_ports_valid(model, p, why, sizeof why);
}
static np_app *open_model(const char *model) {
  char kml[4096]; snprintf(kml, sizeof kml, "%s/%s" NP_TEST_MODEL_SUFFIX "/%s.kml", root, model, model);
  np_app *a = np_open(kml); CHECK(a);
  sim_advance(a->sim, 100000);
  return a;
}
static const char *in_port(np_app *a, int port) {
  plugin_module_t *m = plugin_module_get_by_port(a->sim, port);
  return m ? plugin_module_get_name(m) : "";
}
static char *read_file(const char *path) {
  FILE *f = fopen(path, "rb");
  CHECK(f && !fseek(f, 0, SEEK_END));
  long length = ftell(f);
  CHECK(length >= 0 && !fseek(f, 0, SEEK_SET));
  char *contents = malloc((size_t)length + 1);
  CHECK(contents && fread(contents, 1, (size_t)length, f) == (size_t)length && !fclose(f));
  contents[length] = 0;
  return contents;
}
static void write_conflicting_state(const char *higher, const char *third) {
  char *base = read_file("peripheral-base.nst");
  if (third) {
    /* A state without hp41_ram, as the original Nonpareil wrote, as well as current saves. */
    const char attr[] = " hp41_ram=\"port\"";
    char *at = strstr(base, attr);
    CHECK(at);
    memmove(at, at + sizeof attr - 1, strlen(at + sizeof attr - 1) + 1);
  }
  char *start = strstr(base, "<state ");
  CHECK(start);
  char *body = strchr(start, '\n');
  CHECK(body);
  FILE *f = fopen("peripheral-conflict.nst", "wb");
  CHECK(f && fwrite(base, 1, (size_t)(body - base + 1), f) == (size_t)(body - base + 1));
  /* The XML lists the higher port first, as it could in older saves.
     It has private chip state as well as a module record. */
  const char *chip = !strcmp(higher, "HPIL.MOD") ? "HP-IL controller" :
                     !strcmp(higher, "82143a.mod") ? "Helios printer" : NULL;
  fprintf(f, "  <module port=\"3\" path=\"%s\"", higher);
  if (chip) fprintf(f, "><chip name=\"%s\"><registers/></chip></module>\n", chip);
  else fputs("/>\n", f);
  if (third) fprintf(f, "  <module port=\"4\" path=\"%s\"/>\n", third);
  CHECK(fputs(body + 1, f) >= 0 && !fclose(f));
  free(base);
}
static unsigned seed_peripheral_session(np_app *a) {
  const unsigned char code[] = {0xc0, 0, 0xf7, 0, 'N', 'P', 'T', 'E', 'S', 'T',
                                0x12, 0x83, 0x13, 0x40, 0xc0, 0, 0x0d};
  FILE *f = fopen("peripheral-session.raw", "wb");
  CHECK(f && fwrite(code, 1, sizeof code, f) == sizeof code && !fclose(f));
  CHECK(np_hp41_import_raw(a, "peripheral-session.raw"));
  uint64_t status, value = UINT64_C(0x12345000000002);
  CHECK(sim_read_ram(a->sim, 0x0d, &status));
  unsigned address = (unsigned)(status >> 12) & 0x3ff;
  CHECK(address >= 0xc0 && sim_write_ram(a->sim, address, &value));
  return address;
}
/* The Modules views' lists read the bundled module
   headers through np_port_module_cached, which keeps a header until its file
   changes. */
static void copy_file(const char *from, const char *to) {
  FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
  CHECK(in && out);
  char buffer[4096];
  size_t n;
  while ((n = fread(buffer, 1, sizeof buffer, in)) != 0) CHECK(fwrite(buffer, 1, n, out) == n);
  CHECK(!ferror(in) && !fclose(out));
  fclose(in);
}
/* The file's times, its modification time set to mtime. */
static void set_times(const char *path, time_t mtime) {
  struct stat st;
  CHECK(!stat(path, &st));
  struct utimbuf times = {st.st_atime, mtime};
  CHECK(!utime(path, &times));
}
static void cached_headers(void) {
  np_port_module m, first, next;
  for (unsigned i = 0; i < np_standard_module_count; i++) {
    bool ok = np_port_module_cached(file_of(np_standard_modules[i].file), &m);
    snprintf(why, sizeof why, "%s: the cached header differs from the file's", np_standard_modules[i].file);
    CHECK(ok && !memcmp(&m, &mod[i], sizeof m));
  }
  *why = 0;
  /* Once read, the header is served without opening the file again. */
  const char *probe = "cache-probe.MOD";
  copy_file(file_of("TIME.MOD"), probe);
  CHECK(np_port_module_cached(probe, &first) && !strcmp(first.part, "82182A"));
#ifdef _WIN32
  FILE *locked = _fsopen(probe, "rb", _SH_DENYRD);
  CHECK(locked && !np_port_module_read(probe, &next));
  CHECK(np_port_module_cached(probe, &next) && !memcmp(&next, &first, sizeof next));
  CHECK(!fclose(locked));
#else
  if (geteuid() != 0) {  /* root opens what mode 000 denies everyone else */
    CHECK(!chmod(probe, 0000));
    CHECK(!np_port_module_read(probe, &next));
    CHECK(np_port_module_cached(probe, &next) && !memcmp(&next, &first, sizeof next));
    CHECK(!chmod(probe, 0600));
  }
#endif
  /* A file replaced under its name is read again: by its time when the image
     has the same size (the Time and Wand modules are both 4K), by its size
     when the time does not move. */
  struct stat st;
  CHECK(!stat(probe, &st));
  time_t written = st.st_mtime;
  copy_file(file_of("WAND.MOD"), probe);
  set_times(probe, written + 2);
  CHECK(np_port_module_cached(probe, &next) && !strcmp(next.part, "82153A"));
  copy_file(file_of("CHESS.MOD"), probe);
  set_times(probe, written + 2);
  np_port_module chess = named("Chess");
  CHECK(np_port_module_cached(probe, &next));
  snprintf(chess.file, sizeof chess.file, "%s", next.file);   /* the header as read from the probe's name */
  CHECK(!memcmp(&next, &chess, sizeof next));
  /* A deleted file is gone. */
  CHECK(!remove(probe));
  CHECK(!np_port_module_cached(probe, &m) && !m.present);
  puts("PASS cached module headers: every bundled one as its file gives it; served without reopening the file; "
       "read again when the file changes; gone when it is deleted");
}
int main(int argc, char **argv) {
  if (np_standard_module_count > sizeof mod / sizeof mod[0]) { fprintf(stderr, "FAIL: mod[] holds %zu, %u modules\n", sizeof mod / sizeof mod[0], np_standard_module_count); return 1; }
  if (argc != 2) return 2;
  snprintf(root, sizeof root, "%s", argv[1]);
  /* Every bundled module is staged and identified by its part. */
  for (unsigned i = 0; i < np_standard_module_count; i++) {
    char path[4096]; snprintf(path, sizeof path, "%s/modules/%s", root, np_standard_modules[i].file);
    CHECK(np_port_module_read(path, &mod[i]));
    CHECK(!strcmp(mod[i].part, np_standard_modules[i].part));
    char label[80]; np_port_module_label(&mod[i], label, sizeof label);
    printf("bundled %-16s %-10s %s\n", np_standard_modules[i].file, mod[i].part, label);
    /* The table's name is the display name: what every module list shows
       before the file is read (the Web) and what the module is called once
       it is plugged in. */
    CHECK(!strcmp(label, np_standard_modules[i].name));
  }
  cached_headers();
  CHECK(np_standard_module_count == 33 + 409);   /* 33 HP modules and 409 third-party modules */
  /* HP's modules come first, "HP " before the part number:
     the 82xxx part numbers by part number, then the application pacs by name,
     then the three HP modules without a part number by name. */
  const unsigned hp = 33;
  for (unsigned i = 0; i < hp; i++) {
    const np_standard_module *m = &np_standard_modules[i];
    CHECK(!strncmp(m->name, "HP ", 3));
    if (i < 11) {
      CHECK(!strncmp(m->part, "82", 2));
      if (i) CHECK(strcmp(np_standard_modules[i - 1].part, m->part) < 0);
    } else if (i >= 30) {
      CHECK(!m->part[0]);
      if (i > 30) CHECK(strcmp(np_standard_modules[i - 1].name, m->name) < 0);
    } else {
      CHECK(strncmp(m->part, "82", 2));
      if (i > 11)   /* the pac's name follows "HP " and its part number */
        CHECK(strcmp(np_standard_modules[i - 1].name + strlen(np_standard_modules[i - 1].part) + 4,
                     m->name + strlen(m->part) + 4) < 0);
    }
  }
  /* Then the third-party modules, by name (among
     them Grapevine's Advantage
     Application ROM, shown as "Advantage Pac" before; the newer modules
     take their names from hp41.org's module list). The 34 named
     first keep their names. */
  static const char *const third_party[] = {"41Z Complex", "Advantage Application", "AECROM", "Algebra", "Alpha ROM",
    "Assembler 3 (ZEPROM)", "ASTRO-10000", "CCD", "Chess", "David Assembler", "EXT IL (Skwid Ink)", "Forth-41",
    "Fun Stuff", "HEPAX", "ICEBOX", "Library 4", "Mahjong", "NEXT.ROM", "OS/X", "Paname", "Polynomial", "PowerCL",
    "PPC ROM", "Quaternion", "Rampage", "Rubik's Cube", "SandBox", "SandMath", "SandMatrix", "Skwid Barcode",
    "Sudoku", "ToolBox4", "Unit Conversion", "ZENROM"};
  unsigned listed = 0;
  for (unsigned i = hp; i < np_standard_module_count; i++) {
    CHECK(strncmp(np_standard_modules[i].name, "HP ", 3));
    if (i > hp) CHECK(strcasecmp(np_standard_modules[i - 1].name, np_standard_modules[i].name) < 0);
    listed += listed < sizeof third_party / sizeof third_party[0] && !strcmp(np_standard_modules[i].name, third_party[listed]);
  }
  CHECK(listed == sizeof third_party / sizeof third_party[0]);   /* all 34, in this order among the others */
  /* Bundled files that share a part number or a title are told apart by their
     file name: each is named as its own entry (checked for every module above),
     and a copy under another name is taken for the first of them in the table. */
  { np_port_module p6, p7, osx; char label[96];
    char path[4096]; snprintf(path, sizeof path, "%s/modules/OSX_BS4X-P6.MOD", root);
    CHECK(np_port_module_read(path, &p6));
    snprintf(path, sizeof path, "%s/modules/OSX_BS4X-P7.MOD", root);
    CHECK(np_port_module_read(path, &p7));
    snprintf(path, sizeof path, "%s/modules/OSX_BS4X.MOD", root);
    CHECK(np_port_module_read(path, &osx));
    CHECK(!strcmp(p6.part, osx.part) && !strcmp(p7.part, osx.part) && np_same_module(&p6, &osx));
    np_port_module_label(&p7, label, sizeof label); CHECK(!strcmp(label, "AMC_OS/X BS4 Module (Port 7)"));
    snprintf(p7.file, sizeof p7.file, "osx-copy.mod");
    np_port_module_label(&p7, label, sizeof label); CHECK(!strcmp(label, "AMC_OS/X BS4 Module (Port 6)"));
    CHECK(np_standard_module_of(&p6) == np_standard_module_by_file("OSX_BS4X-P6.MOD")); }
  /* The Web lists the files models.json "modules" names, in its order
     (tools/prepare_models.py writes this table's): the same files, in order. */
  { char path[4200]; snprintf(path, sizeof path, "%s/models.json", root);
    char *manifest = read_file(path), *at = strstr(manifest, "\"modules\": [");
    CHECK(at);
    at += strlen("\"modules\": [");
    for (unsigned i = 0; i < np_standard_module_count; i++) {
      char quoted[96]; snprintf(quoted, sizeof quoted, "\"%s\"", np_standard_modules[i].file);
      at = strstr(at, quoted); CHECK(at);
      at += strlen(quoted);
    }
    at += strspn(at, ", \n\r\t");
    CHECK(*at == ']');
    free(manifest); }
  /* The modules folder's one provenance file (roms/MODULES-provenance.md)
     has a table row for every bundled module. */
  { char path[4200]; snprintf(path, sizeof path, "%s/modules/MODULES-provenance.md", root);
    char *provenance = read_file(path);
    for (unsigned i = 0; i < np_standard_module_count; i++) {
      char row[96]; snprintf(row, sizeof row, "\n| %s | ", np_standard_modules[i].file);
      CHECK(strstr(provenance, row));
    }
    free(provenance);
    static const char *const retired[] = {"HPIL-provenance.md", "THIRD-PARTY-provenance.md"};
    for (unsigned i = 0; i < sizeof retired / sizeof *retired; i++) {
      snprintf(path, sizeof path, "%s/modules/%s", root, retired[i]);
      FILE *f = fopen(path, "rb"); CHECK(!f); if (f) fclose(f);
    } }
  /* A module that is not bundled is named by its MOD header; a bundled one by
     the table, whatever its file is called (by its part number, or by its
     title when its header gives none). */
  { np_port_module other = {0}; char label[80];
    other.present = true;
    snprintf(other.part, sizeof other.part, "82199A"); snprintf(other.title, sizeof other.title, "Example Module");
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "82199A Example Module"));
    memset(&other, 0, sizeof other); other.present = true;
    snprintf(other.title, sizeof other.title, "A Home-Brew ROM");
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "A Home-Brew ROM"));
    memset(&other, 0, sizeof other); other.present = true;
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "Unnamed module"));
    /* The table names each bundled file as its own header does. */
    for (unsigned i = hp; i < np_standard_module_count; i++)
      CHECK(!np_standard_modules[i].part[0] == !!np_standard_modules[i].title[0] ||
            !strcmp(np_standard_modules[i].file, "MPL2V1F.MOD"));   /* its header is blank */
    /* a blank header is the bundled MPL2V1F.MOD only under that file name */
    memset(&other, 0, sizeof other); other.present = true;
    snprintf(other.file, sizeof other.file, "MPL2V1F.MOD");
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "Multi-Precision Library"));
    snprintf(other.file, sizeof other.file, "BLANK.MOD");
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "Unnamed module"));
    memset(&other, 0, sizeof other);
    other = named("David Assembler"); snprintf(other.title, sizeof other.title, "David Assembler, edited");   /* by part number */
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "David Assembler"));
    /* The same module, as the drop-downs tell it: by part number when either
       header has one, else by title. Most third-party headers give no part
       number, so comparing those fields alone made them all look alike. */
    np_port_module hepax = named("HEPAX"), ppc = named("PPC ROM"), david = named("David Assembler");
    CHECK(!hepax.part[0] && !ppc.part[0]);
    CHECK(!np_same_module(&hepax, &ppc) && np_same_module(&hepax, &hepax));
    other = ppc; snprintf(other.title, sizeof other.title, "Standard HEPAX Module");   /* a copy under any file name */
    CHECK(np_same_module(&hepax, &other));
    np_port_module_label(&other, label, sizeof label); CHECK(!strcmp(label, "HEPAX"));
    other = ppc; CHECK(np_same_module(&ppc, &other));
    CHECK(np_same_module(&david, &david) && !np_same_module(&david, &hepax)); }
  { np_port_module printer = mod[2]; char label[80];
    CHECK(!strcmp(printer.part, "82143A") && !strcmp(printer.title, "HP 82143A Printer"));
    np_port_module_label(&printer, label, sizeof label); CHECK(!strcmp(label, "HP 82143A Printer")); }
  CHECK(mod[0].fixed_port == 4);                                /* CARD-RDR.MOD page E */
  for (unsigned i = 1; i < np_standard_module_count; i++) CHECK(mod[i].fixed_port == 0);
  np_port_module bad; CHECK(!np_port_module_read(argv[0], &bad) && !bad.present);

  /* The rules, one by one. */
  np_port_module card = M("82104A"), mem = M("82106A"), quad = M("82170A"), xf = M("82180A"),
                 xm = M("82181A"), time = M("82182A"), wand = M("82153A"), printer = M("82143A");
  CHECK(valid(NP_HP41_C, E, E, E, card));
  for (int port = 1; port <= 3; port++) {
    np_port_module p[4] = {E, E, E, E}; p[port - 1] = card;
    CHECK(!np_ports_valid(NP_HP41_C, p, why, sizeof why) && strstr(why, "port 4"));
  }
  CHECK(valid(NP_HP41_C, quad, E, E, E));
  CHECK(!valid(NP_HP41_C, quad, quad, E, E) && strstr(why, "one 82170A"));
  CHECK(!valid(NP_HP41_C, mem, quad, E, E) && strstr(why, "82106A") && strstr(why, "82170A"));
  CHECK(valid(NP_HP41_C, mem, mem, mem, mem));                  /* several 82106A */
  /* 82106A fill ports from 1 with no gap (82106-90006). */
  CHECK(valid(NP_HP41_C, mem, E, E, E) && valid(NP_HP41_C, mem, mem, E, printer));
  CHECK(!valid(NP_HP41_C, E, mem, E, E) && strstr(why, "port 1, then 2"));
  CHECK(!valid(NP_HP41_C, mem, E, mem, E) && strstr(why, "no gap"));
  CHECK(!valid(NP_HP41_C, printer, mem, E, E) && strstr(why, "no gap"));
  /* Two 82181A not one above the other (82181-90001 pp. 1, 15; 82180A
     manual p. 8): pairs 1+2, 3+4, 1+4, 2+3. The 0.14 rule had it reversed. */
  CHECK(valid(NP_HP41_C, xm, xm, E, E) && valid(NP_HP41_C, E, E, xm, xm));
  CHECK(valid(NP_HP41_C, xm, E, E, xm) && valid(NP_HP41_C, E, xm, xm, E));
  CHECK(!valid(NP_HP41_C, xm, E, xm, E) && strstr(why, "one above the other") && strstr(why, "82181-90001"));
  CHECK(!valid(NP_HP41_C, E, xm, E, xm) && strstr(why, "one above the other"));
  CHECK(!valid(NP_HP41_C, xm, E, xm, xm) && strstr(why, "two 82181A"));
  for (np_hp41_model m = NP_HP41_CV; m <= NP_HP41_CX; m++) {
    CHECK(!valid(m, mem, E, E, E) && strstr(why, "full memory"));
    CHECK(!valid(m, E, quad, E, E) && strstr(why, "full memory"));
  }
  CHECK(valid(NP_HP41_CV, xf, time, E, E));
  CHECK(!valid(NP_HP41_CX, xf, E, E, E) && strstr(why, "82180A"));
  CHECK(!valid(NP_HP41_CX, E, time, E, E) && strstr(why, "82182A"));
  CHECK(!valid(NP_HP41_CV, wand, wand, E, E) && strstr(why, "already in port 1"));
  CHECK(!valid(NP_HP41_CV, printer, E, E, printer));
  CHECK(valid(NP_HP41_CV, printer, wand, xf, card));
  np_port_module now[4] = {mem, E, E, E};
  CHECK(np_port_accepts(NP_HP41_C, now, 1, &quad, why, sizeof why)); /* replacing the 82106A */
  /* A duplicate asked for below the existing one names the existing port. */
  { np_port_module held[4] = {E, E, wand, E};
    CHECK(!np_port_accepts(NP_HP41_CV, held, 1, &wand, why, sizeof why) && strstr(why, "already in port 3"));
    CHECK(np_port_accepts(NP_HP41_CV, held, 3, &wand, why, sizeof why)); }  /* the same port: a replace */
  CHECK(!np_port_accepts(NP_HP41_C, now, 2, &quad, why, sizeof why));
  /* The 82160A HP-IL module: any port of any model, once. */
  np_port_module hpil = M("82160A");
  { char label[80]; np_port_module_label(&hpil, label, sizeof label);
    CHECK(!strcmp(label, "HP 82160A HP-IL Module") && hpil.fixed_port == 0); }
  for (np_hp41_model m = NP_HP41_C; m <= NP_HP41_CX; m++)
    for (int port = 1; port <= 4; port++) {
      np_port_module empty[4] = {E, E, E, E};
      CHECK(np_port_accepts(m, empty, port, &hpil, why, sizeof why));
    }
  CHECK(!valid(NP_HP41_CX, hpil, E, E, hpil) && strstr(why, "already in port 1"));
  CHECK(valid(NP_HP41_CX, hpil, xm, E, card));
  const char *exclusive[] = {"82143A", "82160A", "82242A"};
  for (int i = 0; i < 3; i++) {
    np_port_module installed[4] = {M(exclusive[i])};
    for (int j = 0; j < 3; j++) {
      if (i == j) continue;
      np_port_module candidate = M(exclusive[j]);
      CHECK(!np_port_accepts(NP_HP41_CV, installed, 2, &candidate, why, sizeof why));
      CHECK(strstr(why, exclusive[i]) && strstr(why, exclusive[j]));
      CHECK(np_port_accepts(NP_HP41_CV, installed, 1, &candidate, why, sizeof why));
    }
  }
  for (int i = 0; i < 3; i++) {
    np_app *a = open_model("41cv");
    char installed_path[4096];
    snprintf(installed_path, sizeof installed_path, "%s", path_of(exclusive[i]));
    CHECK(np_module_install(a, path_of("82182A"), 1, why, sizeof why));
    CHECK(np_module_install(a, installed_path, 2, why, sizeof why));
    sim_stop(a->sim);
    unsigned address = seed_peripheral_session(a);
    np_program_info saved_program;
    CHECK(np_hp41_programs(a, &saved_program, 1) == 1);
    CHECK(np_hp41_export_program(a, "peripheral-session.raw", 0));
    char *program_bytes = read_file("peripheral-session.raw");
    CHECK(np_state_save(a, "peripheral-base.nst"));
    for (int j = 0; j < 3; j++) {
      if (i == j) continue;
      const char *path = path_of(exclusive[j]);
      CHECK(!np_module_change_preview(a, NP_MODULE_INSTALL, 3, 0, path, why, sizeof why));
      CHECK(strstr(why, exclusive[i]) && strstr(why, exclusive[j]));
      CHECK(!np_module_install(a, path, 3, why, sizeof why));
      CHECK(strstr(why, exclusive[i]) && strstr(why, exclusive[j]));
      CHECK(!np_module_load_checked(a, path, why, sizeof why));
      CHECK(strstr(why, exclusive[i]) && strstr(why, exclusive[j]));
      const char *file = strrchr(path, '/') + 1;
      const char *third = i == 0 && j == 1 ? "IR-PRINT.MOD" : NULL;
      write_conflicting_state(file, third);
      char *original = read_file("peripheral-conflict.nst");
      uint64_t live = 0;
      CHECK(sim_write_ram(a->sim, address, &live));
      CHECK(np_state_restore(a, "peripheral-conflict.nst"));
      const char *notice = np_state_notice();
      CHECK(strstr(notice, exclusive[i]) && strstr(notice, exclusive[j]) &&
            strstr(notice, "port 2") && strstr(notice, "port 3"));
      if (third) CHECK(strstr(notice, "82242A") && strstr(notice, "port 4"));
      CHECK(strstr(in_port(a, 1), "Time") && *in_port(a, 2) &&
            !plugin_module_get_by_port(a->sim, 3) && !plugin_module_get_by_port(a->sim, 4));
      np_port_module restored[4];
      CHECK(np_ports_current(a, restored) && !strcmp(restored[1].part, exclusive[i]));
      CHECK(sim_read_ram(a->sim, address, &live) && live == UINT64_C(0x12345000000002));
      np_program_info program;
      CHECK(np_hp41_programs(a, &program, 1) == 1 && !strcmp(program.name, "NPTEST"));
      CHECK(program.bytes == saved_program.bytes && np_hp41_export_program(a, "peripheral-session.raw", 0));
      char *restored_program = read_file("peripheral-session.raw");
      CHECK(!memcmp(restored_program, program_bytes, program.bytes));
      free(restored_program);
      char *after = read_file("peripheral-conflict.nst");
      CHECK(!strcmp(original, after));
      free(original); free(after);
      CHECK(np_state_save(a, "peripheral-conflict.nst"));
      CHECK(np_state_restore(a, "peripheral-conflict.nst") && !*np_state_notice());
      CHECK(!np_state_restore(a, "peripheral-missing.nst") && !*np_state_notice());
    }
    free(program_bytes);
    CHECK(np_state_restore(a, "peripheral-base.nst"));
    CHECK(!*np_state_notice());
    np_close(a);
  }
  remove("peripheral-session.raw");
  remove("peripheral-base.nst");
  remove("peripheral-conflict.nst");
  puts("PASS port rules: card reader port 4, one 82170A, no 82106A with 82170A, 82106A from port 1 with no gap, "
       "two 82181A not stacked, "
       "CV/CX no 82106A/82170A, CX no 82180A/82182A, no duplicates except memory modules");

  /* Choices per model and port, as the Load/Replace drop-down offers them. */
  const char *names[] = {"41c", "41cv", "41cx"};
  for (np_hp41_model m = NP_HP41_C; m <= NP_HP41_CX; m++) {
    np_port_module empty[4] = {E, E, E, E};
    for (int port = 1; port <= 4; port++) {
      printf("%-4s port %d:", names[m - 1], port);
      unsigned offered = 0;
      for (unsigned i = 0; i < np_standard_module_count; i++)
        if (np_port_accepts(m, empty, port, &mod[i], why, sizeof why)) { printf(" %s", mod[i].part); offered++; }
      putchar('\n');
      /* The 82106A is offered only in port 1 of an empty 41C (no gap). The 19
         application pacs and the 34 third-party modules are offered in any port of any model: the
         rules read the headers, so they do not see that Fun Stuff's four pages do not fit in port 4 (the
         catalog test does), nor where Forth-41's pages go. */
      unsigned expect = np_standard_module_count - (port != 4) - (m != NP_HP41_C ? 2 : port != 1) - (m == NP_HP41_CX ? 2 : 0);
      CHECK(offered == expect);
    }
  }

  /* Real calculators: port-addressed install, replace and move. */
  np_app *a = open_model("41cv");
  uint64_t value = 0x12345678901ULL, read = 0;
  CHECK(sim_write_ram(a->sim, 0x100, &value));
  CHECK(!np_module_install(a, path_of("82104A"), 2, why, sizeof why) && strstr(why, "port 4"));
  CHECK(np_module_install(a, path_of("82104A"), 4, why, sizeof why) && strstr(in_port(a, 4), "Card Reader"));
  CHECK(np_module_install(a, path_of("82180A"), 1, why, sizeof why) && strstr(in_port(a, 1), "Extended Functions"));
  CHECK(sim_read_ram(a->sim, 0x100, &read) && read == value);  /* plugging into an empty port keeps memory */
  CHECK(!np_module_install(a, path_of("82106A"), 2, why, sizeof why) && strstr(why, "full memory"));
  CHECK(!np_module_install(a, path_of("82180A"), 3, why, sizeof why) && strstr(why, "already in port 1"));
  CHECK(np_module_install(a, path_of("82143A"), 2, why, sizeof why) && strstr(in_port(a, 2), "Printer"));
  CHECK(np_module_install(a, path_of("82182A"), 2, why, sizeof why) && strstr(in_port(a, 2), "Time"));  /* replace */
  CHECK(!np_module_move_to(a, 4, 3, why, sizeof why) && strstr(why, "port 4") && strstr(in_port(a, 4), "Card Reader"));
  CHECK(np_module_move_to(a, 1, 3, why, sizeof why) && !*in_port(a, 1) && strstr(in_port(a, 3), "Extended Functions"));
  CHECK(np_module_move_to(a, 3, 2, why, sizeof why) && strstr(in_port(a, 2), "Extended Functions") && strstr(in_port(a, 3), "Time"));
  np_close(a);
  a = open_model("41cx");
  CHECK(!np_module_install(a, path_of("82182A"), 1, why, sizeof why) && strstr(why, "82182A"));
  CHECK(np_module_install(a, path_of("82181A"), 1, why, sizeof why));
  CHECK(!np_module_install(a, path_of("82181A"), 3, why, sizeof why) && strstr(why, "one above the other"));
  CHECK(np_module_install(a, path_of("82181A"), 2, why, sizeof why));
  CHECK(!np_module_move_to(a, 2, 3, why, sizeof why) && strstr(why, "one above the other"));
  CHECK(np_module_move_to(a, 2, 4, why, sizeof why));          /* 1+4: not stacked */
  np_close(a);
  a = open_model("41c");
  CHECK(np_module_install(a, path_of("82106A"), 1, why, sizeof why) && np_module_install(a, path_of("82106A"), 2, why, sizeof why));
  CHECK(!np_module_install(a, path_of("82170A"), 3, why, sizeof why) && strstr(why, "82106A"));
  np_close(a);
  a = open_model("41c");
  CHECK(np_module_install(a, path_of("82170A"), 1, why, sizeof why) && strstr(in_port(a, 1), "Quad"));
  CHECK(!np_module_install(a, path_of("82170A"), 2, why, sizeof why) && strstr(why, "one 82170A"));
  np_close(a);
  /* 82160A HP-IL from the bundled set: plugs in, and the calculator gains
     its HP-IL controller. Adding a printer in another port names both peripherals. */
  a = open_model("41cx");
  CHECK(!(np_capabilities(a) & NP_CAP_HPIL));
  CHECK(np_module_install(a, path_of("82160A"), 3, why, sizeof why) && strstr(in_port(a, 3), "HP-IL"));
  CHECK(np_capabilities(a) & NP_CAP_HPIL);
  CHECK(!np_module_install(a, path_of("82160A"), 1, why, sizeof why) && strstr(why, "already in port 3"));
  CHECK(!np_module_install(a, path_of("82143A"), 1, why, sizeof why) &&
        strstr(why, "82143A Printer") && strstr(why, "82160A HP-IL Module"));
  CHECK(strstr(in_port(a, 3), "HP-IL") && !*in_port(a, 1));
  np_close(a);
  /* Forth-41's file fixes its pages at 04 and 05. The 41CX's
     Time module holds 05, so there its second page takes the placement the ROM
     is documented with on the CX, 07, and the file's page goes back there with
     a saved state. The HP-IL module's own pages are 06 and 07, so on the CX the
     two do not go in together, whichever comes second, and the refusal names
     the page and the module that holds it. On the 41C and 41CV the pages stay
     where the file puts them, and the HP-IL module fits beside them. */
  for (int model = 0; model < 3; model++) {
    a = open_model(names[model]);
    bool cx = model == 2;
    unsigned bank, page; bool ram, enable;
    CHECK(np_module_install(a, file_of("FORTH.MOD"), 2, why, sizeof why));
    plugin_module_t *forth = plugin_module_get_by_port(a->sim, 2);
    snprintf(why, sizeof why, "Forth-41 is not in port 2 of the %s", names[model]);
    CHECK(forth && strstr(in_port(a, 2), "FORTH"));
    snprintf(why, sizeof why, "file page 0 of Forth-41 is not at page 04, bank 1 on the %s", names[model]);
    CHECK(sim_module_page_info(a->sim, forth, 0, &bank, &page, &ram, &enable) && page == 4 && bank == 0 && !ram);
    *why = 0;
    snprintf(why, sizeof why, "file page 1 of Forth-41 (fixed page 05 in the file) is at page %02X, bank %u on the %s",
             page, bank + 1, names[model]);
    CHECK(sim_module_page_info(a->sim, forth, 1, &bank, &page, &ram, &enable) && page == (cx ? 7u : 5u) && bank == 0 && !ram);
    *why = 0;
    printf("%s: Forth-41 at pages 04 and %02X\n", names[model], page);
    if (cx) {
      CHECK(!np_module_install(a, path_of("82160A"), 1, why, sizeof why) && strstr(why, "needs page 07") &&
            strstr(why, "port 2") && strstr(why, "Nothing changed") && !*in_port(a, 1));
      printf("  HP-IL module after it: \"%s\"\n", why);
      CHECK(np_state_save(a, "forth-cx.nst"));
      np_app *b = open_model("41cx");
      snprintf(why, sizeof why, "the state does not restore: \"%s\"", np_state_notice());
      CHECK(np_state_restore(b, "forth-cx.nst") && !*np_state_notice());
      *why = 0;
      plugin_module_t *back = plugin_module_get_by_port(b->sim, 2);
      snprintf(why, sizeof why, "after the restore file page 1 of Forth-41 is at page %02X", page);
      CHECK(back && sim_module_page_info(b->sim, back, 1, &bank, &page, &ram, &enable) && page == 7 && bank == 0);
      *why = 0;
      np_close(b);
      remove("forth-cx.nst");
    } else {
      CHECK(np_module_install(a, path_of("82160A"), 1, why, sizeof why));
    }
    np_close(a);
  }
  a = open_model("41cx");
  CHECK(np_module_install(a, path_of("82160A"), 3, why, sizeof why));
  CHECK(!np_module_install(a, file_of("FORTH.MOD"), 1, why, sizeof why) && strstr(why, "Forth-41 needs page 07") &&
        strstr(why, "port 3") && strstr(why, "Nothing changed") && !*in_port(a, 1) && strstr(in_port(a, 3), "HP-IL"));
  printf("41cx, HP-IL module in port 3 first: \"%s\"\n", why);
  np_close(a);
  a = open_model("15c");
  CHECK(!np_module_install(a, path_of("82143A"), 1, why, sizeof why) && strstr(why, "HP-41"));
  np_close(a);
  puts("PASS installs and moves on the real 41C/41CV/41CX: rules enforced, installs, replaces and moves keep memory; "
       "82160A HP-IL plugs in (HP-IL capability), once, and not with a page-6 printer");
  return 0;
}
