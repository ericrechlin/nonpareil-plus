/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "platform.h"
#include "segment_coverage.h"
#include "skin_switch.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef NP_COVERAGE_ALLOC_FAILURE
static size_t fail_pixels,fail_groups,failed_allocations;
void *__real_calloc(size_t,size_t);
void *__wrap_calloc(size_t count,size_t size) {
  if(fail_pixels && count==fail_pixels && size==fail_groups){failed_allocations++;return NULL;}
  return __real_calloc(count,size);
}
#endif
static uint32_t color(color_t *c,uint32_t fallback) {
  return c?0xff000000u|(uint32_t)c->r<<16|(uint32_t)c->g<<8|c->b:fallback;
}

static void check_dot_matrix(np_app *a, const char *path) {
  kml_t *k = a->kml;
  size_t count = (size_t)a->width * a->height;
  uint32_t *off = malloc(count * sizeof *off);
  uint32_t *expected = malloc(count * sizeof *expected);
  assert(off && expected);
  memset(a->display, 0, sizeof a->display);
  assert(np_render(a));
  memcpy(off, a->pixels, count * sizeof *off);
  assert(!np_render(a));

  uint32_t bg = color(k->display_color[0], 0xffa5af91);
  uint32_t fg = color(k->display_color[2], 0xff000000);
  const unsigned patterns[] = {0x7f, 0x86, 0x177, 0x1bf};
  for (size_t p = 0; p < sizeof patterns / sizeof *patterns; p++) {
    for (int cell = 1; cell < NP_DM_CELLS; cell++)
      a->display[cell] = p == 0 && cell % 2 ? 0 : patterns[p];
    a->dirty = true;
    assert(np_render(a));
    memcpy(expected, off, count * sizeof *expected);
    np_face_box box = a->dm_matrix;
    np_dm_paint(&a->dm_frame, expected, a->width, a->height, box.x, box.y,
                box.w, box.h, bg, fg);
    assert(memcmp(off, expected, count * sizeof *off));
    assert(!memcmp(expected, a->pixels, count * sizeof *expected));
  }

  memset(a->display, 0, sizeof a->display);
  assert(np_render(a) && !memcmp(off, a->pixels, count * sizeof *off));
  sim_t *sim = a->sim;
  struct np_stack_y *cache = a->stack_y;
  char error[512];
  assert(!np_select_skin(a, "/nonexistent/coverage.kml", error, sizeof error));
  assert(a->sim == sim && a->stack_y == cache && !np_render(a));
  assert(np_select_skin(a, path, error, sizeof error));
  assert(a->sim == sim && a->stack_y && a->stack_y != cache);
  assert(np_render(a) && !memcmp(off, a->pixels, count * sizeof *off));
  free(expected);
  free(off);
}

/* Bounds from the live frame, relative to the displayed aperture. Use
 * substantial coverage so a faint antialiasing pixel does not set a margin. */
static np_face_box lcd_ink(np_app *a, const uint32_t *off, int cell, segment_bitmap_t bits) {
  kml_t *k = a->kml;
  memset(a->display, 0, sizeof a->display);
  a->display[cell] = bits;
  a->dirty = true;
  assert(np_render(a));
  int left = k->display_size.width, top = k->display_size.height, right = 0, bottom = 0;
  for (int y = 0; y < k->display_size.height; y++)
    for (int x = 0; x < k->display_size.width; x++) {
      size_t i = (size_t)(k->display_offset.y + y) * a->width + k->display_offset.x + x;
      unsigned blank = (off[i] >> 16) & 255, ink = (a->pixels[i] >> 16) & 255;
      if (10 * ink <= 7 * blank && ink != blank) {
        if (x < left) left = x;
        if (y < top) top = y;
        if (x >= right) right = x + 1;
        if (y >= bottom) bottom = y + 1;
      }
    }
  assert(left < right && top < bottom);
  return (np_face_box){left, top, right - left, bottom - top};
}

