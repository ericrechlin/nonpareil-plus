/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Compact mode: host checks on the prepared calculators.
 *
 *   np-face-compact-test <build/all-calculators> [MODEL...]
 *
 * With MODELs, only their Default faces (<MODEL>-adaptive) are checked (the
 * default test run's sample); without, every one (the release run).
 *
 * Every Default face (<model>-adaptive) has a compact
 * view, in both orientations (the HP-01 watch's: its crystal alone). Turning it on makes the design size smaller
 * and no larger either way, keeps the whole face's size readable for 1x,
 * lays out and renders at the compact size, and np_face_rect finds the
 * compact face filling a canvas of its proportions; turning it off restores
 * the whole face. A bitmap skin has none, and
 * np_set_compact leaves it as it is.
 *
 * Every text beside a key (a legend, tagged or not: the HP-67's under its
 * bottom row) lies inside the compact view, and on a calculator a Panamatik
 * board runs, the board's name, placed as np_face_apply_guise places it on
 * the dressed face (and the HP-67E's, with the 67's legends under the keys
 * on a Woodstock), lies inside it too.
 *
 * The paper of a printing face shows as far as the view goes: a Topcat's
 * compact view crops the top half of it, and the paper keeps its print line.
 *
 * The rectangles tools/face_compact.py gives these faces are pinned
 * (the innermost panel, the same margin left and right): the Voyager
 * landscape below the darker plane above the display, the Woodstock
 * landscape inside its beige border and above the wordmark, the Woodstock
 * portrait with room for a Panamatik name, the Voyager portrait inside its
 * silver rails, a Classic inside its keyboard ring, the 65 and 67 portraits
 * (the 67's bottom legends in), the Spice portrait, the 19C portrait above
 * its script, and the Topcats without the top half of their paper.
 */
#include "app.h"
#include "face.h"
#include "platform.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, faces;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s: ", __LINE__, #c);                          \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
      failures++;                                                              \
    }                                                                          \
  } while (0)

extern const unsigned char np_card_font_heros[];

/* Whether a text's anchor and its ink, half an em above and below, lie in a w x h view. */
static bool text_inside(const np_face_draw *d, int w, int h) {
  return d->x >= -1 && d->x <= w + 1 && d->y - 0.5 * d->size >= -1 && d->y + 0.5 * d->size <= h + 1;
}

static np_face_box key_area(const np_face_layout *L, int i) {
  return L->key_cover[i].w > 0 && L->key_cover[i].h > 0 ? L->key_cover[i] : L->key[i];
}

/* Whether a text is one character (UTF-8). */
static bool one_letter(const char *t) {
  size_t n = strlen(t);
  return n == 1 || (n == 2 && (unsigned char)t[0] >= 0xc0) || (n == 3 && (unsigned char)t[0] >= 0xe0);
}

/* A text within a quarter em of a line of eight or more one-letter texts: letter-spaced
   lettering, a Spice's HEWLETT·PACKARD nameplate (its raised dot and model number too), not a
   legend. */
static bool spaced(const np_face_layout *L, const np_face_draw *d) {
  int letters = 0;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *e = &L->draw[i];
    if (e->kind == NP_FACE_TEXT && e->text && fabs(e->y - d->y) < 0.25 * d->size && one_letter(e->text))
      letters++;
  }
  return letters >= 8;
}

/* Portrait Voyagers have one stroked rim per key. The gold brackets reach
   farther out than the rims, and their vertical hooks carry no text. */
static void check_voyager_edges(const char *name, const np_face_layout *L, int w) {
  double left = w, right = w;
  int rims = 0, hooks = 0;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->kind == NP_FACE_RECT && d->stroke) {
      rims++;
      left = fmin(left, d->x - d->width / 2);
      right = fmin(right, w - (d->x + d->w + d->width / 2));
    } else if (d->kind == NP_FACE_LINE && d->tag == NP_FACE_TAG_LEGEND && d->w == 0) {
      hooks++;
      CHECK(d->x - d->width / 2 >= 0 && d->x + d->width / 2 <= w,
            "%s: bracket hook at %.2f outside width %d", name, d->x, w);
    }
  }
  CHECK(hooks >= 2 && rims == L->key_count, "%s: %d hooks and %d rims for %d keys", name, hooks, rims, L->key_count);
  CHECK(left > 0 && right > 0 && fabs(left - right) <= 1,
        "%s: margins at the key rims are %.2f and %.2f", name, left, right);
}

/* Every text above, on or below a key and across it (three quarters of the key's height either
   way) is inside the compact view: no legend is cropped off. Letter-spaced lettering is no
   legend. */
