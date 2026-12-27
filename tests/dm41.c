/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The lines of the "DM Style" HP-41 screen (native/dm41.h) against what the
 * 41CX's ROM shows: a value goes into X in each display format, the ROM shows
 * it, and np_dm41_format must light the same segments. */
#include "dm_keys.h"
#include "dm41.h"
#include "printer.h"
#include "hp41_font.h"
#include "skin_switch.h"
#include "hp41_program.h"
#include "program_memory.h"
#include "display.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "calcdef.h"
#include "segment_coverage.h"

#define CHECK(condition) do { \
  if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
    exit(1); \
  } \
} while (0)

enum { ON = 1, ALPHA = 4, BACK = 44 };

/* X: a signed ten-digit mantissa "d.ddddddddd" as digits, and an exponent. */
static uint64_t number(bool negative, const char *digits, int exponent) {
  uint64_t v = negative ? 9 : 0;
  for (int i = 0; i < 10; i++)
    v = v << 4 | (unsigned)(digits[i] - '0');
  int e = exponent < 0 ? 100 + exponent : exponent;
  return v << 12 | (uint64_t)(exponent < 0 ? 9 : 0) << 8 | (unsigned)(e / 10) << 4 | (unsigned)(e % 10);
}

static unsigned failures, checked;

static void check(np_app *app, uint64_t x, int places, int notation, bool point, bool group) {
  uint64_t flags = 0;
  CHECK(sim_read_ram(app->sim, 14, &flags));
  for (int n = 36; n <= 41; n++)
    flags &= ~(UINT64_C(1) << (55 - n));
  flags |= (uint64_t)places << (55 - 39);
  if (notation == 1) flags |= UINT64_C(1) << (55 - 40);       /* FIX */
  if (notation == 2) flags |= UINT64_C(1) << (55 - 41);       /* ENG */
  flags &= ~(UINT64_C(3) << (55 - 29));
  flags |= (uint64_t)point << (55 - 28) | (uint64_t)group << (55 - 29);
  CHECK(sim_write_ram(app->sim, 14, &flags));
  uint64_t value = x;
  CHECK(sim_write_ram(app->sim, 3, &value));
  press(app, ALPHA);
  press(app, ALPHA);          /* ALPHA off again: the ROM shows X afresh */
  uint64_t shown_flags = 0;
  CHECK(sim_read_ram(app->sim, 14, &shown_flags));
  np_dm41_line line;
  np_dm41_format(x, shown_flags, &line);
  uint32_t lit[NP_DM41_COLS];
  CHECK(np_dm41_segments(app, &line, lit));
  ++checked;
  for (int i = 0; i < NP_DM41_COLS; i++) {
    uint32_t real = (uint32_t)app->display[i] & ~(uint32_t)SEGMENT_ANN;
    if (real != lit[i]) {
      if (failures++ < 20)
        fprintf(stderr, "X %014" PRIx64 " places %d notation %d: cell %d ROM %05x, \"%s\"/\"%s\" %05x\n",
                x, places, notation, i, real, line.text, line.mark, lit[i]);
      return;
    }
  }
}

/* Letters and digits on the face's keys. */
static void letters(np_app *a, const char *s) {
  static const int k[26] = {11,12,13,14,15,21,22,23,24,25,32,33,34,41,42,43,51,52,53,54,61,62,63,64,71,72};
  for (; *s; s++)
    press(a, k[*s - 'A']);
}
static void typed(np_app *a, const char *s) {
  static const int d[10] = {82,72,73,74,62,63,64,52,53,54};
  for (; *s; s++)
    press(a, *s == '.' ? 83 : d[*s - '0']);
}
static void xeq(np_app *a, const char *name) {
  press(a, 32); press(a, 4); letters(a, name); press(a, 4);
  for (int i = 0; i < 20; i++)
    np_tick(a, 0.05);
}
static void alarm(np_app *a, const char *time, const char *date, const char *repeat, const char *message) {
  press(a, 4); press(a, 31); press(a, 44); letters(a, message); press(a, 4);
  typed(a, repeat); press(a, 41); typed(a, date); press(a, 41); typed(a, time);
  xeq(a, "XYZALM");
}

