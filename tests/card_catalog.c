/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Exercise actual native manifest admission, independent of packaging. */
#include "card_library.h"
#include <errno.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  char *end;
  errno = 0;
  unsigned long expected = strtoul(argv[2], &end, 10);
  if (errno || !argv[2][0] || *end || !expected) return 2;
  np_card_library *library = np_card_library_open(argv[1]);
  if (!library) {
    fprintf(stderr, "Native manifest rejected: %s\n", argv[1]);
    return 1;
  }
  bool ok = np_card_count(library) == expected;
  for (size_t i = 0; ok && i < np_card_count(library); ++i) {
    char path[4096];
    ok = np_card_entry_at(library, i) &&
         np_card_data_path(library, i, path, sizeof path);
  }
  np_card_library_close(library);
  if (!ok) fprintf(stderr, "Native count or card file mismatch: %s\n", argv[1]);
  return ok ? 0 : 1;
}
