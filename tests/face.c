/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Adaptive faces: resolver properties and the
 * np_app integration.
 *
 *   np-face-test resolve <pacs/adaptive/faces/MODEL-adaptive/MODEL.face>
 *   np-face-test app <stock MODEL.kml> <pacs/adaptive/faces/MODEL-adaptive> [X5 X8 X11 [KEYS]]
 *   np-face-test hashes <MODEL.face> <tests/face-MODEL-pixels.txt> [--write]
 *   np-face-test paint <MODEL.face> <OUT.bgra> [W H]
 *   np-face-test pair <stock MODEL.kml> <pacs/adaptive/faces/MODEL-adaptive>
 *   np-face-test legend-units <MODEL.face>...
 *   np-face-test render-pressed <adaptive MODEL.kml> W H KEYCODE <OUT.bgra>
 *   np-face-test classic-pressed <Classic MODEL.kml, an adaptive face or a stock bitmap skin> [EVIDENCE_DIR]
 *   np-face-test switch <adaptive MODEL.kml> N [--sweep | --interaction-only]
 *   np-face-test switch-syntax
 *
 * paint rasterizes a face (default: at its design size) into raw BGRA and
 * prints "W H".
 *
 * resolve and hashes test every face at the same multiples of its design size. X5, X8 and X11 are the
 * model's display of 5, 8 and 11 (default "5.0000" ... for FIX 4 models).
 * KEYS, for a calculator without the Voyager keyboard, gives its key codes
 * as ON,CLEAR,2,ENTER,3,+ (ON -1: no ON key); the default is the Voyagers'
 * 41,35,38,36,39,40. app runs at the PoC sizes scaled to the face's design
 * size, like resolve.
 */
#include "app.h"
#include "card_presentation.h"
#include "face.h"
#include "skin_switch.h"
#include "power_switch.h"
#include "aspect_sizing.h"
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <dirent.h>
#include <time.h>
#include "face_raster.h"
void np_strict_assert_failed(const char *check, const char *file, int line);   /* strict_assert.h */
#ifdef _WIN32
#include <direct.h>
#include <io.h>
/* MinGW has no mkdtemp: make the name unique with _mktemp, then create it. */
static char *mkdtemp(char *template_name) {
  if (!_mktemp(template_name) || _mkdir(template_name) != 0) return NULL;
  return template_name;
}
#endif
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NP_HAS_ASAN 1
#endif
#endif
#ifndef NP_HAS_ASAN
#define NP_HAS_ASAN 0
#endif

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

/* The acceptance sizes. */
static const int SIZES[][2] = {{558, 350}, {1116, 700}, {2232, 1400},
                               {900, 350}, {558, 600}, {300, 188}};
#define NSIZES (int)(sizeof SIZES / sizeof SIZES[0])
/* SIZES are written for the 558x350 landscape faces; a face of another
 * design size is tested at the same multiples of its own size. */
static double size_factor(const np_face *f) {
  /* The faces are drawn at up to 2010 units: their sizes stay those of a face 800 units long, under the canvas limit. */
  int longer = np_face_design_width(f) > np_face_design_height(f) ? np_face_design_width(f) : np_face_design_height(f);
  return longer > 800 ? 800.0 / longer : 1;
}
static void size_for(const np_face *f, int n, int *W, int *H) {
  const double q = size_factor(f);
  *W = (int)lround(q * SIZES[n][0] * np_face_design_width(f) / 558.0);
  *H = (int)lround(q * SIZES[n][1] * np_face_design_height(f) / 350.0);
}

