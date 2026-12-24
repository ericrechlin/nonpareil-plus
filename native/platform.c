/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "core.h"
/* Native platform services. */
#include "scancode.h"
#include "sound.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
int get_scancode_from_name(char *s) {
  if (strlen(s) == 1)
    return (unsigned char)*s;
  const struct {
    const char *name;
    int code;
  } keys[] = {{"Tab", 9}, {"Delete", 127}, {"Page_Down", 0x1100},
              {"equal",'='}, {"question",'?'}, {"comma",','}, {"asciicircum",'^'},
              {"at",'@'}, {"backslash",92}, {"bracketleft",'['}, {"bracketright",']'},
              {"exclam",'!'}, {"percent",'%'}, {"quoteleft",96}, {"semicolon",';'},
              {"apostrophe",'\''}, {"quotedbl",'"'}, {"less",'<'}, {"greater",'>'},
              {"period", '.'},      {"plus", '+'},         {"minus", '-'},
              {"asterisk", '*'},    {"slash", '/'},        {"BackSpace", 8},
              {"Return", 13},       {"Escape", 27},        {"space", 32},
              {"KP_Decimal", '.'},  {"KP_Separator", '.'}, {"KP_Add", '+'},
              {"KP_Subtract", '-'}, {"KP_Multiply", '*'},  {"KP_Divide", '/'},
              {"KP_Enter", 13}};
  if(s[0]=='F' && atoi(s+1)>=1 && atoi(s+1)<=12)return 0x1000+atoi(s+1);
  if (!strncmp(s, "KP_", 3) && strlen(s) == 4 && s[3] >= '0' && s[3] <= '9')
    return s[3];
  for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
    if (!strcmp(s, keys[i].name))
      return keys[i].code;
  return 0;
}
void usage(FILE *f) {
  fputs("Nonpareil+: open a prepared calculator KML file.\n", f);
}
chip_t *gui_printer_install(sim_t *s, plugin_module_t *m, chip_type_t t,
                            int32_t i, int32_t f) {
  return sim_add_chip(s, m, t, i, f, NULL, NULL);
}
chip_t *gui_card_reader_install(sim_t *s, plugin_module_t *m, chip_type_t t, int32_t i, int32_t f) {
  return sim_add_chip(s, m, t, i, f, NULL, NULL);
}