static void voyager_margins(np_app *a, int width, int height) {
  assert((a->width == width && a->height == height) || np_set_render_size(a, width, height));
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  assert(np_render(a));
  size_t n = (size_t)a->width * a->height;
  uint32_t *off = malloc(n * sizeof *off);
  assert(off);
  memcpy(off, a->pixels, n * sizeof *off);
  np_face_box sign = lcd_ink(a, off, 0, 1u << 6);
  np_face_box first = lcd_ink(a, off, 1, 0x7f);
  np_face_box last = lcd_ink(a, off, 10, 0x7f);
  np_face_box prgm = lcd_ink(a, off, 10, SEGMENT_ANN);
  double w = a->kml->display_size.width;
  double left = sign.x / w, right = (w - prgm.x - prgm.w) / w;
  double pitch = (last.x - first.x) / (9 * w);
  double tolerance = 1.5 / w;
  printf("MARGINS %s %dx%d: minus %.2f%%, PRGM %.2f%%, pitch %.2f%%\n",
         a->kml->model, width, height, left * 100, right * 100, pitch * 100);
  assert(fabs(left - 0.040) < 0.005 + tolerance);
  assert(fabs(right - 0.028) < 0.006 + tolerance);
  assert(fabs(pitch - 0.0883) < 0.0015 + tolerance/9);
  assert(fabs(first.h - first.w * 1.55) < 1.5 + 0.06 * first.h);
  assert(first.y + first.h < prgm.y);
  if (width == 300 && !strcmp(a->kml->model, "15c")) {
    /* A slanted edge should have coverage between the old 4x4 grid levels. */
    size_t area = (size_t)a->kml->digit_size.width * a->kml->digit_size.height;
    uint8_t *coverage = malloc(area);
    assert(coverage);
    np_segment_coverage_mask(a->segment_coverage, 1u << 1, coverage);
    bool fractional = false;
    for (size_t i = 0; i < area; i++) {
      unsigned samples = (coverage[i] * 16 + 127) / 255;
      fractional |= coverage[i] != (samples * 255 + 8) / 16;
    }
    assert(fractional);
    free(coverage);
  }
  free(off);
}