static bool overlap(np_face_box a, np_face_box b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

/* Number of lines of the face file starting with prefix. */
static int count_statements(const char *path, const char *prefix) {
  FILE *in = fopen(path, "rb");
  char line[1024];
  int n = 0;
  while (in && fgets(line, sizeof line, in)) {
    const char *s = line; /* "when key 11 0 text ..." is a text too */
    if (!strncmp(s, "when ", 5))
      for (int word = strncmp(s + 5, "key ", 4) ? 3 : 4; word && s; word--)
        s = (s = strchr(s, ' ')) ? s + 1 : NULL;
    n += s && !strncmp(s, prefix, strlen(prefix));
  }
  if (in)
    fclose(in);
  return n;
}

/* The design box of key code as written in the face file. */
static bool design_key(const char *path, int code, double box[4]) {
  FILE *in = fopen(path, "rb");
  char line[1024];
  bool found = false;
  int c;
  while (in && !found && fgets(line, sizeof line, in))
    found = sscanf(line, "key %d %lf %lf %lf %lf", &c, &box[0], &box[1], &box[2], &box[3]) == 5 &&
            c == code;
  if (in)
    fclose(in);
  return found;
}

/* The face's aspect limits ("aspect MIN MAX"; 1 1 without one). */
static void design_aspect(const char *path, double *amin, double *amax) {
  FILE *in = fopen(path, "rb");
  char line[1024];
  *amin = *amax = 1;
  while (in && fgets(line, sizeof line, in))
    if (!strncmp(line, "aspect free", 11)) {
      *amin = 0;
      *amax = HUGE_VAL;
      break;
    } else if (sscanf(line, "aspect %lf %lf", amin, amax) == 2)
      break;
  if (in)
    fclose(in);
}

/* Touching annunciator boxes grow about their centres to hold their text's ink,
 * so they may overlap by that overhang: about two design pixels a side, whole
 * device pixels at the face's scale s (2 x ceil(s) each side, four in all). */
#define ANN_OVERLAP_MAX(s) (4 * (int)ceil(s))
static int ann_worst_overlap;

/* Match each key to the art's raised cap. The cap's front and top
 * share their leading edges and width, with the gradient 88% as tall. */
static const np_face_draw *classic_cap(const np_face_layout *layout, const kml_button_t *button) {
  for (size_t i = 1; i < layout->draw_count; i++) {
    const np_face_draw *front = &layout->draw[i - 1], *top = &layout->draw[i];
    if (front->kind == NP_FACE_RECT && top->kind == NP_FACE_RECT && top->gradient &&
        front->x == top->x && front->y == top->y && front->w == top->w &&
        fabs(front->h * 0.88 - top->h) < 0.03 &&
        fabs((front->x + front->w / 2) - (button->offset.x + button->size.width / 2.0)) < 2 &&
        fabs((front->y + front->h / 2) - (button->offset.y + button->size.height / 2.0)) < 2)
      return front;
  }
  return NULL;
}

/* Repaint without the well, front and top to reveal where each key's art
 * changes the faceplate, including its antialiased edge. */
static bool paint_without_key(const np_face *face, const np_face_layout *layout, size_t first,
                              uint32_t *pixels) {
  np_face_layout rest = *layout;
  np_face_draw *draw = malloc((layout->draw_count - 3) * sizeof *draw);
  if (!draw)
    return false;
  memcpy(draw, layout->draw, first * sizeof *draw);
  memcpy(draw + first, layout->draw + first + 3, (layout->draw_count - first - 3) * sizeof *draw);
  rest.draw = draw;
  rest.draw_count = layout->draw_count - 3;
  bool ok = np_face_paint(face, &rest, pixels);
  free(draw);
  return ok;
}

/* The folder a staged KML sits in: the skin's name (35-later, 45-landscape). */
static const char *skin_folder(const char *path) {
  static char name[64];
  size_t end = strlen(path);
  while (end && path[end - 1] != '/' && path[end - 1] != '\\')   /* past the file name */
    end--;
  if (end)
    end--;                                                         /* and its separator */
  size_t begin = end;
  while (begin && path[begin - 1] != '/' && path[begin - 1] != '\\')
    begin--;
  size_t n = end - begin < sizeof name ? end - begin : sizeof name - 1;
  memcpy(name, path + begin, n);
  name[n] = 0;
  return name;
}

/* A pressed key on the stock bitmap skins of the HP-35 (its three stock
 * ones), 45, 55, 70 and 80. There the KML's button
 * rectangle is the key's art and its dark well lies in the pixel round it, so
 * the core shades the rectangle and one pixel more on every side, the same
 * rule as a face's "cover", and exactly that; the rectangle alone still takes
 * the press. A bitmap skin is rendered at its own size and scaled whole by
 * each frontend, so that pixel is a skin pixel. */
static int classic_pressed_bitmap(np_app *app, const char *skin, const char *evidence) {
  const int w = app->width, h = app->height;
  int rim = 0, beyond = 0, leaks = 0;
  for (int i = 0; i < app->kml->button_count; i++) {
    kml_button_t *button = app->kml->button[i];
    if (button->virtual || button->size.width <= 0 || button->size.height <= 0)
      continue;
    const int left = button->offset.x, top = button->offset.y;
    const int right = left + button->size.width, bottom = top + button->size.height;
    /* The rectangle's edge pixels, and one pixel more. */
    const int x0 = left > 0 ? left - 1 : 0, y0 = top > 0 ? top - 1 : 0;
    const int x1 = right + 1 < w ? right + 1 : w, y1 = bottom + 1 < h ? bottom + 1 : h;
    const int center_x = left + button->size.width / 2, center_y = top + button->size.height / 2;
    np_pointer_id(app, 0, center_x, center_y, true);
    CHECK(app->pressed == button->user_keycode && np_render(app), "paint pressed key %d", button->user_keycode);
    int key_rim = 0, key_beyond = 0;
    /* Three pixels round the shade: what it must not reach. */
    for (int y = y0 - 3; y < y1 + 3; y++)
      for (int x = x0 - 3; x < x1 + 3; x++) {
        if (x < 0 || y < 0 || x >= w || y >= h)
          continue;
        size_t at = (size_t)y * w + x;
        if (x >= x0 && x < x1 && y >= y0 && y < y1) {
          uint32_t shade = 0xff000000u | ((app->base[at] & 0xfefefeu) >> 1);
          key_rim += app->pixels[at] != shade;
        } else
          key_beyond += app->pixels[at] != app->base[at];
      }
    if (evidence && button->user_keycode == 11) {
      char out[1024];
      snprintf(out, sizeof out, "%s/%s-bitmap-key%d-%dx%d.bgra", evidence,
               skin, button->user_keycode, x1 - x0 + 8, y1 - y0 + 8);
      FILE *file = fopen(out, "wb");
      CHECK(file, "crop %s", out);
      if (file) {
        for (int y = y0 - 4; y < y1 + 4; y++)
          fwrite(app->pixels + (size_t)y * w + x0 - 4, sizeof(uint32_t), x1 - x0 + 8, file);
        fclose(file);
      }
    }
    np_pointer_id(app, 0, center_x, center_y, false);
    /* The rectangle alone is the key: the pixel past each of its edges is not. */
    const int edge[4][2] = {{left - 1, center_y}, {right, center_y},
                            {center_x, top - 1}, {center_x, bottom}};
    int key_leaks = 0;
    for (int p = 0; p < 4; p++) {
      if (edge[p][0] < 0 || edge[p][1] < 0 || edge[p][0] >= w || edge[p][1] >= h)
        continue;
      np_pointer_id(app, 0, edge[p][0], edge[p][1], true);
      key_leaks += app->pressed == button->user_keycode;
      np_pointer_id(app, 0, edge[p][0], edge[p][1], false);
    }
    rim += key_rim != 0;
    beyond += key_beyond != 0;
    leaks += key_leaks != 0;
  }
  printf("%s %dx%d (stock bitmap skin): %d keys, %d with an unshaded pixel round the button, %d shading past the margin, %d whose margin takes the press\n",
         app->kml->model, w, h, app->kml->button_count, rim, beyond, leaks);
  CHECK(rim == 0 && beyond == 0 && leaks == 0,
        "the shade is the button's rectangle and one pixel round it; the rectangle alone is the key");
  return failures != 0;
}

/* Every pixel of a Classic key's art, including its antialiased well edge,
 * needs shading, plus one device pixel on each side.
 * Measure from the well drawn by the face independently of its key cover. */
static int classic_pressed(const char *path, const char *evidence) {
  np_app *app = np_open(path);
  if (!app)
    return 2;
  if (!app->face) {
    int result = classic_pressed_bitmap(app, skin_folder(path), evidence);
    np_close(app);
    return result;
  }
  const np_face *faces[] = {app->face, app->face_alt};
  for (int orientation = 0; orientation < 2; orientation++) {
    const np_face *face = faces[orientation];
    if (!face)
      continue;
    for (int variant = 0; variant < 7; variant++) {
      int w = np_face_design_width(face), h = np_face_design_height(face);
      if (variant == 1) {
        w = (w * 5 / 4) | 1;
        h = (h * 5 / 4) | 1;
      } else if (variant > 1) {
        /* Windows 1x at 100%, 125%, 150%, then two representative Web
         * Fit heights (1080p at 100% and 125%). */
        double scale = variant <= 4
          ? np_one_x_scale(app->kml->model, w, h, 96 + 24 * (variant - 2))
          : (variant == 5 ? 823.0 : 766.0) / h;
        w = (int)lround(w * scale);
        h = (int)lround(h * scale);
      }
      np_face_layout layout;
      uint32_t *without = malloc((size_t)w * h * 4);
      if (!without || !np_set_render_size(app, w, h) || !np_face_resolve(face, w, h, &layout)) {
        free(without);
        np_close(app);
        return 2;
      }
      int missing = 0, rim = 0, beyond = 0, stray_art = 0;
      for (int i = 0; i < app->kml->button_count; i++) {
        kml_button_t *button = app->kml->button[i];
        const np_face_draw *cap = classic_cap(&layout, button);
        const np_face_draw *well = cap && cap > layout.draw ? cap - 1 : NULL;
        if (!well || well->kind != NP_FACE_RECT || well->gradient ||
            well->x >= cap->x || well->y >= cap->y ||
            well->x + well->w <= cap->x + cap->w || well->y + well->h <= cap->y + cap->h) {
          fprintf(stderr, "%s %dx%d: missing cap or well for key %d\n", path, w, h, button->user_keycode);
          failures++;
          continue;
        }
        int center_x = button->offset.x + button->size.width / 2;
        int center_y = button->offset.y + button->size.height / 2;
        np_pointer_id(app, 0, center_x, center_y, true);
        CHECK(app->pressed == button->user_keycode && np_render(app), "paint pressed key %d", button->user_keycode);
        int x0 = (int)floor(well->x), x1 = (int)ceil(well->x + well->w);
        int y0 = (int)floor(well->y), y1 = (int)ceil(well->y + well->h);
        if (!paint_without_key(face, &layout, (size_t)(well - layout.draw), without)) {
          fprintf(stderr, "%s %dx%d: cannot paint without key %d\n", path, w, h, button->user_keycode);
          failures++;
          np_pointer_id(app, 0, center_x, center_y, false);
          continue;
        }
        int key_misses = 0, key_rim = 0, key_stray = 0, key_beyond = 0;
        /* Three pixels round the shade: what it must not reach. */
        for (int y = y0 - 4; y < y1 + 4; y++)
          for (int x = x0 - 4; x < x1 + 4; x++) {
            size_t at = (size_t)y * w + x;
            bool art = app->base[at] != without[at];
            if (x < x0 - 1 || x >= x1 + 1 || y < y0 - 1 || y >= y1 + 1) {
              key_beyond += app->pixels[at] != app->base[at];
              key_stray += art;
              continue;
            }
            uint32_t shade = 0xff000000u | ((app->base[at] & 0xfefefeu) >> 1);
            if (app->pixels[at] != shade)
              art ? key_misses++ : key_rim++;
          }
        missing += key_misses != 0;
        rim += key_rim != 0;
        beyond += key_beyond != 0;
        stray_art += key_stray != 0;
        if (evidence) {
          char out[1024];
          snprintf(out, sizeof out, "%s/%s-%d-%d-key%d-%dx%d.bgra", evidence,
                   app->kml->model, orientation, variant, button->user_keycode, x1 - x0 + 8, y1 - y0 + 8);
          FILE *file = fopen(out, "wb");
          CHECK(file, "crop %s", out);
          if (file) {
            for (int y = y0 - 4; y < y1 + 4; y++)
              fwrite(app->pixels + (size_t)y * w + x0 - 4, sizeof(uint32_t), x1 - x0 + 8, file);
            fclose(file);
          }
        }
        np_pointer_id(app, 0, center_x, center_y, false);
      }
      printf("%s %dx%d: %d keys, %d with unshaded key art, %d with an unshaded margin, %d shading past the margin\n",
             skin_folder(path), w, h, app->kml->button_count, missing, rim, beyond);
      CHECK(missing == 0 && rim == 0 && beyond == 0 && stray_art == 0,
            "the shade is the well's pixels and one device pixel round them, nothing more");
      np_face_layout_free(&layout);
      free(without);
    }
  }
  np_close(app);
  return failures != 0;
}

static int resolve_tests(const char *path) {
  const int text_statements = count_statements(path, "text ");
  char error[512];
  np_face *f = np_face_load(path, error, sizeof error);
  CHECK(f, "%s", error);
  if (!f)
    return 1;
  const int fw = np_face_design_width(f), fh = np_face_design_height(f);
  const bool keys_keep = count_statements(path, "stretch-anchor ") > 0;
  const bool own_scale = count_statements(path, "sign ") > 0; /* its digit cells round up, the ink inside them exact */
  np_face_layout one;
  CHECK(np_face_resolve(f, fw, fh, &one), "1:1");
  CHECK(one.s == 1 && one.sx == 1 && one.sy == 1, "1:1 scales");
  for (int n = 0; n < NSIZES; n++) {
    int W, H, before = failures;
    size_for(f, n, &W, &H);
    np_face_layout L;
    CHECK(np_face_resolve(f, W, H, &L), "%dx%d", W, H);
    /* Stretched within the face's aspect limits, letterboxed beyond them
     * (the adaptive HP-65 and HP-67 scale uniformly: "aspect 1 1"). */
    double sx = (double)W / fw, sy = (double)H / fh, amin, amax;
    design_aspect(path, &amin, &amax);
    if (sx / sy > amax)
      sx = sy * amax;
    else if (sx / sy < amin)
      sy = sx / amin;
    const double ox = (W - fw * sx) / 2, oy = (H - fh * sy) / 2;
    CHECK(fabs(L.sx - sx) < 1e-12 && fabs(L.sy - sy) < 1e-12 && L.s == fmin(sx, sy),
          "%dx%d scales %g %g %g", W, H, L.sx, L.sy, L.s);
    CHECK(fabs(L.ox - ox) < 1e-9 && fabs(L.oy - oy) < 1e-9, "%dx%d offset %g %g, want %g %g", W, H,
          L.ox, L.oy, ox, oy);
    /* Keys and gaps stretch per axis; no overlaps; all on the canvas. */
    /* Each edge is the design edge (as written in the face, fractions
     * included) times the axis scale, rounded: adjacent keys stay adjacent. */
    for (int i = 0; i < L.key_count; i++) {
      np_face_box k = L.key[i];
      double d[4];
      CHECK(design_key(path, L.key_code[i], d), "key %d in the file", L.key_code[i]);
      /* L.ox and L.oy are the offsets checked above (0 inside the aspect
       * limits, or a rounding error away from it); the resolver adds them,
       * so an edge at an exact half pixel rounds as it does there. */
      long x0 = lround(L.ox + d[0] * sx), y0 = lround(L.oy + d[1] * sy);
      long x1 = lround(L.ox + (d[0] + d[2]) * sx), y1 = lround(L.oy + (d[1] + d[3]) * sy);
      /* A key that keeps its proportions in a stretched window has its design size times s. */
      const bool keeps = keys_keep && abs(k.w - (int)lround(d[2] * L.s)) <= 1 && abs(k.h - (int)lround(d[3] * L.s)) <= 1;
      CHECK(keeps || (k.x == x0 && k.y == y0 && k.w == x1 - x0 && k.h == y1 - y0),
            "%dx%d key %d box %d,%d %dx%d, want %ld,%ld %ldx%ld", W, H, L.key_code[i], k.x, k.y,
            k.w, k.h, x0, y0, x1 - x0, y1 - y0);
      CHECK(k.x >= 0 && k.y >= 0 && k.x + k.w <= W && k.y + k.h <= H, "key on canvas");
      for (int j = 0; j < i; j++)
        CHECK(!overlap(k, L.key[j]), "%dx%d keys %d and %d overlap", W, H,
              L.key_code[i], L.key_code[j]);
    }
    /* Text and stroke/radius scale uniformly; anchors follow the layout. */
    int texts = 0;
    for (size_t i = 0; i < L.draw_count; i++) {
      const np_face_draw *d = &L.draw[i], *o = &one.draw[i];
      CHECK(d->kind == o->kind, "draw order");
      CHECK(fabs(d->radius - o->radius * L.s) < 1e-9 && fabs(d->width - o->width * L.s) < 1e-9,
            "radius/width uniform");
      if (d->kind == NP_FACE_TEXT) {
        texts++;
        CHECK(fabs(d->size - o->size * L.s) < 1e-9, "text %s size", d->text);
        if (!d->uniform)            /* a uniform anchor: the dedicated test below */
          CHECK(fabs(d->x - (ox + o->x * sx)) < 1e-9 && fabs(d->y - (oy + o->y * sy)) < 1e-9,
                "text %s anchor", d->text);
      } else if (d->uniform)        /* "uniform": proportions kept */
        CHECK(fabs(d->w - o->w * L.s) < 1e-9 && fabs(d->h - o->h * L.s) < 1e-9,
              "uniform shape keeps its proportions");
      else if (d->kind != NP_FACE_LINE) /* a line's ends may follow legends */
        CHECK(fabs(d->w - o->w * sx) < 1e-9 && fabs(d->h - o->h * sy) < 1e-9,
              "shape stretches per axis");
    }
    CHECK(texts == text_statements && texts > 0, "%d of %d legends", texts, text_statements);
    /* LCD: uniform cells inside the stretched glass; annunciators too. */
    CHECK(own_scale || (L.digits.w == (int)floor(one.cell_w * L.s + 1e-9) &&
                        L.digits.h == (int)floor(one.cell_h * L.s + 1e-9)),
          "%dx%d cell %dx%d", W, H, L.digits.w, L.digits.h);
    CHECK(L.digits.x >= L.display.x && L.digits.y >= L.display.y &&
              L.digits.x + (own_scale ? L.digit_span + L.digits.w : L.digit_count * L.digits.w) <=
                  L.display.x + L.display.w &&
              L.digits.y + L.digits.h <= L.display.y + L.display.h,
          "%dx%d digits inside the display", W, H);
    for (int i = 0; i < L.ann_count; i++)
      CHECK(L.ann[i].x >= 0 && L.ann[i].y >= 0 && L.ann[i].x + L.ann[i].w <= L.display.w &&
                L.ann[i].y + L.ann[i].h <= L.display.h,
            "%dx%d annunciator %d inside the display", W, H, L.ann_index[i]);
    /* Annunciators: drawn on one baseline at every
     * size; below NP_FACE_ANN_MIN_PX they grow, never into each other. */
    for (int i = 1; i < L.ann_count; i++)
      CHECK(L.ann[i].y == L.ann[0].y && L.ann[i].h == L.ann[0].h && L.ann_size[i] == L.ann_size[0],
            "%dx%d annunciator %d off the baseline", W, H, L.ann_index[i]);
    /* Boxes do not overlap, bar the whole pixels a touching pair's ink overhangs
     * (resolve grows a box about its centre to hold its text, 123/124). */
    for (int i = 0; i < L.ann_count; i++)
      for (int j = 0; j < L.ann_count; j++) {
        int over = fmin(L.ann[i].x + L.ann[i].w, L.ann[j].x + L.ann[j].w) - fmax(L.ann[i].x, L.ann[j].x);
        CHECK(i == j || over <= ANN_OVERLAP_MAX(L.s), "%dx%d annunciators %d and %d overlap by %d", W, H,
              L.ann_index[i], L.ann_index[j], over);
        if (i != j && over > ann_worst_overlap)
          ann_worst_overlap = over;
      }
    if (L.ann_count) {
      double scaled = one.ann_size[0] * L.s;
      /* A segment display has a scale of its own, which fills the glass: never smaller than s. */
      CHECK(own_scale ? L.ann_size[0] > (scaled >= NP_FACE_ANN_MIN_PX ? scaled : fmin(1.05 * scaled, NP_FACE_ANN_MIN_PX)) - 0.001
                      : scaled >= NP_FACE_ANN_MIN_PX ? L.ann_size[0] == scaled : L.ann_size[0] > 1.05 * scaled,
            "%dx%d annunciator text %.2f px (scaled %.2f)", W, H, L.ann_size[0], scaled);
      printf("  %dx%d annunciator text %.2f px (scaled %.2f)\n", W, H, L.ann_size[0], scaled);
    }
    if (failures == before) printf("PASS resolve %dx%d: s=%.4f sx=%.4f sy=%.4f, %d keys, %d legends, cell %dx%d\n",
           W, H, L.s, L.sx, L.sy, L.key_count, texts, L.digits.w, L.digits.h);
    np_face_layout_free(&L);
  }
  /* Beyond the aspect limits the face letterboxes instead of distorting. */
  np_face_layout L;
  double amin, amax;
  design_aspect(path, &amin, &amax);
  const bool stretches = amin == 0; /* "aspect free" never letterboxes */
  CHECK(np_face_resolve(f, (int)lround(fw * 1200 / 558.0), fh / 2, &L), "very wide");
  CHECK(stretches ? fabs(L.ox) < 1e-9 && fabs(L.oy) < 1e-9 : fabs(L.sx / L.sy - amax) < 1e-9 && L.ox > 0 && fabs(L.oy) < 1e-9, "wide letterbox %g %g",
        L.sx / L.sy, L.ox);
  np_face_layout_free(&L);
  CHECK(np_face_resolve(f, (int)lround(fw * 300 / 558.0), fh * 4, &L), "very tall");
  CHECK(stretches ? fabs(L.ox) < 1e-9 && fabs(L.oy) < 1e-9 : fabs(L.sx / L.sy - amin) < 1e-9 && L.oy > 0 && fabs(L.ox) < 1e-9, "tall letterbox %g %g",
        L.sx / L.sy, L.ox);
  np_face_layout_free(&L);
  CHECK(!np_face_resolve(f, 40, fh, &L) && !np_face_resolve(f, fw, 9000, &L), "size limits");
  printf("PASS %s, size limits rejected\n", stretches ? "a free aspect fills every window" : "aspect limits letterbox");
  np_face_layout_free(&one);
  /* The font the face names (15c-portrait.face shares 15c.face's). */
  char font_name[256];
  const char *font_path = np_face_font(f, 0), *font_base = strrchr(font_path, '/');
  snprintf(font_name, sizeof font_name, "%s", font_base ? font_base + 1 : font_path);
  np_face_free(f);

  /* Malformed descriptions are rejected with a message. */
  static const char *bad[] = {
      "size 100 100\n",
      "face 2\nsize 100 100\n",
      "face 1\nsize 100 100\nfont regular \"../x.ttf\"\n",
      "face 1\nsize 100 100\nrect 0 0 10 10 fill nosuch\n",
      "face 1\nsize 100 100\ntext 1 1 5 #ffffff left \"open\n",
      "face 1\nsize 100 100\nwobble 1\n",
      "face 1\nsize 100 100\nfont regular \"f.ttf\"\ndisplay 0 0 50 20 #000000 #ffffff\n"
      "digits 2 0 0 10 10\nkey 1 90 90 20 20\n",
      "face 1\nsize 100 100\nfont regular \"f.ttf\"\ndisplay 0 0 50 20 #000000 #ffffff\n"
      "digits 9 0 0 10 10\nkey 1 60 60 20 20\n",
      "face 1\nsize 100 100\nfont regular \"f.ttf\"\ndisplay 0 0 50 20 #000000 #ffffff\n"
      "digits 2 0 0 10 10\nkey 1 60 60 20 20\nkey 1 30 60 20 20\n",
      "face 1\nsize 100 100\nfont regular \"f.ttf\"\nkey 1 60 60 20 20\n",
      "face 1\nsize 100 100\naspect 1.5 2\n",
      /* Weights are regular, bold and medium. */
      "face 1\nsize 100 100\nfont heavy \"f.ttf\"\n",
      "face 1\nsize 100 100\ntext 1 1 5 #ffffff left italic \"x\"\n"};
  char tmp[] = "/tmp/np-face-XXXXXX";
  CHECK(mkdtemp(tmp), "mkdtemp");
  char file[600];
  snprintf(file, sizeof file, "%s/bad.face", tmp);
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    FILE *out = fopen(file, "wb");
    fputs(bad[i], out);
    fclose(out);
    error[0] = 0;
    np_face *b = np_face_load(file, error, sizeof error);
    CHECK(!b && error[0], "malformed face %zu accepted", i);
    np_face_free(b);
  }
  /* A face printing a character its font lacks is refused (here the euro
   * sign, absent from every face subset); the same face without it loads. */
  const char *stem = strrchr(path, '/') + 1;
  char font_from[600], font_to[600];
  snprintf(font_from, sizeof font_from, "%.*s/%s", (int)(stem - 1 - path), path, font_name);
  snprintf(font_to, sizeof font_to, "%s/%s", tmp, font_name);
  FILE *fi = fopen(font_from, "rb"), *fo = fopen(font_to, "wb");
  char chunk[4096];
  size_t got;
  while (fi && fo && (got = fread(chunk, 1, sizeof chunk, fi)) > 0)
    fwrite(chunk, 1, got, fo);
  if (fi) fclose(fi);
  if (fo) fclose(fo);
  static const char *glyph_case[] = {"\xe2\x82\xac", "H<>H", "H\xe2\x89\xb7H"}; /* euro; H≷H, made of < and > */
  bool has_pieces = true;     /* a face's own small font may have no < and > to make it of */
  for (int i = 0; i < 3; i++) {
    FILE *out = fopen(file, "wb");
    fprintf(out, "face 1\nsize 100 100\nfont regular \"%s\"\n"
                 "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\n"
                 "key 1 60 60 20 20\ntext 50 50 10 #ffffff center \"%s\"\n", font_name, glyph_case[i]);
    fclose(out);
    error[0] = 0;
    np_face *g = np_face_load(file, error, sizeof error);
    if (i == 0)
      CHECK(!g && strstr(error, "U+20AC"), "missing glyph accepted: %s", error);
    else if (i == 1)
      has_pieces = g != NULL;
    else
      CHECK(g || !has_pieces, "composed H\u2277H refused: %s", error);
    np_face_free(g);
  }
  /* Medium text without a medium font is drawn in the regular one. */
  {
    FILE *out = fopen(file, "wb");
    fprintf(out, "face 1\nsize 100 100\nfont regular \"%s\"\n"
                 "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\n"
                 "key 1 60 60 20 20\ntext 50 50 10 #ffffff center medium \"H\"\n", font_name);
    fclose(out);
    error[0] = 0;
    np_face *g = np_face_load(file, error, sizeof error);
    CHECK(g && np_face_font(g, NP_FACE_MEDIUM) && !strcmp(np_face_font(g, NP_FACE_MEDIUM), np_face_font(g, 0)),
          "medium text without a medium font: %s", error);
    np_face_free(g);
  }
  /* "uniform AX AY" (0.16): a shape keeps its proportions at
   * any stretch, scaled by s about its anchor, which maps like a point. An
   * ellipse beside it without the clause stretches per axis. */
  {
    FILE *out = fopen(file, "wb");
    fprintf(out, "face 1\nsize 100 100\naspect 0.5 2\nfont regular \"%s\"\n"
                 "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\nkey 1 60 60 20 20\n"
                 "ellipse 20 70 10 10 fill #000000 uniform 25 75\n"
                 "rect 10 70 20 10 fill #0000ff uniform 25 75\n"
                 "ellipse 40 70 10 10 fill #000000\n"
                 "text 30 40 8 #ffffff left uniform 25 40 \"H\"\n"
                 "text 40 40 8 #ffffff left bold uniform 25 40 \"H\"\n"
                 "text 40 50 8 #ffffff left \"H\"\n"
                 "line 30 60 40 55 1 #ffffff uniform 25 60\n", font_name);
    fclose(out);
    error[0] = 0;
    np_face *g = np_face_load(file, error, sizeof error);
    CHECK(g, "uniform face refused: %s", error);
    static const int sizes[][2] = {{100, 100}, {200, 100}, {100, 200}, {173, 91}, {64, 128}};
    for (int k = 0; g && k < 5; k++) {
      np_face_layout U;
      CHECK(np_face_resolve(g, sizes[k][0], sizes[k][1], &U), "uniform resolve %dx%d", sizes[k][0], sizes[k][1]);
      const np_face_draw *disc = &U.draw[0], *frame = &U.draw[1], *plain = &U.draw[2];
      double ax = U.ox + 25 * U.sx, ay = U.oy + 75 * U.sy;
      CHECK(disc->uniform && frame->uniform && !plain->uniform, "uniform flags");
      CHECK(fabs(disc->w - disc->h) < 1e-9 && fabs(disc->w - 10 * U.s) < 1e-9, "disc not round at %dx%d",
            sizes[k][0], sizes[k][1]);
      CHECK(fabs(disc->x + disc->w / 2 - ax) < 1e-9 && fabs(disc->y + disc->h / 2 - ay) < 1e-9,
            "disc off its anchor at %dx%d", sizes[k][0], sizes[k][1]);
      CHECK(fabs(frame->w - 2 * frame->h) < 1e-9 && fabs(frame->x - (ax - 15 * U.s)) < 1e-9,
            "frame not 2:1 about its anchor at %dx%d", sizes[k][0], sizes[k][1]);
      CHECK(fabs(plain->w - 10 * U.sx) < 1e-9 && fabs(plain->h - 10 * U.sy) < 1e-9,
            "plain ellipse not stretched at %dx%d", sizes[k][0], sizes[k][1]);
      /* Two text pieces sharing a uniform anchor keep their spacing (10 s);
       * a plain one's anchor maps per axis. */
      const np_face_draw *p1 = &U.draw[3], *p2 = &U.draw[4], *p3 = &U.draw[5];
      double tx = U.ox + 25 * U.sx, ty = U.oy + 40 * U.sy;
      CHECK(p1->uniform && p2->uniform && !p3->uniform && p2->bold == NP_FACE_BOLD, "text uniform flags");
      CHECK(fabs(p1->x - (tx + 5 * U.s)) < 1e-9 && fabs(p2->x - (tx + 15 * U.s)) < 1e-9 &&
                fabs(p1->y - ty) < 1e-9 && fabs(p2->x - p1->x - 10 * U.s) < 1e-9,
            "text pieces apart at %dx%d", sizes[k][0], sizes[k][1]);
      CHECK(fabs(p3->x - (U.ox + 40 * U.sx)) < 1e-9 && fabs(p3->y - (U.oy + 50 * U.sy)) < 1e-9,
            "plain text anchor at %dx%d", sizes[k][0], sizes[k][1]);
      /* A uniform line keeps its slope and length in s (traced script). */
      const np_face_draw *ln = &U.draw[6];
      CHECK(ln->uniform && fabs(ln->x - (U.ox + 25 * U.sx + 5 * U.s)) < 1e-9 &&
                fabs(ln->y - (U.oy + 60 * U.sy)) < 1e-9 && fabs(ln->w - 10 * U.s) < 1e-9 &&
                fabs(ln->h + 5 * U.s) < 1e-9 && fabs(ln->width - U.s) < 1e-9,
            "uniform line at %dx%d", sizes[k][0], sizes[k][1]);
      np_face_layout_free(&U);
    }
    np_face_free(g);
    static const char *bad_uniform[] = {
        "ellipse 20 70 10 10 fill #000000 uniform 25", "ellipse 20 70 10 10 fill #000000 uniform x 75",
        "ellipse 20 70 10 10 fill #000000 uniform 25 75 uniform 25 75",
        "text 1 1 5 #ffffff left uniform 25 \"H\"", "text 1 1 5 #ffffff left uniform 25 x \"H\"",
        "text 1 1 5 #ffffff left uniform 25 40 bold \"H\"", "text 1 1 5 #ffffff left bold bold \"H\"",
        "line 1 1 5 5 1 #ffffff uniform 25", "line 1 1 5 5 1 #ffffff center 25 40"};
    for (int k = 0; k < 9; k++) {
      out = fopen(file, "wb");
      fprintf(out, "face 1\nsize 100 100\n%s\n", bad_uniform[k]);
      fclose(out);
      error[0] = 0;
      g = np_face_load(file, error, sizeof error);
      CHECK(!g && error[0], "malformed uniform %d accepted", k);
      np_face_free(g);
    }
    printf("PASS uniform shapes, lines and text keep their proportions about their anchor at 5 sizes; 9 malformed refused\n");
  }
  /* "path" (0.16: traced lettering, filled): a square ring, its
   * hole wound the other way, fills the ring and leaves the hole; "path+"
   * continues it; a uniform square stays square when the face stretches. */
  {
    FILE *out = fopen(file, "wb");
    fprintf(out, "face 1\nsize 100 100\naspect 0.5 2\nfont regular \"%s\"\n"
                 "color bg #000000\ncolor ink #ffffff\nbackground bg\n"
                 "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\nkey 1 60 60 20 20\n"
                 "path ink M 10 30 L 40 30 L 40 60 L 10 60\n"
                 "path+ M 20 40 L 20 50 L 30 50 L 30 40\n"
                 "path ink uniform 75 30 M 70 25 L 80 25 Q 82 30 80 35 L 70 35\n", font_name);
    fclose(out);
    error[0] = 0;
    np_face *g = np_face_load(file, error, sizeof error);
    CHECK(g, "path face refused: %s", error);
    static const int sizes[][2] = {{100, 100}, {200, 100}};
    for (int k = 0; g && k < 2; k++) {
      int w = sizes[k][0], h = sizes[k][1];
      np_face_layout P;
      CHECK(np_face_resolve(g, w, h, &P), "path resolve %dx%d", w, h);
      uint32_t *px = calloc((size_t)w * h, sizeof *px);
      CHECK(px && np_face_paint(g, &P, px), "path paint %dx%d", w, h);
      double sx = P.sx, sy = P.sy;
      uint32_t ring = px[(int)(P.oy + 35 * sy) * w + (int)(P.ox + 15 * sx)];
      uint32_t hole = px[(int)(P.oy + 45 * sy) * w + (int)(P.ox + 25 * sx)];
      uint32_t outside = px[(int)(P.oy + 70 * sy) * w + (int)(P.ox + 25 * sx)];
      CHECK((ring & 0xffffff) == 0xffffff && (hole & 0xffffff) == 0 && (outside & 0xffffff) == 0,
            "path ring %08x hole %08x outside %08x at %dx%d", ring, hole, outside, w, h);
      CHECK(P.draw[0].kind == NP_FACE_PATH && P.draw[0].path_count == 8 && P.draw[1].path_count == 4,
            "path vertices %d %d", P.draw[0].path_count, P.draw[1].path_count);
      /* The uniform square: 10 x 10 design px at s, about (75, 30). */
      double cx = P.ox + 75 * sx, cy = P.oy + 30 * sy, half = 5 * P.s;
      int filled = 0, wrong = 0;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          bool in = fabs(x + 0.5 - cx) < half - 1 && fabs(y + 0.5 - cy) < half - 1;
          bool out2 = fabs(x + 0.5 - cx) > half + 4 * P.s || fabs(y + 0.5 - cy) > half + 1;
          bool lit = (px[(size_t)y * w + x] & 0xffffff) == 0xffffff;
          filled += in && lit;
          wrong += (in && !lit) || (out2 && lit && x > P.ox + 60 * sx);
        }
      CHECK(filled > 0 && !wrong, "uniform path at %dx%d: %d filled, %d wrong", w, h, filled, wrong);
      free(px);
      np_face_layout_free(&P);
    }
    np_face_free(g);
    /* "C C1X C1Y C2X C2Y X Y", a cubic. A quadratic raised to a cubic is the same
     * curve, so the two halves of this face (the second shifted by 100) draw alike. */
    {
      out = fopen(file, "wb");
      fprintf(out, "face 1\nsize 200 70\nfont regular \"%s\"\n"
                   "color bg #000000\ncolor ink #ffffff\nbackground bg\n"
                   "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\nkey 1 170 45 20 20\n"
                   "path ink M 10 10 Q 30 50 50 10 L 50 60 L 10 60\n"
                   "path ink M 110 10 C 123.3333 36.6667 136.6667 36.6667 150 10 L 150 60 L 110 60\n", font_name);
      fclose(out);
      error[0] = 0;
      g = np_face_load(file, error, sizeof error);
      CHECK(g, "cubic path face refused: %s", error);
      np_face_layout P;
      CHECK(g && np_face_resolve(g, 400, 140, &P), "cubic resolve");
      uint32_t *px = g ? calloc((size_t)400 * 140, sizeof *px) : NULL;
      CHECK(px && np_face_paint(g, &P, px), "cubic paint");
      int lit = 0, differ = 0;
      for (int y = 0; px && y < 140; y++)
        for (int x = 0; x < 200; x++) {
          int a = px[(size_t)y * 400 + x] & 255, b = px[(size_t)y * 400 + x + 200] & 255;
          lit += a > 128;
          differ += abs(a - b) > 40;
        }
      CHECK(lit > 3000 && differ < 20, "cubic equals its quadratic: %d lit, %d differ", lit, differ);
      CHECK(P.draw[1].path_count == 4 && P.draw[1].path[1].type == NP_FACE_PATH_CUBIC, "cubic vertex kept");
      free(px);
      np_face_layout_free(&P);
      np_face_free(g);
      static const char *bad_cubic[] = {"path #ffffff M 1 1 C 2 2 3 3 4", "path #ffffff C 1 1 2 2 3 3",
                                        "path #ffffff M 1 1 C 2 2 3 x 4 4"};
      for (int k = 0; k < 3; k++) {
        out = fopen(file, "wb");
        fprintf(out, "face 1\nsize 100 100\n%s\n", bad_cubic[k]);
        fclose(out);
        error[0] = 0;
        g = np_face_load(file, error, sizeof error);
        CHECK(!g && error[0], "malformed cubic %d accepted", k);
        if (g) np_face_free(g);
      }
      printf("PASS cubic path: equals its quadratic, vertex kept, 3 malformed refused\n");
    }
    static const char *bad_path[] = {
        "path #ffffff L 1 1 L 5 5", "path #ffffff M 1 1 L 5", "path #ffffff M 1 1 Z 5 5",
        "path #ffffff M 1 1 Q 2 2 3", "path nosuch M 1 1 L 5 5", "path+ M 1 1 L 5 5",
        "path #ffffff uniform 1 M 1 1 L 2 2", "path #ffffff M 1 x L 2 2"};
    for (int k = 0; k < 8; k++) {
      out = fopen(file, "wb");
      fprintf(out, "face 1\nsize 100 100\n%s\n", bad_path[k]);
      fclose(out);
      error[0] = 0;
      g = np_face_load(file, error, sizeof error);
      CHECK(!g && error[0], "malformed path %d accepted", k);
      np_face_free(g);
    }
    printf("PASS paths fill with holes and continue with path+; a uniform path keeps its shape; 8 malformed refused\n");
  }
  unlink(font_to);
  unlink(file);
  rmdir(tmp);
  printf("PASS %zu malformed faces rejected with messages; a missing glyph (U+20AC) is refused\n",
         sizeof bad / sizeof bad[0]);
  return failures != 0;
}

