/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The "DM Style" HP-41 screen (native/dm41.h). */
#include "dm41.h"
#include "hp41_font.h"
#include "app.h"
#include "stack_y.h"
#include "display.h"
#include "calcdef.h"
#include "memory_edit.h"
#include "face.h"
#include "face_raster.h"
#include "hp41_program.h"
#include "program_memory.h"
#include "printer.h"
#include <stdio.h>
#include <stdlib.h>
#include "segment_coverage.h"
#include <math.h>
#include <string.h>

/* The row of Alpha or Y, and of the line before the current one. */
enum { NP_DM41_BASIC_ROW = NP_DM41_LINES - 1 };

/* The registers and flags, by address. */
enum { REG_T, REG_Z, REG_Y, REG_X, REG_FLAGS = 14, REG_E = 15 };

static unsigned nibble(uint64_t v, int n) { return (unsigned)(v >> (4 * n)) & 15; }
static bool flag(uint64_t flags, int n) { return flags >> (55 - n) & 1; }

static void blank(np_dm41_line *line) {
  memset(line->text, ' ', NP_DM41_COLS);
  memset(line->mark, ' ', NP_DM41_COLS);
  line->text[NP_DM41_COLS] = line->mark[NP_DM41_COLS] = 0;
}

/* The character of an alpha byte for the lettering of the information lines. */
static char alpha_character(unsigned byte) {
  return byte >= 0x20 && byte <= 0x7e ? (char)byte : '?';
}

static bool punctuation(char c) { return c == '.' || c == ',' || c == ':'; }

static void alpha_cells(const uint8_t *bytes, size_t n, np_dm41_line *line) {
  int cell = 0;
  blank(line);
  for (size_t i = 0; i < n; i++) {
    char c = (char)bytes[i];
    if (punctuation(c) && cell > 0 && line->mark[cell - 1] == ' ') {
      line->mark[cell - 1] = c;
      continue;
    }
    if (cell == NP_DM41_COLS)
      break;
    line->text[cell++] = c;
  }
}

void np_dm41_alpha_line(const char *text, np_dm41_line *line) {
  alpha_cells((const uint8_t *)text, strlen(text), line);
}

/* Round to the first n of the ten mantissa digits, half up. */
static void round_digits(int digit[11], int *exponent, int n) {
  if (n >= 10)
    return;
  bool up = digit[n] >= 5;
  for (int i = n; i < 10; i++)
    digit[i] = 0;
  for (int i = n - 1; up && i >= 0; i--) {
    up = digit[i] == 9;
    digit[i] = up ? 0 : digit[i] + 1;
  }
  if (up) {                     /* 9.99... became 10 */
    digit[0] = 1;
    (*exponent)++;
  }
}

/* As round_digits, but the 41 cuts 9.999999999 E99 short: it has no E100. */
static void round_shown(int digit[11], int *exponent, int n) {
  int kept[11], e = *exponent;
  memcpy(kept, digit, sizeof kept);
  round_digits(digit, exponent, n);
  if (*exponent > 99) {
    memcpy(digit, kept, sizeof kept);
    *exponent = e;
  }
}

