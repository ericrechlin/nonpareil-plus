/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "back_art.h"
#include "back_diagram.h"
#include "lite_features.h"
#include <emscripten/emscripten.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const uint8_t *next, *end;
  bool bad;
} reader;

static reader take(reader *r, size_t size) {
  reader part = {r->next, r->next, true};
  if (size > (size_t)(r->end - r->next)) {
    r->bad = true;
    return part;
  }
  r->next += size;
  part.end = r->next;
  part.bad = false;
  return part;
}

static unsigned byte(reader *r) {
  reader part = take(r, 1);
  return part.bad ? 0 : *part.next;
}

static uint32_t varint(reader *r) {
  uint32_t value = 0;
  for (unsigned shift = 0; shift <= 28; shift += 7) {
    unsigned next = byte(r);
    if (shift == 28 && next > 15) break;
    value |= (uint32_t)(next & 127) << shift;
    if (next < 128) return value;
  }
  r->bad = true;
  return 0;
}

static int32_t delta(reader *r) {
  uint32_t n = varint(r);
  return (int32_t)(n >> 1) ^ -(int32_t)(n & 1);
}

static double real(reader *r) {
  uint64_t bits = 0;
  double value;
  for (unsigned i = 0; i < 8; i++) bits |= (uint64_t)byte(r) << (8 * i);
  memcpy(&value, &bits, sizeof value);
  return value;
}

static unsigned packed(reader r, size_t index, unsigned width) {
  if (!width) return 0;
  size_t bit = index * width;
  unsigned value = r.next[bit / 8] >> (bit % 8);
  if (bit % 8 + width > 8) value |= (unsigned)r.next[bit / 8 + 1] << (8 - bit % 8);
  return value & ((1u << width) - 1);
}

np_back_art np_lite_back_views[2];
static char model_name[2][32];

static void release_view(np_back_art *view) {
  free((void *)view->colours);
  free((void *)view->shapes);
  free((void *)view->ops);
  free((void *)view->xy);
  memset(view, 0, sizeof *view);
}

static bool decode_view(reader *r, np_back_art *view, const np_back_art *first) {
  view->width = real(r); view->height = real(r);
  view->x0 = real(r); view->y0 = real(r);
  view->x1 = real(r); view->y1 = real(r);
  if (!(view->width > 0 && view->width < 32768 && view->height > 0 && view->height < 32768 &&
        view->x0 >= -32768 && view->y0 >= -32768 && view->x1 <= 32768 && view->y1 <= 32768 &&
        view->x1 > view->x0 && view->y1 > view->y0)) return false;
  unsigned colours = varint(r);
  if (!colours || colours > 128) return false;
  uint32_t *palette = malloc(colours * sizeof *palette);
  view->colours = palette;
  if (!palette) return false;
  for (unsigned i = 0; i < colours; i++) {
    uint32_t colour = 0;
    for (unsigned j = 0; j < 4; j++) colour |= (uint32_t)byte(r) << (j * 8);
    palette[i] = colour;
  }

  size_t count = varint(r), op_count = varint(r), xy_count = varint(r);
  size_t lengths[5];
  for (unsigned i = 0; i < 5; i++) lengths[i] = varint(r);
  reader rows = take(r, lengths[0]), place = take(r, lengths[1]);
  reader commands = take(r, lengths[2]), coords = take(r, lengths[3]), fixes = take(r, lengths[4]);
  if (r->bad || !count || count > 32768 || op_count > 2000000 || xy_count > 8000000 ||
      count > op_count || count * 2 > xy_count) return false;
  np_back_art_shape *shapes = malloc(count * sizeof *shapes);
  uint8_t *ops = malloc(op_count);
  int16_t *xy = malloc(xy_count * sizeof *xy);
  view->count = count; view->shapes = shapes; view->ops = ops; view->xy = xy;
  if (!shapes || !ops || !xy) return false;

  size_t op = 0, pos = 0;
  int64_t origin[2] = {0, 0};
  for (size_t i = 0; i < count; i++) {
    unsigned tag = varint(&rows), paint = byte(&rows);
    if (rows.bad || paint / 2 >= colours) return false;
    size_t nops, nxy;
    if (tag) {
      if (tag < 2) return false;
      size_t ref = tag / 2 - 1;
      const np_back_art *source = first ? first : view;
      if (ref >= (first ? first->count : i)) return false;
      size_t from_op = ref ? source->shapes[ref - 1].op_end : 0;
      size_t from_xy = ref ? source->shapes[ref - 1].xy_end : 0;
      nops = source->shapes[ref].op_end - from_op;
      nxy = source->shapes[ref].xy_end - from_xy;
      if (nops > op_count - op || nxy > xy_count - pos) return false;
      unsigned widths = byte(&rows);
      if (widths > 15) return false;
      int64_t scale[2] = {4096, 4096};
      if (tag & 1)
        for (unsigned a = 0; a < 2; a++) scale[a] += delta(&place);
      memcpy(ops + op, source->ops + from_op, nops);
      for (unsigned a = 0; a < 2; a++) {
        origin[a] += delta(&place);
        unsigned width = (widths >> (2 * a)) & 3;
        reader correction = take(&fixes, (nxy / 2 * width + 7) / 8);
        if (correction.bad) return false;
        for (size_t j = a; j < nxy; j += 2) {
          int64_t relative = source->xy[from_xy + j] - source->xy[from_xy + a];
          int64_t scaled = relative * scale[a] + 2048;
          // Python's fixed-point encoder rounds negative quotients down.
          scaled = (scaled - (scaled < 0 ? 4095 : 0)) / 4096;
          int64_t point = origin[a] + scaled + packed(correction, j / 2, width);
          if (point < INT16_MIN || point > INT16_MAX) return false;
          xy[pos + j] = point;
        }
      }
    } else {
      nops = varint(&rows);
      if (!nops || nops > op_count - op) return false;
      reader command = take(&commands, (nops + 3) / 4);
      if (command.bad) return false;
      nxy = 0;
      for (size_t j = 0; j < nops; j++) {
        unsigned code = packed(command, j, 2);
        ops[op + j] = code;
        nxy += code == NP_BACK_ART_CLOSE ? 0 : code == NP_BACK_ART_CUBIC ? 6 : 2;
      }
      if (nxy < 2 || nxy > xy_count - pos || ops[op] != NP_BACK_ART_MOVE) return false;
      for (unsigned a = 0; a < 2; a++) origin[a] += delta(&place);
      int64_t point[2] = {origin[0], origin[1]};
      for (size_t j = 0; j < nxy; j++) {
        if (j >= 2) point[j % 2] += delta(&coords);
        if (point[j % 2] < INT16_MIN || point[j % 2] > INT16_MAX) return false;
        xy[pos + j] = point[j % 2];
      }
    }
    op += nops; pos += nxy;
    shapes[i] = (np_back_art_shape){paint / 2, paint % 2, op, pos};
  }
  return op == op_count && pos == xy_count &&
         !rows.bad && rows.next == rows.end && !place.bad && place.next == place.end &&
         commands.next == commands.end && !coords.bad && coords.next == coords.end &&
         fixes.next == fixes.end;
}

