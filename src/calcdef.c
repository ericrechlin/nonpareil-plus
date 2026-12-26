/*
Copyright 2006, 2008, 2010, 2022, 2024 Eric Smith <spacewar@gmail.com>

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License.

Nonpareil is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program (in the file "COPYING"); if not, write to the
Free Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
MA 02111, USA.
*/

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <libxml/parser.h>
#include <libxml/xmlwriter.h>

#include "util.h"
#include "xmlutil.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "arch.h"
#include "platform.h"
#include "proc_int.h"
#include "digit_ops.h"
#include "proc_classic_ext_flags.h"
#include "proc_woodstock.h"
#include "pick.h"
#include "crc.h"


static xmlSAXHandler sax_handler;


typedef struct calcdef_mem_t
{
  struct calcdef_mem_t *next;
  char *addr_space;
  addr_t base_addr;
  addr_t size;
  bank_mask_t bank_mask;
  rom_word_t *data;
} calcdef_mem_t;


typedef struct
{
  bool bitmap;  // false for segments, true for bitmap
  int count;    // count of segments
  int id;       // temp during parsing
  segment_bitmap_t *char_gen;
} calcdef_char_gen_t;


typedef struct calcdef_chip_t
{
  struct calcdef_chip_t *next;
  chip_type_t type;
  char *id;
  int32_t index;
  int32_t flags;
  calcdef_mem_t *mem;
  struct chip_t *chip;
  calcdef_char_gen_t *char_gen;
} calcdef_chip_t;


typedef struct calcdef_flag_t
{
  struct calcdef_flag_t *next;
  char *chip_id;
  int number;
  int value;
} calcdef_flag_t;


typedef struct calcdef_switch_position_t
{
  struct calcdef_switch_position_t *next;
  int position;
  calcdef_flag_t *flag;
} calcdef_switch_position_t;


typedef struct calcdef_switch_t
{
  struct calcdef_switch_t *next;
  int number;
  calcdef_switch_position_t *position;
} calcdef_switch_t;


typedef struct
{
  arch_t arch;
  char *chip_id;
  char *name;
  int number;
} calcdef_flag_info_t;


typedef struct calcdef_key_t
{
  int scan_line;

  struct chip_t *chip;
  const calcdef_flag_info_t *ret_line;

  struct chip_t *extra_chip;
  const calcdef_flag_info_t *extra_ret_line;

  hw_keycode_t hw_keycode;
} calcdef_key_t;


#define LCD_MAX_DIGITS 20
#define LCD_MAX_SEGMENTS 20
typedef struct calcdef_lcd_t
{
  uint8_t digits;
  uint8_t segments;
  // each entry is indexed by digit * segments + segment:
  //    register numbeer * 0x100 + bit number
  // or if nonexistent:
  //    -1
  int16_t bit[];
} calcdef_lcd_map_t;


struct calcdef_t
{
  sim_t *sim;
  bool failed;
  unsigned parsed_chips;
  size_t rom_words;
  char *ncd_copyright;
  char *ncd_license;
  char *model_name;
  int platform;
  int arch;
  int arch_variant;
  int ram_size;
  double clock_frequency;  // in Hz
  calcdef_chip_t *chip;
  calcdef_key_t **keyboard_map;
  calcdef_switch_t *sw;
  bool key_scanner_as_flags;
  calcdef_lcd_map_t *lcd_map;
};


/* Native loading is synchronous on the owning UI thread. The diagnostic is
   copied before failed definitions are freed; no process-global fatal hook. */
static char calcdef_error_text[512];
const char *calcdef_last_error(void) { return calcdef_error_text; }
static void calcdef_error(calcdef_t *calcdef, const char *format, ...) {
  va_list ap;
  va_start(ap, format);
  if (!calcdef->failed) vsnprintf(calcdef_error_text, sizeof calcdef_error_text, format, ap);
  va_end(ap);
  calcdef->failed = true;
}
#ifdef NP_NATIVE
#define NCD_FAIL(code, ...) do { calcdef_error(calcdef, __VA_ARGS__); return; } while (0)
#else
#define NCD_FAIL(code, ...) fatal(code, __VA_ARGS__)
#endif

#define MAX_FLAG_NAME_LEN 20

static const calcdef_flag_info_t flag_info[] =
{
  { ARCH_CLASSIC,   "ctc",  "f1",         EXT_FLAG_CTC_F1 },
  { ARCH_CLASSIC,   "ctc",  "f2",         EXT_FLAG_CTC_F2 },
  { ARCH_CLASSIC,   "ctc",  "power_off",  EXT_FLAG_CTC_POWER_OFF },

  { ARCH_WOODSTOCK, "act",  "power_off", EXT_FLAG_ACT_POWER_OFF },
  { ARCH_WOODSTOCK, "act",  "f1",         EXT_FLAG_ACT_F1 },
  { ARCH_WOODSTOCK, "act",  "f1-cond-s0", EXT_FLAG_ACT_F1_COND_S0 },

  { ARCH_WOODSTOCK, "act",  "f2",         EXT_FLAG_ACT_F2 },
  { ARCH_WOODSTOCK, "act",  "f2-cond-s0", EXT_FLAG_ACT_F2_COND_S0 },

  { ARCH_WOODSTOCK, "act",  "ka",         EXT_FLAG_ACT_KA },
  { ARCH_WOODSTOCK, "act",  "kb",         EXT_FLAG_ACT_KB },
  { ARCH_WOODSTOCK, "act",  "kc",         EXT_FLAG_ACT_KC },
  { ARCH_WOODSTOCK, "act",  "kd",         EXT_FLAG_ACT_KD },
  { ARCH_WOODSTOCK, "act",  "ke",         EXT_FLAG_ACT_KE },

  { ARCH_WOODSTOCK, "act",  "ka-cond-s0", EXT_FLAG_ACT_KA_COND_S0 },
  { ARCH_WOODSTOCK, "act",  "kb-cond-s0", EXT_FLAG_ACT_KB_COND_S0 },
  { ARCH_WOODSTOCK, "act",  "kc-cond-s0", EXT_FLAG_ACT_KC_COND_S0 },
  { ARCH_WOODSTOCK, "act",  "kd-cond-s0", EXT_FLAG_ACT_KD_COND_S0 },
  { ARCH_WOODSTOCK, "act",  "ke-cond-s0", EXT_FLAG_ACT_KE_COND_S0 },

  { ARCH_WOODSTOCK, "pick", "pka",        PICK_KEY_RET_LINE_KA },
  { ARCH_WOODSTOCK, "pick", "pkc",        PICK_KEY_RET_LINE_KC },
  { ARCH_WOODSTOCK, "pick", "pkd",        PICK_KEY_RET_LINE_KD },
  { ARCH_WOODSTOCK, "pick", "pke",        PICK_KEY_RET_LINE_KE },

  { ARCH_WOODSTOCK, "crc",  "cf1",        CRC_EXT_FLAG_F1 },
  { ARCH_WOODSTOCK, "crc",  "cf2",        CRC_EXT_FLAG_F2 },
  { ARCH_WOODSTOCK, "crc",  "cf3",        CRC_EXT_FLAG_F3 },
  { ARCH_WOODSTOCK, "crc",  "cf4",        CRC_EXT_FLAG_F4 },

  { ARCH_UNKNOWN,   NULL,  NULL,          0 },
};