static void check_legends(const char *name, const np_face *f, int w, int h, bool voyager) {
  np_face_layout L = {0};
  if (!np_face_resolve(f, w, h, &L)) {
    CHECK(0, "%s: resolve %dx%d", name, w, h);
    return;
  }
  if (voyager && w < h)
    check_voyager_edges(name, &L, w);
  for (size_t i = 0; i < L.draw_count; i++) {
    const np_face_draw *d = &L.draw[i];
    if (d->kind != NP_FACE_TEXT || !d->text || d->tag == NP_FACE_TAG_WORDMARK || d->tag == NP_FACE_TAG_FRAME ||
        spaced(&L, d))
      continue;
    for (int k = 0; k < L.key_count; k++) {
      np_face_box b = key_area(&L, k);
      if (b.w <= 0 || d->x < b.x - 0.25 * b.w || d->x > b.x + 1.25 * b.w || d->y < b.y - 0.75 * b.h ||
          d->y > b.y + 1.75 * b.h)
        continue;
      CHECK(text_inside(d, w, h), "%s: the legend \"%s\" at %.0f,%.0f (%.0f em) is outside the %dx%d view", name,
            d->text, d->x, d->y, d->size, w, h);
      break;
    }
  }
  np_face_layout_free(&L);
}

/* On a Panamatik host, the board's name where the dressed face prints it is inside the view. */
static void check_guise(const char *name, const np_face *f, const np_face *guest, const char *label, int shift,
                        const char *letters, int w, int h) {
  np_face_layout L = {0};
  if (!np_face_resolve(f, w, h, &L)) {
    CHECK(0, "%s: resolve %dx%d", name, w, h);
    return;
  }
  np_face_guise g = {guest, label, np_card_font_heros, shift, letters};
  CHECK(np_face_apply_guise(&g, &L), "%s: dressed as the %s", name, label);
  int found = 0;
  for (size_t i = 0; i < L.draw_count; i++) {
    const np_face_draw *d = &L.draw[i];
    if (d->kind == NP_FACE_TEXT && d->text && d->font == np_card_font_heros) {
      found++;
      CHECK(text_inside(d, w, h), "%s: the %s name \"%s\" at %.0f,%.0f (%.0f em) is outside the %dx%d view", name,
            label, d->text, d->x, d->y, d->size, w, h);
    }
  }
  CHECK(found, "%s: the %s name is printed", name, label);
  np_face_layout_free(&L);
}

static const char *root;

/* The Panamatik hosts (native/panamatik.c): the Woodstock board's, then the Spice board's. */
static const char *const woodstock_hosts[] = {"21", "22", "25", "25c", "27", "29c"};
static const char *const spice_hosts[] = {"31e", "32e", "33e", "33c", "34c", "37e", "38e", "38c"};

static bool listed(const char *model, const char *const *list, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (!strcmp(model, list[i]))
      return true;
  return false;
}

static void check_panamatik(const char *name, const char *model, const np_face *f, int w, int h) {
  bool woodstock = listed(model, woodstock_hosts, sizeof woodstock_hosts / sizeof *woodstock_hosts);
  if (!woodstock && !listed(model, spice_hosts, sizeof spice_hosts / sizeof *spice_hosts))
    return;
  check_guise(name, f, NULL, woodstock ? "Panamatik HP-25E LP" : "Panamatik HP-34E SLP", 0, NULL, w, h);
  if (!woodstock)
    return;
  /* The HP-67E on the Woodstock board: the 67's keys one row down, its legends under the bottom
     row, and the name under them. The guest in the host's orientation. */
  char path[4096], error[256];
  bool landscape = np_face_whole_width(f) > np_face_whole_height(f);
  snprintf(path, sizeof path, "%s/67-adaptive/%s", root, landscape ? "67-landscape.face" : "67.face");
  np_face *guest = np_face_load(path, error, sizeof error);
  CHECK(guest, "%s: %s", path, error);
  if (guest)
    check_guise(name, f, guest, "Panamatik HP-67E LP", 1, "ABCDE", w, h);
  np_face_free(guest);
}

/* The HP-01's compact view is its crystal alone: nothing as light as the band or the case along any edge. */
static void check_crystal(const char *name, np_app *a) {
  int light = 0;
  for (int y = 0; y < a->height; y++)
    for (int x = 0; x < a->width; x += y == 0 || y == a->height - 1 || a->width < 2 ? 1 : a->width - 1) {
      uint32_t p = a->pixels[y * a->width + x];
      if ((p >> 16 & 0xff) > 0x48 || (p >> 8 & 0xff) > 0x48 || (p & 0xff) > 0x48)
        light++;
    }
  CHECK(!light, "%s: %d light pixels along the edges of the %dx%d compact view", name, light, a->width, a->height);
}

