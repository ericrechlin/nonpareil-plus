/* SPDX-License-Identifier: GPL-2.0-or-later
 * Module page reporting for the native frontends. The report layout, the
 * FAT/LCD character decoding, the Zenrom checksum (pg. 101), the interrupt
 * vector readout and the 41CL YCRC (CRC-32/MPEG-2 over the 4K page) follow
 * V41 R9O's MODFile.c output_mod_info() and the Page View dialog
 * (Copyright (c) Christoph Giesselink; YCRC derived from work by Meindert
 * Kuipers and Monte Dalrymple as used for the HP-41CL).
 * https://hp.giesselink.com/v41.htm - adapted for Nonpareil Native; the V41
 * application itself is not bundled. See LICENSES/GPL-2.txt.
 */
#include "app.h"
#include "module_info.h"
#include "mod1_file.h"
#include "platform.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_WORDS 0x1000
/* ---------- output helper (caller-sized buffer) ----------
 * Sizing passes (out == NULL) only count. A real buffer that is too small
 * receives the longest fitting prefix, NUL-terminated; the remaining
 * output is skipped but still counted so the return value stays the full
 * required length. */
typedef struct {
  char *out;
  size_t size, pos;
  bool truncated;
} writer;
static void put(writer *w, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int n = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (n < 0)
    return;
  if (!w->out) { /* sizing pass */
    w->pos += (size_t)n;
    return;
  }
  if (w->truncated) {
    w->pos += (size_t)n;
    return;
  }
  if (w->pos + (size_t)n + 1 > w->size) {
    size_t room = w->size > w->pos + 1 ? w->size - w->pos - 1 : 0;
    if (room) {
      va_start(args, format);
      vsnprintf(w->out + w->pos, room + 1, format, args);
      va_end(args);
      w->pos += strlen(w->out + w->pos);
    }
    if (w->size)
      w->out[w->size - 1] = 0; /* sentinel; a zero-size call writes nothing */
    w->truncated = true;
    w->pos += (size_t)n - room;
    return;
  }
  va_start(args, format);
  vsnprintf(w->out + w->pos, w->size - w->pos, format, args);
  va_end(args);
  w->pos += (size_t)n;
}

/* LCD character set as UTF-8, V41 R9O MODFile.c LCDtoASCII (Unicode since
 * R9N): Mcode for Beginners, Emery, pg. 108. Non-representable characters
 * are '~' exactly as in V41. */
