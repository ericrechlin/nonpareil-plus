/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Structured memory editing tests against a real 41CX (X-Functions
 * X-Memory registers present) and a Voyager model for the
 * unsupported-feature matrix.  Chain fixtures are written with the
 * module's own bounded register API using the exact V41 layouts from
 * CRamViewDlg/CreateXmFileList (name headers store the first character
 * in byte 6); corrupt-chain cases verify pure reporting, atomic
 * rejection and the checksum repair.  ALPHA justification is verified
 * against the live ROM by keying ALPHA-mode text and reading it back.
 */
#include "app.h"
#include "platform.h"
#include "memory_edit.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
static void ok(bool cond, const char *what) {
  checks++;
  if (!cond) {
    printf("FAIL: %s\n", what);
    failures++;
  }
}
static void eq(long got, long want, const char *what) {
  checks++;
  if (got != want) {
    printf("FAIL: %s: got %ld, want %ld\n", what, got, want);
    failures++;
  }
}

/* build a 56-bit register from 7 bytes, byte 0 least significant */
static uint64_t bytes7(const uint8_t b[7]) {
  uint64_t v = 0;
  for (int i = 6; i >= 0; i--)
    v = (v << 8) | b[i];
  return v;
}
static uint8_t byte_of(uint64_t v, unsigned i) {
  return (uint8_t)((v >> (8 * i)) & 0xff);
}
/* V41 name header: first character in byte 6, last in byte 0 */
static uint64_t name_reg(const char *text) {
  uint8_t b[7] = {0};
  size_t n = strlen(text);
  for (size_t i = 0; i < n && i < 7; i++)
    b[6 - i] = (uint8_t)text[i];
  return bytes7(b);
}

static void test_registers(np_app *a) {
  unsigned max = 0;
  eq(np_mem_max_register(a, &max), NP_MEM_OK, "max register status");
  ok(max >= 0x10, "41CX has at least the status registers");

  bool exists = false;
  ok(np_mem_register_exists(a, 0x00d, &exists) == NP_MEM_OK,
     "existence probe status");

  uint64_t value = 0;
  eq(np_mem_read_register(a, 0x001, &value), NP_MEM_OK, "read register 1");
  uint64_t saved = value;

  eq(np_mem_write_register(a, 0x001, UINT64_C(0x00112233445566)),
     NP_MEM_OK, "write full 56-bit value");
  eq(np_mem_read_register(a, 0x001, &value), NP_MEM_OK, "read back");
  ok(value == UINT64_C(0x00112233445566), "56-bit round trip");

  eq(np_mem_write_register(a, 0x001, UINT64_C(0x0100000000000000)),
     NP_MEM_BAD_VALUE, "bit 56 rejected");
  eq(np_mem_read_register(a, 0x001, &value), NP_MEM_OK, "read after reject");
  ok(value == UINT64_C(0x00112233445566), "rejected write changed nothing");

  eq(np_mem_read_register(a, max + 5, &value), NP_MEM_BAD_INDEX,
     "read out of range");
  eq(np_mem_write_register(a, max + 5, 0), NP_MEM_BAD_INDEX,
     "write out of range");

  uint8_t bytes[7] = {0x01, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd};
  eq(np_mem_write_register(a, 0x001, bytes7(bytes)), NP_MEM_OK,
     "write byte pattern");
  eq(np_mem_read_register(a, 0x001, &value), NP_MEM_OK, "read pattern");
  eq(byte_of(value, 0), 0x01, "byte 0 is least significant");
  eq(byte_of(value, 6), 0xcd, "byte 6 is most significant");

  eq(np_mem_write_register(a, 0x001, saved), NP_MEM_OK, "restore register");
}

static void test_flags(np_app *a) {
  /* preserve the status RAM and the separate CPU "s" register */
  uint64_t ram14 = 0, s_cpu = 0;
  np_mem_read_register(a, 14, &ram14);
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int sreg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
  ok(sreg >= 0, "CPU status register present");
  if (sreg >= 0)
    sim_read_register(a->sim, cpu, sreg, 0, &s_cpu);

  for (unsigned f = 0; f < 56; f += 7) {
    bool set = false;
    eq(np_mem_flag_read(a, f, &set), NP_MEM_OK, "flag read");
    eq(np_mem_flag_write(a, f, !set), NP_MEM_OK, "flag write");
    bool now = set;
    eq(np_mem_flag_read(a, f, &now), NP_MEM_OK, "flag read back");
    eq((long)now, !set, "flag toggled");
    eq(np_mem_flag_write(a, f, set), NP_MEM_OK, "flag restore");
  }
  bool set;
  eq(np_mem_flag_read(a, 56, &set), NP_MEM_BAD_INDEX, "flag 56 rejected");
  eq(np_mem_flag_write(a, 99, true), NP_MEM_BAD_INDEX, "flag 99 rejected");

  /* flags live in status RAM register 14, bit 55-flag */
  eq(np_mem_flag_write(a, 0, true), NP_MEM_OK, "set flag 0");
  uint64_t ram = 0;
  eq(np_mem_read_register(a, 14, &ram), NP_MEM_OK, "read status RAM 14");
  eq((long)((ram >> 55) & 1), 1, "flag 0 is bit 55 of register 14");
  eq(np_mem_flag_write(a, 55, true), NP_MEM_OK, "set flag 55");
  eq(np_mem_read_register(a, 14, &ram), NP_MEM_OK, "re-read status RAM 14");
  eq((long)(ram & 1), 1, "flag 55 is bit 0 of register 14");
  eq(np_mem_flag_write(a, 0, false), NP_MEM_OK, "clear flag 0");
  eq(np_mem_flag_write(a, 55, false), NP_MEM_OK, "clear flag 55");

  /* the CPU "s" register is untouched throughout */
  uint64_t s_after = 0;
  if (sreg >= 0) {
    sim_read_register(a->sim, cpu, sreg, 0, &s_after);
    ok(s_after == s_cpu, "CPU s register unmodified");
  }
  np_mem_write_register(a, 14, ram14);
}