void np_dm41_format(uint64_t value, uint64_t flags, np_dm41_line *line) {
  blank(line);
  if (nibble(value, 13) == 1) {           /* an alpha string: up to six characters */
    uint8_t bytes[6];
    size_t n = 0;
    for (int i = 5; i >= 0; i--) {
      unsigned byte = (unsigned)(value >> (8 * i)) & 0xff;
      if (byte || n)
        bytes[n++] = (uint8_t)byte;
    }
    alpha_cells(bytes, n, line);
    return;
  }
  int digit[11] = {0};
  bool zero = true;
  for (int i = 0; i < 10; i++) {
    digit[i] = (int)nibble(value, 12 - i);
    zero = zero && !digit[i];
  }
  int exponent = (int)(nibble(value, 1) * 10 + nibble(value, 0));
  if (nibble(value, 2) == 9)
    exponent -= 100;
  if (zero)
    exponent = 0;
  int places = flag(flags, 36) * 8 + flag(flags, 37) * 4 + flag(flags, 38) * 2 + flag(flags, 39);
  bool fix = flag(flags, 40), eng = flag(flags, 41);
  char point = flag(flags, 28) ? '.' : ',', group = flag(flags, 28) ? ',' : '.';
  line->text[0] = nibble(value, 13) == 9 ? '-' : ' ';

  if (fix && !eng && exponent < 10) {
    int d[11], e = exponent, significant = exponent + 1 + places;
    memcpy(d, digit, sizeof d);
    bool shown = zero || significant > 0;
    if (!zero && significant == 0 && d[0] >= 5) {   /* rounds up into the last place */
      memset(d, 0, sizeof d);
      d[0] = 1;
      e++;
      shown = true;
    } else if (shown && !zero) {
      round_digits(d, &e, significant < 10 ? significant : 10);
    }
    if (shown && e < 10) {
      int whole = e >= 0 ? e + 1 : 1;
      int decimals = places < 10 - whole ? places : 10 - whole;
      int cell = 1;
      for (int i = 0; i < whole + decimals; i++, cell++) {
        int at = e >= 0 ? i : i + e;    /* digit index: negative before the first */
        line->text[cell] = (char)('0' + (at >= 0 && at < 10 ? d[at] : 0));
        int left = whole - 1 - i;
        if (left == 0 && (places || flag(flags, 29)))   /* FIX 0, CF 29: a bare integer */
          line->mark[cell] = point;
        else if (left > 0 && left % 3 == 0 && flag(flags, 29))
          line->mark[cell] = group;
      }
      return;
    }
  }
  /* SCI and ENG, and a FIX number that does not fit: a mantissa of up to eight
   * digits and a signed exponent of two. */
  int d[11], e = exponent;
  memcpy(d, digit, sizeof d);
  int significant = places + 1;
  round_shown(d, &e, significant < 10 ? significant : 10);
  int lead = 1;
  if (eng) {
    int down = ((e % 3) + 3) % 3;
    lead = down + 1;
  }
  int shown = significant < 8 ? significant : 8;
  if (shown < lead)
    shown = lead;
  for (int i = 0; i < shown; i++)
    line->text[1 + i] = (char)('0' + (i < 10 ? d[i] : 0));
  line->mark[lead] = point;
  int power = e - (lead - 1);
  int size = power < 0 ? -power : power;
  line->text[9] = power < 0 ? '-' : ' ';
  line->text[10] = (char)('0' + size / 10 % 10);
  line->text[11] = (char)('0' + size % 10);
}

/* ---- system information ---------------------------------------------------- */

/* The date of a day counted from 1 January 1900 (proleptic Gregorian). */
static void date_of(uint64_t day, int *year, int *month, int *date) {
  long z = (long)day - 25567 + 719468;     /* days since 1 March of year 0 */
  long era = z / 146097, doe = z - era * 146097;
  long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  long doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  *date = (int)(doy - (153 * mp + 2) / 5 + 1);
  *month = (int)(mp < 10 ? mp + 3 : mp - 9);
  *year = (int)(yoe + era * 400 + (*month <= 2));
}

/* The Time module's alarm buffer (header AA, its length in registers): per alarm,
 * in the order they are due, its time as eleven BCD digits of tenths of a second
 * since 1900, a repeat flag and the count of message registers; then the repeat
 * interval, if flagged, and the message. */
static void alarm_info(const np_mem_layout *l, bool day_first, np_dm41_info *info) {
  unsigned count = 0;
  for (unsigned at = 0x0c0; l->buffers && at < l->buffer_end; at += l->buffer_length[at]) {
    if (!l->buffer_length[at])
      break;
    if (l->ram[at] >> 48 != 0xaa)
      continue;
    unsigned last = at + l->buffer_length[at] - 1;     /* the terminator */
    for (unsigned i = at + 1; i < last;) {
      uint64_t alarm = l->ram[i];
      unsigned repeat = nibble(alarm, 2) != 0, words = nibble(alarm, 0);
      if (i + 1 + repeat + words > last)
        break;
      if (!count++) {                                  /* the next one due */
        size_t n = 0;
        for (unsigned r = 0; r < words; r++)
          for (int b = 6; b >= 0; b--) {
            unsigned byte = (unsigned)(l->ram[i + 1 + repeat + r] >> (8 * b)) & 0xff;
            if ((byte || n) && n + 1 < sizeof info->left)
              info->left[n++] = alpha_character(byte);
          }
        if (!n) {
          uint64_t tenths = 0;
          for (int d = 13; d >= 3; d--)
            tenths = tenths * 10 + nibble(alarm, d);
          int year, month, date;
          date_of(tenths / 864000, &year, &month, &date);
          unsigned seconds = (unsigned)(tenths % 864000 / 10);
          snprintf(info->left, sizeof info->left, day_first ? "%02d.%02d.%04d  %02u:%02u"
                                                            : "%02d/%02d/%04d  %02u:%02u",
                   day_first ? date : month, day_first ? month : date, year,
                   seconds / 3600, seconds / 60 % 60);
        }
      }
      i += 1 + repeat + words;
    }
  }
  if (!count)
    snprintf(info->left, sizeof info->left, "No alarms pending");
  snprintf(info->right, sizeof info->right, "(%02u)", count);
}

