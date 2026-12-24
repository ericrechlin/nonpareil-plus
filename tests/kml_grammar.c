/* SPDX-License-Identifier: GPL-2.0-or-later */
/* 0.16: the shared KML parser accepts the Nonpareil 0.78/0.79
 * grammar (global hardware/rom/listing, character tables, segment
 * scaled|line|rect in the display, a button's keycode, a switch position's
 * offset and flag) and refuses malformed forms. The fixtures only exercise
 * the grammar; the release skins themselves are loaded by
 * tools/external_skins.py. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef void GsfInfile;
#include "util.h"
#include "display.h"
#include "kml.h"

static kml_t *parse(const char *text) {
  char path[] = "/tmp/np-kml-grammar-XXXXXX";
  int fd = mkstemp(path);
  assert(fd >= 0);
  FILE *f = fdopen(fd, "w");
  fputs(text, f);
  fclose(f);
  kml_t *k = read_kml_file(path);
  remove(path);
  return k;
}

int main(void) {
  kml_t *k = parse(
    "global\n title \"T\"\n hardware \"Woodstock\"\n model \"21\"\n rom \"21.obj\"\n"
    " # listing is accepted and dropped\n listing \"21.lst\"\n image \"21.png\"\n end\n"
    "background offset 0 0 size 100 200 end\n"
    "display\n offset 4 5\n size 50 20\n"
    " digits 12 size 15 12 offset 7 15 end\n"
    " character default segment end\n"
    " character 0x01 segment 'b' 'c' end\n"
    " character '-' segment 'g' end\n"
    " segment 'a' line offset 0 0 size 6 1 end\n"
    " segment 'g' line offset 0 5 size 6 1 end\n"
    " segment 'h' rect offset 9 11 size 2 2 end\n"
    "end\n"
    "switch 0 size 15 10 default 1\n"
    " position 0 offset 68 88 end\n position 1 offset 83 88 flag 3 end\nend\n"
    "button 11 type 0 size 30 25 offset 36 126 down 2 8 keycode 0264 end\n");
  assert(k);
  assert(!strcmp(k->hardware, "Woodstock") && !strcmp(k->rom_fn, "21.obj"));
  assert(k->has_background_size && k->background_size.height == 200);
  assert(k->has_character_default && k->character_default == 0);
  assert(k->character_defined[1] && k->character_segments[1] == (1u << 1 | 1u << 2));
  assert(k->character_defined['-'] && k->character_segments['-'] == 1u << 6);
  assert(k->segment['a' - 'a'] && k->segment[0]->kind == KML_SEGMENT_LINE);
  assert(k->segment['h' - 'a']->kind == KML_SEGMENT_RECT && k->segment['h' - 'a']->size.width == 2);
  assert(!k->segment_scaled && np_kml_drawn_segments(k));
  assert(k->kswitch[0]->position[1]->has_flag && k->kswitch[0]->position[1]->flag == 3);
  assert(k->kswitch[0]->position[0]->has_offset && k->kswitch[0]->position[0]->offset.x == 68);
  assert(k->button[0]->has_hw_keycode && k->button[0]->hw_keycode == 0264 && k->button[0]->user_keycode == 11);
  free_kml(k);

  /* scaled segments cut a colour from the skin's own image */
  k = parse("global model \"15c\" image \"15c.png\" end\n"
            "display digits 11 size 27 31 offset 5 4 end\n"
            " segment 'a' scaled offset 560 2 size 157 182 color 255 0 0 end\nend\n");
  assert(k && k->segment_scaled && k->segment_image_fn && !strcmp(k->segment_image_fn, "15c.png"));
  assert(k->segment_image_offset.x == 560 && k->segment_image_size.width == 157);
  assert(k->segment[0]->kind == KML_SEGMENT_COLOR && k->segment[0]->color.r == 255);
  free_kml(k);

  /* malformed forms are still refused */
  assert(!parse("global model \"x\" end\ndisplay segment 'a' line offset 0 0 end end\n"));
  assert(!parse("global model \"x\" end\ndisplay segment 'a' scaled offset 0 0 size 1 1 end end\n"));
  assert(!parse("global model \"x\" end\ndisplay character 300 segment end end\n"));
  assert(!parse("global model \"x\" end\ndisplay character 1 segment 'z' end end\n"));
  assert(!parse("global model \"x\" end\ndisplay segment 'a' rect offset 0 0 size 1 1 end"
                " segment 'a' rect offset 0 0 size 1 1 end end\n"));
  puts("kml-grammar ok");
  return 0;
}
