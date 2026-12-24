/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The right side of the DM Style glass: the three rows,
 *
 *   f g     C      PRGM
 *   GRAD           USER
 *   D.MY           BEGIN
 *
 * on every Voyager and at every size, whole, and which of them each model's ROM lights.
 *
 *   np-dm-annunciators-test <build/all-calculators> */
#include "dm_keys.h"
#include "app.h"
#include "face_raster.h"
#include "firmware.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { \
  if (!(c)) { \
    fprintf(stderr, "%s:%d: %s: ", __FILE__, __LINE__, #c); \
    fprintf(stderr, __VA_ARGS__); \
    fputc('\n', stderr); \
    failures++; \
  } \
} while (0)

/* The annunciators of the five faces, by number. */
enum { STAR = 1, USER, F, G, BEGIN, G_RAD, RAD, DMY, C, PRGM };
static const int all[] = {STAR, USER, F, G, BEGIN, G_RAD, RAD, DMY, C, PRGM};
static const char *const name[] = {"", "*", "USER", "f", "g", "BEGIN", "G", "RAD", "D.MY", "C", "PRGM"};

/* An annunciator's box, relative to the glass. */
static np_face_box box(const np_app *a, int n) {
  const kml_annunciator_t *an = a->kml->annunciator[n];
  return an ? (np_face_box){an->offset.x, an->offset.y, an->size.width, an->size.height}
            : (np_face_box){-1, -1, 0, 0};
}
#define RIGHT(b) ((b).x + (b).w)
#define BOTTOM(b) ((b).y + (b).h)
#define MIDDLE(b) ((b).y + (b).h / 2.0)

static void check_face(const np_app *a, const char *what) {
  for (size_t i = 0; i < sizeof all / sizeof all[0]; i++)
    CHECK(box(a, all[i]).w > 0, "%s: the face has no annunciator %s", what, name[all[i]]);
  np_face_box f = box(a, F), g = box(a, G), c = box(a, C), prgm = box(a, PRGM);
  np_face_box grad = box(a, G_RAD), rad = box(a, RAD), user = box(a, USER);
  np_face_box dmy = box(a, DMY), begin = box(a, BEGIN), star = box(a, STAR);
  int width = a->kml->display_size.width, height = a->kml->display_size.height;
  int matrix_right = a->dm_matrix.x + np_dm_painted_width(a->dm_matrix.w) - a->kml->display_offset.x;
  for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
    np_face_box b = box(a, all[i]);
    CHECK(b.x >= matrix_right && b.y >= 0 && RIGHT(b) <= width && BOTTOM(b) <= height,
          "%s: %s outside the right side of the glass (%d,%d %dx%d; matrix ends at %d, glass %dx%d)",
          what, name[all[i]], b.x, b.y, b.w, b.h, matrix_right, width, height);
  }
  /* Three rows, as sketched. */
  CHECK(fabs(MIDDLE(f) - MIDDLE(g)) <= 1 && fabs(MIDDLE(f) - MIDDLE(c)) <= 1 &&
            fabs(MIDDLE(f) - MIDDLE(prgm)) <= 1, "%s: f, g, C and PRGM are not on one row", what);
  CHECK(fabs(MIDDLE(grad) - MIDDLE(rad)) <= 1 && fabs(MIDDLE(grad) - MIDDLE(user)) <= 1,
        "%s: GRAD and USER are not on one row", what);
  CHECK(fabs(MIDDLE(dmy) - MIDDLE(begin)) <= 1, "%s: D.MY and BEGIN are not on one row", what);
  CHECK(MIDDLE(f) < MIDDLE(grad) && MIDDLE(grad) < MIDDLE(dmy) &&
            MIDDLE(grad) - MIDDLE(f) >= 0.8 * f.h && MIDDLE(dmy) - MIDDLE(grad) >= 0.8 * f.h,
        "%s: the rows are not f g C PRGM over GRAD USER over D.MY, apart", what);
  /* Along each row. */
  CHECK(RIGHT(f) <= g.x && RIGHT(g) <= c.x && RIGHT(c) <= prgm.x, "%s: f, g, C, PRGM are not in that order", what);
  CHECK(RIGHT(grad) >= rad.x - 1 && RIGHT(grad) <= rad.x + 4, "%s: G and RAD do not touch to read GRAD", what);
  CHECK(RIGHT(rad) <= star.x && RIGHT(star) <= user.x, "%s: *, USER do not follow GRAD", what);
  CHECK(RIGHT(dmy) <= begin.x, "%s: BEGIN does not follow D.MY", what);
  /* In columns: the first starts by the dot matrix, the last where PRGM starts. */
  CHECK(abs(f.x - grad.x) <= 2 && abs(f.x - dmy.x) <= 2, "%s: f, GRAD and D.MY do not start together", what);
  CHECK(abs(prgm.x - user.x) <= 1 && abs(prgm.x - begin.x) <= 1, "%s: PRGM, USER and BEGIN do not start together", what);
}

