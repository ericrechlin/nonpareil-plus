/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "mod1_file.h"
#include "module_info.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "module info test line %d: %s\n", __LINE__, #x);         \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)

/* Writes a one-page MOD2 module file: 36 bytes of page metadata, the page
 * image as big-endian 16-bit words and 32 custom bytes (see mod2_read_page). */
static void write_mod2(const char *path, const char *name, const char *id,
                       int page, int ram, int write_protect,
                       const unsigned *rom) {
  FILE *f = fopen(path, "wb");
  assert(f);
  unsigned char header[MOD1_HEADER_SIZE] = {0};
  memcpy(header, "MOD2", 4);
  header[offsetof(mod1_file_header_t, NumPages)] = 1;
  fwrite(header, 1, sizeof header, f);
  unsigned char meta[36] = {0};
  memcpy(meta, name, strlen(name));
  memcpy(meta + 20, id, strlen(id));
  meta[29] = page; /* Page */
  meta[31] = 1;    /* Bank */
  meta[33] = ram;  /* RAM */
  meta[34] = write_protect;
  fwrite(meta, 1, sizeof meta, f);
  for (int i = 0; i < 0x1000; i++) {
    unsigned v = rom[i] & 0x3ff;
    fputc(v >> 8, f);
    fputc(v & 0xff, f);
  }
  unsigned char custom[32] = {0};
  fwrite(custom, 1, sizeof custom, f);
  fclose(f);
}