int main(int argc,char **argv) {
  assert(argc == 2 || (argc == 3 && !strcmp(argv[2], "--voyager-photo")));
  np_app *a=np_open(argv[1]);assert(a && a->segment_coverage);
  bool voyager = calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER;
  /* Packaged Photo skins live outside the prepared calculator tree. The
     Photo review runs this same live margin check on each packaged face. */
  if (argc == 3) {
    assert(voyager && a->kml->sign_segment && !np_is_adaptive(a));
    voyager_margins(a, a->width, a->height);
    np_close(a);
    return 0;
  }
  np_hp75_blink_hold(0);  /* the HP-75's cursor blinks with the clock: frames are compared */
  if (a->kml->dm_style && !a->dm41) {   /* the HP-41's draws digit segments */
    check_dot_matrix(a, argv[1]);
    np_close(a);
    return 0;
  }
  kml_t *k=a->kml;size_t count=(size_t)a->width*a->height;
  size_t digits=(size_t)k->digit_size.width*k->digit_size.height;
  assert(np_segment_coverage_bytes(a->segment_coverage)<=128+17*digits);
  uint32_t *off=malloc(count*4),*expected=malloc(count*4);uint8_t *mask=malloc(digits);
  assert(off && expected && mask);
  memset(a->display,0,sizeof a->display);a->dirty=true;assert(np_render(a));
  memcpy(off,a->pixels,count*4);
  uint64_t frames=a->rendered_frames;assert(!np_render(a));assert(a->rendered_frames==frames);
  uint32_t fg=color(k->display_color[2],0xff000000);
  double pitch = k->digit_pitch ? k->digit_pitch : k->digit_size.width;
  if (k->digit_span)
    pitch = (double)k->digit_span / (k->display_digits - 1);
  for(int pattern=0;pattern<4;pattern++) {
    memcpy(expected,off,count*4);
    for(int d=0;d<k->display_digits && d<15;d++) {
      a->display[d]=pattern==0?0x1ffffu:pattern==1?(d%2?0:0x1ffffu):pattern==2?1u:3u;
      /* The leftmost cell draws its g as the face's sign segment. */
      uint32_t lit=(uint32_t)a->display[d];
      if(d==0 && k->sign_segment && (lit&1u<<6))lit=(lit&~(1u<<6))|1u<<(k->sign_segment-1);
      np_segment_coverage_mask(a->segment_coverage,lit,mask);
      for(int y=0;y<k->digit_size.height;y++)for(int x=0;x<k->digit_size.width;x++) {
        int dx=k->display_offset.x+k->digit_offset.x+(int)(d*pitch+0.5)+x;
        int dy=k->display_offset.y+k->digit_offset.y+y;
        if(dx<0 || dy<0 || dx>=a->width || dy>=a->height)continue;
        if(!mask[y*k->digit_size.width+x])continue;
        size_t at=(size_t)dy*a->width+dx;
        expected[at]=np_segment_coverage_blend(expected[at],fg,mask[y*k->digit_size.width+x]);
      }
    }
    a->dirty=true;assert(np_render(a));assert(!memcmp(expected,a->pixels,count*4));
  }
  memset(a->display,0,sizeof a->display);a->dirty=true;assert(np_render(a));
  assert(!memcmp(off,a->pixels,count*4));
  /* Skin transaction publishes a new cache and frees the old one, while
     preserving the simulator. Reopening the same skin also exercises rollback. */
  sim_t *sim=a->sim;struct np_segment_coverage *before=a->segment_coverage;
  char error[512];assert(np_select_skin(a,argv[1],error,sizeof error));
  assert(a->sim==sim && a->segment_coverage && a->segment_coverage!=before);
  assert(np_render(a));assert(!memcmp(off,a->pixels,count*4));
  before=a->segment_coverage;
#ifdef NP_COVERAGE_ALLOC_FAILURE
  uint32_t colors[KML_MAX_SEGMENT];size_t groups=0;
  /* Vector faces with a sign allocate a temporary ARGB plane per segment. */
  bool vector_sign = np_is_adaptive(a) && a->kml->sign_segment;
  for(int i=0;i<KML_MAX_SEGMENT;i++)if(a->kml->segment[i]) {
    uint32_t value=color(&a->kml->segment[i]->color,0);size_t g=0;
    while(g<groups && colors[g]!=value)g++;
    if(g==groups)colors[groups++]=value;
  }
  /* The HP-75C's LCD is dots (np_hp75_lcd_dots), with no segments and so no
     coverage planes to fail to allocate. */
  assert(groups ? groups!=4 : np_is_hp75(a)); /* Distinguish coverage planes from legacy uint32 masks. */
  if(groups) {
    fail_pixels=digits;fail_groups=groups*(vector_sign ? sizeof(uint32_t) : 1);
    assert(!np_select_skin(a,argv[1],error,sizeof error));
    assert(failed_allocations>0 && a->sim==sim && a->segment_coverage==before);
    fail_pixels=0;a->dirty=true;assert(np_render(a));assert(!memcmp(off,a->pixels,count*4));
  }
#endif
  assert(!np_select_skin(a,"/nonexistent/coverage.kml",error,sizeof error));
  assert(a->sim==sim && a->segment_coverage==before);
  printf("PASS %s: production placement, on/off/overlap, cached idle, skin transaction\n",a->kml->model);
  free(off);free(expected);free(mask);
  if (voyager && np_is_adaptive(a) && a->kml->sign_segment) {
    voyager_margins(a, 750, 464);
    voyager_margins(a, 300, 188);
    voyager_margins(a, 420, 790);
    if (np_has_compact(a)) {
      assert(np_set_render_size(a, 570, 350));
      np_set_compact(a, true);
      voyager_margins(a, 570, 350);
    }
  }
  np_close(a);return 0;
}