/* The text of every annunciator is whole in its box, and large enough to read: the
 * layout the app shows is np_face_layout_dm_display's, and holds the text's ink. */
static void check_ink(const np_app *a, const char *what) {
  np_face_layout layout;
  if (!np_face_resolve(a->face, a->width, a->height, &layout)) {
    CHECK(false, "%s: the face does not resolve", what);
    return;
  }
  np_face_layout_dm_display(a->face, &layout, a->magnify);
  for (int i = 0; i < layout.ann_count; i++) {
    int n = layout.ann_index[i];
    np_face_box b = layout.ann[i], shown = box(a, n), ink = {0, 0, 0, 0};
    CHECK(n > 0 && n <= PRGM && b.x == shown.x && b.y == shown.y && b.w == shown.w && b.h == shown.h,
          "%s: the app shows %s at (%d,%d %dx%d), the layout has (%d,%d %dx%d)",
          what, name[n], shown.x, shown.y, shown.w, shown.h, b.x, b.y, b.w, b.h);
    if (np_face_annunciator_ink(a->face, &layout, i, &ink) && ink.w > 0 && ink.h > 0) {
      CHECK(ink.x >= b.x && ink.y >= b.y && RIGHT(ink) <= RIGHT(b) && BOTTOM(ink) <= BOTTOM(b),
            "%s: the text of %s (%d,%d %dx%d) is cut by its box (%d,%d %dx%d)",
            what, name[n], ink.x, ink.y, ink.w, ink.h, b.x, b.y, b.w, b.h);
      /* A label in capitals fills at least two fifths of its row. */
      if (n != STAR && n != F && n != G)
        CHECK(ink.h * 5 >= b.h * 2, "%s: the text of %s is %d px tall in a %d px row", what, name[n], ink.h, b.h);
    } else {
      CHECK(false, "%s: no ink for %s", what, name[n]);
    }
  }
  np_face_layout_free(&layout);
}

/* The glass of the last render. */
static uint32_t *glass_copy(const np_app *a) {
  kml_t *k = a->kml;
  int width = k->display_size.width, height = k->display_size.height;
  uint32_t *copy = malloc((size_t)width * height * 4);
  if (copy)
    for (int y = 0; y < height; y++)
      memcpy(copy + (size_t)y * width, a->pixels + (size_t)(k->display_offset.y + y) * a->width + k->display_offset.x,
             (size_t)width * 4);
  return copy;
}

/* Pixels of the current render that differ from `reference` inside the box. */
static long differing(np_app *a, const uint32_t *reference, np_face_box b) {
  kml_t *k = a->kml;
  long n = 0;
  for (int y = b.y; y < BOTTOM(b); y++)
    for (int x = b.x; x < RIGHT(b); x++)
      n += a->pixels[(size_t)(k->display_offset.y + y) * a->width + k->display_offset.x + x] !=
           reference[(size_t)y * k->display_size.width + x];
  return n;
}

/* Each annunciator lit alone draws ink, in its box and nowhere else. */
static void check_lit(np_app *a, const char *what) {
  kml_t *k = a->kml;
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  CHECK(np_render(a), "%s: no render", what);
  uint32_t *off = glass_copy(a);
  CHECK(off != NULL, "%s: no memory", what);
  if (!off)
    return;
  for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
    int n = all[i];
    np_face_box b = box(a, n);
    memset(a->display, 0, sizeof a->display);
    a->display[n] = SEGMENT_ANN;
    a->dirty = true;
    CHECK(np_render(a), "%s: no render with %s lit", what, name[n]);
    long inside = differing(a, off, b);
    long everywhere = differing(a, off, (np_face_box){0, 0, k->display_size.width, k->display_size.height});
    CHECK(inside > 0, "%s: %s lit shows nothing", what, name[n]);
    CHECK(everywhere == inside, "%s: %s lit draws %ld pixels outside its box", what, name[n], everywhere - inside);
  }
  free(off);
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  np_render(a);
}

