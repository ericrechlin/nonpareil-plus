/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP 82153-90019, Creating Your Own HP-41 Bar Code (March 1981),
 * pp. 8-12, 43-44 and 50-54. Only the wand ROM interprets a row. */
#include "hp41_wand.h"
#include <string.h>

np_wand_row np_wand_digit(unsigned value) {
  if (value > 13) return (np_wand_row){0};
  unsigned byte = value;
  for (unsigned bit = 0; bit < 4; bit++)
    byte |= ((value >> bit) & 1) << (7 - bit);
  return (np_wand_row){{byte}, 1};
}

/* End-around carry, on three nibbles for paper keys or whole bytes for data. */
static unsigned add(unsigned sum, unsigned value, unsigned bits) {
  unsigned total = sum + value;
  return (total & ((1u << bits) - 1)) + (total >> bits);
}

static np_wand_row paper(unsigned group, unsigned value) {
  unsigned sum = add(add(group, value >> 4, 4), value & 15, 4);
  return (np_wand_row){{(sum << 4) | group, value}, 2};
}

np_wand_row np_wand_key(unsigned group, unsigned value) {
  switch (group) {
  case NP_WAND_FUNCTION:
    if (value > 255) return (np_wand_row){0};
    break;
  case NP_WAND_CHAR:
    if (value > 127) return (np_wand_row){0};
    value += value & 0x70;
    break;
  case NP_WAND_IND:
    value = 0x80;
    break;
  case NP_WAND_NONPROG:
    if (value > 15) return (np_wand_row){0};
    break;
  default: return (np_wand_row){0};
  }
  return paper(group, value);
}

np_wand_row np_wand_xrom(unsigned id, unsigned function) {
  if (id > 31 || function > 63) return (np_wand_row){0};
  return paper(8 | (id >> 2), ((id & 3) << 6) | function);
}

static np_wand_row checked(np_wand_row row) {
  for (unsigned i = 1; i < row.count; i++)
    row.bytes[0] = add(row.bytes[0], row.bytes[i], 8);
  return row;
}

np_wand_row np_wand_direct(unsigned opcode, const uint8_t *args, size_t length) {
  if (opcode > 255 || length > 11 || (length && !args)) return (np_wand_row){0};
  np_wand_row row = {{0, 0x40, opcode}, 3 + length};
  if (length) memcpy(row.bytes + 3, args, length);
  return checked(row);
}

np_wand_row np_wand_text(const uint8_t *text, size_t length, bool append) {
  if (!text || !length || length > 14) return (np_wand_row){0};
  np_wand_row row = {{0, (append ? 0x80 : 0x70) | length}, 2 + length};
  memcpy(row.bytes + 2, text, length);
  return checked(row);
}

np_wand_row np_wand_number(const char *number) {
  static const char digits[] = "0123456789 .+-E";
  size_t n = number ? strlen(number) : 0;
  if (!n || n > 29) return (np_wand_row){0};
  /* Pad with nulls to a whole byte and a minimum of three bytes. */
  size_t count = n == 1 ? 3 : n | 1;
  np_wand_row row = {{0, 0x60}, 2 + count / 2};
  for (size_t i = 0; i < count; i++) {
    char ch = i < n ? number[i] : ' ';
    const char *digit = strchr(digits, ch == 'e' ? 'E' : ch);
    if (!digit || (i < n && ch == ' ')) return (np_wand_row){0};
    row.bytes[(3 + i) / 2] |= (digit - digits) << (i % 2 ? 4 : 0);
  }
  return checked(row);
}