static const char *const LCD_TO_UTF8[128] = {
    "@", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O",
    "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "[", "\\", "]", "↑", "_",
    " ", "!", "\"", "#", "$", "%", "&", "'", "(", ")", "*", "+", "{", "-", "}", "/",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "~", ";", "<", "=", ">", "?",
    "Ͱ", "a", "b", "c", "d", "e", "¯", "⸆", "~", "~", "~", "~", "µ", "~", "Σ", "∡",
    "~", "~", "~", "~", "~", "~", "¯", "~", "~", "~", "~", "~", "µ", "~", "~", "∡",
    "~", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o",
    "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "~", "~", "~", "Σ", "Ͱ"};
/* HP 82143A character set as UTF-8, V41 R9O MODFile.c wc82143A, used for
 * USER CODE global label names. */
static const char *const HP82143A_TO_UTF8[128] = {
    "◆", "×", "x", "←", "α", "β", "Γ", "↓", "Δ", "σ", "◆", "λ", "µ", "∡", "τ", "ɸ",
    "θ", "Ω", "δ", "Å", "å", "Ä", "ä", "Ö", "ö", "Ü", "ü", "Æ", "æ", "≠", "£", "░",
    " ", "!", "\"", "#", "$", "%", "&", "'", "(", ")", "*", "+", ",", "-", ".", "/",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ":", ";", "<", "=", ">", "?",
    "@", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O",
    "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "[", "\\", "]", "↑", "_",
    "⸆", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o",
    "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "π", "|", "→", "Σ", "Ͱ"};

/* MOD header strings are Windows/Latin-1 bytes; the report is UTF-8. */
static void latin1_utf8(const char *in, char *out, size_t size) {
  size_t pos = 0;
  for (; *in && pos + 3 < size; in++) {
    unsigned char c = (unsigned char)*in;
    if (c < 0x80) out[pos++] = (char)c;
    else { out[pos++] = (char)(0xc0 | (c >> 6)); out[pos++] = (char)(0x80 | (c & 0x3f)); }
  }
  out[pos] = 0;
}
/* Display width in code points (UTF-8 continuation bytes do not count). */
static size_t utf8_width(const char *s) {
  size_t n = 0;
  for (; *s; s++) n += ((unsigned char)*s & 0xc0) != 0x80;
  return n;
}
static void decode_lcd(unsigned lcd, char *ch, char *punct) {
  unsigned val = lcd & 0x3f;
  val += (lcd & 0x0100) >> 2;
  strcpy(ch, LCD_TO_UTF8[val & 127]);
  switch (lcd & 0x00c0) {
  case 0x0040:
    *punct = '.';
    break;
  case 0x0080:
    *punct = ':';
    break;
  case 0x00c0:
    *punct = ',';
    break;
  default:
    *punct = 0;
  }
}
/* 10-bit FAT character; bit 7 ends the name. */
static void decode_fatchar(unsigned tyte, char *ch, char *punct, bool *end) {
  unsigned lcd = tyte & 0x003f; /* two high bits are prompt flags */
  lcd += (tyte & 0x40) << 2;
  decode_lcd(lcd, ch, punct);
  *end = (tyte & 0x0080) != 0;
}

/* Sum words 0..0xFFE folding carries into bit 10, then two's complement
 * (Zenrom pg. 101). */
static unsigned compute_checksum(const unsigned *rom) {
  unsigned checksum = 0;
  for (int i = 0; i < 0xfff; i++) {
    checksum += rom[i] & 0x3ff;
    checksum = (checksum & 0x3ff) + (checksum >> 10);
  }
  return (-checksum) & 0x3ff;
}
/* Stored correction value plus computed sum must fold to 1. */
static bool verify_checksum(unsigned computed, unsigned stored) {
  unsigned sum = (unsigned)(-(int)computed) & 0x3ff;
  sum += stored;
  return (sum & 0x3ff) + (sum >> 10) == 1;
}

/* 41CL YCRC: CRC-32/MPEG-2 (poly 0x04C11DB7, init 0xFFFFFFFF) over the
 * 4096 sixteen-bit words of the page, MSB first. */
static uint32_t ycrc(const unsigned *rom) {
  uint32_t crc = 0xFFFFFFFF;
  for (int i = 0; i < PAGE_WORDS; i++) {
    unsigned data = rom[i] & 0xffff;
    for (int bit = 0; bit < 16; bit++) {
      uint32_t xor_poly =
          (-(uint32_t)((((crc >> 16) ^ data) >> 15) & 1)) & 0x04C11DB7u;
      crc <<= 1;
      data <<= 1;
      crc ^= xor_poly;
    }
  }
  return crc;
}

/* ROM ID: LCD-coded characters at 0xFFE down to 0xFFB. */
static void rom_id(const unsigned *rom, char out[64]) {
  char ch[8], punct;
  size_t pos = 0;
  for (int i = 0x0ffe; i >= 0x0ffb && pos + 3 < 64; i--) {
    decode_lcd(rom[i] & 0xff, ch, &punct);
    size_t n = strlen(ch);
    if (pos + n + 2 >= 64)
      break;
    memcpy(out + pos, ch, n);
    pos += n;
    if (punct)
      out[pos++] = punct;
  }
  out[pos] = 0;
}

/* FAT presence per V41: ROM ID <= 0x1F, count 1..0x40 and a zero
 * terminator entry at (count+1)*2. */
static bool has_fat(const unsigned *rom) {
  unsigned count = rom[1] & 0x3ff;
  if ((rom[0] & 0x3ff) > 0x1f || count == 0 || count > 0x40)
    return false;
  unsigned addr = (count + 1) * 2;
  if (addr + 1 >= PAGE_WORDS)
    return false;
  return ((rom[addr] & 0x3ff) | (rom[addr + 1] & 0x3ff)) == 0;
}

/* Decodes a FAT function name, written backwards from jmp_addr. */
static void fat_name(const unsigned *rom, unsigned jmp_addr, writer *w) {
  char ch[8], punct;
  bool end = false;
  char name[64];
  size_t pos = 0;
  unsigned addr = jmp_addr, limit = jmp_addr > 11 ? jmp_addr - 11 : 0;
  if (!jmp_addr)
    return;
  do {
    if (addr <= limit || addr >= PAGE_WORDS)
      break;
    decode_fatchar(rom[--addr], ch, &punct, &end);
    size_t n = strlen(ch);
    if (pos + n + 2 < sizeof name) {
      memcpy(name + pos, ch, n);
      pos += n;
    }
    if (punct && pos + 2 < sizeof name)
      name[pos++] = punct;
  } while (!end && addr > limit);
  name[pos] = 0;
  put(w, "%s", name);
}

/* User-code FAT entry: global label bytes after the keycode byte. ASCII
 * range maps identity (V41's wc82143A table), control codes become spaces
 * and unprintable bytes render as '~'. */
static void user_entry(const unsigned *rom, unsigned jmp_addr, writer *w) {
  if (jmp_addr >= PAGE_WORDS - 2) return;
  unsigned global = rom[jmp_addr] & 0xff, text = rom[jmp_addr + 2] & 0xff;
  unsigned count = text & 0xf;
  if (jmp_addr + count + 3 < PAGE_WORDS && global >= 0xc0 && global <= 0xcd &&
      (text & 0xf0) == 0xf0 && count > 1) {
    unsigned addr = jmp_addr + 4; /* skip the keycode byte */
    for (count--; count && addr < PAGE_WORDS; count--, addr++) {
      unsigned ch = rom[addr] & 0xff;
      if (ch < 0x80) {
        put(w, "%s", HP82143A_TO_UTF8[ch]);
        if (ch == 0x02)
          put(w, "\u0304"); /* x-bar: combining overline, as V41 */
      } else
        put(w, "~"); /* V41 indexes past its 128-entry table here */
    }
  }
}

/* Interrupt vector words 0xFF4..0xFFA: the address itself when nonzero. */
static unsigned int_vector(const unsigned *rom, unsigned addr) {
  return (rom[addr] & 0x3ff) ? addr : 0;
}

/* ---------- live page access ---------- */
typedef struct {
  unsigned rom[PAGE_WORDS];
  bool valid;
} page_image;
static void read_page(np_app *a, int bank, int page, page_image *image) {
  image->valid = true;
  for (unsigned i = 0; i < PAGE_WORDS; i++) {
    rom_word_t word = 0;
    if (!sim_read_rom(a->sim, bank, page * PAGE_WORDS + i, &word))
      image->valid = false;
    image->rom[i] = word & 0xffff;
  }
}
static bool page_has_content(np_app *a, int bank, int page, page_image *image) {
  plugin_module_t *owner = NULL;
  bool ram = false, enable = false;
  if (!sim_get_page_info(a->sim, bank, page, &owner, &ram, &enable))
    return false;
  read_page(a, bank, page, image);
  return image->valid; /* A zero-filled RAM page is still occupied. */
}
static unsigned active_bank(np_app *a, int page) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    int r = sim_find_register(a->sim, c, (char *)"active_bank");
    uint64_t bank = 0;
    if (r >= 0 && sim_read_register(a->sim, c, r, page, &bank))
      return (unsigned)bank;
  }
  return 0;
}

