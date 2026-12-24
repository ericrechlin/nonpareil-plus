/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Debugger coverage across every prepared calculator model.
 *
 * Probe mode prints the CPU and RAM after a supplied ROM key sequence.
 */
/*
 * Debugger coverage across every prepared calculator model.
 *
 * The RPN stack mappings asserted here were verified live per family by
 * entering distinct values into all four stack levels (probe mode below,
 * NP_DEBUG_PROBE=1): Classic keeps X,Y,Z,T in C,D,E,F; Woodstock keeps
 * them in c,y,z,t with LAST X in RAM register 8; Coconut keeps
 * T,Z,Y,X,Last X in RAM 0..4; Voyagers keep Y,Z,T in RAM 0..2 with
 * Last X in 3 and X (display format) in 4; the 10C instead uses RAM 1
 * for X and 0xFC..0xFF for Y,Z,T,Last X; the 16C is shown raw.
 */
#include "app.h"
#include "arch.h"
#include "debug.h"
#include "firmware.h"
#include "platform.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static void check(bool ok, const char *what, const char *model) {
  if (!ok) {
    fprintf(stderr, "FAIL %s: %s\n", model, what);
    failures++;
  }
}

static void press(np_app *a, int key) {
  np_key(a, key, true);
  sim_advance(a->sim, 1000);
  np_key(a, key, false);
  sim_advance(a->sim, 20000);
}

static void run_keys(np_app *a, const char *key_str) {
  for (const char *k = key_str; *k; k++)
    press(a, *k == 'E' ? 13 : *k == 'S' ? 8 : (int)*k);
  sim_advance(a->sim, 50000);
  sim_stop(a->sim);
}

static chip_t *cpu_of(np_app *a, arch_t arch) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t type = sim_get_chip_info(a->sim, c)->type;
    if ((arch == ARCH_CLASSIC &&
         (type == CHIP_CLASSIC_CTC || type == CHIP_CLASSIC_ARC)) ||
        (arch == ARCH_WOODSTOCK &&
         (type == CHIP_WOODSTOCK_ACT || type == CHIP_SPICE_ACT)) ||
        (arch == ARCH_NUT && type == CHIP_NUT_CPU) ||
        (arch == ARCH_CRICKET && type == CHIP_CRICKET_ACT))
      return c;
  }
  return NULL;
}

static void dump_cpu(sim_t *sim, const char *const *names, int count) {
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  for (int i = 0; i < count; i++) {
    int r = sim_find_register(sim, cpu, (char *)names[i]);
    if (r < 0) {
      printf("  %-10s <absent>\n", names[i]);
      continue;
    }
    const reg_info_t *info = sim_get_register_info(sim, cpu, r);
    for (int e = 0; e < info->array_element_count; e++) {
      uint64_t v = 0;
      sim_read_register(sim, cpu, r, e, &v);
      printf("  %-10s[%d] = %0*" PRIX64 "\n", names[i], e, (info->element_bits + 3) / 4, v);
    }
  }
}

