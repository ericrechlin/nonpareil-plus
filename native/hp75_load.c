/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Load Program for the HP-75C: reading what the user chose, and the
 * loader's LIF image (hp75_load.h). The LIF layer is Emu71+'s
 * (third_party/emu71plus-lif). Copyright (c) 2026 the Nonpareil+ authors.
 */
#include "hp75_load.h"
#include "program_listing.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../third_party/emu71plus-lif/lif.h"

/* The LIF types of HP-75 files: those of the HPCC library's discs (371
   files: text E052, BASIC E088, LEX E089, worksheets E08A, ROM files
   E08B), appointments E053, and LIF1 interchange text (1), which the
   HP-75 copies in as it is. */
static const struct { char kind; uint16_t lif; const char *name; } kinds[] = {
    {'B', 0xE088, "BASIC"}, {'L', 0xE089, "LEX"}, {'T', 0xE052, "text"},
    {'W', 0xE08A, "worksheet"}, {'R', 0xE08B, "ROM file"}, {'A', 0xE053, "appointments"},
    {'I', 0x0001, "LIF1 text"},
};

const char *np_hp75_kind_name(char kind)
{
  if (!kind)
    return "BASIC listing";
  for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
    if (kinds[i].kind == kind)
      return kinds[i].name;
  return "HP-75 file";
}
char np_hp75_kind_of_lif(uint16_t lif_type)
{
  for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
    if (kinds[i].lif == lif_type)
      return kinds[i].kind;
  return 0;
}
uint16_t np_hp75_lif_of_kind(char kind)
{
  for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
    if (kinds[i].kind == kind && kinds[i].lif != 1)
      return kinds[i].lif;
  return 0;
}

static np_hp75_load_file *add(np_hp75_load_set *set)
{
  np_hp75_load_file *more = realloc(set->files, (set->count + 1) * sizeof *more);
  if (!more)
    return NULL;
  set->files = more;
  np_hp75_load_file *f = &set->files[set->count++];
  memset(f, 0, sizeof *f);
  return f;
}

/* An HP-75 name from TEXT (LEN characters): trimmed, in capitals, at most 8
   (the HP-75's names; NOMAS: DR.NAM). False if nothing is left, or it does
   not start with a letter or a period. */
static bool hp75_name(const char *text, size_t len, char name[9], bool *shortened)
{
  while (len && text[len - 1] == ' ')
    len--;
  *shortened = len > 8;
  if (len > 8)
    len = 8;
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)text[i];
    if (c <= ' ' || c > '~' || c == ':' || c == '\'' || c == '"')
      return false;
    name[i] = (char)toupper(c);
  }
  name[len] = 0;
  return len && (isalpha((unsigned char)name[0]) || name[0] == '.');
}

/* A LIF image: each HP-75 file in it (the others listed, not loadable). */
static bool read_lif(const uint8_t *bytes, size_t size, np_hp75_load_set *set, char *why, size_t why_size)
{
  size_t sectors = (size + LIF_SECTOR - 1) / LIF_SECTOR;
  if (sectors > LIF_MAX_SECTORS) {
    snprintf(why, why_size, "The file is larger than 16 MB, the largest HP-IL disc.");
    return false;
  }
  uint8_t *volume = malloc(sectors * LIF_SECTOR);
  if (!volume) {
    snprintf(why, why_size, "Out of memory.");
    return false;
  }
  memcpy(volume, bytes, size);
  memset(volume + size, 0xFF, sectors * LIF_SECTOR - size);
  LIFINFO info;
  int rc = LifCheck(volume, (uint32_t)sectors, &info);
  if (rc != LIF_OK) {
    snprintf(why, why_size, "%s", rc == LIF_BLANK ? "The LIF image is blank: it holds no files."
                                                  : LifErrorText(rc, info.fault));
    free(volume);
    return false;
  }
  char label[8];
  snprintf(label, sizeof label, "%s", info.label);
  for (int i = (int)strlen(label) - 1; i >= 0 && label[i] == ' '; i--)
    label[i] = 0;
  snprintf(set->source, sizeof set->source, "LIF image%s%s", label[0] ? " " : "", label);
  LIFFILE lf;
  for (uint32_t i = 0; LifEntry(volume, &info, i, &lf); i++) {
    if (lf.type == 0xFFFF)
      break;
    if (lf.type == 0)
      continue;
    np_hp75_load_file *f = add(set);
    if (!f) {
      snprintf(why, why_size, "Out of memory.");
      free(volume);
      return false;
    }
    bool shortened = false;
    if (!hp75_name(lf.name, strlen(lf.name), f->name, &shortened))
      snprintf(f->name, sizeof f->name, "%.8s", lf.name);
    f->lif_type = lf.type;
    memcpy(f->date, lf.date, 6);
    memcpy(f->impl, lf.impl, 6);
    f->kind = np_hp75_kind_of_lif(lf.type);
    size_t avail = (size_t)lf.blocks * LIF_SECTOR;
    const uint8_t *data = volume + (size_t)lf.start * LIF_SECTOR;
    if (!f->kind) {
      char type[8];
      LifTypeName(lf.type, type);
      snprintf(f->note, sizeof f->note, "not an HP-75 file (LIF type %s)", type);
      continue;
    }
    if (f->kind == 'I') {
      f->bytes = (unsigned)avail;
    } else {
      unsigned len = avail >= NP_HP75_FILE_HEADER ? (unsigned)(data[2] | data[3] << 8) : 0;
      if (avail < NP_HP75_FILE_HEADER || NP_HP75_FILE_HEADER + (size_t)len > avail) {
        snprintf(f->note, sizeof f->note, "damaged: its length is beyond its LIF blocks");
        continue;
      }
      f->bytes = len;
      avail = NP_HP75_FILE_HEADER + (size_t)len;
    }
    if (!isalpha((unsigned char)f->name[0]) && f->name[0] != '.') {
      snprintf(f->note, sizeof f->note, "its name is not one the HP-75 takes");
      continue;
    }
    f->data = malloc(avail);
    if (!f->data) {
      snprintf(why, why_size, "Out of memory.");
      free(volume);
      return false;
    }
    memcpy(f->data, data, avail);
    f->size = avail;
    f->loadable = true;
    if (shortened)
      snprintf(f->note, sizeof f->note, "its LIF name %s is longer than 8 characters", lf.name);
  }
  free(volume);
  if (!set->count) {
    snprintf(why, why_size, "The LIF image holds no files.");
    return false;
  }
  return true;
}

