/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "path_trust.h"
#include <stdio.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "path trust line %d: %s\n", __LINE__, #x);               \
      return 1;                                                                \
    }                                                                          \
  } while (0)
int main(void) {
  const char *remote[] = {"\\\\host\\share\\x.mod", "//host/share/x.mod",
                          "\\\\?\\UNC\\host\\x.mod", "\\/host/x.mod"};
  for (unsigned i = 0; i < sizeof remote / sizeof *remote; i++) {
    CHECK(np_path_remote(remote[i]));
    CHECK(!np_path_plain_relative(remote[i]));
  }
  CHECK(!np_path_remote("C:\\modules\\x.mod"));
  CHECK(!np_path_remote("/usr/share/x.mod"));
  CHECK(!np_path_remote(NULL));
  const char *unsafe[] = {"", "/etc/passwd", "\\x.mod", "C:x.mod",
                          "C:\\x.mod", "../x.mod", "MOD/../../x.mod",
                          "..\\x.mod", "./x.mod", "MOD//x.mod", "x.mod:stream"};
  for (unsigned i = 0; i < sizeof unsafe / sizeof *unsafe; i++)
    CHECK(!np_path_plain_relative(unsafe[i]));
  CHECK(np_path_plain_relative("HPIL.MOD"));
  CHECK(np_path_plain_relative("MOD/PPC ROM.MOD"));
  CHECK(np_path_plain_relative("lod-program"));
  CHECK(np_path_plain_relative("x..y.mod"));
  CHECK(!strcmp(np_path_leaf("\\\\host\\share\\x.mod"), "x.mod"));
  CHECK(!strcmp(np_path_leaf("/a/b/HPIL.MOD"), "HPIL.MOD"));
  CHECK(!strcmp(np_path_leaf("C:\\m\\x.mod"), "x.mod"));
  CHECK(!np_path_leaf("a/.."));
  CHECK(!np_path_leaf("a/"));
  CHECK(!np_path_leaf("C:x.mod"));
  CHECK(!np_path_leaf(NULL));
  puts("path trust: PASS");
  return 0;
}
