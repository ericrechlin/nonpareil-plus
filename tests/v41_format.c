/* SPDX-License-Identifier: GPL-3.0-only */
/* V41 parity: V41 R9O debugger presentation formats on the real 41CX ROM.
   Oracles are the V41 R9O Help examples (Help.txt, sections "MCode Console"
   and "BREAKPOINTS") and V41 Dialogs.cpp/HP41Trace.cpp formatting rules.
   Mnemonics come from the selected audited dialect, never V41's private
   table: the Help strings are matched exactly in the HP (VASM) dialect, and
   in the other dialects exactly apart from the mnemonic/field tokens. */
#include "v41_format.h"
#include "breakpoint.h"
#include "dis_dialect.h"
#include "arch.h"
#include "proc_int.h"
#include "digit_ops.h"
#include "proc_nut.h"
#include "trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks;
#define EXPECT(got, want) do { if (strcmp((got), (want))) { \
  fprintf(stderr, "FAIL line %d:\n  got  [%s]\n  want [%s]\n", __LINE__, (got), (want)); exit(1); } \
  checks++; printf("  ok [%s]\n", (got)); } while (0)
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } checks++; } while (0)
static nut_reg_t *cpu(np_app *a) { return get_chip_data(sim_get_next_chip(a->sim, NULL)); }
static void dialect(const char *name) { np_dialect_t d; CHECK(np_dialect_parse(name, &d)); np_dialect_set(d); }

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 200000);
  char buf[256];

  /* Help "MCode Console": "ST: --BA-- 7-------" = ST bits 11, 10 and 7. */
  for (int i = 0; i < SSIZE; i++) cpu(a)->s[i] = i == 11 || i == 10 || i == 7;
  CHECK(np_v41_st(a, buf, sizeof buf)); EXPECT(buf, "ST: --BA-- 7-------");
  for (int i = 0; i < SSIZE; i++) cpu(a)->s[i] = true;
  CHECK(np_v41_st(a, buf, sizeof buf)); EXPECT(buf, "ST: DCBA98 76543210");
  for (int i = 0; i < SSIZE; i++) cpu(a)->s[i] = false;
  CHECK(np_v41_st(a, buf, sizeof buf)); EXPECT(buf, "ST: ------ --------");
  /* FI: same bitfield rule over flag inputs 13..0 (V41 Dialogs.cpp). */
  for (int i = 0; i < 14; i++) cpu(a)->ext_flag[i] = i == 13 || i == 12 || i == 0;
  CHECK(np_v41_fi(a, buf, sizeof buf)); EXPECT(buf, "FI: DC-----------0");
  for (int i = 0; i < 14; i++) cpu(a)->ext_flag[i] = false;
  /* BK: banks 1..4 of pages 0..15, separator between pages 7 and 8. */
  CHECK(np_v41_bk(a, buf, sizeof buf)); EXPECT(buf, "BK: 11111111 11111111");
  cpu(a)->active_bank[5] = 1; cpu(a)->active_bank[15] = 3;
  CHECK(np_v41_bk(a, buf, sizeof buf)); EXPECT(buf, "BK: 11111211 11111114");
  cpu(a)->active_bank[5] = 0; cpu(a)->active_bank[15] = 0;

  /* Help "BREAKPOINTS" on the HP-41CX: DATE at 5100h (50400o). */
  dialect("hp");
  CHECK(np_v41_breakpoint_line(a, 0, 0x5100, false, buf, sizeof buf));
  EXPECT(buf, "5100: 2D9168 [DATE]  GSUBNC 5AB6");          /* Help, exact */
  CHECK(np_v41_breakpoint_line(a, 1, 0x5100, false, buf, sizeof buf));
  EXPECT(buf, "2#5100: 0CA   C=B WPT");                     /* Help, exact */
  CHECK(np_v41_breakpoint_line(a, 0, 0x5100, true, buf, sizeof buf));
  EXPECT(buf, "0050400: 2D9168 [DATE]  GSUBNC 055266");     /* V41 octal form */
  /* Substitution: other audited dialects change only the mnemonic/field tokens. */
  dialect("zencode");
  CHECK(np_v41_breakpoint_line(a, 0, 0x5100, false, buf, sizeof buf)); EXPECT(buf, "5100: 2D9168 [DATE]  NCXQ 5AB6");
  CHECK(np_v41_breakpoint_line(a, 1, 0x5100, false, buf, sizeof buf)); EXPECT(buf, "2#5100: 0CA   C=B WPT");
  dialect("jacobs");
  CHECK(np_v41_breakpoint_line(a, 0, 0x5100, false, buf, sizeof buf)); EXPECT(buf, "5100: 2D9168 [DATE]  ?NCXQ 5AB6");
  CHECK(np_v41_breakpoint_line(a, 1, 0x5100, false, buf, sizeof buf)); EXPECT(buf, "2#5100: 0CA   C=B R<");
  dialect("nonpareil");
  CHECK(np_v41_breakpoint_line(a, 0, 0x5100, false, buf, sizeof buf)); EXPECT(buf, "5100: 2D9168 [DATE]  ?nc gosub 5AB6");

  /* Global name parser inputs from the Help resolve to the same line. */
  dialect("hp");
  CHECK(np_breakpoint_set(a, "DATE") && np_breakpoint_set(a, "2#50400o"));
  CHECK(np_breakpoint_format(a, 0, buf, sizeof buf)); EXPECT(buf, "5100: 2D9168 [DATE]  GSUBNC 5AB6 (all banks)");
  CHECK(np_breakpoint_format(a, 1, buf, sizeof buf)); EXPECT(buf, "2#5100: 0CA   C=B WPT");

  /* Short jump: V41 trace_class3 "OPC\tLABEL\tMNEM\t+disp\tTARGET". */
  CHECK(np_v41_instruction(a, 0, 0x0101, false, buf, sizeof buf)); EXPECT(buf, "01F\t\t\tGOC\t+3\t0104");     /* empty label column = one tab */

  /* Trace: V41 TraceOut with and without the numeric opcode (R9L column fix). */
  CHECK(np_v41_trace_line(a, 0, 0x5100, false, true, buf, sizeof buf));
  EXPECT(buf, "5100  2D9168\t[DATE]\t\tGSUBNC\t5AB6");
  CHECK(np_v41_trace_line(a, 0, 0x5100, false, false, buf, sizeof buf));
  EXPECT(buf, "5100  [DATE]\tGSUBNC\t5AB6");
  CHECK(np_v41_trace_line(a, 1, 0x5100, false, false, buf, sizeof buf));
  EXPECT(buf, "5100  \t\tC=B\tWPT");          /* end tab 16 is not > 16: kept */
  CHECK(np_v41_trace_line(a, 1, 0x5100, true, false, buf, sizeof buf));
  EXPECT(buf, "050400  \t\tC=B\tWPT");        /* octal limit 24 */
  /* Pure TraceOut rule: a label wider than the first tab stop loses its tab. */
  np_v41_trace_compose("3B8\t[ALONGNAME]\tREAD\t3(X)", 6, false, false, buf, sizeof buf);
  EXPECT(buf, "[ALONGNAME]READ\t3(X)");
  np_v41_trace_compose("3B8\t[X]\t\tREAD\t3(X)", 6, false, false, buf, sizeof buf);
  EXPECT(buf, "[X]\tREAD\t3(X)");

  /* QUAD remark (V41 R9L); targets carry their global names (GOSUB2 23E4,
     GOSUB 0FDE in the V41 table) as V41 trace_class1 does: NCXQ to NCXQREL quad 2 entry 23E4 + low word 155
     at 5800 (written into this throwaway calculator's page 5 image). */
  rom_word_t w[3] = {(0x3e4 & 0xff) << 2 | 1, (0x23e4 >> 8) << 2 | 0, 0x155};
  for (int i = 0; i < 3; i++) { sim_set_rom_write_enable(a->sim, 0, 0x5800 + i, true); CHECK(sim_write_rom(a->sim, 0, 0x5800 + i, &w[i])); }
  CHECK(np_v41_instruction(a, 0, 0x5800, false, buf, sizeof buf));
  char want[96]; snprintf(want, sizeof want, "%03X%03X\t\t\tGSUBNC\t[GOSUB2] 23E4\t;GSB41C 5955", w[0], w[1]);
  EXPECT(buf, want);
  dialect("zencode");
  CHECK(np_v41_instruction(a, 0, 0x5800, true, buf, sizeof buf));
  snprintf(want, sizeof want, "%03X%03X\t\t\tNCXQ\t[GOSUB2] 021744\t;NCXQREL 054525", w[0], w[1]);
  EXPECT(buf, want);
  /* Same-quad entry 0FDE uses the instruction's own quad (5800 is quad 2). */
  w[0] = (0xfde & 0xff) << 2 | 1; w[1] = (0x0fde >> 8) << 2 | 0;
  for (int i = 0; i < 2; i++) CHECK(sim_write_rom(a->sim, 0, 0x5800 + i, &w[i]));
  dialect("jacobs");
  CHECK(np_v41_instruction(a, 0, 0x5800, false, buf, sizeof buf));
  snprintf(want, sizeof want, "%03X%03X\t\t\t?NCXQ\t[GOSUB] 0FDE\t;?NCXQREL 5955", w[0], w[1]);
  EXPECT(buf, want);

  np_close(a);

  /* Trace files: each instruction line is the V41 TraceOut line for its own
     address, with and without the Opcode option (NP_TRACE_OPCODE). */
  for (int opcode = 0; opcode < 2; opcode++) {
    a = np_open(argv[1]); CHECK(a); sim_advance(a->sim, 200000);
    dialect("hp");
    const char *path = opcode ? "v41-trace-opcode.txt" : "v41-trace-plain.txt";
    CHECK(np_trace_start(a, path, false, opcode ? NP_TRACE_OPCODE : 0, 1u << 20));
    np_key(a, '7', true);                         /* wake the ROM: digit entry */
    unsigned steps = np_debug_steps(a, 40);
    np_key(a, '7', false);
    CHECK(steps == 40);
    np_trace_stop(a);
    FILE *f = fopen(path, "r"); CHECK(f);
    char line[512]; int lines = 0;
    while (fgets(line, sizeof line, f)) {
      if (line[0] == '#' || line[0] == ' ' || !strchr("0123456789ABCDEF", line[0])) continue;
      line[strcspn(line, "\n")] = 0;
      unsigned pc = 0; CHECK(sscanf(line, "%4X", &pc) == 1);
      char *bank = strstr(line, "\t;bank ");
      int b = bank ? bank[7] - '1' : 0;
      if (bank) *bank = 0;
      char want[256]; CHECK(np_v41_trace_line(a, b, (addr_t)pc, false, opcode, want, sizeof want));
      if (strcmp(line, want)) { fprintf(stderr, "trace line [%s] != [%s]\n", line, want); exit(1); }
      /* With the Opcode option the second field is the numeric opcode. */
      CHECK(opcode == (line[6] != '\t' && strspn(line + 6, "0123456789ABCDEF") >= 3));
      lines++;
    }
    fclose(f); remove(path);
    printf("  trace %s opcode: %d V41 lines\n", opcode ? "with" : "without", lines);
    CHECK(lines == 40);
    np_close(a);
  }
  printf("V41 debugger presentation: %d checks PASS\n", checks);
  return 0;
}