/* Free program registers / free Extended Memory, and SIZE. */
static void memory_info(np_app *a, const np_mem_layout *l, np_dm41_info *info) {
  if (!l->curtains || !l->buffers)
    return;
  unsigned capacity = l->present[0x040] ? 124 : 0;
  if (capacity)
    capacity += (l->present[0x201] ? 238 : 0) + (l->present[0x301] ? 238 : 0);
  np_mem_xm_file files[64];
  unsigned count = 0, used = 0;
  if (capacity && np_mem_xm_report(a, files, 64, &count) == NP_MEM_OK)
    for (unsigned i = 0; i < count && i < 64; i++)
      used += files[i].length + 2;
  snprintf(info->left, sizeof info->left, "Free MEM: %u/%u", l->end - l->buffer_end,
           used < capacity ? capacity - used : 0);
  snprintf(info->right, sizeof info->right, "SIZE: %03u", l->main_end - l->data);
}

/* The current program's name and line, and the printer's mode.  The 82143A's mode
 * is its switch: the calculator copies that into flags 15 and 16 only when it next
 * uses the printer.  Other printers have the flags. */
static void program_info(np_app *a, uint64_t flags, np_dm41_info *info) {
  int mode = np_printer_mode(a, -1);
  if (mode < 0)
    mode = flag(flags, 15) ? PRINTER_MODE_TRACE : flag(flags, 16) ? PRINTER_MODE_NORM : PRINTER_MODE_MAN;
  /* Register e ends in the line number PRGM mode shows, FFF when the ROM no longer
   * knows it: then it is the step after the one the pointer is in. */
  unsigned program = 0, before = np_hp41_pointer_step(a->sim, &program, false);
  uint64_t e = 0;
  unsigned line = sim_read_ram(a->sim, REG_E, &e) && (e & 0xfff) != 0xfff ? (unsigned)(e & 0xfff) : before + 1;
  np_program_info items[64];
  size_t count = np_progmem_catalog(a, items, 64);
  const char *name = "<noname>";
  int total = 0;
  if (program < count && program < 64) {
    if (items[program].name[0] != '(')
      name = items[program].name;
    np_hp41_listing *listing = malloc(sizeof *listing);
    if (listing) {
      total = np_hp41_read_program(a, program, listing);
      free(listing);
    }
  }
  snprintf(info->left, sizeof info->left, "Program: %.12s  L: %03u/%04d", name, line, total < 1 ? 1 : total);          /* an empty one is its .END. */
  snprintf(info->right, sizeof info->right, "PRN: %s",
           !flag(flags, 55) ? "N/A" : !flag(flags, 21) ? "OFF"
           : mode == PRINTER_MODE_TRACE ? "TRA" : mode == PRINTER_MODE_NORM ? "NRM" : "MAN");
}

static void system_info(np_app *a, uint64_t flags, np_dm41_info info[NP_DM41_INFO]) {
  np_mem_layout *layout = malloc(sizeof *layout);
  if (layout && np_mem_layout_read(a, layout)) {
    alarm_info(layout, flag(flags, 31), &info[0]);
    memory_info(a, layout, &info[1]);
  }
  free(layout);
  program_info(a, flags, &info[2]);
}

/* ---- program lines --------------------------------------------------------- */

