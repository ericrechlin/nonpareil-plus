/* SPDX-License-Identifier: GPL-2.0-or-later */
/* In PRGM mode the "DM Style" upper line names the step whose
 * keycodes the lower line shows.  tests/dm-style/steps-<model>.txt lists every key
 * sequence each Voyager's ROM keeps as one program step, with the keycodes as the
 * display shows them.  Each is keyed into the emulated calculator:
 *   - the display decodes to those keycodes (np_dm_step_codes);
 *   - the tables of native/dm_steps.c name it, in characters the font has, within the
 *     width of the display, and name nothing the calculator does not store;
 *   - the frame the app renders carries the name right-aligned above the step;
 *   - line 000 is "Program Top", a number or an error is no step;
 *   - in RUN mode too, while R/S is held and the calculator shows the lines it runs.
 *   np-dm-steps-test build/all-calculators tests/dm-style */
#include "dm_keys.h"
#include "dm_display.h"
#include "dm_font.h"
#include "dm_steps.h"
#include "firmware.h"
#include "stack_y.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checked;
static FILE *frames;

static void record_frame(const char *model, const char *codes, const np_dm_frame *frame) {
  if (!frames)
    return;
  fprintf(frames, "%s\t%s\t", model, codes);
  for (int y = 0; y < NP_DM_ROWS; y++) {
    if (y)
      fputc('/', frames);
    for (int x = 0; x < NP_DM_COLS; x++)
      fputc(np_dm_dot(frame, x, y) ? '#' : '.', frames);
  }
  fputc('\n', frames);
}
#define CHECK(cond, ...)                                                        \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);          \
      fprintf(stderr, __VA_ARGS__);                                             \
      fputc('\n', stderr);                                                      \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static void type(np_app *app, const int *codes) {
  for (int i = 0; i < 2 && codes[i]; i++)
    press(app, codes[i]);
}

/* The modes the app reads for its DM Style lines (native/stack_y.c). */
static np_dm_mode modes(np_app *app) {
  np_dm_line y;
  np_dm_mode mode;
  np_stack_y_line(app, app->stack_y, &y, &mode);
  return mode;
}

/* Check the complete upper frame, including the separator. The independent
 * sheet comparison in dm_step_pixels.py also checks character selection. */
static void check_name_drawn(const char *what, const np_dm_line *line, const np_dm_frame *frame) {
  int glyphs[NP_DM_TEXT_COLS / NP_DM_PITCH];
  int n = np_dm_text_cells(line->text, glyphs, NULL, NP_DM_TEXT_COLS / NP_DM_PITCH, true);
  CHECK(n <= NP_DM_TEXT_COLS / NP_DM_PITCH, "%s: name too long", what);
  if (n > NP_DM_TEXT_COLS / NP_DM_PITCH)
    return;
  np_dm_frame expected = {0};
  for (int i = 0; i < n; i++) {
    int glyph = glyphs[i], left = NP_DM_TEXT_COLS - (n - i) * NP_DM_PITCH;
    if (glyph >= NP_DM_GLYPHS)
      continue;
    if (glyph == NP_DM_PERIOD || glyph == NP_DM_COMMA)
      left += 2;
    for (int r = 0; r < 8; r++)
      for (int c = 0; c < 7; c++)
        if (np_dm_glyph[glyph][r] >> c & 1)
          np_dm_light(&expected, left + (c == 6 ? -1 : c), r);
  }
  CHECK(!memcmp(expected.row, frame->row, NP_DM_ROW_BOTTOM * sizeof expected.row[0]),
        "%s: incomplete or misplaced name %s", what, line->text);
}

static const struct {
  const char *model;
  np_dm_model dm;
  int pr[2], clear[2];
  bool clear_in_prgm;
} models[] = {
    {"10c", NP_DM_10C, {43, 0}, {42, 33}, true},
    {"11c", NP_DM_11C, {43, 31}, {42, 33}, true},
    {"12c", NP_DM_12C, {42, 31}, {42, 32}, false},
    {"15c", NP_DM_15C, {43, 31}, {42, 33}, true},
    {"16c", NP_DM_16C, {43, 31}, {42, 33}, true},
};
_Static_assert(NP_DM_16C - NP_DM_10C == NP_Y_16C - NP_Y_10C, "the model enumerations agree");

static bool blank_line(const np_dm_line *line) {
  if (line->text[0])
    return false;
  for (int k = 0; k < NP_DM_CELLS; k++)
    if (line->cell[k].glyph != NP_DM_BLANK)
      return false;
  return true;
}

/* Back to line 000 of an empty program, in PRGM mode.  f CLEAR PRGM deletes program
 * memory in Program mode on the HP-10C, HP-11C, HP-15C and HP-16C (in Run mode it only
 * sets line 000: Owner's Handbooks, "The CLEAR Keys").  The HP-12C's ROM is the other
 * way round: it records 42 32 as a step in Program mode and clears in Run mode. */
static void to_top(np_app *app, size_t m) {
  if (modes(app).program != models[m].clear_in_prgm)
    type(app, models[m].pr);
  type(app, models[m].clear);
  if (!modes(app).program)
    type(app, models[m].pr);
}

