/* SPDX-License-Identifier: GPL-2.0-or-later
 * Transcription closed loop for manual-derived HP-67/97 pac listings.
 * Keys a physical-key HP-97 listing into the stock ROM through the shared
 * stamp harness, then has the ROM print its own program (PRINT: PRGM) and
 * decodes the actual paper glyph pixels with the calculator's character
 * generator. The decoded mnemonics are compared by the caller against the
 * independent manual transcription. No program words are constructed.
 *
 *   np-pac-listing-print --glyphs <97.kml>          dump character generator
 *   np-pac-listing-print <97.kml> <listing> <out> <glyphs>   key, PRINT: PRGM, decode
 *   np-pac-listing-print --cards <97.kml> <side1> <side2|-> <out> <glyphs>   read cards instead
 */
#define main existing_stamp_main
#include "../tools/stamp_card.c"
#undef main
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "listing-print:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void glyph_rows(const segment_bitmap_t *font, unsigned ch, uint8_t glyph[7]) {
  segment_bitmap_t bits = font[ch];
  memset(glyph, 0, 7);
  for (int i = 0; i < 5; ++i) {
    glyph[6-i] = ((bits << 6) & 0x40) + (bits & 0x20) + ((bits >> 6) & 0x10) +
      ((bits >> 12) & 8) + ((bits >> 18) & 4) + ((bits >> 24) & 2) + ((bits >> 30) & 1);
    bits >>= 1;
  }
}

/* Names for the HP-97 printer character generator, established from the
 * --glyphs dump; '?' never matches silently (decoding fails instead). */
static const char *names[64];

static void load_names(const char *path) {
  FILE *f = fopen(path, "r"); CHECK(f);
  char line[64]; unsigned count = 0;
  while (fgets(line, sizeof line, f)) {
    unsigned ch; char name[32];
    if (line[0] == '#' || sscanf(line, "%u %31s", &ch, name) != 2) continue;
    CHECK(ch < 64 && !names[ch]);
    names[ch] = strdup(!strcmp(name, "SPACE") ? " " : name); ++count;
  }
  CHECK(!ferror(f)); fclose(f); CHECK(count);
}

int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "--glyphs")) {
    np_app *a = np_open(argv[2]); CHECK(a);
    const segment_bitmap_t *font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
    CHECK(font);
    for (unsigned ch = 0; ch < 64; ++ch) {
      uint8_t g[7]; glyph_rows(font, ch, g);
      printf("glyph %u\n", ch);
      for (int r = 0; r < 7; ++r) {
        for (int b = 0; b < 7; ++b) putchar(g[b] & (1 << r) ? '#' : '.');
        putchar('\n');
      }
    }
    np_close(a); return 0;
  }
  /* --cards <97.kml> <side1.xml> <side2.xml|-> <out> <glyphs>: read existing card
   * sides through the ROM card reader instead of keying a listing. */
  bool cards = argc == 7 && !strcmp(argv[1], "--cards");
  if (cards) { argv += 1; argc -= 1; }
  CHECK(argc == (cards ? 6 : 5));
  load_names(argv[cards ? 5 : 4]);
  np_app *a = np_open(argv[1]); CHECK(a && !strcmp(a->kml->model, "97") && a->printer_chip);
  sim_advance(a->sim, 100000);
  sim_set_switch(a->sim, 1, 0); /* printer MAN */
  unsigned steps = 0;
  if (cards) {
    for (int side = 2; side <= 3; ++side) if (strcmp(argv[side], "-")) {
      unsigned before = a->card_completed;
      CHECK(np_card_insert(a, argv[side], false, true) && completed(a, before));
      ++steps; /* counts sides read */
    }
    argv[3] = argv[4]; /* output path */
  } else steps = listing(a, argv[2]);
  CHECK(steps);
  const segment_bitmap_t *font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  CHECK(font);
  np_paper_clear(a);
  key(a, 24);             /* RTN: program pointer to 000 */
  key(a, 16); key(a, -12); /* PRINT: PRGM */
  /* 40M cycles for the printout, most of them in the idle key-wait loop once
     printing stops: skip whole periods of that proven loop exactly
     (tools/exact_advance.h); the paper and state are those of the full run. */
  np_exact_advance(a, 40000000);
  FILE *out = fopen(argv[3], "w"); CHECK(out);
  unsigned lines = 0;
  for (unsigned row = 0; row < a->paper_lines; ++row) {
    char text[24 * 8 + 1]; size_t n = 0; bool any = false;
    for (unsigned col = 0; col < 24; ++col) {
      const uint8_t *cell = a->paper + row * NP_PAPER_WIDTH + col * 7;
      int found = -1;
      for (unsigned ch = 0; ch < 64 && found < 0; ++ch) {
        uint8_t g[7]; glyph_rows(font, ch, g);
        if (!memcmp(g, cell, 7)) found = (int)ch;
      }
      if (found < 0 || !names[found]) {
        fprintf(stderr, "undecoded glyph row %u col %u (%d)\n", row, col, found);
        CHECK(false);
      }
      size_t len = strlen(names[found]);
      memcpy(text + n, names[found], len); n += len;
      if (strcmp(names[found], " ")) any = true;
    }
    text[n] = 0;
    while (n && text[n-1] == ' ') text[--n] = 0;
    if (any) { fprintf(out, "%s\n", text); ++lines; }
  }
  CHECK(!ferror(out)); CHECK(!fclose(out));
  fprintf(stderr, "PRINT: PRGM decoded %u paper lines for %u keyed steps\n", lines, steps);
  np_close(a);
  return lines ? 0 : 1;
}
