/* SPDX-License-Identifier: GPL-2.0-or-later */
/* V41 parity: Module Info reports are UTF-8 with V41 R9O's Unicode
   character sets (MODFile.c LCDtoASCII for MCODE FAT names, wc82143A for
   USER CODE labels; R9N "Unicode character set in MCODE and USER CODE FAT
   names"), MOD header strings converted from Latin-1, and page-view names
   padded by characters, not bytes. Synthetic one-page MOD2 fixture. */
#include "app.h"
#include "mod1_file.h"
#include "module_info.h"
#include "trace.h"
#include "breakpoint.h"
#include "debug_record.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static np_app *a;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "module utf8 test line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static int write_mod(const char *path, const unsigned *rom) {
  FILE *f = fopen(path, "wb");
  if (!f) return 0;
  unsigned char header[MOD1_HEADER_SIZE] = {0};
  memcpy(header, "MOD2", 4);
  memcpy(header + offsetof(mod1_file_header_t, Title), "Caf\xe9 Pac \xa9", 10); /* Latin-1 */
  header[offsetof(mod1_file_header_t, NumPages)] = 1;
  fwrite(header, 1, sizeof header, f);
  unsigned char meta[36] = {0};
  memcpy(meta, "UNICODE", 7);
  memcpy(meta + 20, "UC1", 3);
  meta[29] = 0x1f; /* any page */
  meta[31] = 1;    /* bank 1 */
  fwrite(meta, 1, sizeof meta, f);
  for (int i = 0; i < 0x1000; i++) { fputc((rom[i] & 0x3ff) >> 8, f); fputc(rom[i] & 0xff, f); }
  unsigned char custom[32] = {0};
  fwrite(custom, 1, sizeof custom, f);
  fclose(f);
  return 1;
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  a = np_open(argv[1]);
  CHECK(a);
  unsigned rom[0x1000] = {0};
  rom[0] = 5; rom[1] = 2;                 /* XROM 5, two functions */
  rom[2] = 0x001; rom[3] = 0x00;          /* fn 0: MCODE at 0x100 */
  rom[4] = 0x201; rom[5] = 0x40;          /* fn 1: USER CODE at 0x140 */
  rom[6] = rom[7] = 0;                    /* FAT terminator */
  /* MCODE name, last character first below the entry; FAT tyte bit 6 selects
     the second LCD half (Σ 0x4E, µ 0x4C), bit 7 ends the name. */
  static const unsigned name[] = {0x4E, 0x01, 0x4C, 0x1E, 0x02, 0x03, 0x04, 0x05 | 0x80};
  for (unsigned i = 0; i < 8; i++) rom[0x100 - 1 - i] = name[i];   /* "ΣAµ↑BCDE" */
  rom[0x100] = 0x3e0;                     /* programmable entry word */
  /* USER CODE global label: C0 00 F4, keycode, then 82143A bytes x̄ ≠ Σ. */
  static const unsigned label[] = {0xC0, 0x00, 0xF4, 0x00, 0x02, 0x1D, 0x7E};
  for (unsigned i = 0; i < 7; i++) rom[0x140 + i] = label[i];
  CHECK(write_mod("module-utf8.mod", rom));
  FILE *image=fopen("module-utf8.mod","rb");
  char digest[65];
  CHECK(image && mod1_image_digest(image,digest));
  fclose(image);
  FILE *side=fopen("module-utf8.mod.sym","w");
  CHECK(side);
  fprintf(side,"%s\n0 1 120 Private\n0 1 121 Face\n",digest);
  fclose(side);
  CHECK(np_module_load(a, "module-utf8.mod"));
  size_t need = np_module_report(a, NULL, 0);
  char *report = malloc(need + 1);
  CHECK(report && np_module_report(a, report, need + 1) == need);
  char *page = strstr(report, "module: Caf\xc3\xa9 Pac \xc2\xa9");   /* header Latin-1 -> UTF-8 */
  CHECK(page);
  fputs(page, stderr);
  CHECK(strstr(page, "ROM: UNICODE  ID: UC1"));
  CHECK(strstr(page, " 05,00 8100 \xce\xa3" "A\xc2\xb5\xe2\x86\x91" "BCDE 4K MCODE"));      /* ΣAµ↑BCDE */
  CHECK(strstr(page, " 05,01 8140 x\xcc\x84\xe2\x89\xa0\xce\xa3"));                     /* x̄≠Σ */
  need = np_module_pages(a, NULL, 0);
  char *pages = malloc(need + 1);
  CHECK(pages && np_module_pages(a, pages, need + 1) == need);
  fputs(pages, stderr);
  /* 8-character name padded to 11 characters (3 spaces), not 11 bytes. */
  CHECK(strstr(pages, "08: \xce\xa3" "A\xc2\xb5\xe2\x86\x91" "BCDE    [ Caf\xc3\xa9 Pac \xc2\xa9]"));
  /* Both modules export the same label. A second bank at the same address
     exports B. Removing the first owner must leave the second one intact. */
  char symbol[64], duplicate[64];
  CHECK(np_module_symbol(a, 0, 0x8100, symbol, sizeof symbol));
  CHECK(!strcmp(symbol, "ΣAµ↑BCDE"));
  CHECK(!np_module_symbol(a, 0, 0x8140, duplicate, sizeof duplicate));
  int bank; addr_t addr;
  CHECK(np_breakpoint_parse(a,"@Face",&bank,&addr) && bank==0 && addr==0x8121);
  CHECK(np_breakpoint_parse(a,"Private",&bank,&addr) && bank==0 && addr==0x8120);
  CHECK(np_breakpoint_parse(a,"@ΣAµ↑BCDE",&bank,&addr) && bank==0 && addr==0x8100);
  CHECK(!np_breakpoint_parse(a,"2#@Private",&bank,&addr));
  CHECK(write_mod("module-symbol-copy.mod", rom));
  side=fopen("module-symbol-copy.mod.sym","w");
  CHECK(side);
  fprintf(side,"%s\n0 1 120 Private\n",digest);
  fclose(side);
  CHECK(sim_install_module(a->sim, "module-symbol-copy.mod", 2, true));
  CHECK(np_module_symbol(a, 0, 0xa100, duplicate, sizeof duplicate) && !strcmp(symbol, duplicate));
  CHECK(!np_breakpoint_parse(a,"@ΣAµ↑BCDE",&bank,&addr));
  CHECK(!np_breakpoint_parse(a,"@Private",&bank,&addr));
  CHECK(np_breakpoint_parse(a,"1#@2:Private",&bank,&addr) && bank==0 && addr==0xa120);
  plugin_module_t *owner = NULL;
  CHECK(sim_get_page_info(a->sim, 0, 8, &owner, NULL, NULL) && owner);
  CHECK(sim_create_page(a->sim, 1, 8, false, owner));
  rom[0xff] = 0x82;
  for (unsigned i = 0; i <= 0x100; i++) {
    rom_word_t word = rom[i];
    CHECK(sim_write_rom(a->sim, 1, 0x8000 + i, &word));
  }
  CHECK(np_module_symbol(a, 1, 0x8100, duplicate, sizeof duplicate) && !strcmp(duplicate, "B"));
  /* Execute ENBANK2, then a relative -1 from bank two. Address 8100
     retires once in each bank, under the same installed module. */
  rom_word_t switch_bank = 0x180, back = 0x3fb, nop = 0;
  CHECK(sim_write_rom(a->sim, 0, 0x8100, &switch_bank));
  CHECK(sim_write_rom(a->sim, 1, 0x8101, &back));
  CHECK(sim_write_rom(a->sim, 1, 0x8100, &nop));
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  uint64_t pc = 0x8100, awake = 1;
  CHECK(sim_write_register(a->sim, cpu, sim_find_register(a->sim, cpu, "awake"), 0, &awake));
  CHECK(sim_write_register(a->sim, cpu, sim_find_register(a->sim, cpu, "pc"), 0, &pc));
  CHECK(sim_profile_start(a->sim));
  sim_debug_record *record = sim_record_open(a->sim);
  CHECK(np_debug_steps(a, 3) == 3);
  CHECK(record->history[0].address == 0x8100 && record->history[0].bank == 0);
  CHECK(record->history[2].address == 0x8100 && record->history[2].bank == 1);
  unsigned banks = 0;
  for (unsigned i = 0; i < SIM_PROFILE_SLOTS; i++) {
    sim_profile_entry *entry = &record->profile[i];
    if (!entry->instructions || entry->address != 0x8100) continue;
    CHECK(entry->cycles == 1 && entry->instructions == 1 && entry->port == 1);
    banks |= 1u << entry->bank;
  }
  CHECK(banks == 3);
  CHECK(sim_debug_set_pc(a->sim,0,0xa120));
  CHECK(np_trace_start(a,"module-label.trace",false,NP_TRACE_LABELS,4096));
  CHECK(np_debug_steps(a,1)==1);
  np_trace_stop(a);
  FILE *log=fopen("module-label.trace","rb");
  CHECK(log);
  char trace[4097] = {0};
  CHECK(fread(trace, 1, sizeof trace - 1, log) > 0 && !ferror(log));
  fclose(log);
  CHECK(strstr(trace,"Private") && strstr(trace,"A120"));
  CHECK(sim_remove_module(a->sim, owner));
  CHECK(np_breakpoint_parse(a,"@Private",&bank,&addr) && addr==0xa120);
  CHECK(!np_breakpoint_parse(a,"@Face",&bank,&addr));
  /* A wrong identity or a bad row discards the entire private table.
     FAT labels remain available on the reinstalled image. */
  const char *headers[] = {"wrong digest", digest, digest};
  const char *rows[] = {"", "0 1 1234 TooWide\n", "0 1 120 DuplicateOffset\n"};
  for (unsigned i = 0; i < 3; i++) {
    side = fopen("module-utf8.mod.sym", "w");
    CHECK(side);
    fprintf(side, "%s\n0 1 120 DiscardMe\n%s", headers[i], rows[i]);
    fclose(side);
    owner = sim_install_module(a->sim, "module-utf8.mod", 1, true);
    CHECK(owner && !np_breakpoint_parse(a, "@1:DiscardMe", &bank, &addr));
    CHECK(np_breakpoint_parse(a, "@1:ΣAµ↑BCDE", &bank, &addr) && addr == 0x8100);
    CHECK(sim_remove_module(a->sim, owner));
  }
  remove("module-label.trace");
  remove("module-utf8.mod.sym");
  remove("module-symbol-copy.mod.sym");
  CHECK(!np_module_symbol(a, 0, 0x8100, duplicate, sizeof duplicate));
  CHECK(!np_module_symbol(a, 1, 0x8100, duplicate, sizeof duplicate));
  CHECK(np_module_symbol(a, 0, 0xa100, duplicate, sizeof duplicate) && !strcmp(symbol, duplicate));
  remove("module-symbol-copy.mod");
  free(report); free(pages); remove("module-utf8.mod");
  np_close(a);
  puts("module info UTF-8 PASS");
  return 0;
}