static const calcdef_flag_info_t *get_flag_by_name(arch_t arch, const char *chip_id, const char *s)
{
  for (const calcdef_flag_info_t *fi = flag_info; fi->name; fi++)
  {
    if (arch != fi->arch)
    {
      continue;
    }
    if (chip_id && (strcasecmp(chip_id, fi->chip_id) != 0))
    {
      continue;
    }
    if (strcasecmp(s, fi->name) == 0)
    {
      return fi;
    }
  }

  return NULL;
}


static bank_mask_t parse_bank_mask (calcdef_t *calcdef, const char *s)
{
  bank_mask_t bank_mask = 0;
  while (*s)
    {
      int bank;
      char c = *(s++);
      if ((c >= '0') && (c <= '9'))
	bank = c - '0';
      else if ((c >= 'a') & (c <= 'f'))
	bank = 10 + c - 'a';
      else if ((c >= 'A') & (c <= 'F'))
	bank = 10 + c - 'A';
      else
	{ calcdef_error(calcdef, "invalid bank\n"); return 0; }
      bank_mask |= (1 << bank);
    }
  if (! bank_mask)
    calcdef_error(calcdef, "memory must be in at least one bank\n");
  return bank_mask;
}


static uint8_t parse_id (calcdef_t *calcdef, const char *s)
{
  unsigned long id;
  char *endptr = NULL;

  if (!*s) { calcdef_error(calcdef,"empty character id"); return 0; }
  if (s [0] == '\'')
    {
      if ((s [1] != '\0') && (s [2] == '\'') && (s [3] == '\0'))
	id = s [1];
      else
	{ calcdef_error(calcdef, "invalid character literal in id\n"); return 0; }
    }
  else
    {
      id = strtoul (s, & endptr, 0);
      if (endptr && (*endptr != '\0'))
	{ calcdef_error(calcdef, "invalid character in id\n"); return 0; }
    }

  if (id > 255) { calcdef_error(calcdef, "char id exceeds 255\n"); return 0; }
  return (uint8_t) id;
}

static void parse_segments (void *ref,
			    const xmlChar *ch,
			    int len)
{
  calcdef_t *calcdef = ref;
  uint32_t segment_bitmap = 0;
  int count = 0;

  while (len--)
    {
      char c = (char) *(ch++);
      if (isspace ((unsigned char)c))
	continue;
      if ((c >= 'a') && (c <= 'z'))
	{
	  segment_bitmap |= (1 << (c - 'a'));
	  count++;
	}
      else if (c == '.')
	{
	  count++;
	}
      else
	NCD_FAIL (3, "invalid character '%c' in segments\n", c);
    }
  if (count != calcdef->chip->char_gen->count)
    NCD_FAIL (3, "char %02x incorrect segment count %d, should be %d\n", calcdef->chip->char_gen->id, count, calcdef->chip->char_gen->count);
  calcdef->chip->char_gen->char_gen [calcdef->chip->char_gen->id] = segment_bitmap;
}


static void parse_bitmap (void *ref,
			  const xmlChar *ch,
			  int len)
{
  calcdef_t *calcdef = ref;
  uint64_t bitmap = 0;
  int count = 0;

  while (len--)
    {
      char c = (char) *(ch++);
      if (isspace ((unsigned char)c))
	continue;
      if (c == '.')
	{
	  bitmap <<= 1;
	  count++;
	}
      else if (c == '*')
	{
	  bitmap = (bitmap << 1) | 1;
	  count++;
	}
      else
	NCD_FAIL (3, "invalid character '%c' in bitmap\n", c);
    }
  if (count != calcdef->chip->char_gen->count)
    NCD_FAIL (3, "char %02x incorrect bitmap pixel count %d, should be %d\n", calcdef->chip->char_gen->id, count, calcdef->chip->char_gen->count);
  calcdef->chip->char_gen->char_gen [calcdef->chip->char_gen->id] = bitmap;
}


static void parse_calcdef (calcdef_t *calcdef,
			   const xmlChar **attrs)
{
  int i;
  bool got_version = false;
  bool got_arch = false;
  bool got_platform = false;
  bool got_model = false;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "version") == 0)
	{
	  if (strcmp ((char *) attrs [i + 1], "1.0") != 0)
	    warning ("Unrecognized version '%s' of NCD format\n",
		     attrs [i + 1]);
	  got_version = true;
	}
      else if (strcmp ((char *) attrs [i], "arch") == 0)
	{
	  calcdef->arch = find_arch_by_name ((char *) attrs [i + 1]);
	  if (calcdef->arch == ARCH_UNKNOWN)
	    NCD_FAIL (3, "Unknown architecture %s\n", attrs [i + 1]);
	  got_arch = true;
	}
      else if (strcmp ((char *) attrs [i], "arch_variant") == 0)
	{
	  calcdef->arch_variant = atoi ((char *) attrs [i + 1]);
	}
      else if (strcmp ((char *) attrs [i], "platform") == 0)
	{
	  calcdef->platform = find_platform_by_name ((char *) attrs [i + 1]);
	  if (calcdef->platform == PLATFORM_UNKNOWN)
	    NCD_FAIL (3, "Unknown platform %s\n", attrs [i + 1]);
	  got_platform = true;
	}
      else if (strcmp ((char *) attrs [i], "model") == 0)
	{
	  calcdef->model_name = newstr ((char *) attrs [i + 1]);
	  got_model = true;
	}
      else if (strcmp ((char *) attrs [i], "copyright") == 0)
	{
	  calcdef->ncd_copyright = newstr ((char *) attrs [i + 1]);
	}
      else if (strcmp ((char *) attrs [i], "license") == 0)
	{
	  calcdef->ncd_license = newstr ((char *) attrs [i + 1]);
	}
      else
	warning ("unknown attribute '%s' in 'loc' element\n", attrs [i]);
    }
  if (! got_version)
    warning ("calcdef element doesn't have version attribute\n");
  if (! got_arch)
    NCD_FAIL (3, "calcdef element doesn't have arch attribute\n");
  if (! got_platform)
    NCD_FAIL (3, "calcdef element doesn't have platform attribute\n");
  if (! got_model)
    NCD_FAIL (3, "calcdef element doesn't have model attribute\n");
}


static void parse_inst_clock (calcdef_t *calcdef,
			      const xmlChar **attrs)
{
  int i;
  bool got_freq = false;
  char *endptr = NULL;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "freq") == 0)
	{
	  calcdef->clock_frequency = strtod ((char *) attrs [i + 1], & endptr);
	  if (endptr && (*endptr != '\0'))
	    NCD_FAIL (3, "invalid character '%c' in freq\n", *endptr);
	  got_freq = true;
	}
      else if (strcmp ((char *) attrs [i], "osc_type") == 0)
	{
	  ;  // we don't really care
	}
      else
	warning ("unknown attribute '%s' in 'inst_clock' element\n", attrs [i]);
    }
  if (! got_freq)
    NCD_FAIL (3, "inst_clock element doesn't have freq attribute\n");
}


static void parse_key_scanner(calcdef_t *calcdef,
			      const xmlChar **attrs)
{
  int i;
  char *endptr = NULL;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "as_flags") == 0)
	{
	  calcdef->key_scanner_as_flags = strtod ((char *) attrs [i + 1], & endptr);
	  if (endptr && (*endptr != '\0'))
	    NCD_FAIL (3, "invalid character '%c' in as_flags\n", *endptr);
	}
      else
	warning ("unknown attribute '%s' in 'key_scanner' element\n", attrs [i]);
    }
}