/* A raw HP-75 file: its 18-byte header, and DR.SIZ bytes (a block's padding
   after them allowed). */
static bool read_raw(const uint8_t *bytes, size_t size, const char *file_name, np_hp75_load_set *set)
{
  if (size < NP_HP75_FILE_HEADER)
    return false;
  unsigned len = bytes[2] | bytes[3] << 8;
  char kind = (char)bytes[5];
  if (NP_HP75_FILE_HEADER + (size_t)len > size || size - NP_HP75_FILE_HEADER - len >= LIF_SECTOR ||
      !np_hp75_lif_of_kind(kind))
    return false;
  char name[9];
  bool shortened;
  if (!hp75_name((const char *)bytes + 10, 8, name, &shortened)) {
    /* no name in the header: the file's own */
    const char *base = file_name ? file_name : "";
    for (const char *p = base; *p; p++)
      if (*p == '/' || *p == '\\')
        base = p + 1;
    size_t n = strcspn(base, ".");
    if (!hp75_name(base, n, name, &shortened))
      return false;
  }
  np_hp75_load_file *f = add(set);
  if (!f)
    return false;
  snprintf(set->source, sizeof set->source, "HP-75 file");
  snprintf(f->name, sizeof f->name, "%s", name);
  f->kind = kind;
  f->bytes = len;
  f->lif_type = np_hp75_lif_of_kind(kind);
  memcpy(f->impl, "\x80\x01    ", 6);   /* volume 1, last; no password */
  /* The HP-75's COPY dates the file from its LIF entry: the entry gets the
     file's own date, DR.DAT, seconds from 1899-12-31 00:00 (as the HPCC
     discs' files have it: header and LIF entry agree, to the second). */
  unsigned long secs = (unsigned long)bytes[6] | (unsigned long)bytes[7] << 8 |
                       (unsigned long)bytes[8] << 16 | (unsigned long)bytes[9] << 24;
  long days = (long)(secs / 86400) - 1;   /* days from 1900-01-01 */
  int v[6] = {0, 1, 1, (int)(secs % 86400 / 3600), (int)(secs % 3600 / 60), (int)(secs % 60)};
  int year = 1900;
  for (;;) {
    int in_year = (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) ? 366 : 365;
    if (days < in_year) break;
    days -= in_year;
    year++;
  }
  static const int month_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int month = 0;
  while (month < 11) {
    int n = month_days[month] + (month == 1 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
    if (days < n) break;
    days -= n;
    month++;
  }
  v[0] = year % 100; v[1] = month + 1; v[2] = (int)days + 1;
  for (int i = 0; i < 6; i++)
    f->date[i] = (uint8_t)((v[i] / 10) << 4 | v[i] % 10);
  f->size = NP_HP75_FILE_HEADER + (size_t)len;
  f->data = malloc(f->size);
  if (!f->data) {
    set->count--;
    return false;
  }
  memcpy(f->data, bytes, f->size);
  f->loadable = true;
  return true;
}

/* A BASIC listing: text whose lines are numbered ("10 DISP 1+1"), after
   any "name: NAME" header (the Program Library's listings). */
static bool read_listing(const uint8_t *bytes, size_t size, const char *file_name, np_hp75_load_set *set,
                         char *why, size_t why_size)
{
  for (size_t i = 0; i < size; i++)
    if ((bytes[i] < 32 && bytes[i] != '\n' && bytes[i] != '\r' && bytes[i] != '\t') || bytes[i] == 127)
      return false;
  np_hp75_load_file f = {0};
  np_listing_text comments = {0};
  bool shortened = false, numbered = false;
  size_t start = size >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3) ? 3 : 0;
  size_t marker = sizeof NP_LISTING_MARKER - 1;
  bool model_header = np_listing_has_model_header((const char *)bytes + start);
  bool model_seen = false;
  int lineno = 0;
  for (size_t at = model_header ? start : 0; at < size;) {
    lineno++;
    size_t end = at;
    while (end < size && bytes[end] != '\n' && bytes[end] != '\r')
      end++;
    size_t len = end - at;
    const char *line = (const char *)bytes + at;
    at = end < size && bytes[end] == '\r' && end + 1 < size && bytes[end + 1] == '\n' ? end + 2 : end + 1;
    while (!model_header && len && (line[len - 1] == ' ' || line[len - 1] == '\t'))
      len--;
    if (!len)
      continue;
    if (model_header && *line == '#') {
      size_t length;
      const char *value = np_listing_field_value(line, len, "model", &length);
      if (value) {
        if (model_seen || numbered || length != 3 || memcmp(value, "75c", 3))
          goto fail;
        model_seen = true;
        continue;
      }
      value = np_listing_field_value(line, len, "name", &length);
      if (value) {
        if (numbered || f.name[0] || !hp75_name(value, length, f.name, &shortened))
          goto fail;
      } else if (!(len == marker && !memcmp(line, NP_LISTING_MARKER, len)) &&
                 !np_listing_append(&comments, "%.*s\n", (int)len, line))
        goto fail;
      continue;
    }
    if (model_header && (!model_seen || !isdigit((unsigned char)*line)))
      goto fail;
    if (isdigit((unsigned char)line[0])) {
      numbered = true;
      char **more = realloc(f.lines, (f.line_count + 1) * sizeof *more);
      char *copy = malloc(len + 1);
      if (!more || !copy) {
        free(copy);
        if (more)
          f.lines = more;
        goto fail;
      }
      memcpy(copy, line, len);
      copy[len] = 0;
      f.lines = more;
      f.lines[f.line_count++] = copy;
    } else if (!numbered && len > 5 && !strncasecmp(line, "name:", 5)) {
      const char *v = line + 5;
      size_t n = len - 5;
      while (n && *v == ' ')
        v++, n--;
      if (!hp75_name(v, n, f.name, &shortened))
        f.name[0] = 0;
    } else if (!numbered && len >= 6 && !memcmp(line, "model:", 6)) {
      const char *value = line + 6;
      while (value < line + len && isspace((unsigned char)*value)) value++;
      if (line + len - value != 3 || strncasecmp(value, "75c", 3)) goto fail;
    } else if (!numbered && ((len >= 6 && !memcmp(line, "title:", 6)) ||
                             (len >= 7 && !memcmp(line, "source:", 7)))) {
      if (!np_listing_append(&comments, "# %.*s\n", (int)len, line))
        goto fail;
    } else if (numbered || !memchr(line, ':', len)) {
      goto fail;   /* text that is not a listing */
    }
  }
  if (!f.line_count)
    goto fail;
  if (!f.name[0]) {
    const char *base = file_name ? file_name : "";
    for (const char *p = base; *p; p++)
      if (*p == '/' || *p == '\\')
        base = p + 1;
    if (!hp75_name(base, strcspn(base, "."), f.name, &shortened))
      snprintf(f.name, sizeof f.name, "PROGRAM");
  }
  np_hp75_load_file *slot = add(set);
  if (!slot)
    goto fail;
  f.bytes = (unsigned)f.line_count;
  f.loadable = true;
  if (shortened)
    snprintf(f.note, sizeof f.note, "its name is shortened to 8 characters");
  f.comments = comments.s;
  *slot = f;
  snprintf(set->source, sizeof set->source, "BASIC listing");
  return true;
fail:
  for (size_t i = 0; i < f.line_count; i++)
    free(f.lines[i]);
  free(f.lines);
  free(comments.s);
  if (model_header) snprintf(why, why_size, "Line %d: invalid HP-75 BASIC listing.", lineno);
  return false;
}