static bool copy(const char *from, const char *to) {
  FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
  bool ok = in && out;
  static char buf[65536];   // static: 64 KB on the wasm stack overflows (wasm default STACK_SIZE is 64 KB)
  size_t n;
  while (ok && (n = fread(buf, 1, sizeof buf, in)) > 0)
    ok = fwrite(buf, 1, n, out) == n;
  if (in) fclose(in);
  if (out && fclose(out)) ok = false;
  return ok;
}

static np_face_box key_box(np_app *a, int code) {
  for (int i = 0; i < a->kml->button_count; i++)
    if (a->kml->button[i]->user_keycode == code)
      return (np_face_box){a->kml->button[i]->offset.x, a->kml->button[i]->offset.y,
                           a->kml->button[i]->size.width, a->kml->button[i]->size.height};
  return (np_face_box){0, 0, 0, 0};
}

/* The gap test's keys: 11 and its neighbours 12 (right) and the key nearest
 * below it in its column (21 on most keyboards). F is under
 * A on the portrait 16C, so the key below is 16 there: the gap between 11 and
 * 16 is the one to test. A keyboard without 12 (the HP-01: 12 is left of 11)
 * uses key 11's nearest neighbour to the right in its row. */
static void neighbours(np_app *a, np_face_box *k11, np_face_box *right, np_face_box *below) {
  *right = key_box(a, 12);
  if (!(right->w && right->x > k11->x))
    *right = (np_face_box){0, 0, 0, 0};
  *below = (np_face_box){0, 0, 0, 0};
  for (int i = 0; i < a->kml->button_count; i++) {
    np_face_box b = {a->kml->button[i]->offset.x, a->kml->button[i]->offset.y,
                     a->kml->button[i]->size.width, a->kml->button[i]->size.height};
    if (!right->w && abs(b.y - k11->y) < k11->h / 2 && b.x > k11->x && (!right->w || b.x < right->x))
      *right = b;
    if (abs(b.x - k11->x) < k11->w / 2 && b.y > k11->y && (!below->w || b.y < below->y))
      *below = b;
  }
  CHECK(right->w && below->w, "no neighbours of key 11 for the gap test");
}

/* Run for ms of wall-clock time, as the frontends do (np_tick). The HP-41
 * sleeps between keystrokes and only np_tick paces and wakes it: with bare
 * sim_advance it reads a key but never finishes the operation (2 ENTER 3 +
 * stays 3). Other models keep their cycle counts. */
static void run_for(np_app *a, unsigned cycles, int ms) {
  if (np_capabilities(a) & NP_CAP_HP41)
    for (int i = 0; i < ms; i += 10) np_tick(a, 0.01);
  else
    sim_advance(a->sim, cycles);
}
static void click(np_app *a, int x, int y) {
  np_pointer_id(a, 0, x, y, true);
  run_for(a, 30000, 120);
  np_pointer_id(a, 0, x, y, false);
  run_for(a, 200000, 250);
}
/* The app test's keys (KEYS above). */
static int key_on = 41, key_clear = 35, key_2 = 38, key_enter = 36, key_3 = 39, key_plus = 40;
/* 2 ENTER 3 + after switching on and clearing. */
static void press(np_app *a, int code);
static void two_plus_three(np_app *a) {
  if (key_on >= 0 && !np_display_text(a)[strspn(np_display_text(a), " ")])
    press(a, key_on);
  press(a, key_clear); /* clears Pr Error / MEMORY CLEAR */
  press(a, key_2); press(a, key_enter); press(a, key_3); press(a, key_plus);
}
static void press(np_app *a, int code) {
  np_face_box b = key_box(a, code);
  click(a, b.x + b.w / 2, b.y + b.h / 2);
}

static double now_ms(void);
static double cpu_ms(void);
static int app_tests(const char *stock_kml, const char *adaptive_dir, const char *x5,
                     const char *x8, const char *x11) {
  char tmp[] = "/tmp/np-face-app-XXXXXX", kml[600], from[600], to[600], state[600], model[64];
  CHECK(mkdtemp(tmp), "mkdtemp");
  const char *stem = strrchr(stock_kml, '/') ? strrchr(stock_kml, '/') + 1 : stock_kml;
  snprintf(model, sizeof model, "%.*s", (int)(strrchr(stem, '.') - stem), stem);
  snprintf(kml, sizeof kml, "%s/%s.kml", tmp, model);
  snprintf(from, sizeof from, "%s/%s.kml", adaptive_dir, model);
  CHECK(copy(from, kml), "stage kml");
  DIR *dir = opendir(adaptive_dir); /* the face and its fonts */
  CHECK(dir, "open %s", adaptive_dir);
  for (struct dirent *e; dir && (e = readdir(dir));) {
    size_t n = strlen(e->d_name);
    if ((n > 5 && !strcmp(e->d_name + n - 5, ".face")) ||
        (n > 4 && !strcmp(e->d_name + n - 4, ".ttf"))) {
      snprintf(from, sizeof from, "%s/%s", adaptive_dir, e->d_name);
      snprintf(to, sizeof to, "%s/%s", tmp, e->d_name);
      CHECK(copy(from, to), "stage %s", e->d_name);
    }
  }
  if (dir)
    closedir(dir);
  snprintf(from, sizeof from, "%.*s.ncd", (int)(strrchr(stock_kml, '.') - stock_kml), stock_kml);
  snprintf(to, sizeof to, "%s/%s.ncd", tmp, model);
  CHECK(copy(from, to), "stage ncd");
  snprintf(state, sizeof state, "%s/state.nst", tmp);
  if (failures)
    return 1;

  int sizes[NSIZES][2];
  np_app *first = np_open(kml);
  CHECK(first && np_is_adaptive(first), "open adaptive skin: %s", np_open_error());
  if (!first)
    return 1;
  for (int n = 0; n < NSIZES; n++)
    size_for(first->face, n, &sizes[n][0], &sizes[n][1]);
  np_close(first);
  np_app *probe = np_open(stock_kml);
  CHECK(probe, "open stock skin: %s", np_open_error());
  const int stock_width = probe ? probe->width : 0;
  const bool bitmap_skin = probe && !np_is_adaptive(probe); /* the HP-10 has only its default face */
  np_close(probe);
  for (int n = 0; n < NSIZES; n++) {
    int W = sizes[n][0], H = sizes[n][1];
    np_app *a = np_open(kml);
    CHECK(a, "open adaptive skin: %s", np_open_error());
    if (!a)
      return 1;
    CHECK(np_is_adaptive(a) && a->width == np_face_design_width(a->face) &&
              a->height == np_face_design_height(a->face), "design size");
    CHECK(np_set_render_size(a, W, H) && a->width == W && a->height == H, "%dx%d", W, H);
    CHECK(np_render(a), "render %dx%d", W, H);
    sim_advance(a->sim, 300000);
    two_plus_three(a);
    sim_advance(a->sim, 300000);
    char result[64];
    snprintf(result, sizeof result, "%s", np_display_text(a));
    CHECK(strstr(result, x5), "%dx%d pointer arithmetic: \"%s\"", W, H, result);
    /* Every key answers at its centre and 30 % in from its corner; the gap
     * between two keys answers nothing. */
    int mapped = 0;
    for (int i = 0; i < a->kml->button_count; i++) {
      kml_button_t *b = a->kml->button[i];
      if (a->kml->has_paper_button && b->user_keycode == 255) /* the paper advance: its own check below */
        continue;
      int pts[2][2] = {{b->offset.x + b->size.width / 2, b->offset.y + b->size.height / 2},
                       {b->offset.x + b->size.width * 3 / 10, b->offset.y + b->size.height * 3 / 10}};
      for (int p = 0; p < 2; p++) {
        np_pointer_id(a, 0, pts[p][0], pts[p][1], true);
        CHECK(a->pressed == b->user_keycode, "%dx%d key %d point %d got %d", W, H,
              b->user_keycode, p, a->pressed);
        mapped += a->pressed == b->user_keycode;
        np_pointer_id(a, 0, pts[p][0], pts[p][1], false);
        sim_advance(a->sim, 20000);
      }
    }
    np_face_box k11 = key_box(a, 11), k12, k21;
    neighbours(a, &k11, &k12, &k21);
    np_pointer_id(a, 0, (k11.x + k11.w + k12.x) / 2, k11.y + k11.h / 2, true);
    CHECK(a->pressed == NP_NO_KEY, "%dx%d horizontal gap pressed %d", W, H, a->pressed);
    np_pointer_id(a, 0, 0, 0, false);
    np_pointer_id(a, 0, k11.x + k11.w / 2, (k11.y + k11.h + k21.y) / 2, true);
    CHECK(a->pressed == NP_NO_KEY, "%dx%d vertical gap pressed %d", W, H, a->pressed);
    np_pointer_id(a, 0, 0, 0, false);
    /* At every size, the control beside the roll preserves printed lines. */
    if (a->kml->has_paper_button) {
      kml_offset_t po = a->kml->paper_button_offset;
      kml_size_t psz = a->kml->paper_button_size;
      int px = po.x + psz.width / 2, py = po.y + psz.height / 2;
      CHECK(np_paper_button_at(a, px, py) && !np_point_on_key(a, px, py), "paper button is no key");
      CHECK(a->paper_lines > 0, "%dx%d the printer printed", W, H);
      unsigned printed = a->paper_lines;
      np_pointer_id(a, 0, px, py, true);
      CHECK(a->pressed == NP_NO_KEY && a->paper_lines >= printed,
            "%dx%d paper button: pressed %d, %u lines left", W, H, a->pressed, a->paper_lines);
      np_pointer_id(a, 0, 0, 0, false);
    }
    printf("PASS app %dx%d: 2 ENTER 3 + by pointer = \"%s\", %d/%d key points, gaps inert\n",
           W, H, result, mapped, 2 * a->kml->button_count);
    np_close(a);
  }

  /* Live resize keeps the calculator; state is interchangeable with the
   * stock bitmap skin in both directions. */
  np_app *a = np_open(kml);
  CHECK(a, "reopen");
  sim_advance(a->sim, 300000);
  two_plus_three(a);
  sim_advance(a->sim, 300000);
  /* np_face_rect describes the layout a size gets — the face's
   * rectangle in the raster just laid out — and, asked for a size before the resize, the
   * layout that resize then makes (what a frontend maps a held raster onto). */
  int predicted[5] = {0};
  for (int n = 0; n < NSIZES; n++) {
    CHECK(np_set_render_size(a, sizes[n][0], sizes[n][1]), "resize");
    sim_advance(a->sim, 50000);
    CHECK(strstr(np_display_text(a), x5), "resize %d keeps X", n);
    int rect[5], dw = np_face_design_width(a->face), dh = np_face_design_height(a->face);
    np_face_layout L;
    CHECK(np_face_rect(a, sizes[n][0], sizes[n][1], rect) && np_face_resolve(a->face, a->width, a->height, &L),
          "face rect %d", n);
    int x = (int)lround(L.ox), y = (int)lround(L.oy);
    CHECK(rect[0] == x && rect[1] == y &&
              rect[2] == lround(L.ox + dw * L.sx) - x && rect[3] == lround(L.oy + dh * L.sy) - y &&
              rect[4] == (dw >= dh ? 'L' : 'P'),
          "face rect %d is the face's rectangle in the layout", n);
    if (n)
      CHECK(!memcmp(rect, predicted, sizeof rect), "face rect %d was known before the resize", n);
    if (n + 1 < NSIZES)
      CHECK(np_face_rect(a, sizes[n + 1][0], sizes[n + 1][1], predicted), "face rect %d in advance", n + 1);
    np_face_layout_free(&L);
  }
  CHECK(!np_set_render_size(a, 10, 10) && a->width == sizes[NSIZES - 1][0], "bad size keeps previous");
  /* Resize cost (acceptance: under 50 ms at 1920x1080 on a desktop). The
   * bound applies to the thread's CPU time, which measures the work and is
   * not inflated when the full CTest suite runs in parallel (wall time was:
   * 59 ms under -j8 load against 27-32 ms alone). It is asserted only in
   * optimized, non-sanitizer builds; wall time is reported as well. */
  double least_cpu = DBL_MAX, worst_cpu = 0, worst_wall = 0;
  for (int i = 0; i < 5; i++) {
    /* Each run has sizes of its own: a size just left is kept painted, and taking it back
     * costs next to nothing. */
    CHECK(np_set_render_size(a, 1280 - 2 * i, 800 - i), "warm");
    double c0 = cpu_ms(), w0 = now_ms();
    CHECK(np_set_render_size(a, 1920 - 2 * i, 1080 - i), "about 1920x1080");
    double cpu = cpu_ms() - c0, wall = now_ms() - w0;
    if (cpu < least_cpu) least_cpu = cpu;
    if (cpu > worst_cpu) worst_cpu = cpu;
    if (wall > worst_wall) worst_wall = wall;
  }
#if defined(__OPTIMIZE__) && !defined(__SANITIZE_ADDRESS__) && !NP_HAS_ASAN
  /* CPU time is still inflated on a heavily shared host (55-64 ms seen at
   * load average 35 against ~30 ms alone): caches and SMT siblings are shared.
   * The 50 ms acceptance budget is enforced with NP_PERF_STRICT=1 on a quiet
   * machine, on the worst of the five runs. Otherwise the ceiling is 3x, on the
   * least of them: a slower program makes all five slow, a busy machine only some. */
  if (getenv("NP_PERF_STRICT"))
    CHECK(worst_cpu < 50, "resize to 1920x1080 took %.1f ms of CPU", worst_cpu);
  else {
    CHECK(least_cpu < 150, "resize to 1920x1080 took at least %.1f ms of CPU in 5 runs (3x budget)", least_cpu);
    if (worst_cpu >= 50)
      printf("PERF WARNING resize budget 50 ms exceeded on this host (set NP_PERF_STRICT=1 to enforce)\n");
  }
#endif
  printf("PASS resize to 1920x1080: 5 runs, least %.1f ms CPU, worst %.1f ms CPU, %.1f ms wall\n", least_cpu, worst_cpu,
         worst_wall);
  CHECK(np_state_save(a, state), "save");
  np_close(a);
  np_app *s = np_open(stock_kml);
  CHECK(s && np_state_restore(s, state), "stock restores adaptive state");
  sim_advance(s->sim, 100000);
  CHECK(strstr(np_display_text(s), x5), "stock shows \"%s\"", np_display_text(s));
  press(s, key_3); press(s, key_plus); /* 3 + by the stock skin's own geometry */
  sim_advance(s->sim, 200000);
  CHECK(strstr(np_display_text(s), x8), "stock arithmetic \"%s\"", np_display_text(s));
  CHECK(np_state_save(s, state), "save stock");
  np_close(s);
  a = np_open(kml);
  CHECK(a && np_state_restore(a, state), "adaptive restores stock state");
  sim_advance(a->sim, 100000);
  CHECK(strstr(np_display_text(a), x8), "adaptive shows \"%s\"", np_display_text(a));
  np_close(a);
  printf("PASS live resize keeps state; state interchangeable with the stock skin\n");
  /* Skin preflight and live skin selection (Win32 Select skin, Android). */
  np_skin_info info;
  char error[512];
  np_app *design = np_open(kml);
  CHECK(design && np_skin_preflight(kml, &info, error, sizeof error) && !strcmp(info.model, model) &&
            info.width == design->width && info.height == design->height, "preflight: %s", error);
  const int design_width = design ? design->width : 0;
  np_close(design);
  np_app *live = np_open(stock_kml);
  CHECK(live, "stock");
  sim_advance(live->sim, 300000);
  two_plus_three(live);
  sim_advance(live->sim, 200000);
  sim_t *machine = live->sim;
  CHECK(np_select_skin(live, kml, error, sizeof error), "select adaptive: %s", error);
  CHECK(live->sim == machine && np_is_adaptive(live) && live->width == design_width, "same machine, adaptive");
  CHECK(np_set_render_size(live, 900, 350) && np_render(live), "resize after selection");
  press(live, key_3); press(live, key_plus); /* 3 + through the adaptive geometry */
  sim_advance(live->sim, 200000);
  CHECK(strstr(np_display_text(live), x8), "after selection \"%s\"", np_display_text(live));
  CHECK(np_select_skin(live, stock_kml, error, sizeof error), "back to stock: %s", error);
  CHECK(live->sim == machine && np_is_adaptive(live) == !bitmap_skin && live->width == stock_width &&
            (!bitmap_skin || !np_set_render_size(live, 900, 350)), "stock again");
  press(live, key_3); press(live, key_plus);
  sim_advance(live->sim, 200000);
  CHECK(strstr(np_display_text(live), x11), "stock after switch \"%s\"", np_display_text(live));
  np_close(live);
  printf("PASS preflight; live Select skin stock -> adaptive (resized) -> stock keeps the machine\n");
  CHECK(!np_set_render_size(NULL, 558, 350), "NULL app");
  np_app *bitmap = np_open(stock_kml);
  CHECK(bitmap && (np_is_adaptive(bitmap) ||
                   (!np_set_render_size(bitmap, 900, 350) && bitmap->width == stock_width)),
        "bitmap skins ignore render sizes");
  np_close(bitmap);
  char cleanup[700];
  snprintf(cleanup, sizeof cleanup, "rm -rf '%s'", tmp);
  if (system(cleanup) != 0)
    fprintf(stderr, "warning: could not remove %s\n", tmp);
  return failures != 0;
}