static void parse_keyboard (calcdef_t *calcdef UNUSED,
			    const xmlChar **attrs UNUSED)
{
  if (calcdef->keyboard_map)
    NCD_FAIL (3, "only one keyboard element allowed per ncd file\n");

  calcdef->keyboard_map = alloc (sizeof (calcdef_key_t *) *
				 (2 * MAX_KEYCODE + 1));

  // Note that because user keycodes can be negative, we offset
  // the base of the keyboard map.
  calcdef->keyboard_map += MAX_KEYCODE;
}


static bool parse_key_attr_ret_line(calcdef_t *calcdef,
				    const char *attr_val,
				    const calcdef_flag_info_t **ret_line,
				    const calcdef_flag_info_t **extra_ret_line)
{
  // split flag names at commas (can't use strtok because str is const)
  char name_buf[MAX_FLAG_NAME_LEN+1];  // include a final char for trailing NULL

  *ret_line = NULL;
  *extra_ret_line = NULL;

  const char *begin = attr_val;
  while (true)
  {
    const char *end = strchr(begin, ',');
    size_t len;
    if (end)
      len = end - begin;
    else
      len = strlen(begin);
    if (len > MAX_FLAG_NAME_LEN)
      return false;
    memcpy(name_buf, begin, len);
    name_buf[len] = 0;
    const calcdef_flag_info_t *flag_info = get_flag_by_name(calcdef->arch, NULL, name_buf);
    if (! flag_info)
      return false;
    if (! *ret_line)
    {
      *ret_line = flag_info;
    }
    else if (! *extra_ret_line)
    {
      *extra_ret_line = flag_info;
    }
    else
    {
      calcdef_error(calcdef, "key element maximum of two ret_lines are supported\n");
      return false;
    }
    if (! end)
      return true;
    begin += len + 1;  // skip flag name and comma
  }
}


static void parse_key (calcdef_t *calcdef,
		       const xmlChar **attrs)
{
  bool got_user_keycode = false;
  long user_keycode;

  bool got_hw_keycode = false;
  unsigned long hw_keycode;

  calcdef_key_t pending_key = {0};
  calcdef_key_t *key = &pending_key;

  for (int i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "user_keycode") == 0)
	{
	  char *endptr;
	  user_keycode = strtol ((char *) attrs [i + 1], & endptr, 0);
	  if ((user_keycode < -MAX_KEYCODE) || (user_keycode > MAX_KEYCODE))
	    NCD_FAIL (3, "user keycode %ld out of range\n", user_keycode);
	  if (endptr && (*endptr != '\0'))
	    NCD_FAIL (3, "invalid character '%c' in user_keycode\n", *endptr);
	  got_user_keycode = true;
	}
      else if (strcmp ((char *) attrs [i], "scan_line") == 0)
	{
	  key->scan_line = atoi((const char *) attrs[i+1]);
	}
      else if (strcmp ((char *) attrs [i], "ret_line") == 0)
	{
	  if (! parse_key_attr_ret_line(calcdef,
					(const char *) attrs[i+1],
					& key->ret_line,
					& key->extra_ret_line))
	  {
	    NCD_FAIL(3, "key has invalid ret_line attribute \"%s\"\n", attrs[i+1]);
	  }
	}
      else if (strcmp ((char *) attrs [i], "hw_keycode") == 0)
	{
	  char *endptr;
	  hw_keycode = strtoul ((char *) attrs [i + 1], & endptr, 0);
	  if (endptr && (*endptr != '\0'))
	    NCD_FAIL (3, "invalid character '%c' in hw_keycode\n", *endptr);
	  got_hw_keycode = true;
	}
      else
	warning ("unknown attribute '%s' in 'key' element\n", attrs [i]);
    }

  if (! got_user_keycode)
    NCD_FAIL (3, "key element doesn't have user_keycode attribute\n");
  if (! got_hw_keycode)
    NCD_FAIL (3, "key element doesn't have hw_keycode attribute\n");

  if (calcdef->keyboard_map [user_keycode])
    warning ("duplicate key element\n");

  key->hw_keycode = (hw_keycode_t) hw_keycode;

  free(calcdef->keyboard_map[user_keycode]);
  calcdef->keyboard_map[user_keycode] = alloc(sizeof *key);
  *calcdef->keyboard_map[user_keycode] = *key;
}


static void parse_flag (calcdef_t *calcdef,
			const xmlChar **attrs)
{
  int i;
  calcdef_flag_t *flag;
  bool got_number = false;
  bool got_value = false;

  flag = alloc (sizeof (calcdef_flag_t));
  flag->next = calcdef->sw->position->flag;
  calcdef->sw->position->flag = flag;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "chip_id") == 0)
	{
	  flag->chip_id = newstr ((char *) attrs [i + 1]);
	}
      else if (strcmp ((char *) attrs [i], "number") == 0)
	{
	  const calcdef_flag_info_t *flag_info = get_flag_by_name(calcdef->arch,
								  flag->chip_id,
								  (const char *) attrs[i+1]);
	  if (! flag_info)
	    {
	      NCD_FAIL(3, "unrecognized flag %s\n", (const char *) attrs [i + 1]);
	    }
	  flag->number = flag_info->number;
	  got_number = true;
	}
      else if (strcmp ((char *) attrs [i], "value") == 0)
	{
	  flag->value = atoi ((char *) attrs [i + 1]);
	  got_value = true;
	}
      else
	warning ("unknown attribute '%s' in 'flag' element\n", attrs [i]);
    }
  if (! got_number)
    {
      NCD_FAIL (3, "flag element doesn't have number attribute\n");
    }
  if (! got_value)
    {
      NCD_FAIL (3, "flag element doesn't have value attribute\n");
    }


}


static void parse_switch_pos (calcdef_t *calcdef,
			      const xmlChar **attrs)
{
  int i;
  calcdef_switch_position_t *pos;
  bool got_position = false;

  pos = alloc (sizeof (calcdef_switch_position_t));
  pos->next = calcdef->sw->position;
  calcdef->sw->position = pos;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "position") == 0)
	{
	  pos->position = atoi ((char *) attrs [i + 1]);
	  got_position = true;
	}
      else
	warning ("unknown attribute '%s' in 'switch_pos' element\n", attrs [i]);
    }
  if (! got_position)
    {
      NCD_FAIL (3, "switch_pos element doesn't have position attribute\n");
      return;
    }


}


static void parse_switch (calcdef_t *calcdef UNUSED,
			  const xmlChar **attrs UNUSED)
{
  int i;
  calcdef_switch_t *sw;
  bool got_number = false;

  sw = alloc (sizeof (calcdef_switch_t));
  sw->next = calcdef->sw;
  calcdef->sw = sw;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "number") == 0)
	{
	  sw->number = atoi ((char *) attrs [i + 1]);
	  got_number = true;
	}
      else
	warning ("unknown attribute '%s' in 'switch' element\n", attrs [i]);
    }
  if (! got_number)
    {
      NCD_FAIL (3, "switch element doesn't have number attribute\n");
      return;
    }


}


static void parse_hybrid (calcdef_t *calcdef UNUSED,
			  const xmlChar **attrs UNUSED)
{
}