static int grey(uint32_t v) { return (int)(((v >> 16) & 255) + ((v >> 8) & 255) + (v & 255)) / 3; }

/* No stray dark line along the bottom of a Compact face, in a window of its
   proportions rounded either way. The face fills the window, and its last row is not black
   under a lighter one. */
static void check_bottom(np_app *a, const char *name, int w, int h) {
  for (int extra = -1; extra <= 1; extra++) {
    int width = w * 3 / 5, height = (int)((double)h * width / w + 0.5) + extra;
    CHECK(np_set_render_size_fitted(a, width, height) && np_render(a) && a->width == width && a->height == height,
          "%s: the face %dx%d fills the %dx%d window", name, a->width, a->height, width, height);
    if (a->width < 8 || a->height < 8)
      continue;
    int dark = 0;
    for (int x = 0; x < a->width; x++) {
      int last = grey(a->pixels[(a->height - 1) * a->width + x]);
      dark += last < 16 && grey(a->pixels[(a->height - 5) * a->width + x]) > last + 24;
    }
    CHECK(dark <= a->width / 2, "%s: a dark line along the bottom at %dx%d (%d pixels)", name, width, height, dark);
  }
}

static void check_face(np_app *a, const char *name, const np_face *f, const char *model) {
  int whole_w = np_face_whole_width(f), whole_h = np_face_whole_height(f);
  int w = np_face_design_width(f), h = np_face_design_height(f);
  CHECK(w <= whole_w && h <= whole_h && w * h < whole_w * whole_h, "%s: compact %dx%d inside %dx%d", name, w,
        h, whole_w, whole_h);
  CHECK(w * 10 >= whole_w * 5 && h * 10 >= whole_h * 5, "%s: compact %dx%d keeps most of %dx%d", name, w, h,
        whole_w, whole_h);
  CHECK(np_set_render_size(a, w, h) && np_render(a), "%s: compact layout and render at %dx%d", name, w, h);
  if (!strcmp(model, "01"))
    check_crystal(name, a);
  int rect[5] = {0};
  CHECK(np_face_rect(a, w, h, rect) && abs(rect[0]) <= 1 && abs(rect[1]) <= 1 && abs(rect[2] - w) <= 1 &&
            abs(rect[3] - h) <= 1,
        "%s: face rect %d,%d %dx%d at %dx%d", name, rect[0], rect[1], rect[2], rect[3], w, h);
  check_bottom(a, name, w, h);
  CHECK(np_set_render_size(a, 2 * w, 2 * h) && np_render(a), "%s: compact at 2x", name);
  check_legends(name, f, w, h, calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER);
  /* The paper shows as far as the view goes (a Topcat's top half is cropped), its print line in it. */
  if (a->kml->has_paper)
    CHECK(a->kml->paper_offset.x >= 0 && a->kml->paper_offset.y >= 0 && a->kml->paper_size.height > 0 &&
              a->kml->paper_offset.x + a->kml->paper_size.width <= 2 * w &&
              a->kml->paper_offset.y + a->kml->paper_size.height <= 2 * h,
          "%s: the paper %d,%d %dx%d inside the 2x view", name, a->kml->paper_offset.x, a->kml->paper_offset.y,
          a->kml->paper_size.width, a->kml->paper_size.height);
  check_panamatik(name, model, f, w, h);
  faces++;
}

static void check_adaptive(const char *kml, const char *model) {
  np_app *a = np_open(kml);
  CHECK(a, "open %s: %s", kml, np_open_error());
  if (!a)
    return;
  CHECK(np_has_compact(a) && !np_compact(a), "%s: a compact view, off when opened", kml);
  int whole_w = np_face_design_width(a->face), whole_h = np_face_design_height(a->face);
  np_set_compact(a, true);
  CHECK(np_compact(a), "%s: on", kml);
  check_face(a, kml, a->face, model);
  if (a->face_alt && np_has_two_orientations(a)) {
    const np_face *alt = a->face_alt;
    CHECK(np_set_render_size(a, np_face_design_width(alt), np_face_design_height(alt)) && a->face == alt,
          "%s: the other orientation's compact face", kml);
    if (a->face == alt)
      check_face(a, kml, a->face, model);
    np_set_render_size(a, np_face_design_width(a->face_alt), np_face_design_height(a->face_alt));
  }
  np_set_compact(a, false);
  CHECK(!np_compact(a) && np_face_design_width(a->face) == whole_w && np_face_design_height(a->face) == whole_h,
        "%s: off restores %dx%d", kml, whole_w, whole_h);
  CHECK(np_set_render_size(a, whole_w, whole_h) && np_render(a), "%s: whole face renders", kml);
  np_close(a);
}