int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  bool probe = getenv("NP_DEBUG_PROBE") != NULL;
  const char *model_kml = argv[1];
  np_app *a = np_open_for_keyboard(model_kml);
  if (!a)
    return 2;
  const char *firmware = getenv("NP_DEBUG_FIRMWARE");
  if (firmware && !np_firmware_select(a, firmware)) return 2;
  sim_advance(a->sim, 100000);
  int platform = calcdef_get_platform(sim_get_calcdef(a->sim));
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(a->sim));
  const char *model = a->kml->model;
  bool classic = arch == ARCH_CLASSIC;
  bool woodstock = arch == ARCH_WOODSTOCK;
  bool coconut = platform == PLATFORM_COCONUT;
  bool voyager = platform == PLATFORM_VOYAGER;
  bool is_10c = voyager && !strcmp(model, "10c");
  bool is_16c = voyager && strstr(model, "16c") == model;

  /* Wake up: Voyager/Coconut models need ON, then dismiss the
     memory-loss indication. */
  bool lit = false;
  for (int i = 0; i < 15; i++)
    lit |= a->display[i] != 0;
  if (voyager || (coconut && !lit)) {
    int on = voyager ? 41 : 1;
    sim_key(a->sim, on, true);
    sim_advance(a->sim, 20000);
    sim_key(a->sim, on, false);
    sim_advance(a->sim, 100000);
    press(a, 8);
  }
  if (coconut)
    press(a, 8);

  /* Exercise a real stack: settled arithmetic where LAST X exists,
     distinct four-level entries where it does not. */
  const char *keys = argc > 2                          ? argv[2]
                     : arch == ARCH_CRICKET ? "2+3="
                     : platform == PLATFORM_KISS ? "2+3+"
                     : (classic || (voyager && !is_10c)) ? "1E2E3E4"
                                                         : "2E3+";
  run_keys(a, keys);
  if (voyager && !probe) {
    unsigned last = is_10c ? 0xff : !strcmp(model, "15c") ? 0x13 : !strcmp(model, "12c") ? 0xea : 3;
    check(np_debug_ram_label(a, last) && strstr(np_debug_ram_label(a, last), "Last X"),
          "model-specific Last X address", model);
    if (last != 3 && !is_10c)
      check(!np_debug_ram_label(a, 3), "no spurious Last X at 003", model);
    check(np_debug_ram_label(a, is_10c ? 1 : 4) &&
          strstr(np_debug_ram_label(a, is_10c ? 1 : 4), "display"), "X display copy identified", model);
  }
  if (getenv("NP_DEBUG_STEPS")) {
    chip_t *cpu2 = cpu_of(a, arch);
    int r = sim_find_register(a->sim, cpu2, (char *)"pc");
    uint64_t pc;
    for (int i = 0; i < 6; i++) {
      sim_read_register(a->sim, cpu2, r, 0, &pc);
      printf("pc=%04llX ", (unsigned long long)pc);
      np_key(a, '+', true);
      sim_advance(a->sim, 2000);
      sim_stop(a->sim);
      sim_single_inst(a->sim);
    }
    sim_read_register(a->sim, cpu2, r, 0, &pc);
    printf("pc=%04llX\n", (unsigned long long)pc);
    np_close(a);
    return 0;
  }

  if (probe) {
    printf("MODEL %s firmware=%s keys=%s display=[%s] platform=%d arch=%d ram=%u\n",
           model, np_firmware_current(a), keys, np_display_text(a), platform,
           (int)arch, sim_get_max_ram_addr(a->sim));
    if (classic) {
      const char *const regs[] = {"a", "b", "c", "d", "e", "f", "m",
                                  "pc", "ret_pc", "group", "rom"};
      dump_cpu(a->sim, regs, sizeof regs / sizeof regs[0]);
    } else if (woodstock) {
      const char *const regs[] = {"a", "b", "c", "y", "z", "t",
                                  "m1", "m2", "pc", "sp", "stack"};
      dump_cpu(a->sim, regs, sizeof regs / sizeof regs[0]);
    } else if (arch == ARCH_CRICKET) {
      const char *const regs[] = {"a", "b", "c", "d", "m", "dsp", "cl", "sw", "al", "pc", "stack"};
      dump_cpu(a->sim, regs, sizeof regs / sizeof regs[0]);
    } else {
      const char *const regs[] = {"a", "b", "c", "m", "n", "pc", "stack"};
      dump_cpu(a->sim, regs, sizeof regs / sizeof regs[0]);
    }
    for (addr_t r = 0; r < sim_get_max_ram_addr(a->sim) && r < 256; r++) {
      uint64_t v = 0;
      if (sim_read_ram(a->sim, r, &v) && v)
        printf("  RAM[%03X] = %014" PRIX64 "\n", r, v);
    }
    char report[65536];
    np_debug(a, report, sizeof report);
    printf("--- np_debug ---\n%s\n", report);
    np_debug_disassembly(a, report, sizeof report);
    printf("--- np_debug_disassembly ---\n%s\n", report);
    np_memory_debug(a, report, sizeof report);
    printf("--- np_memory_debug ---\n%s\n", report);
    np_close(a);
    return 0;
  }

  static char report[65536];
  np_debug(a, report, sizeof report);

  /* Architecture-accurate register report. */
  if (classic) {
    check(strstr(report, "[CPU CTC/ARC]"), "classic CPU section", model);
    check(strstr(report, "T       1.000000000e+00  (f)"), "classic T (f)",
          model);
    check(strstr(report, "Z       2.000000000e+00  (e)"), "classic Z (e)",
          model);
    check(strstr(report, "Y       3.000000000e+00  (d)"), "classic Y (d)",
          model);
    check(strstr(report, "(display, rounded)"), "classic X display row",
          model);
    /* X settles into c after arithmetic on every classic except the
       HP-55, which keeps a finished entry in A only (verified live). */
    if (strcmp(model, "55"))
      check(strstr(report, "C work  4.000000000e+00  (c, working)"), "classic X (c)",
            model);
    check(strstr(report, "ret_pc[0]"), "single-level return address", model);
  } else if (woodstock) {
    check(strstr(report, "[CPU ACT]"), "ACT CPU section", model);
    check(strstr(report, "return stack (hardware, 2 levels"), "return stack",
          model);
    /* X row presence only: the working c register is firmware scratch at
       key-scan stop points, so its content is not asserted per model. */
    if (platform == PLATFORM_KISS) {
      check(strstr(report,"[Algebraic working registers]")&&!strstr(report,"[RPN stack]"),"HP10 algebraic labels",model);
      check(strstr(report,"hp10_buffer[19]")&&strstr(report,"hp10_position[0]"),"HP10 complete printer metadata",model);
    } else check(strstr(report, "(c, working)"), "woodstock X working row", model);
    /* LAST X exactly where each firmware keeps it (ROM sources + live). */
    if (!strcmp(model, "25") || !strcmp(model, "25c"))
      check(strstr(report, "Last X  3.000000000e+00  (register 0x008)"),
            "HP-25 LAST X in RAM 8", model);
    else if (!strcmp(model, "27"))
      check(strstr(report, "Last X  3.000000000e+00  (register 0x00F)"),
            "HP-27 LAST X in RAM 15", model);
    else if (!strcmp(model, "67") || !strcmp(model, "97"))
      check(strstr(report, "Last X  3.000000000e+00  (m2)"),
            "HP-67/97 LAST X in m2", model);
    else
      check(!strstr(report, "Last X  "), "no unverified LAST X row", model);
  } else if (arch == ARCH_CRICKET) {
    check(strstr(report,"[CPU Cricket]") && strstr(report,"stack[1]") &&
          strstr(report,"sw[0]") && strstr(report,"al[0]"), "Cricket watch and return-stack registers",model);
  } else {
    check(strstr(report, "[CPU Nut]"), "Nut CPU section", model);
    check(strstr(report, "return stack (hardware, 4 levels"), "return stack",
          model);
    check(strstr(report, "active_bank[page]"), "active banks", model);
    check(strstr(report, "stack[3]"), "full return stack depth", model);
    if (coconut) {
      check(strstr(report, "X       5.000000000e+00  (register 0x003)"),
            "coconut X in RAM 3", model);
      check(strstr(report, "Last X  3.000000000e+00  (register 0x004)"),
            "coconut Last X in RAM 4", model);
    } else if (is_10c) {
      check(strstr(report, "X       5.000000000e+00  (n)"),
            "10C X in N", model);
      check(strstr(report, "Last X  3.000000000e+00  (register 0x0FF)"),
            "10C Last X in RAM 0xFF", model);
    } else if (is_16c) {
      check(strstr(report, "Y       raw 0x00000000000003  (register 0x000)"),
            "16C Y raw", model);
      check(strstr(report, "Z       raw 0x00000000000002  (register 0x001)"),
            "16C Z raw", model);
      check(strstr(report, "T       raw 0x00000000000001  (register 0x002)"),
            "16C T raw", model);
      check(strstr(report, "X       raw 0x"), "16C X raw", model);
      check(strstr(report, "Last X  raw 0x"), "16C Last X low word", model);
    } else {
      check(strstr(report, "Y       3.000000000e+00  (register 0x000)"),
            "voyager Y in RAM 0", model);
      check(strstr(report, "Z       2.000000000e+00  (register 0x001)"),
            "voyager Z in RAM 1", model);
      check(strstr(report, "T       1.000000000e+00  (register 0x002)"),
            "voyager T in RAM 2", model);
      check(strstr(report, "X display 4.e+00  (register 0x004)"),
            "voyager X display format in RAM 4", model);
    }
  }
  check(strstr(report, "[All registers]"), "complete metadata dump", model);
  check(strstr(report, "pc[0]"), "pc[0] addressing", model);

  /* Disassembly at the live PC, honoring banks. Keep a key held so the
     CPU is awake in its key-scan loop: idle Nut machines halt, and
     stepping a halted calculator is intentionally a no-op. */
  static char listing[32768];
  np_debug_disassembly(a, listing, sizeof listing);
  check(strstr(listing, "[Disassembly] from pc[0]"), "listing header", model);
  check(strstr(listing, "=> 0x"), "current-PC marker", model);
  np_key(a, '+', true);
  if (arch != ARCH_CRICKET) sim_advance(a->sim, 2000);
  sim_stop(a->sim);
  np_debug_disassembly(a, listing, sizeof listing);
  /* The first instruction after a stop can be a no-op for the listing
     (self-loop or two-word prefix), so allow a few steps to move. */
  bool moved = false;
  static char stepped[32768];
  for (int i = 0; i < 3 && !moved; i++) {
    sim_single_inst(a->sim);
    np_debug_disassembly(a, stepped, sizeof stepped);
    moved = strcmp(listing, stepped) != 0;
  }
  check(moved, "listing tracks stepping", model);
  np_release(a);
  /* RAM view: labels and the historical HP-41 decode contract. */
  static char ram[65536];
  np_memory_debug(a, ram, sizeof ram);
  check(strstr(ram, "RAM registers (packed hexadecimal digits)"),
        "RAM view header", model);
  if (coconut)
    check(strstr(ram, "003  05000000000000  X  5.000000000e+00"),
          "coconut RAM X row and 5.000000000e+00 decode", model);
  else if (is_10c)
    check(strstr(ram, "0FF  03000000000000  Last X  3.000000000e+00"),
          "10C RAM Last X row", model);
  else if (is_16c)
    check(strstr(ram, "000  00000000000003  Y (low)  raw 0x00000000000003"),
          "16C RAM raw label", model);
  else if (woodstock) {
    if (!strcmp(model, "25") || !strcmp(model, "25c"))
      check(strstr(ram, "008  03000000000000  Last X  3.000000000e+00"),
            "HP-25 RAM Last X row", model);
    else if (!strcmp(model, "27"))
      check(strstr(ram, "00F  03000000000000  Last X  3.000000000e+00"),
            "HP-27 RAM Last X row", model);
  } else if (voyager)
    check(strstr(ram, "004  04FFFFFFFFF000  X display  4.e+00"),
          "voyager RAM X display row", model);


  /* Register editor path: metadata addressing write, visible in views. */
  chip_t *cpu = cpu_of(a, arch);
  check(cpu != NULL, "CPU chip detected", model);
  if (cpu) {
    int r = sim_find_register(a->sim, cpu, (char *)"c");
    check(r >= 0, "c register present", model);
    if (r >= 0) {
      uint64_t value = 0;
      check(sim_read_register(a->sim, cpu, r, 0, &value), "c readable", model);
      value = (value & ~(uint64_t)0xf) | 5;
      check(sim_write_register(a->sim, cpu, r, 0, &value), "c writable",
            model);
      np_debug(a, report, sizeof report);
      char expected[40];
      snprintf(expected, sizeof expected, "c[0] = 0x%014" PRIX64, value);
      check(strstr(report, expected), "edited value shown in report", model);
    }
  }

  /* Snapshot the model name before np_close frees the KML. */
  char model_name[64];
  snprintf(model_name, sizeof model_name, "%s",
           model ? model : "(unknown)");
  np_close(a);
  if (failures) {
    fprintf(stderr, "FAILURES: %d\n", failures);
    return 1;
  }
  printf("PASS: debugger coverage for %s\n", model_name);
  return 0;
}