static void program_line(int number, const char *step, const uint8_t *alpha, size_t alpha_count,
                         np_dm41_line *line) {
  /* the listing's spellings of the display's own characters */
  static const struct { const char *from; char to[3]; } spelled[] = {
      {"CLSIGMA", {'C', 'L', NP_DM41_SIGMA}}, {"SIGREG", {NP_DM41_SIGMA, 0}},
      {"SIGMA", {NP_DM41_SIGMA}}, {"#", {NP_DM41_NOT_EQUAL}}, {"^", {NP_DM41_UP}}};
  char text[128];
  size_t n = (size_t)snprintf(text, sizeof text, "%02d", number), room = sizeof text - 8;
  bool append = step[0] == '\x01';        /* text appended to Alpha */
  if (append)
    step++;
  if (step[0] != '"')
    text[n++] = ' ';
  bool quoted = false;
  for (const char *p = step; *p && n < room;) {
    if (!quoted && *p == '"') {            /* alpha: the text mark, and no quotes */
      if (n && text[n - 1] == ' ' && p != step)
        n--;
      text[n++] = NP_DM41_TEXT_MARK;
      if (append)
        text[n++] = NP_DM41_APPEND;
      quoted = true;
      p++;
      if (alpha) {                         /* the bytes themselves */
        for (size_t i = 0; i < alpha_count && n < room; i++)
          text[n++] = (char)alpha[i];
        break;
      }
      continue;
    }
    if (quoted && *p == '"' && !p[1])
      break;
    size_t s = 0, count = sizeof spelled / sizeof *spelled;
    while (!quoted && s < count && strncmp(p, spelled[s].from, strlen(spelled[s].from)))
      s++;
    if (!quoted && s < count) {
      if (!strcmp(spelled[s].from, "SIGREG")) {
        text[n++] = NP_DM41_SIGMA;
        memcpy(text + n, "REG", 3);
        n += 3;
      } else {
        for (int i = 0; i < 3 && spelled[s].to[i]; i++)
          text[n++] = spelled[s].to[i];
      }
      p += strlen(spelled[s].from);
    } else {
      text[n++] = *p++;
    }
  }
  /* cells, punctuation joining the character before it; the last twelve */
  char cell[sizeof text], mark[sizeof text];
  size_t cells = 0;
  for (size_t i = 0; i < n; i++) {
    if (punctuation(text[i]) && cells && mark[cells - 1] == ' ') {
      mark[cells - 1] = text[i];
      continue;
    }
    cell[cells] = text[i];
    mark[cells++] = ' ';
  }
  blank(line);
  size_t from = cells > NP_DM41_COLS ? cells - NP_DM41_COLS : 0;
  memcpy(line->text, cell + from, cells - from);
  memcpy(line->mark, mark + from, cells - from);
}

void np_dm41_program_line(int number, const char *step, np_dm41_line *line) {
  program_line(number, step, NULL, 0, line);
}

void np_dm41_step_line(int number, const np_hp41_step *step, np_dm41_line *line) {
  program_line(number, step->display, step->alpha_count ? step->alpha : NULL, step->alpha_count, line);
}

/* The lines a program view lists, the calculator's own among them. */
static int program_rows(np_dm41_program_view view) {
  static const int rows[NP_DM41_PROGRAM_VIEWS] = {6, 8, 1, 4};
  return rows[view];
}

static void blank_line(np_dm41_line line[], unsigned *blanks, int row) {
  np_dm41_alpha_line("BLANK", &line[row]);
  *blanks |= 1u << row;
}

/* The lines of a list around the current one, which is the calculator's own, and
 * the list's header.  As on the DM41X, the current line moves within the list,
 * which scrolls only when the line would leave it; "00 REG" is listed only while
 * it is the current line.  Past the program's end the rows are empty. */
