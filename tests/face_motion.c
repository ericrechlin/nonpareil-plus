/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Turned text ("angle") and a key's own items moving with it ("cap").
 *   face-motion-test FONT.ttf */
#include "face.h"
#include "face_raster.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 200
#define H 200
static int failed;
static char error[512];

#define CHECK(ok, what) do { if (!(ok)) { printf("FAIL %s (line %d) %s\n", what, __LINE__, error); failed = 1; } } while (0)

static np_face *load(const char *body) {
  FILE *out = fopen("motion.face", "wb");
  if (!out) exit(2);
  fprintf(out, "face 1\nsize %d %d\nfont regular \"font.ttf\"\nbackground #000000\n"
               "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\n%s%s", W, H,
          strncmp(body, "key ", 4) ? "key 99 0 190 5 5\n" : "", body);
  if (fclose(out)) exit(2);
  error[0] = 0;
  return np_face_load("motion.face", error, sizeof error);
}

/* The whole face, or with code >= 0 the face with that key's tile (its cover) painted pressed over it. */
static bool picture(const char *body, int code, uint32_t *px) {
  np_face *f = load(body);
  np_face_layout L;
  bool ok = f && np_face_resolve(f, W, H, &L) && np_face_paint(f, &L, px);
  int k;
  for (k = 0; ok && code >= 0 && k < L.key_count; k++) {
    np_face_box b = L.key_cover[k];
    uint32_t *tile;
    int x, y;
    if (L.key_code[k] != code) continue;
    tile = malloc((size_t)b.w * b.h * sizeof *tile);
    ok = tile && np_face_paint_key(f, &L, code, b, tile);
    for (y = 0; ok && y < b.h; y++)
      for (x = 0; x < b.w; x++)
        px[(y + b.y) * W + x + b.x] = tile[y * b.w + x];
    free(tile);
  }
  if (f) { if (ok) np_face_layout_free(&L); np_face_free(f); }
  return ok;
}

static bool same(const char *a, int code_a, const char *b, int code_b) {
  static uint32_t pa[W * H], pb[W * H];
  return picture(a, code_a, pa) && picture(b, code_b, pb) && !memcmp(pa, pb, sizeof pa);
}

/* The ink box of the face's one text. */
static bool ink(const char *body, double box[4]) {
  np_face *f = load(body);
  np_face_layout L;
  const np_face_draw *d = NULL;
  size_t i;
  bool ok;
  if (!f || !np_face_resolve(f, W, H, &L)) return false;
  for (i = 0; i < L.draw_count; i++)
    if (L.draw[i].kind == NP_FACE_TEXT) d = &L.draw[i];
  ok = d && np_face_text_inks(f, &d, 1, box);
  np_face_layout_free(&L);
  np_face_free(f);
  return ok;
}

/* The mean difference of the green channel over the pixels either picture has ink on. */
static double difference(const char *a, const char *b) {
  static uint32_t pa[W * H], pb[W * H];
  double sum = 0;
  int i, n = 0;
  if (!picture(a, -1, pa) || !picture(b, -1, pb)) return 255;
  for (i = 0; i < W * H; i++) {
    int x = pa[i] >> 8 & 255, y = pb[i] >> 8 & 255;
    if (x || y) { sum += abs(x - y); n++; }
  }
  return n ? sum / n : 255;
}

static double amount(const char *body) {   /* total ink */
  static uint32_t px[W * H];
  double sum = 0;
  int i;
  if (!picture(body, -1, px)) return 0;
  for (i = 0; i < W * H; i++) sum += px[i] >> 8 & 255;
  return sum;
}