static void parse_chip (calcdef_t *calcdef,
			const xmlChar **attrs UNUSED)
{
  calcdef_chip_t *chip;
  int i;

  chip = alloc (sizeof (calcdef_chip_t));
  chip->next = calcdef->chip;
  calcdef->chip = chip;

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "id") == 0)
	{
	  chip->id = newstr ((char *) attrs [i + 1]);
	}
      else if (strcmp ((char *) attrs [i], "type") == 0)
	{
	  chip->type = find_chip_type_by_name ((char *) attrs [i + 1]);
          if (!strcmp((char *)attrs[i+1],"woodstock_rom") || !strcmp((char *)attrs[i+1],"woodstock_rom_anode_driver"))
            chip->type = CHIP_WOODSTOCK_ROM_ANODE_DRIVER;
	}
      else if (strcmp ((char *) attrs [i], "index") == 0)
	{
	  chip->index = str_to_int32 ((char *) attrs [i + 1], NULL, 0);
	}
      else if (strcmp ((char *) attrs [i], "flags") == 0)
	{
	  chip->flags = str_to_int32 ((char *) attrs [i + 1], NULL, 0);
	}
      else
	warning ("unknown attribute '%s' in 'chip' element\n", attrs [i]);
    }


}


static void parse_part_info (calcdef_t *calcdef UNUSED,
			     const xmlChar **attrs UNUSED)
{
}


static void parse_vendor_name (calcdef_t *calcdef UNUSED,
			       const xmlChar **attrs UNUSED)
{
}


static void parse_part_number (calcdef_t *calcdef UNUSED,
			       const xmlChar **attrs UNUSED)
{
}


static void parse_date_code (calcdef_t *calcdef UNUSED,
			     const xmlChar **attrs UNUSED)
{
}

static void parse_memory (calcdef_t *calcdef,
			  const xmlChar **attrs)
{
  calcdef_mem_t *mem;
  int i;
  bool got_addr_space = false;
  bool got_base_addr = false;
  bool got_size = false;

  mem = alloc (sizeof (calcdef_mem_t));
  mem->next = calcdef->chip->mem;
  calcdef->chip->mem = mem;

  mem->bank_mask = (1 << 0);   // default bank 0 only

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      // build_ncd numbers additional ROM notices copyright2, copyright3, ...
      if ((strncmp ((char *) attrs [i], "copyright", 9) == 0) &&
          (strspn ((char *) attrs [i] + 9, "0123456789") ==
           strlen ((char *) attrs [i] + 9)))
	{
	}
      else if (strcmp ((char *) attrs [i], "license") == 0)
	{
	}
      else if (strcmp ((char *) attrs [i], "addr_space") == 0)
	{
	  mem->addr_space = newstr ((char *) attrs [i + 1]);
	  got_addr_space = true;
	}
      else if (strcmp ((char *) attrs [i], "banks") == 0)
	mem->bank_mask = parse_bank_mask (calcdef, (char *) attrs [i + 1]);
      else if (strcmp ((char *) attrs [i], "base_addr") == 0)
	{
	  mem->base_addr = str_to_uint32 ((char *) attrs [i + 1], NULL, 0);
	  got_base_addr = true;
	}
      else if (strcmp ((char *) attrs [i], "size") == 0)
	{
	  mem->size = str_to_uint32 ((char *) attrs [i + 1], NULL, 0);
	  got_size = true;
	}
      else
	warning ("unknown attribute '%s' in 'memory' element\n", attrs [i]);
    }
  if (! got_addr_space)
    NCD_FAIL (3, "memory element doesn't have version attribute\n");
  if (! got_base_addr)
    NCD_FAIL (3, "memory element doesn't have base_addr attribute\n");
  if (! got_size)
    NCD_FAIL (3, "memory element doesn't have size attribute\n");
}


static void parse_loc (calcdef_t *calcdef,
		       const xmlChar **attrs)
{
  bool got_addr = false;
  bool got_data = false;
  addr_t addr;
  addr_t offset;
  rom_word_t data;
  int i;
    
  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "addr") == 0)
	{
	  addr = str_to_uint32 ((char *) attrs [i + 1], NULL, 0);
	  got_addr = true;
	}
      else if (strcmp ((char *) attrs [i], "data") == 0)
	{
	  data = str_to_uint32 ((char *) attrs [i + 1], NULL, 0);
	  got_data = true;
	}
      else
	warning ("unknown attribute '%s' in 'loc' element\n", attrs [i]);
    }
  if (! got_addr)
    NCD_FAIL (3, "missing 'addr' attribute in 'loc' element\n");
  if (! got_data)
    NCD_FAIL (3, "missing 'data' attribute in 'loc' element\n");

  // range check addr
  if ((addr < calcdef->chip->mem->base_addr) ||
      (addr >= (calcdef->chip->mem->base_addr + calcdef->chip->mem->size)))
    NCD_FAIL (3, "address %03x out of range\n", addr);

  offset = addr - calcdef->chip->mem->base_addr;

  if (! calcdef->chip->mem->data)
    calcdef->chip->mem->data = alloc (calcdef->chip->mem->size * sizeof (rom_word_t));

  calcdef->chip->mem->data [offset] = data;
}


static void parse_chargen (calcdef_t *calcdef,
			   const xmlChar **attrs)
{
  int i;
  bool got_type = false;
  bool got_count = false;

  if (! calcdef->chip)
    NCD_FAIL (3, "chargen element must be nested in chip element\n");
  if (calcdef->chip->char_gen)
    NCD_FAIL (3, "only one chargen element allowed per chip\n");

  calcdef->chip->char_gen = alloc (sizeof (calcdef_char_gen_t));
  calcdef->chip->char_gen->char_gen = alloc (sizeof (segment_bitmap_t) * 256);

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "type") == 0)
	{
	  if (strcmp ((char *) attrs [i + 1], "segment") == 0)
	    {
	      got_type = true;
	      calcdef->chip->char_gen->bitmap = false;
	    }
	  else if (strcmp ((char *) attrs [i + 1], "bitmap") == 0)
	    {
	      got_type = true;
	      calcdef->chip->char_gen->bitmap = true;
	    }
	  else
	    NCD_FAIL (3, "unrecognized chargen type\n");
	}
      else if (strcmp ((char *) attrs [i], "count") == 0)
	{
	  got_count = true;
	  calcdef->chip->char_gen->count = atoi ((char *) attrs [i + 1]);
	}
      else
	warning ("unknown attribute '%s' in 'chargen' element\n", attrs [i]);
    }
  if (! got_type)
    NCD_FAIL (3, "chargen element doesn't have type attribute\n");
  if (!got_count || calcdef->chip->char_gen->count < 1 || calcdef->chip->char_gen->count > 64)
    NCD_FAIL(3, "chargen count must be between 1 and 64\n");
}


static void parse_char (calcdef_t *calcdef,
			const xmlChar **attrs)
{
  int i;
  uint8_t id;
  bool got_id = false;

  if ((! calcdef->chip) || (! calcdef->chip->char_gen))
    NCD_FAIL (3, "char element must be nested in chargen element\n");

  for (i = 0; attrs && attrs [i]; i += 2)
    {
      if (strcmp ((char *) attrs [i], "id") == 0)
	{
	  id = parse_id (calcdef, (char *) attrs [i + 1]);
	  got_id = true;
	}
      else if (strcmp ((char *) attrs [i], "text") == 0)
	{
	  // ignored for now
	}
      else if (strcmp ((char *) attrs [i], "end") == 0)
	{
	  // ignored for now
	}
      else
	warning ("unknown attribute '%s' in 'char' element\n", attrs [i]);
    }
  if (! got_id)
    NCD_FAIL (3, "char element doesn't have id attribute\n");
  calcdef->chip->char_gen->id = id;
  if (calcdef->chip->char_gen->bitmap)
    sax_handler.characters = parse_bitmap;
  else
    sax_handler.characters = parse_segments;
}