static void expect(np_app *a, int row, const char *left, const char *right) {
  a->dm41->read = false;
  np_dm41_refresh(a);
  if (strcmp(a->dm41->info[row].left, left) || strcmp(a->dm41->info[row].right, right)) {
    fprintf(stderr, "information line %d: \"%s\" \"%s\", expected \"%s\" \"%s\"\n", row,
            a->dm41->info[row].left, a->dm41->info[row].right, left, right);
    failures++;
  }
}

static void system_information(const char *kml) {
  np_app *a = np_open(kml);
  CHECK(a);
  press(a, ON);
  press(a, BACK);
  np_dm41_next_view(a);                   /* XA */
  expect(a, 0, "No alarms pending", "(00)");
  expect(a, 1, "Free MEM: 219/124", "SIZE: 100");
  expect(a, 2, "Program: <noname>  L: 000/0001", "PRN: N/A");

  alarm(a, "12.0000", "1.012027", "0", "");
  expect(a, 0, "01/01/2027  12:00", "(01)");
  alarm(a, "8.3000", "1.032027", "1.0000", "TEA");
  expect(a, 0, "01/01/2027  12:00", "(02)");     /* the next one due */
  alarm(a, "9.1500", "12.312026", "1.0000", "UP");
  expect(a, 0, "UP", "(03)");

  /* an Extended Memory file: the ROM's EMROOM and the line agree */
  press(a, 4); press(a, 31); press(a, 44); letters(a, "DATA"); press(a, 4);
  typed(a, "10");
  xeq(a, "CRFLD");
  xeq(a, "EMROOM");
  uint64_t room = 0;
  CHECK(sim_read_ram(a->sim, 3, &room));
  np_dm41_line x;
  np_dm41_format(room, UINT64_C(1) << (55 - 40) | UINT64_C(1) << (55 - 28), &x);   /* FIX 0 */
  int free_registers = atoi(x.text);
  a->dm41->read = false;
  np_dm41_refresh(a);
  const char *slash = strchr(a->dm41->info[1].left, '/');
  CHECK(slash);
  if (atoi(slash + 1) != free_registers) {
    fprintf(stderr, "Extended Memory: line %s, EMROOM %d\n", a->dm41->info[1].left, free_registers);
    failures++;
  }

  /* a program with a global label */
  press(a, 3); press(a, 31); press(a, 33); press(a, 4); letters(a, "TEST"); press(a, 4);
  typed(a, "12"); press(a, 61); press(a, 3);
  for (int i = 0; i < 20; i++)
    np_tick(a, 0.05);
  a->dm41->read = false;
  np_dm41_refresh(a);
  if (strncmp(a->dm41->info[2].left, "Program: TEST  L: ", 18)) {
    fprintf(stderr, "program line: \"%s\"\n", a->dm41->info[2].left);
    failures++;
  }
  np_dm41_set_views(a->dm41, NP_DM41_VIEWS * NP_DM41_ONE + NP_DM41_XA);   /* the view with a line number */
  /* the line number is the one PRGM mode shows, at each step */
  for (int step = 0; step < 4; step++) {
    press(a, 3);
    for (int i = 0; i < 20; i++)
      np_tick(a, 0.05);
    const char *lcd = np_display_text(a);
    /* the end of program memory is shown without its number: the fourth step here */
    int shown = !lcd ? -1 : lcd[0] == '.' ? 4 : atoi(lcd);
    a->dm41->read = false;
    np_dm41_refresh(a);
    int ours = -1;
    const char *at = strstr(a->dm41->info[2].left, "L: ");
    if (at)
      ours = atoi(at + 3);
    printf("PRGM shows \"%s\", line %d; information: %s\n", lcd ? lcd : "", shown, a->dm41->info[2].left);
    if (ours != shown)
      failures++;
    press(a, 35);                       /* SST */
    press(a, 3);
  }
  np_close(a);
}

