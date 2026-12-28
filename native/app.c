/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "card_presentation.h"
#include "nut_ram.h"
#include "faceplate_path.h"
#include "hp41_power.h"
#include "hp41_ports.h"
#include "paper_render.h"
#include "paper_text.h"
#include "printer.h"
#include "segment_coverage.h"
#include "face.h"
#include "overlay.h"
#include "power_switch.h"
#include "calcdef.h"
#include "hpil_tcp.h"
#include "file_claim.h"
#include "hpil_serial.h"
#include "thermal_serial.h"
#include "infrared_udp.h"
#include "audio.h"
#include "platform.h"
#include "mod1_file.h"
#include "arch.h"
#include "debug.h"
#include "trace.h"
#include "elapsed_time_us.h"
#include <time.h>
#include "phineas.h"
#include "crc.h"
#include "keymap.h"
#include "user_registers.h"
#include "program_loader.h"
#include <libxml/tree.h>
#include "program_library.h"
#include "program_memory.h"
#include "firmware.h"
#include "panamatik.h"
#include "stack_y.h"
#include "dm41.h"
#include "hp41_font.h"
#include "proc_capricorn.h"
#include "lite_features.h"
#include "hp75/hp75_lcd_font.h"
/* the HP-75C's HP-IL devices for every one opened (np_hp75_hpil_defaults) */
static np_hp75_hpil hp75_default_hpil;
#include "ilvideo/render.h"
#include "hp75_screen_fonts.h"
#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#ifdef NP_RAW_IMAGES
static uint32_t *load_image(const char *path, int *w, int *h) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  unsigned char b[8];
  if (fread(b, 1, 8, f) != 8) {
    fclose(f);
    return NULL;
  }
  *w = b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24;
  *h = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24;
  if (*w <= 0 || *h <= 0 || *w > 4096 || *h > 4096) {
    fclose(f);
    return NULL;
  }
  size_t n = (size_t)*w * *h;
  uint32_t *p = malloc(n * 4);
  if (!p) {
    fclose(f);
    return NULL;
  }
  for (size_t i = 0; i < n; i++) {
    if (fread(b, 1, 4, f) != 4) {
      free(p);
      fclose(f);
      return NULL;
    }
    p[i] = ((uint32_t)(uint32_t)b[3] << 24) | b[0] << 16 | b[1] << 8 | b[2];
  }
  fclose(f);
  return p;
}
#else
bool np_load_png_skin(np_app *a, const char *path);
#endif
static bool dm_lcd_on(const segment_bitmap_t *display) {
  for (int cell = 0; cell < NP_DM_CELLS; cell++)
    if (display[cell])
      return true;
  return false;
}
static void update(void *ref, int n, segment_bitmap_t *s) {
  np_app *a = ref;
  segment_bitmap_t next[15] = {0};
  for (int i = 0; i < n && i < 15; i++)
    next[i] = s[i];
  if (memcmp(next, a->display, sizeof next)) {
    memcpy(a->display, next, sizeof next);
    a->dirty = true;
  } else if (a->stack_y && dm_lcd_on(next) && np_stack_y_needs_refresh(a)) {
    a->dirty = true;
  }
}
static char open_error[640];
const char *np_open_error(void) { return open_error; }
static bool hp25c_definition_matches(const np_app *a, sim_t *sim) {
  return strcmp(a->kml->model, "25c") ||
         !strcmp(calcdef_get_model_name(sim_get_calcdef(sim)), "25c");
}
/* Bitmap skins: the segment coverage and masks for the kml_t's current
 * digit geometry (the declared one, or the magnified one). Rebuilds both;
 * false on the same conditions the open path rejects. */
static bool bitmap_display_build(np_app *a) {
  kml_t *k = a->kml;
  uint32_t segment_colors[KML_MAX_SEGMENT], segment_bits[KML_MAX_SEGMENT];
  size_t segment_count = 0;
  for (int bit = 0; bit < KML_MAX_SEGMENT; bit++)
    if (k->segment[bit]) {
      color_t c = k->segment[bit]->color;
      segment_colors[segment_count] = (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b;
      segment_bits[segment_count++] = 1u << bit;
    }
  np_segment_coverage_free(a->segment_coverage);
  a->segment_coverage = NULL;
  free(a->segment_masks);
  a->segment_masks = NULL;
  if (k->segment_alpha) {
    a->segment_coverage = np_segment_coverage_create_alpha(a->segments, a->sw, a->sh,
        k->segment_image_size.width, k->segment_image_size.height,
        k->digit_size.width, k->digit_size.height, segment_bits, segment_count);
    return a->segment_coverage != NULL;
  }
  if (!k->segment_image_fn && np_kml_drawn_segments(k)) {
    /* 0.78/0.79 line/rect segments: bars in pixels of the declared cell, as Nonpareil draws them.
     * Magnify scales the cell and the bars with it. */
    int rects[4 * KML_MAX_SEGMENT];
    size_t n = 0;
    for (int bit = 0; bit < KML_MAX_SEGMENT; bit++)
      if (k->segment[bit]) {
        kml_segment_t *sg = k->segment[bit];
        rects[4 * n] = sg->offset.x; rects[4 * n + 1] = sg->offset.y;
        rects[4 * n + 2] = sg->size.width; rects[4 * n + 3] = sg->size.height;
        if (sg->offset.x < 0 || sg->offset.y < 0 || sg->size.width < 0 || sg->size.height < 0)
          break;
        segment_bits[n++] = 1u << bit;
      }
    a->segment_coverage = n == segment_count ? np_segment_coverage_create_rects(
        rects, segment_bits, n, a->skin_digit[2], a->skin_digit[3], k->digit_size.width, k->digit_size.height) : NULL;
  } else
    a->segment_coverage = np_segment_coverage_create(a->segments, a->sw, a->sh,
        k->segment_image_offset.x, k->segment_image_offset.y,
        k->segment_image_size.width, k->segment_image_size.height,
        k->digit_size.width, k->digit_size.height, segment_colors, segment_bits, segment_count);
  if (!a->segment_coverage)
    return false;
  a->segment_masks = calloc((size_t)k->digit_size.width * k->digit_size.height,
                            sizeof(uint32_t));
  if (!a->segment_masks)
    return false;
  for (int y = 0; y < k->digit_size.height; y++)
    for (int x = 0; x < k->digit_size.width; x++) {
      int64_t sx = (int64_t)k->segment_image_offset.x +
               x * k->segment_image_size.width / k->digit_size.width;
      int64_t sy = (int64_t)k->segment_image_offset.y +
               y * k->segment_image_size.height / k->digit_size.height;
      if (!a->segments || sx < 0 || sy < 0 || sx >= a->sw || sy >= a->sh)
        continue;
      uint32_t color = a->segments[sy * a->sw + sx] & 0xffffff;
      for (int bit = 0; bit < KML_MAX_SEGMENT; bit++)
        if (k->segment[bit]) {
          color_t c = k->segment[bit]->color;
          if (color == ((uint32_t)c.r << 16 | (uint32_t)c.g << 8 | c.b))
            a->segment_masks[y * k->digit_size.width + x] |= 1u << bit;
        }
    }
  return true;
}

/* A Nonpareil 0.78 skin gives a place to each switch position and none to the switch. Each position
 * is a tap target of the switch's size there, and the switch is the area of them all. */
static void place_switches(kml_t *k) {
  for (int i = 0; i < KML_MAX_SWITCH; i++) {
    kml_switch_t *sw = k->kswitch[i];
    if (!sw || sw->offset.x || sw->offset.y || sw->size.width <= 0 || sw->size.height <= 0) continue;
    const kml_size_t size = sw->size;
    int left = INT_MAX, top = INT_MAX, right = 0, bottom = 0;
    for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
      const kml_switch_position_t *at = sw->position[p];
      if (!at || !at->has_offset || at->offset.x < 0 || at->offset.y < 0 || at->offset.x > 4095 || at->offset.y > 4095)
        continue;
      if (!sw->has_label[p]) {
        sw->has_label[p] = true;
        sw->label_offset[p] = at->offset;
        sw->label_size[p] = size;
      }
      if (at->offset.x < left) left = at->offset.x;
      if (at->offset.y < top) top = at->offset.y;
      if (at->offset.x > right) right = at->offset.x;
      if (at->offset.y > bottom) bottom = at->offset.y;
      sw->by_position = true;
    }
    if (!sw->by_position) continue;
    sw->offset = (kml_offset_t){left, top};
    sw->size = (kml_size_t){right - left + size.width, bottom - top + size.height};
  }
}

/* The ink box of a bitmap skin's digit, relative to its cell (x0, y0, x1, y1
 * in cell pixels): the drawn segment rectangles, or the coverage of every
 * segment lit. The full cell when nothing can be measured. */
static void bitmap_glyph_box(np_app *a, double box[4]) {
  kml_t *k = a->kml;
  box[0] = box[1] = 0;
  box[2] = k->digit_size.width;
  box[3] = k->digit_size.height;
  double x0 = HUGE_VAL, y0 = HUGE_VAL, x1 = -HUGE_VAL, y1 = -HUGE_VAL;
  if (!k->segment_image_fn && np_kml_drawn_segments(k)) {
    for (int bit = 0; bit < KML_MAX_SEGMENT; bit++)
      if (k->segment[bit]) {
        kml_segment_t *sg = k->segment[bit];
        x0 = fmin(x0, (double)sg->offset.x);
        y0 = fmin(y0, (double)sg->offset.y);
        x1 = fmax(x1, (double)sg->offset.x + sg->size.width);
        y1 = fmax(y1, (double)sg->offset.y + sg->size.height);
      }
  } else if (a->segment_coverage && k->digit_size.width > 0 && k->digit_size.height > 0) {
    uint8_t *mask = malloc((size_t)k->digit_size.width * k->digit_size.height);
    if (!mask)
      return;
    np_segment_coverage_mask(a->segment_coverage, 0xffffffffu, mask);
    for (int y = 0; y < k->digit_size.height; y++)
      for (int x = 0; x < k->digit_size.width; x++)
        if (mask[y * k->digit_size.width + x]) {
          x0 = fmin(x0, x); x1 = fmax(x1, x + 1.0);
          y0 = fmin(y0, y); y1 = fmax(y1, y + 1.0);
        }
    free(mask);
  }
  if (x1 > x0 && y1 > y0) {
    box[0] = x0; box[1] = y0; box[2] = x1; box[3] = y1;
  }
}

/* Restore the declared bitmap layout before applying a display mode. HP-10
 * uses the declared cells in Magnify Display and a full-width compact row
 * in normal mode. */
static void bitmap_digit_layout(np_app *a, bool compact) {
  kml_t *k = a->kml;
  np_face_box cell = {a->skin_digit[0], a->skin_digit[1], a->skin_digit[2], a->skin_digit[3]};
  k->digit_span = compact ? np_hp10_compact_digits(&cell, k->display_digits) : 0;
  k->digit_offset = (kml_offset_t){cell.x, cell.y};
  k->digit_size = (kml_size_t){cell.w, cell.h};
  k->digit_pitch = k->digit_span ? k->digit_span / (k->display_digits - 1) : cell.w;
}

/* Np_set_magnify, face.c: a bitmap skin's digit block
 * grows inside its display glass; the coverage and masks are rebuilt for
 * the new cell size. The kml_t's declared geometry returns when off, and
 * after any failure (the display then stays as it was). */
void np_bitmap_magnify(np_app *a) {
  if (!a || !a->kml || a->face || !a->skin_digit[2] || !a->skin_digit[3])
    return;
  kml_t *k = a->kml;
  bool hp10 = !strcmp(k->model, "10");
  bitmap_digit_layout(a, hp10 && !a->magnify);
  if (a->magnify && !hp10) {
    np_face_box anns[KML_MAX_ANNUNCIATOR];
    int ann_count = 0;
    for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++)
      if (k->annunciator[i]) {
        anns[ann_count].x = k->annunciator[i]->offset.x;
        anns[ann_count].y = k->annunciator[i]->offset.y;
        anns[ann_count].w = k->annunciator[i]->size.width;
        anns[ann_count].h = k->annunciator[i]->size.height;
        ann_count++;
      }
    np_face_box display = {0, 0, k->display_size.width, k->display_size.height};
    /* The ink box grows (np_face_magnify_layout), and the cell
     * with it, by the same factors about the ink. */
    double ink[4];
    bitmap_display_build(a);         /* measure the declared cell's coverage */
    bitmap_glyph_box(a, ink);
    np_face_box glyph = {k->digit_offset.x + (int)ink[0], k->digit_offset.y + (int)ink[1],
                         (int)(ink[2] - ink[0]), (int)(ink[3] - ink[1])};
    np_face_magnified grown;
    if (np_face_magnify_layout(&display, &glyph, k->digit_pitch > 0 ? k->digit_pitch : k->digit_size.width,
                               k->display_digits, anns, ann_count, &grown)) {
      k->digit_offset.x = (int)lround(grown.x - ink[0] * grown.sx);
      k->digit_offset.y = (int)lround(grown.y - ink[1] * grown.sy);
      k->digit_size.width = (int)lround(k->digit_size.width * grown.sx);
      k->digit_size.height = (int)lround(k->digit_size.height * grown.sy);
      k->digit_pitch = (int)floor(grown.pitch);
      k->digit_span = k->display_digits > 1 ? (int)lround(grown.pitch * (k->display_digits - 1)) : 0;
    }
  }
  if (!bitmap_display_build(a)) {   /* put the display back as it was */
    bitmap_digit_layout(a, hp10);
    if (!bitmap_display_build(a))
      a->dirty = true;              /* the open-time build succeeded once */
    return;
  }
  /* The pitch must clear the ink the coverage really draws (the area
   * filter's edges move with the cell size, and a taller cell can widen a
   * decimal point that sat a pixel from the next digit): measure and narrow
   * the cell until the glyphs clear each other by a pixel. If that would cost
   * more than a sixth of the declared width, show the declared display. */
  while (a->magnify && k->digit_pitch <= k->digit_size.width) {
    uint8_t *ink = malloc((size_t)k->digit_size.width * k->digit_size.height);
    int lo = 0, hi = k->digit_size.width;
    if (ink) {
      lo = k->digit_size.width;
      hi = 0;
      np_segment_coverage_mask(a->segment_coverage, 0xffffffffu, ink);
      for (int y = 0; y < k->digit_size.height; y++)
        for (int x = 0; x < k->digit_size.width; x++)
          if (ink[y * k->digit_size.width + x]) {
            if (x < lo) lo = x;
            if (x + 1 > hi) hi = x + 1;
          }
      free(ink);
    }
    if (k->digit_pitch >= hi - lo + 1)
      break;                       /* the glyphs clear each other by a pixel */
    if (k->digit_size.width <= a->skin_digit[2] - a->skin_digit[2] / 6) {
      bitmap_digit_layout(a, hp10);   /* nothing left to trade: the declared display */
      bitmap_display_build(a);
      break;
    }
    k->digit_size.width--;
    k->digit_offset.x += (k->digit_size.width & 1); /* narrow about the middle */
    if (!bitmap_display_build(a)) { /* put the display back as it was */
      bitmap_digit_layout(a, hp10);
      bitmap_display_build(a);
      break;
    }
  }
  a->dirty = true;
}

/* Android's output device is shared by the live session and any overlapping
 * candidate lifetimes. Pause releases it earlier when the activity stops. */
static atomic_uint open_apps;
bool np_apps_open(void) { return atomic_load(&open_apps) != 0; }

/* The stock bitmap skins of the HP-35 (all three), 45, 55, 70 and 80 draw each
   key in a dark well that reaches into the pixel round the KML's button
   rectangle. A press that shades the rectangle alone leaves that pixel as it
   was, lighter than a black key. The stock HP-65 and
   67 skins show no such rim, as their ring is as dark as their keys. So the
   skin pixel more on every side, as an adaptive face's "cover" is shaded
   (native/face.c); the rectangle is still all that takes the press. A bitmap
   skin is rendered at its own size and scaled whole by each frontend, so the
   pixel scales with the key. */
static bool classic_stock_skin(const kml_t *k) {
  static const char *const models[] = {"35", "45", "55", "70", "80"};
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++)
    if (k->model && !strcmp(k->model, models[i]))
      return true;
  return false;
}
static void stock_press_shade(kml_t *k, int width, int height) {
  if (!classic_stock_skin(k))
    return;
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = k->button[i];
    if (!b || b->virtual || b->size.width <= 0 || b->size.height <= 0)
      continue;
    int x0 = b->offset.x > 0 ? b->offset.x - 1 : 0, y0 = b->offset.y > 0 ? b->offset.y - 1 : 0;
    int x1 = b->offset.x + b->size.width + 1, y1 = b->offset.y + b->size.height + 1;
    if (x1 > width) x1 = width;
    if (y1 > height) y1 = height;
    if (x1 <= x0 || y1 <= y0)
      continue;
    b->shade_offset = (kml_offset_t){x0, y0};
    b->shade_size = (kml_size_t){x1 - x0, y1 - y0};
  }
}

static np_app *allocate_app(void) {
  np_app *a = calloc(1, sizeof *a);
  if (a) atomic_fetch_add(&open_apps, 1);
  return a;
}

static np_app *open_app(const char *path, const char *rom, bool bitmap_graphics) {
  snprintf(open_error,sizeof open_error,"Cannot load calculator. Select a prepared KML file with its NCD and image assets.");
  if (!path || strlen(path) > 4000)
    return NULL;
  np_app *a = allocate_app();
  if (!a)
    return NULL;
  a->pressed = NP_NO_KEY;
  a->slide.sw = -1;
  a->keyboard_only = !bitmap_graphics;
  a->speed_ratio = 1.0;
  a->dirty = true;
  a->kml = read_kml_file((char *)path);
  if (!a->kml) {
    np_close(a);
    return NULL;
  }
  /* An adaptive face (native/face.c) resolves into this kml_t and builds the
   * face, display and segment buffers itself; bitmap skins are unchanged. */
#ifdef NP_LITE_CORE
  if (!a->kml->face_fn) {
    snprintf(open_error, sizeof open_error, "This build requires an adaptive face.");
    np_close(a);
    return NULL;
  }
  const bool face = true;
#else
  const bool face = a->kml->face_fn != NULL;
#endif
  if (face && !np_face_open(a, path)) {
    snprintf(open_error,sizeof open_error,"Cannot load the adaptive face named by the skin.");
    np_close(a);
    return NULL;
  }
  {
    int cols, rows;
    if (face && np_face_matrix(a->face, &cols, &rows)) {
      a->kml->matrix_cols = cols;   /* the HP-75C's dot matrix LCD */
      a->kml->matrix_rows = rows;
    }
  }
  const bool tall = a->kml->dm_style && a->kml->display_digits == NP_DM41_COLS;   /* the HP-41's */
  if (a->kml->dm_style && (!face || (tall ? !(a->dm41 = calloc(1, sizeof *a->dm41))
                                          : !(a->stack_y = np_stack_y_new())))) {
    snprintf(open_error, sizeof open_error, "DM Style requires an adaptive face.");
    np_close(a);
    return NULL;
  }
  /* A dot matrix display (the HP-75C's) has no digit cells. */
  const bool matrix = a->kml->matrix_cols > 0;
  if (!a->kml->model || (!matrix && (a->kml->digit_size.width <= 0 ||
      a->kml->digit_size.width > 512 || a->kml->digit_size.height <= 0 ||
      a->kml->digit_size.height > 512))) {
    np_close(a);
    return NULL;
  }
  char file[4096];
  strcpy(file, path);
  char *dot = strrchr(file, '.');
  if (!dot) {
    np_close(a);
    return NULL;
  }
#ifdef NP_RAW_IMAGES
  bitmap_graphics = true; /* keep legacy precomposited assets on their existing path */
  if (face) { /* legacy precomposited assets have no adaptive faces */
    np_close(a);
    return NULL;
  }
  strcpy(dot, ".rgba");
  a->base = load_image(file, &a->width, &a->height);
  strcpy(dot, ".ncd");
  strcpy(a->ncd, file);
  FILE *check = fopen(file, "rb");
  if (!check || !a->base) {
    if (check)
      fclose(check);
    np_close(a);
    return NULL;
  }
  fclose(check);
  char *slash = strrchr(file, '/'), *back = strrchr(file, '\\');
  if (back && (!slash || back > slash))
    slash = back;
  char *name = slash ? slash + 1 : file;
  strcpy(name, "segments.rgba");
  a->segments = load_image(file, &a->sw, &a->sh);
  strcpy(name, "annunciators.rgba");
  a->ann = load_image(file, &a->aw, &a->ah);
  if (!a->segments || !a->ann) {
    np_close(a);
    return NULL;
  }
#else
  strcpy(dot, ".ncd");
  if (!np_faceplate_rom(path, a->kml->model, a->ncd, sizeof a->ncd))
    strcpy(a->ncd, file);
  np_firmware_default_for_skin(a);
  FILE *check = fopen(a->ncd, "rb");
  if (!check && rom && strlen(rom) < sizeof a->ncd) {
    snprintf(a->ncd, sizeof a->ncd, "%s", rom);
    check = fopen(a->ncd, "rb");
  }
  if (!check) {
    np_close(a);
    return NULL;
  }
  fclose(check);
  if (!face && bitmap_graphics && !np_load_png_skin(a, path)) {
    np_close(a);
    return NULL;
  }
#endif
  kml_t *k = a->kml;
  if (!face && bitmap_graphics) {
  a->pixels = malloc((size_t)a->width * a->height * 4);
  if (!a->pixels) {
    np_close(a);
    return NULL;
  }
  place_switches(k);
  /* The skin's declared digit block (restored when magnify is off). */
  a->skin_digit[0] = k->digit_offset.x;
  a->skin_digit[1] = k->digit_offset.y;
  a->skin_digit[2] = k->digit_size.width;
  a->skin_digit[3] = k->digit_size.height;
  if (!matrix) bitmap_digit_layout(a, !strcmp(k->model, "10"));
  if (!matrix && !bitmap_display_build(a)) {
    snprintf(open_error, sizeof open_error, "Cannot build display coverage: invalid segment dimensions or insufficient memory.");
    np_close(a);
    return NULL;
  }
  stock_press_shade(k, a->width, a->height);
  }
  a->dirty = true;
  a->sim = sim_init(a->ncd, update, a);
  if (!a->sim) {
    const char *reason=calcdef_last_error();
    if (*reason) snprintf(open_error,sizeof open_error,"Cannot load calculator definition: %s",reason);
    np_close(a);
    return NULL;
  }
  if (!hp25c_definition_matches(a, a->sim)) {
    snprintf(open_error, sizeof open_error, "An HP-25C skin requires an HP-25C definition. Use the bundled 25c.ncd.");
    np_close(a);
    return NULL;
  }
  if (a->stack_y &&
      calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_VOYAGER) {
    snprintf(open_error, sizeof open_error, "DM Style requires Voyager firmware.");
    np_close(a);
    return NULL;
  }
  np_firmware_skin(a, path);
  if (np_is_hp75(a))
    a->hp75_hpil = hp75_default_hpil;
  np_peripherals_bind(a);
  sim_reset(a->sim);
  np_hp75_screen_sync(a);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (k->kswitch[i])
      sim_set_switch(a->sim, i, k->kswitch[i]->default_position);
  /* A power switch the skin does not draw (the stock Spice skins: their NCDs
   * wire OFF/ON for the adaptive faces) sits where the CPU's power flag
   * says, ON, so a live switch to a skin that draws it shows it ON. */
  if (!np_lp_present(a->sim)) np_power_switch_sync(a->sim);
  sim_start(a->sim);
  sim_set_changed(a->sim, false);
  open_error[0]=0;
  return a;
}
np_app *np_open(const char *path) { return np_open_rom(path, NULL); }
/* 0.16: a skin from outside the package (an old Nonpareil release
   skin, an upstream one) comes without the model's ROM beside its KML; rom,
   when given, is used then (the running calculator's, for np_select_skin). */
np_app *np_open_rom(const char *path, const char *rom) {
  np_app *a = open_app(path, rom, true);
  if (a) np_lp_publish(a->sim);
  return a;
}
np_app *np_open_skin_candidate(const char *path, const char *rom) { return open_app(path, rom, true); }
np_app *np_open_for_keyboard(const char *path) { return open_app(path, NULL, false); }

void np_close_hp41_preflight(np_app *scratch) {
  if (!scratch) return;
  scratch->kml = NULL;  /* Borrowed from the live calculator. */
  np_close(scratch);
}

np_app *np_open_hp41_preflight(const np_app *live) {
  np_app *a = allocate_app();
  if (!a) return NULL;
  a->pressed = NP_NO_KEY;
  a->slide.sw = -1;
  a->speed_ratio = 1;
  a->kml = live->kml;
  memcpy(a->ncd, live->ncd, sizeof a->ncd);
  a->sim = sim_init(a->ncd, update, a);
  if (!a->sim) {
    np_close_hp41_preflight(a);
    return NULL;
  }
  for (plugin_module_t *m = sim_get_next_module(live->sim, NULL); m;
       m = sim_get_next_module(live->sim, m)) {
    if (!sim_install_module(a->sim, plugin_module_get_path(m),
                            plugin_module_get_port(m), false)) {
      np_close_hp41_preflight(a);
      return NULL;
    }
  }
  unsigned loose = sim_hp41_ram_present(live->sim) & ~sim_hp41_ram_present(a->sim);
  for (int block = 0; block < SIM_HP41_RAM_BLOCKS; block++)
    if (loose >> block & 1)
      sim_create_ram(a->sim, sim_hp41_ram_block_base[block], sim_hp41_ram_block_size[block]);
  sim_reset(a->sim);
  sim_start(a->sim);
  return a;
}

bool np_state_read_checked(sim_t *sim, const char *path, const char *original,
                           char **overlay_id, char **overlay_text, unsigned *dm41_views, const char *model,
                           np_card_slot *slot, np_card_slot *shown, void **media, xmlNode **notes);