static void program_lines(np_app *a, np_dm41 *dm, np_dm41_line line[NP_DM41_ROWS], int *row,
                          np_dm41_info info[NP_DM41_INFO]) {
  unsigned program = 0, before = np_hp41_pointer_step(a->sim, &program, false);
  uint64_t e = 0;
  int current = sim_read_ram(a->sim, REG_E, &e) && (e & 0xfff) != 0xfff ? (int)(e & 0xfff) : (int)before + 1;
  np_hp41_listing *listing = malloc(sizeof *listing);
  int total = listing ? np_hp41_read_program(a, program, listing) : -1;
  /* While a command is being keyed the calculator already numbers it as the next
   * line: the steps after it will each move up one. */
  const char *shown = np_display_text(a);
  int keyed = shown && atoi(shown) == current + 1;
  int at = current + keyed, rows = program_rows(dm->program_view);
  if (dm->listed != (int)program + 1)
    dm->top = 1;
  dm->listed = (int)program + 1;
  int top = 0;
  if (at) {
    if (dm->top < 1)
      dm->top = 1;
    if (dm->top > at)
      dm->top = at;
    if (dm->top < at - rows + 1)
      dm->top = at - rows + 1;
    top = dm->top;
  }
  *row = at - top;
  for (int i = 0; i < rows; i++) {
    int number = top + i, step = number > at ? number - keyed : number;    /* 1-based */
    if (number != at && step >= 1 && step <= total)
      np_dm41_step_line(number, &listing->step[step - 1], &line[i]);
  }
  if (dm->program_view != NP_DM41_ONE) {
    const char *name = total >= 0 && listing->name[0] != '(' ? listing->name : "<noname>";
    snprintf(info[0].left, sizeof info[0].left, "Program: %.14s", name);
    snprintf(info[0].right, sizeof info[0].right, "Line: %03d/%04d", current, total < 1 ? 1 : total);
  }
  free(listing);
}

bool np_dm41_multiline(const np_app *a) {
  return a && a->dm41 && a->dm41->program && a->dm41->program_view != NP_DM41_ONE;
}

void np_dm41_free(np_dm41 *dm) {
  if (dm)
    np_segment_coverage_free(dm->small);
  free(dm);
}

unsigned np_dm41_views(const np_dm41 *dm) {
  return (unsigned)dm->view + NP_DM41_VIEWS * (unsigned)dm->program_view;
}

void np_dm41_set_views(np_dm41 *dm, unsigned views) {
  if (views >= NP_DM41_VIEWS * NP_DM41_PROGRAM_VIEWS)
    views = 0;
  dm->view = (np_dm41_view)(views % NP_DM41_VIEWS);
  dm->program_view = (np_dm41_program_view)(views / NP_DM41_VIEWS);
  dm->read = false;
}

void np_dm41_next_view(np_app *a) {
  if (!a || !a->dm41)
    return;
  uint64_t flags = 0;
  if (a->sim && sim_read_ram(a->sim, REG_FLAGS, &flags) && flag(flags, 52))
    a->dm41->program_view = (a->dm41->program_view + 1) % NP_DM41_PROGRAM_VIEWS;
  else
    a->dm41->view = (a->dm41->view + 1) % NP_DM41_VIEWS;
  np_set_changed(a, true);  /* DISP is a user choice. Restoring a view uses np_dm41_set_views. */
  a->dm41->read = false;
  a->dirty = true;
}

static bool screen_on(const np_app *a) {
  for (int i = 0; i < NP_DM41_COLS; i++)
    if (a->display[i])
      return true;
  return false;
}