/* ---- two faces: landscape and portrait ----------- */

/* A portrait face for the test, derived from the real landscape face: the
 * same fonts, colours, display, digits, segments and annunciators (moved to
 * centre the glass; its own LCD colours), the keys in 5 columns by 8 rows (listed in reverse
 * order), 427x810 where the landscape face is 566 wide. variant: 0 as described,
 * 1 aspect limits 1 1, 2 key 11 renumbered 99, 3 annunciator 10 dropped,
 * 4 segment i dropped, 5 ten digits. */
static bool write_portrait(const char *landscape, const char *out_path, int variant) {
  FILE *in = fopen(landscape, "r"), *out = in ? fopen(out_path, "w") : NULL;
  if (!out) {
    if (in) fclose(in);
    return false;
  }
  char line[1024], keys[NP_FACE_MAX_KEYS][96];
  double units = 566; /* the landscape face's width: this one keeps its scale */
  while (fgets(line, sizeof line, in) && sscanf(line, "size %lf", &units) != 1) {}
  rewind(in);
  const double q = units / 566;
  fprintf(out, "face 1\nsize %d %d\naspect %s\n", (int)(427 * q), (int)(810 * q), variant == 1 ? "1 1" : "0.45 2.2");
  int key = 0;
  bool body = false;
  while (fgets(line, sizeof line, in)) {
    char word[32] = "";
    sscanf(line, "%31s", word);
    double x, y, w, h;
    int n, code;
    char rest[900];
    if (!strcmp(word, "font") || !strcmp(word, "color"))
      fputs(line, out);
    else if (!strcmp(word, "background")) {
      fputs(line, out);
      body = true;
    } else if (!strcmp(word, "segment")) {
      if (!(variant == 4 && line[8] == 'i'))
        fputs(line, out);
    } else if (!strcmp(word, "display") &&
               sscanf(line, "display %lf %lf %lf %lf %899[^\n]", &x, &y, &w, &h, rest) == 5)
      fprintf(out, "display %g %g %g %g #b0b89a #101010\n", x - 12 * q, y, w, h); /* own LCD colours */
    else if (!strcmp(word, "sign"))
      fputs(line, out);
    else if (!strcmp(word, "digits") &&
             sscanf(line, "digits %d %lf %lf %lf %lf", &n, &x, &y, &w, &h) == 5)
      fprintf(out, "digits %d %g %g %g %g\n", variant == 5 ? n - 1 : n, x - 12 * q, y, w, h);
    else if (!strcmp(word, "annunciator") &&
             sscanf(line, "annunciator %d %lf %899[^\n]", &n, &x, rest) == 3) {
      if (!(variant == 3 && n == 10))
        fprintf(out, "annunciator %d %g %s\n", n, x - 12 * q, rest);
    } else if (!strcmp(word, "key") && sscanf(line, "key %d", &code) == 1) {
      if (variant == 2 && code == 11)
        code = 99;
      if (key < NP_FACE_MAX_KEYS)
        snprintf(keys[key], sizeof keys[key], "key %d %g %g %g %g\n", code,
                 q * (10 + 85 * (key % 5)), q * (120 + 85 * (key / 5)), q * 66, q * 60);
      key++;
    }
    (void)body;
  }
  fprintf(out, "rect 0 0 %d %d fill #202020\n", (int)(427 * q), (int)(810 * q));
  /* Keys are written in reverse, so a key's index differs between the two
   * faces and only matching by key code finds it. */
  for (int i = key < NP_FACE_MAX_KEYS ? key : NP_FACE_MAX_KEYS; i-- > 0;)
    fputs(keys[i], out);
  fclose(in);
  return !fclose(out);
}

/* A KML naming faces: the template's face lines (one, or two once the
 * template names the portrait face) replaced by `faces`. */
static bool write_kml(const char *template_path, const char *out_path, const char *faces) {
  FILE *in = fopen(template_path, "r"), *out = in ? fopen(out_path, "w") : NULL;
  if (!out) {
    if (in) fclose(in);
    return false;
  }
  char line[1024];
  bool written = false;
  while (fgets(line, sizeof line, in)) {
    char word[32] = "";
    sscanf(line, "%31s", word);
    if (strcmp(word, "face"))
      fputs(line, out);
    else if (!written) {
      fputs(faces, out);
      written = true;
    }
  }
  fclose(in);
  return !fclose(out);
}

static bool mkdir_one(const char *path) {
#ifdef _WIN32
  return _mkdir(path) == 0;
#else
  return mkdir(path, 0700) == 0;
#endif
}

static bool same_geometry(const np_app *a, const np_app *b) {
  if (a->width != b->width || a->height != b->height ||
      a->kml->button_count != b->kml->button_count ||
      a->kml->orientation != b->kml->orientation ||
      memcmp(&a->kml->display_offset, &b->kml->display_offset, sizeof a->kml->display_offset) ||
      memcmp(&a->kml->display_size, &b->kml->display_size, sizeof a->kml->display_size) ||
      memcmp(&a->kml->digit_offset, &b->kml->digit_offset, sizeof a->kml->digit_offset) ||
      memcmp(&a->kml->digit_size, &b->kml->digit_size, sizeof a->kml->digit_size))
    return false;
  for (int i = 0; i < a->kml->button_count; i++) {
    const kml_button_t *x = a->kml->button[i], *y = NULL;
    for (int j = 0; j < b->kml->button_count; j++)
      if (b->kml->button[j]->user_keycode == x->user_keycode)
        y = b->kml->button[j];
    if (!y || memcmp(&x->offset, &y->offset, sizeof x->offset) ||
        memcmp(&x->size, &y->size, sizeof x->size))
      return false;
  }
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++)
    if (!a->kml->annunciator[i] != !b->kml->annunciator[i] ||
        (a->kml->annunciator[i] &&
         (memcmp(&a->kml->annunciator[i]->offset, &b->kml->annunciator[i]->offset,
                 sizeof a->kml->annunciator[i]->offset) ||
          memcmp(&a->kml->annunciator[i]->size, &b->kml->annunciator[i]->size,
                 sizeof a->kml->annunciator[i]->size))))
      return false;
  for (int i = 0; i < 3; i++)
    if (memcmp(a->kml->display_color[i], b->kml->display_color[i], sizeof(color_t)))
      return false;
  return !memcmp(a->base, b->base, (size_t)a->width * a->height * 4) &&
         !memcmp(a->ann, b->ann, (size_t)a->aw * a->ah * 4) &&
         a->sw == b->sw && a->sh == b->sh &&
         !memcmp(a->segments, b->segments, (size_t)a->sw * a->sh * 4);
}

/* real: a portrait face file to pair with the landscape one, or NULL for
 * the synthetic face of write_portrait. */
static int pair_run(const char *stock_kml, const char *adaptive_dir, const char *real) {
  char tmp[] = "/tmp/np-face-pair-XXXXXX", from[1200], to[1200], model[64];
  char landscape[900], portrait[900], kml[900], kml_p[900], kml_bad[900], error[512];
  CHECK(mkdtemp(tmp), "mkdtemp");
  const char *stem = strrchr(stock_kml, '/') ? strrchr(stock_kml, '/') + 1 : stock_kml;
  snprintf(model, sizeof model, "%.*s", (int)(strrchr(stem, '.') - stem), stem);
  DIR *dir = opendir(adaptive_dir);
  CHECK(dir, "open %s", adaptive_dir);
  for (struct dirent *e; dir && (e = readdir(dir));) {
    size_t n = strlen(e->d_name);
    if (n > 4 && !strcmp(e->d_name + n - 4, ".ttf")) {
      snprintf(from, sizeof from, "%s/%s", adaptive_dir, e->d_name);
      snprintf(to, sizeof to, "%s/%s", tmp, e->d_name);
      CHECK(copy(from, to), "stage %s", e->d_name);
    }
  }
  if (dir)
    closedir(dir);
  snprintf(from, sizeof from, "%s/%s.face", adaptive_dir, model);
  snprintf(landscape, sizeof landscape, "%s/%s.face", tmp, model);
  snprintf(portrait, sizeof portrait, "%s/%s-portrait.face", tmp, model);
  CHECK(copy(from, landscape) && (real ? copy(real, portrait) : write_portrait(landscape, portrait, 0)),
        "stage faces");
  printf("pair: %s with the %s portrait face\n", model, real ? real : "synthetic");
  snprintf(from, sizeof from, "%.*s.ncd", (int)(strrchr(stock_kml, '.') - stock_kml), stock_kml);
  snprintf(to, sizeof to, "%s/%s.ncd", tmp, model);
  CHECK(copy(from, to), "stage ncd");
  /* The portrait-first skin lives in its own folder, as <m>.kml beside the
   * same faces, fonts and NCD (np_open finds the NCD by the KML's stem). */
  char pdir[800];
  snprintf(pdir, sizeof pdir, "%s/p", tmp);
  CHECK(mkdir_one(pdir), "mkdir %s", pdir);
  dir = opendir(tmp);
  for (struct dirent *e; dir && (e = readdir(dir));) {
    size_t n = strlen(e->d_name);
    if ((n > 4 && !strcmp(e->d_name + n - 4, ".ttf")) || (n > 5 && !strcmp(e->d_name + n - 5, ".face")) ||
        (n > 4 && !strcmp(e->d_name + n - 4, ".ncd"))) {
      snprintf(from, sizeof from, "%s/%s", tmp, e->d_name);
      snprintf(to, sizeof to, "%s/%s", pdir, e->d_name);
      CHECK(copy(from, to), "stage %s", to);
    }
  }
  if (dir)
    closedir(dir);
  /* Landscape first (<m>-adaptive) and portrait first (<m>-portrait-adaptive),
   * as tools/prepare_models.py stages them. */
  char faces[256], faces_p[256];
  snprintf(faces, sizeof faces, "\tface \"%s.face\"\n\tface \"%s-portrait.face\"\n", model, model);
  snprintf(faces_p, sizeof faces_p, "\tface \"%s-portrait.face\"\n\tface \"%s.face\"\n", model, model);
  snprintf(from, sizeof from, "%s/%s.kml", adaptive_dir, model);
  snprintf(kml, sizeof kml, "%s/%s.kml", tmp, model);
  snprintf(kml_p, sizeof kml_p, "%s/%s.kml", pdir, model);
  snprintf(kml_bad, sizeof kml_bad, "%s/%s-bad.kml", tmp, model);
  CHECK(write_kml(from, kml, faces) && write_kml(from, kml_p, faces_p), "stage kml");
  if (failures)
    return 1;

  /* np_face_pick (0.16): portrait when the window is taller than
   * square, landscape when wider, the current face when exactly square. */
  np_face *L = np_face_load(landscape, error, sizeof error), *P = np_face_load(portrait, error, sizeof error);
  CHECK(L && P, "load: %s", error);
  if (!L || !P)
    return 1;
  CHECK(np_face_compatible(L, P, error, sizeof error), "compatible: %s", error);
  const int lw = np_face_design_width(L), lh = np_face_design_height(L);
  const int pw = np_face_design_width(P), ph = np_face_design_height(P);
  static const int picks[][2] = {{558, 350}, {427, 810}, {1920, 1080}, {1080, 2340},
                                 {2340, 1080}, {2000, 100}, {100, 2000}, {601, 600}, {600, 601}};
  for (size_t i = 0; i < sizeof picks / sizeof picks[0]; i++) {
    int w = picks[i][0], h = picks[i][1];
    const np_face *want = w > h ? L : P;
    CHECK(np_face_pick(L, P, w, h) == want && np_face_pick(P, L, w, h) == want,
          "pick %dx%d", w, h);
  }
  CHECK(np_face_pick(L, P, 600, 600) == L && np_face_pick(P, L, 600, 600) == P, "square keeps current");
  CHECK(np_face_pick(L, NULL, 100, 2000) == L && np_face_pick(L, P, 0, 10) == L, "no choice");
  if (!failures)
    printf("PASS pick: portrait when taller than square, landscape when wider, square keeps current\n");

  /* Mismatched pairs are refused by np_face_compatible, np_open and preflight. */
  static const char *why[] = {NULL, NULL, "key codes", "annunciator", "segments", "digit"};
  for (int v = 2; v <= 5; v++) {
    char bad_face[700], bad_faces[256];
    snprintf(bad_face, sizeof bad_face, "%s/bad%d.face", tmp, v);
    CHECK(write_portrait(landscape, bad_face, v), "write variant %d", v);
    np_face *B = np_face_load(bad_face, error, sizeof error);
    CHECK(B && !np_face_compatible(L, B, error, sizeof error) && strstr(error, why[v]),
          "variant %d accepted: %s", v, error);
    np_face_free(B);
    snprintf(bad_faces, sizeof bad_faces, "\tface \"%s.face\"\n\tface \"bad%d.face\"\n", model, v);
    CHECK(write_kml(from, kml_bad, bad_faces), "kml");
    np_skin_info info;
    np_app *b = np_open(kml_bad);
    CHECK(!b && !np_skin_preflight(kml_bad, &info, error, sizeof error) && strstr(error, why[v]),
          "variant %d skin accepted: %s", v, error);
    np_close(b);
  }
  /* A third face, or a second that does not load, is refused too. */
  snprintf(faces_p, sizeof faces_p, "\tface \"%s.face\"\n\tface \"%s-portrait.face\"\n\tface \"%s.face\"\n",
           model, model, model);
  CHECK(write_kml(from, kml_bad, faces_p) && !np_open(kml_bad), "three faces accepted");
  snprintf(faces_p, sizeof faces_p, "\tface \"%s.face\"\n\tface \"missing.face\"\n", model);
  CHECK(write_kml(from, kml_bad, faces_p) && !np_open(kml_bad), "missing second face accepted");
  np_face_free(L);
  np_face_free(P);
  if (!failures)
    printf("PASS mismatched key codes, annunciators, segments or digits, a third face and a missing face are refused\n");

  /* Preflight reports the first face's design size and orientation. */
  np_skin_info info;
  CHECK(np_skin_preflight(kml, &info, error, sizeof error) && info.width == lw &&
            info.height == lh && info.orientation == KML_ORIENTATION_HORIZONTAL, "preflight: %s", error);
  CHECK(np_skin_preflight(kml_p, &info, error, sizeof error) && info.width == pw &&
            info.height == ph && info.orientation == KML_ORIENTATION_VERTICAL, "preflight p: %s", error);

  /* The live app: rotate by resizing; the calculator, a held key and the
   * button records survive; the result equals a fresh open of the other face. */
  np_app *a = np_open(kml);
  CHECK(a, "open: %s", np_open_error());
  if (!a)
    return 1;
  CHECK(np_is_adaptive(a) && a->width == lw && a->height == lh &&
            np_face_design_width(a->face) == lw && a->face_alt, "opens landscape");
  kml_button_t *records[NP_FACE_MAX_KEYS];
  for (int i = 0; i < a->kml->button_count; i++)
    records[i] = a->kml->button[i];
  sim_advance(a->sim, 300000);
  if (!np_display_text(a)[strspn(np_display_text(a), " ")])
    press(a, 41);
  press(a, 35);
  static const int rotations[][2] = {{854, 1620}, {1116, 700}, {427, 810}, {558, 350},
                                     {500, 550}, {500, 540}, {1080, 2340}, {2340, 1080}};
  for (size_t n = 0; n < sizeof rotations / sizeof rotations[0]; n++) {
    int W = rotations[n][0], H = rotations[n][1];
    bool tall = H > W;   /* taller than square: the portrait face */
    CHECK(np_set_render_size(a, W, H) && a->width == W && a->height == H, "%dx%d", W, H);
    CHECK(np_face_design_width(a->face) == (tall ? pw : lw) &&
              np_face_design_width(a->face_alt) == (tall ? lw : pw), "%dx%d face", W, H);
    CHECK(a->kml->orientation == (W >= H ? KML_ORIENTATION_HORIZONTAL : KML_ORIENTATION_VERTICAL),
          "%dx%d orientation", W, H);
    for (int i = 0; i < a->kml->button_count; i++)
      CHECK(a->kml->button[i] == records[i], "%dx%d button record %d moved", W, H, i);
    CHECK(np_render(a), "render");
    /* Same geometry and art as opening the face that was picked directly. */
    np_app *fresh = np_open(tall ? kml_p : kml);
    CHECK(fresh && np_set_render_size(fresh, W, H) && same_geometry(a, fresh),
          "%dx%d differs from a fresh open", W, H);
    np_close(fresh);
    /* Keys answer where this face draws them: 1 ENTER n + with n = 1..8. */
    press(a, 37); press(a, 36);
    press(a, n < 3 ? 37 + (int)n : n < 6 ? 24 + (int)n : 11 + (int)n); press(a, 40);
    sim_advance(a->sim, 300000);
    char want[16];
    snprintf(want, sizeof want, "%d.0000", (int)n + 2);
    CHECK(strstr(np_display_text(a), want), "%dx%d 1 ENTER %d + = \"%s\"", W, H, (int)n + 1,
          np_display_text(a));
    if (!failures)
      printf("PASS %dx%d: %s face, 1 ENTER %d + = %s, same as a fresh open\n", W, H,
             tall ? "portrait" : "landscape", (int)n + 1, want);
  }
  /* A key held through a rotation stays held and enters its digit. */
  CHECK(np_set_render_size(a, 1116, 700), "landscape");
  np_face_box k = key_box(a, 39);
  np_pointer_id(a, 0, k.x + k.w / 2, k.y + k.h / 2, true);
  sim_advance(a->sim, 30000);
  CHECK(np_set_render_size(a, 854, 1620) && a->pressed == 39 &&
            np_face_design_width(a->face) == pw, "held key through rotation");
  np_pointer_id(a, 0, k.x + k.w / 2, k.y + k.h / 2, false);
  sim_advance(a->sim, 300000);
  CHECK(strstr(np_display_text(a), "3"), "held 3 entered: \"%s\"", np_display_text(a));
  /* A failed resize keeps the face and size. */
  CHECK(!np_set_render_size(a, 10, 10) && a->width == 854 && np_face_design_width(a->face) == pw,
        "bad size keeps the portrait face");
  /* Live Select skin swaps both faces in and out with the machine kept. */
  sim_t *machine = a->sim;
  CHECK(np_select_skin(a, stock_kml, error, sizeof error) && !a->face && !a->face_alt &&
            a->sim == machine, "to stock: %s", error);
  CHECK(np_select_skin(a, kml_p, error, sizeof error) && a->face && a->face_alt &&
            a->width == pw && a->sim == machine, "to portrait-first: %s", error);
  CHECK(np_set_render_size(a, 1116, 700) && np_face_design_width(a->face) == lw, "rotate after select");
  np_close(a);
  if (!failures)
    printf("PASS held key survives a rotation; failed resize keeps the face; Select skin carries both faces\n");

  char cleanup[800];
  snprintf(cleanup, sizeof cleanup, "rm -rf '%s'", tmp);
  if (system(cleanup) != 0)
    fprintf(stderr, "warning: could not remove %s\n", tmp);
  return failures != 0;
}

