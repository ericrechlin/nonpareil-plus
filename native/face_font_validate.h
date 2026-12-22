/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Private to the face rasterizer. Check all offsets before passing bytes to stb. */
typedef struct { size_t offset, length; bool present; } font_table;
enum { FT_CMAP, FT_HEAD, FT_HHEA, FT_HMTX, FT_MAXP, FT_LOCA, FT_GLYF, FT_CFF, FT_KERN, FT_GPOS,
       FT_COUNT };

typedef struct {
  const unsigned char *d;  /* the file */
  font_table t[FT_COUNT];
  uint32_t glyphs;         /* maxp: how many glyphs loca, hmtx and CharStrings describe */
  bool long_loca;          /* head: 4-byte loca entries */
} font_file;

static uint32_t be16(const unsigned char *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t be32(const unsigned char *p) {
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
/* count bytes from at of a table (both from its start) lie inside it. */
static bool font_in(const font_file *f, int table, uint64_t at, uint64_t count) {
  return at <= f->t[table].length && count <= f->t[table].length - at;
}

/* ---- CFF: the "CFF " table of an OpenType font ------------------------- */

/* stb uses bounded buffers for CFF. Check the indexes, dictionaries and
 * references it follows before handing it the table. */

/* An INDEX at at: its count, offset size (1 to 4), offsets and data end
 * inside the table. *next is where stbtt__cff_get_index's cursor lands. */
static bool cff_index(const unsigned char *d, size_t end, uint64_t at, uint64_t *next,
                      uint32_t *count) {
  uint32_t n;
  uint32_t offsize;
  uint64_t data;
  uint32_t prev;
  uint32_t i;
  if (at > end || end - at < 2)
    return false;
  n = be16(d + at);
  if (!n) {
    *next = at + 2;
    *count = 0;
    return true;
  }
  if (end - at < 3)
    return false;
  offsize = d[at + 2];
  if (offsize < 1 || offsize > 4) /* stbtt__cff_get_index asserts on another */
    return false;
  data = at + 3 + (uint64_t) (n + 1) * offsize;
  if (data > end)
    return false;
  prev = 1;
  for (i = 0; i <= n; i++) {
    uint32_t offset = 0;
    uint32_t k;
    for (k = 0; k < offsize; k++)
      offset = offset << 8 | d[at + 3 + i * offsize + k];
    if ((!i && offset != 1) || offset < prev || offset - 1 > end - data)
      return false;
    prev = offset;
  }
  *next = data + prev - 1;
  *count = n;
  return true;
}

/* Entry i of an INDEX at at that cff_index checked: its bytes, from..to. */
static bool cff_entry(const unsigned char *d, uint64_t at, uint32_t i, uint64_t *from,
                      uint64_t *to) {
  uint32_t offsize, a, b;
  uint64_t offsets, data;
  uint32_t n;
  uint32_t k;
  if (i >= be16(d + at)) return false;
  offsize = d[at + 2], a = 0, b = 0;
  offsets = at + 3 + (uint64_t) i * offsize;
  n = be16(d + at);
  for (k = 0; k < offsize; k++)
    a = a << 8 | d[offsets + k], b = b << 8 | d[offsets + offsize + k];
  data = at + 3 + (uint64_t)(n + 1) * offsize;
  *from = data + a - 1;
  *to = data + b - 1;
  return a >= 1 && b >= a;
}

/* Decode the integer arguments of a DICT operator using stb's decoder, after
 * checking the whole operand span. Missing keys retain the caller's defaults. */
static bool cff_dict(const unsigned char *d, uint64_t at, uint64_t end, int key,
                     uint32_t *out, int want) {
  uint64_t operands = at;
  while (at < end) {
    uint64_t start = at;
    unsigned byte = d[at++];
    if (byte < 28) {
      unsigned op = byte;
      if (op == 12) {
        if (at == end) return false;
        op = 0x100 | d[at++];
      }
      if (op == (unsigned)key) {
        stbtt__buf args = stbtt__new_buf(d + operands, (size_t)(start - operands));
        int i;
        for (i = 0; i < want; i++) {
          if (args.cursor == args.size || stbtt__buf_peek8(&args) == 30)
            return false;
          out[i] = stbtt__cff_int(&args);
        }
        return true;
      }
      operands = at;
    } else if (byte == 30) { /* real number, ending in a nibble of 15 */
      while (at < end && (d[at] & 15) != 15 && (d[at] >> 4) != 15) at++;
      if (at == end) return false;
      at++;
    } else {
      unsigned extra;
      if (byte == 31 || byte == 255) return false;
      extra = byte == 28 ? 2 : byte == 29 ? 4 : byte >= 247 ? 1 : 0;
      if (end - at < extra) return false;
      at += extra;
    }
  }
  return operands == end;
}

/* The Private DICT of size at, and the Subrs INDEX it names. */
static bool cff_private(const unsigned char *d, size_t end, uint32_t size, uint32_t at) {
  uint32_t subrs = 0;
  uint64_t next;
  uint32_t count;
  if (!size || at > end || size > end - at)
    return false;
  if (!cff_dict(d, at, at + size, 19, &subrs, 1))
    return false;
  return !subrs || cff_index(d, end, (uint64_t)at + subrs, &next, &count);
}

/* What stbtt_InitFont and stbtt__cid_get_glyph_subrs read of a "CFF " table. */
static bool font_cff(const font_file *f) {
  const unsigned char *d = f->d + f->t[FT_CFF].offset;
  size_t end = f->t[FT_CFF].length;
  uint64_t next, top, from, to;
  uint32_t count, top_count, charstrings = 0, cstype = 2, fdarray = 0, fdselect = 0, priv[2] = {0};
  if (end < 4 || d[2] < 4 || d[2] > end) /* the header: hdrSize */
    return false;
  if (!cff_index(d, end, d[2], &next, &count)) /* the name INDEX */
    return false;
  top = next;
  if (!cff_index(d, end, top, &next, &top_count) || !top_count) /* the Top DICT INDEX */
    return false;
  if (!cff_entry(d, top, 0, &from, &to) || to > end) /* its first entry is the font's */
    return false;
  if (!cff_dict(d, from, to, 17, &charstrings, 1) || !cff_dict(d, from, to, 0x100 | 6, &cstype, 1) ||
      !cff_dict(d, from, to, 0x100 | 36, &fdarray, 1) ||
      !cff_dict(d, from, to, 0x100 | 37, &fdselect, 1) || !cff_dict(d, from, to, 18, priv, 2))
    return false;
  if (cstype != 2 || !charstrings)
    return false;
  if (!cff_index(d, end, next, &next, &count) || !cff_index(d, end, next, &next, &count))
    return false; /* the string and global subr INDEXes */
  if (priv[1] && !cff_private(d, end, priv[0], priv[1]))
    return false;
  if (!cff_index(d, end, charstrings, &next, &count) || count < f->glyphs)
    return false; /* stbtt__cff_index_get asserts past the last charstring */
  if (fdarray) { /* a CID-keyed font */
    uint32_t fonts;
    uint32_t i;
    if (!fdselect || fdselect >= end)
      return false;
    if (!cff_index(d, end, fdarray, &next, &fonts))
      return false;
    for (i = 0; i < fonts; i++) {
      uint32_t sub[2] = {0};
      if (!cff_entry(d, fdarray, i, &from, &to) || to > end ||
          !cff_dict(d, from, to, 18, sub, 2) || (sub[1] && !cff_private(d, end, sub[0], sub[1])))
        return false;
    }
    /* FDSelect names a font of the FDArray for every glyph. */
    if (d[fdselect] == 0) {
      uint32_t g;
      if (!font_in(f, FT_CFF, (uint64_t)fdselect + 1, f->glyphs))
        return false;
      for (g = 0; g < f->glyphs; g++)
        if (d[fdselect + 1 + g] >= fonts)
          return false;
    } else if (d[fdselect] == 3) {
      uint64_t ranges, p;
      uint64_t r;
      if (!font_in(f, FT_CFF, fdselect, 5)) return false;
      ranges = be16(d + fdselect + 1), p = fdselect + 5;
      if (!font_in(f, FT_CFF, p, ranges * 3))
        return false;
      for (r = 0; r < ranges; r++, p += 3)
        if (d[p] >= fonts)
          return false;
    }
  }
  return true;
}

/* The table directory, and what stbtt_InitFont and stbtt_GetGlyphHMetrics
 * read before any glyph. */
static bool font_tables(font_file *f, const unsigned char *data, size_t size) {
  static const char *const names[FT_COUNT] = {"cmap", "head", "hhea", "hmtx", "maxp", "loca",
                                              "glyf", "CFF ", "kern", "GPOS"};
  static const unsigned char versions[5][4] = {{'1', 0, 0, 0}, {'t', 'y', 'p', '1'},
                                                {'O', 'T', 'T', 'O'}, {0, 1, 0, 0}, {'t', 'r', 'u', 'e'}};
  uint64_t start;
  bool known;
  uint32_t count;
  const font_table *cmap, *head, *hhea, *hmtx, *maxp;
  uint32_t em, format, metrics, subtables;
  int i;
  uint32_t i_1;
  memset(f, 0, sizeof *f);
  f->d = data;
  if (!data || size < 12 || size >= 0x40000000u)
    return false;
  start = 0;
  if (!memcmp(data, "ttcf", 4)) { /* a collection: stbtt_GetFontOffsetForIndex(data, 0) */
    uint32_t version = be32(data + 4);
    if (size < 16 || (version != 0x00010000 && version != 0x00020000) ||
        (!be32(data + 8) || be32(data + 8) > (size - 12) / 4))
      return false;
    start = be32(data + 12);
    if (start > size - 12)
      return false;
  }
  known = false;
  for (i = 0; i < 5; i++)
    known = known || !memcmp(data + start, versions[i], 4);
  if (!known) /* stbtt_GetFontOffsetForIndex answers -1, and stbtt_InitFont reads from there */
    return false;
  count = be16(data + start + 4);
  if (!count || 12 + ((uint64_t)16) * count > size - start)
    return false;
  for (i_1 = 0; i_1 < count; i_1++) {
    const unsigned char *r = data + start + 12 + 16 * i_1;
    uint64_t offset = be32(r + 8), length = be32(r + 12);
    int k;
    if (!offset || offset > size || length > size - offset)
      return false;
    for (k = 0; k < FT_COUNT; k++) {
      if (f->t[k].present || memcmp(r, names[k], 4)) /* stbtt__find_table takes the first of a name */
        continue;
      f->t[k].present = true;
      f->t[k].offset = (size_t)offset;
      f->t[k].length = (size_t)length;
    }
  }
  cmap = &f->t[FT_CMAP], head = &f->t[FT_HEAD], hhea = &f->t[FT_HHEA], hmtx = &f->t[FT_HMTX], maxp = &f->t[FT_MAXP];
  if (!cmap->present || !head->present || !hhea->present || !hmtx->present || !maxp->present)
    return false;
  if (head->length < 54 || hhea->length < 36 || maxp->length < 6 || cmap->length < 4 ||
      (f->t[FT_KERN].present && f->t[FT_KERN].length < 4))
    return false;
  em = be16(data + head->offset + 18), format = be16(data + head->offset + 50), metrics = be16(data + hhea->offset + 34), subtables = be16(data + cmap->offset + 2);
  f->glyphs = be16(data + maxp->offset + 4);
  f->long_loca = format == 1;
  if (!f->glyphs || em < 16 || em > 16384 || format > 1 || !metrics || metrics > f->glyphs ||
      cmap->length < 4 + ((uint64_t)8) * subtables ||
      hmtx->length < ((uint64_t)4) * metrics + ((uint64_t)2) * (f->glyphs - metrics))
    return false;
  if (f->t[FT_GLYF].present) /* TrueType: loca maps every glyph into glyf */
    return f->t[FT_LOCA].present &&
           f->t[FT_LOCA].length >= ((uint64_t)f->glyphs + 1) * (format ? 4 : 2);
  return f->t[FT_CFF].present && font_cff(f);
}

/* A cmap subtable at s, as stbtt_FindGlyphIndex reads it: its arrays end
 * inside the table, and every code point maps to a glyph of the font or to
 * none (stbtt_GetGlyphHMetrics and stbtt__GetGlyfOffset index hmtx and loca
 * by the glyph, unchecked). */
static bool cmap_subtable(const font_file *f, uint64_t s) {
  const unsigned char *d = f->d + f->t[FT_CMAP].offset;
  uint32_t glyphs = f->glyphs, format;
  unsigned length;
  if (!font_in(f, FT_CMAP, s, 4))
    return false;
  format = be16(d + s);
  
  if (format == 12 || format == 13) {
    if (!font_in(f, FT_CMAP, s, 8)) return false;
    length = be32(d + s + 4);
  } else {
    length = be16(d + s + 2);
  }
  if (!font_in(f, FT_CMAP, s, length)) return false;
  switch (format) {
  case 0: { /* Apple: a byte per code point below length - 6 */
    uint64_t k;
    if (length < 6)
      return false;

    for (k = 6; k < length; k++)
      if (d[s + k] >= glyphs)
        return false;
    return true;
  }
  case 6: {
    uint64_t count;
    uint64_t k;
    if (length < 10)
      return false;
    count = be16(d + s + 8);
    if (length < 10 + 2 * count)
      return false;
    for (k = 0; k < count; k++)
      if (be16(d + s + 10 + 2 * k) >= glyphs)
        return false;
    return true;
  }
  case 4: { /* Windows: segments searched by halves */
    uint32_t twice, segments;
    unsigned power, log;
    uint64_t i;
    if (length < 16) return false;
    twice = be16(d + s + 6), segments = twice / 2;
    if (!segments || (twice & 1) || length < 16 + 8 * segments) return false;
    power = 1, log = 0;
    while (power * 2 <= segments) { power *= 2; log++; }
    if (be16(d + s + 8) != power * 2 || be16(d + s + 10) != log ||
        be16(d + s + 12) != twice - power * 2 ||
        be16(d + s + 12 + 2 * segments) != 65535) return false;
    for (i = 0; i < segments; i++) {
      uint64_t end = be16(d + s + 14 + 2 * i), start = be16(d + s + 16 + 2 * segments + 2 * i);
      uint32_t delta = be16(d + s + 16 + 4 * segments + 2 * i),
               offset = be16(d + s + 16 + 6 * segments + 2 * i);
      if (end < start || (i && start <= be16(d + s + 12 + 2 * i)))
        return false;
      if (!offset) { /* (code point + delta) mod 65536, over the segment */
        uint64_t lo = (uint32_t)((int)start + (int16_t)delta) & 0xffff;
        if (lo + (end - start) > 0xffff || lo + (end - start) >= glyphs)
          return false;
      } else { /* a glyph array the segment's idRangeOffset reaches into */
        uint64_t array = s + 16 + 6 * segments + 2 * i + offset;
        uint64_t k;
        if ((offset & 1) || array + 2 * (end - start + 1) > s + length)
          return false;
        for (k = 0; k <= end - start; k++) {
          uint32_t g = be16(d + array + 2 * k);
          if (g && ((g + delta) & 0xffff) >= glyphs)
            return false;
        }
      }
    }
    return true;
  }
  case 12:
  case 13: { /* Unicode: groups of code points */
    uint64_t groups;
    uint64_t g;
    if (length < 16)
      return false;
    groups = be32(d + s + 12);
    if (groups > (length - 16) / 12)
      return false;
    for (g = 0; g < groups; g++) {
      uint64_t at = s + 16 + 12 * g, first = be32(d + at), last = be32(d + at + 4),
               glyph = be32(d + at + 8);
      if (last < first || last > 0x10ffff || (g && first <= be32(d + at - 8)))
        return false;
      if (format == 12 ? last - first >= glyphs || glyph >= glyphs || glyph + (last - first) >= glyphs
                       : glyph >= glyphs)
        return false;
    }
    return true;
  }
  }
  return false; /* a format stb_truetype stops at an assertion for */
}

/* The encoding records stbtt_InitFont picks a subtable from. */
static bool font_cmap(const font_file *f) {
  const unsigned char *d = f->d + f->t[FT_CMAP].offset;
  uint32_t count = be16(d + 2);
  uint32_t unicode = 0, symbol = 0;
  uint32_t i;
  for (i = 0; i < count; i++) {
    const unsigned char *r = d + 4 + 8 * i;
    uint32_t platform = be16(r), encoding = be16(r + 2), offset = be32(r + 4);
    if (offset < 4 + 8 * count || !font_in(f, FT_CMAP, offset, 2)) return false;
    if (platform == 0 || (platform == 3 && (encoding == 1 || encoding == 10)))
      unicode = offset;
    if (platform == 3 && encoding == 0) symbol = offset;
  }
  return (unicode || symbol) && cmap_subtable(f, unicode ? unicode : symbol);
}

/* The points of the simple glyph g0..g1 of glyf, as stbtt__GetGlyphShapeTT
 * reads them: its flags and coordinates end inside it. */
static bool glyph_points(const unsigned char *d, uint64_t g0, uint64_t g1) {
  unsigned contours = be16(d + g0);
  unsigned points;
  uint64_t p;
  uint64_t flags_start, coordinates;
  unsigned n;
  unsigned i;
  unsigned axis;
  if (g1 - g0 < 12 + 2u * contours) return false;
  points = 0;
  for (i = 0; i < contours; i++) {
    unsigned end = be16(d + g0 + 10 + i * 2);
    if (end < points) return false;
    points = end + 1;
  }
  p = g0 + 12 + 2 * contours + be16(d + g0 + 10 + 2 * contours);
  flags_start = p, coordinates = 0;
  n = points;
  while (points) {
    unsigned flags, run;
    unsigned x;
    unsigned y;
    if (p >= g1) return false;
    flags = d[p++], run = 1;
    if (flags & 8) {
      if (p >= g1) return false;
      run += d[p++];
    }
    if (run > points) return false;
    x = flags & 2 ? 1 : flags & 16 ? 0 : 2;
    y = flags & 4 ? 1 : flags & 32 ? 0 : 2;
    coordinates += run * (x + y);
    points -= run;
  }
  if (coordinates > g1 - p) return false;
  /* Rasterization clips to the declared box. Verify each decoded coordinate
   * lies in it, including control points and repeated flags. */
  for (axis = 0; axis < 2; axis++) {
    int coord = 0, lo = (int16_t)be16(d + g0 + 2 + 2 * axis);
    int hi = (int16_t)be16(d + g0 + 6 + 2 * axis);
    unsigned short_flag = 2u << axis, same = 16u << axis;
    uint64_t flag_pos = flags_start;
    unsigned done;
    for (done = 0; done < n;) {
      unsigned flags = d[flag_pos++], run = 1;
      if (flags & 8) run += d[flag_pos++];
      done += run;
      while (run--) {
        if (flags & short_flag) {
          int delta = d[p++];
          coord += flags & same ? delta : -delta;
        } else if (!(flags & same)) {
          coord += (int16_t)be16(d + p);
          p += 2;
        }
        if (coord < lo || coord > hi) return false;
      }
    }
  }
  return true;
}

typedef struct { const font_file *f; uint8_t *state, *height; uint64_t *points; } glyph_walk;
/* Components of components: what fonts nest (stb_truetype's own recursion
 * has no end), and the points a glyph may expand to, which it lays out in
 * memory. */
#define GLYPH_DEPTH 16
#define GLYPH_POINTS (1u << 18)

/* Glyph index, and every glyph it is a component of; *points is what it
 * expands to. state: 1 being walked (a component of itself: false), 2 done. */
static bool glyph_ok(glyph_walk *w, uint32_t index, int depth, uint64_t *points) {
  const font_file *f = w->f;
  const unsigned char *loca = f->d + f->t[FT_LOCA].offset, *glyf = f->d + f->t[FT_GLYF].offset;
  uint64_t at = (uint64_t)index * (f->long_loca ? 4 : 2), a, b, total = 0;
  unsigned height = 0;
  bool ok = true;
  if (index >= f->glyphs) return false;
  if (w->state[index] == 2) {
    *points = w->points[index];
    return depth + w->height[index] <= GLYPH_DEPTH;
  }
  if (w->state[index] == 1) {
    *points = 0;
    return false;
  }
  w->state[index] = 1;
  if (f->long_loca) {
    a = be32(loca + at);
    b = be32(loca + at + 4);
  } else {
    a = 2 * (uint64_t)be16(loca + at);
    b = 2 * (uint64_t)be16(loca + at + 2);
  }
  if (a > b || b > f->t[FT_GLYF].length || (a < b && b - a < 10))
    ok = false;
  else if (a < b) { /* not empty: at least its header */
    uint32_t contours = be16(glyf + a);
    if (contours && contours < 0x8000) { /* simple */
      ok = glyph_points(glyf, a, b);
      if (ok)
        total = 1 + (uint64_t)be16(glyf + a + 10 + 2 * (contours - 1));
    } else if (contours >= 0x8000) { /* composite */
      uint64_t p = a + 10;
      for (;;) {
        uint32_t flags, component;
        uint64_t sub;
        if (b - p < 4) {
          ok = false;
          break;
        }
        flags = be16(glyf + p);
        component = be16(glyf + p + 2);
        p += 4;
        if (!(flags & 2)) { /* placed by matched points: stb_truetype stops at an assertion */
          ok = false;
          break;
        }
        p += flags & 1 ? 4 : 2;
        p += flags & 8 ? 2 : flags & 64 ? 4 : flags & 128 ? 8 : 0;
        if (p > b || depth == GLYPH_DEPTH || !glyph_ok(w, component, depth + 1, &sub)) {
          ok = false;
          break;
        }
        if (height <= w->height[component]) height = 1 + w->height[component];
        total += 1 + sub;
        if (total > GLYPH_POINTS) {
          ok = false;
          break;
        }
        if (!(flags & 32)) {
          if ((flags & 256) && (b - p < 2 || b - p - 2 < be16(glyf + p))) ok = false;
          break;
        }
      }
    }
  }
  w->height[index] = height;
  w->state[index] = ok ? 2 : 1;
  if (ok)
    w->points[index] = total;
  *points = total;
  return ok;
}

/* The kern table's first subtable, the one stbtt__GetGlyphKernInfoAdvance
 * searches: its pairs end inside the table. */
static bool font_kern(const font_file *f) {
  const unsigned char *d = f->d + f->t[FT_KERN].offset;
  unsigned tables;
  uint64_t at;
  unsigned i;
  if (!f->t[FT_KERN].present) return true;
  tables = be16(d + 2);
  at = 4;
  for (i = 0; i < tables; i++) {
    unsigned length;
    if (!font_in(f, FT_KERN, at, 6)) return false;
    length = be16(d + at + 2);
    if (length < 6 || !font_in(f, FT_KERN, at, length)) return false;
    if (be16(d + at + 4) == 1 && (length < 14 || length < 14 + 6 * be16(d + at + 6)))
      return false;
    at += length;
  }
  return true;
}

/* stbtt__GetCoverageIndex and stbtt__GetGlyphClass read a coverage or class
 * table for any glyph: its arrays end inside the GPOS table. *count bounds
 * the coverage index the first answers. */
static bool gpos_work(uint64_t *left, unsigned count) {
  if (count > *left) return false;
  *left -= count;
  return true;
}

static bool gpos_coverage(const font_file *f, uint64_t at, uint32_t *count, uint64_t *work) {
  const unsigned char *d = f->d + f->t[FT_GPOS].offset;
  uint32_t format, n;
  uint32_t i;
  *count = 0;
  if (!font_in(f, FT_GPOS, at, 4))
    return false;
  format = be16(d + at);
  n = be16(d + at + 2);
  if (format != 1 && format != 2)
    return true; /* it answers -1, and no kerning is read */
  if (!font_in(f, FT_GPOS, at + 4, (format == 1 ? 2 : 6) * (uint64_t)n))
    return false;
  if (format == 1)
    *count = n;
  if (format == 2 && !gpos_work(work, n)) return false;
  for (i = 0; format == 2 && i < n; i++) { /* startCoverageIndex + the range's glyphs */
    uint64_t first = be16(d + at + 4 + 6 * i), last = be16(d + at + 6 + 6 * i),
             index = be16(d + at + 8 + 6 * i);
    if (last >= first && index + (last - first) + 1 > *count)
      *count = (uint32_t)(index + (last - first) + 1);
  }
  return true;
}

static bool gpos_class(const font_file *f, uint64_t at) {
  const unsigned char *d = f->d + f->t[FT_GPOS].offset;
  uint32_t format;
  if (!font_in(f, FT_GPOS, at, 4))
    return false;
  format = be16(d + at);
  if (format == 1) /* a run of glyphs from startGlyphID */
    return font_in(f, FT_GPOS, at, 6) && font_in(f, FT_GPOS, at + 6, 2 * (uint64_t)be16(d + at + 4));
  if (format == 2) /* ranges */
    return font_in(f, FT_GPOS, at + 4, 6 * (uint64_t)be16(d + at + 2));
  return true; /* it answers -1, and no kerning is read */
}

/* A PairPos subtable at t of the GPOS table, as stbtt__GetGlyphGPOSInfoAdvance
 * reads it: the pair kerning of the formats it supports. */
static bool gpos_pair(const font_file *f, uint64_t t, uint64_t *work) {
  const unsigned char *d = f->d + f->t[FT_GPOS].offset;
  uint32_t format, value, coverage;
  if (!font_in(f, FT_GPOS, t, 8))
    return false;
  format = be16(d + t);
  value = be16(d + t + 4) == 68 ? 4 : be16(d + t + 4) == 4 ? 2 : 0;
  if (!gpos_coverage(f, t + be16(d + t + 2), &coverage, work))
    return false;
  if (!value || be16(d + t + 6) || (format != 1 && format != 2))
    return true;
  if (format == 1) { /* a PairSet per glyph of the coverage */
    uint32_t sets;
    uint32_t k;
    if (!font_in(f, FT_GPOS, t, 10))
      return false;
    sets = be16(d + t + 8);
    if (!font_in(f, FT_GPOS, t + 10, 2 * (uint64_t)sets) ||
        coverage > sets || !gpos_work(work, sets))
      return false;
    for (k = 0; k < sets; k++) {
      uint64_t set = t + be16(d + t + 10 + 2 * k);
      if (!font_in(f, FT_GPOS, set, 2) ||
          !font_in(f, FT_GPOS, set + 2, (2 + (uint64_t)value) * be16(d + set)))
        return false;
    }
    return true;
  }
  if (!font_in(f, FT_GPOS, t, 16)) /* format 2: a class matrix */
    return false;
  return gpos_class(f, t + be16(d + t + 8)) && gpos_class(f, t + be16(d + t + 10)) &&
         font_in(f, FT_GPOS, t + 16, (uint64_t)value * be16(d + t + 12) * be16(d + t + 14));
}

/* The lookups stbtt__GetGlyphGPOSInfoAdvance walks: the PairPos ones, direct
 * or through an extension. */
static bool font_gpos(const font_file *f) {
  const unsigned char *d = f->d + f->t[FT_GPOS].offset;
  uint64_t list, work = ((uint64_t)16) * f->t[FT_GPOS].length;
  uint32_t lookups;
  uint32_t i;
  if (!f->t[FT_GPOS].present)
    return true;
  if (!font_in(f, FT_GPOS, 0, 10))
    return false;
  if (be16(d) != 1 || be16(d + 2) > 1)
    return true; /* stb_truetype reads no more of it */
  list = be16(d + 8);
  if (!font_in(f, FT_GPOS, list, 2))
    return false;
  lookups = be16(d + list);
  if (!font_in(f, FT_GPOS, list + 2, 2 * (uint64_t)lookups))
    return false;
  for (i = 0; i < lookups; i++) {
    uint64_t lookup = list + be16(d + list + 2 + 2 * i);
    uint32_t type, subtables;
    uint32_t j;
    if (!font_in(f, FT_GPOS, lookup, 6))
      return false;
    type = be16(d + lookup);
    subtables = be16(d + lookup + 4);
    if (!gpos_work(&work, subtables) || !font_in(f, FT_GPOS, lookup + 6, 2 * (uint64_t)subtables))
      return false;
    for (j = 0; j < subtables; j++) {
      uint64_t table = lookup + be16(d + lookup + 6 + 2 * j);
      if (!font_in(f, FT_GPOS, table, 2)) return false;
      if (type != 2 && type != 9) continue;
      if (type == 9) {
        if (!font_in(f, FT_GPOS, table, 8))
          return false;
        if (be16(d + table) != 1 || be16(d + table + 2) != 2)
          continue;
        table += be32(d + table + 4);
      }
      if (!gpos_pair(f, table, &work))
        return false;
    }
  }
  return true;
}

/* Every glyph, and the kerning: what the rasterizer reads once a text's
 * glyphs are known. */
static bool font_reads(const font_file *f) {
  uint8_t *state;
  uint64_t *points;
  glyph_walk w;
  bool ok;
  uint32_t i;
  if (!font_cmap(f) || !font_kern(f) || !font_gpos(f))
    return false;
  if (!f->t[FT_GLYF].present)
    return true; /* font_tables checked the CFF indexes. */
  state = calloc(f->glyphs, 2);
  points = calloc(f->glyphs, sizeof * points);
  w.f = f;
  w.state = state;
  w.height = state ? state + f->glyphs : NULL;
  w.points = points;
  ok = state && points;
  for (i = 0; ok && i < f->glyphs; i++) {
    uint64_t total;
    ok = glyph_ok(&w, i, 0, &total);
  }
  free(state);
  free(points);
  return ok;
}


static bool font_valid(const unsigned char *data, size_t size) {
  font_file file;
  return font_tables(&file, data, size) && font_reads(&file);
}