/* ---------- MOD file side ---------- */
typedef struct {
  char title[192], name[64], id[32];
  bool write_protect, ram;
} file_page;
/* Reads a validated MOD1 or MOD2 module file; per-page metadata is later
 * addressed through the simulator's retained page-origin index. */
static file_page *file_pages(const char *path, size_t *count) {
  *count = 0;
  if (!path)
    return NULL;
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  if (fseek(f, 0, SEEK_END)) {
    fclose(f);
    return NULL;
  }
  long length = ftell(f);
  rewind(f);
  if (length <= 0) {
    fclose(f);
    return NULL;
  }
  mod1_file_header_t header;
  if (!mod1_read_file_header(f, &header) ||
      !mod1_validate_file_header(&header, (size_t)length)) {
    fclose(f);
    return NULL;
  }
  bool mod2 = header.FileFormat[3] == '2';
  file_page *pages = calloc(header.NumPages, sizeof *pages);
  if (!pages) {
    fclose(f);
    return NULL;
  }
  for (unsigned p = 0; p < header.NumPages; p++) {
    mod1_file_page_t page;
    if (!(mod2 ? mod2_read_page(f, &page) : mod1_read_page(f, &page)) ||
        !mod1_validate_page(&page)) {
      fclose(f);
      free(pages);
      return NULL;
    }
    file_page *fp = &pages[p];
    char raw[96];
    snprintf(raw, sizeof raw, "%.20s %.60s", header.PartNumber, header.Title);
    latin1_utf8(raw, fp->title, sizeof fp->title);
    snprintf(raw, sizeof raw, "%.19s", page.Name);
    latin1_utf8(raw, fp->name, sizeof fp->name);
    snprintf(raw, sizeof raw, "%.8s", page.ID);
    latin1_utf8(raw, fp->id, sizeof fp->id);
    fp->write_protect = page.WriteProtect != 0;
    fp->ram = page.RAM != 0;
  }
  fclose(f);
  *count = header.NumPages;
  return pages;
}