char *np_hp75_basic_listing(const np_hp75_load_file *file) {
  if (!file || file->kind || !file->line_count)
    return NULL;
  np_listing_text text = {0};
  bool ok = np_listing_header(&text, "75c") && np_listing_field(&text, "name", file->name);
  if (ok && file->comments)
    ok = np_listing_append(&text, "%s", file->comments);
  for (size_t i = 0; ok && i < file->line_count; i++) {
    const char *line = file->lines[i];
    ok = isdigit((unsigned char)*line) && !strpbrk(line, "\r\n") &&
         np_listing_append(&text, "%s\n", line);
  }
  if (ok)
    return text.s;
  free(text.s);
  return NULL;
}

bool np_hp75_load_read(const uint8_t *bytes, size_t size, const char *file_name,
                       np_hp75_load_set *set, char *why, size_t why_size)
{
  memset(set, 0, sizeof *set);
  if (why_size)
    why[0] = 0;
  if (!bytes || !size) {
    snprintf(why, why_size, "The file is empty.");
    return false;
  }
  if (size >= 2 * LIF_SECTOR && bytes[0] == 0x80 && bytes[1] == 0x00)
    return read_lif(bytes, size, set, why, why_size) || (np_hp75_load_free(set), false);
  if (read_raw(bytes, size, file_name, set))
    return true;
  char error[128];
  char *text = np_listing_decode(bytes, size, error, sizeof error);
  if (text) {
    bool ok = read_listing((const uint8_t *)text, strlen(text), file_name, set, why, why_size);
    free(text);
    if (ok) return true;
  }
  np_hp75_load_free(set);
  if (why_size && why[0])
    return false;
  snprintf(why, why_size, "This is not an HP-75 file: not a LIF image, an HP-75 file (BASIC, LEX, text ...) "
           "or a BASIC listing with numbered lines.");
  return false;
}

