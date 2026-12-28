/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "state_io.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "State test line %d: %s\n", __LINE__, #x);               \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
/* src/coconut_lcd.h, whose headers cannot be included twice. */
int coconut_lcd_code(struct sim_t *sim, int position);
static const char *state_model;
#ifdef NP_STATE_GZIP_TEST
#include "lodepng.h"
/* The file as the original Nonpareil's writer compressed it: one gzip member.
   damage 1 breaks the checksum, 2 the length, 3 cuts the file short. */
static bool write_gzip(const char *from, const char *to, int damage) {
  static unsigned char text[1 << 22];
  FILE *f = fopen(from, "rb");
  if (!f) return false;
  size_t size = fread(text, 1, sizeof text, f), packed = 0;
  fclose(f);
  unsigned char *deflated = NULL;
  if (!size || size == sizeof text ||
      lodepng_deflate(&deflated, &packed, text, size, &lodepng_default_compress_settings))
    return false;
  unsigned crc = lodepng_crc32(text, size) ^ (damage == 1), length = (unsigned)size + (damage == 2);
  /* a header with the optional file name, as gzip itself writes */
  static const unsigned char header[] = {0x1f, 0x8b, 8, 8, 0, 0, 0, 0, 2, 3, 's', 0};
  unsigned char tail[8];
  for (int i = 0; i < 4; i++) {
    tail[i] = (unsigned char)(crc >> 8 * i);
    tail[4 + i] = (unsigned char)(length >> 8 * i);
  }
  f = fopen(to, "wb");
  bool ok = f && fwrite(header, 1, sizeof header, f) == sizeof header &&
            fwrite(deflated, 1, damage == 3 ? packed / 2 : packed, f) > 0 &&
            fwrite(tail, 1, 8, f) == 8;
  if (f && fclose(f)) ok = false;
  free(deflated);
  return ok;
}
#endif
static void write_bad(const char *s) {
  FILE *f = fopen("bad-state.nst", "wb");
  if (f) {
    /* Keep malformed structures under the active model identity, so the
       test reaches their validation rather than failing only NCD matching. */
    const char *match;
    while ((match=strstr(s,"41cv.ncd"))) {
      fwrite(s,1,(size_t)(match-s),f);fprintf(f,"%s.ncd",state_model);
      s=match+strlen("41cv.ncd");
    }
    fputs(s, f);
    fclose(f);
  }
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  state_model=a->kml->model;
  sim_advance(a->sim, 100000);
  addr_t address = !strcmp(a->kml->model,"10") ? 0 : 3;
  uint64_t value = 0x1234567890abcd, actual = 0;
  CHECK(sim_write_ram(a->sim, address, &value));
  CHECK(!np_state_save(a, ""));
#ifdef _WIN32
  CHECK(!mkdir("state-target-dir"));
#else
  CHECK(!mkdir("state-target-dir", 0700));
#endif
  FILE *marker = fopen("state-target-dir/marker", "wb");
  CHECK(marker);
  fputs("preserved", marker);
  fclose(marker);
  CHECK(!np_state_save(a, "state-target-dir"));
  CHECK(!np_state_save(a, "state-target-dir/missing/state.nst"));
  marker = fopen("state-target-dir/marker", "rb");
  CHECK(marker);
  char preserved[10] = {0};
  CHECK(fread(preserved, 1, 9, marker) == 9);
  fclose(marker);
  CHECK(!strcmp(preserved, "preserved"));
  remove("state-target-dir/marker");
  CHECK(!rmdir("state-target-dir"));
  CHECK(np_state_save(a, "checked-state.nst"));
  uint64_t changed = 5;
  CHECK(sim_write_ram(a->sim, address, &changed));
  CHECK(np_state_save(a, "checked-state.nst"));
  CHECK(np_state_restore(a, "checked-state.nst"));
  CHECK(sim_read_ram(a->sim, address, &actual));
  CHECK(actual == changed);
  CHECK(sim_write_ram(a->sim, address, &value));
  CHECK(np_state_save(a, "checked-state.nst"));
  /* Keep compatibility with the upstream reader, independently of our reader.
   */
  CHECK(sim_write_ram(a->sim, address, &changed));
  state_read_xml(a->sim, "checked-state.nst");
  CHECK(sim_read_ram(a->sim, address, &actual));
  CHECK(actual == value);

  xmlDoc *doc = xmlReadFile("checked-state.nst", NULL, XML_PARSE_NONET);
  CHECK(doc);
  xmlNode *root = xmlDocGetRootElement(doc);
  char relocated[128];snprintf(relocated,sizeof relocated,"C:\\old-install\\%s.ncd",a->kml->model);
  xmlSetProp(root, BAD_CAST "ncd", BAD_CAST relocated);
  CHECK(xmlSaveFile("relocated-state.nst", doc) > 0);
  CHECK(np_state_restore(a, "relocated-state.nst"));
  CHECK(sim_read_ram(a->sim, address, &actual));
  CHECK(value == actual);
  /* The HP-41 display's third register has one bit per character; more bits
     in a damaged state must not index past the character set. */
  chip_t *lcd = sim_find_chip(a->sim, "Coconut LCD", 0);
  if (lcd) {
    int third = sim_find_register(a->sim, lcd, "c");
    uint64_t blank, digits = UINT64_C(0xffffffffffff);
    CHECK(sim_read_register(a->sim, lcd, third, 0, &blank));
    CHECK(sim_write_register(a->sim, lcd, third, 0, &digits));
    CHECK(coconut_lcd_code(a->sim, 0) < 128);
    CHECK(np_state_save(a, "display-state.nst"));
    CHECK(np_state_restore(a, "display-state.nst"));
    CHECK(coconut_lcd_code(a->sim, 0) < 128);
    lcd = sim_find_chip(a->sim, "Coconut LCD", 0);
    CHECK(sim_write_register(a->sim, lcd, third, 0, &blank));
  }
  sim_t *unchanged = a->sim;
#ifdef NP_STATE_GZIP_TEST
  /* A state written by the original Nonpareil is gzip-compressed. */
  state_write_xml(a->sim, "upstream-state.nst");
  CHECK(write_gzip("upstream-state.nst", "upstream-state.nst.gz", 0));
  CHECK(sim_write_ram(a->sim, address, &changed));
  CHECK(np_state_restore(a, "upstream-state.nst.gz"));
  CHECK(sim_read_ram(a->sim, address, &actual));
  CHECK(actual == value);
  unchanged = a->sim;
  for (int damage = 1; damage <= 3; damage++) {
    CHECK(write_gzip("upstream-state.nst", "upstream-state.nst.gz", damage));
    CHECK(!np_state_restore(a, "upstream-state.nst.gz"));
    CHECK(a->sim == unchanged);
  }
  remove("upstream-state.nst");
  remove("upstream-state.nst.gz");
#endif
  const char *bad[] = {
      "<state",
      "<state version='1.0' ncd='41cv.ncd'/>",
      "<state version='1.0' ncd='different.ncd'/>",
      "<!DOCTYPE state [<!ENTITY test SYSTEM 'file:///nonexistent'>]><state "
      "version='1.0' ncd='41cv.ncd'>&test;</state>",
      "<state version='1.0' ncd='41cv.ncd'><chip/></state>",
      "<state version='1.0' ncd='41cv.ncd'><module "
      "path='missing.mod'/></state>",
      "<state version='1.0' ncd='41cv.ncd'><memory as='ram'><loc addr='3' "
      "data='5'/><loc addr='ffffffffffffffff' data='1'/></memory></state>",
      "<state version='1.0' ncd='41cv.ncd'><memory as='ram'><loc addr='3' "
      "data='not-hex'/></memory></state>",
      "<state version='1.0' ncd='41cv.ncd'><memory as='ram'><loc "
      "addr='3'/></memory></state>"};
  for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
    write_bad(bad[i]);
    CHECK(!np_state_restore(a, "bad-state.nst"));
    CHECK(a->sim == unchanged);
    CHECK(sim_read_ram(a->sim, address, &actual));
    CHECK(actual == value);
    CHECK(sim_running(a->sim));
  }
  xmlNode *reg = NULL;
  for (xmlNode *n = root->children; n && !reg; n = n->next)
    if (n->type == XML_ELEMENT_NODE && !xmlStrcmp(n->name, BAD_CAST "chip"))
      for (xmlNode *r = n->children; r && !reg; r = r->next)
        if (r->type == XML_ELEMENT_NODE &&
            !xmlStrcmp(r->name, BAD_CAST "registers"))
          for (xmlNode *v = r->children; v; v = v->next)
            if (v->type == XML_ELEMENT_NODE) {
              reg = v;
              break;
            }
  CHECK(reg);
  xmlSetProp(reg, BAD_CAST "index", BAD_CAST "ffffffffffffffff");
  CHECK(xmlSaveFile("bad-state.nst", doc) > 0);
  CHECK(!np_state_restore(a, "bad-state.nst"));
  CHECK(a->sim == unchanged);
  xmlUnsetProp(reg, BAD_CAST "index");
  xmlSetProp(reg, BAD_CAST "data", BAD_CAST "ffffffffffffffff");
  CHECK(xmlSaveFile("bad-state.nst", doc) > 0);
  CHECK(!np_state_restore(a, "bad-state.nst"));
  CHECK(a->sim == unchanged);
  CHECK(sim_read_ram(a->sim, address, &actual));
  CHECK(actual == value);
  xmlFreeDoc(doc);
  sim_stop(a->sim);
  CHECK(np_state_restore(a, "checked-state.nst"));
  CHECK(!sim_running(a->sim));
  remove("checked-state.nst");
  remove("bad-state.nst");
  remove("relocated-state.nst");
  np_close(a);
  return 0;
}