/* A list of `rows` lines from `top`, the line `current` among them: the steps in
 * order, and nothing past the end. */
static void listed(np_app *a, const np_hp41_listing *listing, int steps, int top, int current, int rows) {
  if (a->dm41->row != current - top) {
    fprintf(stderr, "line %d: row %d, expected %d\n", current, a->dm41->row, current - top);
    failures++;
    return;
  }
  CHECK(!a->dm41->blank);
  for (int row = 0; row < rows; row++) {
    if (row == a->dm41->row)
      continue;
    np_dm41_line want;
    if (top + row <= steps)
      np_dm41_step_line(top + row, &listing->step[top + row - 1], &want);
    else
      np_dm41_alpha_line("", &want);
    CHECK(!memcmp(&want, &a->dm41->line[row], sizeof want));
  }
}

/* Every line of a program of many kinds of step: np_dm41_program_line must light the
 * segments the ROM shows in PRGM mode, and the views above the current line must be
 * the lines before it. */
static void program_display(const char *kml) {
  static const char text[] =
      "LBL \"TEST\"\n12.5\nE3\n-7 E-2\n\"HELLO, W.\"\n>\"MORE:\"\nASTO 01\nSTO IND 05\nRCL IND X\n"
      "XEQ \"SUB\"\nGTO 01\nLBL 01\nLBL A\nXEQ IND Y\nGTO IND 07\nFS?C 11\n\xce\xa3+\nX<>Y\nX\xe2\x89\xa0" "0?\n"
      "1/X\n10\xe2\x86\x91X\nR-D\nSIN\nCL\xce\xa3\nR\xe2\x86\x91\nFIX 4\nTONE 8\nPI\nLASTX\nX\xe2\x86\x91" "2\nY\xe2\x86\x91X\n"
      "AVIEW\nPROMPT\nENTER\xe2\x86\x91\nST+ 12\nST/ IND Z\n\xce\xa3REG 20\nX<> M\nCF IND 03\n\xce\xa3-\n%CH\nP-R\n"
      "CHS\n*\n/\nX<=Y?\nX>Y?\n"
      "\"\\x00\\x06\\x09\\x01\\x1d\\x7e\"\n>\"\\x04\\x05\\x0c\\x5e\\x7f\"\n\".AB[`~f\"\n"
      "X=NN?\nX\xe2\x89\xa0NN?\nX<=NN?\n\xce\xa3REG?\nATOX\nST+10\nEND\n";
  np_app *a = np_open(kml);
  CHECK(a);
  press(a, ON);
  press(a, BACK);
  char error[256] = "";
  if (!np_progmem_import_catalog(a, 0, text, error, sizeof error)) {
    fprintf(stderr, "import: %s\n", error);
    exit(1);
  }
  static np_hp41_listing listing;
  int steps = np_hp41_read_program(a, 0, &listing);
  CHECK(steps > 40);
  press(a, 3);                                             /* PRGM */
  press(a, 31); press(a, 34); press(a, 83); press(a, 82); press(a, 82); press(a, 82);   /* GTO .000 */
  CHECK(a->dm41->view == NP_DM41_STACK);
  /* six lines by default; step 00, the calculator's own line, tops the list */
  CHECK(a->dm41->program_view == NP_DM41_SIX);
  a->dm41->read = false;
  np_dm41_refresh(a);
  CHECK(a->dm41->row == 0 && !a->dm41->blank);
  CHECK(a->dm41->view == NP_DM41_STACK);
  for (int n = 1; n <= steps; n++) {
    press(a, 35);                                          /* SST */
    for (int i = 0; i < 4; i++)
      np_tick(a, 0.05);
    np_dm41_line line;
    np_dm41_step_line(n, &listing.step[n - 1], &line);
    uint32_t lit[NP_DM41_COLS];
    CHECK(np_dm41_segments(a, &line, lit));
    for (int i = 0; i < NP_DM41_COLS; i++)
      if (((uint32_t)a->display[i] & ~(uint32_t)SEGMENT_ANN) != lit[i]) {
        const char *shown = np_display_text(a);
        fprintf(stderr, "line %d [%s]: the ROM shows \"%s\", cell %d %05x, ours %05x\n", n,
                listing.step[n - 1].display, shown ? shown : "", i, (unsigned)a->display[i], lit[i]);
        failures++;
        break;
      }
    a->dm41->read = false;
    np_dm41_refresh(a);
    CHECK(a->dm41->program);
    /* from step 01 the list stands still while the current line moves down it,
     * and then follows it */
    listed(a, &listing, steps, n <= 6 ? 1 : n - 5, n, 6);
  }
  /* back up: the line moves up the list, which follows once it is at the top */
  for (int n = steps - 1; n >= steps - 8; n--) {
    press(a, 31); press(a, 35);                            /* BST */
    for (int i = 0; i < 4; i++)
      np_tick(a, 0.05);
    a->dm41->read = false;
    np_dm41_refresh(a);
    listed(a, &listing, steps, n >= steps - 5 ? steps - 5 : n, n, 6);
  }
  /* eight lines keep the first and show more below, as on the DM41X */
  np_dm41_next_view(a);
  a->dm41->read = false;
  np_dm41_refresh(a);
  listed(a, &listing, steps, steps - 8, steps - 8, 8);
  np_dm41_set_views(a->dm41, NP_DM41_VIEWS * NP_DM41_SIX);
  for (int n = 0; n < 8; n++)
    press(a, 35);
  for (int i = 0; i < 4; i++)
    np_tick(a, 0.05);
  a->dm41->read = false;
  np_dm41_refresh(a);
  CHECK(!strcmp(a->dm41->info[0].left, "Program: TEST"));
  /* DISP: eight lines, one, four, and six again */
  static const np_dm41_program_view order[] = {NP_DM41_EIGHT, NP_DM41_ONE, NP_DM41_FOUR, NP_DM41_SIX};
  static const int rows_of[] = {8, 0, 4, 6};
  np_render(a);
  size_t size = (size_t)a->width * a->height * sizeof *a->pixels;
  uint32_t *six = malloc(size);
  memcpy(six, a->pixels, size);
  for (int v = 0; v < 4; v++) {
    np_dm41_next_view(a);
    a->dm41->read = false;
    np_dm41_refresh(a);
    np_render(a);
    CHECK(a->dm41->program_view == order[v] && np_dm41_multiline(a) == (order[v] != NP_DM41_ONE));
    if (order[v] != NP_DM41_SIX)            /* four lines may have scrolled the list */
      CHECK(memcmp(six, a->pixels, size));
    if (rows_of[v]) {
      CHECK(!a->dm41->blank && a->dm41->row < rows_of[v]);
    } else {                                               /* Alpha, empty: BLANK */
      CHECK(!strncmp(a->dm41->info[2].left, "Program: TEST", 13));
      CHECK(!strncmp(a->dm41->line[NP_DM41_LINES - 1].text, "BLANK ", 6) &&
            a->dm41->blank == 1u << (NP_DM41_LINES - 1));
    }
  }
  free(six);
  /* a command half keyed at line 003 takes the next row, and the step it pushes
   * down is not also 004 */
  press(a, 31); press(a, 34); press(a, 83); press(a, 82); press(a, 82); press(a, 82);
  for (int n = 0; n < 3; n++) {
    press(a, 35);
    for (int i = 0; i < 4; i++)
      np_tick(a, 0.05);
    a->dm41->read = false;
    np_dm41_refresh(a);
  }
  CHECK(a->dm41->row == 2);
  press(a, 32);                                            /* XEQ _ _ */
  for (int i = 0; i < 4; i++)
    np_tick(a, 0.05);
  a->dm41->read = false;
  np_dm41_refresh(a);
  np_dm41_line third, pushed;
  np_dm41_step_line(3, &listing.step[2], &third);
  np_dm41_step_line(5, &listing.step[3], &pushed);
  CHECK(atoi(np_display_text(a)) == 4 && a->dm41->row == 3);
  CHECK(!memcmp(&third, &a->dm41->line[2], sizeof third) && !memcmp(&pushed, &a->dm41->line[4], sizeof pushed));
  press(a, BACK);
  press(a, 3);
  np_tick(a, 0.05);
  CHECK(!a->dm41->program);
  np_close(a);
}