static void check_model(const char *root, const char *dir, size_t m) {
  char path[1024], line[256];
  snprintf(path, sizeof path, "%s/%s-dmstyle/%s.kml", root, models[m].model, models[m].model);
  np_app *app = np_open(path);
  if (!app) {
    fprintf(stderr, "%s: %s\n", path, np_open_error());
    exit(1);
  }
  press(app, 41);
  to_top(app, m);
  const np_dm_step_table *table = &np_dm_steps[models[m].dm - 1];
  np_render(app);
  record_frame(models[m].model, "", &app->dm_frame);
  size_t lines = 0;
  int width = 0;
  snprintf(path, sizeof path, "%s/steps-%s.txt", dir, models[m].model);
  FILE *in = fopen(path, "r");
  CHECK(in != NULL, "cannot open %s", path);
  if (!in)
    exit(1);
  while (fgets(line, sizeof line, in)) {
    if (*line == '#' || *line == '\n')
      continue;
    char *shown = strchr(line, '\t');
    CHECK(shown != NULL, "no tab in %s", line);
    if (!shown)
      break;
    *shown++ = 0;
    shown[strcspn(shown, "\r\n")] = 0;
    char *legend = strchr(shown, '\t');
    CHECK(legend != NULL, "no reference legend for %s", shown);
    if (!legend)
      break;
    *legend++ = 0;
    lines++;
    to_top(app, m);
    char codes[NP_DM_TEXT];
    bool ok = np_dm_step_codes(app->display, codes, sizeof codes) && !*codes;
    CHECK(ok, "%s: line 000 is not the top after \"%s\"", models[m].model, line);
    CHECK(!ok || !strcmp(np_dm_step_name(models[m].dm, codes), "Program Top"), "%s: line 000", models[m].model);
    for (char *keys = line; *keys;) {
      char *end;
      long key = strtol(keys, &end, 10);
      while (*end == ' ')
        end++;
      press(app, (int)key);
      keys = end;
    }
    ok = np_dm_step_codes(app->display, codes, sizeof codes);
    CHECK(ok && !strcmp(codes, shown), "%s: typed %s: the display decodes to \"%s\", not \"%s\"", models[m].model,
          line, ok ? codes : "(no step)", shown);
    if (!ok || strcmp(codes, shown))
      continue;
    const char *name = np_dm_step_name(models[m].dm, codes);
    if (!name) {
      CHECK(name != NULL, "%s: typed %s: no name for \"%s\"", models[m].model, line, shown);
      continue;
    }
    CHECK(!strcmp(name, legend), "%s [%s]: expected %s, got %s", models[m].model, shown, legend, name);
    int glyphs[NP_DM_COLS / NP_DM_PITCH];
    int n = np_dm_text_cells(name, glyphs, NULL, NP_DM_COLS / NP_DM_PITCH, true);
    char words[NP_DM_TEXT];                  /* the name without its spaces: every glyph must exist */
    int w = 0;
    for (const char *p = name; *p && w < NP_DM_TEXT - 1; p++)
      if (*p != ' ')
        words[w++] = *p;
    words[w] = 0;
    for (int i = 0; i < np_dm_text_cells(words, glyphs, NULL, NP_DM_COLS / NP_DM_PITCH, true); i++)
      CHECK(glyphs[i] < NP_DM_GLYPHS, "%s: \"%s\" has a character the font has not got", shown, name);
    CHECK(n <= NP_DM_COLS / NP_DM_PITCH, "%s: \"%s\" is %d characters, the display holds %d", shown, name, n,
          NP_DM_COLS / NP_DM_PITCH);
    if (n > width)
      width = n;
    /* What the app shows: the step's cells below, its name right-aligned above. */
    np_dm_line upper, lower, expected_y;
    np_dm_mode mode;
    CHECK(np_stack_y_line(app, app->stack_y, &upper, &mode), "%s: no sample", shown);
    CHECK(mode.model == models[m].dm && mode.program, "%s: mode %d program %d", shown, (int)mode.model, (int)mode.program);
    np_dm_x_line(app->display, &mode, &lower);
    np_dm_text_line(&expected_y, name, true, NP_DM_ROW_TOP);
    expected_y.step_name = true;
    np_dm_frame expected;
    np_dm_draw(&expected_y, &lower, &expected);
    CHECK(np_render(app), "%s: nothing rendered", shown);
    CHECK(memcmp(&expected, &app->dm_frame, sizeof expected) == 0, "%s: the frame differs from \"%s\" over its step", shown, name);
    record_frame(models[m].model, shown, &app->dm_frame);
    check_name_drawn(shown, &expected_y, &app->dm_frame);
    checked++;
  }
  fclose(in);
  CHECK(lines == table->count, "%s: %zu keycodes in the fixture, %zu in the table", models[m].model, lines, table->count);
  /* Every name of the table is used: the fixture lists them all (checked above by count)
   * and each decoded.  A number, an error, a blank display are no step. */
  to_top(app, m);
  for (int i = 0; i < 2 && models[m].pr[i]; i++)
    press(app, models[m].pr[i]);
  np_dm_line y;
  np_dm_clear_line(&y);
  y.cell[10].glyph = NP_DM_8;
  char codes[NP_DM_TEXT];
  press(app, 37);                                           /* 1 */
  CHECK(!np_dm_step_codes(app->display, codes, sizeof codes), "%s: a number taken for a step", models[m].model);
  CHECK(!np_dm_step_line(app->display, models[m].dm, &y), "%s: a number named as a step", models[m].model);
  CHECK(y.cell[10].glyph == NP_DM_8, "%s: the line changed over a number", models[m].model);
  segment_bitmap_t error[11] = {0, 0, 0x79, 0x50, 0x50, 0x5c, 0x50, 0, 0, 0x3f, 0};
  CHECK(!np_dm_step_codes(error, codes, sizeof codes), "%s: Error 0 taken for a step", models[m].model);
  segment_bitmap_t exponent[11] = {0, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x40, 0x3f, 0x3f};
  CHECK(!np_dm_step_codes(exponent, codes, sizeof codes), "%s: a negative exponent taken for a step", models[m].model);
  /* A line without keycodes that is not 000 has no name.  No keys bring the calculators to
   * one (SST past the last line wraps to 000; the 10C and the 12C step on through the
   * branch instructions that fill their memory), so line 4 is spelled here. */
  segment_bitmap_t blank[11] = {0};
  if (m == 0 || m == 2) {                 /* the 10C and the 12C number their lines with two digits */
    blank[1] = 0x3f;
    blank[2] = 0x66;
    blank[3] = 0x40;
  } else {
    blank[1] = 0x3f;
    blank[2] = 0x3f;
    blank[3] = 0x06;
    blank[4] = 0x40;
  }
  blank[10] = 1u << 17;
  CHECK(np_dm_step_codes(blank, codes, sizeof codes) && !*codes, "%s: a blank line 4 is no program line",
        models[m].model);
  np_dm_text_line(&y, "left as it was", false, NP_DM_ROW_TOP);
  CHECK(np_dm_step_line(blank, models[m].dm, &y) && blank_line(&y), "%s: the blank line 4 is named \"%s\"",
        models[m].model, y.text);
  /* In RUN mode a held R/S shows the lines the program runs, each with its name above
   * instead of the Y register. */
  to_top(app, m);
  press(app, 37);                                           /* 001: 1 */
  press(app, 38);                                           /* 002: 2 */
  press(app, 39);                                           /* 003: 3 */
  for (int i = 0; i < 2 && models[m].pr[i]; i++)
    press(app, models[m].pr[i]);
  CHECK(!modes(app).program, "%s: not in RUN mode", models[m].model);
  sim_key(app->sim, 31, true);
  int ticks = 0;
  do {
    np_tick(app, 0.1);
    ticks++;
  } while (ticks < 10 && !np_dm_step_codes(app->display, codes, sizeof codes));
  CHECK(!modes(app).program, "%s: RUN mode left while R/S is held", models[m].model);
  CHECK(np_dm_step_codes(app->display, codes, sizeof codes) &&
            (!strcmp(codes, "1") || !strcmp(codes, "2") || !strcmp(codes, "3")),
        "%s: R/S held shows \"%s\", not a line of the program", models[m].model, codes);
  const char *running = np_dm_step_name(models[m].dm, codes);
  np_dm_text_line(&y, "the Y register", false, NP_DM_ROW_TOP);
  CHECK(running && np_dm_step_line(app->display, models[m].dm, &y) && !strcmp(y.text, running),
        "%s: the line above the one R/S runs is \"%s\"", models[m].model, y.text);
  np_dm_line sample, lower, expected_y;
  np_dm_mode mode;
  np_dm_frame expected;
  np_stack_y_line(app, app->stack_y, &sample, &mode);
  np_dm_x_line(app->display, &mode, &lower);
  np_dm_text_line(&expected_y, running ? running : "", true, NP_DM_ROW_TOP);
  expected_y.step_name = true;
  np_dm_draw(&expected_y, &lower, &expected);
  CHECK(np_render(app), "%s: nothing rendered", models[m].model);
  CHECK(memcmp(&expected, &app->dm_frame, sizeof expected) == 0, "%s: the frame differs while R/S is held",
        models[m].model);
  checked++;
  sim_key(app->sim, 31, false);
  sim_advance(app->sim, 70000);
  CHECK(!np_dm_step_codes(app->display, codes, sizeof codes), "%s: a program line stays after R/S", models[m].model);
  printf("%s: %zu steps, every keycode stored keyed in, names up to %d characters\n", models[m].model, lines, width);
  np_close(app);
}

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) {
    fprintf(stderr, "usage: %s build/all-calculators tests/dm-style [frames.tsv]\n", argv[0]);
    return 2;
  }
  if (argc == 4 && !(frames = fopen(argv[3], "w"))) {
    perror(argv[3]);
    return 1;
  }
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++)
    check_model(argv[1], argv[2], m);
  if (frames && fclose(frames))
    return 1;
  if (failures) {
    printf("%d dm-steps failures\n", failures);
    return 1;
  }
  printf("dm-steps: PASS (%d step lines)\n", checked);
  return 0;
}