/* np_show_orientation shows the face of an orientation at its design size, without
 * a lock, so a frontend reopens a calculator in the orientation it was last shown in. */
static int show_orientation_tests(const char *kml) {
  np_app *a = np_open(kml);
  CHECK(a && np_has_two_orientations(a), "%s: an adaptive skin with two orientations", kml);
  if (!a || !np_has_two_orientations(a))
    return 1;
  const char standard = np_shown_orientation(a), other = standard == 'L' ? 'P' : 'L';
  CHECK(np_show_orientation(a, other) && np_shown_orientation(a) == other && !np_orientation_lock(a),
        "the other orientation (%c) is shown, unlocked", other);
  CHECK(a->width == np_face_design_width(a->face) && a->height == np_face_design_height(a->face),
        "it is shown at its design size, %dx%d", a->width, a->height);
  CHECK(np_show_orientation(a, standard) && np_shown_orientation(a) == standard && !np_orientation_lock(a),
        "and back (%c)", standard);
  CHECK(!np_show_orientation(a, 'X') && !np_show_orientation(a, 0) && np_shown_orientation(a) == standard,
        "another letter changes nothing");
  np_set_orientation_lock(a, other);
  CHECK(np_show_locked_face(a) && np_shown_orientation(a) == other && np_orientation_lock(a) == other,
        "the lock still shows its face");
  CHECK(!np_show_orientation(NULL, 'L'), "no calculator, nothing shown");
  np_close(a);
  if (!failures)
    printf("PASS show orientation\n");
  return failures ? 1 : 0;
}

static int pair_tests(const char *stock_kml, const char *adaptive_dir) {
  int result = pair_run(stock_kml, adaptive_dir, NULL);
  /* The generated portrait face beside the landscape one, once it exists. */
  char model[64], real[900];
  const char *stem = strrchr(stock_kml, '/') ? strrchr(stock_kml, '/') + 1 : stock_kml;
  snprintf(model, sizeof model, "%.*s", (int)(strrchr(stem, '.') - stem), stem);
  snprintf(real, sizeof real, "%s/%s-portrait.face", adaptive_dir, model);
  FILE *exists = fopen(real, "rb");
  if (exists) {
    fclose(exists);
    result |= pair_run(stock_kml, adaptive_dir, real);
  }
  return result;
}

/* ---- milestone 2: pixels ------------------------------------------ */

static uint64_t fnv(const uint32_t *p, size_t n) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < n; i++)
    for (int b = 0; b < 32; b += 8) { /* little-endian bytes, any host */
      h ^= p[i] >> b & 255;
      h *= 1099511628211ull;
    }
  return h;
}

/* Ink spread of one legend rendered alone: intensity-weighted standard
 * deviations in x and y. Their ratio is the legend's aspect; unlike a
 * bounding box it does not jump by whole pixels for small text. */
static bool ink_aspect(const np_face *f, const np_face_draw *d, double *ratio, double *sy) {
  int w = (int)ceil(d->size * 12 + 8), h = (int)ceil(d->size * 3 + 8);
  uint32_t *px = malloc((size_t)w * h * 4);
  if (!px)
    return false;
  double vx = 0, vy = 0;
  /* Average over a 4x4 grid of sub-pixel placements: the mean discrete
   * variance of an area-sampled shape is then its continuous variance plus
   * exactly 1/12 px^2 per axis (a pixel's own footprint), which is removed,
   * so even 4 px legends measure their glyph shape rather than the grid. */
  for (int phase = 0; phase < 16; phase++) {
    np_face_draw local = *d;
    local.x = w / 2.0 + (phase % 4) / 4.0;
    local.y = h / 2.0 + (phase / 4) / 4.0;
    local.align = NP_FACE_ALIGN_CENTER;
    if (!np_face_paint_item(f, &local, px, w, h)) {
      free(px);
      return false;
    }
    double sum = 0, mx = 0, my = 0, ax = 0, ay = 0;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        double v = px[y * w + x] & 255;
        sum += v; mx += v * x; my += v * y;
      }
    if (sum <= 0) {
      free(px);
      return false;
    }
    mx /= sum; my /= sum;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        double v = px[y * w + x] & 255;
        ax += v * (x - mx) * (x - mx); ay += v * (y - my) * (y - my);
      }
    vx += ax / sum / 16;
    vy += ay / sum / 16;
  }
  free(px);
  vx -= 1.0 / 12;
  vy -= 1.0 / 12;
  if (vx <= 0 || vy <= 0)
    return false;
  *ratio = sqrt(vx) / sqrt(vy);
  *sy = sqrt(vy);
  return true;
}

static const np_face_draw *find_text(const np_face_layout *L, const char *text, int bold) {
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].kind == NP_FACE_TEXT && L->draw[i].bold == bold && !strcmp(L->draw[i].text, text))
      return &L->draw[i];
  return NULL;
}

static double cpu_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
  return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static double now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static int pixel_tests(const char *face_path, const char *golden, bool write) {
  char error[512];
  np_face *f = np_face_load(face_path, error, sizeof error);
  CHECK(f, "%s", error);
  if (!f)
    return 1;
  FILE *gold = fopen(golden, write ? "wb" : "rb");
  CHECK(gold, "open %s", golden);
  if (!gold)
    return 1;
  /* Text aspect (acceptance criterion):
   * each reference legend's ink aspect at every size matches the 1:1 render
   * within 2 %. The deviation from an 8x (near-ideal) render is reported too:
   * it shows rasterization of small text, which stretching does not change. */
  /* The 15C's five, and on every face the STO and RCL caps, the badge and
   * the regular-weight CLEAR heading; the ones a face lacks (no SIN on a
   * 12C, no LSTx on the single-shift 10C, no Voyager legend on an HP-35) are
   * skipped, and at least five must be present. */
  static const struct { const char *text; int bold; } refs[] = {
      {"SIN", 1}, {"RCL", 1}, {"15C", 1}, {"HYP", 1}, {"LSTx", 0}, {"STO", 1},
      {"10C", 1}, {"11C", 1}, {"12C", 1}, {"16C", 1}, {"CLEAR", 1},
      /* Since 0.15 LSTx draws the x glyph and CLEAR is bold; these keep
       * at least five references on every face. */
      {"GTO", 1}, {"CHS", 1}, {"EEX", 1},
      /* The adaptive HP-35s: version 4's legends on its
       * keys (regular), version 1's above them (bold). */
      {"LOG", 0}, {"SIN", 0}, {"COS", 0}, {"TAN", 0}, {"STO", 0}, {"RCL", 0},
      {"log", 1}, {"sin", 1}, {"cos", 1}, {"tan", 1}, {"CLR", 1},
      /* The adaptive Classics and Woodstocks: their legends on the keys
       * (regular on the Woodstocks, bold on the Classics). */
      {"CHS", 0}, {"EEX", 0}, {"SST", 0}, {"BST", 0}, {"GTO", 0}, {"PMT", 0}, {"PV", 0},
      {"FV", 0}, {"DSP", 0}, {"SST", 1}, {"BST", 1}, {"PMT", 1}, {"PV", 1}, {"FV", 1},
      /* The adaptive HP-10;
       * M+ and M- print as two pieces now (the sign centred on
       * the M), so the references are the other bold legends. */
      {"MR", 1}, {"CE", 1}, {"CM", 1}, {"%", 1}, {"T", 1},
      /* The adaptive Spice faces: key text bold, the
       * legends above medium. */
      {"LN", 1}, {"FIX", NP_FACE_MEDIUM}, {"SCI", NP_FACE_MEDIUM}, {"REG", NP_FACE_MEDIUM},
      /* The adaptive HP-01: medium legends (not
       * the round S, whose ink box snaps by 2.4 % at two sizes). */
      {"DW", NP_FACE_MEDIUM}, {"21", NP_FACE_MEDIUM}, {"R", NP_FACE_MEDIUM},
      {"D", NP_FACE_MEDIUM}, {"M", NP_FACE_MEDIUM}, {"T", NP_FACE_MEDIUM}};
  const int fw = np_face_design_width(f), fh = np_face_design_height(f);
  np_face_layout big;
  const double most = 8 * size_factor(f); /* 8x, or as much of it as a large face has room for */
  CHECK(np_face_resolve(f, (int)lround(fw * most), (int)lround(fh * most), &big), "8x reference");
  np_face_layout one;
  CHECK(np_face_resolve(f, fw, fh, &one), "1:1 reference");
  for (int n = 0; n < NSIZES; n++) {
    int W, H, before = failures;
    size_for(f, n, &W, &H);
    np_face_layout L;
    CHECK(np_face_resolve(f, W, H, &L), "%dx%d", W, H);
    uint32_t *base = malloc((size_t)W * H * 4), *ann = calloc((size_t)L.display.w * L.display.h, 4);
    int cw = L.digits.w * 4, ch = L.digits.h * 4;
    uint32_t *chart = malloc((size_t)cw * ch * 4), bits[NP_FACE_MAX_SEGMENTS];
    for (int b = 0; b < NP_FACE_MAX_SEGMENTS; b++)
      bits[b] = 0x10101u * (unsigned)(b + 1);
    CHECK(base && ann && chart, "memory");
    double t0 = now_ms();
    CHECK(np_face_paint(f, &L, base), "paint");
    double paint = now_ms() - t0;
    CHECK(np_face_paint_annunciators(f, &L, ann), "annunciators");
    np_face_paint_segment_chart(&L, chart, cw, ch, bits);
    char line[200];
    snprintf(line, sizeof line, "%dx%d face %016llx ann %016llx chart %016llx\n", W, H,
             (unsigned long long)fnv(base, (size_t)W * H),
             (unsigned long long)fnv(ann, (size_t)L.display.w * L.display.h),
             (unsigned long long)fnv(chart, (size_t)cw * ch));
    if (write)
      fputs(line, gold);
    else {
      char want[200];
      CHECK(fgets(want, sizeof want, gold) && !strcmp(want, line), "%dx%d pixels differ from %s:\n got  %s", W, H, golden, line);
    }
    double worst = 0, worst_ideal = 0;
    int measured = 0;
    for (size_t r = 0; r < sizeof refs / sizeof refs[0]; r++) {
      const np_face_draw *d = find_text(&L, refs[r].text, refs[r].bold),
                         *o = find_text(&one, refs[r].text, refs[r].bold),
                         *b = find_text(&big, refs[r].text, refs[r].bold);
      if (!d && !o && !b)
        continue;
      measured++;
      double ra, ro, rb, sy;
      CHECK(d && o && b && ink_aspect(f, d, &ra, &sy) && ink_aspect(f, o, &ro, &sy) &&
                ink_aspect(f, b, &rb, &sy), "measure %s", refs[r].text);
      if (!d || !o || !b)
        continue;
      double err = fabs(ra / ro - 1), ideal = fabs(ra / rb - 1);
      if (getenv("NP_FACE_ASPECT_DETAIL")) /* per-legend diagnostics */
      {
        double sd, so, sb;
        ink_aspect(f, d, &ra, &sd); ink_aspect(f, o, &ro, &so); ink_aspect(f, b, &rb, &sb);
        printf("  %dx%d %-6s size %.2f aspect %.4f, 1:1 %.4f (%+.2f%%), 8x %.4f (%+.2f%%); "
               "spread/size x %.4f y %.4f (8x: x %.4f y %.4f)\n", W, H,
               refs[r].text, d->size, ra, ro, (ra / ro - 1) * 100, rb, (ra / rb - 1) * 100,
               ra * sd / d->size, sd / d->size, rb * sb / b->size, sb / b->size);
      }
      if (err > worst) worst = err;
      if (ideal > worst_ideal) worst_ideal = ideal;
      CHECK(err <= 0.02, "%dx%d \"%s\" aspect %.4f vs 1:1 %.4f (%.2f%%)", W, H, refs[r].text, ra, ro, err * 100);
    }
    CHECK(measured >= 5, "only %d reference legends on this face", measured);
    if (failures == before)
      printf("PASS pixels %dx%d: %s     text aspect of %d legends within %.2f%% of 1:1 (%.2f%% of the 8x render); paint %.1f ms\n",
             W, H, line + strcspn(line, " ") + 1, measured, worst * 100, worst_ideal * 100, paint);
    free(base); free(ann); free(chart);
    np_face_layout_free(&L);
  }
  np_face_layout_free(&big);
  np_face_layout_free(&one);
  fclose(gold);
  np_face_free(f);
  return failures != 0;
}

/* ---- slide switches in a face ("switch" and "when") ------------------ */

/* Load face text written to dir/name; NULL (with error) when refused. */
static np_face *load_text(const char *dir, const char *text, char *error, size_t size) {
  char path[700];
  snprintf(path, sizeof path, "%s/switch-case.face", dir);
  FILE *out = fopen(path, "wb");
  if (!out)
    return NULL;
  fputs(text, out);
  fclose(out);
  error[0] = 0;
  np_face *f = np_face_load(path, error, size);
  unlink(path);
  return f;
}

/* Switch N of the open adaptive skin a: its box equals the layout's, every
 * position's image equals that region of a whole paint with the switch
 * there, byte for byte, and the canvas shows the current position's image. */
static void check_switch_images(np_app *a, int n, const char *where) {
  np_face_layout L;
  CHECK(np_face_resolve(a->face, a->width, a->height, &L), "%s: resolve", where);
  int i = 0;
  while (i < L.switch_count && L.switch_number[i] != n)
    i++;
  CHECK(i < L.switch_count, "%s: switch %d not in the layout", where, n);
  if (i == L.switch_count) {
    np_face_layout_free(&L);
    return;
  }
  np_face_box hit = L.switch_box[i], box = L.switch_area[i];
  kml_switch_t *sw = a->kml->kswitch[n];
  CHECK(sw && sw->offset.x == hit.x && sw->offset.y == hit.y && sw->size.width == hit.w &&
            sw->size.height == hit.h, "%s: kml switch box", where);
  CHECK(a->switch_dx[n] == box.x - hit.x && a->switch_dy[n] == box.y - hit.y,
        "%s: image offset %d,%d", where, a->switch_dx[n], a->switch_dy[n]);
  uint32_t *whole = malloc((size_t)a->width * a->height * 4);
  for (int p = 0; whole && p < L.switch_positions[i]; p++) {
    L.position[n] = p;
    CHECK(np_face_paint(a->face, &L, whole), "%s: paint", where);
    const uint32_t *img = a->switch_images[n][p];
    CHECK(img && a->switch_width[n][p] == box.w && a->switch_height[n][p] == box.h,
          "%s: position %d image", where, p);
    int differ = 0, worst = 0;
    for (int y = 0; img && y < box.h; y++)
      for (int x = 0; x < box.w; x++) {
        uint32_t u = img[y * box.w + x], v = whole[(box.y + y) * a->width + box.x + x];
        for (int sh = 0; sh < 32; sh += 8) {
          int d = abs((int)(u >> sh & 255) - (int)(v >> sh & 255));
          if (d > worst) worst = d;
        }
        differ += u != v;
      }
    /* The box is painted on its own canvas, offset by whole pixels: the
     * same pixels as the whole paint. */
    CHECK(worst == 0, "%s: position %d image differs from the whole paint by %d (%d px)", where,
          p, worst, differ);
  }
  /* Each position looks different (the knob moves). */
  for (int p = 1; p < L.switch_positions[i]; p++)
    CHECK(a->switch_images[n][0] && a->switch_images[n][p] &&
              memcmp(a->switch_images[n][0], a->switch_images[n][p], (size_t)box.w * box.h * 4),
          "%s: positions 0 and %d look the same", where, p);
  uint8_t pos = 0;
  sim_get_switch(a->sim, n, &pos);
  a->dirty = true;
  CHECK(np_render(a), "%s: render", where);
  const uint32_t *img = a->switch_images[n][pos];
  int shown = 0;
  for (int y = 0; img && y < box.h; y++)
    for (int x = 0; x < box.w; x++)
      shown += (a->pixels[(box.y + y) * a->width + box.x + x] & 0xffffff) ==
               (img[y * box.w + x] & 0xffffff);
  CHECK(shown == box.w * box.h, "%s: the canvas shows %d of %d px of position %d", where, shown,
        box.w * box.h, pos);
  free(whole);
  np_face_layout_free(&L);
}

/* A slide on switch n of a from one end to the other (fractions of its box
 * along its length). */
static void slide(np_app *a, int n, double from, double to) {
  kml_switch_t *sw = a->kml->kswitch[n];
  int y = sw->offset.y + sw->size.height / 2;
  np_pointer_id(a, 0, sw->offset.x + (int)(sw->size.width * from), y, true);
  for (int k = 1; k <= 8; k++)
    np_pointer_move(a, 0, sw->offset.x + (int)(sw->size.width * (from + (to - from) * k / 8)), y);
  np_pointer_id(a, 0, sw->offset.x + (int)(sw->size.width * to), y, false);
  sim_advance(a->sim, 300000);
}