void np_module_functions(np_app *a, np_module_function_fn visit, void *user) {
  unsigned char first[32][64] = {{0}};
  for (unsigned page = 3; page < 16; page++) {
    unsigned bank = active_bank(a, page);
    plugin_module_t *owner = NULL;
    if (!sim_get_page_info(a->sim, bank, page, &owner, NULL, NULL)) continue;
    page_image image;
    read_page(a, bank, page, &image);
    if (!image.valid || !has_fat(image.rom)) continue;
    const char *file = owner ? plugin_module_get_path(owner) : "";
    for (const char *p = file; *p; p++)
      if (*p == '/' || *p == '\\') file = p + 1;
    np_function_page source = {page, bank, image.rom[0], 0, file,
                               owner ? plugin_module_get_digest(owner) : ""};
    char title[128];
    latin1_utf8(owner ? plugin_module_get_name(owner) : "Built-in", title, sizeof title);
    bool heading = false;
    page_image other;
    bool read_other = false;
    for (unsigned i = 0; i < image.rom[1]; i++) {
      if (!first[source.id][i]) first[source.id][i] = page;
      source.first_page = first[source.id][i];
      unsigned hi = image.rom[2 + 2 * i], lo = image.rom[3 + 2 * i];
      unsigned at = (hi & 255) * 256 + (lo & 255);
      const unsigned *rom = image.rom;
      if (!at) continue;
      if (at >= PAGE_WORDS) {
        if (at >= 2 * PAGE_WORDS && !(at & 0x8000)) continue;
        if (!read_other) {
          unsigned adjacent = page ^ 1;
          unsigned b = active_bank(a, adjacent);
          plugin_module_t *same = NULL;
          other.valid = false;
          if (sim_get_page_info(a->sim, b, adjacent, &same, NULL, NULL) && owner == same)
            read_page(a, b, adjacent, &other);
          read_other = true;
        }
        if (!other.valid) continue;
        rom = other.rom;
        at &= PAGE_WORDS - 1;
      }
      char name[96] = "";
      writer w = {name, sizeof name, 0, false};
      if (hi & 0x200) {
        if (at + 2 >= PAGE_WORDS) continue;
        user_entry(rom, at, &w);
      } else {
        fat_name(rom, at, &w);
      }
      if (!*name) continue;
      /* The long first name is the CAT 2 page title, not a command. */
      if (!i && !(hi & 0x200) && utf8_width(name) >= 8) {
        snprintf(title, sizeof title, "%s", name);
        continue;
      }
      if (!heading) visit(user, &source, -1, title);
      heading = true;
      visit(user, &source, i, name);
    }
  }
}

bool np_module_xrom_named(np_app *a, unsigned id, unsigned function, const char *name) {
  for (int page = 0; page <= 0xf; page++) {
    int bank = (int)active_bank(a, page);
    plugin_module_t *owner = NULL;
    rom_word_t rom_id;
    if (!sim_get_page_info(a->sim, bank, page, &owner, NULL, NULL) || !owner ||
        !sim_read_rom(a->sim, bank, page * PAGE_WORDS, &rom_id) || rom_id != id)
      continue;
    page_image image;
    read_page(a, bank, page, &image);
    if (!image.valid || !has_fat(image.rom) || function >= image.rom[1]) continue;
    unsigned hi = image.rom[2 + 2 * function], lo = image.rom[3 + 2 * function];
    unsigned jmp = ((hi & 0xff) << 8) | (lo & 0xff);
    if ((hi & 0x200) || !jmp || jmp >= PAGE_WORDS) return false;
    char decoded[64] = "";
    writer w = {decoded, sizeof decoded, 0, false};
    fat_name(image.rom, jmp, &w);
    return !strcmp(decoded, name);
  }
  return false;
}