bool np_hp75_load_read_file(const char *path, np_hp75_load_set *set, char *why, size_t why_size)
{
  memset(set, 0, sizeof *set);
  FILE *f = path ? fopen(path, "rb") : NULL;
  if (!f) {
    snprintf(why, why_size, "The file cannot be opened.");
    return false;
  }
  size_t cap = (size_t)LIF_MAX_SECTORS * LIF_SECTOR;
  uint8_t *bytes = malloc(cap + 1);
  size_t n = bytes ? fread(bytes, 1, cap + 1, f) : 0;
  fclose(f);
  bool ok = false;
  if (!bytes)
    snprintf(why, why_size, "Out of memory.");
  else if (n > cap)
    snprintf(why, why_size, "The file is larger than 16 MB, the largest HP-IL disc.");
  else
    ok = np_hp75_load_read(bytes, n, path, set, why, why_size);
  free(bytes);
  return ok;
}

void np_hp75_load_free(np_hp75_load_set *set)
{
  if (!set)
    return;
  for (size_t i = 0; i < set->count; i++) {
    free(set->files[i].data);
    free(set->files[i].comments);
    for (size_t k = 0; k < set->files[i].line_count; k++)
      free(set->files[i].lines[k]);
    free(set->files[i].lines);
  }
  free(set->files);
  memset(set, 0, sizeof *set);
}

bool np_hp75_load_image(const np_hp75_load_set *set, const bool *chosen, const char *path,
                        char *why, size_t why_size)
{
  uint32_t medium = LIF_SECTORS_128K, dir = LifDefaultDirSectors(medium);
  size_t need = 2, entries = 0;
  for (size_t i = 0; i < set->count; i++)
    if (set->files[i].data && (chosen ? chosen[i] : set->files[i].loadable)) {
      entries++;
      need += (set->files[i].size + LIF_SECTOR - 1) / LIF_SECTOR;
    }
  /* A cassette has just 128 directory entries, even for one-sector files. */
  if (need + dir > medium || entries > dir * LIF_ENTRIES) {
    medium = LIF_SECTORS_16M;
    dir = LifDefaultDirSectors(medium);
  }
  need += dir;
  if (need > medium || entries > dir * LIF_ENTRIES) {
    snprintf(why, why_size, "The files chosen do not fit on a 16 MB disc.");
    return false;
  }
  uint8_t *volume = calloc(need, LIF_SECTOR);
  uint32_t phys = 2 + dir;
  bool ok = volume && LifCreate(volume, phys, medium, dir, "LOADER", NULL) == LIF_OK;
  for (size_t i = 0; ok && i < set->count; i++) {
    const np_hp75_load_file *f = &set->files[i];
    if (!f->data || !(chosen ? chosen[i] : f->loadable))
      continue;
    ok = LifAddFile(volume, (uint32_t)need, &phys, f->name, f->lif_type, f->impl, f->date, f->data,
                    (uint32_t)f->size) == LIF_OK;
  }
  FILE *out = ok ? fopen(path, "wb") : NULL;
  ok = out && fwrite(volume, LIF_SECTOR, phys, out) == phys;
  if (out && fclose(out) != 0)
    ok = false;
  free(volume);
  if (!ok)
    snprintf(why, why_size, "The loader's image could not be written to %s.", path ? path : "");
  return ok;
}