static void press(np_app *a, int key);

/* The writer must reproduce the live ROM's register image byte for
 * byte for the same text: ROM entry inserts at M byte 0 and shifts
 * toward P, so the string ends at M byte 0 (slot order P2..M0). */
static void test_alpha_matches_rom(np_app *a) {
  /* 24 characters: ROM alpha entry uppercases; the string spans all
   * four registers including every P field slot */
  const char *text = "THEQUICKBROWNFOXJUMPSLAZ"; /* exactly 24 */
  eq(np_mem_alpha_write(a, ""), NP_MEM_OK, "alpha cleared for ROM entry");
  const int alpha_key = 0x1000 + 5; /* native F5 = ALPHA on the 41 KML */
  press(a, alpha_key);
  for (const char *p = text; *p; p++)
    press(a, *p);
  press(a, alpha_key);
  for (int i = 0; i < 10; i++)
    np_tick(a, 0.05);

  uint64_t rom[4];
  for (unsigned r = 5; r <= 8; r++)
    eq(np_mem_read_register(a, r, &rom[r - 5]), NP_MEM_OK,
       "ROM entry register read");

  eq(np_mem_alpha_write(a, text), NP_MEM_OK, "writer sets same text");
  for (unsigned r = 5; r <= 8; r++) {
    uint64_t v = 0;
    np_mem_read_register(a, r, &v);
    ok(v == rom[r - 5],
       "writer register image matches ROM entry (full 64-bit)");
  }
  char text_out[NP_MEM_ALPHA_CAPACITY + 1];
  eq(np_mem_alpha_read(a, text_out), NP_MEM_OK, "alpha read after writer");
  ok(strcmp(text_out, text) == 0, "writer text reads back in order");
  /* Re-entry behavior is microcode state: the CPU's alpha entry
   * pointer (outside M..P) decides whether plain typing replaces or is
   * gated, and raw register writes deliberately do not manage it.  The
   * API contract verified above is the register image: writer == ROM
   * byte-for-byte, reader == ROM order.  Final interop check: the
   * writer rewrites over ROM-entered content and reads back. */
  eq(np_mem_alpha_write(a, text), NP_MEM_OK, "writer rewrites after ROM");
  eq(np_mem_alpha_read(a, text_out), NP_MEM_OK, "read after rewrite");
  ok(strcmp(text_out, text) == 0, "writer/ROM interop round trip");
  eq(np_mem_alpha_write(a, ""), NP_MEM_OK, "alpha cleared after ROM test");
}