bool np_dm41_refresh(np_app *a) {
  np_dm41 *dm = a ? a->dm41 : NULL;
  if (!dm || !a->sim)
    return false;
  np_dm41_line line[NP_DM41_ROWS];
  for (int i = 0; i < NP_DM41_ROWS; i++)
    blank(&line[i]);
  unsigned blanks = 0;
  int current_row = 0;
  int printer = np_printer_mode(a, -1);
  np_dm41_info info[NP_DM41_INFO];
  memset(info, 0, sizeof info);
  bool program = false;
  if (screen_on(a)) {
    /* While a program runs the lines keep what they showed when it last waited. */
    uint64_t cycle = sim_get_cycle_count(a->sim);
    if (!np_stack_y_idle(a) || (dm->read && dm->cycle == cycle && dm->printer == printer))
      return false;
    uint64_t flags = 0, value = 0;
    if (!sim_read_ram(a->sim, REG_FLAGS, &flags))
      return false;
    program = flag(flags, 52);
    if (program) {
      if (dm->program_view == NP_DM41_ONE) {
        char alpha[NP_MEM_ALPHA_CAPACITY + 1];
        if (np_mem_alpha_read(a, alpha) == NP_MEM_OK && alpha[0])
          np_dm41_alpha_line(alpha, &line[NP_DM41_BASIC_ROW]);
        else
          blank_line(line, &blanks, NP_DM41_BASIC_ROW);
        system_info(a, flags, info);
      } else {
        program_lines(a, dm, line, &current_row, info);
      }
    } else if (dm->view == NP_DM41_STACK) {
      for (int i = 0; i < 3; i++)
        if (sim_read_ram(a->sim, (addr_t)(REG_T + i), &value))
          np_dm41_format(value, flags, &line[i + NP_DM41_BASIC_ROW - 2]);
    } else if (dm->view == NP_DM41_XA) {
      char alpha[NP_MEM_ALPHA_CAPACITY + 1];
      if (np_mem_alpha_read(a, alpha) == NP_MEM_OK && alpha[0])
        np_dm41_alpha_line(alpha, &line[NP_DM41_BASIC_ROW]);
      else
        blank_line(line, &blanks, NP_DM41_BASIC_ROW);
    } else if (sim_read_ram(a->sim, REG_Y, &value)) {
      np_dm41_format(value, flags, &line[NP_DM41_BASIC_ROW]);
    }
    if (!program && dm->view != NP_DM41_STACK)
      system_info(a, flags, info);
    dm->cycle = cycle;
    dm->read = true;
  } else {
    dm->read = false;
  }
  dm->printer = printer;
  if (program == dm->program && blanks == dm->blank && current_row == dm->row &&
      !memcmp(line, dm->line, sizeof line) && !memcmp(info, dm->info, sizeof info))
    return false;
  dm->blank = blanks;
  dm->row = current_row;
  dm->program = program;
  memcpy(dm->line, line, sizeof line);
  memcpy(dm->info, info, sizeof info);
  return true;
}

/* The display's code for an Alpha byte, as the calculator's ROM chooses it: the
 * one with every segment lit for a byte it has no character for. */
static unsigned display_code(unsigned byte) {
  enum { ALL = 0x3a };
  static const uint8_t low[] = {0x46, 0x4b, ALL, ALL, 0x49, 0x4a, 0x48, ALL, ALL, ALL, ALL, ALL, 0x4c, 0x4f};
  if (byte < 0x20)
    return byte < sizeof low ? low[byte] : byte == 0x1d ? 0x4d : ALL;
  if (byte < 0x40)
    return byte;
  if (byte < 0x60)
    return byte - 0x40;
  if (byte <= 0x65)
    return byte == 0x60 ? 0x47 : byte - 0x20;
  return byte == 0x7e ? 0x4e : byte == 0x7f ? 0x40 : ALL;
}

int np_dm41_code(char c) {
  return punctuation(c) ? 0x20 : (int)display_code((unsigned char)c);
}

/* The segments of a character, from the calculator's own character table. */
static uint32_t segments(const segment_bitmap_t *generator, char c, char mark) {
  /* punctuation with no character to join has a cell to itself */
  uint32_t lit = punctuation(c) ? 0 : (uint32_t)generator[display_code((unsigned char)c)];
  if (punctuation(c))
    mark = c;
  if (mark == '.')
    lit |= SEGMENTS_PERIOD;
  else if (mark == ',')
    lit |= SEGMENTS_COMMA;
  else if (mark == ':')
    lit |= SEGMENTS_COLON;
  return lit;
}

static const segment_bitmap_t *character_table(const np_app *a) {
  return a && a->sim ? calcdef_get_char_gen(sim_get_calcdef(a->sim), (char *)"coconut_lcd_0") : NULL;
}

bool np_dm41_segments(np_app *a, const np_dm41_line *line, uint32_t lit[NP_DM41_COLS]) {
  const segment_bitmap_t *generator = character_table(a);
  if (!generator)
    return false;
  for (int d = 0; d < NP_DM41_COLS; d++)
    lit[d] = segments(generator, line->text[d], line->mark[d]);
  return true;
}

/* Text in the face's lettering, its capitals centred on y, from x or ending there.
 * A face's font subset has no slash: it is drawn as a stroke. */