/* A conventional display font repaints the digits, on every screen of the face,
 * and the HP-41 font brings the segments back exactly. */
/* Every byte Alpha can hold: the line shows it as the ROM's AVIEW does. */
static void alpha_bytes(const char *kml) {
  static const uint8_t program[] = {0xc0, 0, 0xf3, 0, 'A', 'V', 0x7e, 0xc0, 0, 0x0d};  /* AVIEW */
  np_app *a = np_open(kml);
  CHECK(a);
  press(a, ON);
  press(a, BACK);
  CHECK(np_hp41_import_raw_bytes(a, program, sizeof program));
  unsigned wrong = 0;
  for (unsigned byte = 1; byte < 256; byte++) {
    uint64_t m = (uint64_t)'A' << 8 | byte;
    CHECK(sim_write_ram(a->sim, 5, &m));
    xeq(a, "AV");
    char text[] = {'A', (char)byte, 0};
    np_dm41_line line;
    np_dm41_alpha_line(text, &line);
    uint32_t lit[NP_DM41_COLS];
    CHECK(np_dm41_segments(a, &line, lit));
    for (int i = 0; i < NP_DM41_COLS; i++)
      if (((uint32_t)a->display[i] & ~(uint32_t)SEGMENT_ANN) != lit[i] ||
          np_hp41_live_code(a, i) != np_dm41_code(line.text[i])) {   /* [ and C differ here only */
        if (wrong++ < 10)
          fprintf(stderr, "Alpha byte %02x: cell %d ROM %05x, ours %05x\n", byte, i,
                  (unsigned)a->display[i], lit[i]);
        break;
      }
  }
  CHECK(!wrong);
  /* The lettering follows the code where two characters have the same segments. */
  np_hp41_set_font(a, 1);
  size_t size = (size_t)a->width * a->height * sizeof *a->pixels;
  uint32_t *bracket = malloc(size);
  uint64_t m = '[';
  CHECK(sim_write_ram(a->sim, 5, &m));
  xeq(a, "AV");
  np_render(a);
  memcpy(bracket, a->pixels, size);
  m = 'C';
  CHECK(sim_write_ram(a->sim, 5, &m));
  xeq(a, "AV");
  np_render(a);
  CHECK(memcmp(bracket, a->pixels, size));
  free(bracket);
  np_hp41_set_font(a, 0);
  np_close(a);
}