static void test_alpha_layout(np_app *a) {
  char text[NP_MEM_ALPHA_CAPACITY + 1];
  eq(np_mem_alpha_write(a, ""), NP_MEM_OK, "alpha cleared");

  eq(np_mem_alpha_write(a, "AB"), NP_MEM_OK, "alpha write AB");
  eq(np_mem_alpha_read(a, text), NP_MEM_OK, "alpha read back");
  ok(strcmp(text, "AB") == 0, "alpha round trip AB (zeros skipped)");

  /* ROM layout: short text ends at M byte 0 (insert point) */
  uint64_t m = 0;
  eq(np_mem_read_register(a, 5, &m), NP_MEM_OK, "read M register");
  eq(byte_of(m, 1), 'A', "M byte 1 holds first character");
  eq(byte_of(m, 0), 'B', "M byte 0 holds last character");

  /* P register (8): only bytes 2..0 belong to ALPHA; 6..3 preserved */
  uint64_t p_saved = 0;
  eq(np_mem_read_register(a, 8, &p_saved), NP_MEM_OK, "read P register");
  uint64_t p_pattern = (p_saved & ~((uint64_t)0xffff << 32)) |
                       ((uint64_t)0x1234 << 32) | ((uint64_t)0x56 << 40);
  eq(np_mem_write_register(a, 8, p_pattern), NP_MEM_OK, "tag P bytes 6..3");
  eq(np_mem_alpha_write(a, "XY"), NP_MEM_OK, "alpha write over tag");
  uint64_t p = 0;
  eq(np_mem_read_register(a, 8, &p), NP_MEM_OK, "re-read P register");
  ok((p >> 24) == (p_pattern >> 24),
     "P bytes 6..3 preserved by alpha edit");
  /* short text never reaches P: it ends at M bytes 1..0 */
  uint64_t m2 = 0;
  eq(np_mem_read_register(a, 5, &m2), NP_MEM_OK, "re-read M register");
  eq(byte_of(m2, 1), 'X', "M byte 1 holds the first character");
  eq(byte_of(m2, 0), 'Y', "M byte 0 holds the second character");
  eq(np_mem_write_register(a, 8, p_saved), NP_MEM_OK, "restore P register");

  char full[NP_MEM_ALPHA_CAPACITY + 1];
  for (unsigned i = 0; i < NP_MEM_ALPHA_CAPACITY; i++)
    full[i] = (char)('A' + i % 26);
  full[NP_MEM_ALPHA_CAPACITY] = '\0';
  eq(np_mem_alpha_write(a, full), NP_MEM_OK, "alpha full capacity (24)");
  eq(np_mem_alpha_read(a, text), NP_MEM_OK, "alpha read full");
  ok(strcmp(text, full) == 0, "alpha 24-character round trip");
  uint64_t p24 = 0;
  eq(np_mem_read_register(a, 8, &p24), NP_MEM_OK, "read P after 24 chars");
  eq(byte_of(p24, 2), 'A', "P byte 2 holds first character");
  eq(byte_of(p24, 1), 'B', "P byte 1 holds second character");
  eq(byte_of(p24, 0), 'C', "P byte 0 holds third character");
  uint64_t m24 = 0;
  eq(np_mem_read_register(a, 5, &m24), NP_MEM_OK, "read M after 24 chars");
  eq(byte_of(m24, 0), 'X', "M byte 0 holds the last character");

  /* staged atomicity: overlong text leaves every register untouched */
  uint64_t before[4];
  for (unsigned r = 5; r <= 8; r++)
    np_mem_read_register(a, r, &before[r - 5]);
  char too_long[NP_MEM_ALPHA_CAPACITY + 2];
  memset(too_long, 'X', sizeof too_long);
  too_long[NP_MEM_ALPHA_CAPACITY + 1] = '\0';
  eq(np_mem_alpha_write(a, too_long), NP_MEM_BAD_VALUE,
     "overlong alpha rejected");
  for (unsigned r = 5; r <= 8; r++) {
    uint64_t after = 0;
    np_mem_read_register(a, r, &after);
    ok(after == before[r - 5], "alpha registers unchanged (64-bit)");
  }
  eq(np_mem_alpha_write(a, ""), NP_MEM_OK, "alpha cleared again");
}

/* ALPHA justification verified against the live ROM: key text in
 * ALPHA mode (F5 on the 41 KML) and read it back through the API.
 * Entry appends right-justified, so the first typed character ends up
 * at the lowest byte (M byte 0) - exactly what a correct reader must
 * reconstruct. */
static void press(np_app *a, int key) {
  np_key(a, key, true);
  for (int i = 0; i < 6; i++)
    np_tick(a, 0.03);
  np_key(a, key, false);
  for (int i = 0; i < 6; i++)
    np_tick(a, 0.03);
}

static void test_alpha_live_rom(np_app *a) {
  eq(np_mem_alpha_write(a, ""), NP_MEM_OK, "alpha cleared for ROM entry");
  const int alpha_key = 0x1000 + 5; /* native F5 = ALPHA on the 41 KML */
  press(a, alpha_key);
  press(a, 'o'); /* gold-shift H would be needed for letters; use 'o' */
  press(a, 'k');
  press(a, alpha_key);
  for (int i = 0; i < 10; i++)
    np_tick(a, 0.05);

  char text[NP_MEM_ALPHA_CAPACITY + 1];
  eq(np_mem_alpha_read(a, text), NP_MEM_OK, "alpha read after ROM entry");
  ok(strcmp(text, "OK") == 0,
     "live-ROM ALPHA entry reads back in order");
  /* verified ROM positions: fresh entry of two chars lands at
   * M bytes 1..0, exactly where the writer places them */
  uint64_t m = 0;
  eq(np_mem_read_register(a, 5, &m), NP_MEM_OK, "read M after entry");
  eq(byte_of(m, 1), 'O', "M byte 1 holds the first typed character");
  eq(byte_of(m, 0), 'K', "M byte 0 holds the second typed character");
  eq(np_mem_alpha_write(a, ""), NP_MEM_OK, "alpha cleared after ROM entry");
}