static void turned_text(void) {
  static const char *bad[] = {"angle 361", "angle -361", "angle x", "angle", "angle 10 angle 10",
                              "angle 10 yscale 1", "angle 10 bold"};
  double level[4], quarter[4], half[4], wide, tall;
  char line[256];
  size_t i;
  CHECK(same("text 100 100 40 #ffffff center \"AVg\"\n", -1,
             "text 100 100 40 #ffffff center angle 0 \"AVg\"\n", -1), "angle 0 is level text, byte for byte");
  CHECK(ink("text 100 100 40 #ffffff left \"AVg\"\n", level), "level ink");
  CHECK(ink("text 100 100 40 #ffffff left angle 90 \"AVg\"\n", quarter), "quarter-turn ink");
  CHECK(ink("text 100 100 40 #ffffff left angle 180 \"AVg\"\n", half), "half-turn ink");
  wide = level[2] - level[0];
  tall = level[3] - level[1];
  /* clockwise about (100, 100): what was right of the anchor goes below it */
  CHECK(fabs((quarter[2] - quarter[0]) - tall) <= 1 && fabs((quarter[3] - quarter[1]) - wide) <= 1, "quarter turn swaps the sides");
  CHECK(fabs(quarter[1] - (100 + (level[0] - 100))) <= 1 && quarter[3] > 100 + wide / 2, "quarter turn goes down");
  CHECK(fabs(quarter[2] - (100 - (level[1] - 100))) <= 1, "quarter turn: the capitals' top to the right");
  CHECK(fabs(half[0] - (200 - level[2])) <= 1 && fabs(half[3] - (200 - level[1])) <= 1, "half turn mirrors about the anchor");
  CHECK(ink("text 100 100 40 #ffffff right angle 90 \"AVg\"\n", quarter) && quarter[3] <= 101 && quarter[1] < 100 - wide / 2,
        "right-aligned text ends at its anchor");
  /* the outlines lie where the level glyphs do (kerning, alignment, weights, composed signs) */
  CHECK(difference("text 100 100 40 #ffffff center \"AVg.\"\n", "text 100 100 40 #ffffff center angle 0.001 \"AVg.\"\n") < 16,
        "outlines match the level glyphs");
  CHECK(difference("text 100 100 12 #ffffff center \"AVg.\"\n", "text 100 100 12 #ffffff center angle 0.001 \"AVg.\"\n") < 40,
        "small outlines match the level glyphs");
  CHECK(amount("text 100 100 40 #ffffff center angle 33 \"AVg\"\n") > 0.9 * amount("text 100 100 40 #ffffff center \"AVg\"\n") &&
        amount("text 100 100 40 #ffffff center angle 33 \"AVg\"\n") < 1.1 * amount("text 100 100 40 #ffffff center \"AVg\"\n"),
        "a turned text has the same ink");
  {
    np_face *f = load("text 100 100 40 #ffffff center bold yscale 1.5 angle -12.5 uniform 100 100 \"AV\"\n");
    CHECK(f != NULL, "angle after weight and yscale, before uniform");
    np_face_free(f);
  }
  for (i = 0; i < sizeof bad / sizeof *bad; i++) {
    np_face *f;
    snprintf(line, sizeof line, "text 100 100 40 #ffffff center %s \"A\"\n", bad[i]);
    f = load(line);
    CHECK(!f, bad[i]);
    np_face_free(f);
  }
}

#define KEYS "key 1 60 60 40 40 cover 40 40 80 80 travel 0 -4\nkey 2 110 60 20 40 cover 40 40 90 80 travel -5 0\n" \
             "key 3 140 60 20 40 cover 40 40 130 80 travel 5 0\nkey 4 60 110 40 20 cover 40 40 80 100 travel 0 6\n"
#define CAP(x, y) "rect " #x " " #y " 20 16 fill #ff8000 radius 3\n"