/* Resolve against the currently installed owner of this exact page and bank.
 * Read only the FAT and at most eleven name characters; writable modules and
 * hot removal are immediately reflected without retaining a module pointer. */
static bool fat_symbol(np_app *a, bank_t bank, addr_t addr, char *out, size_t size) {
  if (!out || !size) return false;
  out[0] = 0;
  if (!a || addr > 0xffff || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return false;
  if (bank >= sim_get_max_rom_bank(a->sim)) return false;
  unsigned base = addr & 0xf000, offset = addr - base;
  plugin_module_t *owner = NULL;
  rom_word_t id, count, hi, lo;
  if (!offset || !sim_get_page_info(a->sim, bank, base >> 12, &owner, NULL, NULL) || !owner ||
      !sim_read_rom(a->sim, bank, base, &id) || id > 31 ||
      !sim_read_rom(a->sim, bank, base + 1, &count) || !count || count > 64 ||
      !sim_read_rom(a->sim, bank, base + 2 + count * 2, &hi) || hi ||
      !sim_read_rom(a->sim, bank, base + 3 + count * 2, &lo) || lo)
    return false;
  for (unsigned i = 0; i < count; i++) {
    if (!sim_read_rom(a->sim, bank, base + 2 + 2*i, &hi) ||
        !sim_read_rom(a->sim, bank, base + 3 + 2*i, &lo) ||
        (hi & 0x200) || (((hi & 0xff) << 8) | (lo & 0xff)) != offset) continue;
    unsigned name[11];
    unsigned n = offset < 11 ? offset : 11;
    for (unsigned j = 0; j < n; j++) {
      rom_word_t ch;
      if (!sim_read_rom(a->sim, bank, addr - n + j, &ch)) return false;
      name[j] = ch;
    }
    writer w = {out, size, 0, false};
    fat_name(name, n, &w);
    return *out != 0;
  }
  return false;
}

static const sim_private_label *page_labels(np_app *a, int bank, unsigned page, unsigned *count, int *origin) {
  plugin_module_t *owner = NULL;
  *count = 0;
  if (!sim_get_page_info(a->sim, bank, page, &owner, NULL, NULL) || !owner) return NULL;
  *origin = sim_get_rom_page_origin(a->sim, bank, page);
  return plugin_module_labels(owner, count);
}

bool np_module_symbol(np_app *a, bank_t bank, addr_t addr, char *out, size_t size) {
  if (!a || !out || !size || addr > 0xffff) return false;
  if (calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT &&
      bank < sim_get_max_rom_bank(a->sim)) {
    unsigned count;
    int origin;
    const sim_private_label *labels = page_labels(a, bank, addr >> 12, &count, &origin);
    for (unsigned i=0; i<count; i++)
      if ((int)labels[i].origin == origin && labels[i].bank == bank && labels[i].offset == (addr & 0xfff)) {
        snprintf(out, size, "%s", labels[i].name);
        return true;
      }
  }
  return fat_symbol(a, bank, addr, out, size);
}

/* Resolve a name against every currently installed mapping, including
 * inactive banks. Two locations with the same name require qualification. */
bool np_module_resolve(np_app *a, const char *name, int *bank, addr_t *address) {
  if (!a || !name || !*name || !bank || !address ||
      calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT) return false;
  int port = 0, found_bank = -1;
  addr_t found = 0;
  if (name[0] >= '1' && name[0] <= '4' && name[1] == ':') {port = name[0]-'0'; name += 2;}
  for (int b=0; b<sim_get_max_rom_bank(a->sim); b++) {
    if (*bank != SIM_BP_ANY_BANK && *bank != b) continue;
    for (unsigned page=0; page<16; page++) {
      plugin_module_t *owner = NULL;
      if (!sim_get_page_info(a->sim,b,page,&owner,NULL,NULL) || !owner ||
          (port && plugin_module_get_port(owner) != port)) continue;
      unsigned base = page << 12, count;
      int origin;
      const sim_private_label *labels = page_labels(a,b,page,&count,&origin);
      rom_word_t exports = 0;
      sim_read_rom(a->sim,b,base+1,&exports);
      if (exports>64) exports=0;
      for (unsigned i=0;i<count+exports;i++) {
        unsigned at;
        if (i<count) {
          if ((int)labels[i].origin != origin || labels[i].bank != (unsigned)b ||
              strcasecmp(labels[i].name,name)) continue;
          at = base + labels[i].offset;
        } else {
          unsigned slot = base + 2 + 2*(i-count);
          rom_word_t hi,lo;
          char label[64];
          if (!sim_read_rom(a->sim,b,slot,&hi) || !sim_read_rom(a->sim,b,slot+1,&lo) ||
              hi>15 || lo>255) continue;
          at = base + (hi<<8) + lo;
          if (!fat_symbol(a,b,at,label,sizeof label) || strcasecmp(label,name)) continue;
        }
        if (found_bank >= 0 && (found_bank != b || found != at)) return false;
        found_bank = b;
        found = at;
      }
    }
  }
  if (found_bank < 0) return false;
  *bank = found_bank;
  *address = found;
  return true;
}

/* ---------- reports ---------- */
size_t np_module_pages(np_app *a, char *out, size_t size) {
  writer w = {out, size, 0, false};
  if (out && size)
    out[0] = 0;
  if (!a)
    return 0;
  if (calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT) {
    put(&w, "Module page reports apply to HP-41 (Coconut) models.\r\n");
    return w.pos;
  }
  for (int page = 0; page <= 0xf; page++) {
    int bank = (int)active_bank(a, page);
    page_image image;
    if (!page_has_content(a, bank, page, &image))
      continue;
    plugin_module_t *owner = NULL;
    bool ram = false, enable = false;
    sim_get_page_info(a->sim, bank, page, &owner, &ram, &enable);
    /* The CAT2 name comes from FAT function 0 of the active page. */
    char name[64] = "";
    if (image.valid && has_fat(image.rom)) {
      unsigned jmp = ((image.rom[2] & 0xff) << 8) | (image.rom[3] & 0xff);
      if (!(image.rom[2] & 0x200) && jmp && jmp < 0x1000) {
        writer nw = {name, sizeof name, 0, false};
        fat_name(image.rom, jmp, &nw);
        if (utf8_width(name) < 8)
          name[0] = 0; /* CAT2 names need at least 8 characters */
      }
    }
    size_t count = 0;
    file_page *fps =
        owner ? file_pages(plugin_module_get_path(owner), &count) : NULL;
    int origin = owner ? sim_get_rom_page_origin(a->sim, bank, page) : -1;
    const file_page *match =
        fps && origin >= 0 && (size_t)origin < count ? &fps[origin] : NULL;
    char owner_name[192];
    latin1_utf8(owner ? plugin_module_get_name(owner) : "(built-in operating system)",
                owner_name, sizeof owner_name);
    size_t width = utf8_width(name); /* pad by characters, as V41 */
    put(&w, "%02d: %s%*s [%s]\r\n", page, name, (int)(width < 11 ? 11 - width : 0), "",
        match ? match->title : owner_name);
    free(fps);
  }
  return w.pos;
}

size_t np_module_report(np_app *a, char *out, size_t size) {
  writer w = {out, size, 0, false};
  if (out && size)
    out[0] = 0;
  if (!a)
    return 0;
  if (calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT) {
    put(&w, "Module page reports apply to HP-41 (Coconut) models.\r\n");
    return w.pos;
  }
  int max_bank = sim_get_max_rom_bank(a->sim);
  for (int page = 0; page <= 0xf; page++)
    for (int bank = 0; bank < max_bank; bank++) {
      page_image image;
      if (!page_has_content(a, bank, page, &image))
        continue;
      plugin_module_t *owner = NULL;
      bool ram = false, enable = false;
      sim_get_page_info(a->sim, bank, page, &owner, &ram, &enable);
      unsigned live_crc = image.valid ? ycrc(image.rom) : 0;
      size_t count = 0;
      file_page *fps =
          owner ? file_pages(plugin_module_get_path(owner), &count) : NULL;
      int origin =
          owner ? sim_get_rom_page_origin(a->sim, bank, page) : -1;
      const file_page *fp =
          fps && origin >= 0 && (size_t)origin < count ? &fps[origin] : NULL;
      unsigned live = active_bank(a, page);
      /* Displayed bank numbers are one-based like the debugger and LOD
       * views: simulator bank 0 is the base OS bank, module banks follow. */
      char owner_name[192];
      latin1_utf8(owner ? plugin_module_get_name(owner) : "(built-in operating system)",
                  owner_name, sizeof owner_name);
      put(&w, "[page %X bank %d]%s module: %s\r\n", page, bank + 1,
          bank == (int)live ? " *" : "", owner_name);
      char id[64] = "";
      if (image.valid)
        rom_id(image.rom, id);
      if (fp) {
        put(&w, "  ROM: %s  ID: %s", fp->name, fp->id);
        if (id[0])
          put(&w, "  (actual ID: \"%s\")", id);
        put(&w, "\r\n");
      } else {
        put(&w, "  ROM: (no module file page)");
        if (id[0])
          put(&w, "  (raw ID bytes: \"%s\" - unverified)", id);
        put(&w, "\r\n");
      }
      put(&w, "  RAM: %s  WRITE ENABLE: %s", ram ? "yes" : "no",
          enable ? "yes" : "no");
      if (fp && fp->write_protect)
        put(&w, " (file declares write protected)");
      put(&w, "\r\n");
      if (image.valid) {
        unsigned stored = image.rom[0xfff] & 0x3ff;
        unsigned computed = compute_checksum(image.rom);
        put(&w, "  YCRC: %08X  CHECKSUM: %03X", live_crc, stored);
        if (verify_checksum(computed, stored))
          put(&w, " (Correct)\r\n");
        else
          put(&w, " (Incorrect - computed: %03X)\r\n", computed);
        if (has_fat(image.rom)) {
          put(&w, "  XROM: %d  FCNS: %d\r\n", image.rom[0] & 0x3ff,
              image.rom[1] & 0x3ff);
          /* 8K ROM support: find the module's other live page. */
          page_image rom2;
          int other = page ^ 1;
          plugin_module_t *owner2 = NULL;
          bool ram2 = false, enable2 = false;
          bool have2 = other <= 0xf &&
                       sim_get_page_info(a->sim, bank, other, &owner2, &ram2,
                                         &enable2) &&
                       owner2 == owner;
          if (have2) {
            read_page(a, bank, other, &rom2);
            have2 = rom2.valid;
          }
          put(&w, "  XROM  Addr Function    Type\r\n");
          for (unsigned entry = 0, addr = 2;
               entry <= (image.rom[1] & 0x3ff) && addr + 1 < PAGE_WORDS &&
               ((image.rom[addr] & 0x3ff) || (image.rom[addr + 1] & 0x3ff));
               entry++, addr += 2) {
            unsigned jmp = ((image.rom[addr] & 0xff) << 8) |
                           (image.rom[addr + 1] & 0xff);
            put(&w, "  %02d,%02d %04X ", image.rom[0] & 0x3ff, entry,
                jmp + page * PAGE_WORDS);
            const unsigned *decode = image.rom;
            unsigned local = jmp;
            if (jmp < 0x1000) {
              /* in-page entry */
            } else if (jmp < 0x2000 && have2) {
              decode = rom2.rom;
              local = jmp - 0x1000;
            } else if ((jmp & 0x8000) && have2) {
              decode = rom2.rom;
              local = (jmp + 0x1000) & 0xfff;
            } else {
              put(&w, "            %s (Not decoded)\r\n",
                  (image.rom[addr] & 0x200) ? "USER CODE" : "8K MCODE");
              continue;
            }
            if (image.rom[addr] & 0x200) {
              if (local >= PAGE_WORDS - 2) put(&w, " USER CODE (truncated)");
              else {
                user_entry(decode, local, &w);
                put(&w, " USER CODE");
              }
            } else {
              fat_name(decode, local, &w);
              put(&w, " %dK MCODE", have2 ? 8 : 4);
              if ((decode[local] & 0x3ff) == 0) {
                put(&w, " Nonprogrammable");
                if (local + 1 >= PAGE_WORDS)
                  put(&w, " (truncated)");
                else
                  put(&w, (decode[local + 1] & 0x3ff) == 0 ? " Immediate"
                                                            : " NULLable");
              } else
                put(&w, " Programmable");
            }
            put(&w, "\r\n");
          }
        }
        put(&w,
            "  VECTORS: pause %03X main %03X wake %03X off %03X io %03X "
            "deep-wake %03X cold %03X\r\n",
            int_vector(image.rom, 0xff4), int_vector(image.rom, 0xff5),
            int_vector(image.rom, 0xff6), int_vector(image.rom, 0xff7),
            int_vector(image.rom, 0xff8), int_vector(image.rom, 0xff9),
            int_vector(image.rom, 0xffa));
      }
      free(fps);
    }
  return w.pos;
}