static bool direct_input(np_app *a);
static bool has_paper_advance(const np_app *a);
/* A program, or anything else that keeps the processor from waiting for a key. */
static bool runs_on(np_app *a) {
  if (np_is_hp75(a)) return hp75_busy(capricorn_machine(a->sim));
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int awake = sim_find_register(a->sim, cpu, (char *)"awake");
  uint64_t on = 0;
  return awake >= 0 && sim_read_register(a->sim, cpu, awake, 0, &on) && on;
}
/* A program that an HP-41's alarm started after the last save changes the calculator as a key does. The operating system
   keeps S13 up while a program runs; the clock in the display and an alarm that only beeps leave it down. */
static void alarm_started(np_app *a) {
  if (!a->used || sim_changed(a->sim) || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT || !runs_on(a)) return;
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int flags = sim_find_register(a->sim, cpu, (char *)"s");
  uint64_t s = 0;
  if (flags >= 0 && sim_read_register(a->sim, cpu, flags, 0, &s) && (s >> 13 & 1)) sim_set_changed(a->sim, true);
}
bool np_used(const np_app *a) { return a && (a->used || (a->sim && sim_changed(a->sim))); }
bool np_blank(const np_app *a) {
  return a && a->sim && !np_used(a) && np_overlay_choice(a) == -1 && !sim_breakpoint_count(a->sim) && sim_breakpoints_enabled(a->sim);
}
void np_set_saved(np_app *a) {
  if (!np_used(a) || !a->sim) return;   /* one that is still starting runs on, too */
  free(a->saved_registers);
  a->saved_registers = NULL;
  a->used |= sim_changed(a->sim);
  sim_set_changed(a->sim, runs_on(a));
  switch (calcdef_get_platform(sim_get_calcdef(a->sim))) {
  case PLATFORM_CLASSIC: case PLATFORM_WOODSTOCK: case PLATFORM_HAWKEYE: case PLATFORM_TOPCAT: case PLATFORM_CLYDE: case PLATFORM_SPICE:
    /* The display is dark at moments while a program runs, and X is read from it. */
    if (!np_display_text(a)[strspn(np_display_text(a), " ")] && !np_power_is_off(a->sim)) sim_set_changed(a->sim, true);
    else a->saved_registers = np_register_fields(a);
    break;
  default: break;
  }
}
bool np_changed(const np_app *a) {
  if (!a || !a->sim) return false;
  if (sim_changed(a->sim) || !a->saved_registers) return sim_changed(a->sim);
  char *now = np_register_fields((np_app *)a);
  const bool changed = !now || strcmp(now, a->saved_registers);
  free(now);
  return changed;
}
void np_set_changed(np_app *a, bool changed) {
  if (!a || !a->sim) return;
  a->used |= sim_changed(a->sim);
  sim_set_changed(a->sim, changed);
}
bool np_reconfigure(np_app *a, bool (*load)(sim_t *, void *), void *ref) {
  if (!a || !load)
    return false;
  np_release(a);
  bool running = sim_running(a->sim);
  sim_stop(a->sim);
  segment_bitmap_t display[15];
  memcpy(display, a->display, sizeof display);
  sim_t *next = sim_init(a->ncd, update, a);
  crc_card_side_t *restored_card = NULL;
  if (!next || !np_firmware_compatible(a, next) || !hp25c_definition_matches(a, next) || !load(next, ref) ||
      !crc_claim_restored_card(next, &restored_card)) {
    if (next)
      sim_quit(next);
    memcpy(a->display, display, sizeof display);
    a->dirty = true;
    if (running)
      sim_start(a->sim);
    return false;
  }
  np_thermal_serial_close(a->thermal_serial_link);
  a->thermal_serial_link = NULL;
  np_infrared_udp_close(a->thermal_link);
  a->thermal_link = NULL;
  np_infrared_udp_close(a->infrared_link);
  a->infrared_link = NULL;
  np_hpil_serial_close(a->hpil_serial_link);
  a->hpil_serial_link = NULL;
  np_hpil_tcp_close(a->hpil_link);
  a->hpil_link = NULL;
  np_audio_silence();
  np_trace_dispose(a);
  sim_quit(a->sim);
  a->sim = next;
  if (!a->keyboard_only) np_lp_publish(next);
  np_stack_y_reset(a->stack_y);
  if (a->dm41) a->dm41->read = false;
  if(np_has_rollover(a)) np_release(a); /* restored physical owners cannot survive */
  /* A state saved with a key down (np_state_save_held): no one holds it here. np_release does it for the
     keyboards of direct_input; the others take one key at a time, and a release of a key that is up does nothing.
     Not on the HP-10: there it would drop a key code that waits to be read, and one that was read is used up. */
  if (!direct_input(a) && !np_is_hp75(a) &&
      calcdef_get_platform(sim_get_calcdef(next)) != PLATFORM_KISS)
    for (int i = 0; i < KML_MAX_BUTTON; i++)
      if (a->kml->button[i]) sim_key(next, a->kml->button[i]->user_keycode, false);
  a->card_chip = a->printer_chip = a->hpil_chip = a->infrared_chip = NULL;
  free(a->card);
  a->card_revision++;
  a->slot = (np_card_slot){0};
  a->shown = (np_card_slot){0};
  a->card = restored_card;
  a->card_busy = restored_card != NULL;
  /* The tape stays. The paper is the printer's, not the simulator's: it
     survives module changes, Open State and
     File/New, and only np_paper_clear empties it. The revision moves, so a
     view repaints what the new configuration's printer shows of it (the HP
     printer font is the printer's own choice). */
  a->paper_revision++;
  a->has_released = false;
  a->remainder = 0;
  np_peripherals_bind(a);
  a->paper_button_requested = false;
  if (has_paper_advance(a))   /* nor the paper button, saved inside its click: the ROM would feed on */
    sim_event(a->sim, a->printer_chip, event_printer_paper_advance_button, 0, 0, NULL);
  /* a new HP-75 (Factory Reset, a restored state): its Large Screen on the
     loop again, and given ASSIGN IO and DISPLAY IS unless it has them; a
     state saved at the clock prompt has it answered from the computer, as
     a cold start does (hp75_auto_clock checks the prompt is untouched) */
  np_hp75_screen_sync(a);
  if (np_is_hp75(a))
    capricorn_cold_start_arm(a->sim);
  if (running)
    sim_start(a->sim);
  a->dirty = true;
  np_set_changed(a, true);   /* a state, a configuration or another firmware */
  return true;
}
typedef struct {
  const kml_t *skin;
  const char *state_path;
} factory_reset;

static bool save_factory_state(sim_t *sim, void *ref) {
  const factory_reset *reset = ref;
  sim_reset(sim);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (reset->skin->kswitch[i])
      sim_set_switch(sim, i, reset->skin->kswitch[i]->default_position);
  if (!np_lp_present(sim)) np_power_switch_sync(sim);
  return np_state_save_sim(sim, reset->state_path);
}

bool np_factory_reset(np_app *a, const char *state_path) {
  if (!a || !a->sim || !a->kml || !state_path || !*state_path ||
      a->pressed != NP_NO_KEY || a->card_busy || a->slide.sw >= 0)
    return false;
  factory_reset reset = {a->kml, state_path};
  if (!np_reconfigure(a, save_factory_state, &reset))
    return false;
  np_overlay_modules_changed(a);
  xmlFreeNode(a->listing_notes);
  a->listing_notes = NULL;
  free(a->saved_registers);
  a->saved_registers = NULL;
  np_set_changed(a, false);   /* as new, and in state_path */
  return true;
}

typedef struct {
  const char *path, *original, *model;
  np_card_slot slot, shown;
  void *media;
  char *overlay_id, *overlay_text;
  unsigned dm41_views;
  xmlNode *notes;
} state_source;
static bool restore_xml(sim_t *sim, void *context) {
  state_source *source = context;
  free(source->overlay_id);
  free(source->overlay_text);
  xmlFreeNode(source->notes);
  source->notes = NULL;
  source->overlay_id = source->overlay_text = NULL;
  free(source->media);
  source->media = NULL;
  source->slot = source->shown = (np_card_slot){0};
  if (!source->path || !np_state_read_checked(sim, source->path, source->original,
                                              &source->overlay_id, &source->overlay_text, &source->dm41_views,
                                              source->model, &source->slot, &source->shown,
                                              &source->media, &source->notes))
    return false;
  capricorn_reg_t *r = capricorn_reg(sim);
  if (r && r->rom_error[0]) {
    np_state_notice_set(r->rom_error);
    return false;
  }
  return true;
}
/* The state's own firmware runs it (15C original, CE or Max; 16C or Extended),
   so a state saved on 15c-192 loads into Max whichever 15C firmware is open.
   The open firmware comes back if the state does not load. */
bool np_state_restore(np_app *a, const char *path) {
  return np_state_restore_copy(a, path, path);
}
bool np_state_restore_copy(np_app *a, const char *path, const char *original) {
  if (!a) return false;
  state_source source = {.path = path, .original = original, .model = a->kml->model};
  np_state_notice_set(NULL);
  char other[sizeof a->ncd], old[sizeof a->ncd];
  int requested = np_firmware_of_state(a, path, other, sizeof other);
  if (requested < 0) return false;
  bool change_firmware = requested > 0;
  if (change_firmware) {
    strcpy(old, a->ncd);
    strcpy(a->ncd, other);
  }
  bool ok = np_reconfigure(a, restore_xml, &source);
  if (ok) {
    /* The HP-75 does not always request the destination's status after a
       drive-to-drive copy. Tell the user when a restored write was blocked.
       A busy calculator alone need not be writing to either drive. */
    const capricorn_reg_t *r = capricorn_reg(a->sim);
    if (r && (hp75_ilper_write_interrupted(&r->disc[0], &r->disc[1]) ||
              hp75_ilper_write_interrupted(&r->disc[1], &r->disc[0]))) {
      /* Version 1.0 saved neither the medium nor the idle and read flags.
         Even a directory listing can leave the drive reporting its position. */
      const bool unknown = (r->disc[0].lost && !r->disc[0].medium) || (r->disc[1].lost && !r->disc[1].medium);
      np_state_notice_set(unknown ? "If you were copying a file to the disc, copy it again." :
                                    "A copy to the disc was interrupted. Copy the file again.");
    }
    np_clocks_activated(a);   /* The clock from the computer, when that is on */
    a->slot = source.slot;
    a->shown = source.shown;
    if (a->card_busy && !a->slot.side) {
      /* Pre-slot states can still carry a transaction inside the CRC. */
      crc_card_side_t *side=a->card;
      unsigned type=side->word[0]>>24;
      a->slot.side=(type==2 || type==4) ? 2 : 1;
      a->slot.clipped=side->write_protect ? 1u<<(a->slot.side-1) : 0;
    }
    if (source.media && !a->card_busy) {
      a->card = source.media;
      source.media = NULL;
    }
    np_overlay_restore(a, source.overlay_id, source.overlay_text);
    a->dm41_views = source.dm41_views;
    if (a->dm41)
      np_dm41_set_views(a->dm41, a->dm41_views);
    xmlFreeNode(a->listing_notes);
    a->listing_notes = source.notes;
    source.notes = NULL;
  } else if (change_firmware) {
    if (!*np_state_notice()) {
      char message[384];
      snprintf(message, sizeof message, "Could not restore the state with %s.ncd. Check the firmware and state files.",
               np_firmware_current(a));
      np_state_notice_set(message);
    }
    strcpy(a->ncd, old);
  }
  free(source.media);
  free(source.overlay_id);
  free(source.overlay_text);
  xmlFreeNode(source.notes);
  return ok;
}
typedef struct {
  unsigned count;
  const char *path[4];
  int port[4];
} remaining_modules;
static bool install_remaining(sim_t *sim,void *ref) {
  remaining_modules *plan=ref;
  for(unsigned i=0;i<plan->count;i++)
    if(!sim_install_module(sim,(char *)plan->path[i],plan->port[i],false))return false;
  sim_reset(sim);
  return true;
}
/* 0.16: module changes keep Continuous Memory as the hardware does
   (hp41_power.h); only New (np_hp41_new) still starts from a cleared memory. */
static bool rebuild_kept(np_app *a, const remaining_modules *plan) {
  if (!np_hp41_rebuild_powered_off(a, plan->path, plan->port, plan->count))
    return false;
  np_overlay_modules_changed(a);
  return true;
}
bool np_module_remove(np_app *a, int port) {
  if (!a || port<1 || port>4)return false;
  plugin_module_t *target=plugin_module_get_by_port(a->sim,port);
  if(!target)return false;
  bool replan=plugin_module_get_hardware(target)==HARDWARE_WWRAMBOX;
  remaining_modules plan={0};
  for(plugin_module_t *m=sim_get_next_module(a->sim,NULL);m;m=sim_get_next_module(a->sim,m)) {
    if(m==target)continue;
    if(plan.count==3)return false;
    plan.path[plan.count]=plugin_module_get_path(m);
    plan.port[plan.count++]=plugin_module_get_port(m);
  }
  /* Original slots first. Each failed candidate is fully discarded, including
     any RAM installed before a later module failed. Borrowed paths remain
     owned by the old simulator until the first successful replacement. */
  if(rebuild_kept(a,&plan))return true;
  if(!replan)return false;
  int original[3];memcpy(original,plan.port,sizeof original);
  unsigned combinations=1u<<(2*plan.count);
  for(unsigned code=0;code<combinations;code++) {
    bool used[5]={false},valid=true,same=true;
    for(unsigned i=0;i<plan.count;i++) {
      plan.port[i]=1+((code>>(2*i))&3);
      if(used[plan.port[i]])valid=false;
      used[plan.port[i]]=true;same &= plan.port[i]==original[i];
    }
    if(valid && !same && rebuild_kept(a,&plan))return true;
  }
  return false;
}
/* Current module configuration as a rebuild plan, in port order. */
static bool current_plan(np_app *a, remaining_modules *plan) {
  memset(plan, 0, sizeof *plan);
  for (int port = 1; port <= 4; port++) {
    plugin_module_t *m = plugin_module_get_by_port(a->sim, port);
    if (!m) continue;
    plan->path[plan->count] = plugin_module_get_path(m);
    plan->port[plan->count++] = port;
  }
  /* Modules without a port (pure extended memory) are not reorderable. */
  unsigned all = 0;
  for (plugin_module_t *m = sim_get_next_module(a->sim, NULL); m; m = sim_get_next_module(a->sim, m))
    all++;
  return all == plan->count;
}