/* The number of positions a kml switch has (app.c has the same). */
static int switch_positions_kml(const kml_switch_t *sw) {
  int n = 0;
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++)
    n += sw->position[p] != NULL;
  return n;
}

static void check_switch_label(np_app *a, int n, int p, bool guarded, int x, int y) {
  uint8_t want = p, at = 255;
  if (guarded)
    sim_get_switch(a->sim, n, &want);
  CHECK(np_hover_control_at(a, x, y) == !guarded, "wrong cursor for switch %d label %d", n, p);
  np_pointer_id(a, 0, x, y, true);
  np_pointer_id(a, 0, x, y, false);
  sim_advance(a->sim, 300000);
  sim_get_switch(a->sim, n, &at);
  CHECK(at == want, "switch %d label %d left it at %d (want %d)", n, p, at, want);
}

/* np-face-test switch ADAPTIVE_KML N: the face's switch N works like a
 * stock skin's: kml_t record, images, slide (power switches) or click, the
 * state kept across resizes. Optionally sweep the face's switch images. */
static int switch_tests(const char *kml, int n, bool sweep) {
  np_app *a = np_open(kml);
  CHECK(a && np_is_adaptive(a), "open %s: %s", kml, np_open_error());
  if (!a)
    return 1;
  kml_switch_t *sw = a->kml->kswitch[n];
  CHECK(sw, "no kml switch %d", n);
  if (!sw) {
    np_close(a);
    return 1;
  }
  uint8_t pos = 9;
  sim_get_switch(a->sim, n, &pos);
  CHECK(pos == sw->default_position, "starts at %d, default %d", pos, sw->default_position);
  int off = -1, on = -1;
  bool power = np_power_switch(a->sim, n, &off, &on);
  sim_advance(a->sim, 300000);
  check_switch_images(a, n, "design size");
  printf("PASS switch %d: box %dx%d at %d,%d, default %d, %s; images match the whole paint\n", n,
         sw->size.width, sw->size.height, sw->offset.x, sw->offset.y, sw->default_position,
         power ? "power switch" : "plain switch");
  if (power) {
    CHECK(pos == on && np_display_text(a)[strspn(np_display_text(a), " ")], "on at the start: \"%s\"",
          np_display_text(a));
    /* A click on the OFF end does nothing; a slide there switches off. */
    np_pointer_id(a, 0, sw->offset.x + sw->size.width / 6, sw->offset.y + sw->size.height / 2, true);
    np_pointer_id(a, 0, sw->offset.x + sw->size.width / 6, sw->offset.y + sw->size.height / 2, false);
    sim_advance(a->sim, 300000);
    sim_get_switch(a->sim, n, &pos);
    CHECK(pos == on, "a click moved the power switch to %d", pos);
    slide(a, n, 0.8, 0.15);
    sim_get_switch(a->sim, n, &pos);
    CHECK(pos == off, "slide to OFF left it at %d", pos);
    CHECK(!np_display_text(a)[strspn(np_display_text(a), " ")], "display after OFF: \"%s\"",
          np_display_text(a));
    check_switch_images(a, n, "off");
    /* Resizes keep the position and redraw the box where it now is. */
    static const int sizes[][2] = {{500, 589}, {324, 900}, {972, 1767}};
    for (int k = 0; k < 3; k++) {
      int W = (int)lround(sizes[k][0] * np_face_design_width(a->face) / 324.0);
      int H = (int)lround(sizes[k][1] * np_face_design_height(a->face) / 589.0);
      CHECK(np_set_render_size(a, W, H), "resize %dx%d", W, H);
      sim_get_switch(a->sim, n, &pos);
      CHECK(pos == off, "resize %dx%d moved the switch", W, H);
      char where[64];
      snprintf(where, sizeof where, "%dx%d off", W, H);
      check_switch_images(a, n, where);
    }
    slide(a, n, 0.15, 0.85);
    sim_get_switch(a->sim, n, &pos);
    CHECK(pos == on, "slide to ON left it at %d", pos);
    CHECK(np_display_text(a)[strspn(np_display_text(a), " ")], "display after ON: \"%s\"",
          np_display_text(a));
    check_switch_images(a, n, "on again, stretched");
    printf("PASS power switch: a click does nothing, a slide switches off and on; the display "
           "follows; resizes keep the position and redraw the box\n");
  } else {
    np_pointer_id(a, 0, sw->offset.x + 1, sw->offset.y + 1, true);
    np_pointer_id(a, 0, sw->offset.x + 1, sw->offset.y + 1, false);
    uint8_t next = 9;
    sim_get_switch(a->sim, n, &next);
    CHECK(next != pos, "a click left the switch at %d", next);
    check_switch_images(a, n, "clicked");
    printf("PASS plain switch: a click moves it\n");
  }
  /* Check label targets at natural and stretched sizes, including OFF
   * labels which consume a click without changing the power position. */
  int labels = 0;
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
    if (!sw->has_label[p])
      continue;
    labels++;
    int lx = sw->label_offset[p].x + sw->label_size[p].width / 2;
    int ly = sw->label_offset[p].y + sw->label_size[p].height / 2;
    bool guarded = power && p == off;
    if (power)
      sim_set_switch(a->sim, n, guarded ? on : off);
    check_switch_label(a, n, p, guarded, lx, ly);
    check_switch_images(a, n, "label tap");
    /* Stretched to twice the size (a large face to half): the target scales with the switch. */
    const int was_w = a->width, was_h = a->height, big = was_w > 1000 || was_h > 1000;
    int W = big ? was_w / 2 : was_w * 2, H = big ? was_h / 2 : was_h * 2;
    CHECK(np_set_render_size(a, W, H), "resize 2x");
    kml_switch_t *stretched = a->kml->kswitch[n];
    lx = stretched->label_offset[p].x + stretched->label_size[p].width / 2;
    ly = stretched->label_offset[p].y + stretched->label_size[p].height / 2;
    if (power)
      sim_set_switch(a->sim, n, guarded ? on : off);
    check_switch_label(a, n, p, guarded, lx, ly);
    CHECK(np_set_render_size(a, was_w, was_h), "resize back");
  }
  if (!power)
    CHECK(labels > 0, "the face declares no position labels for switch %d", n);
  if (labels) {
    /* The other position's label moves it back, so a label tap really
     * selects and does not just advance. */
    for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
      if (!sw->has_label[p] || p == sw->default_position)
        continue;
      int lx = sw->label_offset[p].x + sw->label_size[p].width / 2;
      int ly = sw->label_offset[p].y + sw->label_size[p].height / 2;
      check_switch_label(a, n, p, power && p == off, lx, ly);
    }
    /* Off-centre taps: every corner and the centre of each target select
     * the same position (a three-position switch's partitioned targets have
     * no crossed corner where another position would win). */
    if (switch_positions_kml(sw) > 2)
      for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
        if (!sw->has_label[p])
          continue;
        static const int corners[5][2] = {{1, 1}, {-2, 1}, {1, -2}, {-2, -2}, {-99, -99}};
        for (int c = 0; c < 5; c++) {
          int lx = c == 4 ? sw->label_offset[p].x + sw->label_size[p].width / 2
                          : sw->label_offset[p].x + (corners[c][0] < 0 ? sw->label_size[p].width + corners[c][0] : corners[c][0]);
          int ly = c == 4 ? sw->label_offset[p].y + sw->label_size[p].height / 2
                          : sw->label_offset[p].y + (corners[c][1] < 0 ? sw->label_size[p].height + corners[c][1] : corners[c][1]);
          check_switch_label(a, n, p, power && p == off, lx, ly);
        }
      }
    printf("PASS labels: %d printed position target%s checked at 1x and 2x%s\n",
           labels, labels == 1 ? "" : "s",
           switch_positions_kml(sw) > 2 ? ", corners included" : "");
  }
  if (!sweep) {
    np_close(a);
    return failures != 0;
  }

  /* Every position's image against a whole paint over a sweep of sizes,
   * stretched both ways and at whole multiples (a box painted from a
   * translated origin once differed by a rounding step at some of them). */
  char ferr[512];
  np_face *face = a->kml->face_fn ? np_face_load_beside(kml, a->kml->face_fn, ferr, sizeof ferr) : NULL;
  np_close(a);
  CHECK(face, "load the face for the sweep");
  int swept = 0, sizes = 0;
  for (int k = 0; face && k < 48; k++) {
    double fx = k < 8 ? 1 + k : 0.55 + 0.083 * (k - 8), fy = k < 8 ? 1 + k : 0.6 + 0.071 * ((k * 7) % 40);
    if (k >= 8 && (fx / fy > 2 || fx / fy < 0.5)) continue;
    int W = (int)lround(np_face_design_width(face) * fx), H = (int)lround(np_face_design_height(face) * fy);
    np_face_layout L;
    if (W > 4000 || H > 4000 || !np_face_resolve(face, W, H, &L)) continue;
    sizes++;
    uint32_t *whole = malloc((size_t)W * H * 4);
    for (int i = 0; whole && i < L.switch_count; i++) {
      np_face_box box = L.switch_area[i];
      uint32_t *img = malloc((size_t)box.w * box.h * 4);
      for (int p = 0; img && p < L.switch_positions[i]; p++) {
        L.position[L.switch_number[i]] = p;
        bool ok = np_face_paint(face, &L, whole) && np_face_paint_switch(face, &L, i, p, img);
        for (int y = 0; ok && y < box.h; y++)
          ok = !memcmp(img + (size_t)y * box.w, whole + (size_t)(box.y + y) * W + box.x, (size_t)box.w * 4);
        CHECK(ok, "%dx%d switch %d position %d differs from the whole paint", W, H, L.switch_number[i], p);
        swept++;
        L.position[L.switch_number[i]] = L.switch_default[i];
      }
      free(img);
    }
    free(whole);
    np_face_layout_free(&L);
  }
  np_face_free(face);
  printf("PASS %d switch images at %d sizes equal the whole paint, byte for byte\n", swept, sizes);
  return failures != 0;
}

static int switch_syntax_tests(void) {
  /* Malformed switch statements are refused with a message. */
  static const char *bad[] = {
      "face 1\nsize 100 100\nwhen 0 0 rect 1 1 2 2 fill #000000\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nwhen 0 2 rect 11 11 2 2 fill #000000\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nwhen 0 0 text 12 12 5 #000000 left \"x\"\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nwhen 0 0 rect 5 11 2 2 fill #000000\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nwhen 0 0 line 11 11 29 11 3 #000000\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitch 0 40 40 20 8 2 1\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 2\n",
      "face 1\nsize 100 100\nswitch 0 90 10 20 8 2 1\n",
      "face 1\nsize 100 100\nswitch 4 10 10 20 8 2 1\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 5 1\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2\n",
      "face 1\nswitch 0 10 10 20 8 2 1\nsize 100 100\n",
      /* An area repainted per position, beyond the hit box: it must hold the
       * box and lie inside the face, and when items must lie in it. */
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1 area 12 10 30 8\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1 area 5 5 99 20\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1 zone 5 5 40 20\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1 area 5 5 40 20\nwhen 0 0 rect 50 6 2 2 fill #000000\n",
      /* A position label's tap target. It must name a
       * declared switch and one of its positions, be inside the face, not
       * repeat, and never take the knob's, another switch's or a key's
       * click; and the twin faces must name the same positions. */
      "face 1\nsize 100 100\nswitchlabel 0 0 1 1 5 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitchlabel 0 2 1 1 5 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitchlabel 0 0 1 1 5 5\nswitchlabel 0 0 2 2 5 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitchlabel 0 0 15 11 5 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitchlabel 0 0 96 1 10 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nkey 11 40 10 10 42\nswitchlabel 0 0 11 41 5 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitch 1 60 10 20 8 2 1\nswitchlabel 0 0 55 11 8 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 3 1\nswitchlabel 0 3 1 1 5 5\n",
      /* Two targets of one switch may not overlap (crossed corners). */
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 3 1\nswitchlabel 0 0 1 1 15 5\nswitchlabel 0 1 5 1 15 5\n",
      "face 1\nsize 100 100\nswitch 0 10 10 20 8 2 1\nswitch 1 60 10 20 8 2 1\nswitchlabel 0 0 35 1 15 5\nswitchlabel 1 0 40 1 15 5\n"};
  char tmp[] = "/tmp/np-face-switch-XXXXXX", error[512];
  CHECK(mkdtemp(tmp), "mkdtemp");
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    np_face *f = load_text(tmp, bad[i], error, sizeof error);
    CHECK(!f && error[0], "malformed switch face %zu accepted", i);
    np_face_free(f);
  }
  rmdir(tmp);
  printf("PASS %zu malformed switch statements refused with messages\n", sizeof bad / sizeof bad[0]);
  return failures != 0;
}

/* Raw np_render frames of a freshly opened adaptive skin (calculator off)
 * at the six sizes, as BGRA bytes: the native side of the web canvas check
 * (tests/test_face_render.py hashes them against tests/face-15c-render.txt). */
/* With run, the calculator first runs 0.5 s: models switched on by default
 * (the adaptive HP-10, 65 and 67) then show their steady display, which the
 * browser test waits for (tools/test_web_adaptive.py). */
static int render_raw(const char *kml, const char *outdir, bool run) {
  for (int n = 0; n < NSIZES; n++) {
    np_app *a = np_open(kml);
    CHECK(a, "open %s: %s", kml, np_open_error());
    if (!a)
      return 1;
    if (run)
      sim_advance(a->sim, 500000);
    CHECK(np_set_render_size(a, SIZES[n][0], SIZES[n][1]), "size");
    a->dirty = true;
    np_render(a);
    char path[700];
    snprintf(path, sizeof path, "%s/%dx%d.bgra", outdir, a->width, a->height);
    FILE *out = fopen(path, "wb");
    CHECK(out, "write %s", path);
    for (size_t i = 0; out && i < (size_t)a->width * a->height; i++) {
      uint32_t p = a->pixels[i];
      unsigned char b[4] = {p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24 & 255};
      fwrite(b, 1, 4, out);
    }
    if (out) fclose(out);
    np_close(a);
  }
  return failures != 0;
}

/* np-face-test state KML W H OUT.bgra [N:FROM:TO ...], for the browser
 * parity test (tools/test_web_adaptive_faces.py): the calculator opened at
 * WxH, run 0.5 s, then each switch N slid from FROM to TO (fractions of its
 * box, as slide(); the page drags the same path with the mouse), run 0.5 s
 * more. Prints "switch N X Y W H POSITION POWER" for every switch at that
 * size, "key CODE X Y W H" for every key, "display X Y W H", the display
 * text ("text \"...\""), the card
 * geometry ("card band|title|label X Y W H") when np_card_geometry_make
 * places one, and "frame W H", and writes the frame as raw BGRA (core words,
 * little-endian), which the page's canvas must equal byte for byte. */
static int state_frame(const char *kml, int w, int h, const char *out_path, int nslides, char **slides) {
  np_app *a = np_open(kml);
  if (!a || !np_set_render_size(a, w, h)) {
    fprintf(stderr, "open %s at %dx%d: %s\n", kml, w, h, a ? "size refused" : np_open_error());
    if (a)
      np_close(a);
    return 1;
  }
  sim_advance(a->sim, 500000);
  for (int i = 0; i < nslides; i++) {
    int n;
    double from, to;
    if (sscanf(slides[i], "%d:%lf:%lf", &n, &from, &to) != 3 || n < 0 || n >= KML_MAX_SWITCH ||
        !a->kml->kswitch[n]) {
      fprintf(stderr, "slide %s: want N:FROM:TO for an existing switch\n", slides[i]);
      np_close(a);
      return 2;
    }
    slide(a, n, from, to);
  }
  sim_advance(a->sim, 500000);
  for (int n = 0; n < KML_MAX_SWITCH; n++) {
    kml_switch_t *sw = a->kml->kswitch[n];
    if (!sw)
      continue;
    uint8_t pos = 0;
    int off = -1, on = -1;
    sim_get_switch(a->sim, n, &pos);
    bool power = np_power_switch(a->sim, n, &off, &on);
    printf("switch %d %d %d %d %d %d %d\n", n, sw->offset.x, sw->offset.y, sw->size.width,
           sw->size.height, pos, power ? 1 : 0);
  }
  /* The layout at this size, for the page's card band check: every key,
     the display, and the card band np_card_geometry_make places from the
     A-E keys (keycodes 11-15) as Win32, Android and the page ask for it. */
  np_card_rect card_keys[5];
  int found = 0;
  for (int j = 0; j < a->kml->button_count; j++) {
    kml_button_t *b = a->kml->button[j];
    if (!b)
      continue;
    printf("key %d %d %d %d %d\n", b->user_keycode, b->offset.x, b->offset.y, b->size.width,
           b->size.height);
    if (b->user_keycode >= 11 && b->user_keycode <= 15) {
      card_keys[b->user_keycode - 11] = (np_card_rect){b->offset.x, b->offset.y, b->size.width,
                                                       b->size.height};
      found |= 1 << (b->user_keycode - 11);
    }
  }
  printf("display %d %d %d %d\n", a->kml->display_offset.x, a->kml->display_offset.y,
         a->kml->display_size.width, a->kml->display_size.height);
  printf("text \"%s\"\n", np_display_text(a));
  np_card_geometry g;
  if (found == 31 && np_card_geometry_make_face(a->kml->model, a->width, a->height, np_face_pick(a->face, a->face_alt, a->width, a->height), card_keys, &g)) {
    printf("card band %d %d %d %d\n", g.band.x, g.band.y, g.band.w, g.band.h);
    printf("card title %d %d %d %d\n", g.title.x, g.title.y, g.title.w, g.title.h);
    for (int i = 0; i < 5; i++)
      printf("card label %d %d %d %d\n", g.label[i].x, g.label[i].y, g.label[i].w, g.label[i].h);
  }
  a->dirty = true;
  np_render(a);
  FILE *out = fopen(out_path, "wb");
  for (size_t i = 0; out && i < (size_t)a->width * a->height; i++) {
    uint32_t p = a->pixels[i];
    unsigned char b[4] = {p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24 & 255};
    fwrite(b, 1, 4, out);
  }
  int ok = out && !fclose(out);
  printf("frame %d %d\n", a->width, a->height);
  np_close(a);
  return ok ? 0 : 1;
}

/* The state tools/test_windows_adaptive.ps1 drives on Win32, replayed
 * natively: at 900x350 ON, <- 2 ENTER 3 +, at 558x600 3 + (8.0000), then
 * the frames at 558x600, 558x350, 1116x700 and 300x188 as raw BGRA
 * n-WxH.raw, which compare_win32_native.py diffs with the captures. Given
 * sizes ("WxH" ...), those frames instead (doc/native/evidence/faces-lcd). */