static void build_chain(np_app *a) {
  uint8_t info[7] = {0};
  info[0] = 0x02;   /* length: 2 registers */
  info[1] = 0x70;   /* 7+1 = 8 program bytes */
  info[6] = 0x10;   /* type 1 = program */
  uint8_t data[7] = {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17};
  unsigned sum = 0x11 + 0x12 + 0x13 + 0x14 + 0x15 + 0x16 + 0x17; /* 0x8c */
  uint8_t chk[7] = {0};
  chk[6] = (uint8_t)sum; /* checksum byte: most significant of its reg */

  uint8_t info2[7] = {0};
  info2[0] = 0x03; /* length: 3 registers */
  info2[6] = 0x30; /* type 3 = ASCII */

  uint8_t partition[7] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

  ok(np_mem_write_register(a, 0x0bf, name_reg("PROGONE")) == NP_MEM_OK,
     "name header 1");
  ok(np_mem_write_register(a, 0x0be, bytes7(info)) == NP_MEM_OK,
     "info header 1");
  ok(np_mem_write_register(a, 0x0bd, bytes7(data)) == NP_MEM_OK,
     "program data");
  ok(np_mem_write_register(a, 0x0bc, bytes7(chk)) == NP_MEM_OK,
     "program checksum register");
  ok(np_mem_write_register(a, 0x0bb, name_reg("ASCII1 ")) == NP_MEM_OK,
     "name header 2");
  ok(np_mem_write_register(a, 0x0ba, bytes7(info2)) == NP_MEM_OK,
     "info header 2");
  for (int r = 0x0b9; r >= 0x0b7; r--)
    ok(np_mem_write_register(a, (unsigned)r, 0) == NP_MEM_OK,
       "ascii data");
  ok(np_mem_write_register(a, 0x0b6, bytes7(partition)) == NP_MEM_OK,
     "partition end");
}

static void snapshot(np_app *a, uint64_t *regs, unsigned lo, unsigned hi) {
  for (unsigned r = lo; r <= hi; r++)
    if (np_mem_read_register(a, r, &regs[r - lo]) != NP_MEM_OK)
      regs[r - lo] = UINT64_MAX;
}

static void test_xm(np_app *a) {
  bool xm = false;
  np_mem_register_exists(a, 0x0bf, &xm);
  if (!xm) {
    printf("note: model has no X-Functions registers; XM tests skipped\n");
    return;
  }

  build_chain(a);

  np_mem_xm_file files[4];
  unsigned count = 0;
  np_mem_status st = np_mem_xm_report(a, files, 4, &count);
  eq(st, NP_MEM_OK, "xm report status");
  eq((long)count, 2, "two files reported");

  eq((long)files[0].register_address, 0x0bf, "file 1 name address");
  ok(strcmp(files[0].name, "PROGONE") == 0, "file 1 name in V41 order");
  eq(files[0].type, 1, "file 1 is a program");
  eq((long)files[0].length, 2, "file 1 length");
  eq((long)files[0].data_bytes, 8, "file 1 byte count");
  eq((long)files[0].stored_checksum, 0x8c, "file 1 stored checksum");
  eq((long)files[0].computed_checksum, 0x8c, "file 1 computed checksum");
  ok(files[0].checksum_ok, "file 1 checksum ok");
  eq((long)files[0].checksum_register, 0x0bc, "file 1 checksum register");
  eq((long)files[0].checksum_byte, 6, "file 1 checksum byte");

  eq((long)files[1].register_address, 0x0bb, "file 2 name address");
  ok(strcmp(files[1].name, "ASCII1") == 0, "file 2 name trimmed");
  eq(files[1].type, 3, "file 2 is ASCII");
  eq((long)files[1].length, 3, "file 2 length");
  ok(!files[1].is_program, "file 2 carries no checksum");

  /* reports are pure: identical memory before and after */
  uint64_t before[0x50], after[0x50];
  snapshot(a, before, 0x070, 0x0bf);
  np_mem_xm_report(a, files, 4, &count);
  snapshot(a, after, 0x070, 0x0bf);
  ok(memcmp(before, after, sizeof before) == 0, "report does not mutate");

  /* corrupt the stored checksum: report flags it, still mutates nothing */
  uint64_t chk = 0;
  np_mem_read_register(a, 0x0bc, &chk);
  uint64_t broken = (chk & ~((uint64_t)0xff << 48));
  eq(np_mem_write_register(a, 0x0bc, broken), NP_MEM_OK, "corrupt checksum");
  uint64_t broken_snapshot[0x50];
  snapshot(a, broken_snapshot, 0x070, 0x0bf);
  st = np_mem_xm_report(a, files, 4, &count);
  eq(st, NP_MEM_OK, "report still walks a bad checksum");
  eq((long)count, 2, "both files still reported");
  ok(!files[0].checksum_ok, "corruption detected");
  eq((long)files[0].computed_checksum, 0x8c, "computed value survives");
  snapshot(a, after, 0x070, 0x0bf);
  ok(memcmp(broken_snapshot, after, sizeof broken_snapshot) == 0,
     "report of corruption does not mutate");

  /* explicit repair rewrites exactly the checksum byte */
  eq(np_mem_xm_repair_checksum(a, 0x0bf), NP_MEM_OK, "repair file 1");
  np_mem_read_register(a, 0x0bc, &chk);
  eq(byte_of(chk, 6), 0x8c, "checksum byte repaired");
  uint64_t repaired[0x50];
  snapshot(a, repaired, 0x070, 0x0bf);
  ok(memcmp(before, repaired, sizeof before) == 0,
     "repair touched only the checksum byte");
  st = np_mem_xm_report(a, files, 4, &count);
  eq(st, NP_MEM_OK, "report after repair");
  ok(files[0].checksum_ok, "checksum verified after repair");

  eq(np_mem_xm_repair_checksum(a, 0x077), NP_MEM_BAD_INDEX,
     "repair of unknown header rejected");
  eq(np_mem_xm_repair_checksum(a, 0x0bb), NP_MEM_BAD_STATE,
     "non-program file has no checksum");
  snapshot(a, after, 0x070, 0x0bf);
  ok(memcmp(before, after, sizeof before) == 0,
     "failed repairs changed nothing");

  /* truncated chain: program claiming more bytes than registers below */
  uint64_t info = 0;
  np_mem_read_register(a, 0x0be, &info);
  uint64_t runaway = (info & ~((uint64_t)0xff << 16)) |
                     ((uint64_t)0x7f << 16); /* 0x7f7+1 = 2040 bytes */
  eq(np_mem_write_register(a, 0x0be, runaway), NP_MEM_OK, "extend program");
  st = np_mem_xm_report(a, files, 4, &count);
  eq(st, NP_MEM_BAD_STATE, "chain walking off installed RAM reported");
  eq(np_mem_xm_repair_checksum(a, 0x0bf), NP_MEM_BAD_STATE,
     "repair refused on broken chain");
  eq(np_mem_write_register(a, 0x0be, info), NP_MEM_OK, "restore info");

  /* list-capacity behavior is explicit */
  st = np_mem_xm_report(a, files, 1, &count);
  eq(st, NP_MEM_NO_ROOM, "more files than capacity reported");
  eq((long)count, 2, "count reports the total number of files");
  ok(strcmp(files[0].name, "PROGONE") == 0, "first file still filled in");

  /* uncommitted (empty) area reads as no files */
  for (unsigned r = 0x0b6; r <= 0x0bf; r++)
    np_mem_write_register(a, r, 0);
  st = np_mem_xm_report(a, files, 4, &count);
  eq(st, NP_MEM_OK, "empty XM reports ok");
  eq((long)count, 0, "empty XM has no files");
}