bool np_module_move(np_app *a, int port, int delta) {
  if (!a || !a->sim || port < 1 || port > 4 || (delta != -1 && delta != 1) ||
      calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return false;
  int target = port + delta;
  if (target < 1 || target > 4 || !plugin_module_get_by_port(a->sim, port))
    return false;
  remaining_modules plan;
  if (!current_plan(a, &plan)) return false;
  /* Swap with the neighbouring port, whether it is occupied or empty. Each
     module keeps physical-port placement in its new port, so a module moved
     up sits lower in memory (V41: "Moving a module up or down will position it
     higher or lower in memory"). Fixed-address modules cannot change port;
     the rebuild then fails and the configuration is unchanged. */
  for (unsigned i = 0; i < plan.count; i++)
    if (plan.port[i] == port) plan.port[i] = target;
    else if (plan.port[i] == target) plan.port[i] = port;
  /* Install in ascending port order so placement is deterministic. */
  for (unsigned i = 1; i < plan.count; i++)
    for (unsigned j = i; j > 0 && plan.port[j - 1] > plan.port[j]; j--) {
      int tp = plan.port[j]; plan.port[j] = plan.port[j - 1]; plan.port[j - 1] = tp;
      const char *pp = plan.path[j]; plan.path[j] = plan.path[j - 1]; plan.path[j - 1] = pp;
    }
  return rebuild_kept(a, &plan);
}

/* Port-addressed install and move, after the shared port rules. */
static bool plan_sorted(remaining_modules *plan) {
  for (unsigned i = 1; i < plan->count; i++)
    for (unsigned j = i; j > 0 && plan->port[j - 1] > plan->port[j]; j--) {
      int tp = plan->port[j]; plan->port[j] = plan->port[j - 1]; plan->port[j - 1] = tp;
      const char *pp = plan->path[j]; plan->path[j] = plan->path[j - 1]; plan->path[j - 1] = pp;
    }
  return true;
}
static bool ports_fail(char *why, size_t size, const char *text) {
  if (why && size) snprintf(why, size, "%s", text);
  return false;
}
static bool module_install(np_app *a, const char *path, int port, char *why, size_t size, bool startup) {
  if (!a || !a->sim || !a->kml || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return ports_fail(why, size, "Modules plug into an HP-41.");
  if (port < 1 || port > 4) return ports_fail(why, size, "Choose a port from 1 to 4.");
  np_port_module candidate, ports[4];
  if (!np_port_module_read(path, &candidate))
    return ports_fail(why, size, "This file is not an HP-41 module (MOD1 or MOD2).");
  np_ports_current(a, ports);
  if (!np_port_accepts(np_hp41_model_of(a->kml->model), ports, port, &candidate, why, size)) return false;
  plugin_module_t *existing = plugin_module_get_by_port(a->sim, port);
  remaining_modules plan;
  if (startup || !current_plan(a, &plan)) {
    if (existing) return ports_fail(why, size, "This configuration cannot be rebuilt. Nothing changed.");
    /* An import can have memory without a port. A startup file must not
       power-cycle the saved calculator. In both cases plug in place. */
    np_release(a);
    bool running = sim_running(a->sim);
    sim_stop(a->sim);
    plugin_module_t *m = sim_install_module(a->sim, (char *)path, port, false);
    if (m) {
      np_peripherals_bind(a);
      np_overlay_modules_changed(a);
    }
    if (running) sim_start(a->sim);
    return m ? true : ports_fail(why, size, "The calculator refused this module (its pages may clash with a module already plugged in). Nothing changed.");
  }
  if (existing) {
    for (unsigned i = 0; i < plan.count; i++)
      if (plan.port[i] == port) plan.path[i] = path;
  } else {
    if (plan.count == 4) return ports_fail(why, size, "All four ports are in use.");
    plan.path[plan.count] = path; plan.port[plan.count++] = port;
  }
  plan_sorted(&plan);
  if (rebuild_kept(a, &plan)) return true;
  /* A module with a fixed page inside the calculator (Forth-41: 04, and 05
     or on the HP-41CX its documented 07) names the page in use instead of
     blaming a module already plugged in. */
  if (!existing && np_port_module_fixed_page_in_use(a, path, why, size)) return false;
  return ports_fail(why, size, existing ? "The calculator refused this module in that port. Nothing changed."
                                        : "The calculator refused this module (its pages may clash with a module already plugged in). Nothing changed.");
}
bool np_module_install(np_app *a, const char *path, int port, char *why, size_t size) {
  return module_install(a, path, port, why, size, false);
}
bool np_module_install_startup(np_app *a, const char *path, int port, char *why, size_t size) {
  return module_install(a, path, port, why, size, true);
}
bool np_module_move_to(np_app *a, int from, int to, char *why, size_t size) {
  if (!a || !a->sim || !a->kml || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return ports_fail(why, size, "Modules plug into an HP-41.");
  if (from < 1 || from > 4 || to < 1 || to > 4 || from == to || !plugin_module_get_by_port(a->sim, from))
    return ports_fail(why, size, "Choose an occupied port and a different port to move it to.");
  np_port_module ports[4], moved;
  np_ports_current(a, ports);
  moved = ports[to - 1]; ports[to - 1] = ports[from - 1]; ports[from - 1] = moved;
  if (!np_ports_valid(np_hp41_model_of(a->kml->model), ports, why, size)) return false;
  remaining_modules plan;
  if (!current_plan(a, &plan)) return ports_fail(why, size, "This configuration cannot be rebuilt. Nothing changed.");
  for (unsigned i = 0; i < plan.count; i++)
    if (plan.port[i] == from) plan.port[i] = to;
    else if (plan.port[i] == to) plan.port[i] = from;
  plan_sorted(&plan);
  return rebuild_kept(a, &plan)
    ? true : ports_fail(why, size, "This module's fixed pages do not allow that port. Nothing changed.");
}

bool np_hp41_new(np_app *a, bool remove_modules) {
  if (!a || !a->sim || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return false;
  remaining_modules plan = {0};
  if (!remove_modules && !current_plan(a, &plan)) return false;
  if (!np_reconfigure(a, install_remaining, &plan))
    return false;
  np_overlay_modules_changed(a);
  return true;
}

/* Physical input (doc/native/keyboard-mapping.md).  Every model tracks which
   physical source (keyboard key, pointer, latch) holds which calculator key.
   The HP-41 feeds them to its V41 scanner; the Classics feed every key to
   the CPU as it goes down (the keyboard's own diode-OR forms the address,
   classic_input below); the other models receive one key at a time.
   Of the calculator's keys only those of a real chord are down together
   (keys_chord); any other press ends the key before it (end_others). */
#define NP_LATCH_BASE (-1000000)
static bool is_latch(int source) {
  return source >= NP_LATCH_BASE - 1000 && source <= NP_LATCH_BASE + 1000;
}
static bool voyager_input(np_app *a) {
  return calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER;
}
static bool direct_input(np_app *a) {
  /* Classic diode-OR chords and the HP-41 scanner need physical key
     edges. Voyager ON must also reach the Nut while another key is held.
     Panamatik's board scans its key matrix itself, and its HP-67E takes the
     f key held with a top-row key for A to E (LP manual p. 57). */
  platform_t platform = calcdef_get_platform(sim_get_calcdef(a->sim));
  return platform == PLATFORM_CLASSIC || platform == PLATFORM_CLASSIC_PR ||
         platform == PLATFORM_COCONUT || platform == PLATFORM_VOYAGER || np_lp_present(a->sim);
}
bool np_has_rollover(np_app *a) {
  return a && a->sim;
}
static bool hp75_shift(int key) {
  return key == HP75_KEY_SHIFT || key == HP75_KEY_SHIFT_R || key == HP75_KEY_CTL;
}
/* SHIFT and CTL are no keys of the HP-75's queue: they stay down beside the one key it takes. */
static bool modifier_key(np_app *a, int key) { return np_is_hp75(a) && hp75_shift(key); }
static void hp75_held_sync(np_app *a);
static bool input_held(np_app *a, int key) {
  for(unsigned i=0;i<a->held_input_count;++i) if(a->held_input[i].key==key) return true;
  return false;
}
static bool source_held(np_app *a, int source) {
  for(unsigned i=0;i<a->held_input_count;++i) if(a->held_input[i].source==source) return true;
  return false;
}
static unsigned minimum_key_cycles(np_app *a) {
  double rate =
      calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
      get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  unsigned cycles = (unsigned)(rate * 0.05) + 1;
  return cycles < 1000 ? 1000 : cycles;
}
static void advance(np_app *a, unsigned cycles);
static void clocks_real_time(np_app *a, bool on);
/* Cycles for a key's shortest hold or gap, run at once: no time passes for
   the user, so the calculator's clock does not count them. */
static void advance_for_key(np_app *a, unsigned cycles) {
  bool real_time = a->clocks_real_time;
  clocks_real_time(a, true);
  advance(a, cycles);
  clocks_real_time(a, real_time);
}
void np_input_time(np_app *a, double seconds) {
  if (a) a->input_time = isfinite(seconds) && seconds > 0 ? seconds : 0;
}
/* The HP-75C's next key takes the time of the press (np_input_time); `repeat`
   is the host key it repeats, or 0. */
static void hp75_key_time(np_app *a, int repeat) {
  capricorn_key_time(a->sim, a->input_time, a->speed_ratio, repeat);
  a->input_time = 0;
}
static void key_start(np_app *a, int key) {
  if (a->has_released) {
    uint64_t now = sim_get_cycle_count(a->sim);
    uint64_t elapsed = now >= a->key_released ? now - a->key_released : 0;
    unsigned minimum = minimum_key_cycles(a);
    if (elapsed < minimum)
      advance_for_key(a, minimum - (unsigned)elapsed);
  }
  a->pressed = key;
  a->key_started = sim_get_cycle_count(a->sim);
  a->dirty = true;
  if (np_is_hp75(a)) hp75_key_time(a, 0);
  sim_key(a->sim, key, true);
}
static void key_end(np_app *a) {
  if (a->pressed == NP_NO_KEY) return;
  uint64_t now = sim_get_cycle_count(a->sim);
  uint64_t elapsed = now >= a->key_started ? now - a->key_started : 0;
  unsigned minimum = minimum_key_cycles(a);
  if (elapsed < minimum)
    advance_for_key(a, minimum - (unsigned)elapsed);
  sim_key(a->sim, a->pressed, false);
  a->key_released = sim_get_cycle_count(a->sim);
  a->key_released_at = a->input_clock;
  a->has_released = true;
  a->pressed = NP_NO_KEY;
  a->dirty = true;
}
/* Two-key rollover for keyboards that receive one key at a time. */
static void rollover_settle(np_app *a) {
  if (np_is_hp75(a)) hp75_held_sync(a);
  int key = NP_NO_KEY;
  for (unsigned i = 0; i < a->held_input_count; ++i) {
    if (modifier_key(a, a->held_input[i].key)) continue;
    if (key != NP_NO_KEY && a->held_input[i].key != key) return; /* two or more keys still down */
    key = a->held_input[i].key;
  }
  if (key == NP_NO_KEY) { key_end(a); return; }
  if (key == a->pressed) return;
  if (a->pressed == NP_NO_KEY) { key_start(a, key); return; }
  sim_key(a->sim, a->pressed, false);
  a->pressed = key;
  a->key_started = sim_get_cycle_count(a->sim);
  sim_key(a->sim, key, true);
  a->dirty = true;
}
static void drop_source(np_app *a, int source) {
  bool direct = direct_input(a);
  for(unsigned i=0;i<a->held_input_count;) {
    if(a->held_input[i].source!=source) { ++i; continue; }
    int key=a->held_input[i].key;
    uint64_t since=a->held_input[i].since;
    memmove(&a->held_input[i],&a->held_input[i+1],
            (--a->held_input_count-i)*sizeof a->held_input[0]);
    if(direct && !input_held(a,key)) {
      /* A key must stay down as long as on the key_end path: a tap
         shorter than the scan, a click with no delay, was lost (Classic since
         the matrix model; the HP-41 depending on the scan's phase). */
      {
        uint64_t now=sim_get_cycle_count(a->sim), elapsed=now>=since?now-since:0;
        unsigned minimum=minimum_key_cycles(a);
        if(elapsed<minimum) {   /* as advance_for_key, but never waiting for an HP-IL peer */
          bool real_time=a->clocks_real_time;
          clocks_real_time(a,true);
          sim_advance(a->sim,minimum-(unsigned)elapsed);
          clocks_real_time(a,real_time);
        }
      }
      sim_key(a->sim,key,false);
      a->key_released=sim_get_cycle_count(a->sim);a->key_released_at=a->input_clock;a->has_released=true;
    }
  }
  if (direct) a->pressed=a->held_input_count?a->held_input[0].key:NP_NO_KEY;
  else rollover_settle(a);
  a->dirty=true;
}
/* Every key typed on the computer reaches the calculator once, in the order of
   the presses, however the keys overlap and whichever is let go first:
   - A press ends the key held before it: that key goes up in the calculator,
     after its shortest hold, and the new one goes down after the usual gap.
     Its source is remembered (ended_input) until the user lets go, so that
     neither the system's key repeat nor the release does anything more. The
     last key pressed is the one held.
   - Two keys are down together only where the calculator has a use for it:
     the chords named in keys_chord, and latched keys. Their second key waits
     0.15 s, to tell the chord from quick typing (chord_waits_for), but not
     beside the HP-75's SHIFT and CTL, which mean the same either way.
   - A key needs time up between presses, as it needs time down. On the
     direct-input platforms a press right after a release (the next event of
     the same frame) came before the scanner saw the key up, and was lost
     (rollover_gap). key_start keeps the gap on the others.
   The gap is timed in the seconds the frontend has passed to np_tick, not in
   cycles: a sleeping HP-41 counts none between keys, and a gap made of
   cycles put the Time module's clock ahead of the computer's
   (hp41-host-clock). Its cycles are run only when the user's own gap
   (input_clock) was shorter than the minimum hold, as the calculator had it:
   at a quarter of the speed it sees a quarter of the gap (the clocks keep
   real time there). */
static void rollover_gap(np_app *a) {
  double speed = a->speed_ratio > 0 && a->speed_ratio < 1 ? a->speed_ratio : 1;
  if (!a->has_released || (a->input_clock - a->key_released_at) * speed >= 0.05) return;
  uint64_t now=sim_get_cycle_count(a->sim), elapsed=now>=a->key_released?now-a->key_released:0;
  unsigned minimum=minimum_key_cycles(a);
  if (elapsed<minimum) advance_for_key(a,minimum-(unsigned)elapsed);
}
static bool ended_source(np_app *a, int source) {
  for (unsigned i = 0; i < a->ended_input_count; i++)
    if (a->ended_input[i] == source) return true;
  return false;
}
static void forget_ended(np_app *a, int source) {
  for (unsigned i = 0; i < a->ended_input_count;)
    if (a->ended_input[i] == source) a->ended_input[i] = a->ended_input[--a->ended_input_count];
    else ++i;
}
/* The ON key of the HP-41 and the Voyagers: hardware code 0x18 of the Nut's keyboard. */
static bool on_key(np_app *a, int key) {
  calcdef_t *calcdef = sim_get_calcdef(a->sim);
  platform_t platform = calcdef_get_platform(calcdef);
  hw_keycode_t code;
  chip_t *chip, *extra_chip;
  int line, extra_line;
  return (platform == PLATFORM_COCONUT || platform == PLATFORM_VOYAGER) &&
         calcdef_get_key(calcdef, key, &code, &chip, &line, &extra_chip, &extra_line) && code == 0x18;
}
/* The chords: the keys a calculator reads while another one is held. Every other pair is fast typing.
     HP-41, Voyagers   ON with any key, either one first: the self-tests, clearing the memory, the decimal
                       point, the modules' own start-up keys.
     HP-75C            SHIFT and CTL with any key, and with every key typed while they are down.
     HP-67E (Panamatik's board)   f held with a top-row key: A to E (LP manual p. 57).
     HP-45             CHS with two keys, the stopwatch: hp45_stopwatch_key below. */
static bool keys_chord(np_app *a, int held, int key) {
  if (np_is_hp75(a)) return hp75_shift(held) || hp75_shift(key);
  if (np_lp_present(a->sim))
    return held == 21 && key >= 11 && key <= 15 && !strcmp(np_lp_active_model(a->sim), "67");
  return on_key(a, held) || on_key(a, key);
}
static void release_latches(np_app *a) {
  for (unsigned i = 0; i < a->held_input_count;)
    if (is_latch(a->held_input[i].source)) drop_source(a, a->held_input[i].source), i = 0;
    else ++i;
}
static void hold_now(np_app *a, int source, int key);
/* The user's key stays down, the calculator's goes up. */
static void end_source(np_app *a, int source) {
  release_latches(a);   /* as when the user lets go of it */
  drop_source(a, source);
  if (a->ended_input_count == sizeof a->ended_input / sizeof a->ended_input[0]) forget_ended(a, a->ended_input[0]);
  a->ended_input[a->ended_input_count++] = source;
}
/* End the keys held before a press of `key` from `source`, but for its chords. */
static void end_others(np_app *a, int source, int key) {
  if (is_latch(source)) return;
  bool ended = false;
  for (unsigned i = 0; i < a->held_input_count;) {
    int other = a->held_input[i].source, held = a->held_input[i].key;
    if (other == source || is_latch(other) || held == key || keys_chord(a, held, key)) { ++i; continue; }
    end_source(a, other);
    ended = true;
    i = 0;
  }
  if (ended) rollover_gap(a);
}
/* The HP-45's stopwatch needs CHS and a pair of digits on the matrix before its
   ROM samples the first press. A digit of a pair typed right after CHS waits here
   for the other one; if none comes it is a press like any other. */
static int hp45_stopwatch_key(np_app *a, int key) {   /* the pair's other digit, or 0 */
  static const int pairs[][2] = {{52, 53}, {62, 63}, {72, 73}};
  if (strcmp(a->kml->model, "45") || a->held_input_count != 1 || a->held_input[0].key != 42) return 0;
  for (unsigned i = 0; i < 3; i++)
    if (key == pairs[i][0] || key == pairs[i][1]) return pairs[i][0] + pairs[i][1] - key;
  return 0;
}
static void stopwatch_settle(np_app *a) {
  if (!a->stopwatch_waits) return;
  a->stopwatch_waits = false;
  end_others(a, a->stopwatch_source, a->stopwatch_key);
  hold_now(a, a->stopwatch_source, a->stopwatch_key);
}
/* The keys of a chord may also be typed one right after the other, and ON with - or the back arrow clears the
   memory. So they are not a chord at once. The second press waits while the first is down:
     - the first lets go first: two presses, one after the other;
     - the second lets go first, or both are still down 0.15 s after the first went down: a chord;
     - a third key comes: typing, one press after the other.
   Timed as np_tick's seconds, each tick 0.05 s at most (rollover_clock): keys typed during a long frame are
   delivered together after it, so its length says nothing of how long the first was held. */
static int chord_waits_for(np_app *a, int source, int key) {   /* the source to wait for, or 0 */
  if (is_latch(source) || np_is_hp75(a)) return 0;   /* the HP-75's SHIFT and CTL only change the keys after them */
  int waits = 0; double latest = 0;
  for (unsigned i = 0; i < a->held_input_count; i++) {
    int other = a->held_input[i].source, held = a->held_input[i].key;
    if (other == source || is_latch(other) || held == key || !keys_chord(a, held, key)) continue;
    double at = a->held_input[i].at;
    if (a->rollover_clock - at < 0.15 && (!waits || at >= latest)) { waits = other; latest = at; }
  }
  return waits;
}
static void chord_now(np_app *a) {   /* the waiting key goes down beside the first */
  if (!a->chord_waits) return;
  a->chord_waits = 0;
  end_others(a, a->chord_source, a->chord_key);
  hold_now(a, a->chord_source, a->chord_key);
}
static void chord_typed(np_app *a) {   /* the first has let go, or is ended here */
  if (!a->chord_waits) return;
  int first = a->chord_waits;
  a->chord_waits = 0;
  if (source_held(a, first)) end_source(a, first);
  end_others(a, a->chord_source, a->chord_key);
  rollover_gap(a);
  hold_now(a, a->chord_source, a->chord_key);
}
static void chord_tick(np_app *a) {
  if (!a->chord_waits) return;
  for (unsigned i = 0; i < a->held_input_count; i++)
    if (a->held_input[i].source == a->chord_waits && a->rollover_clock - a->held_input[i].at < 0.15) return;
  chord_now(a);
}
/* A long press of the HP-75's SHIFT or CTL without another key: down for the next key, after the pointer lifts. */
static bool keeps_latch(np_app *a, int source) {
  for (unsigned i = 0; i < a->held_input_count; i++) {
    if (a->held_input[i].source != source || a->held_input[i].keeps != 1) continue;
    a->held_input[i].keeps = 0;
    int latch = NP_LATCH_BASE + a->held_input[i].key;
    if (source_held(a, latch)) drop_source(a, source);   /* latched before */
    else a->held_input[i].source = latch;
    a->dirty = true;
    return true;
  }
  return false;
}
/* Releasing a key a source holds lets latched keys go first. */
static void release_source(np_app *a, int source) {
  stopwatch_settle(a);
  if (a->chord_waits && a->chord_source == source) chord_now(a);
  if (a->debug_key_held && a->debug_key_source==source) a->debug_key_held=false;
  if (a->dm41_key && a->dm41_key_source==source) { a->dm41_key=false; a->dirty=true; }
  forget_ended(a, source);
  if (keeps_latch(a, source)) return;
  if (!is_latch(source) && source_held(a, source)) release_latches(a);
  drop_source(a, source);
  if (a->chord_waits && a->chord_waits == source) chord_typed(a);
}

static void hold_source(np_app *a, int source, int key) {
  if (a->debug_key_held && a->debug_key_source==source) return;
  if (a->dm41 && key == NP_DM41_KEY_DISP) {   /* the app's own key: the calculator has none */
    if (!a->dm41_key) np_dm41_next_view(a);
    a->dm41_key = true;
    a->dm41_key_source = source;
    a->dirty = true;
    return;
  }
  if (np_program_debug_key(a,key)) {
    a->debug_key_held=true;
    a->debug_key_source=source;
    return;
  }
  for(unsigned i=0;i<a->held_input_count;++i)
    if(a->held_input[i].source==source && a->held_input[i].key==key) return;
  int other = is_latch(source) ? 0 : hp45_stopwatch_key(a, key);
  if (a->stopwatch_waits && other == a->stopwatch_key) {
    a->stopwatch_waits = false;
    hold_now(a, a->stopwatch_source, other);
    hold_now(a, source, key);
    return;
  }
  stopwatch_settle(a);
  if (other && a->held_input_count == 1 && a->held_input[0].key == 42 && a->input_clock == a->stopwatch_since) {
    a->stopwatch_waits = true;
    a->stopwatch_source = source;
    a->stopwatch_key = key;
    return;
  }
  chord_typed(a);
  int waits = chord_waits_for(a, source, key);
  if (waits) {
    a->chord_waits = waits;
    a->chord_source = source;
    a->chord_key = key;
    return;
  }
  end_others(a, source, key);
  hold_now(a, source, key);
}
static void hold_now(np_app *a, int source, int key) {
  if(a->held_input_count>=128) return;
  bool held=input_held(a,key), first=true, modifier=modifier_key(a,key);
  for (unsigned i = 0; i < a->held_input_count; i++) {
    first &= modifier_key(a, a->held_input[i].key);
    if (!modifier && modifier_key(a, a->held_input[i].key)) a->held_input[i].keeps = 2;
  }
  /* the gap after a release first, so `since` is the press itself */
  if (first && !modifier && (direct_input(a) || a->pressed == NP_NO_KEY)) rollover_gap(a);
  a->held_input[a->held_input_count].source=source;
  a->held_input[a->held_input_count].since=sim_get_cycle_count(a->sim);
  a->held_input[a->held_input_count].at=a->rollover_clock;
  a->held_input[a->held_input_count].keeps=0;
  if (key == 42) a->stopwatch_since = a->input_clock;
  a->held_input[a->held_input_count++].key=key;
  if (direct_input(a)) {
    if(!held) sim_key(a->sim,key,true);
    a->pressed=a->held_input[0].key;
  } else if (modifier) {
    if (!held) sim_key(a->sim, key, true);
    hp75_held_sync(a);
  } else if (first && a->pressed == NP_NO_KEY) {
    key_start(a, key);
  }
  a->dirty=true;
}
/* A paper advance click holds the PICK chip's flag this many machine cycles.
   Every Topcat ROM's idle loop takes it within 150 cycles (the HP-95C's
   missed one of 100), and none takes it a second time in under 650 (the
   HP-97's is back in its loop at 700, while the carriage is still homing);
   400 lies between. */
#define PAPER_CLICK_CYCLES 400

/* The Topcat paper advance is wired to the PICK chip, whose ROM takes the
   flag once per idle-loop pass. The emulated printer answers within a few
   hundred machine cycles, far faster than the mechanism the face animates,
   so the host paces the button: a pointer's press is one click of
   PAPER_CLICK_CYCLES, whatever the emulation speed or the press's length,
   and a held control clicks again one carriage cycle after
   the line it fed has arrived (np_paper_line_arrived starts the count,
   np_tick ends it), as that line finishes playing. One line per click and
   one on its way at a time, about two lines a second while held, and none
   once the pointer leaves. */
static void paper_button_click(np_app *a) {
  a->paper_button_requested = true;
  a->paper_button_started = sim_get_cycle_count(a->sim);
  a->paper_button_wait = HUGE_VAL;  /* until the ROM answers with a line */
  sim_event(a->sim, a->printer_chip, event_printer_paper_advance_button, 1, 0, NULL);
}

/* The click's flag goes back down. The ROM finishes the line it has begun. */
static void paper_button_unclick(np_app *a) {
  if (!a->paper_button_requested) return;
  a->paper_button_requested = false;
  sim_event(a->sim, a->printer_chip, event_printer_paper_advance_button, 0, 0, NULL);
}

static void paper_button_release_if_idle(np_app *a) {
  if (np_paper_button_held(a)) return;
  if (a->kml->paper_button_slot) a->dirty = true;
  uint64_t elapsed = sim_get_cycle_count(a->sim) - a->paper_button_started;
  if (elapsed < PAPER_CLICK_CYCLES)
    advance(a, PAPER_CLICK_CYCLES - (unsigned)elapsed);
  paper_button_unclick(a);
}

static void paper_button_press(np_app *a) {
  if (np_paper_button_held(a)) return;
  if (a->kml->paper_button_slot) a->dirty = true;
  paper_button_click(a);
}

static bool has_paper_advance(const np_app *a) {
  return a->printer_chip && calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_TOPCAT;
}

/* Let go of every key, latch and the paper button: what np_release does,
   without ending a power switch's slide. */
static void release_inputs(np_app *a) {
  if (np_paper_button_held(a)) {
    a->paper_button_pointers = 0;
    a->paper_button_key_held = false;
    paper_button_release_if_idle(a);
  }
  if (a->hp75_typed_count) {
    a->hp75_typed_count = 0;
    a->dirty = true;
  }
  if (np_is_hp75(a)) {
    capricorn_hold(a->sim, false, false);
    /* SHIFT or CTL held on the face with no key typed yet: not kept for the next key, as a tapped one is */
    for (unsigned i = 0; i < a->held_input_count; i++)
      if (hp75_shift(a->held_input[i].key) && capricorn_modifier_down(a->sim, a->held_input[i].key))
        sim_key(a->sim, a->held_input[i].key, true);
  }
  a->debug_key_held=false;
  if (a->dm41_key) { a->dm41_key=false; a->dirty=true; }
  a->stopwatch_waits=false;
  a->chord_waits=0;
  a->ended_input_count=0;
  if(direct_input(a)) {
    /* Also release keys restored from snapshots without a live host owner. */
    /* On Voyager, cancel the chord atomically to avoid turning a focus loss
       into a power-on command. Other scanners may use a different chip. */
    if (!voyager_input(a))
      for(unsigned i=0;i<a->held_input_count;i++) {
        int key=a->held_input[i].key;
        bool again=false;
        for(unsigned j=0;j<i;j++) if(a->held_input[j].key==key) again=true;
        if(!again) sim_key(a->sim,key,false);
      }
    sim_event(a->sim,sim_get_next_chip(a->sim,NULL),event_key,-1,0,NULL);
    a->held_input_count=0; a->pressed=NP_NO_KEY; a->dirty=true; return;
  }
  a->held_input_count = 0;
  key_end(a);
}

/* The power switch's OFF position stops everything the host has in motion,
   on every calculator: keys, latches and the paper button are released, a
   paper advance click ends, and the printer's queued lines settle at once
   with its carriage at rest. The tape keeps the lines already printed. */
static void power_off(np_app *a) {
  release_inputs(a);
  np_paper_motion_reset(a);
  a->dirty = true;
}

void np_release(np_app *a) {
  if (!a || !a->sim) return;
  release_inputs(a);
  a->slide.sw = -1;
}
static void hp75_claims_release(np_app *a);
void np_close(np_app *a) {
  if (!a)
    return;
  np_card_band_cache_free(a);
  np_firmware_free(a);
  free(a->saved_registers);
  xmlFreeNode(a->listing_notes);
  np_trace_dispose(a);
  np_thermal_serial_close(a->thermal_serial_link);
  a->thermal_serial_link = NULL;
  np_infrared_udp_close(a->thermal_link);
  a->thermal_link = NULL;
  np_infrared_udp_close(a->infrared_link);
  a->infrared_link = NULL;
  np_hpil_serial_close(a->hpil_serial_link);
  a->hpil_serial_link = NULL;
  np_hpil_tcp_close(a->hpil_link);
  if (a->sim) {
    np_release(a);
    sim_quit(a->sim);
  }
  hp75_claims_release(a); /* after the devices' files are closed */
  np_face_kept_drop(a);            /* stops a paint ahead before its face is freed */
  if (a->kml)
    free_kml(a->kml);
  np_face_free(a->face);
  np_face_free(a->face_alt);
  np_face_free(a->guise_face[0]);
  np_face_free(a->guise_face[1]);
  free(a->guise_root);
  np_overlay_free(a->overlay);
  np_paper_art_free(&a->printer);
  free(a->paper);
  free(a->card);
  free(a->base);
  free(a->pixels);
  for (int i = 0; i < KML_MAX_BUTTON; i++)
    free(a->key_press_images[i]);
  np_face_key_art_free(a->key_art);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    for (int j = 0; j < KML_MAX_SWITCH_POSITION; j++)
      free(a->switch_images[i][j]);
  free(a->segment_masks);
  np_segment_coverage_free(a->segment_coverage);
  free(a->segments);
  free(a->ann);
  np_stack_y_free(a->stack_y);
  np_dm41_free(a->dm41);
  free(a);
  atomic_fetch_sub(&open_apps, 1);
}
bool np_beep_supported(np_app *a) {
  return a && a->sim &&
         (calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT ||
          np_is_hp75(a) || np_lp_present(a->sim));
}
const char *np_active_model(const np_app *a) {
  if (!a || !a->kml || !a->kml->model)
    return "";
  return np_lp_present(a->sim) ? np_lp_active_model(a->sim) : a->kml->model;
}

unsigned np_capabilities(np_app *a) {
  if (!a || !a->sim) return 0;
  unsigned caps = 0;
  if (calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT)
    caps |= NP_CAP_HP41;
  if (a->card_chip || (a->kml && a->kml->model && !strcmp(a->kml->model,"65")))
    caps |= NP_CAP_CARD;
  if (a->printer_chip) caps |= NP_CAP_PRINTER;
  if (np_paper_font_applies(a)) caps |= NP_CAP_PAPER_TEXT;
  if (np_paper_font_optional(a)) caps |= NP_CAP_PAPER_FONT_OPTIONAL;
  if (a->hpil_chip) caps |= NP_CAP_HPIL;
  if (a->infrared_chip) caps |= NP_CAP_INFRARED;
  if (np_printer_mode(a,-1) >= 0) caps |= NP_CAP_PRINTER82143;
  /* The HP-75C's RAM is bytes, saved with its state; the Memory window shows registers. */
  if (sim_get_max_ram_addr(a->sim) && !np_is_hp75(a)) caps |= NP_CAP_MEMORY;
#ifndef NP_LITE_CORE
  if (sim_wand_present(a->sim)) caps |= NP_CAP_HP41_WAND;
#endif
  if (caps & NP_CAP_HP41)
    for (plugin_module_t *m = sim_get_next_module(a->sim, NULL); m; m = sim_get_next_module(a->sim, m))
      if (plugin_module_get_hardware(m) == HARDWARE_CARDREADER) caps |= NP_CAP_HP41_CARD_READER;
  const char *model = np_active_model(a);
  if (!np_lp_hp55_without_ram(a->sim)) {
    np_progmem_caps program_memory;
    if (np_progmem_catalog_for(a) != NP_PROGMEM_NO_CATALOG ||
        (np_progmem_caps_for(model, &program_memory) && program_memory.supported))
      caps |= NP_CAP_PROGRAM_MEMORY;
    if (np_program_library_model_supported(model))
      caps |= NP_CAP_PROGRAM_LIBRARY;
  }
  if (np_nut_ram_supported(a)) caps |= NP_CAP_NUT_RAM;
  if (np_is_hp75(a)) caps |= NP_CAP_HP75;
  if (np_hp75_large_screen(a)) caps |= NP_CAP_HP75_LARGE_SCREEN;
  return caps;
}
bool np_set_speed(np_app *a, double ratio) {
  if (!a || !isfinite(ratio) || (ratio != 0 && ratio < 0.1) || ratio > 16.0) return false;
  a->speed_ratio = ratio;
  return true;
}
/* V41 runs the CPU at real time while an HP-IL frame is in transfer
   (HP41Kernel.cpp: 180 us per instruction, Hpil::IsFrameInTransfer, 10 s cap),
   so an external peer answers within a few instructions and the HP-IL ROM's
   instruction-counted timeouts hold. A frontend tick runs ~100 instructions in
   one burst, which made every frame time out (DIR: 41 s, then TRANSMIT ERR).
   With a TCP loop attached, run in 4-instruction slices and, while the
   calculator's frame is outstanding, wait for it instead of executing: at most
   12 ms per tick (the UI stays responsive) and 10 s per frame, after which the
   CPU runs on and the ROM's own timeout handles the missing frame. */
static void run_cycles(np_app *a, unsigned cycles) {
  if (!a->hpil_link || !a->hpil_chip) {
    sim_advance(a->sim, cycles);
    return;
  }
  uint64_t start = get_elapsed_time_us();
  while (cycles && sim_running(a->sim)) {
    if (np_hpil_in_transfer(a->hpil_chip)) {
      uint64_t now = get_elapsed_time_us();
      if (!a->hpil_wait_start) a->hpil_wait_start = now;
      if (now - a->hpil_wait_start < 10000000) {
        if (now - start >= 12000) return;
        np_hpil_tcp_wait(a->hpil_link, 1000);
        continue;
      }
    } else
      a->hpil_wait_start = 0;
    unsigned step = cycles < 4 ? cycles : 4;
    sim_advance(a->sim, step);
    cycles -= step;
    /* A frame the calculator just sent is in transfer: the next iteration
       flushes it and waits (above). Otherwise the link is idle; polling
       it after every slice cost ~70% system time at Maximum speed, so
       poll it only with output pending or every 256 slices (1024
       instructions). np_tick also polls it before and after each tick. */
    if (np_hpil_tcp_busy(a->hpil_link) || ++a->hpil_idle_slices >= 256) {
      a->hpil_idle_slices = 0;
      np_hpil_tcp_poll(a->hpil_link);
    }
  }
}
/* Run machine cycles for the host. A paper advance click ends on the cycle
   it completes, whatever the frame's size, so no ROM takes its flag twice. */
static void advance(np_app *a, unsigned cycles) {
  if (a->paper_button_requested) {
    uint64_t held = sim_get_cycle_count(a->sim) - a->paper_button_started;
    unsigned left = held >= PAPER_CLICK_CYCLES ? 0 : PAPER_CLICK_CYCLES - (unsigned)held;
    if (cycles >= left) {
      run_cycles(a, left);
      paper_button_unclick(a);
      cycles -= left;
    }
  }
  run_cycles(a, cycles);
}
/* The HP-41's clock from the computer. */
static bool hp41_host_clock_off;
void np_hp41_set_host_clock(bool on) { hp41_host_clock_off = !on; }
bool np_hp41_host_clock(void) { return !hp41_host_clock_off; }
static int64_t hp41_days_from_civil(int64_t y, unsigned m, unsigned d) {
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + (int64_t)doe - 719468;
}
/* The computer's local time as the Time module counts it: hundredths of a
   second from 1900-01-01 00:00. */
static bool hp41_host_hundredths(uint64_t *hundredths) {
  struct timeval tv;
  if (gettimeofday(&tv, NULL)) return false;
  time_t now = tv.tv_sec;
  struct tm *tm = localtime(&now);
  if (!tm) return false;
  int64_t days = hp41_days_from_civil(tm->tm_year + 1900, (unsigned)tm->tm_mon + 1, (unsigned)tm->tm_mday) -
                 hp41_days_from_civil(1900, 1, 1);
  if (days < 0) return false;
  *hundredths = ((uint64_t)days * 86400 + (uint64_t)(tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec)) * 100 +
                (uint64_t)tv.tv_usec / 10000;
  return true;
}
/* The clock chip's clock A, in the same hundredths (BCD in the chip). */
static bool hp41_clock_hundredths(np_app *a, uint64_t *hundredths) {
  chip_t *chip = sim_find_chip(a->sim, "Phineas clock", 0);
  int reg = chip ? sim_find_register(a->sim, chip, (char *)"clock") : -1;
  uint64_t bcd = 0, value = 0, place = 1;
  if (reg < 0 || !sim_read_register(a->sim, chip, reg, 0, &bcd)) return false;
  for (int shift = 0; shift < 56; shift += 4, place *= 10) value += ((bcd >> shift) & 15) * place;
  *hundredths = value;
  return true;
}
bool np_hp41_clock_from_host(np_app *a) {
  chip_t *chip = a && a->sim ? sim_find_chip(a->sim, "Phineas clock", 0) : NULL;
  int reg = chip ? sim_find_register(a->sim, chip, (char *)"clock") : -1;
  if (reg < 0) return false;
  uint64_t hundredths;
  if (!hp41_host_hundredths(&hundredths)) return false;
  const bool changed = sim_changed(a->sim);   /* the time is no work of the user's */
  uint64_t bcd = 0;
  for (int shift = 0; hundredths && shift < 56; shift += 4, hundredths /= 10)
    bcd |= (hundredths % 10) << shift;
  if (!sim_write_register(a->sim, chip, reg, 0, &bcd)) return false;
  sim_set_changed(a->sim, changed);
  /* And run it, as the ROM's SETTIME does: a Time module just plugged in can be left with
     clock A stopped (its CKAEN status bit, 6) until a later wake, which would lose that time. */
  int status = sim_find_register(a->sim, chip, (char *)"status");
  uint64_t bits = 0;
  if (status >= 0 && sim_read_register(a->sim, chip, status, 0, &bits) && !(bits & (1u << 6))) {
    bits |= 1u << 6;
    sim_write_register(a->sim, chip, status, 0, &bits);
    sim_set_changed(a->sim, changed);
  }
  return true;
}
static void clocks_advance(np_app *a, double seconds);
/* A fresh clock chip says so with its power-up status bit (PUS) until the
   ROM has initialized it; once that bit is clear and the CPU idles, the ROM
   is done and the time can be set without the ROM overwriting it. A state
   restored from disk carries no PUS, so a saved clock keeps its own time. */
static void hp41_host_clock_poll(np_app *a) {
  chip_t *chip = sim_find_chip(a->sim, "Phineas clock", 0);
  if (!chip) { a->hp41_clock_pending = false; return; }
  int status = sim_find_register(a->sim, chip, (char *)"status");
  uint64_t bits = 0;
  if (status < 0 || !sim_read_register(a->sim, chip, status, 0, &bits)) return;
  if (bits & (1u << 5)) { a->hp41_clock_pending = np_hp41_host_clock(); a->hp41_clock_catch_up = false; return; }
  if (!a->hp41_clock_pending) return;
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int awake_reg = cpu ? sim_find_register(a->sim, cpu, (char *)"awake") : -1;
  uint64_t awake = 1;
  if (awake_reg < 0 || !sim_read_register(a->sim, cpu, awake_reg, 0, &awake) || awake) return;
  a->hp41_clock_pending = false;
  if (!np_hp41_host_clock()) return;
  /* Activated, the chip first runs through the time it
     missed, as if it had kept running: an alarm that fell due on the way
     goes off (the ROM handles it as past due) and the interval timer moves
     on; then clock A takes the computer's time exactly. */
  uint64_t host, chip_time;
  if (a->hp41_clock_catch_up && hp41_host_hundredths(&host) && hp41_clock_hundredths(a, &chip_time) &&
      host > chip_time)
    clocks_advance(a, (host - chip_time) / 100.0);
  a->hp41_clock_catch_up = false;
  np_hp41_clock_from_host(a);
}
/* The clocks keep real time at any speed. At 1x the HP-41's
   clock chip (a 41CX's, or a Time module's) and the HP-75's timer count the
   CPU's cycles, which run at real time. At any other speed, Maximum too, they
   leave the cycles alone and np_tick gives them the real time that passed.
   (The HP-01 reads the computer's clock itself.) */
static void clocks_real_time(np_app *a, bool on) {
  a->clocks_real_time = on;
  phineas_set_real_time(a->sim, on);
  if (np_is_hp75(a))
    capricorn_set_real_time(a->sim, on);
}
static void clocks_advance(np_app *a, double seconds) {
  if (sim_find_chip(a->sim, "Phineas clock", 0)) {
    double rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
                  get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
    long double cycles = (long double)seconds * rate + a->clock_remainder;
    if (cycles >= (long double)UINT64_MAX)
      return;   /* unrepresentable (millions of years), as below */
    uint64_t whole = (uint64_t)cycles;
    a->clock_remainder = (double)(cycles - whole);
    phineas_advance_cycles(a->sim, whole);
  }
  if (np_is_hp75(a) && seconds < 1e9)   /* hp75_advance_time steps 61 s at a time */
    capricorn_advance_time(a->sim, seconds);
}
static void hp75_blink_tick(np_app *a);
static void hp75_auto(np_app *a, double seconds);
static void tick_run(np_app *a, double seconds);
void np_tick(np_app *a, double seconds) {
  if (a) a->input_time = 0;   /* its press met no key of the HP-75C */
  tick_run(a, seconds);
  if (a && a->sim) alarm_started(a);
  /* again after the slice ran: a clock prompt or EDIT prompt it brought is
     answered before anything paints it */
  if (a && isfinite(seconds) && seconds > 0 && np_is_hp75(a))
    hp75_auto(a, 0);
}
static void tick_run(np_app *a, double seconds) {
  if (!a || !isfinite(seconds) || seconds <= 0)
    return;
  a->input_clock += seconds;
  a->rollover_clock += seconds < 0.05 ? seconds : 0.05;
  stopwatch_settle(a);
  chord_tick(a);
  hp41_host_clock_poll(a);
  np_paper_tick(a, seconds);
  if (np_is_hp75(a)) {
    hp75_blink_tick(a);
    hp75_auto(a, seconds);
  }
  /* A pointer still on the paper advance clicks again each carriage cycle, once
     the line it fed has played: one line is on its way at a time. */
  if (np_paper_button_held(a)) {
    a->paper_button_wait -= seconds;
    if (!a->paper_button_requested && a->paper_button_wait <= 0 && !a->paper_pending)
      paper_button_click(a);
  }
  np_program_debug_continue(a);
  double elapsed = seconds;
  seconds = fmin(seconds, 0.1);
  /* Always 1x while a key is held, during PSE, on the
     HP-41 while a catalog shows its entries or BEEP/TONE sound, and while
     HP-IL frames pass to real devices through a PIL-Box. Emulated HP-IL
     devices answer at any speed. */
  bool held = a->held_input_count || np_hpil_serial_active(a->hpil_serial_link);
  bool watch = sim_has_realtime(a->sim) && !held && a->speed_ratio != 1;
  double ratio = held || (watch && sim_in_realtime(a->sim)) ? 1 : a->speed_ratio;
  bool real_time = ratio != 1;
  clocks_real_time(a, real_time);
  bool clocks_run = sim_running(a->sim) && !sim_get_io_pause_flag(a->sim) &&
                    !sim_breakpoint_matches_current(a->sim);
  if (real_time && clocks_run)
    clocks_advance(a, elapsed);   /* before the slice, as the catch-up below */
  if (ratio == 0) {
    /* Maximum has no emulated-frequency target. Yield after one frame of
       host work so input/paint/lifecycle handlers remain responsive. */
    uint64_t start = get_elapsed_time_us();
    uint64_t budget = (uint64_t)(fmin(seconds, 0.016) * 1000000.0);
    a->remainder = 0;
    while (sim_running(a->sim) && get_elapsed_time_us() - start < budget) {
      np_thermal_serial_poll(a->thermal_serial_link);
      np_hpil_serial_poll(a->hpil_serial_link);
      /* The TCP loop is serviced inside advance(). */
      uint64_t before = sim_get_cycle_count(a->sim);
      advance(a, watch ? 32 : 256);
      if (watch && sim_in_realtime(a->sim)) break;
      /* Sleeping or I/O-paused processors need no busy loop. */
      if (sim_get_cycle_count(a->sim) == before) break;
    }
    np_thermal_serial_poll(a->thermal_serial_link);
    np_hpil_serial_poll(a->hpil_serial_link);
    np_hpil_tcp_poll(a->hpil_link);
    return;
  }
  double rate =
      calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
      get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  /* Keep CPU work bounded, but do not discard the independent Time Module's
     elapsed ticks after a host stall. Apply the omitted time before executing
     the current slice, while the pre-stall timer configuration is still live.
     Maximum above deliberately retains its existing throughput semantics
     (its clocks have the real time from clocks_advance). */
  /* The HP-75's timer gets the omitted time too, as the Time Module does
     (across a stall, a hidden browser tab, it fell behind). */
  if (clocks_run && !real_time && np_is_hp75(a) && elapsed > seconds)
    clocks_advance(a, elapsed - seconds);
  /* Other architectures retain their historical capped frame accounting. */
  if (!sim_find_chip(a->sim, "Phineas clock", 0)) elapsed = seconds;
  long double requested = (long double)elapsed * rate * ratio + a->remainder;
  if (requested >= (long double)UINT64_MAX)
    return; /* Unrepresentable input (millions of years), never cast/overflow. */
  uint64_t total = (uint64_t)requested;
  unsigned cycles = (unsigned)(seconds * rate * ratio + a->remainder);
  if (cycles > total) cycles = (unsigned)total;
  if (clocks_run) {
    a->remainder = (double)(requested - total);
    if (total > cycles && !real_time)
      phineas_advance_cycles(a->sim, total - cycles);
  }
  np_thermal_serial_poll(a->thermal_serial_link);
  np_hpil_serial_poll(a->hpil_serial_link);
  np_hpil_tcp_poll(a->hpil_link);
  /* A pause can begin inside a fast frame. Yield on its first delay-loop
     pass, then pace the following frame at 1x. Never spend the unused
     high-speed budget after the ROM has entered PSE. */
  if (watch && ratio != 1) {
    while (cycles && sim_running(a->sim) && !sim_in_realtime(a->sim)) {
      unsigned step = cycles < 32 ? cycles : 32;
      advance(a, step);
      cycles -= step;
    }
  } else {
    advance(a, cycles);
  }
  np_thermal_serial_poll(a->thermal_serial_link);
  np_hpil_serial_poll(a->hpil_serial_link);
  np_hpil_tcp_poll(a->hpil_link);
  /* A frontend paints only a dirty app, and the calculator can go idle without a change of its
     own display: the tall screen's lines are read here. */
  if (a->dm41 && np_dm41_refresh(a))
    a->dirty = true;
}
static uint32_t color(color_t *c, uint32_t fallback) {
  return c ? 0xff000000 | c->r << 16 | c->g << 8 | c->b : fallback;
}
static void pixel(np_app *a, int x, int y, uint32_t c) {
  if (x >= 0 && y >= 0 && x < a->width && y < a->height)
    a->pixels[y * a->width + x] = c;
}
static void refresh_dm_display(np_app *a) {
  np_dm_frame frame = {0};
  if (dm_lcd_on(a->display)) {
    np_dm_line y, x;
    np_dm_mode mode;
    np_stack_y_line(a, a->stack_y, &y, &mode);
    np_dm_x_line(a->display, &mode, &x);
    bool error = np_dm_error_line(a->display, mode.model, &y);     /* an error: its condition above */
    if (!error && !x.text[0])
      np_dm_step_line(a->display, mode.model, &y);                 /* a program line: its name above */
    np_dm_draw(&y, &x, &frame);
  }
  if (memcmp(&a->dm_frame, &frame, sizeof frame)) {
    a->dm_frame = frame;
    a->dirty = true;
  }
}

void np_set_bitmap_ground(np_app *a, bool dark) {
  uint32_t ground = dark ? 0xff000000u : 0xffffffffu;
  if (a && !a->face && a->bitmap_ground != ground) {
    a->bitmap_ground = ground;
    a->dirty = true;
  }
}


/* ---- HP-75C (Capricorn): its 32-character LCD and keyboard -------------
   The LCD is a dot matrix of 32 cells at a 6-dot pitch, each an apparent
   5 x 9 dots (Service Manual, paragraph 2-25): 192 x 9 dots. The characters
   are the HP-75's own (src/hp75/hp75_lcd_font.c); row 7 holds the
   descenders and row 8 the underline (codes 128-255). Annunciators 1-4 are BATT, ERROR, PRGM and APPT
   (ANNFLG bits 8, 4, 2 and 1). */
_Static_assert(HP75_LCD_ROWS == 9, "native/app.h declares 9 LCD rows");
bool np_is_hp75(const np_app *a) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp75) return false;
#endif
  return a && a->sim && calcdef_get_arch(sim_get_calcdef(a->sim)) == ARCH_CAPRICORN;
}
/* The cursor blinks in the LCD controller, not in the ROM: while the HP-75
   waits for a key, the ROM leaves the cell under the cursor alone and only
   sets CURSOR (82DC). Neither manual gives the rate.
    One full off/on cycle a second, 500 ms each, the rate he remembers; the
   LCD and the Large Screen both use it. (Emu71+'s HP-92198 turns every
   257 ms, which looked too fast beside the HP-75.) */
#define HP75_BLINK_US 500000u
static int hp75_blink_held = -1;
static int hp75_blink_half(void) {
  return hp75_blink_held >= 0 ? hp75_blink_held
                              : (int)((get_elapsed_time_us() / HP75_BLINK_US) & 1);
}
void np_hp75_blink_hold(int half) { hp75_blink_held = half < 0 ? -1 : half & 1; }
/* Paint again when the blink turns while a cursor shows, on the LCD or on
   the Large Screen: the frontends paint when the app is dirty. */
static void hp75_blink_tick(np_app *a) {
  int half = hp75_blink_half();
  if (half == a->hp75_blink_phase)
    return;
  a->hp75_blink_phase = half;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  const np_ilvideo *v = np_hp75_large_screen(a) ? capricorn_video(a->sim) : NULL;
  if (d.cursor >= 0 || (v && v->screen.cursorOn))
    a->dirty = true;
}
int np_hp75_blink_half(void) { return hp75_blink_half(); }

/* Behind the scenes. The app answers the cold start's
   clock prompt from the computer's clock, and gives the Large Screen its
   ASSIGN IO and DISPLAY IS, by typing for the HP-75 as Emu75's keyboard
   does and running it at full speed inside one tick, before anything is
   painted: no typing shows and nobody waits. Its clock is then set back by
   the time it ran ahead of real time (hp75_clock_back), so it reads what
   it would have. */
static bool hp75_idle(np_app *a) {
  hp75_t *m = capricorn_machine(a->sim);
  return m && !m->deep_sleep && !hp75_key_pending(m);
}
/* the EDIT prompt (> or :) with an empty line */
static bool hp75_at_prompt(np_app *a) {
  if (!hp75_idle(a))
    return false;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  if ((d.lcd[0] != '>' && d.lcd[0] != ':') || d.cursor != 1 || d.window != 0)
    return false;
  for (int i = 1; i < HP75_LCD_CHARS; i++)
    if (d.lcd[i] != ' ')
      return false;
  return true;
}
/* a command finished: the empty prompt again, or an error shown */
static bool hp75_command_done(np_app *a) {
  if (hp75_at_prompt(a))
    return true;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  return hp75_idle(a) && (d.annunciators & 4);
}
/* the cold start's prompt, untouched: Set Mo/Dy/Year Hr:Mn:Sc AM */
static bool hp75_clock_prompt(np_app *a) {
  if (!hp75_idle(a))
    return false;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  return !strncmp(d.lcd, "Set Mo/Dy/Year Hr:Mn:Sc", 23);
}
/* the prompt answered: the clock in TIME mode */
static bool hp75_clock_set(np_app *a) {
  if (!hp75_idle(a))
    return false;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  return strncmp(d.lcd, "Set ", 4) != 0;
}
/* A run of hidden typing: the HP-75 runs at full speed with its clock
   following the cycles, and is set back afterwards by the time it ran ahead
   of real time (capricorn_clock_back), so it reads what it would have. */
typedef struct { double rate; uint64_t start, wall; bool real_time; } hp75_quiet;
static void hp75_quiet_begin(np_app *a, hp75_quiet *q) {
  q->rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
            get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  q->start = sim_get_cycle_count(a->sim);
  q->wall = get_elapsed_time_us();
  q->real_time = a->clocks_real_time;
  clocks_real_time(a, false);
}
static double hp75_quiet_end(np_app *a, hp75_quiet *q) {
  double ran = (double)(sim_get_cycle_count(a->sim) - q->start) / q->rate,
         ahead = ran - (double)(get_elapsed_time_us() - q->wall) / 1e6;
  capricorn_clock_back(a->sim, ahead);
  clocks_real_time(a, q->real_time);
  a->dirty = true;
  return ran;
}
/* Puts CODE in the HP-75's key queue (HP75_KEYQ - 1 keys), running the
   HP-75 while the queue is full; false if it stopped taking keys before
   cycle LIMIT. */
static bool hp75_push(np_app *a, int code, uint64_t limit) {
  hp75_t *m = capricorn_machine(a->sim);
  while ((m->keyq_tail + 1) % HP75_KEYQ == m->keyq_head) {
    uint64_t before = sim_get_cycle_count(a->sim);
    if (before >= limit)
      return false;
    advance(a, 2000);
    if (sim_get_cycle_count(a->sim) == before)
      return false;   /* stopped (a breakpoint) */
  }
  capricorn_type(a->sim, code);
  return true;
}
/* The last error message the HP-75 showed while hp75_keys_until ran ("" when
   none): after an error it shows the line again for editing. */
static char hp75_error_text[100];
static void hp75_shown(np_app *a, char *out, size_t size);
/* Types KEYS (HP-75 key-buffer codes) and runs the HP-75 until DONE, ten
   emulated seconds at most, then SETTLE seconds more; false if it never
   was DONE. */
static bool hp75_keys_until(np_app *a, double rate, const char *keys, bool (*done)(np_app *),
                            double settle) {
  /* 10 s for the HP-75 to take the line, and a quarter second more for each
     key: typing alone takes about a tenth of a second a key, so a long line
     (Adventure's 89-character DIM) would otherwise run out of time */
  uint64_t start = sim_get_cycle_count(a->sim);
  uint64_t limit = start + (uint64_t)((10 + 0.25 * strlen(keys)) * rate);
  hp75_error_text[0] = 0;
  for (; *keys; keys++)
    if (!hp75_push(a, (unsigned char)*keys, limit))
      return false;
  bool ok = false;
  while (sim_get_cycle_count(a->sim) < limit) {
    uint64_t before = sim_get_cycle_count(a->sim);
    advance(a, 2000);
    char shown[100];
    hp75_shown(a, shown, sizeof shown);
    if (!strncmp(shown, "ERROR", 5) || !strncmp(shown, "WARNING", 7))
      snprintf(hp75_error_text, sizeof hp75_error_text, "%s", shown);
    if (done(a)) {
      ok = true;
      break;
    }
    if (sim_get_cycle_count(a->sim) == before)
      break;   /* stopped (a breakpoint) */
  }
  if (ok && settle > 0)
    advance(a, (unsigned)(settle * rate));
  return ok;
}
/* Types KEYS and runs the HP-75 until DONE, hidden (hp75_quiet). The
   prompt shows before the ROM has finished with the line: a key the user
   types at once would be lost (it clears KEYHIT), so half a second more
   runs, as real time would give it. */
static bool hp75_hidden(np_app *a, const char *keys, bool (*done)(np_app *)) {
  hp75_quiet q;
  hp75_quiet_begin(a, &q);
  bool ok = hp75_keys_until(a, q.rate, keys, done, 0.5);
  double ran = hp75_quiet_end(a, &q);
  if (getenv("NP_HP75_HIDDEN_TRACE"))
    fprintf(stderr, "hp75 hidden: %s after %.2f emulated s, %.1f ms\n", ok ? "done" : "gave up",
            ran, (double)(get_elapsed_time_us() - q.wall) / 1000);
  return ok;
}
/* The text the HP-75 shows (its whole display line), trimmed. */
static void hp75_shown(np_app *a, char *out, size_t size) {
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  size_t n = strlen(d.line);
  while (n && d.line[n - 1] == ' ') n--;
  snprintf(out, size, "%.*s", (int)n, d.line);
}
/* waiting for a key with none queued: a line or command has been dealt with,
   well or not (the ERROR annunciator stays lit after an error, so it cannot say) */
static bool hp75_waiting(np_app *a) {
  hp75_t *m = capricorn_machine(a->sim);
  return m && !m->deep_sleep && m->light_sleep && !hp75_key_pending(m);
}
int np_hp75_type_file(np_app *a, const char *name, const char *const *lines, size_t count,
                      char *message, size_t size) {
  if (!a || !a->kml || !np_is_hp75(a) || !capricorn_machine(a->sim)) {
    snprintf(message, size, "This program is for the HP-75.");
    return -1;
  }
  if (hp75_clock_prompt(a)) {
    snprintf(message, size, "Set the HP-75's clock first (it asks for the date and time), then load again.");
    return -1;
  }
  char line[128];
  for (size_t i = 0; i < count; i++)
    if (strlen(lines[i]) > sizeof line - 2) {  /* RTN and NUL */
      snprintf(message, size, "Line %zu of the listing is too long for the HP-75.", i + 1);
      return -1;
    }
  hp75_t *m = capricorn_machine(a->sim), *original = NULL;
  hp75_quiet q;
  hp75_quiet_begin(a, &q);
  int typed = -1;
  char shown[100] = "";
  if (m->deep_sleep)
    capricorn_type(a->sim, 0x80);   /* ATTN turns it on */
  /* EDIT gives the empty prompt from TIME mode or a result; a running
     program is the user's to stop. */
  if (!hp75_keys_until(a, q.rate, "", hp75_at_prompt, 0.05) &&
      !hp75_keys_until(a, q.rate, "\x83", hp75_at_prompt, 0.05)) {
    snprintf(message, size, "The HP-75 is busy: stop it with ATTN, then load again.");
    goto done;
  }
  /* The ROM can still refuse a later line. Keep the prompt, directory and
     program together. Typing does not change the installed ROMs or devices,
     so the machine's pointers stay valid when copied back in place. */
  if (np_hp75_has_file(a, name)) {
    original = malloc(sizeof *original);
    if (!original) {
      snprintf(message, size, "Not enough memory to keep the original file %s.", name);
      goto done;
    }
    *original = *m;
  }
  /* A file of the same name is replaced (the load asked first). PURGE of a
     file that is not there shows an error, which EDIT clears. */
  char command[64];
  snprintf(command, sizeof command, "PURGE '%s'\r", name);
  hp75_keys_until(a, q.rate, command, hp75_waiting, 0.05);
  if (!hp75_at_prompt(a))
    hp75_keys_until(a, q.rate, "\x83", hp75_at_prompt, 0.05);
  /* EDIT shows the file's catalog line ("CROUT  B  0 ...") */
  snprintf(command, sizeof command, "EDIT '%s'\r", name);
  bool opened = hp75_keys_until(a, q.rate, command, hp75_waiting, 0.05);
  hp75_shown(a, shown, sizeof shown);
  size_t len = strlen(name);
  if (!opened || !(hp75_at_prompt(a) || (!strncmp(shown, name, len) && shown[len] == ' '))) {
    snprintf(message, size, "The HP-75 could not open the file %s: %s", name, shown);
    goto done;
  }
  for (typed = 0; (size_t)typed < count; typed++) {
    snprintf(line, sizeof line, "%s\r", lines[typed]);
    if (!hp75_keys_until(a, q.rate, line, hp75_waiting, 0.02) || !hp75_at_prompt(a)) {
      if (*hp75_error_text)
        snprintf(shown, sizeof shown, "%s", hp75_error_text);
      else
        hp75_shown(a, shown, sizeof shown);
      char kept[120];
      if (original) snprintf(kept, sizeof kept, "The original file %s was kept.", name);
      else snprintf(kept, sizeof kept, "The file %s holds the %d line%s before it.", name, typed, typed == 1 ? "" : "s");
      snprintf(message, size, "The HP-75 refused line %.*s of the listing (%s). %s",
               (int)strcspn(lines[typed], " "), lines[typed], shown, kept);
      typed = -1;
      hp75_keys_until(a, q.rate, "\x80", hp75_at_prompt, 0.05);   /* ATTN clears the line */
      goto done;
    }
  }
  snprintf(message, size, "Typed in as the HP-75 file %s (%d lines). Type RUN to run it.", name, typed);
done:;
  double ran = hp75_quiet_end(a, &q);
  if (original && typed < 0) *m = *original;
  free(original);
  if (getenv("NP_HP75_HIDDEN_TRACE"))
    fprintf(stderr, "hp75 file %s: %d lines, %.2f emulated s, %.1f ms\n", name, typed, ran,
            (double)(get_elapsed_time_us() - q.wall) / 1000);
  return typed;
}
/* ---- Load Program (doc/native/hp75.md) ----
   The HP-75's own COPY brings each file in, from a read-only drive put last
   on the loop for the load (capricorn_loader). COPY reaches a drive only by
   an ASSIGN IO code, so the user's ASSIGN IO is read from the devfile,
   given one more code for the loader, and put back after, with its PRINTER
   IS and DISPLAY IS devices; then the devfile is compared with what it was.
   NOMAS vol. 2 ("Roo Memory Document"): the file directory is at DIRECT
   (854A), 18-byte entries (DR.LOC, DR.SIZ, DR.TYP, DR.TNM, DR.DAT, DR.NAM),
   ended by a DR.LOC of 0; devfile is a lined file (a 10-byte PCB, then lines
   of a BCD number, low byte first, a length and the data, until line A999);
   a line's bytes 0-6 are ASSIGN IO's and DISPLAY IS's. As HP's ROM writes
   them (as the ROM does): the code (2 characters), flags
   (01 DISPLAY IS, 80 PRINTER IS) and the HP-IL address, line n for the nth
   device. A BASIC listing is typed in (np_hp75_type_file). */
#define HP75_DIRECT 0x854A
static unsigned hp75_word(hp75_t *m, unsigned addr) {
  return hp75_peek(m, (uint16_t)addr) | hp75_peek(m, (uint16_t)(addr + 1)) << 8;
}
/* the directory entry of NAME (8 characters, blank filled), or 0 */
static unsigned hp75_dir_entry(hp75_t *m, const char *name) {
  char want[8];
  memset(want, ' ', sizeof want);
  memcpy(want, name, strnlen(name, 8));
  for (unsigned e = HP75_DIRECT; e < 0x10000 - 18 && hp75_word(m, e); e += 18) {
    unsigned k = 0;
    while (k < 8 && hp75_peek(m, (uint16_t)(e + 10 + k)) == (uint8_t)want[k]) k++;
    if (k == 8) return e;
  }
  return 0;
}
bool np_hp75_has_file(np_app *a, const char *name) {
  hp75_t *m = a && np_is_hp75(a) ? capricorn_machine(a->sim) : NULL;
  return m && name && *name && hp75_dir_entry(m, name) != 0;
}
typedef struct { char code[3]; uint8_t flags, addr; } hp75_assignment;
enum { HP75_MAX_ASSIGN = 30 };
static uint8_t hp75_bcd(int v) { return (uint8_t)((v / 10 % 10) << 4 | v % 10); }
/* The devfile's assignments into OUT; -1 when its lines are not as
   described above (or more than HP75_MAX_ASSIGN), 0 when there is none. */
static int hp75_assignments(hp75_t *m, hp75_assignment out[HP75_MAX_ASSIGN]) {
  unsigned e = hp75_dir_entry(m, "devfile");
  if (!e) return 0;
  unsigned loc = hp75_word(m, e), end = loc + hp75_word(m, e + 2);
  int n = 0;
  for (unsigned p = loc + 10; p + 3 <= end;) {
    unsigned number = hp75_word(m, p), len = hp75_peek(m, (uint16_t)(p + 2));
    if (number == 0xA999) return n;
    if (n == HP75_MAX_ASSIGN || len < 4 || number != hp75_bcd(n + 1) || p + 3 + len > end) return -1;
    hp75_assignment *s = &out[n];
    s->code[0] = (char)hp75_peek(m, (uint16_t)(p + 3));
    s->code[1] = (char)hp75_peek(m, (uint16_t)(p + 4));
    s->code[2] = 0;
    s->flags = hp75_peek(m, (uint16_t)(p + 5));
    s->addr = hp75_peek(m, (uint16_t)(p + 6));
    if ((s->flags & ~0x81) || s->addr != n + 1 || s->code[0] <= ' ' || s->code[1] < ' ') return -1;
    n++;
    p += 3 + len;
  }
  return -1;   /* no end line */
}
static bool hp75_code_used(const hp75_assignment *s, int n, const char *code) {
  for (int i = 0; i < n; i++)
    if (!strcmp(s[i].code, code)) return true;
  return false;
}
/* A command typed hidden: true when it finished without an ERROR; else
   false with the HP-75's message in ERROR, at the prompt again. */
static bool hp75_run_command(np_app *a, double rate, const char *command, char *error, size_t size) {
  char keys[256];
  snprintf(keys, sizeof keys, "%s\r", command);
  bool done = hp75_keys_until(a, rate, keys, hp75_command_done, 0.05);
  if (done && !strncmp(hp75_error_text, "ERROR", 5)) {
    snprintf(error, size, "%s", hp75_error_text);
    hp75_keys_until(a, rate, "\x83", hp75_at_prompt, 0.05);   /* EDIT: the prompt again */
    return false;
  }
  if (!done) {
    hp75_shown(a, error, size);
    hp75_keys_until(a, rate, "\x80", hp75_at_prompt, 0.05);   /* ATTN */
    return false;
  }
  return true;
}
static const char *hp75_temp_dir(void) {
  const char *v[] = {getenv("TMPDIR"), getenv("TEMP"), getenv("TMP")};
  for (size_t i = 0; i < sizeof v / sizeof v[0]; i++)
    if (v[i] && *v[i]) return v[i];
  return "/tmp";
}
int np_hp75_load(np_app *a, const np_hp75_load_set *set, const bool *chosen, char *message, size_t size) {
  if (size) message[0] = 0;
  if (!a || !a->kml || !np_is_hp75(a) || !capricorn_machine(a->sim) || !set) {
    snprintf(message, size, "Load Program is for the HP-75.");
    return -1;
  }
  if (hp75_clock_prompt(a)) {
    snprintf(message, size, "Set the HP-75's clock first (it asks for the date and time), then load again.");
    return -1;
  }
  size_t files = 0, listings = 0;
  for (size_t i = 0; i < set->count; i++) {
    const np_hp75_load_file *f = &set->files[i];
    if (!f->loadable || (chosen && !chosen[i])) continue;
    if (f->data) files++; else listings++;
  }
  if (!files && !listings) {
    snprintf(message, size, "No file was chosen.");
    return -1;
  }
  hp75_t *m = capricorn_machine(a->sim);
  hp75_assignment before[HP75_MAX_ASSIGN];
  int assigned = files ? hp75_assignments(m, before) : 0, devices = capricorn_loop_devices(a->sim);
  if (files && devices < 0) {
    snprintf(message, size, "The HP-75's loop goes out to an HP-IL link (Virtual HP-IL or the PIL-Box): "
             "disconnect it, then load.");
    return -1;
  }
  if (assigned < 0 || assigned > devices) {
    snprintf(message, size, "The HP-75's ASSIGN IO no longer matches its loop, so Load Program could not put it "
             "back. Type ASSIGN IO again, then load.");
    return -1;
  }
  char image[1100] = "";
  if (files) {
    snprintf(image, sizeof image, "%s/np-hp75-loader-%lx.lif", hp75_temp_dir(),
             (unsigned long)((uintptr_t)a ^ (uintptr_t)time(NULL)));
    if (!np_hp75_load_image(set, chosen, image, message, size)) return -1;
  }
  int loaded = 0;
  char done_text[600] = "", error[120] = "";
  hp75_quiet q;
  hp75_quiet_begin(a, &q);
  if (m->deep_sleep)
    capricorn_type(a->sim, 0x80);   /* ATTN turns it on */
  if (!hp75_keys_until(a, q.rate, "", hp75_at_prompt, 0.05) &&
      !hp75_keys_until(a, q.rate, "\x83", hp75_at_prompt, 0.05)) {
    snprintf(message, size, "The HP-75 is busy: stop it with ATTN, then load again.");
    hp75_quiet_end(a, &q);
    if (*image) remove(image);
    return -1;
  }
  if (files) {
    if (!capricorn_loader(a->sim, image)) {
      snprintf(message, size, "The HP-75's loop could not take the loader's drive.");
      hp75_quiet_end(a, &q);
      remove(image);
      return -1;
    }
    /* the user's codes, a free code for each device without one, and the loader's */
    char command[256] = "ASSIGN IO '", loader[8] = "LX";
    static const char spare[] = "ZYXWVUTSRQ";
    int filler = 0;
    for (int d = 0; d < devices; d++) {
      char code[8];
      if (d < assigned) memcpy(code, before[d].code, sizeof before[d].code);
      else do snprintf(code, sizeof code, "%c%d", spare[filler / 10 % 10], filler % 10 & 0xF), filler++;
           while (hp75_code_used(before, assigned, code));
      snprintf(command + strlen(command), sizeof command - strlen(command), "%s:%s", d ? "," : "", code);
    }
    for (int k = 0; k < 10 && hp75_code_used(before, assigned, loader); k++) snprintf(loader, sizeof loader, "L%d", k);
    snprintf(command + strlen(command), sizeof command - strlen(command), "%s:%s'", devices ? "," : "", loader);
    if (!hp75_run_command(a, q.rate, command, error, sizeof error))
      snprintf(message, size, "The HP-75 did not take the loader's drive (%s). Nothing was loaded.", error);
    else
      for (size_t i = 0; i < set->count; i++) {
        const np_hp75_load_file *f = &set->files[i];
        if (!f->loadable || !f->data || (chosen && !chosen[i])) continue;
        char purge[32];
        snprintf(purge, sizeof purge, "PURGE '%s'", f->name);   /* the user chose to replace it */
        if (np_hp75_has_file(a, f->name) && !hp75_run_command(a, q.rate, purge, error, sizeof error)) {
          snprintf(message, size, "The HP-75 could not replace %s (%s).", f->name, error);
          break;
        }
        snprintf(command, sizeof command, "COPY '%s:%s' TO '%s'", f->name, loader, f->name);
        if (!hp75_run_command(a, q.rate, command, error, sizeof error) || !np_hp75_has_file(a, f->name)) {
          snprintf(message, size, "The HP-75 could not copy %s into its memory (%s).", f->name,
                   *error ? error : "it is not there");
          break;
        }
        loaded++;
        snprintf(done_text + strlen(done_text), sizeof done_text - strlen(done_text), "%s%s (%s, %u bytes)",
                 loaded > 1 ? ", " : "", f->name, np_hp75_kind_name(f->kind), f->bytes);
      }
    /* the loop and the user's ASSIGN IO as they were */
    capricorn_loader(a->sim, NULL);
    remove(image);
    char restore_error[120] = "";
    if (!assigned) snprintf(command, sizeof command, "ASSIGN IO *");
    else {
      snprintf(command, sizeof command, "ASSIGN IO '");
      for (int d = 0; d < assigned; d++)
        snprintf(command + strlen(command), sizeof command - strlen(command), "%s:%s", d ? "," : "", before[d].code);
      snprintf(command + strlen(command), sizeof command - strlen(command), "'");
    }
    bool restored = hp75_run_command(a, q.rate, command, restore_error, sizeof restore_error);
    for (int flag = 0x80; restored && flag; flag = flag == 0x80 ? 0x01 : 0) {
      snprintf(command, sizeof command, "%s '", flag == 0x80 ? "PRINTER IS" : "DISPLAY IS");
      bool any = false;
      for (int d = 0; d < assigned; d++)
        if (before[d].flags & flag) {
          snprintf(command + strlen(command), sizeof command - strlen(command), "%s:%s", any ? "," : "", before[d].code);
          any = true;
        }
      snprintf(command + strlen(command), sizeof command - strlen(command), "'");
      if (any) restored = hp75_run_command(a, q.rate, command, restore_error, sizeof restore_error);
    }
    hp75_assignment after[HP75_MAX_ASSIGN];
    int now = hp75_assignments(m, after);
    restored = restored && now == assigned;
    for (int d = 0; restored && d < assigned; d++)
      restored = !strcmp(after[d].code, before[d].code) && after[d].flags == before[d].flags &&
                 after[d].addr == before[d].addr;
    if (!restored) {
      size_t at = strlen(message);
      snprintf(message + at, size - at, "%sThe HP-75's ASSIGN IO could not be put back as it was%s%s%s: type ASSIGN "
               "IO, PRINTER IS and DISPLAY IS again.", at ? " " : "", *restore_error ? " (" : "", restore_error,
               *restore_error ? ")" : "");
    }
  }
  double ran = hp75_quiet_end(a, &q);
  if (getenv("NP_HP75_HIDDEN_TRACE"))
    fprintf(stderr, "hp75 load: %d files, %.2f emulated s, %.1f ms\n", loaded, ran,
            (double)(get_elapsed_time_us() - q.wall) / 1000);
  bool failed = message[0] != 0;
  /* the listings, typed in (each says how it went) */
  for (size_t i = 0; !failed && i < set->count; i++) {
    const np_hp75_load_file *f = &set->files[i];
    if (!f->loadable || f->data || (chosen && !chosen[i])) continue;
    char typed[400];
    if (np_hp75_type_file(a, f->name, (const char *const *)f->lines, f->line_count, typed, sizeof typed) < 0) {
      snprintf(message, size, "%s", typed);
      failed = true;
      break;
    }
    loaded++;
    snprintf(done_text + strlen(done_text), sizeof done_text - strlen(done_text), "%s%s (BASIC, %zu lines typed in)",
             loaded > 1 ? ", " : "", f->name, f->line_count);
  }
  if (loaded) {
    char text[700];
    snprintf(text, sizeof text, "In the HP-75's memory: %s.", done_text);
    bool lex = false;
    for (size_t i = 0; i < set->count; i++)
      lex |= set->files[i].kind == 'L' && set->files[i].loadable && (!chosen || chosen[i]);
    if (lex && loaded == (int)(files + listings))
      snprintf(text + strlen(text), sizeof text - strlen(text), " Its LEX keywords work now.");
    if (*message) snprintf(text + strlen(text), sizeof text - strlen(text), " %s", message);
    snprintf(message, size, "%s", text);
  }
  a->dirty = true;
  return failed && !loaded ? -1 : loaded;
}
static bool hp75_ask_clock;   /* np_hp75_set_host_clock(false) */
void np_hp75_set_host_clock(bool on) { hp75_ask_clock = !on; }
bool np_hp75_host_clock(void) { return !hp75_ask_clock; }
/* The HP-75's clock set to the computer's time, to the microsecond: run forward
   through the time it is behind (its timer, so an appointment due on the way
   comes up), or back when it is ahead. */
static bool hp75_clock_to_computer(np_app *a) {
  /* Diagnostics use RAM and the clock registers as test storage. */
  if (capricorn_machine(a->sim)->fdiag) return false;
  struct timeval tv;
  if (gettimeofday(&tv, NULL)) return false;
  time_t now = tv.tv_sec;
  struct tm *t = localtime(&now);
  if (!t || t->tm_year + 1900 < 2000 || t->tm_year + 1900 > 2099) return false;
  double behind = capricorn_clock_behind(a->sim, t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour,
                                         t->tm_min, t->tm_sec) + tv.tv_usec / 1e6;
  if (!isfinite(behind)) return false;
  if (behind > 0) capricorn_advance_time(a->sim, behind);
  else capricorn_clock_back(a->sim, -behind);
  return true;
}
/* A calculator activated (switched to, a state restored, the
   app back in front) takes the computer's time when its "Clock from the
   Computer" is on. The HP-41's clock chip catches up once the CPU idles
   (hp41_host_clock_poll). The HP-75's clock runs forward through the time it
   missed (its timer, so an appointment due on the way comes up), or back
   when it is ahead; one at its clock prompt is answered there instead
   (hp75_auto_clock). */
bool np_clocks_activated(np_app *a) {
  if (!a || !a->sim) return false;
  if (sim_find_chip(a->sim, "Phineas clock", 0)) {
    a->hp41_clock_pending = a->hp41_clock_catch_up = np_hp41_host_clock();
    return a->hp41_clock_pending;
  }
  if (!np_is_hp75(a) || !np_hp75_host_clock() || hp75_clock_prompt(a)) return false;
  return hp75_clock_to_computer(a);
}
/* The cold start's clock prompt answered from the computer's local time,
   as a user types it (12 hours, then A or P), then EDIT: a new HP-75 is at
   its prompt, ready for BASIC, with the clock right. */
static void hp75_auto_clock(np_app *a) {
  if (!capricorn_cold_start(a->sim) || hp75_ask_clock || !hp75_clock_prompt(a))
    return;
  capricorn_cold_start_done(a->sim);
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if (!t || t->tm_year + 1900 < 2000 || t->tm_year + 1900 > 2099)
    return;
  int hour = t->tm_hour % 12 ? t->tm_hour % 12 : 12;
  char keys[64];
  snprintf(keys, sizeof keys, "%02d%02d%04d%02d%02d%02d%c\r", t->tm_mon + 1, t->tm_mday,
           t->tm_year + 1900, hour, t->tm_min, t->tm_sec % 60, t->tm_hour < 12 ? 'A' : 'P');
  if (hp75_hidden(a, keys, hp75_clock_set)) {
    hp75_hidden(a, "\x83", hp75_at_prompt);   /* EDIT */
    /* The answer is whole seconds, and the typing's set-back (hp75_quiet_end)
       also takes off the emulated time spent typing before the clock was set,
       so the clock came out 1 to 2 s behind: set it to the computer's time. */
    hp75_clock_to_computer(a);
  }
}
/* a command's result (or a listing) on the LCD, no line being typed and no
   program running, unchanged for a second of the ticks: the HP-75 waits for
   the next key. A line still running shows ">" and the line; a keyboard
   loop's DISP changes within its delay (0.5 s). */
static bool hp75_result_still(np_app *a, double seconds) {
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  if (!hp75_idle(a) || d.cursor >= 0 || (d.annunciators & 2) || d.lcd[0] == '>' ||
      d.lcd[0] == ':' || memcmp(d.lcd, a->hp75_still_lcd, sizeof a->hp75_still_lcd)) {
    memcpy(a->hp75_still_lcd, d.lcd, sizeof a->hp75_still_lcd);
    a->hp75_still = 0;
    return false;
  }
  a->hp75_still += seconds;
  return a->hp75_still >= 1.0;
}
/* The Large Screen as the HP-75's display (rounds 7 to 9). A real
   HP-75 takes a loop display only after ASSIGN IO and DISPLAY IS (Owner's
   Manual, section 9, pp. 126-129), and keeps them while it is off; Emu75
   and Emu71+ leave both to the user. So when the video interface has no
   HP-IL address (a new calculator, one that just got the Large Screen face,
   a Factory Reset, a state saved without it), the app gives both behind the
   scenes: ASSIGN IO with a code for each device in loop order, then
   DISPLAY IS ':TV'. It does so at the empty EDIT prompt, or when a result
   is shown (VER$, a CAT listing), after EDIT to clear it; it waits while a
   line is being typed, in TIME and APPT modes, and while a program runs.
   Once each time the face is chosen, the HP-75 reset or a state restored
   (np_hp75_screen_sync): an HP-75 that has assigned the interface already
   is left as it is, and an error (a broken loop) stays on the LCD for the
   user. */
static void hp75_auto_display(np_app *a, double seconds) {
  if (a->hp75_auto_display || !np_hp75_large_screen(a))
    return;
  const np_ilvideo *v = capricorn_video(a->sim);
  if (!v)
    return;
  if (v->addr & 0x80) {
    a->hp75_auto_display = 1;   /* the HP-75's own (or the user's) assignment */
    return;
  }
  bool result = !hp75_at_prompt(a);
  if (result && !hp75_result_still(a, seconds))
    return;
  a->hp75_auto_display = 1;
  if (result && !hp75_hidden(a, "\x83", hp75_at_prompt))   /* EDIT */
    return;
  char names[64], line[96];
  capricorn_loop_names(a->sim, names, sizeof names);
  snprintf(line, sizeof line, "ASSIGN IO '%s'\r", names);
  if (!hp75_hidden(a, line, hp75_command_done))
    return;
  v = capricorn_video(a->sim);
  if (v && (v->addr & 0x80) && hp75_at_prompt(a))
    hp75_hidden(a, "DISPLAY IS ':TV'\r", hp75_command_done);
}
static void hp75_auto(np_app *a, double seconds) {
  if (!sim_running(a->sim))
    return;
  const bool changed = sim_changed(a->sim);   /* what these type is no work of the user's */
  hp75_auto_clock(a);
  hp75_auto_display(a, seconds);
  sim_set_changed(a->sim, changed);
}
static uint8_t hp75_row(const hp75_display_t *d, int cell, int row, bool blink_on) {
  unsigned char c = (unsigned char)d->lcd[cell];
  /* The cursor flashes in place of the character under it: the controller's
     characters 127, the replace cursor, and 126, the insert cursor (Owner's
     Manual section 2; Service Manual Figure 4-2). */
  if (d->cursor == cell && blink_on)
    c = d->cursor_type == 1 ? 126 : 127;
  return row == HP75_LCD_UNDERLINE_ROW && (c & 0x80) ? 0x1f : hp75_lcd_font[c & 0x7f][row];
}
/* The dots the LCD shows now, a row of 5 (bit 4 at the left) per cell and
   row, without the cursor: for tests (tests/hp75_app.c). */
bool np_hp75_lcd_dots(np_app *a, uint8_t dots[HP75_LCD_CHARS][HP75_LCD_ROWS]) {
  if (!np_is_hp75(a))
    return false;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  d.cursor = -1;
  for (int cell = 0; cell < HP75_LCD_CHARS; cell++)
    for (int row = 0; row < HP75_LCD_ROWS; row++)
      dots[cell][row] = hp75_row(&d, cell, row, false);
  return true;
}
int np_hp75_lcd_cursor(np_app *a, uint8_t dots[HP75_LCD_ROWS]) {
  if (!np_is_hp75(a))
    return -1;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  if (d.cursor < 0 || d.cursor >= HP75_LCD_CHARS)
    return -1;
  for (int row = 0; row < HP75_LCD_ROWS; row++)
    dots[row] = hp75_row(&d, d.cursor, row, true);
  return d.cursor;
}
const np_hp75_size np_hp75_screen_sizes[] = {{40, 25}, {80, 25}, {80, 43}, {80, 50}, {80, 60}};
const unsigned np_hp75_screen_size_count = sizeof np_hp75_screen_sizes / sizeof np_hp75_screen_sizes[0];
bool np_hp75_large_screen(const np_app *a) {
#ifdef NP_LITE_CORE
  (void)a;
  return false;
#else
  return np_is_hp75(a) && a->kml && a->kml->terminal_cols > 0;
#endif
}
void np_hp75_screen_size(const np_app *a, int *cols, int *rows) {
  bool own = !a || a->hp75_cols <= 0 || a->hp75_rows <= 0;
  *cols = own ? (a && a->kml ? a->kml->terminal_cols : 0) : a->hp75_cols;
  *rows = own ? (a && a->kml ? a->kml->terminal_rows : 0) : a->hp75_rows;
}
static int hp75_hint_rows(const np_app *a) { return a->hp75_hints ? 2 : 0; }
/* the video interface's rows: all but the hints and the HP-75's own line */
static void hp75_screen_apply(np_app *a, bool create) {
  int cols, rows;
  np_hp75_screen_size(a, &cols, &rows);
  int video_rows = rows - 1 - hp75_hint_rows(a);
  if (video_rows < 1)
    video_rows = 1;
  bool running = sim_running(a->sim);
  sim_stop(a->sim);
  if (create)
    capricorn_large_screen(a->sim, cols, video_rows);
  else
    capricorn_large_screen_resize(a->sim, cols, video_rows);
  if (running)
    sim_start(a->sim);
  a->dirty = true;
}
/* A restored state brings the grid and hints it was saved with (the video
   interface's rows are the grid's less 1, or less 3 with the hints; no two
   choices give the same rows): keep them as the choice, or else put the
   chosen grid back. */
static void hp75_screen_adopt(np_app *a, int video_cols, int video_rows) {
  for (int i = -1; i < (int)np_hp75_screen_size_count; i++) {
    np_hp75_size z = i < 0 ? (np_hp75_size){a->kml->terminal_cols, a->kml->terminal_rows}
                           : np_hp75_screen_sizes[i];
    if (z.cols != video_cols || (video_rows != z.rows - 1 && video_rows != z.rows - 3))
      continue;
    bool face = z.cols == a->kml->terminal_cols && z.rows == a->kml->terminal_rows;
    a->hp75_cols = face ? 0 : z.cols;
    a->hp75_rows = face ? 0 : z.rows;
    a->hp75_hints = video_rows == z.rows - 3;
    a->dirty = true;
    return;
  }
  hp75_screen_apply(a, false);
}
bool np_hp75_set_screen_size(np_app *a, int cols, int rows) {
  if (!np_hp75_large_screen(a))
    return false;
  bool known = cols <= 0 || rows <= 0;
  for (unsigned i = 0; i < np_hp75_screen_size_count && !known; i++)
    known = np_hp75_screen_sizes[i].cols == cols && np_hp75_screen_sizes[i].rows == rows;
  if (!known)
    return false;
  if (cols == a->kml->terminal_cols && rows == a->kml->terminal_rows)
    cols = rows = 0;   /* the face's own: the face's grid */
  a->hp75_cols = cols > 0 && rows > 0 ? cols : 0;
  a->hp75_rows = cols > 0 && rows > 0 ? rows : 0;
  hp75_screen_apply(a, false);
  return true;
}
int np_hp75_screen_choice(const np_app *a) {
  if (!np_hp75_large_screen(a))
    return -1;
  int cols, rows;
  np_hp75_screen_size(a, &cols, &rows);
  for (unsigned i = 0; i < np_hp75_screen_size_count; i++)
    if (np_hp75_screen_sizes[i].cols == cols && np_hp75_screen_sizes[i].rows == rows)
      return (int)i + 1;
  return 0;
}
/* the devices on the loop (np_peripherals_bind, with the simulator stopped) */
void np_hp75_hpil_apply(np_app *a) {
  if (!np_is_hp75(a)) return;
  const np_hp75_hpil *h = &a->hp75_hpil;
  /* the paper is the HP-IL printer's while it is on the loop */
  a->printer_chip = h->devices & NP_HP75_PRINTER ? a->hpil_chip : NULL;
  a->paper_revision++;
  /* Claim the files a device writes first, then release the old claims: a
     device that stays on the loop keeps its claim (claims on one file are
     counted). A device whose file another process holds stays off the loop. */
  np_claim *disc_claim[2] = {NULL, NULL}, *dos_claim = NULL;
  unsigned on = h->devices, refused = 0;
  static const unsigned disc_bit[2] = {NP_HP75_DISC, NP_HP75_DISC2};
  for (int i = 0; i < 2; i++)
    if ((on & disc_bit[i]) && h->disc[i][0] && !h->read_only[i] &&
        !(disc_claim[i] = np_claim_file(h->disc[i])))
      refused |= disc_bit[i];
  /* Old settings can give DOSLINK a protected image. Claims alone do not
     rule this out: they are shared in this process and readers need none. */
  if ((on & NP_HP75_DOSLINK) && h->dos_out[0] &&
      (np_same_file(h->dos_out, h->disc[0]) || np_same_file(h->dos_out, h->disc[1]) ||
       np_same_file(h->dos_out, h->dos_in) || !(dos_claim = np_claim_file(h->dos_out))))
    refused |= NP_HP75_DOSLINK;
  hp75_claims_release(a);
  a->hp75_disc_claim[0] = disc_claim[0];
  a->hp75_disc_claim[1] = disc_claim[1];
  a->hp75_dos_claim = dos_claim;
  a->hp75_refused = refused;
  on &= ~refused;
  capricorn_hpil_config c = {
      .disc_on = {(on & NP_HP75_DISC) != 0, (on & NP_HP75_DISC2) != 0},
      .disc = {h->disc[0], h->disc[1]},
      .disc_read_only = {h->read_only[0], h->read_only[1]},
      .printer = (on & NP_HP75_PRINTER) != 0,
      .doslink = (on & NP_HP75_DOSLINK) != 0,
      .dos_in = h->dos_in,
      .dos_out = h->dos_out};
  capricorn_hpil_devices(a->sim, &c);
}
unsigned np_hp75_hpil_refused(const np_app *a) { return a ? a->hp75_refused : 0; }
uint64_t np_hp75_disc_stamp(const np_app *a, unsigned drive) {
  const capricorn_reg_t *r = np_is_hp75(a) ? capricorn_reg(a->sim) : NULL;
  if (!r || drive >= 2 || !r->disc_on[drive]) return 1;
  /* A partial record can sit between frames. The ROM returning to its
     prompt clears may_have_written. Also let the last frames settle. */
  uint64_t last = r->disc_used[drive];
  if (r->disc[drive].used || r->disc[drive].may_have_written ||
      (last && (sim_get_cycle_count(a->sim) + 1 - last) * r->cycle_seconds < .2))
    return 0;
  return last + 1;
}
static void hp75_claims_release(np_app *a) {
  np_claim_release(a->hp75_disc_claim[0]);
  np_claim_release(a->hp75_disc_claim[1]);
  np_claim_release(a->hp75_dos_claim);
  a->hp75_disc_claim[0] = a->hp75_disc_claim[1] = a->hp75_dos_claim = NULL;
  a->hp75_refused = 0;
}
void np_hp75_set_hpil(np_app *a, const np_hp75_hpil *h) {
  if (!a || !h) return;
  a->hp75_hpil = *h;
  a->hp75_hpil.devices &= NP_HP75_DISC | NP_HP75_PRINTER | NP_HP75_DOSLINK | NP_HP75_DISC2;
  if (!np_is_hp75(a)) return;
  bool running = sim_running(a->sim);
  sim_stop(a->sim);
  np_hp75_hpil_apply(a);
  if (running) sim_start(a->sim);
}
void np_hp75_get_hpil(const np_app *a, np_hp75_hpil *h) {
  if (h) *h = a ? a->hp75_hpil : hp75_default_hpil;
}
unsigned np_hp75_hpil_devices(const np_app *a) { return a ? a->hp75_hpil.devices : 0; }
void np_hp75_hpil_defaults(const np_hp75_hpil *h) {
  if (h) hp75_default_hpil = *h;
  else memset(&hp75_default_hpil, 0, sizeof hp75_default_hpil);
}
bool np_hp75_doslink_error(np_app *a) {
  capricorn_reg_t *r = np_is_hp75(a) ? capricorn_reg(a->sim) : NULL;
  if (!r || !r->doslink.output_error) return false;
  r->doslink.output_error = false;
  return true;
}
void np_hp75_doslink_clear(np_app *a) {
  if (!np_is_hp75(a)) return;
  bool running = sim_running(a->sim);
  sim_stop(a->sim);
  capricorn_doslink_clear(a->sim);
  if (running) sim_start(a->sim);
}
/* The Large Screen's font (hp75_screen_fonts.h), the same for every window
   and remembered by the frontends by its name */
static int hp75_font = NP_HP75_FONT_DEFAULT;
int np_hp75_screen_font(void) { return hp75_font; }
void np_hp75_set_screen_font(np_app *a, int font) {
  if (font < 0 || font >= NP_HP75_FONT_COUNT)
    return;
  hp75_font = font;
  if (a)
    a->dirty = true;
}
bool np_hp75_key_hints(const np_app *a) { return a && a->hp75_hints; }
void np_hp75_set_key_hints(np_app *a, bool on) {
  if (!a || a->hp75_hints == on)
    return;
  a->hp75_hints = on;
  if (np_hp75_large_screen(a))
    hp75_screen_apply(a, false);
}
/* Windows and Qt reserve F12 for turbo, even with Shift. */
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(NP_LITE_CORE)
#define HP75_F12_TURBO
#endif
/* The Large Screen (a face with "terminal COLS ROWS", keymap.md): the HP-IL
   video interface's rows in the display rectangle, the key hints when shown,
   then the HP-75's own line with its lit annunciators by name, in the LCD's
   colors. The glass is a monitor's, whatever the face's display colors. */
static void hp75_paint_screen(np_app *a, const hp75_display_t *d, uint32_t bg, uint32_t fg,
                              bool blink_on) {
  kml_t *k = a->kml;
  int cols, rows;
  np_hp75_screen_size(a, &cols, &rows);
  const np_ilvideo *v = capricorn_video(a->sim);
  int video_rows = rows - 1 - hp75_hint_rows(a);
  if (v && (v->host_cols != cols || v->host_rows != (video_rows < 1 ? 1 : video_rows))) {
    hp75_screen_adopt(a, v->host_cols, v->host_rows);
    np_hp75_screen_size(a, &cols, &rows);
  }
  char text[TERMINAL_MAX_COLS] = {0};
  int n = HP75_LCD_CHARS < cols ? HP75_LCD_CHARS : cols;
  memset(text, ' ', sizeof text);
  memcpy(text, d->lcd, (size_t)n);
  static const char *const names[5] = {"", "BATT", "ERROR", "PRGM", "APPT"};
  static const uint8_t bits[5] = {0, 8, 4, 2, 1};
  int at = HP75_LCD_CHARS + 2;
  for (int i = 1; i <= 4; i++)
    if (d->annunciators & bits[i]) {
      int len = (int)strlen(names[i]);
      if (at + len > cols) break;
      memcpy(text + at, names[i], (size_t)len);
      at += len + 1;
    }
  static const char *const wide[2] = {
    "F1 ATTN  F2 TIME  F3 APPT  F4 EDIT  F5 FETCH  F6 CLR  F7 SHIFT I/R  F8 RUN",
#ifdef HP75_F12_TURBO
    "Shift+F1 OFF  Shift+F5 CMDS  Shift+F8 SST  F9-F11 CTL A-C  Ctrl+Bksp -LINE"};
#else
    "Shift+F1 OFF  Shift+F5 CMDS  Shift+F8 SST  F9-F12 CTL A-D  Ctrl+Bksp -LINE"};
#endif
  static const char *const narrow[2] = {
    "F1 ATTN F2 TIME F4 EDIT F5 FETCH F8 RUN",
    "Shift+F8 SST  Ins I/R  Ctrl+Bksp -LINE"};
  const char *const *hints = cols >= 80 ? wide : narrow;
  np_ilvideo_line line = {text, cols, d->cursor, d->cursor_type == 1, hp75_lcd_font,
                          hp75_hint_rows(a), {hints[0], hints[1]}};
  np_ilvideo_font font = {
      hp75_font == NP_HP75_FONT_SPLEEN     ? NP_ILVIDEO_SPLEEN
      : hp75_font == NP_HP75_FONT_TERMINAL ? NP_ILVIDEO_TERMINUS
      : hp75_font == NP_HP75_FONT_LCD      ? NP_ILVIDEO_LCD
                                           : NP_ILVIDEO_OUTLINE,
      np_hp75_screen_outline, (void *)(intptr_t)hp75_font};
  np_ilvideo_canvas c = {a->pixels, a->width, a->width, a->height,
                         k->display_offset.x, k->display_offset.y,
                         k->display_size.width, k->display_size.height,
                         cols, rows,
                         0xff191a1eu, 0xffe7dcc2u, bg | 0xff000000u, fg | 0xff000000u, &font};
  np_ilvideo_paint(&c, v ? &v->screen : NULL, &line, blink_on);
}
void np_hp75_screen_sync(np_app *a) {
  if (!np_hp75_large_screen(a))
    return;
  hp75_screen_apply(a, true);
  a->hp75_auto_display = 0;
  a->hp75_still = 0;
}
/* Keep a one-pixel gap once the pitch reaches three pixels. Between two
   and three the dot stays two pixels wide and the gap opens gradually. */
static int hp75_gap(int span, int dots) {
  return span <= 2 * dots ? 0 : span >= 3 * dots ? dots : span - 2 * dots;
}

/* As in np_dm_paint, use exact areas in units of 1/192 by 1/9 pixel.
   At small sizes several dots can share a pixel. Add their contributions
   before rounding the color, one scan line at a time. */
static void hp75_paint_lcd(np_app *a, const hp75_display_t *d, np_face_box box,
                           uint32_t fg, bool blink_on) {
  enum { cols = 6 * HP75_LCD_CHARS, rows = HP75_LCD_ROWS, whole = cols * rows };
  if (box.w < 1 || box.h < 1 || box.w > NP_FACE_MAX_SIZE) return;
  int gx = hp75_gap(box.w, cols), gy = hp75_gap(box.h, rows);
  uint16_t area[NP_FACE_MAX_SIZE];
  for (int y = 0; y < box.h; y++) {
    if ((unsigned)(box.y + y) >= (unsigned)a->height) continue;
    memset(area, 0, box.w * sizeof *area);
    int top = y * rows, bottom = top + rows;
    for (int row = top / box.h; row * box.h < bottom; row++) {
      int y0 = row * box.h, y1 = y0 + box.h - gy;
      int dy = (y1 < bottom ? y1 : bottom) - (y0 > top ? y0 : top);
      if (dy <= 0) continue;
      for (int cell = 0; cell < HP75_LCD_CHARS; cell++) {
        unsigned bits = hp75_row(d, cell, row, blink_on);
        for (int col = cell * 6 + 4; bits; col--, bits >>= 1) {
          if (!(bits & 1)) continue;
          int left = col * box.w, right = left + box.w - gx;
          for (int x = left / cols; x * cols < right; x++) {
            int x0 = x * cols, x1 = x0 + cols;
            int dx = (x1 < right ? x1 : right) - (x0 > left ? x0 : left);
            area[x] += dx * dy;
          }
        }
      }
    }
    for (int x = 0; x < box.w; x++) {
      unsigned ink = area[x];
      if (!ink || (unsigned)(box.x + x) >= (unsigned)a->width) continue;
      uint32_t *p = &a->pixels[(box.y + y) * a->width + box.x + x];
      uint32_t color = fg;
      if (ink < whole) {
        uint32_t bg = *p;
        color = 0xff000000u;
        for (int s = 0; s < 24; s += 8)
          color |= (((fg >> s & 255) * ink + (bg >> s & 255) * (whole - ink) + whole / 2) / whole) << s;
      }
      *p = color;
    }
  }
}
static void hp75_paint(np_app *a, uint32_t bg, uint32_t fg) {
  kml_t *k = a->kml;
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  if (np_hp75_large_screen(a)) {
    hp75_paint_screen(a, &d, bg, fg, hp75_blink_half() == 0);
    return;
  }
  np_face_box box = a->dm_matrix;
  if (box.w <= 0 || box.h <= 0) {
    if (!a->face && k->matrix_cols > 0 && k->matrix_size.width > 0)
      box = (np_face_box){k->display_offset.x, k->display_offset.y,
                          k->matrix_size.width, k->matrix_size.height};
    else
      box = (np_face_box){k->display_offset.x, k->display_offset.y,
                          k->display_size.width, k->display_size.height};
  }
  hp75_paint_lcd(a, &d, box, fg, hp75_blink_half() == 0);
  static const uint8_t ann_bit[5] = {0, 8, 4, 2, 1};
  for (int n = 1; n <= 4; n++) {
    kml_annunciator_t *an = k->annunciator[n];
    if (!(d.annunciators & ann_bit[n]))
      continue;
    if (a->face && np_face_matrix_annunciator(a, n, fg))
      continue;
    if (!an || !a->ann)
      continue;
    for (int y = 0; y < an->size.height; y++)
      for (int x = 0; x < an->size.width; x++) {
        int sx = an->offset.x + x, sy = an->offset.y + y;
        if (sx >= a->aw || sy >= a->ah || sx < 0 || sy < 0)
          continue;
        uint32_t c = a->ann[sy * a->aw + sx];
        if (!(c >> 24) || (!a->face && (c & 0xffffff) >= 0x808080))
          continue;
        int px = k->display_offset.x + sx, py = k->display_offset.y + sy;
        if (px >= a->width || py >= a->height)
          continue;
        uint32_t *p = &a->pixels[py * a->width + px], al = c >> 24, out = 0xff000000u;
        for (int sh = 0; sh < 24; sh += 8)
          out |= ((((fg >> sh) & 255) * al + ((*p >> sh) & 255) * (255 - al) + 127) / 255) << sh;
        *p = out;
      }
  }
}
/* A key on the PC keyboard, as Emu75/DOS maps it (USERPC.C readkey): the
   HP-75 key-buffer code, or 0. */
static int hp75_host_code(int key) {
  switch (key) {
  case NP_HOST_TAB: return 0x8e;
  case NP_HOST_BACKTAB: return 0xae;
  case 5: return 0x83;            /* Ctrl+E: EDIT */
  case 6: return 0x89;            /* Ctrl+F: FETCH */
  case 10: return 0xc9;           /* Ctrl+Enter: CMDS */
  case 18: return 0x8d;           /* Ctrl+R: RUN */
  case 20: return 0xad;           /* Ctrl+T: SST */
  case NP_HOST_ESC: return 0x80;  /* ATTN */
  case NP_HOST_BACKSPACE: return 8;
  case NP_HOST_ENTER: return 13;
  case NP_HOST_DELETE: return 0x8a;     /* -CHAR */
  case NP_HOST_F1: return 0x80;         /* ATTN */
  case NP_HOST_F1 + 1: return 0x81;     /* TIME */
  case NP_HOST_F1 + 2: return 0x82;     /* APPT */
  case NP_HOST_F1 + 3: return 0x83;     /* EDIT */
  case NP_HOST_F1 + 4: return 0x89;     /* FETCH */
  case NP_HOST_F1 + 5: return 0x8b;     /* CLR */
  case NP_HOST_F1 + 6: return 0xa8;     /* SHIFT I/R */
  case NP_HOST_F1 + 7: return 0x8d;     /* RUN */
  case NP_HOST_F1 + 8: return 0x01;     /* CTL A */
  case NP_HOST_F1 + 9: return 0x02;     /* CTL B */
  case NP_HOST_F1 + 10: return 0x03;    /* CTL C */
  case NP_HOST_F1 + 11: return 0x04;    /* CTL D */
  case NP_HOST_LEFT: return 0x86;
  case NP_HOST_RIGHT: return 0x87;
  case NP_HOST_UP: return 0x84;
  case NP_HOST_DOWN: return 0x85;
  case NP_HOST_HOME: return 0xa6;       /* SHIFT left */
  case NP_HOST_END: return 0xa7;        /* SHIFT right */
  case NP_HOST_PAGE_UP: return 0xa4;    /* SHIFT up */
  case NP_HOST_PAGE_DOWN: return 0xa5;  /* SHIFT down */
  case NP_HOST_INSERT: return 0x88;     /* I/R */
  case NP_HOST_CTRL_BACKSPACE:          /* -LINE */
  case NP_HOST_CTRL_DELETE: return 0xaa;
  case NP_HOST_SHIFT_F1: return 0xa0;      /* OFF */
  case NP_HOST_SHIFT_F1 + 1: return 0xa1;  /* SHIFT TIME */
  case NP_HOST_SHIFT_F1 + 2: return 0xa2;  /* SHIFT APPT */
  case NP_HOST_SHIFT_F1 + 3: return 0xa3;  /* SHIFT EDIT */
  case NP_HOST_SHIFT_F1 + 4: return 0xc9;  /* CMDS (CTL FETCH) */
  case NP_HOST_SHIFT_F1 + 5: return 0xcb;  /* CTL CLR: clear the screen */
  case NP_HOST_SHIFT_F1 + 6: return 0xc8;  /* CTL I/R */
  case NP_HOST_SHIFT_F1 + 7: return 0xad;  /* SST (SHIFT RUN) */
  case NP_HOST_SHIFT_F1 + 8: return 0x0e;  /* CTL N */
  case NP_HOST_SHIFT_F1 + 9: return 0x0f;  /* CTL O */
  case NP_HOST_SHIFT_F1 + 10: return 0x10; /* CTL P */
  case NP_HOST_SHIFT_F1 + 11: return 0x11; /* CTL Q */
  }
  return key >= 32 && key < 127 ? key : 0;
}
/* The face key that types each HP-75 key-buffer code, and the modifier
   held with it: (1 SHIFT, 2 CTL) << 8 | matrix code (keymap.md), 0 for a
   code no key types. Read from the system ROM's own key translation
   (tests/hp75_app.c checks it against the ROM): its table at 0x034B maps a
   matrix code to a function code (0x80 up; SHIFT adds 0x20 and CTL 0x40, as
   TRKEY at 0x02A6 does), a lower-case letter (SHIFT the capital, CTL the
   control code) or an entry of three codes at 0x03CB (plain, SHIFT, CTL);
   a code two keys type is given to the one with fewer modifiers. */
static const uint16_t hp75_face_keys[256] = {
  [0x00] = 0x207, [0x01] = 0x243, [0x02] = 0x231, [0x03] = 0x237, [0x04] = 0x247, [0x05] = 0x25b,
  [0x06] = 0x24f, [0x07] = 0x241, [0x08] = 0x027, [0x09] = 0x255, [0x0a] = 0x245, [0x0b] = 0x24d,
  [0x0c] = 0x218, [0x0d] = 0x017, [0x0e] = 0x239, [0x0f] = 0x25d, [0x10] = 0x228, [0x11] = 0x258,
  [0x12] = 0x257, [0x13] = 0x24b, [0x14] = 0x25f, [0x15] = 0x259, [0x16] = 0x23f, [0x17] = 0x253,
  [0x18] = 0x23b, [0x19] = 0x251, [0x1a] = 0x233, [0x1b] = 0x227, [0x1c] = 0x22f, [0x1d] = 0x21b,
  [0x1e] = 0x213, [0x1f] = 0x265, [0x20] = 0x007, [0x21] = 0x168, [0x22] = 0x163, [0x23] = 0x16b,
  [0x24] = 0x167, [0x25] = 0x16f, [0x26] = 0x161, [0x27] = 0x169, [0x28] = 0x165, [0x29] = 0x16d,
  [0x2a] = 0x023, [0x2b] = 0x02f, [0x2c] = 0x03d, [0x2d] = 0x021, [0x2e] = 0x008, [0x2f] = 0x003,
  [0x30] = 0x029, [0x31] = 0x068, [0x32] = 0x063, [0x33] = 0x06b, [0x34] = 0x067, [0x35] = 0x06f,
  [0x36] = 0x061, [0x37] = 0x069, [0x38] = 0x065, [0x39] = 0x06d, [0x3a] = 0x113, [0x3b] = 0x013,
  [0x3c] = 0x13d, [0x3d] = 0x01b, [0x3e] = 0x108, [0x3f] = 0x103, [0x40] = 0x12f, [0x41] = 0x143,
  [0x42] = 0x131, [0x43] = 0x137, [0x44] = 0x147, [0x45] = 0x15b, [0x46] = 0x14f, [0x47] = 0x141,
  [0x48] = 0x149, [0x49] = 0x155, [0x4a] = 0x145, [0x4b] = 0x14d, [0x4c] = 0x118, [0x4d] = 0x135,
  [0x4e] = 0x139, [0x4f] = 0x15d, [0x50] = 0x128, [0x51] = 0x158, [0x52] = 0x157, [0x53] = 0x14b,
  [0x54] = 0x15f, [0x55] = 0x159, [0x56] = 0x13f, [0x57] = 0x153, [0x58] = 0x13b, [0x59] = 0x151,
  [0x5a] = 0x133, [0x5b] = 0x129, [0x5c] = 0x203, [0x5d] = 0x121, [0x5e] = 0x123, [0x5f] = 0x221,
  [0x60] = 0x269, [0x61] = 0x043, [0x62] = 0x031, [0x63] = 0x037, [0x64] = 0x047, [0x65] = 0x05b,
  [0x66] = 0x04f, [0x67] = 0x041, [0x68] = 0x049, [0x69] = 0x055, [0x6a] = 0x045, [0x6b] = 0x04d,
  [0x6c] = 0x018, [0x6d] = 0x035, [0x6e] = 0x039, [0x6f] = 0x05d, [0x70] = 0x028, [0x71] = 0x058,
  [0x72] = 0x057, [0x73] = 0x04b, [0x74] = 0x05f, [0x75] = 0x059, [0x76] = 0x03f, [0x77] = 0x053,
  [0x78] = 0x03b, [0x79] = 0x051, [0x7a] = 0x033, [0x7b] = 0x23d, [0x7c] = 0x11b, [0x7d] = 0x208,
  [0x7e] = 0x223, [0x7f] = 0x26d, [0x80] = 0x070, [0x81] = 0x078, [0x82] = 0x073, [0x83] = 0x07b,
  [0x84] = 0x077, [0x85] = 0x07f, [0x86] = 0x071, [0x87] = 0x079, [0x88] = 0x075, [0x89] = 0x07d,
  [0x8a] = 0x02d, [0x8b] = 0x025, [0x8c] = 0x048, [0x8d] = 0x00b, [0x8e] = 0x02b, [0xa0] = 0x170,
  [0xa1] = 0x178, [0xa2] = 0x173, [0xa3] = 0x17b, [0xa4] = 0x177, [0xa5] = 0x17f, [0xa6] = 0x171,
  [0xa7] = 0x179, [0xa8] = 0x175, [0xa9] = 0x17d, [0xaa] = 0x12d, [0xab] = 0x125, [0xac] = 0x148,
  [0xad] = 0x10b, [0xae] = 0x12b, [0xb0] = 0x229, [0xb1] = 0x268, [0xb2] = 0x263, [0xb3] = 0x26b,
  [0xb4] = 0x267, [0xb5] = 0x26f, [0xb6] = 0x261, [0xc0] = 0x270, [0xc1] = 0x278, [0xc2] = 0x273,
  [0xc3] = 0x27b, [0xc4] = 0x277, [0xc5] = 0x27f, [0xc6] = 0x271, [0xc7] = 0x279, [0xc8] = 0x275,
  [0xc9] = 0x27d, [0xca] = 0x22d, [0xcb] = 0x225, [0xcc] = 0x248, [0xcd] = 0x20b, [0xce] = 0x22b,
};
int np_hp75_face_key(int code) { return code >= 0 && code < 256 ? hp75_face_keys[code] : 0; }
/* Keys typed on the PC show pressed on the face while they are held, as on
   the other calculators: the key that types the character,
   and SHIFT or CTL when the character needs it (a letter's case is the
   HP-75's LOCK, not a key). The HP-75 still takes the character through
   its key buffer, as Emu75's keyboard gives it. */
/* The PC's Shift, Ctrl and Caps Lock on their own: Shift
   and Ctrl hold the HP-75's SHIFT and CTL while they are down, so a face key
   clicked meanwhile takes them, as on the HP-75. Caps Lock follows the PC's
   own: turned on it presses SHIFT LOCK, which locks the letters the face's
   keys type in capitals; turned off, LOCK, which unlocks them (the ROM's
   LOCK is not a toggle). A character typed on the PC still goes in as
   typed, in the PC's case (Emu75). */
static int hp75_modifier_key(int key) {
  return key == NP_HOST_SHIFT ? HP75_KEY_SHIFT : key == NP_HOST_CTRL ? HP75_KEY_CTL
         : key == NP_HOST_CAPS_LOCK || key == NP_HOST_CAPS_LOCK_OFF ? HP75_KEY_LOCK : 0;
}
static void hp75_held_sync(np_app *a) {
  bool shift = false, ctl = false;
  for (unsigned i = 0; i < a->hp75_typed_count; i++)
    if (a->hp75_typed[i].modifier) {
      shift |= a->hp75_typed[i].keys[0] == HP75_KEY_SHIFT;
      ctl |= a->hp75_typed[i].keys[0] == HP75_KEY_CTL;
    }
  for (unsigned i = 0; i < a->held_input_count; i++) {   /* on the face */
    ctl |= a->held_input[i].key == HP75_KEY_CTL;
    shift |= a->held_input[i].key == HP75_KEY_SHIFT || a->held_input[i].key == HP75_KEY_SHIFT_R;
  }
  capricorn_hold(a->sim, shift, ctl);
}
static void hp75_typed_drop(np_app *a, int source) {
  for (unsigned i = 0; i < a->hp75_typed_count;)
    if (a->hp75_typed[i].source == source) {
      a->hp75_typed[i] = a->hp75_typed[--a->hp75_typed_count];
      a->dirty = true;
    } else
      i++;
  hp75_held_sync(a);
}
static void hp75_modifier(np_app *a, int source, int host, bool down) {
  int key = hp75_modifier_key(host);
  bool caps_on = host == NP_HOST_CAPS_LOCK;
  if (!down) {
    hp75_typed_drop(a, source);
    return;
  }
  for (unsigned i = 0; i < a->hp75_typed_count; i++)
    if (a->hp75_typed[i].source == source)
      return;   /* the PC's auto-repeat */
  if (a->hp75_typed_count >= sizeof a->hp75_typed / sizeof a->hp75_typed[0])
    return;
  a->hp75_typed[a->hp75_typed_count].source = source;
  a->hp75_typed[a->hp75_typed_count].keys[0] = key;
  a->hp75_typed[a->hp75_typed_count].keys[1] =
      key == HP75_KEY_SHIFT ? HP75_KEY_SHIFT_R : caps_on ? HP75_KEY_SHIFT : -1;
  a->hp75_typed[a->hp75_typed_count++].modifier = true;
  if (key == HP75_KEY_LOCK)
    capricorn_press(a->sim, HP75_KEY_LOCK, caps_on, false);
  hp75_held_sync(a);
  a->dirty = true;
}
static void hp75_typed_hold(np_app *a, int source, int code) {
  hp75_typed_drop(a, source);
  int face = np_hp75_face_key(code);
  if (!face || a->hp75_typed_count >= sizeof a->hp75_typed / sizeof a->hp75_typed[0])
    return;
  int mod = face >> 8, key = face & 0x7f;
  bool letter = (code >= 'a' && code <= 'z') || (code >= 'A' && code <= 'Z');
  a->hp75_typed[a->hp75_typed_count].source = source;
  a->hp75_typed[a->hp75_typed_count].keys[0] = key;
  a->hp75_typed[a->hp75_typed_count].modifier = false;
  a->hp75_typed[a->hp75_typed_count++].keys[1] =
      letter ? -1 : mod == 1 ? HP75_KEY_SHIFT : mod == 2 ? HP75_KEY_CTL : -1;
  a->dirty = true;
}
static bool hp75_typed_held(const np_app *a, int keycode) {
  for (unsigned i = 0; i < a->hp75_typed_count; i++)
    if (a->hp75_typed[i].keys[0] == keycode || a->hp75_typed[i].keys[1] == keycode)
      return true;
  return false;
}
static bool hp75_type(np_app *a, int source, int key, bool down) {
  if (!np_is_hp75(a))
    return false;
  int modifier = hp75_modifier_key(key);
  if (modifier) {   /* its release, with or without the key, drops the source */
    hp75_modifier(a, source, key, down);
    return true;
  }
  if (down) {
    int code = hp75_host_code(key);
    if (code) {
      bool repeat = false;
      for (unsigned i = 0; i < a->hp75_typed_count; i++) repeat |= a->hp75_typed[i].source == source;
      capricorn_cold_start_done(a->sim);   /* the user answers the prompt */
      hp75_key_time(a, repeat ? source : 0);
      capricorn_type(a->sim, code);
    }
    hp75_typed_hold(a, source, code);
    a->dirty = true;
  } else {
    capricorn_key_up(a->sim, source);
    hp75_typed_drop(a, source);
  }
  return true;
}

/* Help > Keyboard: for a model with a keymaps.txt layout,
   that layout; for the HP-75C, what its input really does: the PC keys of
   hp75_host_code, each with the HP-75 key it types (hp75_face_keys). A
   KML skin of another model without a layout keeps the general note. */
static const char *const hp75_key_names[0x80] = {
  [0x70] = "ATTN",
  [0x78] = "TIME",
  [0x73] = "APPT",
  [0x7b] = "EDIT",
  [0x77] = "↑",
  [0x7f] = "↓",
  [0x71] = "←",
  [0x79] = "→",
  [0x75] = "I/R",
  [0x7d] = "FET",
  [0x2d] = "DEL",
  [0x25] = "CLR",
  [0x0b] = "RUN",
  [0x2b] = "TAB",
  [0x27] = "BACK",
  [0x17] = "RTN",
  [0x07] = "SPACE",
  [0x29] = "0",
  [0x68] = "1",
  [0x63] = "2",
  [0x6b] = "3",
  [0x67] = "4",
  [0x6f] = "5",
  [0x61] = "6",
  [0x69] = "7",
  [0x65] = "8",
  [0x6d] = "9",
  [0x23] = "*",
  [0x2f] = "+",
  [0x3d] = ",",
  [0x21] = "−",
  [0x08] = ".",
  [0x03] = "/",
  [0x13] = ";",
  [0x1b] = "=",
  [0x43] = "A",
  [0x31] = "B",
  [0x37] = "C",
  [0x47] = "D",
  [0x5b] = "E",
  [0x4f] = "F",
  [0x41] = "G",
  [0x49] = "H",
  [0x55] = "I",
  [0x45] = "J",
  [0x4d] = "K",
  [0x18] = "L",
  [0x35] = "M",
  [0x39] = "N",
  [0x5d] = "O",
  [0x28] = "P",
  [0x58] = "Q",
  [0x57] = "R",
  [0x4b] = "S",
  [0x5f] = "T",
  [0x59] = "U",
  [0x3f] = "V",
  [0x53] = "W",
  [0x3b] = "X",
  [0x51] = "Y",
  [0x33] = "Z"};
static const char *hp75_code_alias(int code) {
  switch (code) {
  case 0x8a: return "-CHAR";
  case 0xa0: return "OFF";
  case 0xaa: return "-LINE";
  case 0xad: return "SST";
  case 0xc9: return "CMDS";
  case 0x1b: return "ESC";
  }
  return NULL;
}
static void hp75_host_name(int host, char *out, size_t size) {
  static const struct { int host; const char *name; } named[] = {
    {NP_HOST_TAB, "Tab"}, {NP_HOST_BACKTAB, "Shift+Tab"}, {5, "Ctrl+E"}, {6, "Ctrl+F"},
    {10, "Ctrl+Enter"}, {18, "Ctrl+R"}, {20, "Ctrl+T"}, {NP_HOST_ESC, "Esc"},
    {NP_HOST_BACKSPACE, "Backspace"}, {NP_HOST_ENTER, "Enter"}, {NP_HOST_DELETE, "Delete"},
    {NP_HOST_LEFT, "Left"}, {NP_HOST_RIGHT, "Right"}, {NP_HOST_UP, "Up"}, {NP_HOST_DOWN, "Down"},
    {NP_HOST_HOME, "Home"}, {NP_HOST_END, "End"}, {NP_HOST_PAGE_UP, "PgUp"},
    {NP_HOST_PAGE_DOWN, "PgDn"}, {NP_HOST_INSERT, "Insert"},
    {NP_HOST_CTRL_BACKSPACE, "Ctrl+Backspace"}, {NP_HOST_CTRL_DELETE, "Ctrl+Delete"}};
  for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++)
    if (named[i].host == host) {
      snprintf(out, size, "%s", named[i].name);
      return;
    }
  if (host >= NP_HOST_F1 && host <= NP_HOST_F12)
    snprintf(out, size, "F%d", host - NP_HOST_F1 + 1);
  else if (host >= NP_HOST_SHIFT_F1 && host <= NP_HOST_SHIFT_F12)
    snprintf(out, size, "Shift+F%d", host - NP_HOST_SHIFT_F1 + 1);
  else
    snprintf(out, size, "#%d", host);
}
/* the HP-75 key, with its modifier, that types CODE: "SHIFT ATTN (OFF)" */
static void hp75_code_legend(int code, char *out, size_t size) {
  int face = np_hp75_face_key(code);
  const char *key = face ? hp75_key_names[face & 0x7f] : NULL;
  const char *alias = hp75_code_alias(code);
  snprintf(out, size, "%s%s%s%s%s", face >> 8 == 1 ? "SHIFT " : face >> 8 == 2 ? "CTL " : "",
           key ? key : "?", alias ? " (" : "", alias ? alias : "", alias ? ")" : "");
}
/* Emu75's PC keys (hp75_host_code), in Help > Keyboard's order */
static const int hp75_hosts[] = {
  NP_HOST_F1, NP_HOST_ESC, NP_HOST_F1 + 1, NP_HOST_F1 + 2, NP_HOST_F1 + 3, 5, NP_HOST_UP,
  NP_HOST_DOWN, NP_HOST_LEFT, NP_HOST_RIGHT, NP_HOST_INSERT, NP_HOST_F1 + 4, 6,
  NP_HOST_DELETE, NP_HOST_F1 + 5, NP_HOST_F1 + 7, 18, NP_HOST_TAB, NP_HOST_BACKSPACE,
  NP_HOST_ENTER, NP_HOST_SHIFT_F1, NP_HOST_SHIFT_F1 + 1, NP_HOST_SHIFT_F1 + 2,
  NP_HOST_SHIFT_F1 + 3, NP_HOST_PAGE_UP, NP_HOST_PAGE_DOWN, NP_HOST_HOME, NP_HOST_END,
  NP_HOST_F1 + 6, NP_HOST_CTRL_BACKSPACE, NP_HOST_CTRL_DELETE, NP_HOST_SHIFT_F1 + 7, 20,
  NP_HOST_BACKTAB, NP_HOST_SHIFT_F1 + 6, NP_HOST_SHIFT_F1 + 4, 10, NP_HOST_SHIFT_F1 + 5,
  NP_HOST_F1 + 8, NP_HOST_F1 + 9, NP_HOST_F1 + 10,
#ifndef HP75_F12_TURBO
  NP_HOST_F12,
#endif
  NP_HOST_SHIFT_F1 + 8, NP_HOST_SHIFT_F1 + 9, NP_HOST_SHIFT_F1 + 10,
#ifndef HP75_F12_TURBO
  NP_HOST_SHIFT_F12,
#endif
};
enum { HP75_HOSTS = sizeof hp75_hosts / sizeof hp75_hosts[0] };
static size_t hp75_keyboard_help(char *text, size_t size) {
  const int *hosts = hp75_hosts;
  enum { N = HP75_HOSTS };
  bool done[N] = {false};
  size_t out = 0;
  if (size && text) text[0] = '\0';
  static const char *const modifiers =
      "SHIFT\tShift\nCTL\tCtrl\nLOCK\tCaps\xc2\xa0Lock\n";   /* one key: a no-break space */
  int m = snprintf(text && out < size ? text + out : NULL, text && out < size ? size - out : 0,
                   "%s", modifiers);
  if (m > 0) out += (size_t)m;
  for (unsigned i = 0; i < N; i++) {
    if (done[i]) continue;
    int code = hp75_host_code(hosts[i]);
    char legend[48], name[24];
    hp75_code_legend(code, legend, sizeof legend);
    int w = snprintf(text && out < size ? text + out : NULL, text && out < size ? size - out : 0,
                     "%s\t", legend);
    if (w > 0) out += (size_t)w;
    for (unsigned j = i, first = 1; j < N; j++)
      if (!done[j] && hp75_host_code(hosts[j]) == code) {
        done[j] = true;
        hp75_host_name(hosts[j], name, sizeof name);
        w = snprintf(text && out < size ? text + out : NULL, text && out < size ? size - out : 0,
                     "%s%s", first ? "" : " ", name);
        if (w > 0) out += (size_t)w;
        first = 0;
      }
    w = snprintf(text && out < size ? text + out : NULL, text && out < size ? size - out : 0, "\n");
    if (w > 0) out += (size_t)w;
  }
  return out;
}
size_t np_keyboard_intro(np_app *a, int scheme, char *text, size_t size) {
  if (np_is_hp75(a)) {
    int w = snprintf(text, size,
      "The HP-75C takes what you type, as Emu75 does: letters, digits, punctuation "
      "and spaces go in as typed (the PC's Shift and Caps Lock give the case), and the "
      "key that types each one shows pressed on the face. Its other keys are these PC "
      "keys, Emu75's DOS keyboard. Shift and Ctrl held down are SHIFT and CTL for a "
      "key clicked on the face, and Caps Lock locks the face's letters in capitals "
      "(SHIFT LOCK) or unlocks them (LOCK), as the PC's own Caps Lock turns."
#ifdef HP75_F12_TURBO
      " F12 controls speed, even with Shift. Press CTL D and CTL Q on the face."
#endif
      "\n");
    return w > 0 ? (size_t)w : 0;
  }
  return np_keymap_intro(np_active_model(a), scheme, text, size);
}
size_t np_keyboard_help(np_app *a, int scheme, char *text, size_t size) {
  if (np_is_hp75(a))
    return hp75_keyboard_help(text, size);
  size_t n = np_keymap_help(np_active_model(a), scheme, text, size);
  if (a && a->dm41) {
    int added = snprintf(text && n < size ? text + n : NULL, text && n < size ? size - n : 0, "DISP\tF8\n");
    n += added > 0 ? (size_t)added : 0;
  }
  return n;
}