static void parse_lcd (calcdef_t *calcdef UNUSED,
		       const xmlChar **attrs UNUSED)
{
  bool got_digits = false;
  bool got_segments = false;
  int digits;
  int segments;
  
  for (int i = 0; attrs && attrs[i]; i += 2)
    {
      if (strcmp((char *) attrs[i], "digits") == 0)
	{
	  digits = atoi((char *) attrs[i+1]);
	  got_digits = true;
	}
      else if (strcmp((char *) attrs[i], "segments") == 0)
	{
	  segments = atoi((char *) attrs[i+1]);
	  got_segments = true;
	}
      else
	warning("unknown attribute '%s' in lcd element\n", attrs[i]);
    }
  if (! got_digits)
    NCD_FAIL(3, "lcd element doesn't have digits attribute\n");
  if ((digits < 0) || (digits > LCD_MAX_DIGITS))
    NCD_FAIL(3, "lcd element has invalid digits attribute %d\n", digits);
  if (! got_segments)
    NCD_FAIL(3, "lcd element doesn't have segments attribute\n");
  if ((segments < 0) || (segments > LCD_MAX_SEGMENTS))
    NCD_FAIL(3, "lcd element has invalid segments attribute %d\n", segments);

  if (calcdef->lcd_map) NCD_FAIL(3, "duplicate LCD map\n");
  int size = digits * segments;
  calcdef->lcd_map = alloc(sizeof(calcdef_lcd_map_t) + size * sizeof(int16_t));
  calcdef->lcd_map->digits = digits;
  calcdef->lcd_map->segments = segments;
  for (int i = 0; i < size; i++)
      calcdef->lcd_map->bit[i] = -1;
}

static int lcd_digit = -1;

static void parse_digit (calcdef_t *calcdef,
			 const xmlChar **attrs)
{
  bool got_digit = false;
  int digit;

  if (! calcdef->lcd_map)
    NCD_FAIL(3, "digit element without lcd element\n");

  for (int i = 0; attrs && attrs[i]; i += 2)
    {
      if (strcmp((char *) attrs[i], "digit") == 0)
	{
	  digit = atoi((char *) attrs[i+1]);
	  got_digit = true;
	}
    }
  if (! got_digit)
    NCD_FAIL(3, "digit element doesn't have digit attribute\n");
  if ((digit < 0) || (digit >= calcdef->lcd_map->digits))
    NCD_FAIL(3, "digit element doesn't have invalid value %d\n", digit);
  lcd_digit = digit;
}

static void parse_segment (calcdef_t *calcdef,
			   const xmlChar **attrs)
{
  bool got_segment = false;
  bool got_reg = false;
  bool got_bit = false;

  int segment;
  int reg;
  int bit;

  if (! calcdef->lcd_map)
    NCD_FAIL(3, "segment element without lcd element\n");

  for (int i = 0; attrs && attrs[i]; i += 2)
    {
      if (strcmp((char *) attrs[i], "segment") == 0)
	{
	  segment = attrs[i+1][0] - 'a';
	  got_segment = true;
	}
      if (strcmp((char *) attrs[i], "reg") == 0)
	{
	  reg = atoi((char *) attrs[i+1]);
	  got_reg = true;
	}
      else if (strcmp((char *) attrs[i], "bit") == 0)
	{
	  bit = atoi((char *) attrs[i+1]);
	  got_bit = true;
	}
    }
  if (! got_segment)
    NCD_FAIL(3, "segment element doesn't have segment attribute\n");
  if (! got_reg)
    NCD_FAIL(3, "segment element doesn't have reg attribute\n");
  if (! got_bit)
    NCD_FAIL(3, "segment element doesn't have bit attribute\n");
  if ((segment < 0) || (segment >= calcdef->lcd_map->segments))
    NCD_FAIL(3, "segment element has invalid segment attribute %d\n", segment);
  if ((reg != -1) && (reg != 9) && (reg != 10))
    NCD_FAIL(3, "segment element has invalid reg attribute %d\n", reg);
  if ((bit < -1) || (bit >= 56))
    NCD_FAIL(3, "segment element has invalid bit attribute %d\n", bit);
  int16_t value = -1;
  if ((reg != -1) && (bit != -1))
    value = (reg << 8) + bit;
  calcdef->lcd_map->bit[lcd_digit * calcdef->lcd_map->segments + segment] = value;
}

typedef void element_handler_t (calcdef_t *calcdef,
				const xmlChar **attrs);


typedef struct
{
  char *name;
  element_handler_t *handler;
} element_handler_info_t;


static element_handler_info_t element_handlers [] =
{
  { "calcdef",     parse_calcdef },
  { "inst_clock",  parse_inst_clock },
  { "key_scanner", parse_key_scanner },
  { "keyboard",    parse_keyboard },
  { "key",         parse_key },
  { "switch",      parse_switch },
  { "switch_pos",  parse_switch_pos },
  { "flag",        parse_flag },
  { "hybrid",      parse_hybrid },
  { "chip",        parse_chip },
  { "part_info",   parse_part_info },
  { "vendor_name", parse_vendor_name },
  { "part_number", parse_part_number },
  { "date_code",   parse_date_code },
  { "memory",      parse_memory },
  { "loc",         parse_loc },
  { "chargen",     parse_chargen },
  { "char",        parse_char },
  { "lcd",         parse_lcd },
  { "digit",       parse_digit },
  { "segment",     parse_segment },
};


static const int element_handler_count = (sizeof (element_handlers) / sizeof (element_handler_info_t));


static void sax_start_element (void *ref,
			       const xmlChar *name,
			       const xmlChar **attrs)
{
  calcdef_t *calcdef = ref;
  int i;

  for (i = 0; i < element_handler_count; i++)
    if (xml_strcmp (name, element_handlers [i].name) == 0)
      {
	element_handlers [i].handler (calcdef, attrs);
	return;
      }

  warning ("unknown element '%s'\n", name);
}


static void sax_end_element (void *ref UNUSED,
			     const xmlChar *name UNUSED)
{
  sax_handler.characters = NULL;
}


static xmlSAXHandler sax_handler =
{
  .getEntity     = sax_get_entity,
  .startElement  = sax_start_element,
  .characters    = NULL,               // will change dynamically
  .endElement    = sax_end_element,
  .warning       = sax_warning,
  .error         = sax_error,
  .fatalError    = sax_fatal_error,
};


#ifdef NP_NATIVE
/* Validate nesting and numeric conversions before invoking the legacy builders.
   DOM input is bounded, external subsets are never loaded, and entities with
   declarations are rejected rather than expanded. */