static void test_report(np_app *a) {
  build_chain(a);
  np_mem_flag_write(a, 28, true);
  np_mem_flag_write(a, 55, true);
  eq(np_mem_alpha_write(a, "REPORT"), NP_MEM_OK, "alpha for report");

  char out[65536];
  eq(np_mem_report(a, out, sizeof out), NP_MEM_OK, "report status");
  ok(strstr(out, "Flags set:") != NULL, "report lists flags");
  ok(strstr(out, " 28") != NULL, "report includes flag 28");
  ok(strstr(out, "ALPHA: \"REPORT\"") != NULL, "report includes alpha");
  ok(strstr(out, "PROGONE") != NULL, "report includes XM name");
  ok(strstr(out, "checksum 8c=8c ok") != NULL, "report includes checksum");
  ok(strstr(out, "ASCII1") != NULL, "report lists second file");

  /* corrupt and verify the mismatch surfaces, without mutation */
  uint64_t before[0x50], after[0x50];
  snapshot(a, before, 0x070, 0x0bf);
  uint64_t chk = 0;
  np_mem_read_register(a, 0x0bc, &chk);
  np_mem_write_register(a, 0x0bc, chk & ~((uint64_t)0xff << 48));
  snapshot(a, before, 0x070, 0x0bf);
  eq(np_mem_report(a, out, sizeof out), NP_MEM_OK, "corrupt report status");
  ok(strstr(out, "MISMATCH") != NULL, "report flags checksum mismatch");
  snapshot(a, after, 0x070, 0x0bf);
  ok(memcmp(before, after, sizeof before) == 0, "report never mutates");

  /* tiny buffer: explicit NO_ROOM, still terminated */
  char tiny[16];
  eq(np_mem_report(a, tiny, sizeof tiny), NP_MEM_NO_ROOM, "small buffer");
  ok(tiny[sizeof tiny - 1] == '\0', "truncated output terminated");

  np_mem_alpha_write(a, "");
  np_mem_flag_write(a, 28, false);
  np_mem_flag_write(a, 55, false);
  for (unsigned r = 0x0b6; r <= 0x0bf; r++)
    np_mem_write_register(a, r, 0);
}

/* Synthetic chain headers use the documented V41 on-RAM format; the
 * payload checks below use independently computed physical addresses. */