/* A hash of what the HP-75 paints straight from its core: the LCD, the blink while a cursor shows,
   and the Large Screen. The core marks a change against what it last announced, which a draw for
   another reason may not have shown (the cursor off for a moment), so the face compares with what it
   painted. */
static uint64_t hp75_hash(uint64_t h, const void *data, size_t size) {
  for (const unsigned char *p = data; size--; p++)
    h = (h ^ *p) * UINT64_C(1099511628211);
  return h;
}
static uint64_t hp75_picture(np_app *a) {
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  const np_ilvideo *v = np_hp75_large_screen(a) ? capricorn_video(a->sim) : NULL;
  int blink = d.cursor >= 0 || (v && v->screen.cursorOn) ? hp75_blink_half() : -1;
  uint64_t h = UINT64_C(14695981039346656037);
  h = hp75_hash(h, d.lcd, sizeof d.lcd);
  h = hp75_hash(h, &d.cursor, sizeof d.cursor);
  h = hp75_hash(h, &d.cursor_type, sizeof d.cursor_type);
  h = hp75_hash(h, &d.annunciators, sizeof d.annunciators);
  h = hp75_hash(h, &blink, sizeof blink);
  if (v)
    h = hp75_hash(h, &v->screen, sizeof v->screen);
  return h;
}
bool np_needs_draw(np_app *a) {
  if (!a)
    return false;
  if (a->stack_y)
    refresh_dm_display(a);
  if (a->dm41 && np_dm41_refresh(a))
    a->dirty = true;
  if (!a->dirty && np_is_hp75(a) && hp75_picture(a) != a->hp75_painted)
    a->dirty = true;
  return a->dirty || a->paper_dirty;
}