/* The codes the character table gives the same character as another. */
static bool same_character(int a, int b) {
  static const unsigned char pairs[][2] = {
      {0x46, 0x56}, {0x47, 0x60}, {0x48, 0x58}, {0x49, 0x59}, {0x4a, 0x5a}, {0x4b, 0x5b}, {0x4c, 0x5c},
      {0x4d, 0x5d}, {0x4f, 0x5f}, {0x41, 0x61}, {0x42, 0x62}, {0x43, 0x63}, {0x44, 0x64}, {0x45, 0x65},
      {0x4e, 0x7e}, {0x40, 0x7f}};
  for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++)
    if ((pairs[i][0] == a && pairs[i][1] == b) || (pairs[i][0] == b && pairs[i][1] == a))
      return true;
  return false;
}

/* Every character the display can show, in every conventional lettering:
 * something is drawn, and two different characters never come out alike, even
 * those the HP-41's own shapes do not tell apart ([ and C, v and w). */
static void every_character(np_app *a) {
  const segment_bitmap_t *generator = calcdef_get_char_gen(sim_get_calcdef(a->sim), (char *)"coconut_lcd_0");
  size_t size = (size_t)a->width * a->height * sizeof *a->pixels;
  uint32_t *drawn[128], *keep = malloc(size);
  memcpy(keep, a->pixels, size);
  int pitch = a->kml->digit_pitch > 0 ? a->kml->digit_pitch : a->kml->digit_size.width;
  int w = a->kml->digit_size.width * 3, h = a->kml->digit_size.height * 2;
  for (int font = 1; font <= 3; font++) {
    np_hp41_set_font(a, font);
    for (int code = 0; code < 128; code++) {
      memset(a->pixels, 0xff, size);
      bool lettered = np_hp41_font_cell(a, a->segment_coverage, (uint32_t)generator[code], code, w / 3, h / 4,
                                        pitch, 0xff000000u);
      /* the geese, the all-segments character and the hangman figures are the display's own */
      if (code == 0x2c || code == 0x2e || code == 0x3a || code == 0x54 || (code >= 0x48 && code <= 0x4b))
        CHECK(!lettered);
      if (!lettered)
        np_segment_coverage_draw(a->segment_coverage, (uint32_t)generator[code], a->pixels, a->width,
                                 a->height, w / 3, h / 4, 0xff000000u);
      drawn[code] = malloc((size_t)w * h * sizeof **drawn);
      bool ink = false;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          drawn[code][y * w + x] = a->pixels[y * a->width + x];
          ink |= (drawn[code][y * w + x] & 0xffffff) != 0xffffff;
        }
      CHECK(ink == (generator[code] != 0));
      for (int other = 0; other < code; other++)
        if (!same_character(other, code) &&
            !memcmp(drawn[other], drawn[code], (size_t)w * h * sizeof **drawn)) {
          fprintf(stderr, "%s: codes %02x and %02x look the same\n", np_hp41_font_name(font), other, code);
          failures++;
          break;
        }
    }
    for (int code = 0; code < 128; code++)
      free(drawn[code]);
  }
  np_hp41_set_font(a, 0);
  memcpy(a->pixels, keep, size);
  free(keep);
}