static uint64_t link_reg(unsigned id, unsigned next) {
  return (uint64_t)(id & 0xfff) | ((uint64_t)(next & 0xfff) << 12);
}
static uint64_t info_reg(unsigned type, unsigned regs, unsigned program_bytes) {
  return ((uint64_t)type << 52) | (regs & 0xfff) |
         ((uint64_t)(program_bytes ? program_bytes - 1 : 0) << 12);
}
static void write_reg(np_app *a, unsigned address, uint64_t value) {
  eq(np_mem_write_register(a, address, value), NP_MEM_OK, "write XM fixture");
}
static void clear_xm(np_app *a) {
  for (unsigned r = 0x40; r <= 0xbf; r++) write_reg(a, r, 0);
  for (unsigned r = 0x201; r <= 0x2ef; r++) write_reg(a, r, 0);
  for (unsigned r = 0x301; r <= 0x3ef; r++) write_reg(a, r, 0);
  write_reg(a, 0x40, link_reg(0x111, 0x222));
  write_reg(a, 0x201, link_reg(0x222, 0x333));
  write_reg(a, 0x301, link_reg(0x333, 0xfff));
}
static void test_xm_boundaries(np_app *a) {
  bool exists;
  np_mem_register_exists(a, 0x201, &exists);
  if (!exists) ok(sim_create_ram(a->sim, 0x201, 239), "install XM1 test RAM");
  np_mem_register_exists(a, 0x301, &exists);
  if (!exists) ok(sim_create_ram(a->sim, 0x301, 239), "install XM2 test RAM");
  clear_xm(a);
  for (unsigned i = 0; i < 20; i++) {
    char name[8];snprintf(name, sizeof name, "P%06u", i);
    unsigned at = 0xbf - 3 * i;
    write_reg(a, at, name_reg(name));
    write_reg(a, at - 1, info_reg(1, 1, 2));
    write_reg(a, at - 2, UINT64_C(0x25000000000000));
  }
  write_reg(a, 0xbf - 60, UINT64_C(0xffffffffffffff));
  np_mem_xm_file files[20]; unsigned count = 0;
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_OK, "exact capacity succeeds");
  eq(count, 20, "twenty programs reported");
  eq(np_mem_xm_report(a, NULL, 0, &count), NP_MEM_OK, "sizing without output");
  eq(count, 20, "sizing returns full count");
  struct { np_mem_xm_file files[16]; unsigned char guard[32]; } bounded;
  memset(&bounded, 0xa5, sizeof bounded);
  eq(np_mem_xm_report(a, bounded.files, 16, &count), NP_MEM_NO_ROOM,
     "sixteen slots report overflow");
  for (unsigned i = 0; i < sizeof bounded.guard; i++)
    eq(bounded.guard[i], 0xa5, "XM report respects array bound");
  uint64_t before[1024], after[1024];
  snapshot(a, before, 0, 1023);
  char report[65536];
  eq(np_mem_report(a, report, sizeof report), NP_MEM_OK, "large formatted catalog");
  ok(strstr(report, "P000019") != NULL, "formatted report includes twentieth file");
  snapshot(a, after, 0, 1023);
  ok(!memcmp(before, after, sizeof before), "large catalog report never mutates");
  const unsigned last = 0xbf - 19 * 3;
  eq(np_mem_xm_repair_checksum(a, last), NP_MEM_OK, "repair twentieth file");
  snapshot(a, after, 0, 1023);
  before[last - 2] |= UINT64_C(0x25) << 40;
  ok(!memcmp(before, after, sizeof before), "late repair changes only checksum byte");
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_OK, "read repaired catalog");
  ok(files[19].checksum_ok, "twentieth file checksum is now correct");

  clear_xm(a);
  write_reg(a, 0xbf, name_reg("FILLER"));
  write_reg(a, 0xbe, info_reg(3, 122, 0));
  write_reg(a, 0x43, name_reg("CROSS"));
  write_reg(a, 0x42, info_reg(1, 2, 8));
  write_reg(a, 0x41, UINT64_C(0x01020304050607));
  write_reg(a, 0x2ef, UINT64_C(0x00000012345678));
  write_reg(a, 0x2ee, UINT64_C(0xffffffffffffff));
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_OK, "program crosses XM block");
  eq(count, 2, "crossing program counted");
  eq(files[1].checksum_register, 0x2ef, "checksum follows linked block");
  eq(files[1].computed_checksum, 28, "cross-block checksum independently summed");
  snapshot(a, before, 0, 1023);
  eq(np_mem_xm_repair_checksum(a, 0x43), NP_MEM_OK, "repair cross-block checksum");
  snapshot(a, after, 0, 1023);
  before[0x2ef] |= UINT64_C(28) << 48;
  ok(!memcmp(before, after, sizeof before), "cross-block repair preserves links and payload");

  clear_xm(a);
  write_reg(a, 0xbf, name_reg("FILLER"));
  write_reg(a, 0xbe, info_reg(2, 124, 0));
  write_reg(a, 0x41, name_reg("HEAD"));
  write_reg(a, 0x2ef, info_reg(1, 1, 2));
  write_reg(a, 0x2ee, UINT64_C(0x12120000000000));
  write_reg(a, 0x2ed, UINT64_C(0xffffffffffffff));
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_OK, "file header crosses XM block");
  ok(files[1].checksum_ok, "cross-boundary header locates correct payload");

  /* A corrupt later link must prevent even an otherwise valid early repair. */
  clear_xm(a);
  write_reg(a, 0xbf, name_reg("FIRST"));
  write_reg(a, 0xbe, info_reg(1, 1, 2));
  write_reg(a, 0xbd, UINT64_C(0x12000000000000));
  write_reg(a, 0xbc, name_reg("RUNAWAY"));
  write_reg(a, 0xbb, info_reg(3, 4095, 0));
  write_reg(a, 0x301, link_reg(0x333, 0x222)); /* XM2 -> XM1 cycle */
  snapshot(a, before, 0, 1023);
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_BAD_STATE, "cyclic links rejected");
  eq(np_mem_xm_repair_checksum(a, 0xbf), NP_MEM_BAD_STATE, "repair rejects corrupt later chain");
  snapshot(a, after, 0, 1023);
  ok(!memcmp(before, after, sizeof before), "failed cycle repair changes nothing");
  write_reg(a, 0x301, link_reg(0x333, 0xfff));
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_BAD_STATE, "oversized file rejected without cycle");
  write_reg(a, 0x201, link_reg(0x222, 0x333));
  write_reg(a, 0x301, link_reg(0x222, 0xfff));
  eq(np_mem_xm_report(a, files, 20, &count), NP_MEM_BAD_STATE, "ambiguous block IDs rejected");
  clear_xm(a);
}

