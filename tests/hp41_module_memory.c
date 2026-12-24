/* SPDX-License-Identifier: GPL-2.0-or-later
 * 0.16: HP-41 module changes keep Continuous Memory as the hardware does
 * (native/hp41_power.h, doc/native/hp41-module-memory.md). Headless, on the
 * real 41C, 41CV and 41CX ROMs with the bundled V41 R9O modules:
 *  - a typed program and data registers survive plugging in, replacing,
 *    moving and removing ROM modules (82143A, 82182A, 82104A, 82153A);
 *  - 82106A Memory Modules are port-addressed; one plugged in adds 64 data
 *    registers; removing one with the partition below it drops the data
 *    registers it held (SIZE shrinks), with the partition in it the ROM
 *    shows MEMORY LOST (HP-41C/41CV Operating Manual 00041-90328 p. 23);
 *  - a moved memory module comes back blank;
 *  - 82181A Extended Memory: odd ports at 0x201, even ports at 0x301; files
 *    in a removed module are lost, the others kept (82180A manual p. 20);
 *  - each confirmation preview says exactly that.
 * usage: np-hp41-module-memory-test <calculators root with modules/>
 */
#include "test_model_face.h"
#include "app.h"
#include "arch.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include "memory_edit.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static np_app *a;
static double rate;
static char why[600], root[4096];
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s; display=[%s] why=[%s]\n", __LINE__, #c, \
                                          a ? np_display_text(a) : "", why); exit(1); } } while (0)
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
static void alpha(const char *s) { key(4); text(s); key(4); }
static const char *lcd(void) { return np_display_text(a); }
static const char *module(const char *part) {
  static char path[4096];
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].part, part)) {
      snprintf(path, sizeof path, "%s/modules/%s", root, np_standard_modules[i].file);
      return path;
    }
  fprintf(stderr, "no %s\n", part); exit(2);
}
static void open_model(const char *model) {
  char kml[4096]; snprintf(kml, sizeof kml, "%s/%s" NP_TEST_MODEL_SUFFIX "/%s.kml", root, model, model);
  a = np_open(kml); CHECK(a);
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_set_speed(a, 1));
  run(1); key(44); run(0.5);                    /* ON, clear MEMORY LOST */
}
/* Data registers as the ROM keeps them: R00 at the partition address in
   status register c (bits 12-21), up to the top of contiguous main memory. */
static unsigned curtain(void) { uint64_t c = 0; CHECK(sim_read_ram(a->sim, 0x00d, &c)); return (unsigned)(c >> 12) & 0x3ff; }
static unsigned top(void) { uint64_t v; unsigned t = 0x0bf; while (t < 0x1ff && sim_read_ram(a->sim, t + 1, &v)) t++; return t; }
static unsigned size(void) { return top() + 1 - curtain(); }
static uint64_t raw(unsigned r) { uint64_t x = 0; CHECK(r < size() && sim_read_ram(a->sim, curtain() + r, &x)); return x; }
static void set_raw(unsigned r, uint64_t x) { CHECK(r < size() && sim_write_ram(a->sim, curtain() + r, &x)); }
static double reg(unsigned r) {
  uint64_t x = raw(r);
  int exp = (int)((x & 15) + 10 * ((x >> 4) & 15));
  if (((x >> 8) & 15) == 9) exp = -(100 - exp);
  double m = 0;
  for (int i = 12; i >= 3; i--) m = m * 10 + (double)((x >> (4 * i)) & 15);
  return m / 1e9 * pow(10, exp) * (((x >> 52) & 15) == 9 ? -1 : 1);
}
static void sto(const char *value, const char *r) { text(value); key(33); text(r); run(0.3); }
static void set_size(const char *three) { key(32); alpha("size"); run(0.3); text(three); run(2); }
/* PRGM, LBL "AB", 1, +, GTO .., PRGM: one program closed by an END. */
static void type_program(void) {
  key(3); run(0.3);
  shift_key(33); alpha("ab"); run(0.3);
  text("1"); key(61); run(0.3);
  key(3); run(0.5);
}
static bool program_ok(void) {
  np_program_info items[4];
  return np_hp41_programs(a, items, 4) == 1 && !strcmp(items[0].name, "AB");
}
static bool memory_lost(void) { return strstr(lcd(), "MEMORY LOST") != NULL; }
static void preview(np_module_op op, int port, int to, const char *path) {
  CHECK(np_module_change_preview(a, op, port, to, path, why, sizeof why));
  fprintf(stderr, "    preview: %s\n", why);
}
static void say(const char *what) { fprintf(stderr, "  %-44s SIZE=%03u [%s]\n", what, size(), lcd()); }