bool np_render(np_app *a) {
  if (!np_needs_draw(a))
    return false;
  a->rendered_frames++;
  if (!a->dirty) {
    np_paper_render(a);
    /* Paper that is not moving has nothing more to draw (a face with no printer paper, or a printer at rest,
       never clears the flag itself: it would ask for a frame for ever) */
    if (!a->printer.back) a->paper_dirty = false;
    return true;
  }
  a->dirty = false;
  memcpy(a->pixels, a->base, (size_t)a->width * a->height * 4);
  np_paper_render(a);
  if (!a->printer.back) a->paper_dirty = false;
  kml_t *k = a->kml;
  uint32_t bg = color(k->display_color[0], 0xffa5af91),
           fg = color(k->display_color[2], 0xff000000);
  if (!k->display_transparent)
    for (int y = 0; y < k->display_size.height; y++)
      for (int x = 0; x < k->display_size.width; x++)
        pixel(a, k->display_offset.x + x, k->display_offset.y + y, bg);
  if (a->stack_y) {
    const np_face_box *box = &a->dm_matrix;
    np_dm_paint(&a->dm_frame, a->pixels, a->width, a->height,
                box->x, box->y, box->w, box->h, bg, fg);
  }
  if (np_is_hp75(a)) {
    a->hp75_painted = hp75_picture(a); /* first: a blink that turns while painting draws again */
    hp75_paint(a, bg, fg);
  }
  int pitch = k->digit_pitch > 0 ? k->digit_pitch : k->digit_size.width;
  for (int d = 0; d < k->display_digits && d < 15; d++) {
    if (!a->stack_y && !np_dm41_multiline(a)) {
      int advance = d * pitch;
      if (k->digit_span) {
        int intervals = k->display_digits - 1;
        advance = (d * k->digit_span + intervals / 2) / intervals;
      }
      /* The leftmost cell's g is the Voyagers' minus sign, a segment of its own. */
      uint32_t lit = (uint32_t)a->display[d] & ~(uint32_t)SEGMENT_DARK_POINT;
      if (d == 0 && k->sign_segment && (lit & 1u << 6))
        lit = (lit & ~(1u << 6)) | 1u << (k->sign_segment - 1);
      int x = k->display_offset.x + k->digit_offset.x + advance, y = k->display_offset.y + k->digit_offset.y;
      if (!np_hp41_font_cell(a, a->segment_coverage, lit, np_hp41_live_code(a, d), x, y, k->digit_span ? k->digit_span / (k->display_digits - 1) : pitch, fg))
        np_segment_coverage_draw(a->segment_coverage, lit, a->pixels, a->width, a->height, x, y, fg);
    }
    kml_annunciator_t *an = k->annunciator[d];
    if (an && (a->display[d] & SEGMENT_ANN))
      for (int y = 0; y < an->size.height; y++)
        for (int x = 0; x < an->size.width; x++) {
          int sx = an->offset.x + x, sy = an->offset.y + y;
          if (sx < a->aw && sy < a->ah && sx >= 0 && sy >= 0) {
            uint32_t c = a->ann[sy * a->aw + sx];
            /* Adaptive faces paint antialiased text, and a bitmap skin's mask may
             * be antialiased dark ink (the Photo faces' annunciators, drawn as
             * the Default faces draw them): alpha is coverage. A legacy mask's
             * opaque dark pixels (alpha 255) paint the ink colour exactly. */
            if ((c >> 24) && (a->face || (c & 0xffffff) < 0x808080)) {
              int px = k->display_offset.x + sx, py = k->display_offset.y + sy;
              if (px < a->width && py < a->height) {
                uint32_t *d = &a->pixels[py * a->width + px], al = c >> 24, out = 0xff000000u;
                for (int sh = 0; sh < 24; sh += 8)
                  out |= ((((fg >> sh) & 255) * al + ((*d >> sh) & 255) * (255 - al) + 127) / 255) << sh;
                *d = out;
              }
            }
          }
        }
  }
  if (a->dm41)
    np_dm41_paint(a, fg);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (k->kswitch[i]) {
      uint8_t pos = 0;
      sim_get_switch(a->sim, i, &pos);
      if (pos >= KML_MAX_SWITCH_POSITION || !a->switch_images[i][pos])
        continue;
      int w = a->switch_width[i][pos], h = a->switch_height[i][pos];
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
          uint32_t c = a->switch_images[i][pos][y * w + x];
          if ((c >> 24) > 128)
            pixel(a, k->kswitch[i]->offset.x + a->switch_dx[i] + x,
                  k->kswitch[i]->offset.y + a->switch_dy[i] + y, c);
        }
    }
  bool hp75 = np_is_hp75(a);
  if (a->pressed != NP_NO_KEY || np_paper_button_held(a) || hp75 || a->dm41_key)
    for (int i = 0; i < KML_MAX_BUTTON; i++) {
      kml_button_t *b = k->button[i];
      if (!b) continue;
      bool held = k->paper_button_slot == i + 1 ? np_paper_button_held(a)
        : b->user_keycode == a->pressed || (a->dm41_key && b->user_keycode == NP_DM41_KEY_DISP) ||
          (np_has_rollover(a) && input_held(a, b->user_keycode)) ||
          (hp75 && (capricorn_modifier_down(a->sim, b->user_keycode) ||
                    hp75_typed_held(a, b->user_keycode)));
      if (held) {
        kml_offset_t offset = b->shade_size.width ? b->shade_offset : b->offset;
        kml_size_t size = b->shade_size.width ? b->shade_size : b->size;
        const uint32_t *art = np_face_press_art(a, i);
        for (int y = 0; y < size.height; y++)
          for (int x = 0; x < size.width; x++) {
            int px = offset.x + x, py = offset.y + y;
            if (px >= 0 && py >= 0 && px < a->width && py < a->height) {
              size_t at = (size_t)py * a->width + px;
              if (art) {
                uint32_t c = art[(size_t)y * size.width + x];
                /* Covers can overlap. Preserve other held keys and live artwork. */
                if (c != a->base[at])
                  a->pixels[at] = c;
              } else {
                uint32_t c = a->pixels[at];
                a->pixels[at] = 0xff000000 | ((c & 0xfefefe) >> 1);
              }
            }
          }
      }
    }
  if (a->bitmap_ground) {
    size_t count = (size_t)a->width * a->height;
    for (size_t i = 0; i < count; ++i) {
      uint32_t pixel = a->pixels[i];
      uint8_t alpha = pixel >> 24;
      if (alpha != 255)
        a->pixels[i] = alpha ? np_segment_coverage_blend(a->bitmap_ground, pixel, alpha)
                             : a->bitmap_ground;
    }
  }
  return true;
}
static bool nonkey_control_at(np_app *a, int x, int y);

