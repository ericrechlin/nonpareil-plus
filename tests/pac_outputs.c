/* SPDX-License-Identifier: GPL-2.0-or-later
 * Published outputs for Clinical and the other HP-67/97 pacs.
 * Key the stock ROMs, decode the HP-97 printer glyphs from the actual
 * paper pixels and observe the HP-67 pause displays in order.
 */
#define main existing_stamp_main
#include "../tools/stamp_card.c"
#undef main
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "pac-outputs:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

static void compact(np_app *a, char out[128]) {
  unsigned n = 0;
  for (const char *p = np_display_text(a); *p && n < 127; ++p)
    if (!isspace((unsigned char)*p) && *p != ',') out[n++] = *p;
  out[n] = 0;
}

static unsigned split(char *s, char *values[128]) {
  unsigned count = 0;
  for (char *p = strtok(s, ","); p; p = strtok(NULL, ",")) {
    CHECK(count < 128); values[count++] = p;
  }
  CHECK(count); return count;
}

static void paper(np_app *a, const char *prefix, char **expected, unsigned count) {
  CHECK(a->printer_chip);
  const segment_bitmap_t *font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  CHECK(font);
  const char map[] = "0123456789.-+* ";
  unsigned checked = 0;
  for (unsigned row = 0; row < a->paper_lines; ++row) {
    char value[25]; unsigned n = 0;
    for (unsigned col = 0; col < 24; ++col) {
      char decoded = 0;
      for (unsigned ch = 0; ch < 63; ++ch) {
        /* Digits/punctuation plus the T/Y/X/Z labels of PRST stack rows. */
        if (ch < 48 && ch != 7 && ch != 16 && ch != 36 && ch != 37) continue;
        segment_bitmap_t bits = font[ch]; uint8_t glyph[7] = {0};
        for (int i = 0; i < 5; ++i) {
          glyph[6-i] = ((bits << 6) & 0x40) + (bits & 0x20) + ((bits >> 6) & 0x10) +
            ((bits >> 12) & 8) + ((bits >> 18) & 4) + ((bits >> 24) & 2) + ((bits >> 30) & 1);
          bits >>= 1;
        }
        if (!memcmp(glyph, a->paper + row * NP_PAPER_WIDTH + col * 7, 7)) {
          decoded = ch >= 48 ? map[ch-48] : ch == 7 ? 'T' : ch == 16 ? 'Y' : ch == 37 ? 'Z' : 'X'; break;
        }
      }
      CHECK(decoded); /* Unknown glyphs must never silently become whitespace. */
      if (decoded != ' ') value[n++] = decoded;
    }
    value[n] = 0;
    if (n) {
      fprintf(stderr, "PAPER %u [%s]\n", checked, value);
      CHECK(checked < count);
      if (strcmp(value, expected[checked]))
        fprintf(stderr, "PAPER expected [%s], observed [%s]: FAIL\n", expected[checked], value);
      CHECK(!strcmp(value, expected[checked++]));
    }
  }
  char path[4096];
  CHECK(snprintf(path, sizeof path, "%s-paper.pbm", prefix) < (int)sizeof path);
  /* "-" plans assert an empty paper stream; there is nothing to save. */
  if (count) CHECK(np_paper_save(a, path));
  CHECK(checked == count);
  fprintf(stderr, "PASS HP97 actual paper %u/%u published rows\n", checked, count);
}