static void check_sizes(const char *root, const char *model) {
  static const struct { int w, h; const char *name; } sizes[] = {
      {1132, 700, "landscape"}, {475, 840, "portrait"}, {840, 520, "window"}, {1600, 1000, "large"}};
  char path[1024], what[64];
  snprintf(path, sizeof path, "%s/%s-dmstyle/%s.kml", root, model, model);
  np_app *a = np_open(path);
  CHECK(a && a->kml->dm_style && a->face, "%s: open %s: %s", model, path, np_open_error());
  if (!a)
    return;
  for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++)
    for (int magnify = 0; magnify < 2; magnify++) {
      snprintf(what, sizeof what, "%s %s%s", model, sizes[s].name, magnify ? " magnified" : "");
      CHECK(np_set_render_size(a, sizes[s].w, sizes[s].h), "%s: size refused", what);
      np_set_magnify(a, magnify);
      check_face(a, what);
      check_ink(a, what);
      check_lit(a, what);
    }
  np_close(a);
}

/* What lights an annunciator: the keys, then the annunciators that must be lit, exactly. */
struct lighting { const char *model; const int *keys; const int *lit; const char *what; };
static const int k_f[] = {42, 0}, k_g[] = {43, 0}, k_user[] = {42, 45, 0}, k_rad[] = {43, 18, 0};
static const int k_grd[] = {43, 19, 0}, k_beg[] = {43, 17, 0}, k_dmy[] = {43, 27, 0};
static const int k_c1[] = {42, 25, 0}, k_c2[] = {42, 30, 0};
static const int k_prgm_g[] = {43, 31, 0}, k_prgm_f[] = {42, 31, 0}, k_prgm_only[] = {43, 0};
static const int k_10c_deg[] = {42, 29, 0}, k_10c_torad[] = {42, 28, 0}, k_10c_sci[] = {42, 38, 0}, k_10c_fix[] = {42, 27, 0};
static const int l_none[] = {0}, l_f[] = {F, 0}, l_g[] = {G, 0}, l_user[] = {USER, 0};
static const int l_rad[] = {RAD, 0}, l_grad[] = {G_RAD, RAD, 0}, l_c[] = {C, 0}, l_begin[] = {BEGIN, 0};
static const int l_dmy[] = {DMY, 0}, l_prgm[] = {PRGM, 0};
static const struct lighting lighting[] = {
    /* HP-10C: one shift key, no g; f DEG and f ->RAD light what are G and RAD on the others. */
    {"10c", k_f, l_f, "f"}, {"10c", k_prgm_only, l_prgm, "P/R"}, {"10c", k_10c_deg, l_grad, "f DEG"},
    {"10c", k_10c_torad, l_rad, "f ->RAD"}, {"10c", k_user, l_none, "f RCL"}, {"10c", k_10c_sci, l_none, "f SCI"},
    {"10c", k_10c_fix, l_none, "f FIX"}, {"10c", k_c1, l_none, "f TAN"},
    /* HP-11C */
    {"11c", k_f, l_f, "f"}, {"11c", k_g, l_g, "g"}, {"11c", k_user, l_user, "f USER"},
    {"11c", k_rad, l_rad, "g RAD"}, {"11c", k_grd, l_grad, "g GRD"}, {"11c", k_prgm_g, l_prgm, "P/R"},
    {"11c", k_beg, l_none, "g 7"}, {"11c", k_dmy, l_none, "g 4"}, {"11c", k_c1, l_none, "f TAN"},
    /* HP-12C: no USER mode, no angle modes, no complex mode. */
    {"12c", k_f, l_f, "f"}, {"12c", k_g, l_g, "g"}, {"12c", k_beg, l_begin, "g BEG"},
    {"12c", k_dmy, l_dmy, "g D.MY"}, {"12c", k_prgm_f, l_prgm, "P/R"}, {"12c", k_user, l_none, "f RCL"},
    {"12c", k_rad, l_none, "g 8"}, {"12c", k_grd, l_none, "g 9"}, {"12c", k_c1, l_none, "f %T"},
    /* HP-15C */
    {"15c", k_f, l_f, "f"}, {"15c", k_g, l_g, "g"}, {"15c", k_user, l_user, "f USER"},
    {"15c", k_rad, l_rad, "g RAD"}, {"15c", k_grd, l_grad, "g GRD"}, {"15c", k_prgm_g, l_prgm, "P/R"},
    {"15c", k_c1, l_c, "f I (complex mode)"}, {"15c", k_c2, l_c, "f - (complex mode)"},
    {"15c", k_beg, l_none, "g 7"}, {"15c", k_dmy, l_none, "g 4"},
    /* HP-16C: no USER mode, no angle modes. */
    {"16c", k_f, l_f, "f"}, {"16c", k_g, l_g, "g"}, {"16c", k_prgm_g, l_prgm, "P/R"},
    {"16c", k_user, l_none, "f RCL"}, {"16c", k_rad, l_none, "g 8"}, {"16c", k_grd, l_none, "g 9"},
    {"16c", k_beg, l_none, "g 7"}, {"16c", k_dmy, l_none, "g 4"}, {"16c", k_c1, l_none, "f OCT"},
};