/* Find the facing edges on the line through the touch. The middle third
   belongs to neither key. Use pixel centres to give both keys the same
   reach even when the gap is too small to divide into whole pixels. */
static kml_button_t *gutter_key(kml_button_t *before, kml_button_t *after,
                                int low, int high, int at, int *distance) {
  if (!before || !after) return NULL;
  int gap = high - low;
  int from_low = 2 * (at - low) + 1;
  int from_high = 2 * (high - at) - 1;
  if (3 * from_low <= 2 * gap) {
    *distance = from_low;
    return before;
  }
  if (3 * from_high <= 2 * gap) {
    *distance = from_high;
    return after;
  }
  return NULL;
}

static bool point_in(kml_offset_t offset, kml_size_t size, int x, int y) {
  return x >= offset.x && y >= offset.y &&
         x < offset.x + size.width && y < offset.y + size.height;
}

static kml_button_t *button_at(np_app *a, int x, int y) {
  kml_t *k = a->kml;
  kml_button_t *left = NULL, *right = NULL, *above = NULL, *below = NULL;
  int left_end = 0, right_start = 0, above_end = 0, below_start = 0;
  bool use_gutters = a->touch_key_gutters &&
                     x >= 0 && y >= 0 && x < a->width && y < a->height;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = k->button[i];
    if (!b || b->virtual || k->paper_button_slot == (int)i + 1 ||
        b->size.width <= 0 || b->size.height <= 0) continue;
    int x0 = b->offset.x, x1 = x0 + b->size.width;
    int y0 = b->offset.y, y1 = y0 + b->size.height;
    bool in_row = y >= y0 && y < y1;
    bool in_column = x >= x0 && x < x1;
    if (in_row && in_column) return b;
    if (!use_gutters) continue;
    if (in_row && x >= x1 && (!left || x1 > left_end)) {
      left = b;
      left_end = x1;
    }
    if (in_row && x < x0 && (!right || x0 < right_start)) {
      right = b;
      right_start = x0;
    }
    if (in_column && y >= y1 && (!above || y1 > above_end)) {
      above = b;
      above_end = y1;
    }
    if (in_column && y < y0 && (!below || y0 < below_start)) {
      below = b;
      below_start = y0;
    }
  }
  int dx = 0, dy = 0;
  kml_button_t *horizontal = gutter_key(left, right, left_end, right_start, x, &dx);
  kml_button_t *vertical = gutter_key(above, below, above_end, below_start, y, &dy);
  if (!horizontal && !vertical) return NULL;
  if (point_in(k->display_offset, k->display_size, x, y) ||
      (k->has_paper && point_in(k->paper_offset, k->paper_size, x, y)) ||
      nonkey_control_at(a, x, y)) return NULL;
  if (horizontal && vertical) {
    if (dx == dy) return NULL;
    return dx < dy ? horizontal : vertical;
  }
  return horizontal ? horizontal : vertical;
}
/* Along a switch's length: x for a horizontal one, y for a vertical one. */
static int along(const kml_switch_t *sw, int x, int y) {
  return sw->size.width >= sw->size.height ? x - sw->offset.x : y - sw->offset.y;
}
static int switch_length(const kml_switch_t *sw) {
  return sw->size.width >= sw->size.height ? sw->size.width : sw->size.height;
}
int np_power_switch_at(np_app *a, int x, int y) {
  if (!a || !a->kml || !a->sim) return -1;
  for (int i = 0; i < KML_MAX_SWITCH; ++i) {
    kml_switch_t *sw = a->kml->kswitch[i];
    if (sw && x >= sw->offset.x && y >= sw->offset.y && x < sw->offset.x + sw->size.width &&
        y < sw->offset.y + sw->size.height && np_power_switch(a->sim, i, NULL, NULL))
      return i;
  }
  return -1;
}
/* A slide of power switch a->slide.sw to the pointer at (x,y). The OFF
   position is at the start of the switch (left, or top), as every HP
   faceplate prints OFF left of ON. */