EMSCRIPTEN_KEEPALIVE void *lite_back_alloc(size_t size) {
  return size <= 8000000 ? malloc(size) : NULL;
}

// The input buffer belongs to this call, including when decoding fails.
EMSCRIPTEN_KEEPALIVE bool lite_back_install(const char *model, uint8_t *data, size_t size) {
  bool ok = false;
  if (!np_lite_hp41 && data && size >= 5 && strlen(model) < sizeof model_name[0] - 9 &&
      !memcmp(data, "NPB1", 4) && (data[4] == 1 || data[4] == 2)) {
    reader input = {data + 5, data + size, false};
    for (unsigned i = 0; i < 2; i++) release_view(&np_lite_back_views[i]);
    strcpy(model_name[0], model);
    strcpy(model_name[1], model);
    strcat(model_name[1], "-portrait");
    ok = true;
    for (unsigned i = 0; i < data[4] && ok; i++) {
      np_back_art *view = &np_lite_back_views[i];
      ok = decode_view(&input, view, i ? &np_lite_back_views[0] : NULL);
      view->model = model_name[i];
    }
    ok = ok && !input.bad && input.next == input.end;
    if (!ok)
      for (unsigned i = 0; i < 2; i++) release_view(&np_lite_back_views[i]);
  }
  free(data);
  return ok;
}

EMSCRIPTEN_KEEPALIVE double lite_back_ratio(const char *model, bool portrait) {
  int w, h;
  return np_back_diagram_size(np_back_diagram_orient(model, portrait), &w, &h) ? (double)w / h : 0;
}

static uint32_t *pixels;
EMSCRIPTEN_KEEPALIVE uint32_t *lite_back_render(const char *model, bool portrait, int width, int height) {
  free(pixels);
  const char *layout = np_back_diagram_orient(model, portrait);
  int w, h;
  pixels = np_back_diagram_size(layout, &w, &h)
    ? np_back_diagram_render_view(layout, fmin((double)width / w, (double)height / h), 0, 0, width, height)
    : NULL;
  return pixels;
}