static bool ncd_number(calcdef_t *c, const char *text, long long low, long long high) {
  char *end; errno = 0;
  long long value = strtoll(text, &end, 0);
  if (!*text || *end || errno || value < low || value > high) {
    calcdef_error(c, "invalid numeric attribute '%s'", text); return false;
  }
  return true;
}
static bool ncd_attributes(calcdef_t *c, const char *tag, const xmlChar **attrs) {
  for (int i = 0; attrs && attrs[i]; i += 2) {
    const char *key = (const char *)attrs[i], *v = (const char *)attrs[i+1];
    long long low = 0, high = INT_MAX; bool numeric = false;
    if (!strcmp(key,"freq")) {
      char *end; errno = 0; double value = strtod(v,&end);
      if (!*v || *end || errno || !isfinite(value) || value <= 0 || value > 100000000) {
        calcdef_error(c,"clock frequency must be finite and between 0 and 100 MHz"); return false;
      }
    }
    const char *names[] = {"arch_variant","index","flags","base_addr","size","addr","data","count","digits","segments","digit","reg","bit","value","position","scan_line","user_keycode","hw_keycode","as_flags"};
    for (unsigned n=0;n<sizeof names/sizeof *names;n++) if (!strcmp(key,names[n])) numeric=true;
    if (!strcmp(key,"number") && strcmp(tag,"flag")) numeric=true;
    if (!strcmp(key,"user_keycode")) {low=-MAX_KEYCODE;high=MAX_KEYCODE;}
    if (!strcmp(key,"reg") || !strcmp(key,"bit")) low=-1;
    if (!strcmp(key,"data")) high=1023;
    if (!strcmp(key,"hw_keycode")) high=255;
    if (!strcmp(key,"scan_line")) high=15;
    if (!strcmp(key,"as_flags") || !strcmp(key,"value")) high=1;
    if (numeric && !ncd_number(c,v,low,high)) return false;
  }
  return true;
}
static bool ncd_parent(const char *name,const char *parent) {
  if (!strcmp(name,"calcdef")) return !parent;
  if (!parent) return false;
  if (!strcmp(name,"chip")) return !strcmp(parent,"calcdef") || !strcmp(parent,"hybrid");
  if (!strcmp(name,"hybrid") || !strcmp(name,"keyboard")) return !strcmp(parent,"calcdef");
  if (!strcmp(name,"part_info")) return !strcmp(parent,"chip") || !strcmp(parent,"hybrid");
  if (!strcmp(name,"vendor_name") || !strcmp(name,"part_number") || !strcmp(name,"date_code")) return !strcmp(parent,"part_info");
  if (!strcmp(name,"memory") || !strcmp(name,"chargen") || !strcmp(name,"lcd") || !strcmp(name,"inst_clock") || !strcmp(name,"key_scanner")) return !strcmp(parent,"chip");
  if (!strcmp(name,"loc")) return !strcmp(parent,"memory");
  if (!strcmp(name,"char")) return !strcmp(parent,"chargen");
  if (!strcmp(name,"key") || !strcmp(name,"switch")) return !strcmp(parent,"keyboard");
  if (!strcmp(name,"switch_pos")) return !strcmp(parent,"switch");
  if (!strcmp(name,"flag")) return !strcmp(parent,"switch_pos");
  if (!strcmp(name,"digit")) return !strcmp(parent,"lcd");
  if (!strcmp(name,"segment")) return !strcmp(parent,"digit");
  return false;
}
static bool ncd_walk(calcdef_t *c,xmlNode *node,const char *parent,unsigned depth,unsigned *nodes) {
  for (;node;node=node->next) {
    if (node->type == XML_COMMENT_NODE || node->type == XML_TEXT_NODE) continue;
    if (node->type != XML_ELEMENT_NODE || depth>16 || ++*nodes>262144 ||
        !ncd_parent((const char *)node->name,parent)) {
      calcdef_error(c,"unsupported or misplaced NCD element near line %ld",xmlGetLineNo(node));return false;
    }
    const char *tag=(const char *)node->name;
    const xmlChar *attrs[65]={0}; unsigned count=0;
    for (xmlAttr *a=node->properties;a;a=a->next) {
      if (count==64) {calcdef_error(c,"too many element attributes");break;}
      attrs[count++]=a->name;
      attrs[count++]=xmlNodeListGetString(node->doc,a->children,1);
      if (!attrs[count-1]) {calcdef_error(c,"invalid attribute value");break;}
    }
    if (!c->failed && ncd_attributes(c,tag,attrs)) {
      for (int i=0;i<element_handler_count;i++) if (!strcmp(tag,element_handlers[i].name)) {
        element_handlers[i].handler(c,attrs);break;
      }
    }
    for (unsigned i=1;i<count;i+=2) xmlFree((void *)attrs[i]);
    if (c->failed) return false;
    if (!strcmp(tag,"calcdef")) {
      bool compatible = (c->arch==ARCH_CLASSIC && c->platform==PLATFORM_CLASSIC) ||
        (c->arch==ARCH_NUT && (c->platform==PLATFORM_COCONUT || c->platform==PLATFORM_VOYAGER)) ||
        (c->arch==ARCH_WOODSTOCK && (c->platform==PLATFORM_WOODSTOCK || c->platform==PLATFORM_HAWKEYE || c->platform==PLATFORM_TOPCAT || c->platform==PLATFORM_CLYDE || c->platform==PLATFORM_SPICE || c->platform==PLATFORM_KISS)) ||
        (c->arch==ARCH_CRICKET && c->platform==PLATFORM_CRICKET) ||
        (c->arch==ARCH_CAPRICORN && c->platform==PLATFORM_KANGAROO);
      if (!compatible || !c->model_name || !*c->model_name) {calcdef_error(c,"incompatible CPU architecture/platform or missing model");return false;}
      if (!strcmp(c->model_name, "25c") &&
          (c->arch != ARCH_WOODSTOCK || c->platform != PLATFORM_WOODSTOCK ||
           !(c->arch_variant & AV_CMOS_RAM_NO_BULK_CLEAR))) {
        calcdef_error(c, "HP-25C requires a Woodstock definition with the CMOS RAM flag (arch_variant mask 0x08). Use the bundled 25c.ncd.");
        return false;
      }
    }
    if (!strcmp(tag,"chip")) {
      chip_type_t t=c->chip->type;
      bool compatible=(c->arch==ARCH_CLASSIC && t>=CHIP_CLASSIC_CTC && t<=CHIP_CLASSIC_PROGRAM_MEMORY) ||
        (c->arch==ARCH_WOODSTOCK && t>=CHIP_WOODSTOCK_ACT && t<=CHIP_SPICE_ACT &&
         t!=CHIP_CRICKET_ACT && t!=CHIP_CRICKET_ROM) ||
        (c->arch==ARCH_CRICKET && t>=CHIP_CRICKET_ACT && t<=CHIP_CRICKET_ROM) ||
        (c->arch==ARCH_NUT && t>=CHIP_NUT_CPU && t<=CHIP_VOYAGER_R2D2) ||
        (c->arch==ARCH_CAPRICORN && t==CHIP_CAPRICORN_CPU);
      /* The LCD implementations share nut_reg->display_chip but have
         incompatible storage. Never install the other platform's driver. */
      if ((t==CHIP_COCONUT_LCD && c->platform!=PLATFORM_COCONUT) ||
          (t==CHIP_VOYAGER_R2D2 && c->platform!=PLATFORM_VOYAGER)) compatible=false;
      bool index_ok = t==CHIP_HEPAX ? c->chip->index>=1 && c->chip->index<=4 : c->chip->index<=1;
      if (!compatible || !index_ok || ++c->parsed_chips>256) {calcdef_error(c,"unsupported chip type or index for architecture");return false;}
      for(calcdef_chip_t *old=c->chip->next;old;old=old->next)
        if (get_chip_type_info(t)->chip_install_fn && old->type==t && old->index==c->chip->index) {
          calcdef_error(c,"duplicate chip id or installed chip index");return false;
        }
    }
    if (!strcmp(tag,"memory")) {
      calcdef_mem_t *m=c->chip->mem;
      bool rom=m->addr_space && !strcmp(m->addr_space,"inst");
      bool ram=m->addr_space && !strcmp(m->addr_space,"data");
      unsigned limit=rom?(c->arch==ARCH_NUT?65536:4096):(c->arch==ARCH_NUT?1024:c->arch==ARCH_WOODSTOCK?256:(c->arch_variant&3)?100:10);
      unsigned banks=c->arch==ARCH_NUT?5:c->arch==ARCH_WOODSTOCK?((c->arch_variant&0x40)?4:2):1;   /* 0x40 = AV_BANK2, the 95C's banks 2 and 3 */
      if ((ram && c->arch==ARCH_CRICKET) || (!rom&&!ram) || !m->size || m->base_addr>=limit || m->size>limit-m->base_addr ||
          !m->bank_mask || (m->bank_mask>>banks)) {calcdef_error(c,"memory address, size or banks exceed architecture bounds");return false;}
      if (rom && c->arch==ARCH_WOODSTOCK && (m->bank_mask&0xc) && m->base_addr<02000) {calcdef_error(c,"ROM banks 2 and 3 cannot cover page 0 (the first 1K words)");return false;}
      if (rom) {
        if (c->rom_words + m->size > 1048576) {calcdef_error(c,"NCD total ROM storage exceeds one million words");return false;}
        c->rom_words += m->size;
        m->data=alloc(m->size*sizeof *m->data);
      }
    }
    if (!strcmp(tag,"char")) {
      xmlChar *text=xmlNodeGetContent(node);
      if (!text) {calcdef_error(c,"missing character pattern");return false;}
      if(c->chip->char_gen->bitmap) parse_bitmap(c,text,xmlStrlen(text));
      else parse_segments(c,text,xmlStrlen(text));
      xmlFree(text);
      if(c->failed)return false;
    }
    if (!ncd_walk(c,node->children,tag,depth+1,nodes)) return false;
  }
  return true;
}
static bool ncd_load_native(calcdef_t *c,const char *path) {
  if (!path || !*path) {calcdef_error(c,"missing NCD filename");return false;}
  FILE *file=fopen(path,"rb");
  if (!file) {calcdef_error(c,"cannot open NCD file: %s",path);return false;}
  bool ok=false;char *text=NULL;xmlDoc *doc=NULL;
  if(fseek(file,0,SEEK_END))goto done;
  long size=ftell(file);
  if(size<=0 || size>8*1024*1024)goto done;
  rewind(file);text=malloc((size_t)size+1);if(!text)goto done;
  if(fread(text,1,(size_t)size,file)!=(size_t)size || ferror(file))goto done;
  text[size]=0;if(memchr(text,0,(size_t)size))goto done;
  doc=xmlReadMemory(text,(int)size,path,NULL,XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING);
  if(!doc)goto done;
  if((doc->intSubset && doc->intSubset->children) || doc->extSubset) {
    calcdef_error(c,"NCD entity/DTD declarations are not supported");goto done;
  }
  unsigned nodes=0;
  ok=ncd_walk(c,xmlDocGetRootElement(doc),NULL,0,&nodes);
  if(ok && (!c->chip || !isfinite(c->clock_frequency) || c->clock_frequency<=0)) {
    calcdef_error(c,"NCD requires a chip and a positive instruction clock");ok=false;
  }
  if (ok) {
    const char *glyph = c->arch==ARCH_CLASSIC?"anode_driver":
      c->arch==ARCH_WOODSTOCK?(c->platform==PLATFORM_SPICE?"act":"rom_0_anode_driver"):NULL;
    if (glyph && !calcdef_get_char_gen(c,(char *)glyph)) {
      calcdef_error(c,"required display character generator '%s' is missing",glyph);ok=false;
    }
    for (calcdef_chip_t *chip=c->chip;ok && chip;chip=chip->next) {
      const char *required=chip->type==CHIP_COCONUT_LCD && chip->index==0?"coconut_lcd_0":
                           chip->type==CHIP_WOODSTOCK_PICK?"pick":NULL;
      if(required && !calcdef_get_char_gen(c,(char *)required)) {
        calcdef_error(c,"required peripheral character generator '%s' is missing",required);ok=false;
      }
    }
  }
 done:
  if(!ok && !c->failed)calcdef_error(c,"invalid XML or unreadable/oversized NCD (8 MiB limit): %s",path);
  xmlFreeDoc(doc);free(text);fclose(file);sax_handler.characters=NULL;
  return ok;
}
#endif