/* The number of positions a KML switch has. */
static int switch_positions(const kml_switch_t *sw) {
  int n = 0;
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++)
    n += sw->position[p] != NULL;
  return n;
}
/* A slide of power switch a->slide.sw to the pointer at (x,y). With more
   than two positions (the HP-19C's OFF / PRGM / RUN) it goes to the position
   nearest the pointer, position 0 at the start; a.slide.side is then the
   position it is at. */
static void slide_to(np_app *a, int x, int y) {
  kml_switch_t *sw = a->kml->kswitch[a->slide.sw];
  int at = along(sw, x, y), n = switch_positions(sw), len = switch_length(sw);
  int side = at >= len / 2;
  if (n > 2) {
    side = (int)lround((double)at * (n - 1) / (len > 0 ? len : 1));
    if (side < 0) side = 0;
    if (side > n - 1) side = n - 1;
  }
  int need = len / 4 > 2 ? len / 4 : 2;
  if (side == a->slide.side || abs(at - a->slide.from) < need) return;
  int off, on;
  if (!np_power_switch(a->sim, a->slide.sw, &off, &on)) return;
  uint8_t position = (uint8_t)(n > 2 ? side : side ? on : off);
  sim_set_switch(a->sim, (uint8_t)a->slide.sw, position);
  a->slide.side = side;
  a->slide.from = at;
  if (position == off) power_off(a);
  else a->dirty = true;
}
typedef enum {
  SWITCH_LABEL_NONE,
  SWITCH_LABEL_GUARDED,
  SWITCH_LABEL_CLICKABLE
} switch_label_hit;