static void words(np_app *a, uint32_t *mask, int w, int h, double x, double size,
                  bool right, const char *text) {
  double slash = size * 0.32, width = 0;
  char piece[NP_DM41_INFO_TEXT];
  for (int draw = right ? 0 : 1; draw < 2; draw++) {
    double pen = right && draw ? x - width : x;
    for (const char *p = text;;) {
      size_t n = strcspn(p, "/");
      for (size_t i = 0; i < n; i++)
        piece[i] = strchr("\"`{}~", p[i]) ? '?' : p[i];
      piece[n] = 0;
      double advance = n ? np_face_text_width(a->face, piece, size) : 0;
      np_face_draw d = {.fill = 0xffffffffu, .stroke = 0};
      if (draw && n) {
        d.kind = NP_FACE_TEXT;
        d.x = pen;
        d.y = h / 2.0;
        d.size = size;
        d.text = piece;
      }
      uint32_t *ink = draw && n ? malloc((size_t)w * h * sizeof *ink) : NULL;
      if (ink && np_face_paint_item(a->face, &d, ink, w, h))
        for (int i = 0; i < w * h; i++)
          if ((ink[i] & 0xff) > (mask[i] & 0xff))
            mask[i] = ink[i];
      free(ink);
      pen += advance;
      width += draw ? 0 : advance;
      p += n;
      if (!*p)
        break;
      if (draw) {
        np_face_draw stroke = {.kind = NP_FACE_LINE, .x = pen + slash * 0.12, .y = h / 2.0 + size * 0.37,
                               .w = slash * 0.76, .h = -size * 0.74, .width = size * 0.085,
                               .fill = 0xffffffffu};
        ink = malloc((size_t)w * h * sizeof *ink);
        if (ink && np_face_paint_item(a->face, &stroke, ink, w, h))
          for (int i = 0; i < w * h; i++)
            if ((ink[i] & 0xff) > (mask[i] & 0xff))
              mask[i] = ink[i];
        free(ink);
      }
      pen += slash;
      width += draw ? 0 : slash;
      p++;
    }
  }
}

/* The width words() gives a text. */
static double words_width(const np_app *a, const char *text, double size) {
  double width = 0;
  for (const char *p = text;;) {
    char piece[NP_DM41_INFO_TEXT];
    size_t n = strcspn(p, "/");
    memcpy(piece, p, n);
    piece[n] = 0;
    width += n ? np_face_text_width(a->face, piece, size) : 0;
    if (!p[n])
      return width;
    width += size * 0.32;
    p += n + 1;
  }
}

/* Lines of words, each `h` high, from `top` down.  A line too long for the
 * screen is lettered smaller. */
static void paint_info(np_app *a, int top, int h, double size, int rows, uint32_t fg) {
  kml_t *k = a->kml;
  int w = k->display_size.width;
  if (!a->face || w <= 0 || h <= 0 || !a->dm41->info[0].left[0])
    return;
  double margin = w * 0.025;
  uint32_t *mask = malloc((size_t)w * h * sizeof *mask);
  for (int row = 0; mask && row < rows; row++) {
    memset(mask, 0, (size_t)w * h * sizeof *mask);
    const np_dm41_info *info = &a->dm41->info[row];
    double need = words_width(a, info->left, size) + words_width(a, info->right, size) + size * 0.8;
    double fit = fmin(size, size * (w - 2 * margin) / need);
    words(a, mask, w, h, margin, fit, false, info->left);
    words(a, mask, w, h, w - margin, fit, true, info->right);
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
        int px = k->display_offset.x + x, py = top + row * h + y;
        uint8_t ink = mask[y * w + x] & 0xff;
        if (ink && px >= 0 && py >= 0 && px < a->width && py < a->height) {
          uint32_t *at = &a->pixels[py * a->width + px];
          *at = np_segment_coverage_blend(*at, fg, ink);
        }
      }
  }
  free(mask);
}

/* A row of cells, their tops at y; `scale` of the face's digit pitch. */
static void paint_cells(np_app *a, const np_segment_coverage *ink, const uint32_t cells[NP_DM41_COLS],
                        const int codes[NP_DM41_COLS], double scale, int y, uint32_t fg) {
  kml_t *k = a->kml;
  int pitch = k->digit_pitch > 0 ? k->digit_pitch : k->digit_size.width;
  int intervals = k->display_digits - 1;
  for (int d = 0; d < NP_DM41_COLS; d++) {
    int advance = k->digit_span ? (d * k->digit_span + intervals / 2) / intervals : d * pitch;
    int x = k->display_offset.x + k->digit_offset.x + (int)lround(advance * scale);
    if (!np_hp41_font_cell(a, ink, cells[d], codes[d], x, y,
                           (int)lround((k->digit_span ? (double)k->digit_span / intervals : pitch) * scale), fg))
      np_segment_coverage_draw(ink, cells[d], a->pixels, a->width, a->height, x, y, fg);
  }
}

