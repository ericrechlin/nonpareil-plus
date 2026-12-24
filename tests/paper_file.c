/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The printed paper is kept per calculator model between sessions, on every
 * host, by np_paper_file (native/peripherals.c).
 *
 *   np-paper-file-test <skin.kml> <scratch directory>
 *
 * A roll saved from one calculator is read back, byte for byte and line for line, into a fresh
 * one of the same model, which shows it (its revision changes). An empty roll removes the file.
 * A missing file leaves the roll as it is; a file that is not whole lines, or is longer than
 * the roll can hold, is refused and changes nothing. */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s: ", __LINE__, #c);                          \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static bool exists(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f)
    fclose(f);
  return f != NULL;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: np-paper-file-test SKIN.kml DIRECTORY\n");
    return 2;
  }
  char path[4096], bad[4096];
  snprintf(path, sizeof path, "%s/np-paper-file-test.paper", argv[2]);
  snprintf(bad, sizeof bad, "%s/np-paper-file-test-bad.paper", argv[2]);
  remove(path);
  np_app *a = np_open(argv[1]);
  CHECK(a && a->paper, "open %s", argv[1]);
  if (!a || !a->paper)
    return 1;
  /* Three printed lines with distinct dots. */
  for (unsigned l = 0; l < 3; l++)
    for (int x = 0; x < NP_PAPER_WIDTH; x++)
      a->paper[l * NP_PAPER_WIDTH + x] = (uint8_t)(x * 7 + l * 31 + 1);
  a->paper_lines = 3;
  CHECK(np_paper_file(a, path, true) && exists(path), "save three lines");

  np_app *b = np_open(argv[1]);
  CHECK(b && b->paper && b->paper_lines == 0, "a fresh calculator has no paper");
  if (!b)
    return 1;
  unsigned revision = b->paper_revision;
  CHECK(np_paper_file(b, path, false), "load");
  CHECK(b->paper_lines == 3 && !memcmp(a->paper, b->paper, 3 * NP_PAPER_WIDTH),
        "the roll is restored line for line (%u lines)", b->paper_lines);
  CHECK(b->paper_revision != revision, "the restored roll is shown");

  /* A missing file leaves the roll; a file of part lines, or too long, is refused. */
  remove(bad);
  CHECK(np_paper_file(b, bad, false) && b->paper_lines == 3, "a missing file changes nothing");
  FILE *f = fopen(bad, "wb");
  CHECK(f && fwrite(a->paper, 1, NP_PAPER_WIDTH + 1, f) == NP_PAPER_WIDTH + 1, "write a bad file");
  if (f)
    fclose(f);
  CHECK(!np_paper_file(b, bad, false) && b->paper_lines == 3 &&
        !memcmp(a->paper, b->paper, 3 * NP_PAPER_WIDTH), "a file of part lines is refused");
  f = fopen(bad, "wb");
  uint8_t *big = calloc((size_t)NP_PAPER_LINES + 1, NP_PAPER_WIDTH);
  CHECK(f && big && fwrite(big, NP_PAPER_WIDTH, NP_PAPER_LINES + 1, f) == NP_PAPER_LINES + 1,
        "write a long file");
  if (f)
    fclose(f);
  free(big);
  CHECK(!np_paper_file(b, bad, false) && b->paper_lines == 3, "a file longer than the roll is refused");
  remove(bad);

  /* Torn off: the empty roll removes the file. */
  np_paper_clear(b);
  CHECK(np_paper_file(b, path, true) && !exists(path), "an empty roll removes its file");
  CHECK(np_paper_file(b, path, false) && b->paper_lines == 0, "and nothing comes back");
  np_close(b);
  np_close(a);
  if (!failures)
    printf("PASS np_paper_file keeps the printed roll per model: saved, restored, refused when malformed, "
           "removed when torn off\n");
  return failures != 0;
}