/* A legend selects its detent directly. Only a slide may turn off power. */
static switch_label_hit switch_label_at(np_app *a, int x, int y, bool activate) {
  for (int i = 0; i < KML_MAX_SWITCH; i++) {
    kml_switch_t *sw = a->kml->kswitch[i];
    if (!sw) continue;
    for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
      if (!sw->has_label[p] || !sw->position[p]) continue;
      if (x < sw->label_offset[p].x || y < sw->label_offset[p].y ||
          x >= sw->label_offset[p].x + sw->label_size[p].width ||
          y >= sw->label_offset[p].y + sw->label_size[p].height) continue;
      int off;
      if (np_power_switch(a->sim, i, &off, NULL) && p == off)
        return SWITCH_LABEL_GUARDED;
      if (activate) {
        sim_set_switch(a->sim, (uint8_t)i, (uint8_t)p);
        a->dirty = true;
      }
      return SWITCH_LABEL_CLICKABLE;
    }
  }
  return SWITCH_LABEL_NONE;
}
static bool switch_at(np_app *a, int x, int y, unsigned id) {
  for(unsigned i=0;i<KML_MAX_SWITCH;++i) {
    kml_switch_t *sw=a->kml->kswitch[i];
    if(!sw || x<sw->offset.x || y<sw->offset.y ||
       x>=sw->offset.x+sw->size.width || y>=sw->offset.y+sw->size.height) continue;
    if(np_power_switch(a->sim,(int)i,NULL,NULL)) {
      /* Grabbed, not switched: only a slide moves it (slide_to). */
      a->slide.sw=(int)i;a->slide.id=(int)id;
      a->slide.from=along(sw,x,y);a->slide.side=a->slide.from>=switch_length(sw)/2;
      if(switch_positions(sw)>2){uint8_t at=0;sim_get_switch(a->sim,i,&at);a->slide.side=at;}
      return true;
    }
    uint8_t pos=0;sim_get_switch(a->sim,i,&pos);
    for(int n=1;n<=KML_MAX_SWITCH_POSITION;++n) {
      int next=(pos+n)%KML_MAX_SWITCH_POSITION;
      if(sw->position[next]) { sim_set_switch(a->sim,i,next);a->dirty=true;return true; }
    }
    return true;
  }
  return false;
}
void np_pointer_id(np_app *a, unsigned id, int x, int y, bool down) {
  if(!a || !a->kml || !a->sim || id>31) return;
  int source=-1-(int)id;
  uint32_t pointer = UINT32_C(1) << id;
  if (a->paper_button_pointers & pointer) {
    a->paper_button_pointers &= ~pointer;
    paper_button_release_if_idle(a);
  }
  if(!down) { if(a->slide.id==(int)id) a->slide.sw=-1; release_source(a,source); return; }
  drop_source(a,source); /* one physical pointer owns at most one key */
  if (a->chord_waits && a->chord_source == source) a->chord_waits = 0;
  forget_ended(a,source);
  if (np_paper_button_at(a, x, y)) {
    paper_button_press(a);
    a->paper_button_pointers |= pointer;
    return;
  }
  if (switch_label_at(a, x, y, true)) {
    /* The positions of a 0.78 skin leave no other place to start the slide that turns off power. */
    int power = np_power_switch_at(a, x, y);
    if (power >= 0 && a->kml->kswitch[power]->by_position) switch_at(a, x, y, id);
    return;
  }
  if (switch_at(a, x, y, id)) return;
  kml_button_t *b = button_at(a, x, y);
  if (b) hold_source(a,source,b->user_keycode);
}
void np_pointer(np_app *a, int x, int y, bool down) {
  np_pointer_id(a,0,x,y,down);
}
bool np_pointer_latch(np_app *a, int x, int y) {
  if (!a || !a->kml || !a->sim) return false;
  kml_button_t *b = button_at(a, x, y);
  if (!b || b->user_keycode < -1000 || b->user_keycode > 1000) return false;
  int source = NP_LATCH_BASE + b->user_keycode;
  if (source_held(a, source)) drop_source(a, source);
  else hold_source(a, source, b->user_keycode);
  return true;
}
/* Hand a pointer's key over to a latch: the key stays down after the pointer
   lifts.  Mouse drag-off and touch long-press both end here. */
static bool pointer_to_latch(np_app *a, unsigned i) {
  int key = a->held_input[i].key;
  if (key < -1000 || key > 1000) return false;
  int latch = NP_LATCH_BASE + key;
  if (modifier_key(a, key)) {   /* the finger is still on it, while others type */
    if (!a->held_input[i].keeps) a->held_input[i].keeps = 1;
  } else if (source_held(a, latch)) {
    /* Already latched: the pointer simply lets go of its share. */
    memmove(&a->held_input[i], &a->held_input[i + 1],
            (--a->held_input_count - i) * sizeof a->held_input[0]);
  } else {
    a->held_input[i].source = latch;
  }
  a->dirty = true;
  return true;
}
void np_pointer_move(np_app *a, unsigned id, int x, int y) {
  if (!a || !a->kml || !a->sim || id > 31) return;
  if (a->slide.sw >= 0 && a->slide.id == (int)id && a->kml->kswitch[a->slide.sw]) {
    slide_to(a, x, y);
    return;
  }
  int source = -1 - (int)id;
  for (unsigned i = 0; i < a->held_input_count; i++) {
    if (a->held_input[i].source != source) continue;
    kml_button_t *b = button_at(a, x, y);
    if (b && b->user_keycode == a->held_input[i].key) return;
    pointer_to_latch(a, i); /* slid off: the key stays down */
    return;
  }
}
bool np_pointer_hold(np_app *a, unsigned id) {
  if (!a || !a->kml || !a->sim || id > 31) return false;
  int source = -1 - (int)id;
  for (unsigned i = 0; i < a->held_input_count; i++) {
    if (a->held_input[i].source != source) continue;
    /* The HP-41 acts on release, or cancels on release after NULL.
       Keep the pointer as owner except for ON and power-on chords. */
    if (calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT &&
        !on_key(a, a->held_input[i].key) && !np_hp41_is_off(a->sim))
      return false;
    return pointer_to_latch(a, i);
  }
  return false;
}
unsigned np_latched_count(np_app *a) {
  unsigned n = 0;
  if (a)
    for (unsigned i = 0; i < a->held_input_count; i++)
      n += is_latch(a->held_input[i].source) || a->held_input[i].keeps == 1;
  return n;
}
bool np_inputs_idle(const np_app *a) {
  return a && !a->held_input_count && !a->stopwatch_waits && !a->chord_waits && !a->hp75_typed_count &&
         a->pressed == NP_NO_KEY;
}
static bool button_exists(np_app *a, int key) {
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && a->kml->button[i]->user_keycode == key) return true;
  return false;
}
/* Under a board overlay (overlay.h) a key it hides has no box: no host key presses it either. */
static bool key_hidden(np_app *a, int key) {
  if (!a->overlay || !np_overlay_has_board(a->overlay)) return false;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (b && b->user_keycode == key) return b->size.width <= 0 || b->size.height <= 0;
  }
  return false;
}
/* Like upstream csim.c, IFPRESSED tests the current host event; its legacy
   numeric argument is not a key selector. Collect before dispatch so an
   oversized/cyclic command graph cannot partially execute. */
static bool key_commands(np_app *a, kml_command_list_t *commands, int scancode,
                         bool down, unsigned depth, unsigned *budget,
                         int *keys, unsigned *count) {
  if (depth > 32) return false;
  for (kml_command_list_t *c = commands; c; c = c->next) {
    if (!*budget) return false;
    --*budget;
    if (c->cmd == KML_CMD_IFPRESSED) {
      if (!key_commands(a, down ? c->then_part : c->else_part, scancode,
                        down, depth + 1, budget, keys, count)) return false;
    } else if (c->cmd == KML_CMD_MAP && (!c->arg1 || c->arg1 == scancode)) {
      if (!button_exists(a, c->arg2)) continue;
      if (*count >= 256) return false;
      keys[(*count)++] = c->arg2;
    }
  }
  return true;
}
/* Skins whose model has no shared keymap (user KMLs) keep their KML
   scancode blocks. */
static bool kml_keys(np_app *a, int key, int *keys, unsigned *count) {
  bool matched = false;
  unsigned budget = 1024;
  for (kml_scancode_t *s = a->kml->first_scancode; s; s = s->next) {
    if (!budget) return false;
    --budget;
    if (s->scancode == key ||
        (key == 13 && (s->scancode == 65293 || s->scancode == 65421)) ||
        (key == 8 && s->scancode == 65288)) {
      matched = true;
      if (!key_commands(a, s->commands, s->scancode, true, 0, &budget, keys, count))
        return false;
    }
  }
  if (!matched && key >= 'A' && key <= 'Z')
    return kml_keys(a, key - 'A' + 'a', keys, count);
  return true;
}
static atomic_int keymap_scheme = NP_KEYMAP_SEMANTIC;
void np_set_keymap_scheme(int scheme) {
  keymap_scheme = scheme == NP_KEYMAP_ALPHABETIC ? scheme : NP_KEYMAP_SEMANTIC;
}
int np_get_keymap_scheme(void) { return keymap_scheme; }
static bool host_presses(np_app *a, int key, int *keys, unsigned *count);
bool np_key_lookup(np_app *a, int key, int *keycode) {
  if (!a || !a->kml) return false;
  /* The HP-75C takes typed characters and Emu75's PC keys (hp75_host_code);
     the key is the face's key that types it (hp75_face_keys), -1 for none */
  if (np_is_hp75(a)) {
    int code = hp75_host_code(key), face = np_hp75_face_key(code), modifier = hp75_modifier_key(key);
    *keycode = modifier ? modifier : face ? face & 0x7f : -1;
    return code != 0 || modifier;
  }
  int keys[256];
  unsigned count = 0;
  if (!host_presses(a, key, keys, &count) || !count) return false;
  *keycode = keys[np_lp_present(a->sim) ? count - 1 : 0];
  return true;
}
void np_key_identity(np_app *a, int source, int key, bool down) {
  if (!a || !a->kml || !a->sim) return;
  /* The HP-75C takes typed characters, as Emu75 does, not face keys. */
  if (hp75_type(a, source, key, down)) return;
  if (a->paper_button_key_held && a->paper_button_key_source == source) {
    if (!down) {
      a->paper_button_key_held = false;
      paper_button_release_if_idle(a);
    }
    return;
  }
  if (!down) { release_source(a, source); return; }
  if (source_held(a, source) || ended_source(a, source) ||
      (a->stopwatch_waits && a->stopwatch_source == source) || (a->chord_waits && a->chord_source == source))
    return; /* host auto-repeat */
  int keys[256];
  unsigned count = 0;
  if (!host_presses(a, key, keys, &count)) {
    np_release(a);
    return;
  }
  if (count == 1 && keys[0] == NP_KEYMAP_PAPER_ADVANCE) {
    if (!a->paper_button_key_held) {
      paper_button_press(a);
      a->paper_button_key_held = true;
      a->paper_button_key_source = source;
    }
    return;
  }
  if (count > 128 - a->held_input_count) return;
  for (unsigned i = 0; i < count; i++) {
    hold_source(a, source, keys[i]);
    if (!i && count == 2 && np_lp_present(a->sim) && source_held(a, source))
      sim_advance(a->sim, 600); /* Let the firmware register held f before an HP-67E letter. */
  }
}
/* The calculator keys host key `key` presses (keys[256]): a board's button, else the shared
   keymap's key, else the skin's KML scancode blocks; never a key a board overlay hides. False when
   the KML's commands fail. The one rule np_key_identity holds keys by and np_key_bindings reads
   (Help > Show Keyboard Mappings). */
static bool host_presses(np_app *a, int key, int *keys, unsigned *count) {
  *count = 0;
  /* The HP-75C: the face's key that types the host key's code (hp75_face_keys),
     without the SHIFT or CTL it may need, so those name no host key */
  if (np_is_hp75(a)) {
    int face = np_hp75_face_key(hp75_host_code(key)), modifier = hp75_modifier_key(key);
    if (modifier)   /* Shift names the left SHIFT; both show held (capricorn_modifier_down) */
      keys[(*count)++] = modifier;
    else if (face)
      keys[(*count)++] = face & 0x7f;
    return true;
  }
  int pad = np_overlay_host_key(a->overlay, key);   /* a board's button (overlay.h) */
  if (pad && button_exists(a, pad) && !key_hidden(a, pad)) {
    keys[(*count)++] = pad;
    return true;
  }
  if (a->dm41 && key == NP_HOST_DM41_DISP) {   /* DM Style's own key */
    keys[(*count)++] = NP_DM41_KEY_DISP;
    return true;
  }
  const np_keymap_layout *map = np_keymap_find(np_active_model(a));
  if (map) {
    int code;
    /* GTK keyvals used by upstream KMLs and older callers. */
    int host = key == 65293 || key == 65421 ? NP_HOST_ENTER :
               key == 65288 ? NP_HOST_BACKSPACE : key;
    if (np_keymap_lookup(map, keymap_scheme, host, &code)) {
      if (np_lp_present(a->sim) && code != NP_KEYMAP_PAPER_ADVANCE)
        *count = np_lp_model_keys(a->sim, code, keys);
      else if (code == NP_KEYMAP_PAPER_ADVANCE ? has_paper_advance(a) : button_exists(a, code))
        keys[(*count)++] = code;
    }
  } else if (!kml_keys(a, key, keys, count))
    return false;
  unsigned shown = 0;
  for (unsigned i = 0; i < *count; i++)   /* a key a board overlay hides does not answer */
    if (!key_hidden(a, keys[i])) keys[shown++] = keys[i];
  *count = shown;
  return true;
}

/* The host keys that press calculator key `code`, the first the one to show: each candidate (a
   board's keys, the shared keymap's keys for the scheme in reading order, else the KML's
   scancodes) put through host_presses, the input path's own rule. */
unsigned np_key_bindings(const np_app *app, int code, int *hosts, unsigned max) {
  np_app *a = (np_app *)app;   /* host_presses only reads */
  if (!a || !a->kml || !hosts || !max) return 0;
  enum { MOST = 512 };
  int candidate[MOST];
  unsigned n = 0, found = 0;
  for (int ch = '!'; ch < 0x7f && n < MOST; ch++)
    if (np_overlay_host_key(a->overlay, ch)) candidate[n++] = ch;
  const np_keymap_layout *map = np_keymap_find(np_active_model(a));
  if (np_is_hp75(a)) {
    /* Emu75's PC keys, then the characters 32-126 typed as they are: the
       ones the HP-75 types without SHIFT or CTL first, so the 1 key shows
       1 before ! */
    candidate[n++] = NP_HOST_SHIFT;
    candidate[n++] = NP_HOST_CTRL;
    candidate[n++] = NP_HOST_CAPS_LOCK;
    for (int shifted = 0; shifted < 2; shifted++) {
      for (unsigned i = 0; i < HP75_HOSTS && n < MOST; i++)
        if ((np_hp75_face_key(hp75_host_code(hp75_hosts[i])) >> 8 != 0) == shifted)
          candidate[n++] = hp75_hosts[i];
      for (int ch = ' '; ch < 0x7f && n < MOST; ch++)
        if ((np_hp75_face_key(ch) >> 8 != 0) == shifted)
          candidate[n++] = ch;
    }
  } else if (map) {
    int scheme = map->alpha_only ? NP_KEYMAP_ALPHABETIC : keymap_scheme;
    for (unsigned i = 0; i < map->count; i++) {
      const int *list = scheme == NP_KEYMAP_ALPHABETIC ? map->keys[i].alphabetic : map->keys[i].semantic;
      for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST && list[j] && n < MOST; j++) candidate[n++] = list[j];
    }
    if (a->dm41 && n < MOST)
      candidate[n++] = NP_HOST_DM41_DISP;
  } else {
    unsigned budget = MOST;
    for (kml_scancode_t *s = a->kml->first_scancode; s && budget && n < MOST; s = s->next, budget--)
      candidate[n++] = s->scancode == 65293 || s->scancode == 65421 ? NP_HOST_ENTER
                       : s->scancode == 65288 ? NP_HOST_BACKSPACE : s->scancode;
  }
  for (unsigned i = 0; i < n && found < max; i++) {
    bool seen = false;
    for (unsigned j = 0; j < i && !seen; j++) seen = candidate[j] == candidate[i];
    int keys[256];
    unsigned count = 0;
    if (seen || !host_presses(a, candidate[i], keys, &count)) continue;
    unsigned first = count && np_lp_present(a->sim) ? count - 1 : 0;
    for (unsigned k = first; k < count; k++)
      if (keys[k] == code) {
        hosts[found++] = candidate[i];
        break;
      }
  }
  return found;
}

void np_key(np_app *a, int key, bool down) {
  np_key_identity(a,key,key,down);
}
/* Read-only probes for the paused notice (pause_notice.h): the same hit
   test and scancode mapping as np_pointer / np_key_identity, no effects. */
bool np_point_on_key(np_app *a, int x, int y) {
  return a && a->kml && button_at(a, x, y);
}
static bool switch_body_at(np_app *a, int x, int y) {
  for (int i = 0; i < KML_MAX_SWITCH; i++) {
    kml_switch_t *sw = a->kml->kswitch[i];
    if (!sw) continue;
    if (x >= sw->offset.x && y >= sw->offset.y &&
        x < sw->offset.x + sw->size.width && y < sw->offset.y + sw->size.height)
      return true;
  }
  return false;
}
static bool nonkey_control_at(np_app *a, int x, int y) {
  return np_paper_button_at(a, x, y) || switch_body_at(a, x, y) ||
         switch_label_at(a, x, y, false) != SWITCH_LABEL_NONE;
}
/* Android routes presses on keys, switches and the paper button through
   its calculator-control gesture path. */
bool np_control_at(np_app *a, int x, int y) {
  return a && a->kml && (button_at(a, x, y) || nonkey_control_at(a, x, y));
}
/* Hover follows pointer-down precedence, including a guarded label that
   overlaps a control underneath it. The body remains a drag target. */
bool np_hover_control_at(np_app *a, int x, int y) {
  if (!a || !a->kml) return false;
  if (np_paper_button_at(a, x, y)) return true;
  switch_label_hit label = switch_label_at(a, x, y, false);
  if (label != SWITCH_LABEL_NONE) return label == SWITCH_LABEL_CLICKABLE;
  return switch_body_at(a, x, y) || button_at(a, x, y);
}
/* The printer button defined by the skin. */
bool np_paper_button_at(np_app *a, int x, int y) {
  if (!a || !a->kml || !a->kml->has_paper_button)
    return false;
  /* Only the Topcat printers (91, 92, 95C, 97) have a paper advance button. The
     HP-10 and 19C have a mechanical cover latch there, so a face that marks one
     is decorative. */
  if (!has_paper_advance(a)) return false;
  kml_offset_t o = a->kml->paper_button_offset;
  kml_size_t s = a->kml->paper_button_size;
  return x >= o.x && y >= o.y && x < o.x + s.width && y < o.y + s.height;
}
bool np_host_key_mapped(np_app *a, int key) {
  int keycode;
  return np_key_lookup(a, key, &keycode); /* shared keymap, or the user skin's KML */
}

/* Decode the visible display digits to text for frontends (clipboard,
   accessibility).  Uses the model's own calcdef character generator
   when one exists (Classic anode driver, Woodstock/Spice ACT, Coconut
   LCD); the radix/comma segment bits are split out first so combined
   digit-plus-period patterns decode exactly.  Only the Classic anode
   driver and the Coconut LCD chargens are indexed by character; the
   Woodstock, Spice and Kiss (HP-10) chargens are indexed by hardware
   display code (0x00-0x0f digits, 0x0a r, 0x0f blank...), so looking
   them up by ASCII matched blank cells to whatever code 'A' held on
   the HP-10.  Those models, and the Voyager LCD, which has no chargen,
   decode through the standard 7-segment table. */
const char *np_display_text(np_app *a) {
  static const char *chargen_ids[] = {"anode_driver", "coconut_lcd_0"};
  /* Voyager "running": the firmware draws r, u, n, n, i, n in the upper
     half of the cells and ends with g, whose segments are those of 9.
     Match the whole word so the 9 shape reads as g only here. */
  static const segment_bitmap_t running[] = {0x21, 0x62, 0x23, 0x23,
                                             0x02, 0x23, 0x6f};
  /* 7-segment fallback for models without a calcdef chargen (Voyager
     LCD): digits, minus, blank, the hexadecimal letters used by the
     16C, and the letters HP spells on seven-segment displays ("Error",
     "Pr Error", battery/annunciator words).  Exact bitmap matches, so
     ambiguous shapes resolve by table order (digits first). */
  static const struct { segment_bitmap_t seg; char c; } seven[] = {
      {0x3f, '0'}, {0x06, '1'}, {0x5b, '2'}, {0x4f, '3'}, {0x66, '4'},
      {0x6d, '5'}, {0x7d, '6'}, {0x07, '7'}, {0x7f, '8'}, {0x6f, '9'},
      {0x40, '-'}, {0x00, ' '},
      {0x77, 'A'}, {0x7c, 'b'}, {0x39, 'C'}, {0x58, 'c'}, {0x5e, 'd'},
      {0x79, 'E'}, {0x71, 'F'}, {0x76, 'H'}, {0x74, 'h'}, {0x1e, 'J'},
      {0x38, 'L'}, {0x54, 'n'}, {0x5c, 'o'}, {0x73, 'P'}, {0x67, 'q'},
      {0x50, 'r'}, {0x78, 't'}, {0x3e, 'U'}, {0x6e, 'y'},
      /* the HP-15C's raised u: a program step keyed in USER mode, "016u 44 15" */
      {0x62, 'u'}};
  static const char order[] =
      " -0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
  /* HP-41 display ROM codes are not ASCII: @ and A-Z are 0x00-0x1a.
     Keep canonical letters before punctuation where segment shapes coincide
     (notably C/[), and v before w. Goose and special-symbol codes are not
     guessed as punctuation or seven-segment digits; the 0x1e slanted arrow
     (the y^x mark) is the exception, spelled ^ as the stock Nonpareil
     headless table does. */
  static const char coconut_order[] =
      " -0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
      "@!\"#$%&'()*+/;<=>?[\\]^_{}";
#if defined(__EMSCRIPTEN__)
  static char text[40];
#else
  /* Card validation reads the display of a private calculator on a worker. */
  static _Thread_local char text[40];
#endif
  if (!a || !a->kml)
    return NULL;
  /* The HP-75C: its LCD line's 32 characters, as the ROM wrote them (ASCII; the other
     codes, its symbols and Roman-8 letters, as '?'), without the trailing blanks. */
  if (a->sim && np_is_hp75(a)) {
    hp75_display_t d;
    capricorn_display(a->sim, &d);
    int out = 0;
    for (int i = 0; d.lcd[i] && out < (int)sizeof text - 1; i++) {
      unsigned char c = (unsigned char)d.lcd[i];
      text[out++] = c >= 32 && c < 127 ? (char)c : '?';
    }
    while (out > 0 && text[out - 1] == ' ')
      out--;
    text[out] = 0;
    return text;
  }
  const segment_bitmap_t *gen = NULL;
  if (a->sim) {
    calcdef_t *calcdef = sim_get_calcdef(a->sim);
    for (unsigned i = 0;
         i < sizeof chargen_ids / sizeof chargen_ids[0] && !gen; i++)
      gen = calcdef_get_char_gen(calcdef, (char *)chargen_ids[i]);
  }
  /* HP-41 chargen is not ASCII for punctuation: slots 0x2c/0x2e
     are goose symbols. Punctuation is supplied by separate LCD bits. */
  bool alpha = a->sim &&
      calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT;
  bool extended_punctuation = alpha || (a->sim &&
      calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_CRICKET);
  const segment_bitmap_t period = extended_punctuation ? SEGMENTS_PERIOD : 0x80;
  const segment_bitmap_t comma = extended_punctuation ? SEGMENTS_COMMA : 0x180;
  const segment_bitmap_t colon = extended_punctuation ? SEGMENTS_COLON : 0;
  int n = a->kml->display_digits;
  if (n < 0)
    n = 0;
  if (n > 15)
    n = 15;
  int out = 0;
  int word = -1; /* first cell of a Voyager "running" message */
  if (a->sim &&
      calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER)
    for (int d = 0; word < 0 &&
         d + (int)(sizeof running / sizeof running[0]) <= n; d++) {
      unsigned i = 0;
      while (i < sizeof running / sizeof running[0] &&
             (a->display[d + i] & ~SEGMENT_ANN) == running[i])
        i++;
      if (i == sizeof running / sizeof running[0])
        word = d;
    }
  for (int d = 0; d < n && out < (int)sizeof text - 3; d++) {
    if (word >= 0 && d >= word &&
        d < word + (int)(sizeof running / sizeof running[0])) {
      text[out++] = "running"[d - word];
      continue;
    }
    segment_bitmap_t seg = a->display[d] & ~SEGMENT_ANN;
    char sep = 0;
    if (seg & SEGMENT_DARK_POINT) {
      sep = '.';
      seg &= ~(segment_bitmap_t)SEGMENT_DARK_POINT;
    } else if (colon && (seg & colon) == colon) {
      sep = ':';
      seg &= ~colon;
    } else if (comma && (seg & comma) == comma) {
      sep = ',';
      seg &= ~comma;
    } else if (period && (seg & period) == period) {
      sep = '.';
      seg &= ~period;
    }
    segment_bitmap_t base = seg;
    char c = '?';
    if (gen)
      for (const char *p = alpha ? coconut_order : order; *p; p++) {
        unsigned code = (unsigned char)*p;
        if (alpha && code >= '@' && code <= '_') code &= 0x3f;
        if (gen[code] == base) {
          c = *p;
          break;
        }
      }
    if (c == '?' && !alpha)
      for (unsigned i = 0; i < sizeof seven / sizeof seven[0]; i++)
        if (seven[i].seg == base) {
          c = seven[i].c;
          break;
        }
    if (!(c == ' ' && sep)) /* a lone radix mark prints as just the mark */
      text[out++] = c;
    if (sep)
      text[out++] = sep;
  }
  text[out] = '\0';
  return text;
}