/* Blend colour over a rectangle of the screen, `alpha` of 255. */
static void band(np_app *a, int x, int w, int y, int h, uint32_t colour, unsigned alpha) {
  for (int py = y < 0 ? 0 : y; py < y + h && py < a->height; py++)
    for (int px = x < 0 ? 0 : x; px < x + w && px < a->width; px++) {
      uint32_t *at = &a->pixels[py * a->width + px];
      *at = np_segment_coverage_blend(*at, colour, (uint8_t)alpha);
    }
}

void np_dm41_paint(np_app *a, uint32_t fg) {
  enum { SHADE = 56, GRAY = 112 };      /* the current line's background, BLANK's lettering */
  kml_t *k = a->kml;
  np_dm41 *dm = a->dm41;
  if (!dm || !k->annunciator[0])
    return;
  uint32_t cells[NP_DM41_ROWS + 1][NP_DM41_COLS];
  int codes[NP_DM41_ROWS + 1][NP_DM41_COLS];
  for (int row = 0; row < NP_DM41_ROWS; row++) {
    if (!np_dm41_segments(a, &dm->line[row], cells[row]))
      return;
    for (int d = 0; d < NP_DM41_COLS; d++)
      codes[row][d] = np_dm41_code(dm->line[row].text[d]);
  }
  for (int d = 0; d < NP_DM41_COLS; d++) {
    cells[NP_DM41_ROWS][d] = (uint32_t)a->display[d] & ~(uint32_t)SEGMENT_ANN;
    codes[NP_DM41_ROWS][d] = np_hp41_live_code(a, d);
  }
  /* The face's digit cells are the bottom line, the calculator's own display.  The
   * annunciators are below it, and three more lines share the screen above. */
  int screen = k->annunciator[0]->offset.y, line_height = screen / 4;
  int bottom = k->display_offset.y + k->digit_offset.y;
  int top = bottom - 3 * line_height - (line_height - k->digit_size.height) / 2;
  if (top < 0 || top >= a->height)
    return;
  uint32_t glass = a->pixels[top * a->width + k->display_offset.x];
  uint32_t gray = np_segment_coverage_blend(glass, fg, GRAY);
  if (!np_dm41_multiline(a)) {
    int h = 2 * line_height / NP_DM41_INFO;
    paint_info(a, top, h, fmin(h * 0.82, k->display_size.width / 21.0), NP_DM41_INFO, fg);
    for (int row = 1; row < NP_DM41_LINES; row++)
      paint_cells(a, a->segment_coverage, cells[row], codes[row], 1, bottom - (NP_DM41_LINES - row) * line_height,
                  dm->blank >> row & 1 ? gray : fg);
    return;
  }
  /* The program's name on a dark bar, and its lines. */
  int rows = program_rows(dm->program_view);
  int header = screen * 13 / 100, row_height = (screen - header) / rows;
  double scale = fmin(1, row_height * 0.88 / k->digit_size.height);
  int w = (int)lround(k->digit_size.width * scale), h = (int)lround(k->digit_size.height * scale);
  if (!dm->small || dm->small_layout != a->layout_serial || dm->small_width != w || dm->small_height != h) {
    np_segment_coverage_free(dm->small);
    dm->small = np_face_segment_coverage(a, w, h);
    dm->small_layout = a->layout_serial;
    dm->small_width = w;
    dm->small_height = h;
  }
  band(a, k->display_offset.x, k->display_size.width, k->display_offset.y, top + header - k->display_offset.y,
       fg, 255);
  paint_info(a, top, header, fmin(header * 0.8, k->display_size.width / 19.0), 1, glass);
  if (!dm->small)
    return;
  for (int row = 0; row < rows; row++)
    paint_cells(a, dm->small, cells[row == dm->row ? NP_DM41_ROWS : row],
                codes[row == dm->row ? NP_DM41_ROWS : row], scale,
                top + header + row * row_height + (row_height - h) / 2, fg);
  /* The current line is shaded from one side of the screen to the other. */
  band(a, k->display_offset.x, k->display_size.width, top + header + dm->row * row_height, row_height,
       fg, SHADE);
}