static char *slurp(const char *path) {
  FILE *f = fopen(path, "rb"); CHECK(f);
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  char *t = malloc((size_t)n + 1); CHECK(t && fread(t, 1, (size_t)n, f) == (size_t)n); fclose(f);
  t[n] = 0; return t;
}
static void spit(const char *path, const char *t) { FILE *f = fopen(path, "wb"); CHECK(f && fputs(t, f) >= 0 && !fclose(f)); }
static uint64_t ram_at(unsigned address) { uint64_t v = 0; CHECK(sim_read_ram(a->sim, address, &v)); return v; }
static const char *part_in(int port) {
  static np_port_module ports[4]; static char label[96];
  np_ports_current(a, ports);
  snprintf(label, sizeof label, "%s", ports[port - 1].present ? ports[port - 1].part : "");
  return label;
}
/* ROM modules come and go; program and registers stay. */
static void rom_swaps(const char *model) {
  fprintf(stderr, "%s: ROM module swaps\n", model);
  open_model(model);
  type_program();
  sto("7", "05");
  unsigned before = size();
  CHECK(program_ok() && reg(5) == 7);
  bool cx = !strcmp(model, "41cx");
  const char *first = cx ? module("82153A") : module("82182A");
  preview(NP_MODULE_INSTALL, 3, 0, module("82143A"));
  CHECK(!strcmp(why, "Nothing in memory is lost."));
  CHECK(np_module_install(a, module("82143A"), 3, why, sizeof why)); say("plug 82143A into port 3");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == before);
  preview(NP_MODULE_INSTALL, 3, 0, first);
  CHECK(np_module_install(a, first, 3, why, sizeof why)); say("replace it");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == before);
  preview(NP_MODULE_MOVE, 3, 2, NULL);
  CHECK(np_module_move_to(a, 3, 2, why, sizeof why)); say("move port 3 to 2");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == before);
  CHECK(np_module_install(a, module("82104A"), 4, why, sizeof why)); say("plug 82104A into port 4");
  preview(NP_MODULE_REMOVE, 2, 0, NULL);
  CHECK(np_module_remove_checked(a, 2, why, sizeof why)); say("remove port 2");
  CHECK(np_module_remove_checked(a, 4, why, sizeof why)); say("remove port 4");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == before);
  /* The program still runs: 41 + 1. */
  text("41"); key(32); alpha("ab"); run(1.5);
  CHECK(strstr(lcd(), "42"));
  np_close(a); a = NULL;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  snprintf(root, sizeof root, "%s", argv[1]);
  rom_swaps("41c");
  rom_swaps("41cv");
  rom_swaps("41cx");

  /* 41C main memory: 82106A port-addressed, SIZE grows and shrinks. */
  fprintf(stderr, "41c: 82106A memory modules\n");
  open_model("41c");
  type_program();
  sto("7", "05");
  CHECK(size() == 17);
  CHECK(!np_module_change_preview(a, NP_MODULE_INSTALL, 2, 0, module("82106A"), why, sizeof why) && strstr(why, "port 1"));
  preview(NP_MODULE_INSTALL, 1, 0, module("82106A"));
  CHECK(np_module_install(a, module("82106A"), 1, why, sizeof why)); say("82106A into port 1");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == 81);
  uint64_t probe;
  CHECK(sim_read_ram(a->sim, 0x100, &probe) && !sim_read_ram(a->sim, 0x140, &probe));
  sto("70", "70");
  CHECK(np_module_install(a, module("82106A"), 2, why, sizeof why)); say("82106A into port 2");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && reg(70) == 70 && size() == 145);
  CHECK(!np_module_remove_checked(a, 1, why, sizeof why) && strstr(why, "highest port"));
  preview(NP_MODULE_REMOVE, 2, 0, NULL);
  CHECK(strstr(why, "R81 to R144") && strstr(why, "SIZE becomes 081"));
  CHECK(np_module_remove_checked(a, 2, why, sizeof why)); say("remove port 2");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && reg(70) == 70 && size() == 81);
  preview(NP_MODULE_REMOVE, 1, 0, NULL);
  CHECK(strstr(why, "R17 to R80") && strstr(why, "SIZE becomes 017"));
  CHECK(np_module_remove_checked(a, 1, why, sizeof why)); say("remove port 1");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == 17);
  /* The partition inside the module: MEMORY LOST. */
  CHECK(np_module_install(a, module("82106A"), 1, why, sizeof why)); say("82106A into port 1 again");
  CHECK(size() == 81 && reg(5) == 7);
  set_size("010"); say("SIZE 010");
  CHECK(size() == 10);
  preview(NP_MODULE_REMOVE, 1, 0, NULL);
  CHECK(strstr(why, "The program/data partition is in the 82106A in port 1: removing it gives MEMORY LOST.") &&
        strstr(why, "SIZE 064"));
  CHECK(np_module_remove_checked(a, 1, why, sizeof why)); say("remove port 1");
  CHECK(memory_lost() && !program_ok());
  np_close(a); a = NULL;

  /* 82170A Quad Memory: any port, moving it clears what it held. */
  fprintf(stderr, "41c: 82170A quad memory\n");
  open_model("41c");
  type_program();
  sto("7", "05");
  CHECK(np_module_install(a, module("82170A"), 2, why, sizeof why)); say("82170A into port 2");
  CHECK(!memory_lost() && program_ok() && size() == 273);
  set_raw(200, 0x0123456789abcULL);  /* R100-R319 are reached indirectly */
  CHECK(np_module_install(a, module("82143A"), 1, why, sizeof why)); say("82143A into port 1");
  CHECK(raw(200) == 0x0123456789abcULL && reg(5) == 7 && size() == 273);
  preview(NP_MODULE_MOVE, 2, 4, NULL);
  CHECK(strstr(why, "R17 to R272") && strstr(why, "come back cleared"));
  CHECK(np_module_move_to(a, 2, 4, why, sizeof why)); say("move the 82170A to port 4");
  CHECK(!memory_lost() && program_ok() && reg(5) == 7 && size() == 273 && raw(200) == 0);
  /* With the partition in it, unplugging it clears Continuous Memory even
     when it goes straight back into another port. */
  set_size("010"); say("SIZE 010");
  CHECK(size() == 10);
  preview(NP_MODULE_MOVE, 4, 3, NULL);
  CHECK(strstr(why, "The program/data partition is in the 82170A in port 4: moving it gives MEMORY LOST.") &&
        strstr(why, "even when it goes straight into another port") && strstr(why, "SIZE 256"));
  CHECK(np_module_move_to(a, 4, 3, why, sizeof why)); say("move the 82170A to port 3");
  CHECK(memory_lost() && !program_ok());
  np_close(a); a = NULL;

  /* Extended memory: 82180A with two 82181A, by port column. */
  fprintf(stderr, "41cv: 82180A and two 82181A\n");
  open_model("41cv");
  CHECK(np_module_install(a, module("82180A"), 4, why, sizeof why));
  CHECK(np_module_install(a, module("82181A"), 1, why, sizeof why));
  CHECK(!np_module_install(a, module("82181A"), 3, why, sizeof why) && strstr(why, "one above the other"));
  CHECK(np_module_install(a, module("82181A"), 2, why, sizeof why));
  CHECK(sim_read_ram(a->sim, 0x201, &probe) && sim_read_ram(a->sim, 0x301, &probe));
  CHECK(plugin_module_get_ram_blocks(plugin_module_get_by_port(a->sim, 1)) == 1u << 5);  /* odd port: 0x201 */
  CHECK(plugin_module_get_ram_blocks(plugin_module_get_by_port(a->sim, 2)) == 1u << 6);  /* even port: 0x301 */
  type_program();
  static const char *names[] = {"FA", "FB", "FC"};
  static const char *lengths[] = {"100", "200", "200"};
  for (int i = 0; i < 3; i++) { alpha(names[i]); text(lengths[i]); key(32); alpha("crfld"); run(1.5); say(names[i]); }
  np_mem_xm_file files[8]; unsigned count = 0;
  CHECK(np_mem_xm_report(a, files, 8, &count) == NP_MEM_OK && count == 3);
  for (unsigned i = 0; i < count; i++) fprintf(stderr, "    file %s at %03x, %u registers\n", files[i].name, files[i].register_address, files[i].length);
  CHECK(files[1].blocks == (1u << 4 | 1u << 5) && files[2].blocks == (1u << 5 | 1u << 6));  /* FB spills into port 1, FC into port 2 */
  preview(NP_MODULE_REMOVE, 2, 0, NULL);
  CHECK(strstr(why, "82181A in port 2") && strstr(why, "the file FC, which reaches") && !strstr(why, "FB"));
  preview(NP_MODULE_REMOVE, 1, 0, NULL);
  CHECK(strstr(why, "files FB, FC,") && !strstr(why, "FA"));
  preview(NP_MODULE_REMOVE, 4, 0, NULL);
  CHECK(strstr(why, "All extended memory is lost"));
  CHECK(np_module_remove_checked(a, 2, why, sizeof why)); say("remove the 82181A in port 2");
  /* FA and FB are kept; FC reached into the removed module. The 82180A
     closes its chain at the first extended-memory function. */
  CHECK(!memory_lost() && program_ok());
  key(32); alpha("emdir"); run(3); say("EMDIR");
  CHECK(np_mem_xm_report(a, files, 8, &count) == NP_MEM_OK && count == 2 &&
        !strcmp(files[0].name, "FA") && !strcmp(files[1].name, "FB"));
  np_close(a); a = NULL;

  /* Module RAM is port-addressed and the state says so: an 82106A in port 1
     beside a printer in port 2 keeps its registers through save and restore. */
  fprintf(stderr, "41c: port-addressed state\n");
  uint64_t mark = 0x0123456789abcULL;
  open_model("41c");
  type_program();
  CHECK(np_module_install(a, module("82106A"), 1, why, sizeof why) && np_module_install(a, module("82143A"), 2, why, sizeof why));
  CHECK(sim_write_ram(a->sim, 0x13f, &mark));
  CHECK(np_state_save(a, "module-memory-0.16.nst"));
  char *xml = slurp("module-memory-0.16.nst");
  CHECK(strstr(xml, " hp41_ram=\"port\""));
  free(xml);
  np_close(a);
  open_model("41c");
  CHECK(np_state_restore(a, "module-memory-0.16.nst") && !np_state_notice()[0]);
  CHECK(ram_at(0x13f) == mark && !strcmp(part_in(1), "82106A") && !strcmp(part_in(2), "82143A") && program_ok());
  np_close(a);

  /* V41 LOD files: V41 R9O gives module RAM the next free addresses in
     $MODULE order, so MEM after a printer is at 0x100: placed in port 1. */
  fprintf(stderr, "41c: V41 LOD\n");
  spit("module-memory.lod", "$MODULE NUT-C\n$MODULE 82143a\n$MODULE MEM\n:RAM 13f 00 01 23 45 67 89 ab\n");
  open_model("41c");
  CHECK(np_hp41_import_lod(a, "module-memory.lod"));
  fprintf(stderr, "    port 1: %s, ", part_in(1)); fprintf(stderr, "port 2: %s, 0x13f=%llx\n", part_in(2), (unsigned long long)ram_at(0x13f));
  CHECK(!strcmp(part_in(1), "82106A") && ram_at(0x13f) == UINT64_C(0x0123456789ab) && !np_state_notice()[0]);
  np_close(a); a = NULL;
  remove("module-memory-0.16.nst"); remove("module-memory.lod");
  puts("PASS 0.16 module memory");
  return 0;
}
