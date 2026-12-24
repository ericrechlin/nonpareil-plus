/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "card_presentation.h"
#include "lodepng.h"
#include "platform.h"
#include "power_switch.h"
#include "segment_coverage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *model;
#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "%s:%d: %s\n", model, __LINE__, #condition); exit(1); \
} } while (0)

static int received;
static unsigned events;
static bool down;
static sim_t *receiver;

void __real_sim_key(sim_t *sim, int keycode, bool state);
void __wrap_sim_key(sim_t *sim, int keycode, bool state) {
  receiver = sim;
  received = keycode;
  down = state;
  events++;
  __real_sim_key(sim, keycode, state);
}

static const kml_button_t *key_at_code(const np_app *app, int code) {
  for (int i=0; i<app->kml->button_count; i++)
    if (app->kml->button[i]->user_keycode == code)
      return app->kml->button[i];
  return NULL;
}

static bool inside(const np_app *app, kml_offset_t o, kml_size_t s) {
  return o.x >= 0 && o.y >= 0 && s.width > 0 && s.height > 0 &&
    o.x <= app->width-s.width && o.y <= app->height-s.height;
}

static np_card_rect button_rect(const kml_button_t *key) {
  return (np_card_rect){key->offset.x,key->offset.y,key->size.width,key->size.height};
}

static void check_detent(np_app *app, int number, int expected) {
  uint8_t actual;
  CHECK(sim_get_switch(app->sim, number, &actual) && actual == expected);
  int off, on;
  if (np_power_switch(app->sim, number, &off, &on)) {
    CHECK(off == 0 && on > off);
    CHECK(np_power_is_off(app->sim) == (expected == off));
  }

  const kml_switch_t *sw = app->kml->kswitch[number];
  size_t width = sw->size.width;
  int height = sw->size.height;
  CHECK(app->switch_width[number][actual] == (int)width);
  CHECK(app->switch_height[number][actual] == height);
  const uint32_t *sprite = app->switch_images[number][actual];
  CHECK(sprite);
  app->dirty = true;
  CHECK(np_render(app));
  for (int y = 0; y < height; ++y) {
    size_t pixel = (size_t)(sw->offset.y + y)*app->width + sw->offset.x;
    CHECK(memcmp(app->pixels + pixel, sprite + y*width, width*sizeof *sprite) == 0);
  }
}

static void test_switch(np_app *app, int number, const kml_switch_t *sw) {
  uint8_t saved;
  CHECK(sim_get_switch(app->sim, number, &saved));
  int count = 0;
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; ++p)
    count += sw->position[p] != NULL;
  int left = sw->offset.x, width = sw->size.width;
  int right = left+width-1, y = sw->offset.y+sw->size.height/2;
  int off, on;
  bool power = np_power_switch(app->sim, number, &off, &on);
  if (power) {
    sim_set_switch(app->sim, number, on);
    np_pointer(app, right-width/5, y, true);
    np_pointer_move(app, 0, left, y);
    np_pointer(app, left, y, false);
    check_detent(app, number, 0);

    np_pointer(app, left+width/5, y, true);
    if (count == 3) {
      np_pointer_move(app, 0, left+width/2, y);
      check_detent(app, number, 1);
    }
    np_pointer_move(app, 0, right, y);
    np_pointer(app, right, y, false);
    check_detent(app, number, count-1);
  } else {
    sim_set_switch(app->sim, number, count-1);
    for (int p = 0; p < count; ++p) {
      np_pointer(app, left+width/2, y, true);
      np_pointer(app, left+width/2, y, false);
      check_detent(app, number, p);
    }
  }
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; ++p) {
    if (!sw->position[p]) continue;
    CHECK(sw->has_label[p]);
    kml_offset_t o = sw->label_offset[p];
    kml_size_t s = sw->label_size[p];
    CHECK(inside(app, o, s));
    np_card_rect label = {o.x,o.y,s.width,s.height};
    for (int i = 0; i < app->kml->button_count; ++i)
      CHECK(!np_card_rect_overlap(label, button_rect(app->kml->button[i])));
    int x = o.x+s.width/2, y = o.y+s.height/2;
    CHECK(np_control_at(app, x, y) && !np_point_on_key(app, x, y));
    int start = (p+1)%count;
    sim_set_switch(app->sim, number, start);
    for (int press = 0; press < 2; ++press) {
      np_pointer(app, x, y, true);
      np_pointer(app, x, y, false);
      check_detent(app, number, power && p == off ? start : p);
    }
  }
  sim_set_switch(app->sim, number, saved);
  printf("HP-%s switch %d: %d rendered firmware detents and legend centers\n", model, number, count);
}