/* F8 is DISP on the DM Style face, and nothing on the plain 41CX. */
static void disp_from_keyboard(const char *kml, const char *plain) {
  np_app *a = np_open(kml);
  CHECK(a && a->dm41);
  np_dm41_set_views(a->dm41, NP_DM41_XA);
  CHECK(np_blank(a));
  np_key_identity(a, 1, 0x1008, true);
  np_key_identity(a, 1, 0x1008, true);                     /* auto-repeat steps once */
  np_key_identity(a, 1, 0x1008, false);
  np_dm41_view after = a->dm41->view;
  CHECK(after == NP_DM41_XY && np_used(a) && np_changed(a));
  int hosts[8];
  unsigned n = np_key_bindings(a, NP_DM41_KEY_DISP, hosts, 8);
  CHECK(n == 1 && hosts[0] == 0x1008);                     /* Show Keyboard Mappings */
  char help[4096];
  np_keyboard_help(a, 0, help, sizeof help);
  CHECK(strstr(help, "DISP\tF8\n"));
  np_close(a);
  a = np_open(plain);
  CHECK(a && !np_host_key_mapped(a, 0x1008));
  np_keyboard_help(a, 0, help, sizeof help);
  CHECK(!strstr(help, "DISP\t"));
  np_close(a);
}

