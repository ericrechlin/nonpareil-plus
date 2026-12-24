/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Teenix .pgf program dumps on the program loader
   (pacs/programs-teenix/README.md).

   np-pgf-tool ram CALCULATORS MODEL LISTING [PRESET]
       key LISTING in with the program loader, then print every RAM register
       as "addr value" (hex address, 14 hex digits): the program memory layout.
       PRESET ("addr value" lines) is written into RAM first.
   np-pgf-tool readback CALCULATORS MODEL REGISTERS STEPS [upto]
       power the calculator on, write REGISTERS ("addr value" lines, as above)
       into RAM, then read STEPS steps back through the program display and
       print them as "nn  codes" lines (the loader's readback). With "upto",
       fewer steps are fine when the program display ends sooner (models
       whose program memory grows with the program: 34C, 38E).
   np-pgf-tool verify CALCULATORS MODEL LISTING REGISTERS
       key LISTING in (CLEAR PRGM first) and require each register in
       REGISTERS to hold its value afterwards. A line may end with a mask,
       "addr value mask": then only the digits set in the mask are compared
       (the program digits of a register that also holds calculator
       settings; tools/teenix_books.py PROGRAM_DIGITS says which and why). */
#include "firmware.h"
#include "program_loader.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 15c-192 (Max) and 16c-extended are firmware of the 15C and 16C, not models. */
static np_app *open_model(const char *dir, const char *model) {
  char path[4096];
  const char *face = !strcmp(model, "15c-192") ? "15c" : !strcmp(model, "16c-extended") ? "16c" : model;
  snprintf(path, sizeof path, "%s/%s/%s.kml", dir, face, face);
  np_app *a = np_open(path);
  if (a && face != model && !np_firmware_select(a, model)) { np_close(a); return NULL; }
  if (a) sim_advance(a->sim, 300000);
  return a;
}

/* One "addr value [mask]" line of a register file. The optional mask names
   the digits that are program memory (verify compares only those); without
   one, every digit is compared. */
static int reg_line(FILE *f, unsigned *addr, uint64_t *value, uint64_t *mask) {
  char line[256];
  while (fgets(line, sizeof line, f)) {
    *mask = 0x00ffffffffffffffull;
    int n = sscanf(line, "%x %" SCNx64 " %" SCNx64, addr, value, mask);
    if (n >= 2) return 1;
  }
  return 0;
}

static void dump_ram(np_app *a) {
  for (unsigned addr = 0; addr < 0x400; addr++) {
    uint64_t v = 0;
    if (sim_read_ram(a->sim, (addr_t)addr, &v)) printf("%03x %014" PRIx64 "\n", addr, v);
  }
}

int main(int argc, char **argv) {
  if ((argc == 5 || argc == 6) && !strcmp(argv[1], "ram")) {
    np_app *a = open_model(argv[2], argv[3]);
    if (!a) { fprintf(stderr, "cannot open %s\n", argv[3]); return 2; }
    if (argc == 6) {
      /* PRESET: registers written first (an HP-15C memory partition, DIM (i),
         that leaves room for a program larger than the default pool). */
      static char out[64];
      if (np_program_readback(a, 0, out, sizeof out) < 0) { fprintf(stderr, "power on failed\n"); return 1; }
      FILE *f = fopen(argv[5], "r");
      if (!f) { fprintf(stderr, "cannot read %s\n", argv[5]); return 2; }
      unsigned addr; uint64_t v, mask;
      while (reg_line(f, &addr, &v, &mask))
        if (!sim_write_ram(a->sim, (addr_t)addr, &v)) { fprintf(stderr, "no RAM register %03x\n", addr); fclose(f); return 1; }
      fclose(f);
    }
    static np_program p;
    static np_prog_report r;
    char error[256];
    if (!np_program_parse_file(argv[4], &p, error, sizeof error)) { fprintf(stderr, "%s\n", error); return 2; }
    np_prog_options o = {true, 0, 0};
    if (np_program_load(a, &p, &o, &r) != NP_PROG_OK) { fprintf(stderr, "load: %s\n", r.message); return 1; }
    dump_ram(a);
    return 0;
  }
  if ((argc == 6 || (argc == 7 && !strcmp(argv[6], "upto"))) && !strcmp(argv[1], "readback")) {
    np_app *a = open_model(argv[2], argv[3]);
    if (!a) { fprintf(stderr, "cannot open %s\n", argv[3]); return 2; }
    static char out[NP_PROG_MAX_STEPS * 24];
    if (np_program_readback(a, 0, out, sizeof out) < 0) { fprintf(stderr, "power on failed\n"); return 1; }
    FILE *f = fopen(argv[4], "r");
    if (!f) { fprintf(stderr, "cannot read %s\n", argv[4]); return 2; }
    unsigned addr;
    uint64_t v, mask;
    int written = 0;
    while (reg_line(f, &addr, &v, &mask)) {
      if (!sim_write_ram(a->sim, (addr_t)addr, &v)) { fprintf(stderr, "no RAM register %03x\n", addr); fclose(f); return 1; }
      written++;
    }
    fclose(f);
    int steps = atoi(argv[5]);
    int n = np_program_readback(a, steps, out, sizeof out);
    fputs(out, stdout);
    fprintf(stderr, "%d registers written, %d of %d steps read back\n", written, n, steps);
    return n == steps || (argc == 7 && n > 0) ? 0 : 1;
  }
  if (argc == 6 && !strcmp(argv[1], "verify")) {
    /* Key LISTING in (CLEAR PRGM first) and require every register in
       REGISTERS to hold that value (its masked digits) afterwards. */
    np_app *a = open_model(argv[2], argv[3]);
    if (!a) { fprintf(stderr, "cannot open %s\n", argv[3]); return 2; }
    static np_program p;
    static np_prog_report r;
    char error[256];
    if (!np_program_parse_file(argv[4], &p, error, sizeof error)) { fprintf(stderr, "%s\n", error); return 2; }
    np_prog_options o = {true, 0, 0};
    if (np_program_load(a, &p, &o, &r) != NP_PROG_OK) { printf("LOAD FAIL %s\n", r.message); return 1; }
    FILE *f = fopen(argv[5], "r");
    if (!f) { fprintf(stderr, "cannot read %s\n", argv[5]); return 2; }
    unsigned addr;
    uint64_t want, got, mask;
    int regs = 0, bad = 0;
    while (reg_line(f, &addr, &want, &mask)) {
      regs++;
      if (!sim_read_ram(a->sim, (addr_t)addr, &got) || (got & mask) != (want & mask)) {
        printf("RAM %03x: dump %014" PRIx64 ", keyed in %014" PRIx64 " (program digits %014" PRIx64 ")\n",
               addr, want, got, mask);
        bad++;
      }
    }
    fclose(f);
    printf("%s %d steps keyed in (%u keys), %d registers, %d differ\n", bad ? "FAIL" : "PASS", p.count, r.keys, regs, bad);
    return bad ? 1 : 0;
  }
  fprintf(stderr, "usage: np-pgf-tool ram CALCULATORS MODEL LISTING | readback CALCULATORS MODEL REGISTERS STEPS [upto]"
                  " | verify CALCULATORS MODEL LISTING REGISTERS\n");
  return 2;
}