int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 100000);

  /* Sizing call, then the real buffer. */
  size_t need = np_module_report(a, NULL, 0);
  CHECK(need > 0 && need < 10 * 1024 * 1024);
  char *report = malloc(need + 1);
  CHECK(report);
  CHECK(np_module_report(a, report, need + 1) == need);
  fputs(report, stderr);

  /* The 41cv operating-system pages carry genuine HP imagery: their pages
   * must be present, checksum-verified and interrupt-vector decoded. The
   * bare OS carries no FAT, exactly as V41's Page View shows it. */
  CHECK(strstr(report, "[page 0 bank 1]"));
  CHECK(strstr(report, "(built-in operating system)"));
  CHECK(strstr(report, "raw ID bytes") && strstr(report, "unverified"));
  CHECK(strstr(report, "CHECKSUM:") && strstr(report, "(Correct)"));
  CHECK(strstr(report, "VECTORS: pause"));

  size_t pages_need = np_module_pages(a, NULL, 0);
  CHECK(pages_need > 0);
  char *pages = malloc(pages_need + 1);
  CHECK(pages);
  CHECK(np_module_pages(a, pages, pages_need + 1) == pages_need);
  fputs(pages, stderr);
  CHECK(strstr(pages, "00:"));

  /* Small-buffer safety: truncation is NUL-safe, never writes past the
   * given size, and the return value still reports the full length. */
  {
    unsigned char guard[96];
    memset(guard, 0xAA, sizeof guard);
    size_t full = np_module_report(a, NULL, 0);
    CHECK(full > sizeof guard);
    size_t got = np_module_report(a, (char *)guard, 32);
    CHECK(got == full);           /* the return value is the full length */
    CHECK(strlen((char *)guard) < 32);
    CHECK(guard[31] == 0);
    CHECK(strncmp((char *)guard, report, strlen((char *)guard)) ==
          0); /* truncated text is a true prefix of the full report */
    for (size_t i = 32; i < sizeof guard; i++)
      CHECK(guard[i] == 0xAA); /* nothing written beyond the given size */
    /* Zero-size sentinel: non-NULL buffer, nothing written at all. */
    memset(guard, 0xAA, sizeof guard);
    got = np_module_report(a, (char *)guard, 0);
    CHECK(got == full);
    for (size_t i = 0; i < sizeof guard; i++)
      CHECK(guard[i] == 0xAA);
    /* One-byte buffer: exactly the NUL terminator may be written. */
    guard[0] = 0xAA;
    got = np_module_report(a, (char *)guard, 1);
    CHECK(got == full);
    CHECK(guard[0] == 0);
  }

  /* MOD2 loading, origin-based metadata and a malformed FAT whose single
   * entry points at the last word of the page: the name decode and the
   * Nonprogrammable check must stay in bounds and mark truncation. */
  {
    unsigned rom[0x1000] = {0};
    rom[0] = 0x0f; /* XROM id inside the FAT range */
    rom[1] = 2;    /* MCODE and user-code entries at the page boundary */
    rom[2] = 0x0f; /* entry 0 jumps to 0x0FFF, the last word of the page */
    rom[3] = 0xff;
    rom[4] = 0x20f; rom[5] = 0xfe; /* USER CODE at 0xFFE */
    rom[6] = rom[7] = 0; /* FAT terminator */
    rom[0xfff] = 0;      /* Nonprogrammable word at the page end */
    write_mod2("mod2-fixture.mod", "MALFAT", "MF1", 5, 0, 0, rom);
    CHECK(np_module_load(a, "mod2-fixture.mod"));
    size_t full = np_module_report(a, NULL, 0);
    char *text = malloc(full + 1);
    CHECK(text);
    CHECK(np_module_report(a, text, full + 1) == full);
    fputs(text, stderr);
    CHECK(strstr(text, "ROM: MALFAT"));
    CHECK(strstr(text, "Nonprogrammable (truncated)"));
    CHECK(strstr(text, "USER CODE (truncated)"));
    CHECK(strstr(text, "XROM: 15"));
    free(text);
    remove("mod2-fixture.mod");
  }

  /* Writable MOD2 RAM page: editing the page content must not detach the
   * file metadata, which is addressed by the retained page-origin index. */
  {
    unsigned rom[0x1000] = {0};
    /* Zero-filled RAM must still appear as an occupied page. */
    write_mod2("mod2-ram.mod", "EDITRAM", "ER1", 4, 1, 0, rom);
    CHECK(np_module_load(a, "mod2-ram.mod"));
    size_t blank_size = np_module_report(a, NULL, 0);
    char *blank = malloc(blank_size + 1);
    CHECK(blank);
    CHECK(np_module_report(a, blank, blank_size + 1) == blank_size);
    CHECK(strstr(blank, "ROM: EDITRAM"));
    CHECK(strstr(blank, "RAM: yes"));
    free(blank);
    bool wrote = false;
    rom_word_t value = 0x2a1;
    for (int bank = 0; bank < sim_get_max_rom_bank(a->sim) && !wrote; bank++)
      for (int addr = 4 * 0x1000; addr < 5 * 0x1000; addr++)
        if (sim_write_rom(a->sim, bank, addr, &value)) {
          wrote = true;
          break;
        }
    CHECK(wrote);
    size_t full = np_module_report(a, NULL, 0);
    char *text = malloc(full + 1);
    CHECK(text);
    CHECK(np_module_report(a, text, full + 1) == full);
    fputs(text, stderr);
    CHECK(strstr(text, "ROM: EDITRAM"));
    CHECK(strstr(text, "RAM: yes"));
    free(text);
    remove("mod2-ram.mod");
  }

  /* Real V41 module fixture: the HP-IL controller ROM shipped with R9O. */
  if (argc >= 3) {
    CHECK(np_module_load(a, argv[2]));
    need = np_module_report(a, NULL, 0);
    free(report);
    report = malloc(need + 1);
    CHECK(report);
    CHECK(np_module_report(a, report, need + 1) == need);
    fputs(report, stderr);
    CHECK(strstr(report, "HP-IL"));
    CHECK(strstr(report, "(Correct)"));
    CHECK(strstr(report, "YCRC: ") &&
          strstr(report, "YCRC: 00000000") == NULL);
    CHECK(strstr(report, "RAM: no"));
    CHECK(strstr(report, "XROM:"));
    CHECK(strstr(report, "FCNS:"));
    CHECK(strstr(report, "MCODE"));
    free(pages);
    pages_need = np_module_pages(a, NULL, 0);
    pages = malloc(pages_need + 1);
    CHECK(pages);
    CHECK(np_module_pages(a, pages, pages_need + 1) == pages_need);
    fputs(pages, stderr);
    CHECK(strstr(pages, "HP-IL"));
  } else
    fprintf(stderr, "SKIP the module section: no module file given\n");

  free(report);
  free(pages);
  np_close(a);
  return argc >= 3 ? 0 : 77;
}
