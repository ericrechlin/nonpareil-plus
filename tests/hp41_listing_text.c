/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hp41_listing.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* stdin is a raw program; stdout is its round-tripped byte stream. */
int main(int argc, char **argv) {
  uint8_t raw[8192], assembled[8192];
  if (argc == 2 && !strcmp(argv[1], "--assemble")) {
    char source[65536];
    size_t length = fread(source, 1, sizeof source - 1, stdin);
    if (ferror(stdin) || fgetc(stdin) != EOF)
      return 1;
    source[length] = 0;
    char error[256];
    size_t n = np_hp41_assemble(source, assembled, sizeof assembled, error, sizeof error);
    if (!n) {
      fprintf(stderr, "%s\n", error);
      return 1;
    }
    return fwrite(assembled, 1, n, stdout) == n ? 0 : 1;
  }
  size_t size = fread(raw, 1, sizeof raw, stdin);
  if (!size || ferror(stdin) || fgetc(stdin) != EOF)
    return 1;
  char *text = np_hp41_disassemble(raw, size);
  if (!text)
    return 1;
  char error[256] = "";
  size_t n = np_hp41_assemble(text, assembled, sizeof assembled, error, sizeof error);
  if (n != size || memcmp(raw, assembled, n)) {
    fprintf(stderr, "%s\n%s\n", error, text);
    free(text);
    return 1;
  }
  free(text);
  return fwrite(assembled, 1, n, stdout) == n ? 0 : 1;
}