static void check_bitmap(const char *kml) {
  np_app *a = np_open(kml);
  if (!a)
    return;   /* not every model ships a bitmap skin */
  CHECK(!np_has_compact(a), "%s: a bitmap skin has no compact view", kml);
  int w = a->width, h = a->height;
  np_set_compact(a, true);
  CHECK(!np_compact(a) && a->width == w && a->height == h, "%s: np_set_compact does nothing", kml);
  np_close(a);
}

static const struct {
  const char *face;
  int x, y, w, h;
} pinned[] = {
    {"15c-adaptive/15c.face", 68, 30, 1159, 717},        {"15c-adaptive/15c-portrait.face", 22, 21, 544, 1053},
    {"25-adaptive/25-landscape.face", 46, 30, 1197, 669}, {"25-adaptive/25.face", 50, 30, 550, 1163},
    {"35-adaptive/35-landscape.face", 98, 41, 1246, 698}, {"35-adaptive/35.face", 86, 41, 641, 1336},
    {"19c-adaptive/19c.face", 79, 13, 657, 1436},         {"65-adaptive/65.face", 93, 50, 626, 1358},
    {"67-adaptive/67.face", 93, 50, 627, 1385},           {"33c-adaptive/33c.face", 55, 169, 644, 1152},
    {"91-adaptive/91.face", 81, 220, 1916, 1473},         {"97-adaptive/97.face", 79, 218, 1920, 1475},
    {"75c-adaptive/75c.face", 64, 91, 1537, 704},
    {"45-adaptive/45-landscape.face", 86, 41, 1265, 698}, {"55-adaptive/55-landscape.face", 89, 41, 1259, 698},
    {"65-adaptive/65-landscape.face", 92, 35, 1267, 717}, {"67-adaptive/67-landscape.face", 92, 35, 1267, 724},
    {"70-adaptive/70-landscape.face", 93, 41, 1251, 698}, {"80-adaptive/80-landscape.face", 93, 41, 1251, 698},
    {"33e-adaptive/33e-landscape.face", 29, 48, 1187, 674}, {"37e-adaptive/37e.face", 55, 169, 644, 1152},
    {"29c-adaptive/29c-landscape.face", 46, 30, 1197, 669},
};

static void check_pinned(const char *root) {
  for (size_t i = 0; i < sizeof pinned / sizeof *pinned; i++) {
    char path[4096], line[256];
    int x = -1, y = -1, w = -1, h = -1;
    snprintf(path, sizeof path, "%s/%s", root, pinned[i].face);
    FILE *f = fopen(path, "r");
    CHECK(f, "%s: open", path);
    if (!f)
      continue;
    while (fgets(line, sizeof line, f))
      if (sscanf(line, "compact %d %d %d %d", &x, &y, &w, &h) == 4)
        break;
    fclose(f);
    CHECK(x == pinned[i].x && y == pinned[i].y && w == pinned[i].w && h == pinned[i].h,
          "%s: compact %d %d %d %d, expected %d %d %d %d", pinned[i].face, x, y, w, h, pinned[i].x, pinned[i].y,
          pinned[i].w, pinned[i].h);
  }
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s <build/all-calculators> [MODEL...]\n", argv[0]);
    return 2;
  }
  root = argv[1];
  DIR *dir = opendir(argv[1]);
  if (!dir) {
    fprintf(stderr, "SKIP: no %s\n", argv[1]);
    return 77;
  }
  int bitmaps = 0;
  struct dirent *e;
  while ((e = readdir(dir))) {
    const char *name = e->d_name;
    size_t n = strlen(name);
    char kml[4096], model[64];
    if (n > 9 && !strcmp(name + n - 9, "-adaptive") && n - 9 < sizeof model) {
      memcpy(model, name, n - 9);
      model[n - 9] = 0;
      int wanted = argc == 2;
      for (int i = 2; i < argc; i++)
        wanted |= !strcmp(argv[i], model);
      if (!wanted)
        continue;
      snprintf(kml, sizeof kml, "%s/%s/%s.kml", argv[1], name, model);
      check_adaptive(kml, model);
    } else if (name[0] != '.' && !strchr(name, '-') && n < sizeof model && bitmaps < 6) {
      snprintf(kml, sizeof kml, "%s/%s/%s.kml", argv[1], name, name);
      FILE *probe = fopen(kml, "r");
      if (probe) {
        fclose(probe);
        check_bitmap(kml);
        bitmaps++;
      }
    }
  }
  closedir(dir);
  check_pinned(argv[1]);
  CHECK(faces >= (argc == 2 ? 40 : 1), "%d compact faces checked", faces);
  printf("%s %d compact faces (both orientations) and %d bitmap skins checked\n",
         failures ? "FAIL" : "PASS", faces, bitmaps);
  return failures != 0;
}