static void display_font(const char *kml) {
  np_app *a = np_open(kml);
  CHECK(a);
  press(a, ON);
  press(a, BACK);
  press(a, 72);                                            /* 1 */
  np_tick(a, 0.1);
  CHECK(np_hp41_font_applies(a) && np_hp41_font() == 0);
  CHECK(np_hp41_font_find("HP-41") == 0 && np_hp41_font_find("JetBrains Mono") > 0);
  CHECK(np_hp41_font_find("no such font") < 0 && !np_hp41_font_name(4));
  np_render(a);
  size_t size = (size_t)a->width * a->height * sizeof *a->pixels;
  uint32_t *segments = malloc(size);
  memcpy(segments, a->pixels, size);
  for (int font = 1; font <= 3; font++) {
    np_hp41_set_font(a, font);
    CHECK(np_hp41_font() == font && a->dirty);
    np_render(a);
    CHECK(memcmp(segments, a->pixels, size));
  }
  np_hp41_set_font(a, 99);
  CHECK(np_hp41_font() == 3);
  np_hp41_set_font(a, 0);
  np_render(a);
  CHECK(!memcmp(segments, a->pixels, size));
  free(segments);
  every_character(a);
  np_close(a);
}

/* The status line's printer mode is the 82143A's switch as soon as it is moved:
 * the calculator's flags 15 and 16 do not follow it until it uses the printer. */
static void printer_switch(const char *kml, const char *module) {
  np_app *a = np_open(kml);
  CHECK(a);
  press(a, ON);
  press(a, BACK);
  CHECK(np_module_load(a, module));
  for (int i = 0; i < 20; i++)
    np_tick(a, 0.05);
  press(a, BACK);
  np_dm41_next_view(a);                                    /* XA */
  np_dm41_refresh(a);
  CHECK(!strcmp(a->dm41->info[2].right, "PRN: MAN"));
  static const struct { int mode; const char *shown; } set[] = {
      {PRINTER_MODE_NORM, "PRN: NRM"}, {PRINTER_MODE_TRACE, "PRN: TRA"}, {PRINTER_MODE_MAN, "PRN: MAN"}};
  for (int i = 0; i < 3; i++) {
    CHECK(np_printer_mode(a, set[i].mode) == set[i].mode);  /* what Tools does */
    np_dm41_refresh(a);                                     /* no key, no forced reading */
    if (strcmp(a->dm41->info[2].right, set[i].shown)) {
      fprintf(stderr, "printer switch %d: status says \"%s\"\n", set[i].mode, a->dm41->info[2].right);
      failures++;
    }
  }
  np_close(a);
}

/* DISP's views come back with the calculator's state. */
static void remembered_views(const char *kml) {
  const char *path = "dm41-views.xml";
  np_app *a = np_open(kml);
  CHECK(a);
  press(a, ON);
  press(a, BACK);
  np_dm41_next_view(a);
  np_dm41_next_view(a);                                    /* XY */
  press(a, 3);
  np_dm41_next_view(a);                                    /* PRGM: eight lines */
  press(a, 3);
  CHECK(np_state_save(a, path));
  np_close(a);
  a = np_open(kml);
  CHECK(a && a->dm41->view == NP_DM41_STACK);
  CHECK(np_state_restore(a, path));
  CHECK(a->dm41->view == NP_DM41_XY && a->dm41->program_view == NP_DM41_EIGHT);
  np_close(a);
  remove(path);
}

/* Choosing the variant on a running calculator (View > Variant) must give the
 * same picture as opening it, and back again. */