calcdef_t *calcdef_load (sim_t *sim, char *ncd_fn)
{
  calcdef_t *calcdef;

  calcdef = alloc (sizeof (calcdef_t));

  calcdef->sim = sim;
  calcdef_error_text[0] = 0;
#ifdef NP_NATIVE
  if (!ncd_load_native(calcdef,ncd_fn)) { calcdef_free(calcdef); return NULL; }
#else
  if(xmlSAXUserParseFile (& sax_handler, calcdef, ncd_fn)!=0) {
    calcdef_free(calcdef);
    return NULL;
  }

#endif
  return calcdef;
}


const char *calcdef_get_ncd_copyright (calcdef_t *calcdef)
{
  return calcdef->ncd_copyright;
}

const char *calcdef_get_ncd_license (calcdef_t *calcdef)
{
  return calcdef->ncd_license;
}

const char *calcdef_get_model_name (calcdef_t *calcdef)
{
  return calcdef->model_name;
}

int calcdef_get_platform (calcdef_t *calcdef)
{
  return calcdef->platform;
}

int calcdef_get_arch (calcdef_t *calcdef)
{
  return calcdef->arch;
}

int calcdef_get_arch_variant (calcdef_t *calcdef)
{
  return calcdef->arch_variant;
}

unsigned calcdef_data_limit (calcdef_t *calcdef)
{
  unsigned limit = 0;
  for (calcdef_chip_t *chip = calcdef->chip; chip; chip = chip->next)
    for (calcdef_mem_t *m = chip->mem; m; m = m->next)
      if (!strcmp (m->addr_space, "data") && m->base_addr + m->size > limit)
        limit = m->base_addr + m->size;
  return limit;
}

int calcdef_get_ram_size (calcdef_t *calcdef)
{
  return calcdef->ram_size;
}

double calcdef_get_clock_frequency (calcdef_t *calcdef)  // in Hz
{
  return calcdef->clock_frequency;
}


static struct calcdef_chip_t *find_chip_by_id (calcdef_t *calcdef,
					       char *chip_id)
{
  calcdef_chip_t *chip;

  for (chip = calcdef->chip; chip; chip = chip->next)
    {
      if (chip->id && strcmp (chip->id, chip_id) == 0)
      {
	return chip;
      }
    }
  return NULL;
}


const segment_bitmap_t *calcdef_get_char_gen (calcdef_t *calcdef,
					      char *chip_id)
{
  calcdef_chip_t *chip;

  chip = find_chip_by_id (calcdef, chip_id);
  if ((! chip) || (! chip->char_gen))
    return NULL;
  return chip->char_gen->char_gen;
}

static bool calcdef_init_rom (calcdef_t *calcdef,
			      calcdef_mem_t *mem,
			      int bank_group)
{
  bank_t bank;
  addr_t offset;

  for (bank = 0; bank < MAX_MAX_BANK; bank++)
    {
      if (! (((bank_mask_t)1 << bank) & mem->bank_mask))
	continue;
      for (offset = 0; offset < mem->size; offset++)
	{
	  addr_t addr = mem->base_addr + offset;
	  if (! sim_write_rom (calcdef->sim,
			       bank,
			       addr,
			       & mem->data [offset]))
	    {
	      calcdef_error(calcdef, "cannot initialize ROM bank %d address %05o\n", bank, addr);
              return false;
	    }
	  if (bank_group && (addr & 0xfff) == 0)  // $$$ ugly, should get page size form proc
	    {
	      if (! sim_set_bank_group (calcdef->sim,
					bank_group,
					addr))
		{
		  calcdef_error(calcdef, "cannot set ROM bank group at %04x\n", addr);
                  return false;
		}
	    }
	}
    }
  return true;
}