static void test_alpha(np_app *app) {
  CHECK(app->kml->segment_alpha);
  size_t area = (size_t)app->kml->digit_size.width * app->kml->digit_size.height;
  uint8_t *mask = malloc(area);
  CHECK(mask);
  for (int bit = 0; bit < KML_MAX_SEGMENT; ++bit) {
    if (!app->kml->segment[bit]) continue;
    np_segment_coverage_mask(app->segment_coverage, 1u << bit, mask);
    bool partial = false, solid = false;
    for (size_t i = 0; i < area; ++i) {
      partial |= mask[i] > 0 && mask[i] < 255;
      solid |= mask[i] >= 128;
    }
    CHECK(partial && solid);
  }
  free(mask);

  size_t count = (size_t)app->width * app->height;
  size_t i = 0;
  while (i < count && app->base[i] >> 24) ++i;
  if (i == count) return;
  np_set_bitmap_ground(app, false);
  CHECK(np_render(app) && app->pixels[i] == 0xffffffffu);
  np_set_bitmap_ground(app, true);
  CHECK(np_render(app) && app->pixels[i] == 0xff000000u);
  CHECK(!np_render(app));
  app->bitmap_ground = 0;
  app->dirty = true;
}

static void test_controls(np_app *app, const np_app *reference) {
  kml_t *skin = app->kml;
  CHECK(skin->button_count == reference->kml->button_count);
  CHECK(skin->display_transparent && inside(app, skin->display_offset, skin->display_size));
  CHECK(app->width <= 2048 && app->height <= 2048);
  if (skin->has_paper)
    CHECK(inside(app, skin->paper_offset, skin->paper_size));
  if (skin->has_paper_button) {
    int x = skin->paper_button_offset.x + skin->paper_button_size.width/2;
    int y = skin->paper_button_offset.y + skin->paper_button_size.height/2;
    CHECK(np_paper_button_at(app, x, y));
    unsigned lines = app->paper_lines;
    np_pointer(app, x, y, true);
    for (int i = 0; i < 10; ++i) np_tick(app, 0.05);
    np_pointer(app, x, y, false);
    CHECK(app->paper_lines > lines);
  }


  for (int i=0; i < KML_MAX_SWITCH; i++) {
    const kml_switch_t *sw=skin->kswitch[i];
    const kml_switch_t *expected=reference->kml->kswitch[i];
    CHECK(!!sw == !!expected);
    if (!sw) continue;
    CHECK(inside(app, sw->offset, sw->size));
    for (int p=0; p<KML_MAX_SWITCH_POSITION; p++)
      CHECK(!!sw->position[p] == !!expected->position[p]);
    test_switch(app, i, sw);
  }
  if (skin->has_card) {
    np_card_rect keys[5];
    for (int i=0; i<5; i++) {
      const kml_button_t *key=key_at_code(app, 11+i);
      CHECK(key);
      keys[i]=button_rect(key);
    }
    np_card_geometry card;
    CHECK(np_card_geometry_make_skin(app, keys, &card));
    CHECK(card.band.x == skin->card_offset.x && card.band.y == skin->card_offset.y &&
          card.band.w == skin->card_size.width && card.band.h == skin->card_size.height);
    for (int i=0; i<skin->button_count; i++)
      CHECK(!np_card_rect_overlap(card.band, button_rect(skin->button[i])));
    if (!strcmp(model, "65")) {
      CHECK(skin->card_scale == 99);
      CHECK(card.band.x == 98 && card.band.y == 327 &&
            card.band.x+card.band.w == 788 && card.band.h == 115);
      for (int i = 0; i < 5; ++i)
        CHECK(2*card.label[i].x+card.label[i].w == 2*keys[i].x+keys[i].w);
    }
    if (!strcmp(model, "65") || !strcmp(model, "67")) {
      CHECK(card.insets[0] != card.insets[3] && card.insets[1] != card.insets[2]);
    }
    if (!strcmp(model, "97"))
      CHECK(!(card.insets[0] || card.insets[1] || card.insets[2] || card.insets[3]));

  }

  sim_stop(app->sim);
  for (int i=0; i<skin->button_count; i++) {
    const kml_button_t *key=skin->button[i];
    int code=key->user_keycode;
    CHECK(key_at_code(reference, code));
    CHECK(inside(app, key->offset, key->size));
    for (int j=0; j<i; j++)
      CHECK(!np_card_rect_overlap(button_rect(key), button_rect(skin->button[j])));
    hw_keycode_t hardware;
    chip_t *chip, *extra;
    int line, extra_line;
    CHECK(calcdef_get_key(sim_get_calcdef(app->sim), code, &hardware, &chip, &line, &extra, &extra_line));
    int x=key->offset.x+key->size.width/2, y=key->offset.y+key->size.height/2;
    if (app->printer_chip && sim_get_chip_info(app->sim, app->printer_chip)->type==CHIP_WOODSTOCK_PICK)
      sim_event(app->sim, app->printer_chip, event_reset, 0, 0, NULL);
    events=0;
    np_pointer(app, x, y, true);
    CHECK(events == 1 && received == code && down && receiver == app->sim);
    np_pointer(app, x, y, false);
    CHECK(events == 2 && received == code && !down && receiver == app->sim);
  }
}

