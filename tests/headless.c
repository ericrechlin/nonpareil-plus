/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Headless engine checks. With only a faceplates folder, run the sampled
   cases. Extra arguments are passed through to the engine (FACES ARGS...). */
#include "headless.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static int failures;

static int run_engine(const char *faces, int argc, char **argv) {
  char *args[64];
  if (argc + 1 > 64) return 2;
  args[0] = "np-headless-test";
  for (int i = 0; i < argc; i++) args[i + 1] = argv[i];
  return np_headless_run(argc + 1, args, faces);
}

static void expect_ok(const char *faces, const char *what, char **argv, int argc) {
  int status = run_engine(faces, argc, argv);
  if (status) {
    fprintf(stderr, "FAIL %s (exit %d)\n", what, status);
    failures++;
  } else
    printf("PASS %s\n", what);
}

static void expect_status(const char *faces, const char *what, char **argv, int argc, int want) {
  int status = run_engine(faces, argc, argv);
  if (status != want) {
    fprintf(stderr, "FAIL %s (exit %d, want %d)\n", what, status, want);
    failures++;
  } else
    printf("PASS %s\n", what);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s FACES [ARGS...]\n", argv[0]);
    return 2;
  }
  if (argc > 2) {
    char *args[64];
    if (argc - 1 > 64) return 2;
    args[0] = argv[0];
    for (int i = 2; i < argc; i++) args[i - 1] = argv[i];
    return np_headless_run(argc - 1, args, argv[1]);
  }

  const char *faces = argv[1];
  {
    char *a[] = {"15c", "--keys", "2 ENTER 3 +", "--expect", "5.0000"};
    expect_ok(faces, "15c arithmetic", a, 5);
  }
  {
    char *a[] = {"41cx", "--keys", "2 ENTER 3 +", "--expect", "5.0000"};
    expect_ok(faces, "41cx named keys", a, 5);
  }
  {
    char *a[] = {"41cv", "--mod", "TIME.MOD", "--keys", "2 ENTER 3 +", "--expect", "5.0000"};
    expect_ok(faces, "41cv TIME.MOD", a, 7);
  }
  {
    char *a[] = {"41cv", "--mod", "no-such/TIME.MOD", "--show"};
    expect_status(faces, "41cv missing module path", a, 4, 2);
  }
  {
    char *a[] = {"35", "--keys", "2 ENTER 3 +", "--expect", "5."};
    expect_ok(faces, "35 classic", a, 5);
  }
  {
    char *a[] = {"25", "--keys", "2 ENTER 3 +", "--expect", "5.00"};
    expect_ok(faces, "25 woodstock", a, 5);
  }
  {
    char *a[] = {"67", "--keys", "2 ENTER 3 +", "--expect", "5.00"};
    expect_ok(faces, "67 woodstock", a, 5);
  }
  {
    char *a[] = {"97", "--keys", "2 ENTER 3 +", "--expect", "5.00"};
    expect_ok(faces, "97 topcat", a, 5);
  }
  {
    char *a[] = {"95c", "--keys", "2 ENTER 3 +", "--expect", "5.00"};
    expect_ok(faces, "95c", a, 5);
  }
  {
    char *a[] = {"01", "--keys", "2 + 3 =", "--expect", "5."};
    expect_ok(faces, "01 cricket", a, 5);
  }
  {
    char *a[] = {"10", "--keys", "2 + 3 +=", "--expect", "5.00"};
    expect_ok(faces, "10 kiss", a, 5);
  }
  {
    char *a[] = {"75c", "--keys", "DISP 10+20 RTN", "--expect", "30"};
    expect_ok(faces, "75c", a, 5);
  }
  {
    char *a[] = {"25c-lp", "--keys", "1 ENTER 2 +", "--expect", "3.00"};
    expect_ok(faces, "25c Panamatik", a, 5);
  }
  {
    char *a[] = {"15c-192", "--keys", "2 ENTER 3 +", "--expect", "5.0000"};
    expect_ok(faces, "15c-192 firmware", a, 5);
  }
  {
    char *a[] = {"15c", "--keys", "NOSUCH", "--show"};
    expect_status(faces, "unknown key", a, 4, 2);
  }
  {
    static const unsigned char raw[] = {0xc0, 0, 0xf7, 0, 'N', 'P', 'T', 'E', 'S', 'T',
                                        0x12, 0x83, 0x13, 0x40, 0xc0, 0, 0x0d};
    char raw_path[] = "headless-nptest.raw";
    char list_path[] = "headless-15c.txt";
    FILE *f = fopen(raw_path, "wb");
    if (f) {
      fwrite(raw, 1, sizeof raw, f);
      fclose(f);
    }
    f = fopen(list_path, "w");
    if (f) {
      fputs("model: 15c\n001 1 1\n", f);
      fclose(f);
    }
    {
      char *a[] = {"41cx", "--program", raw_path, "--keys", "XEQ \"NPTEST\"", "--expect", "5.0000"};
      expect_ok(faces, "41cx --program raw", a, 7);
    }
    {
      char *a[] = {"41cv", "--mod", "TIME.MOD", "--program", raw_path, "--keys", "XEQ \"NPTEST\"",
                   "--expect", "5.0000"};
      expect_ok(faces, "41cv --mod and --program", a, 9);
    }
    {
      char *a[] = {"15c", "--program", list_path, "--show"};
      expect_ok(faces, "15c --program listing", a, 4);
    }
    {
      char *a[] = {"35", "--program", list_path, "--show"};
      expect_status(faces, "35 --program refused", a, 4, 2);
    }
    {
      char *a[] = {"15c", "--mod", "TIME.MOD", "--show"};
      expect_status(faces, "15c --mod refused", a, 4, 2);
    }
    f = fopen(list_path, "w");
    if (!f || fclose(f)) return 2;
    {
      char *a[] = {"15c", "--program", list_path, "--show"};
      expect_status(faces, "15c empty listing refused", a, 4, 2);
    }
    remove(raw_path);
    remove(list_path);
  }
  printf("%s: %d failure(s)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