static int render_sequence(const char *kml, const char *outdir, int nsizes, char **given) {
  np_app *a = np_open(kml);
  CHECK(a && np_set_render_size(a, 900, 350), "open %s: %s", kml, np_open_error());
  if (!a)
    return 1;
  sim_advance(a->sim, 300000);
  if (!np_display_text(a)[strspn(np_display_text(a), " ")])
    press(a, 41);
  sim_advance(a->sim, 500000);
  press(a, 35); press(a, 38); press(a, 36); press(a, 39); press(a, 40);
  CHECK(np_set_render_size(a, 558, 600), "558x600");
  press(a, 39); press(a, 40);
  sim_advance(a->sim, 500000);
  printf("display \"%s\"\n", np_display_text(a));
  static const int standard[][2] = {{558, 600}, {558, 350}, {1116, 700}, {300, 188}};
  for (int n = 0; n < (nsizes ? nsizes : 4); n++) {
    int w = standard[n % 4][0], h = standard[n % 4][1];
    if (nsizes && sscanf(given[n], "%dx%d", &w, &h) != 2) {
      CHECK(0, "size %s is not WxH", given[n]);
      break;
    }
    CHECK(np_set_render_size(a, w, h), "size %dx%d", w, h);
    a->dirty = true;
    np_render(a);
    char path[700];
    snprintf(path, sizeof path, "%s/n-%dx%d.raw", outdir, a->width, a->height);
    FILE *out = fopen(path, "wb");
    CHECK(out, "write %s", path);
    for (size_t i = 0; out && i < (size_t)a->width * a->height; i++) {
      uint32_t p = a->pixels[i];
      unsigned char b[4] = {p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24 & 255};
      fwrite(b, 1, 4, out);
    }
    if (out) fclose(out);
  }
  np_close(a);
  return failures != 0;
}

static int paint(const char *face_path, const char *out_path, int w, int h) {
  char error[512];
  np_face *f = np_face_load(face_path, error, sizeof error);
  CHECK(f, "%s", error);
  if (!f)
    return 1;
  if (getenv("NP_FACE_COMPACT")) /* Paint the compact view */
    np_face_set_compact(f, true);
  if (w <= 0 || h <= 0) {
    w = np_face_design_width(f);
    h = np_face_design_height(f);
  }
  np_face_layout L;
  uint32_t *px = NULL;
  bool ok = np_face_resolve(f, w, h, &L);
  CHECK(ok, "resolve %dx%d", w, h);
  if (ok) {
    px = malloc((size_t)w * h * 4);
    ok = px && np_face_paint(f, &L, px);
    CHECK(ok, "paint");
  }
  FILE *out = ok ? fopen(out_path, "wb") : NULL;
  CHECK(!ok || out, "write %s", out_path);
  for (size_t i = 0; out && i < (size_t)w * h; i++) {
    uint32_t p = px[i];
    unsigned char b[4] = {p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24 & 255};
    fwrite(b, 1, 4, out);
  }
  if (out && fclose(out) == 0)
    printf("%d %d\n", w, h);
  else if (out)
    CHECK(0, "close %s", out_path);
  free(px);
  if (ok)
    np_face_layout_free(&L);
  np_face_free(f);
  return failures != 0;
}

/* np-face-test annunciators FACE...: over a sweep of window sizes and ratios,
 * every annunciator's text ink lies inside its box (123, 124: a box that
 * cuts the ink off clips the text on the screen). Prints each clipped one. */
static int annunciator_tests(int count, char **paths) {
  static const double ratios[] = {0.35, 0.5, 0.7, 0.9, 1.0, 1.15, 1.4, 1.8, 2.3, 3.0};
  int clipped = 0, checked = 0, widest = 0;
  for (int p = 0; p < count; p++) {
    char error[512];
    np_face *f = np_face_load(paths[p], error, sizeof error);
    CHECK(f, "%s: %s", paths[p], error);
    if (!f)
      return 1;
    for (int wi = 0; wi < 40; wi++)
      for (size_t r = 0; r < sizeof ratios / sizeof ratios[0]; r++) {
        /* Widths 130 to 1500 px, not all multiples of anything: 23 px steps,
         * from an odd start. */
        int W = 131 + wi * 23 + (int)r * 3;
        int H = (int)lround(W / ratios[r]);
        np_face_layout L;
        if (!np_face_resolve(f, W, H, &L))
          continue;
        for (int i = 0; i < L.ann_count; i++) {
          np_face_box ink;
          checked++;
          if (!np_face_annunciator_ink(f, &L, i, &ink) || ink.w == 0)
            continue;
          np_face_box b = L.ann[i];
          if (ink.x < b.x || ink.y < b.y || ink.x + ink.w > b.x + b.w || ink.y + ink.h > b.y + b.h) {
            if (W > widest)
              widest = W;
            if (clipped++ < 40)
              fprintf(stderr, "FAIL clipped: %s %dx%d annunciator %d \"%s\": box %d,%d %dx%d ink %d,%d %dx%d\n",
                      paths[p], W, H, L.ann_index[i], L.ann_text[i], b.x, b.y, b.w, b.h, ink.x, ink.y,
                      ink.w, ink.h);
          }
        }
        np_face_layout_free(&L);
      }
    np_face_free(f);
  }
  fprintf(stderr, "%d annunciator sizes checked, %d clipped (widest clipped window %d px)\n", checked, clipped, widest);
  if (clipped)
    failures += clipped;
  return failures != 0;
}

/* The pieces of one legend are one unit. A base
 * and its script (or a word and its following sign, or 1/x, CLx and CLX)
 * share a uniform anchor, so their offset in design units is the same at
 * the design size, twice as wide and twice as tall. The two stretches also
 * show that the pieces share both anchor coordinates: a different AX shows
 * sideways, a different AY downwards. Single-piece legends are not listed. */
#define LEGEND_CAP 0.729

typedef struct { size_t a, b, text; int script; } legend_pair;

static int legend_sign(const char *s) {
  return !strcmp(s, "+") || !strcmp(s, "\xe2\x88\x92") || !strcmp(s, "\xc3\x97") ||
         !strcmp(s, "\xc3\xb7");
}

/* Two-line legends: HP-10's + over =, and H.MS's + over - (different inks). */
static int legend_stack(const np_face_draw *a, const np_face_draw *b) {
  if ((!strcmp(a->text, "+") && !strcmp(b->text, "=")) ||
      (!strcmp(a->text, "+") && !strcmp(b->text, "\xe2\x88\x92"))) {
    double dy = b->y - a->y;
    return fabs(b->x - a->x) <= 0.05 * a->size && dy > 0 && dy <= 2 * LEGEND_CAP * a->size;
  }
  return 0;
}

static int legend_arrow(const char *s) {
  return !strcmp(s, "\xee\x81\x88") || !strcmp(s, "\xee\x84\x91") ||
         !strcmp(s, "\xee\x81\x89") || !strcmp(s, "\xee\x81\x8a") ||
         !strcmp(s, "\xee\x84\xa4");  /* HP-10 paper advance */
}

static int legend_one_char(const char *s) {
  int n = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++)
    n += (*p & 0xc0) != 0x80;
  return n == 1;
}

static int is_legend_pair(const np_face_draw *a, const np_face_draw *b) {
  if (legend_stack(a, b))
    return 1;
  int arrows = legend_arrow(a->text) || legend_arrow(b->text);
  if ((!arrows && (a->fill != b->fill || a->bold != b->bold)) ||
      (arrows ? fabs(b->x - a->x) > 0.05 * a->size : !(b->x > a->x)))
    return 0;
  double dx = b->x - a->x, dy = b->y - a->y, cap = LEGEND_CAP * a->size;
  if (!(fabs(dx) <= 4.5 * a->size) || !(fabs(dy) >= 0.02 * a->size) || !(fabs(dy) <= cap))
    return 0;
  int same = fabs(a->size - b->size) < 1e-9;
  /* A digit or capital after a standalone arithmetic sign or the raised
   * wordmark dot is a separate glyph (e.g. - 7, + 4, x S, or · P). */
  if ((legend_sign(a->text) || !strcmp(a->text, "\xc2\xb7")) && strlen(b->text) == 1 &&
      ((*b->text >= '0' && *b->text <= '9') || (*b->text >= 'A' && *b->text <= 'Z')))
    return 0;
  /* A one-character base takes a one-character script only when it is a
   * digit, a lowercase letter, a sign, or a superscript or keycap glyph. A decimal
   * point and the next key's digit, or A and the next key's delta, are not
   * one legend (the HP-01); a variable, N's j and the plain e's x are. */
  if (!arrows && strlen(a->text) == 1 && legend_one_char(b->text) && !(*a->text & 0x80)) {
    unsigned char base = *a->text, script = *b->text;
    int word = (base >= 'A' && base <= 'Z') || (base >= 'a' && base <= 'z') || (base >= '0' && base <= '9');
    int piece = (script >= '0' && script <= '9') || (script >= 'a' && script <= 'z') ||
                script == 0xc2 || script == 0xee || legend_sign(b->text);
    if (!word || !piece)
      return 0;
  }
  /* The first rule catches superscripts and subscripts. The others catch
   * pieces of one legend that are not smaller: 1/x at any size, CLx/CLX's
   * grown x, Sigma's sign, a same-size sign after a word (Sigma+, 12x,
   * DBL/, H.MS+) and the arrows of an exchange legend, which may change
   * ink. Same-size letters alone are not paired: adjacent keys can meet
   * these position tests (f and g on the Spice). */
  return b->size <= 0.95 * a->size || arrows || !strcmp(a->text, "1") ||
         !strcmp(a->text, "CL") || !strcmp(a->text, "\xee\x81\xa6") ||
         (same && legend_sign(b->text));
}

/* Two pieces of one legend stand on one line, less than two ems apart: the finished faces
 * list the legends of one key after another's, and a sign on the next key is no piece of it. */
static bool same_place(const np_face_draw *a, const np_face_draw *b) {
  if (a->when_key != b->when_key || (a->when_key && (a->key != b->key || a->key_state != b->key_state)))
    return false;
  return fabs(b->y - a->y) < a->size && fabs(b->x - a->x) < 2 * a->size;
}

static size_t find_legend_pairs(const np_face_layout *L, legend_pair *pairs) {
  size_t n = 0, text = 0, prev = 0;
  bool have = false;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->kind != NP_FACE_TEXT)
      continue;
    if (have && same_place(&L->draw[prev], d) && is_legend_pair(&L->draw[prev], d))
      pairs[n++] = (legend_pair){prev, i, text, d->size <= 0.95 * L->draw[prev].size};
    prev = i;
    have = true;
    text++;
  }
  return n;
}

static size_t check_legend_units(const char *path, int planted) {
  char error[512];
  np_face *f = np_face_load(path, error, sizeof error);
  if (!f) {
    CHECK(f, "%s", error);
    return 0;
  }
  const int fw = np_face_design_width(f), fh = np_face_design_height(f);
  np_face_layout one, wide, tall;
  bool ok = np_face_resolve(f, fw, fh, &one) && np_face_resolve(f, 2 * fw, fh, &wide) &&
            np_face_resolve(f, fw, 2 * fh, &tall);
  CHECK(ok, "resolve %s at its design size, 2:1 and 1:2", path);
  size_t n = 0;
  legend_pair *pairs = malloc(one.draw_count * sizeof *pairs);
  if (ok && pairs) {
    n = find_legend_pairs(&one, pairs);
    int scripts = 0;
    for (size_t i = 0; i < n; i++)
      scripts += pairs[i].script;
    printf("%s legend units %s: %zu pairs (%d script, %zu joined), wide sx %.2f sy %.2f, tall sx %.2f sy %.2f\n",
           planted ? "FAIL" : "PASS", path, n, scripts, n - scripts, wide.sx, wide.sy, tall.sx, tall.sy);
    for (size_t i = 0; i < n; i++) {
      const np_face_draw *a = &one.draw[pairs[i].a], *b = &one.draw[pairs[i].b];
      CHECK(a->uniform && b->uniform, "%s: \"%s\" + \"%s\" do not share a uniform anchor", path, a->text, b->text);
      const np_face_layout *ls[] = {&wide, &tall};
      for (int k = 0; k < 2; k++) {
        const np_face_draw *x = &ls[k]->draw[pairs[i].a], *y = &ls[k]->draw[pairs[i].b];
        double dx = (y->x - x->x) / ls[k]->s, dy = (y->y - x->y) / ls[k]->s;
        CHECK(fabs(dx - (b->x - a->x)) < 1e-9 && fabs(dy - (b->y - a->y)) < 1e-9,
              "%s: \"%s\" + \"%s\" offset at %s is (%.9g, %.9g), design (%.9g, %.9g)", path,
              a->text, b->text, k ? "1:2" : "2:1", dx, dy, b->x - a->x, b->y - a->y);
      }
      if (strstr(path, "/15c.face") || strstr(path, "/15c-portrait.face"))
        printf("  \"%s\" + \"%s\": design offset (%.6f, %.6f), 2:1 (%.6f, %.6f), 1:2 (%.6f, %.6f), all in design units\n",
               a->text, b->text, b->x - a->x, b->y - a->y,
               (wide.draw[pairs[i].b].x - wide.draw[pairs[i].a].x) / wide.s,
               (wide.draw[pairs[i].b].y - wide.draw[pairs[i].a].y) / wide.s,
               (tall.draw[pairs[i].b].x - tall.draw[pairs[i].a].x) / tall.s,
               (tall.draw[pairs[i].b].y - tall.draw[pairs[i].a].y) / tall.s);
    }
  }
  free(pairs);
  np_face_layout_free(&one);
  np_face_layout_free(&wide);
  np_face_layout_free(&tall);
  np_face_free(f);
  return n;
}

static int copy_legend_fonts(const char *face, const char *dir) {
  const char *slash = strrchr(face, '/');
  char from_dir[512];
  snprintf(from_dir, sizeof from_dir, "%.*s", (int)(slash - face), face);
  DIR *d = opendir(from_dir);
  if (!d)
    return 0;
  int ok = 1;
  const struct dirent *e;
  while (ok && (e = readdir(d))) {
    size_t n = strlen(e->d_name);
    if (n < 4 || strcmp(e->d_name + n - 4, ".ttf"))
      continue;
    char from[1024], to[1024];
    snprintf(from, sizeof from, "%s/%s", from_dir, e->d_name);
    snprintf(to, sizeof to, "%s/%s", dir, e->d_name);
    FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
    char buf[8192];
    size_t got;
    while (in && out && (got = fread(buf, 1, sizeof buf, in)) > 0)
      ok &= fwrite(buf, 1, got, out) == got;
    if (in)
      ok &= !fclose(in);
    if (out)
      ok &= !fclose(out);
    else
      ok = 0;
  }
  closedir(d);
  return ok;
}

/* Planted violation: strip "uniform AX AY" from the script piece of the
 * first pair. The real check must reject that face. */
static void plant_legend_violation(const char *path) {
  char tmp[] = "/tmp/np-legend-units-XXXXXX";
  char planted[700], error[512];
  CHECK(mkdtemp(tmp), "mkdtemp legend units");
  if (!tmp[0])
    return;
  snprintf(planted, sizeof planted, "%s/planted.face", tmp);
  CHECK(copy_legend_fonts(path, tmp), "copy %s's fonts", path);
  np_face *f = np_face_load(path, error, sizeof error);
  np_face_layout one;
  size_t target = SIZE_MAX;
  if (f && np_face_resolve(f, np_face_design_width(f), np_face_design_height(f), &one)) {
    legend_pair *pairs = malloc(one.draw_count * sizeof *pairs);
    if (pairs) {
      if (find_legend_pairs(&one, pairs))
        target = pairs[0].text;
      free(pairs);
    }
    np_face_layout_free(&one);
  }
  np_face_free(f);
  CHECK(target != SIZE_MAX, "a pair to plant in %s", path);
  FILE *in = fopen(path, "rb"), *out = fopen(planted, "wb");
  char line[1024];
  size_t text = 0;
  int changed = 0;
  while (in && out && fgets(line, sizeof line, in)) {
    const bool is_text = !strncmp(line, "text ", 5) || (!strncmp(line, "when key ", 9) && strstr(line, " text "));
    if (is_text && text++ == target) {
      char *quote = strchr(line, '"'), *u = strstr(line, " uniform ");
      if (u && u < quote) {
        char *p = u + 9;
        p += strcspn(p, " \t\r\n");
        p += strspn(p, " \t");
        p += strcspn(p, " \t\r\n");
        memmove(u, p, strlen(p) + 1);
        changed = 1;
      }
    }
    fputs(line, out);
  }
  if (in)
    fclose(in);
  if (out)
    fclose(out);
  CHECK(changed, "plant a plain script piece in %s", path);
  int before = failures;
  size_t n = check_legend_units(planted, 1);
  int caught = n && failures > before;
  failures = before;
  CHECK(caught, "the planted plain script piece was not caught");
  if (caught)
    printf("PASS planted violation caught: one script piece without uniform AX AY\n");
}

static int legend_unit_tests(int count, char **faces) {
  size_t total = 0;
  const char *plant = NULL;
  for (int i = 0; i < count; i++) {
    size_t n = check_legend_units(faces[i], 0);
    total += n;
    if (n && !plant)
      plant = faces[i];
  }
  fflush(stdout);
  CHECK(total > 0, "no multi-piece legends found");
  if (plant)
    plant_legend_violation(plant);
  printf("%s legend units: %zu pairs in %d faces; pieces keep their design offsets at 2:1 and 1:2\n",
         failures ? "FAIL" : "PASS", total, count);
  return failures;
}

/* The "hole" rings (native/face.c): the HP-19C roundel's face loads with its counter in segment h
 * (bit 7); the same face with that hole moved before its segment is refused. */
static int hole_tests(const char *face_path) {
  int bad = 0;
  char error[256];
  np_face *f = np_face_load(face_path, error, sizeof error);
  if (!f) {
    printf("FAIL the face with its hole loads: %s\n", error);
    bad++;
  }
  np_face_free(f);
  FILE *in = fopen(face_path, "rb");
  if (!in) { printf("FAIL cannot read %s\n", face_path); return bad + 1; }
  char buf[4096], **lines = NULL, *hole = NULL, *seg = NULL;
  int n = 0, cap = 0;
  while (fgets(buf, sizeof buf, in)) {
    if (n == cap) {
      cap = cap ? 2 * cap : 256;
      char **more = realloc(lines, cap * sizeof *lines);
      if (!more) { fclose(in); bad++; goto done; }
      lines = more;
    }
    lines[n] = strdup(buf);
    if (!lines[n]) { fclose(in); bad++; goto done; }
    if (!strncmp(buf, "hole h ", 7)) hole = lines[n];
    if (!strncmp(buf, "segment h ", 10)) seg = lines[n];
    n++;
  }
  fclose(in);
  if (!hole || !seg) {
    printf("FAIL the face has a hole and its segment h\n");
    bad++;
  } else {
    FILE *out = fopen("face-holes-order.face", "wb");
    if (!out) { bad++; goto done; }
    for (int i = 0; i < n; i++) {
      if (lines[i] == hole) continue;
      if (lines[i] == seg) fputs(hole, out);
      fputs(lines[i], out);
    }
    fclose(out);
    error[0] = 0;
    np_face *g = np_face_load("face-holes-order.face", error, sizeof error);
    unlink("face-holes-order.face");
    if (g || !strstr(error, "hole")) {
      printf("FAIL a hole before its segment is refused (error: %s)\n", error);
      bad++;
    }
    np_face_free(g);
  }
done:
  for (int i = 0; i < n; i++)
    free(lines[i]);
  free(lines);
  printf(bad ? "FAIL face holes\n" : "PASS face holes: parsed, and refused before its segment\n");
  return bad;
}