static void moving_keys(void) {
  static const struct { int code; const char *moved; } way[] = {
      {1, KEYS "rect 60 60 30 30 fill #404040\n" CAP(65, 61) "path #00ff00 M 70 66 L 80 66 L 75 72\ntext 75 76 10 #ffffff center angle 20 \"A\"\n"},
      {2, KEYS "rect 60 60 30 30 fill #404040\n" CAP(60, 65) "path #00ff00 M 65 70 L 75 70 L 70 76\ntext 70 80 10 #ffffff center angle 20 \"A\"\n"},
      {3, KEYS "rect 60 60 30 30 fill #404040\n" CAP(70, 65) "path #00ff00 M 75 70 L 85 70 L 80 76\ntext 80 80 10 #ffffff center angle 20 \"A\"\n"},
      {4, KEYS "rect 60 60 30 30 fill #404040\n" CAP(65, 71) "path #00ff00 M 70 76 L 80 76 L 75 82\ntext 75 86 10 #ffffff center angle 20 \"A\"\n"}};
  static const char *cap = KEYS "rect 60 60 30 30 fill #404040\ncap 1,2,3,4 " CAP(65, 65)
                           "cap 1,2,3,4 path #00ff00 M 70 70 L 80 70 L 75 76\n"
                           "cap 1,2,3,4 text 75 80 10 #ffffff center angle 20 \"A\"\n";
  static const char *bad[] = {
      "cap 9 " CAP(65, 65), "cap 1,1 " CAP(65, 65), "cap 1,2,3,4,5 " CAP(65, 65), "cap , " CAP(65, 65),
      "cap 1, " CAP(65, 65), "cap one " CAP(65, 65), "cap 1 " CAP(44, 41) /* moved out of the cover */,
      "cap 1 " CAP(30, 65), "cap 1 when key 1 0 " CAP(65, 65), "cap 1 cap 2 " CAP(65, 65), "cap \"1\" " CAP(65, 65),
      "cap 1 key 7 0 0 5 5\n"};
  char body[1024];
  size_t i;
  np_face *f;
  bool down = false;
  int code = 0;
  CHECK(same(cap, -1, way[0].moved, -1) == false, "the moved picture differs from the resting one");
  for (i = 0; i < sizeof way / sizeof *way; i++) {
    /* at rest the cap is where it is written; pressed, the key's tile is the face with it moved */
    CHECK(same(cap, way[i].code, way[i].moved, -1), "a cap moves by its key's travel");
  }
  /* one key, against the two "when key" copies it replaces */
  CHECK(same(KEYS "cap 1 " CAP(65, 65), -1, KEYS "when key 1 0 " CAP(65, 65) "when key 1 1 " CAP(65, 65), -1) &&
        same(KEYS "cap 1 " CAP(65, 65), 1, KEYS "when key 1 0 " CAP(65, 65) "when key 1 1 " CAP(65, 65), 1),
        "cap equals a copy for each state");
  f = load(KEYS "cap 2 " CAP(65, 65));
  CHECK(f && np_face_key(f, 1, &code, &down) && code == 2 && down, "a key with a cap is drawn pressed");
  CHECK(f && np_face_key(f, 0, &code, &down) && code == 1 && !down, "a key without is not");
  np_face_free(f);
  for (i = 0; i < sizeof bad / sizeof *bad; i++) {
    snprintf(body, sizeof body, KEYS "%s", bad[i]);
    f = load(body);
    CHECK(!f, bad[i]);
    np_face_free(f);
  }
  f = load("key 1 60 60 40 40\ncap 1 " CAP(65, 65));
  CHECK(!f, "a cap needs a redraw area");
  np_face_free(f);
}

int main(int argc, char **argv) {
  FILE *in, *out;
  int c;
  if (argc != 2) return 2;
  /* The face names its font beside itself: copy it into the working folder. */
  in = fopen(argv[1], "rb"), out = fopen("font.ttf", "wb");
  if (!in || !out) return 2;
  while ((c = fgetc(in)) != EOF) fputc(c, out);
  if (fclose(in) || fclose(out)) return 2;
  turned_text();
  moving_keys();
  if (!failed) printf("PASS turned text and moving caps\n");
  return failed;
}