static bool calcdef_init_ram (calcdef_t *calcdef, calcdef_mem_t *mem)
{
  if (! sim_create_ram (calcdef->sim, mem->base_addr, mem->size))
    { calcdef_error(calcdef, "cannot create RAM at %05o\n", mem->base_addr); return false; }
  return true;
}


static bool is_banked_rom_chip (calcdef_chip_t *chip)
{
  calcdef_mem_t *mem;
  bank_mask_t bank_mask = 0;

  for (mem = chip->mem; mem; mem = mem->next)
    {
      if (strcmp (mem->addr_space, "inst") != 0)
	continue;  // not ROM
      if (! bank_mask)
	bank_mask = mem->bank_mask;  // first ROM we've seen
      else if (bank_mask != mem->bank_mask)
	return true;  // ROM memory regions in the same ROM have different
                      // bank masks
    }
  return false;
}


bool calcdef_init_chips (calcdef_t *calcdef)
{
  calcdef_chip_t *chip;
  calcdef_mem_t *mem;
  chip_type_info_t *chip_type_info;

  for (chip = calcdef->chip; chip; chip = chip->next)
    {
      int bank_group = 0;
      if (is_banked_rom_chip (chip))
	{
	  bank_group = sim_create_bank_group (calcdef->sim);
#ifdef BANK_GROUP_DEBUG
	  printf ("created bank group %d\n", bank_group);
#endif
	}
      for (mem = chip->mem; mem; mem = mem->next)
	{
	  if (strcmp (mem->addr_space, "inst") == 0)
	    { if (!calcdef_init_rom(calcdef, mem, bank_group)) return false; }
	  else if (strcmp (mem->addr_space, "data") == 0)
	    { if (!calcdef_init_ram(calcdef, mem)) return false; }
	  else
	    warning ("unknown address space '%s'\n", mem->addr_space);
	}
      chip_type_info = get_chip_type_info (chip->type);
      if (chip_type_info->chip_gui_install_fn)
	chip->chip = chip_type_info->chip_gui_install_fn (calcdef->sim,
							  NULL,  // module
							  chip->type,
							  chip->index,
							  chip->flags);
      else if (chip_type_info->chip_install_fn)
	chip->chip = sim_add_chip (calcdef->sim,
				   NULL,  // module
				   chip->type,
				   chip->index,
				   chip->flags,
				   NULL, // callback_fn
				   NULL); // ref
    }
  return true;
}


static calcdef_switch_t *calcdef_get_switch (calcdef_t *calcdef,
					     int sw)
{
  calcdef_switch_t *sw_p;
  for (sw_p = calcdef->sw; sw_p; sw_p = sw_p->next)
    if (sw_p->number == sw)
      return sw_p;
  return NULL;
}

static calcdef_switch_position_t *calcdef_get_switch_position (calcdef_t *calcdef,
							       int sw,
							       int pos)
{
  calcdef_switch_t *sw_p;
  calcdef_switch_position_t *pos_p;

  sw_p = calcdef_get_switch (calcdef, sw);
  if (! sw_p)
    return NULL;
  for (pos_p = sw_p->position; pos_p; pos_p = pos_p->next)
    if (pos_p->position == pos)
      return pos_p;
  return NULL;
}


bool calcdef_get_key (calcdef_t *calcdef,
		      int user_keycode,
		      hw_keycode_t *hw_keycode,
		      //int *scan_line,
		      struct chip_t **chip,
		      int *ret_line,
		      struct chip_t **extra_chip,
		      int *extra_ret_line)
{
  calcdef_key_t *key;

  if ((user_keycode < -MAX_KEYCODE) || (user_keycode > MAX_KEYCODE))
    return false;

  if (!calcdef->keyboard_map) return false;
  key = calcdef->keyboard_map [user_keycode];
  if (! key)
    return false;

  //*scan_line = key->scan_line;

  *hw_keycode = key->hw_keycode;

  if (key->ret_line && (! key->chip))
  {
    calcdef_chip_t *calcdef_chip = find_chip_by_id(calcdef, key->ret_line->chip_id);
    key->chip = calcdef_chip ? calcdef_chip->chip : NULL;
  }

  if (key->extra_ret_line && (! key->extra_chip))
  {
    calcdef_chip_t *calcdef_chip = find_chip_by_id(calcdef, key->extra_ret_line->chip_id);
    key->extra_chip = calcdef_chip ? calcdef_chip->chip : NULL;
  }

  if (key->ret_line)
  {
    *chip = key->chip;
    *ret_line = key->ret_line->number;
  }

  if (key->extra_ret_line)
  {
    *extra_chip = key->extra_chip;
    *extra_ret_line = key->extra_ret_line->number;
  }
  return true;
}


bool calcdef_get_switch_position_flag  (calcdef_t *calcdef,
					int sw,
					int pos,
					int index,
					struct chip_t **chip,
					int *flag,
					int *value)
{
  calcdef_switch_position_t *pos_p;
  calcdef_flag_t *flag_p;

  pos_p = calcdef_get_switch_position (calcdef, sw, pos);
  if (! pos_p)
    return false;
  for (flag_p = pos_p->flag; flag_p; flag_p = flag_p->next)
    {
      if (index-- == 0)
	{
	  if (flag_p->chip_id)
	    {
	      calcdef_chip_t *calcdef_chip;
	      calcdef_chip = find_chip_by_id (calcdef, flag_p->chip_id);
	      if (calcdef_chip)
		*chip = calcdef_chip->chip;
	      else
		*chip = NULL;
	    }
	  else
	    *chip = NULL;
	  *flag = flag_p->number;
	  *value = flag_p->value;
	  return true;
	}
    }
  return false;
}

bool calcdef_get_key_scanner_as_flags(calcdef_t *calcdef)
{
  return calcdef->key_scanner_as_flags;
}

bool calcdef_get_lcd_segment(calcdef_t *calcdef,
			     int digit,
			     int segment,
			     uint16_t *reg,
			     uint8_t *bit)
{
  if (! calcdef->lcd_map)
    return false;
  if ((digit < 0) ||
      (digit >= calcdef->lcd_map->digits) ||
      (segment < 0) ||
      (segment >= calcdef->lcd_map->segments))
    return false;

  int16_t value = calcdef->lcd_map->bit[digit * calcdef->lcd_map->segments + segment];
  if (value < 0)
    return false;

  *reg = value >> 8;
  *bit = value & 0xff;
  return true;
}


void calcdef_free(calcdef_t *c)
{
  if (!c) return;
  free(c->ncd_copyright); free(c->ncd_license); free(c->model_name);
  if (c->keyboard_map) {
    for (int i=-MAX_KEYCODE; i<=MAX_KEYCODE; i++) free(c->keyboard_map[i]);
    free(c->keyboard_map-MAX_KEYCODE);
  }
  while (c->chip) {
    calcdef_chip_t *chip=c->chip; c->chip=chip->next;
    while (chip->mem) { calcdef_mem_t *m=chip->mem; chip->mem=m->next; free(m->addr_space); free(m->data); free(m); }
    if(chip->char_gen) {free(chip->char_gen->char_gen);free(chip->char_gen);}
    free(chip->id);free(chip);
  }
  while(c->sw) {
    calcdef_switch_t *sw=c->sw;c->sw=sw->next;
    while(sw->position) {
      calcdef_switch_position_t *p=sw->position;sw->position=p->next;
      while(p->flag) {calcdef_flag_t *f=p->flag;p->flag=f->next;free(f->chip_id);free(f);}
      free(p);
    }
    free(sw);
  }
  free(c->lcd_map);free(c);
}