static int anchor_tests(const char *path) {
  char error[256];
  np_face *f = np_face_load(path, error, sizeof error);
  CHECK(f, "%s", error);
  if (!f)
    return 1;
  const struct {
    int w, h;
    double line[4], mixed[2], move_x, quad[4], cubic[6];
  } cases[] = {
    {100, 100, {20, 44, 80, 49}, {20, 80}, 20, {82, 61, 82, 64}, {80, 69, 78, 69, 75, 69}},
    {200, 100, {30, 44, 170, 49}, {40, 170}, 30, {172, 61, 172, 64}, {160, 69, 156, 69, 150, 69}},
    {100, 200, {20, 84, 80, 89}, {20, 80}, 20, {82, 126, 82, 129}, {80, 134, 78, 134, 75, 134}},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    np_face_layout l;
    bool ok = np_face_resolve(f, cases[i].w, cases[i].h, &l);
    CHECK(ok && l.draw_count == 3, "anchor fixture at %d x %d", cases[i].w, cases[i].h);
    if (ok && l.draw_count == 3) {
      const np_face_draw *line = &l.draw[0], *mixed = &l.draw[1], *poly = &l.draw[2];
      const double *a = cases[i].line, *b = cases[i].mixed;
      CHECK(line->x == a[0] && line->y == a[1] && line->x + line->w == a[2] &&
            line->y + line->h == a[3] && line->width == 2, "both line endpoints and the stroke");
      CHECK(mixed->x == b[0] && mixed->x + mixed->w == b[1], "one case-mapped line endpoint");
      CHECK(poly->path_count == 5, "path commands");
      if (poly->path_count == 5) {
        const np_face_path_vertex *p = poly->path;
        const double *q = cases[i].quad, *c = cases[i].cubic;
        CHECK(fabs(poly->px + p[0].x * poly->psx - cases[i].move_x) < 1e-9,
              "move command follows the anchor");
        CHECK(fabs(poly->px + p[2].cx * poly->psx - q[0]) < 1e-9 &&
              fabs(poly->py + p[2].cy * poly->psy - q[1]) < 1e-9 &&
              fabs(poly->px + p[2].x * poly->psx - q[2]) < 1e-9 &&
              fabs(poly->py + p[2].y * poly->psy - q[3]) < 1e-9, "quadratic command anchors");
        CHECK(fabs(poly->px + p[3].cx * poly->psx - c[0]) < 1e-9 &&
              fabs(poly->py + p[3].cy * poly->psy - c[1]) < 1e-9 &&
              fabs(poly->px + p[3].cx1 * poly->psx - c[2]) < 1e-9 &&
              fabs(poly->py + p[3].cy1 * poly->psy - c[3]) < 1e-9 &&
              fabs(poly->px + p[3].x * poly->psx - c[4]) < 1e-9 &&
              fabs(poly->py + p[3].y * poly->psy - c[5]) < 1e-9, "cubic command anchors");
        CHECK(fabs(poly->px + p[4].x * poly->psx - 20 * l.sx) < 1e-9 &&
              fabs(poly->py + p[4].y * poly->psy - 69 * l.sy) < 1e-9, "ordinary path continuation");
      }
    }
    np_face_layout_free(&l);
  }
  np_face_free(f);
  return failures != 0;
}

/* "keys FACE W H": each key's code and resolved hit box at W x H, one per line. */
static int print_keys(const char *path, int w, int h) {
  char error[256];
  np_face *f = np_face_load(path, error, sizeof error);
  if (!f) {
    fprintf(stderr, "%s\n", error);
    return 1;
  }
  np_face_layout l;
  if (!np_face_resolve(f, w, h, &l)) {
    np_face_free(f);
    return 1;
  }
  for (int i = 0; i < l.key_count; i++)
    printf("%d %d %d %d %d\n", l.key_code[i], l.key[i].x, l.key[i].y, l.key[i].w, l.key[i].h);
  np_face_layout_free(&l);
  np_face_free(f);
  return 0;
}

/* A rotation back takes the faceplate kept from the size it left,
 * and the first rotation the one painted ahead in the background (np_paint_ahead); either gives
 * the pixels a fresh paint gives. A paint ahead is waited for by a resize to its size, stopped by
 * Magnify Display or by closing, kept through a resize within the other orientation, and is the
 * one faceplate the slot holds. */
static uint64_t frame_hash(np_app *a) {
  uint64_t hash = 1469598103934665603ull;
  np_render(a);
  for (size_t i = 0; i < (size_t)a->width * a->height; i++)
    hash = (hash ^ a->pixels[i]) * 1099511628211ull;
  return hash;
}
static uint64_t fresh_hash(const char *kml, int w, int h) {
  np_app *a = np_open(kml);
  uint64_t hash = a && np_set_render_size(a, w, h) ? frame_hash(a) : 0;
  np_close(a);
  return hash;
}
static bool painted_ahead(np_app *a, int w, int h) {
  for (int i = 0; i < 30000 && np_render_size_kept(a, w, h) == 2; i++) {
    struct timespec t = {0, 1000000};
    nanosleep(&t, NULL);
  }
  return np_render_size_kept(a, w, h) == 1;
}
static int ahead_tests(const char *kml) {
  enum { W = 540, H = 1200 };        /* portrait; the other orientation is H x W */
  uint64_t portrait = fresh_hash(kml, W, H), landscape = fresh_hash(kml, H, W);
  CHECK(portrait && landscape, "open %s: %s", kml, np_open_error());
  if (!portrait || !landscape)
    return 1;
  np_app *a = np_open(kml);
  CHECK(a && np_set_render_size(a, W, H), "open");
  CHECK(np_render_size_kept(a, H, W) == 0 && !np_paint_ahead(a, W, H), "nothing kept; shown");
#if (defined __ANDROID__ || defined __linux__) && !defined __EMSCRIPTEN__
  CHECK(np_paint_ahead(a, H, W) && !np_paint_ahead(a, H, W), "painted ahead once");
  CHECK(painted_ahead(a, H, W), "painted ahead: kept");
  CHECK(np_set_render_size(a, H, W) && frame_hash(a) == landscape, "first rotation: as painted");
  CHECK(np_render_size_kept(a, W, H) == 1, "the size left kept");
  CHECK(np_set_render_size(a, W, H) && frame_hash(a) == portrait, "rotated back: as painted");
  /* One faceplate: painting ahead for a third size drops the kept one. */
  CHECK(np_paint_ahead(a, H - 100, W) && np_render_size_kept(a, H, W) == 0, "one faceplate");
  np_face_kept_drop(a);
  CHECK(np_render_size_kept(a, H - 100, W) == 0, "dropped");
  /* Rotated at once: the resize waits for the rest of the paint. */
  CHECK(np_paint_ahead(a, H, W) && np_set_render_size(a, H, W) && frame_hash(a) == landscape,
        "rotated during the paint ahead");
  CHECK(np_set_render_size(a, W, H) && frame_hash(a) == portrait, "and back");
  /* np_paint_soon (a zoom step) paints the same faceplate at the caller's priority. */
  np_face_kept_drop(a);
  CHECK(np_paint_soon(a, H, W) && np_set_render_size(a, H, W) && frame_hash(a) == landscape,
        "painted soon");
  CHECK(np_set_render_size(a, W, H) && frame_hash(a) == portrait, "and back again");
  /* Kept through a resize within this orientation (a side pane), dropped by a resize to the
   * other orientation at another size (then the size left is kept). */
  np_face_kept_drop(a);
  CHECK(np_paint_ahead(a, H, W) && painted_ahead(a, H, W), "painted ahead again");
  CHECK(np_set_render_size(a, W - 40, H) && np_render_size_kept(a, H, W) == 1,
        "kept through a resize within the orientation");
  CHECK(np_set_render_size(a, H - 60, W) && np_render_size_kept(a, H, W) == 0 &&
            np_render_size_kept(a, W - 40, H) == 1, "another size: the size left kept instead");
  CHECK(np_set_render_size(a, W, H) && frame_hash(a) == portrait, "back to the start");
  /* Stopped by Magnify Display; the rotation then paints. */
  np_face_kept_drop(a);
  CHECK(np_paint_ahead(a, H, W), "painted ahead before Magnify Display");
  np_set_magnify(a, !a->magnify);
  CHECK(np_render_size_kept(a, H, W) == 0, "Magnify Display stops it");
  np_set_magnify(a, !a->magnify);
  CHECK(np_set_render_size(a, H, W) && frame_hash(a) == landscape, "then painted at rotation");
  /* A skin change during the paint ahead (np_select_skin: Android's select() reopening the
   * model shown, with the skin the test or the user chose). It hands the old faces to the
   * candidate it closes, so the paint ahead of one of them is stopped first (it read their freed
   * fonts: a SIGSEGV in np_face_paint_stoppable), and the slot is empty after: it named an old
   * face. */
  CHECK(np_set_render_size(a, W, H), "portrait before the skin change");
  np_face_kept_drop(a);
  CHECK(np_paint_ahead(a, H, W), "painted ahead before a skin change");
  char error[512] = "";
  CHECK(np_select_skin(a, kml, error, sizeof error), "skin change: %s", error);
  CHECK(!a->kept.job && !a->kept.base, "a skin change stops the paint ahead and empties the slot");
  CHECK(np_set_render_size(a, W, H) && frame_hash(a) == portrait && np_set_render_size(a, H, W) &&
            frame_hash(a) == landscape, "the new skin paints both orientations");
  /* Closed during the paint ahead: stopped and joined before the face is freed. */
  CHECK(np_set_render_size(a, W, H) && np_render_size_kept(a, H, W) == 1 &&
            !np_paint_ahead(a, H, W), "kept already: nothing to paint ahead");
  np_face_kept_drop(a);
  CHECK(np_paint_ahead(a, H, W), "painted ahead before closing");
  np_close(a);
  if (!failures)
    printf("PASS paint ahead %s: first rotation and back as painted, waited, one faceplate, "
           "kept within an orientation, stopped by Magnify Display, a skin change and closing\n",
           kml);
#else
  CHECK(!np_paint_ahead(a, H, W), "no background paint on this platform");
  np_close(a);
  if (!failures)
    printf("PASS paint ahead %s: none on this platform\n", kml);
#endif
  return failures ? 1 : 0;
}

/* The paint ahead under stress, for the sanitizer builds (ASan, TSan; by hand, and the ahead-stress
 * test below): rounds of a paint ahead of the other orientation and, while it may still be
 * painting, what the UI thread does meanwhile: a key held and drawn pressed, a rotation (which
 * waits for the paint), Magnify Display, Show Keyboard Mappings, a skin change, a stop. */
static int ahead_stress(const char *kml, int rounds) {
  enum { W = 540, H = 1200 };
  np_app *a = np_open(kml);
  CHECK(a && np_set_render_size(a, W, H), "open %s: %s", kml, np_open_error());
  if (failures) {
    np_close(a);
    return 1;
  }
  int codes[KML_MAX_BUTTON], count = 0;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && !a->kml->button[i]->virtual)
      codes[count++] = a->kml->button[i]->user_keycode;
  unsigned seed = 20261210u, done[7] = {0};
  char error[512] = "";
  for (int r = 0; r < rounds && !failures; r++) {
    bool portrait = a->width < a->height;
    np_paint_ahead(a, portrait ? H : W, portrait ? W : H);
    seed = seed * 1103515245u + 12345u;
    unsigned action = (seed >> 16) % 7;
    done[action]++;
    switch (action) {
    case 0:                          /* a key held, drawn pressed, released */
      if (count) {
        np_face_box b = key_box(a, codes[(seed >> 8) % (unsigned)count]);
        np_pointer_id(a, 0, b.x + b.w / 2, b.y + b.h / 2, true);
        a->dirty = true;
        CHECK(np_render(a), "render pressed");
        np_release(a);
        np_render(a);
      }
      break;
    case 1:                          /* rotated */
      CHECK(np_set_render_size(a, portrait ? H : W, portrait ? W : H), "rotate");
      break;
    case 2:
      np_set_magnify(a, !a->magnify);
      break;
    case 3:
      np_set_keymap_labels(a, !np_keymap_labels(a));
      break;
    case 4:
      CHECK(np_select_skin(a, kml, error, sizeof error), "skin change: %s", error);
      CHECK(!a->kept.job && !a->kept.base, "a skin change empties the slot");
      CHECK(np_set_render_size(a, W, H), "size after the skin change");
      break;
    case 5:                          /* stopped */
      np_face_kept_drop(a);
      break;
    default:                         /* a resize within the orientation (a side pane) */
      CHECK(np_set_render_size(a, portrait ? W - 40 : H - 40, portrait ? H : W), "side pane");
      CHECK(np_set_render_size(a, portrait ? W : H, portrait ? H : W), "side pane closed");
      break;
    }
  }
  np_close(a);
  if (!failures)
    printf("PASS paint ahead stress %s: %d rounds (pressed %u, rotated %u, magnify %u, keymap %u, "
           "skin %u, stopped %u, side pane %u)\n", kml, rounds, done[0], done[1], done[2], done[3],
           done[4], done[5], done[6]);
  return failures ? 1 : 0;
}

int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "ahead"))
    return ahead_tests(argv[2]);
  if (argc == 4 && !strcmp(argv[1], "ahead-stress"))
    return ahead_stress(argv[2], atoi(argv[3]));
  if (argc == 3 && !strcmp(argv[1], "anchors"))
    return anchor_tests(argv[2]);
  if (argc == 5 && !strcmp(argv[1], "keys"))
    return print_keys(argv[2], atoi(argv[3]), atoi(argv[4]));
  if (argc == 3 && !strcmp(argv[1], "holes"))
    return hole_tests(argv[2]);
  if (argc == 2 && !strcmp(argv[1], "strict-assert")) {
    /* tests/test_strict_asserts.py: a failed stb_truetype check aborts under ctest
       (NP_STRICT_ASSERTS), whatever the build type (native/strict_assert.h). */
    np_strict_assert_failed("the strict-assert guard", __FILE__, __LINE__);
    return 0;
  }
  if (argc >= 4 && !strcmp(argv[1], "render-sequence"))
    return render_sequence(argv[2], argv[3], argc - 4, argv + 4);
  if ((argc == 6 || (argc == 7 && !strcmp(argv[6], "run"))) && !strcmp(argv[1], "render-one")) {
    /* KML W H OUT.bgra [run]: with run, after the calculator has run 0.5 s
       (as render-raw run), so a face switched ON by default shows its
       powered-up display, as on a device that has been running. */
    np_app *a = np_open(argv[2]);
    if (!a || !np_set_render_size(a, atoi(argv[3]), atoi(argv[4])))
      return 1;
    if (argc == 7)
      sim_advance(a->sim, 500000);
    a->dirty = true;
    np_render(a);
    FILE *out = fopen(argv[5], "wb");
    for (size_t i = 0; out && i < (size_t)a->width * a->height; i++) {
      uint32_t p = a->pixels[i];
      unsigned char b[4] = {p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24 & 255};
      fwrite(b, 1, 4, out);
    }
    int ok = out && !fclose(out);
    np_close(a);
    return ok ? 0 : 1;
  }
  if (argc == 7 && !strcmp(argv[1], "render-pressed")) {
    /* KML W H KEYCODE OUT.bgra: the frame with that key held down; prints the key's box. */
    np_app *a = np_open(argv[2]);
    if (!a || !np_set_render_size(a, atoi(argv[3]), atoi(argv[4])))
      return 1;
    np_face_box b = key_box(a, atoi(argv[5]));
    np_pointer_id(a, 0, b.x + b.w / 2, b.y + b.h / 2, true);
    if (a->pressed != atoi(argv[5]) || !np_render(a)) {
      np_close(a);
      return 1;
    }
    FILE *out = fopen(argv[6], "wb");
    for (size_t i = 0; out && i < (size_t)a->width * a->height; i++) {
      uint32_t p = a->pixels[i];
      unsigned char px[4] = {p & 255, p >> 8 & 255, p >> 16 & 255, p >> 24 & 255};
      fwrite(px, 1, 4, out);
    }
    int ok = out && !fclose(out);
    printf("key %d %d %d %d %d\n", atoi(argv[5]), b.x, b.y, b.w, b.h);
    np_close(a);
    return ok ? 0 : 1;
  }
  if (argc >= 6 && !strcmp(argv[1], "state"))
    return state_frame(argv[2], atoi(argv[3]), atoi(argv[4]), argv[5], argc - 6, argv + 6);
  if ((argc == 4 || argc == 6) && !strcmp(argv[1], "paint"))
    return paint(argv[2], argv[3], argc == 6 ? atoi(argv[4]) : 0, argc == 6 ? atoi(argv[5]) : 0);
  if ((argc == 4 || argc == 5) && !strcmp(argv[1], "render-raw"))
    return render_raw(argv[2], argv[3], argc == 5 && !strcmp(argv[4], "run"));
  if (argc >= 4 && !strcmp(argv[1], "hashes"))
    return pixel_tests(argv[2], argv[3], argc == 5 && !strcmp(argv[4], "--write"));
  if (argc == 4 && !strcmp(argv[1], "pair"))
    return pair_tests(argv[2], argv[3]);
  if (argc == 3 && !strcmp(argv[1], "show-orientation"))
    return show_orientation_tests(argv[2]);
  if (argc == 2 && !strcmp(argv[1], "switch-syntax"))
    return switch_syntax_tests();
  if ((argc == 4 || argc == 5) && !strcmp(argv[1], "switch")) {
    bool interaction_only = argc == 5 && !strcmp(argv[4], "--interaction-only");
    if (argc == 5 && !interaction_only && strcmp(argv[4], "--sweep"))
      return 2;
    int result = switch_tests(argv[2], atoi(argv[3]), !interaction_only);
    return argc == 4 ? result | switch_syntax_tests() : result;
  }
  if ((argc == 3 || argc == 4) && !strcmp(argv[1], "classic-pressed"))
    return classic_pressed(argv[2], argc == 4 ? argv[3] : NULL);
  if (argc == 3 && !strcmp(argv[1], "resolve"))
    return resolve_tests(argv[2]);
  if (argc >= 3 && !strcmp(argv[1], "legend-units"))
    return legend_unit_tests(argc - 2, argv + 2);
  if (argc == 4 && !strcmp(argv[1], "app"))
    return app_tests(argv[2], argv[3], "5.0000", "8.0000", "11.0000");
  if (argc == 7 && !strcmp(argv[1], "app"))
    return app_tests(argv[2], argv[3], argv[4], argv[5], argv[6]);
  if (argc == 8 && !strcmp(argv[1], "app")) {
    if (sscanf(argv[7], "%d,%d,%d,%d,%d,%d", &key_on, &key_clear, &key_2, &key_enter, &key_3,
               &key_plus) != 6) {
      fprintf(stderr, "KEYS: ON,CLEAR,2,ENTER,3,+ (ON -1 for none)\n");
      return 2;
    }
    return app_tests(argv[2], argv[3], argv[4], argv[5], argv[6]);
  }
  if (argc >= 3 && !strcmp(argv[1], "annunciators"))
    return annunciator_tests(argc - 2, argv + 2);
  fprintf(stderr, "usage: np-face-test resolve FACE | legend-units FACE... | app STOCK_KML ADAPTIVE_DIR | annunciators FACE...\n");
  return 2;
}