static char *blocks(np_app *a, bool hidden) {
  size_t n = np_mem_blocks(a, hidden, NULL, 0);
  char *s = malloc(n + 1);
  ok(s != NULL, "block report allocation");
  if (s) eq(np_mem_blocks(a, hidden, s, n + 1), n, "block required size stable");
  return s;
}
static void test_blocks(np_app *a) {
  uint64_t before[1024] = {0}, after;
  bool exists[1024];
  for (unsigned i = 0; i < 1024; i++) exists[i] = sim_read_ram(a->sim, i, &before[i]);
  char *s = blocks(a, false);
  if (!s) return;
  ok(strstr(s, "[Status 000..00F]") != NULL, "ROM status block");
  ok(strstr(s, "Unknown main-memory") == NULL, "real ROM curtains valid");
  unsigned data = (unsigned)((before[13] >> 12) & 0xfff);
  unsigned end = (unsigned)(before[13] & 0xfff);
  char expected[64];
  snprintf(expected, sizeof expected, "[PRGM %03X..%03X]", end, data - 1);
  ok(strstr(s, expected) != NULL, "ROM END/data delimit PRGM");
  unsigned char guard[40];
  memset(guard, 0xa5, sizeof guard);
  size_t n = strlen(s);
  eq(np_mem_blocks(a, false, (char *)guard + 1, 32), n, "short block sizing");
  ok(!memcmp(guard + 1, s, 31) && guard[32] == 0 && guard[33] == 0xa5 && guard[0] == 0xa5,
     "short block terminated prefix and canaries");
  memset(guard, 0xa5, sizeof guard);
  eq(np_mem_blocks(a, false, (char *)guard + 1, 1), n, "one byte block sizing");
  ok(guard[0] == 0xa5 && guard[1] == 0 && guard[2] == 0xa5, "one byte block canaries");
  eq(np_mem_blocks(a, false, (char *)guard, 0), n, "zero byte block sizing");
  ok(guard[0] == 0xa5, "zero byte block untouched");
  free(s);
  s = blocks(a, true);
  ok(s && strstr(s, "000:") && strstr(s, "zero registers hidden"), "hidden zeros retain status");
  free(s);
  for (unsigned i = 0; i < 1024; i++)
    if (exists[i]) ok(sim_read_ram(a->sim, i, &after) && after == before[i], "block report is read only");

  /* Import an actual executable RAW program, then derive its new bounds from
     the ROM's status register rather than a fabricated memory layout. */
  static const unsigned char raw[] = {0xc0,0,0xf7,0,'N','P','T','E','S','T',0x12,0x83,0x13,0x40,0xc0,0,0x0d};
  FILE *f = fopen("memory-block-test.raw", "wb");
  ok(f != NULL, "write RAW boundary fixture");
  if (f) {
    bool wrote = fwrite(raw, 1, sizeof raw, f) == sizeof raw;
    fclose(f);
    ok(wrote && np_hp41_import_raw(a, "memory-block-test.raw"), "import real RAW for block bounds");
    remove("memory-block-test.raw");
    uint64_t c = 0; sim_read_ram(a->sim, 13, &c);
    data = (unsigned)((c >> 12) & 0xfff); end = (unsigned)(c & 0xfff);
    snprintf(expected, sizeof expected, "[PRGM %03X..%03X]", end, data - 1);
    s = blocks(a, false);
    ok(s && strstr(s, expected), "imported program curtain boundaries");
    free(s);
  }
  /* Controlled buffer chain using installed RAM, with the same header layout
     as V41: F0 key assignment, then TIME's two-register buffer. */
  np_mem_write_register(a, 13, (UINT64_C(0xc8) << 12) | 0xc6);
  for (unsigned i = 0xc0; i < 0xc8; i++) np_mem_write_register(a, i, 0);
  np_mem_write_register(a, 0xc0, UINT64_C(0xf0) << 48);
  np_mem_write_register(a, 0xc1, (UINT64_C(0x0a) << 48) | (UINT64_C(2) << 40));
  s = blocks(a, false);
  ok(s && strstr(s, "[Buffer 0C0..0C2]") && strstr(s, "[Free Registers 0C3..0C5]") &&
     strstr(s, "[PRGM 0C6..0C7]") && strstr(s, "TIME; 2 regs") && strstr(s, "Key assignment"),
     "bounded key assignment and TIME buffer labels");
  free(s);
  np_mem_write_register(a, 0xc1, (UINT64_C(0x0a) << 48) | (UINT64_C(255) << 40));
  s = blocks(a, false);
  ok(s && strstr(s, "[Unknown 0C0..0C5]") && strstr(s, "invalid buffer length"), "oversized buffer is unknown");
  free(s);
  np_mem_write_register(a, 0xc1, UINT64_C(0x0a) << 48);
  s = blocks(a, false);
  ok(s && strstr(s, "invalid buffer length"), "zero-length buffer is unknown");
  free(s);
  np_mem_write_register(a, 13, UINT64_C(0xfff000));
  s = blocks(a, false);
  ok(s && strstr(s, "Unknown main-memory layout") && !strstr(s, "[PRGM"), "corrupt curtains are unknown");
  free(s);
  for (unsigned i = 0; i < 1024; i++) if (exists[i]) np_mem_write_register(a, i, before[i]);
}