static void observe(np_app *a, char label, char *display_csv, char *paper_csv, const char *path) {
  CHECK(strchr("ABCDEabcdeR", label));
  char *wanted[128], *printed[128];
  unsigned count = split(display_csv, wanted), seen = 0;
  unsigned pc = strcmp(paper_csv, "-") ? split(paper_csv, printed) : 0; /* "-": no paper */
  np_paper_clear(a);
  FILE *f = fopen(path, "w"); CHECK(f);
  int code;
  if (label == 'R') code = !strcmp(a->kml->model, "67") ? 84 : 51; /* R/S */
  else {
    if (label >= 'a') { key(a, !strcmp(a->kml->model, "67") ? 31 : 16); label -= 32; }
    code = 11 + label - 'A';
  }
  sim_key(a->sim, code, true); sim_advance(a->sim, 2000);
  sim_key(a->sim, code, false);
  char text[128], previous[128] = "";
  for (unsigned i = 0; i < 50000; ++i) {
    /* Every 50 samples, look for a proven idle loop inside this 1000-cycle
       window (tools/exact_advance.h). Once the program has stopped, the rest
       of the window cannot change the display or paper, so it is skipped
       exactly: the machine ends where 50000 windows would leave it. */
    uint64_t used = 0, period = i % 50 == 49 ? np_loop_period(a, 1000, &used) : 0;
    sim_advance(a->sim, 1000 - (unsigned)used); compact(a, text);
    if (strcmp(text, previous)) {
      fprintf(f, "%u [%s]\n", i * 1000, text);
      if (seen < count && !strcmp(text, wanted[seen])) ++seen;
      strcpy(previous, text);
    }
    if (period) {
      uint64_t rest = (uint64_t)(49999 - i) * 1000 % period;
      if (rest) sim_advance(a->sim, (unsigned)rest);
      break;
    }
  }
  CHECK(!ferror(f)); CHECK(!fclose(f));
  if (a->printer_chip) paper(a, path, printed, pc);
  else {
    fprintf(stderr, "HP67 ordered pause displays %u/%u; final [%s]\n", seen, count, text);
    CHECK(seen == count); CHECK(a->paper_lines == 0);
    fprintf(stderr, "PASS HP67 ordered published display sequence\n");
  }
}

int main(int argc, char **argv) {
  CHECK(argc == 6);
  np_app *a = np_open_for_keyboard(argv[1]); CHECK(a); sim_advance(a->sim, 100000);
  if (a->printer_chip) sim_set_switch(a->sim, 1, 0); /* MAN: only program printing. */
  for (unsigned side = 2; side < 4; ++side) if (strcmp(argv[side], "-")) {
    unsigned before = a->card_completed;
    CHECK(np_card_insert(a, argv[side], false, true) && completed(a, before));
  }
  FILE *plan = fopen(argv[4], "r"); CHECK(plan);
  char line[4096]; unsigned sequence = 0;
  while (fgets(line, sizeof line, plan)) {
    char command[32], arg1[1024], arg2[1024], arg3[1024], extra;
    int fields = sscanf(line, "%31s %1023s %1023s %1023s %c", command, arg1, arg2, arg3, &extra);
    if (fields <= 0 || command[0] == '#') continue;
    if (!strcmp(command, "setup")) {
      CHECK(fields == 2); char path[4096]; const char *slash = strrchr(argv[4], '/');
      size_t prefix = slash ? (size_t)(slash - argv[4] + 1) : 0;
      CHECK(!strchr(arg1, '/') && !strchr(arg1, '\\') && prefix + strlen(arg1) < sizeof path);
      memcpy(path, argv[4], prefix); strcpy(path + prefix, arg1);
      CHECK(examples(a, path, false));
    } else if (!strcmp(command, "observe")) {
      CHECK(fields == 4 && (strlen(arg1) == 1 || !strcmp(arg1, "RS"))); char path[4096];
      CHECK(snprintf(path, sizeof path, "%s-%u.txt", argv[5], sequence++) < (int)sizeof path);
      observe(a, !strcmp(arg1, "RS") ? 'R' : arg1[0], arg2, arg3, path);
    } else if (!strcmp(command, "final")) {
      CHECK(fields == 3); char value[128]; compact(a, value);
      const char *expected = !strcmp(a->kml->model, "67") ? arg1 : arg2;
      fprintf(stderr, "HP%s final expected [%s], observed [%s]\n", a->kml->model, expected, value);
      CHECK(!strcmp(value, expected));
    } else CHECK(false);
  }
  CHECK(!ferror(plan)); CHECK(!fclose(plan)); CHECK(sequence);
  np_close(a); puts("PASS pac published output plan"); return 0;
}