static void chosen_as_variant(const char *plain, const char *kml) {
  char error[256] = "";
  np_app *direct = np_open(kml), *a = np_open(plain);
  CHECK(direct && a && !a->dm41);
  np_app *both[2] = {direct, a};
  for (int i = 0; i < 2; i++) {
    press(both[i], ON);
    press(both[i], BACK);
    press(both[i], 72);                                    /* 1, ENTER, 2 */
    press(both[i], 41);
    press(both[i], 73);
  }
  size_t plain_size = (size_t)a->width * a->height * sizeof *a->pixels;
  uint32_t *before = malloc(plain_size);
  np_render(a);
  memcpy(before, a->pixels, plain_size);
  if (!np_select_skin(a, kml, error, sizeof error)) {
    fprintf(stderr, "variant: %s\n", error);
    exit(1);
  }
  for (int i = 0; i < 2; i++)
    for (int t = 0; t < 10; t++)
      np_tick(both[i], 0.05);
  CHECK(a->dm41);
  if (a->dm41) {
    CHECK(a->dm41->line[NP_DM41_LINES - 1].text[1] == '1' &&
          a->dm41->line[NP_DM41_LINES - 1].mark[1] == '.');      /* Y: 1.0000 */
    np_render(a);
    np_render(direct);
    CHECK(a->width == direct->width && a->height == direct->height);
    CHECK(!memcmp(a->pixels, direct->pixels, (size_t)a->width * a->height * sizeof *a->pixels));
    np_dm41_next_view(a);
    np_dm41_next_view(a);
  }
  CHECK(np_select_skin(a, plain, error, sizeof error) && !a->dm41);
  a->dirty = true;
  np_render(a);
  CHECK(!memcmp(before, a->pixels, plain_size));
  CHECK(np_select_skin(a, kml, error, sizeof error) && a->dm41 && a->dm41->view == NP_DM41_XY);
  free(before);
  np_close(direct);
  np_close(a);
}

int main(int argc, char **argv) {
  CHECK(argc == 4);
  np_app *app = np_open(argv[1]);
  if (!app) {
    fprintf(stderr, "%s: %s\n", argv[1], np_open_error());
    return 1;
  }
  press(app, ON);
  press(app, BACK);
  static const char *const mantissa[] = {
      "1000000000", "1234567890", "9999999999", "5000000000", "4999999999",
      "9999500000", "3141592654", "2000000005"};
  static const int exponent[] = {0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 37, 99,
                                 -1, -2, -3, -4, -5, -6, -9, -10, -11, -38, -99};
  for (size_t m = 0; m < sizeof mantissa / sizeof *mantissa; m++)
    for (size_t e = 0; e < sizeof exponent / sizeof *exponent; e++)
      for (int notation = 0; notation < 3; notation++)
        for (int places = 0; places <= 9; places++)
          check(app, number((m + e) & 1, mantissa[m], exponent[e]), places, notation,
                (m + e + (size_t)places) % 7 != 0, (e + (size_t)places) % 5 != 0);
  check(app, number(false, "0000000000", 0), 4, 1, true, true);
  check(app, number(false, "0000000000", 0), 4, 0, true, true);
  check(app, number(false, "0000000000", 0), 0, 2, true, true);
  /* an alpha string in X */
  check(app, UINT64_C(0x100000424c414e), 4, 1, true, true);
  printf("%u values, %u differ from the ROM\n", checked, failures);
  /* A frontend that only ticks and paints a dirty app still gets the lines. */
  uint64_t y = number(false, "3400000000", 1);
  app->dm41->read = false;
  memset(app->dm41->line, 0, sizeof app->dm41->line);
  CHECK(sim_write_ram(app->sim, 2, &y));
  app->dirty = false;
  np_tick(app, 0.02);
  CHECK(app->dirty);
  CHECK(app->dm41->line[NP_DM41_LINES - 1].text[1] == '3');
  np_close(app);
  system_information(argv[1]);
  program_display(argv[1]);
  alpha_bytes(argv[1]);
  display_font(argv[1]);
  disp_from_keyboard(argv[1], argv[2]);
  remembered_views(argv[1]);
  chosen_as_variant(argv[2], argv[1]);
  printer_switch(argv[1], argv[3]);
  return failures != 0;
}