static void boot(np_app *app) {
  for (int i=0; i<30; i++) np_tick(app, 0.05);
  int code=NP_NO_KEY;
  const char *initial=np_display_text(app);
  if (!initial[strspn(initial, " ")]) {
    if (!strncmp(model, "41", 2)) code=1;
    else if (!strcmp(model, "01")) code=62;
    else if (calcdef_get_platform(sim_get_calcdef(app->sim)) == PLATFORM_VOYAGER) code=41;
  }
  if (code != NP_NO_KEY) {
    sim_key(app->sim, code, true);
    np_tick(app, 0.08);
    sim_key(app->sim, code, false);
    np_tick(app, 0.08);
  }
  np_key(app, '7', true);
  np_tick(app, 0.08);
  np_key(app, '7', false);
  for (int i=0; i<6; i++) np_tick(app, 0.05);
  CHECK(sim_get_cycle_count(app->sim) > 0);
}

static void save_pixels(const np_app *app, const char *path, int x, int y, int w, int h) {
  unsigned char *rgba = malloc((size_t)w*h*4);
  CHECK(rgba);
  unsigned char *pixel = rgba;
  for (int row=y; row<y+h; row++)
    for (int col=x; col<x+w; col++) {
      uint32_t color = app->pixels[(size_t)row*app->width+col];
      *pixel++ = color>>16;
      *pixel++ = color>>8;
      *pixel++ = color;
      *pixel++ = color>>24;
    }
  CHECK(lodepng_encode32_file(path, rgba, w, h) == 0);
  free(rgba);
}

static void screenshot(np_app *app, const char *path) {
  kml_offset_t offset=app->kml->display_offset;
  kml_size_t size=app->kml->display_size;
  CHECK(inside(app, offset, size));
  app->dirty=true;
  CHECK(np_render(app));
  if (app->kml->display_transparent) {
    bool has_ink=false;
    for (int y=offset.y; y<offset.y+size.height && !has_ink; y++) {
      size_t start=(size_t)y*app->width+offset.x;
      has_ink=memcmp(app->pixels+start, app->base+start, (size_t)size.width*sizeof *app->pixels) != 0;
    }
    CHECK(has_ink);
  }
  save_pixels(app, path, 0, 0, app->width, app->height);

  /* Keep the same case, backlight and controls for the unlit comparison. */
  segment_bitmap_t display[sizeof app->display / sizeof app->display[0]];
  memcpy(display, app->display, sizeof display);
  memset(app->display, 0, sizeof display);
  app->dirty=true;
  CHECK(np_render(app));
  char *sidecar=malloc(strlen(path)+32);
  CHECK(sidecar);
  sprintf(sidecar, "%s.blank.png", path);
  save_pixels(app, sidecar, offset.x, offset.y, size.width, size.height);
  sprintf(sidecar, "%s.display", path);
  FILE *meta=fopen(sidecar, "w");
  CHECK(meta);
  CHECK(fprintf(meta, "%d %d\n", offset.x, offset.y) > 0);
  CHECK(fclose(meta) == 0);
  free(sidecar);
  memcpy(app->display, display, sizeof display);
  app->dirty=true;
}

static void display_value(np_app *app, char *value, size_t size) {
  const char *text=np_display_text(app);
  text+=strspn(text, " ");
  size_t end=strlen(text);
  while (end && text[end-1] == ' ') end--;
  snprintf(value, size, "%.*s", (int)end, text);
}

int main(int argc, char **argv) {
  if (argc != 6) {
    fprintf(stderr, "Usage: %s PHOTO_KML ADAPTIVE_KML CLASSIC_KML PHOTO_PNG CLASSIC_PNG\n", argv[0]);
    return 2;
  }
  model=argv[1];
  np_skin_info info;
  char error[256];
  if (!np_skin_preflight(argv[1], &info, error, sizeof error)) {
    fprintf(stderr, "%s: %s\n", model, error);
    return 1;
  }
  np_app *photo=np_open(argv[1]);
  CHECK(photo);
  model=photo->kml->model;
  np_app *reference=np_open(argv[2]), *classic=np_open(argv[3]);
  CHECK(reference && classic);
  unsigned keys=photo->kml->button_count;
  boot(photo);
  char value[64], comparison[64];
  display_value(photo, value, sizeof value);
  CHECK(value[0]);
  screenshot(photo, argv[4]);
  boot(classic);
  display_value(classic, comparison, sizeof comparison);
  if (strcmp(value, comparison)) {
    fprintf(stderr, "%s: Photo shows '%s', comparison shows '%s'\n", model, value, comparison);
    return 1;
  }
  screenshot(classic, argv[5]);
  test_alpha(photo);
  test_controls(photo, reference);
  printf("PASS HP-%s: boot, display \"%s\", %u key centers, %dx%d canvas, %llu preflight bytes\n",
         model, value, keys, info.width, info.height, (unsigned long long)info.decoded_bytes);
  np_close(classic);
  np_close(reference);
  np_close(photo);
  return 0;
}