static void test_unsupported(np_app *a) {
  char notice[128];
  np_mem_blocks(a, false, notice, sizeof notice);
  ok(strstr(notice, "apply to HP-41") != NULL, "unsupported block notice");
  uint64_t v;
  bool b;
  char text[NP_MEM_ALPHA_CAPACITY + 1];
  eq(np_mem_flag_read(a, 0, &b), NP_MEM_UNSUPPORTED, "flags unsupported");
  eq(np_mem_flag_write(a, 0, true), NP_MEM_UNSUPPORTED,
     "flag write unsupported");
  eq(np_mem_alpha_read(a, text), NP_MEM_UNSUPPORTED,
     "alpha read unsupported");
  eq(np_mem_alpha_write(a, "X"), NP_MEM_UNSUPPORTED,
     "alpha write unsupported");
  np_mem_xm_file files[2];
  unsigned count = 0;
  eq(np_mem_xm_report(a, files, 2, &count), NP_MEM_UNSUPPORTED,
     "xm report unsupported");
  eq(np_mem_xm_repair_checksum(a, 0x0bf), NP_MEM_UNSUPPORTED,
     "xm repair unsupported");
  char out[256];
  memset(out, 0xa5, sizeof out);
  eq(np_mem_report(a, out, sizeof out), NP_MEM_UNSUPPORTED,
     "formatted report unsupported");
  ok(out[0] == 0, "unsupported report initializes output");
  ok(strcmp(np_mem_status_text(NP_MEM_UNSUPPORTED),
            "not supported by this calculator") == 0,
     "status text is actionable");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s 41cx.kml other.kml...\n", argv[0]);
    return 2;
  }
  for (int i = 1; i < argc; i++) {
    np_app *a = np_open(argv[i]);
    if (!a) {
      printf("FAIL: cannot open %s\n", argv[i]);
      return 1;
    }
    /* settle after open like the other model tests */
    for (int t = 0; t < 20; t++)
      np_tick(a, 0.05);
    const char *model = strrchr(argv[i], '/');
    model = model ? model + 1 : argv[i];
    bool coconut =
        calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT;
    long before = failures;

    if (coconut) test_blocks(a);
    test_registers(a);
    if (coconut) {
      test_flags(a);
      test_alpha_matches_rom(a);
      test_alpha_layout(a);
      test_alpha_live_rom(a);
      test_xm(a);
      test_report(a);
      test_xm_boundaries(a);
      char *regions = blocks(a, false);
      ok(regions && strstr(regions, "[X-Functions 040..0BF]") &&
         strstr(regions, "[X-Memory 1 201..2EF]") &&
         strstr(regions, "[X-Memory 2 301..3EF]"), "fixed extended memory ranges");
      free(regions);
    } else
      test_unsupported(a);

    printf("%s (%s): %s\n", model, coconut ? "coconut" : "other",
           failures == before ? "PASS" : "FAIL");
    np_close(a);
  }
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