static void check_lighting(const char *root) {
  static const char *const models[] = {"10c", "11c", "12c", "15c", "16c"};
  /* What each model can light, and nothing else. */
  static const int can[][9] = {
      {F, G_RAD, RAD, PRGM, 0},                 /* the 10C: f, PRGM, and G and RAD after f DEG, f ->RAD */
      {USER, F, G, G_RAD, RAD, PRGM, 0},        /* the 11C */
      {F, G, BEGIN, DMY, PRGM, 0},              /* the 12C */
      {USER, F, G, G_RAD, RAD, C, PRGM, 0},     /* the 15C */
      {F, G, PRGM, 0}};                         /* the 16C */
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s-dmstyle/%s.kml", root, models[m], models[m]);
    bool ever[16] = {false};
    for (size_t e = 0; e < sizeof lighting / sizeof lighting[0]; e++) {
      const struct lighting *l = &lighting[e];
      if (strcmp(l->model, models[m]))
        continue;
      /* Open afresh each time: ON shows "Pr Error", which any key clears. */
      np_app *a = np_open(path);
      CHECK(a && a->kml->dm_style, "%s: open %s: %s", models[m], path, np_open_error());
      if (!a)
        continue;
      CHECK(np_set_render_size(a, 840, 520), "%s: size refused", models[m]);
      press(a, 41);
      press(a, 35);
      for (const int *k = l->keys; *k; k++)
        press(a, *k);
      bool want[16] = {false};
      for (const int *n = l->lit; *n; n++)
        want[*n] = true;
      for (int n = STAR; n <= PRGM; n++) {
        bool lit = (a->display[n] & SEGMENT_ANN) != 0;
        CHECK(lit == want[n], "%s: after %s, %s is %s", models[m], l->what, name[n], lit ? "lit" : "dark");
        ever[n] = ever[n] || lit;
      }
      /* What is lit shows in its box; what is dark does not. */
      a->dirty = true;
      CHECK(np_render(a), "%s: no render after %s", models[m], l->what);
      uint32_t *lit_pixels = glass_copy(a);
      CHECK(lit_pixels != NULL, "%s: no memory", models[m]);
      if (!lit_pixels) {
        np_close(a);
        continue;
      }
      for (int d = 0; d < 15; d++)
        a->display[d] &= ~SEGMENT_ANN;
      a->dirty = true;
      CHECK(np_render(a), "%s: no render after %s, annunciators dark", models[m], l->what);
      kml_t *k = a->kml;
      for (int n = STAR; n <= PRGM; n++) {
        np_face_box b = box(a, n);
        long ink = 0;
        for (int y = b.y; y < BOTTOM(b); y++)
          for (int x = b.x; x < RIGHT(b); x++) {
            bool shared = false;   /* in the box of another annunciator that is lit: G and RAD touch */
            for (int o = STAR; o <= PRGM && !shared; o++) {
              np_face_box other = box(a, o);
              shared = o != n && want[o] && x >= other.x && x < RIGHT(other) && y >= other.y && y < BOTTOM(other);
            }
            if (!shared)
              ink += a->pixels[(size_t)(k->display_offset.y + y) * a->width + k->display_offset.x + x] !=
                     lit_pixels[(size_t)y * k->display_size.width + x];
          }
        CHECK((ink > 0) == want[n], "%s: after %s, %s shows %ld pixels of ink", models[m], l->what, name[n], ink);
      }
      free(lit_pixels);
      np_close(a);
    }
    for (const int *n = can[m]; *n; n++)
      CHECK(ever[*n], "%s: %s never lit", models[m], name[*n]);
    for (int n = STAR; n <= PRGM; n++) {
      bool documented = false;
      for (const int *c = can[m]; *c; c++)
        documented = documented || *c == n;
      CHECK(ever[n] == documented, "%s: %s lit=%d, documented=%d", models[m], name[n], ever[n], documented);
    }
  }
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s <build/all-calculators>\n", argv[0]);
    return 2;
  }
  static const char *const models[] = {"10c", "11c", "12c", "15c", "16c"};
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++)
    check_sizes(argv[1], models[m]);
  check_lighting(argv[1]);
  if (failures)
    return 1;
  puts("dm-annunciators: PASS (three rows, whole, and what each model lights)");
  return 0;
}
