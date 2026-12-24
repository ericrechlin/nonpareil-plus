/* SPDX-License-Identifier: GPL-2.0-or-later */
/* WM_SIZING aspect policy: every edge and proposed size gives a client area
   with the skin's aspect (within one pixel of rounding), keeps the anchored
   edges, and respects the system minimum window size. */
#include "aspect_sizing.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
  const long skins[][2] = {{290, 551}, {588, 354}, {270, 496}, {558, 350}, {320, 680}, {1198, 709}};
  const long frames[][3] = {{16, 59, 0}, {16, 78, 0}, {22, 61, 0}, {16, 59, 30}}; /* wrapped menu, card strip */
  unsigned cases = 0;
  for (unsigned s = 0; s < sizeof skins / sizeof skins[0]; s++)
    for (unsigned f = 0; f < sizeof frames / sizeof frames[0]; f++)
      for (int edge = NP_SZ_LEFT; edge <= NP_SZ_BOTTOMRIGHT; edge++)
        for (long w = 60; w <= 2400; w += 37)
          for (long h = 60; h <= 1800; h += 41) {
            long fw = frames[f][0], fh = frames[f][1], extra = frames[f][2];
            long cw = skins[s][0], ch = skins[s][1];
            np_sizing_rect start = {100, 200, 100 + w, 200 + h}, r = start;
            assert(np_aspect_sizing(edge, &r, fw, fh, extra, cw, ch, 136, 39));
            long clw = r.right - r.left - fw, clh = r.bottom - r.top - fh - extra;
            /* aspect within rounding: |clw*ch - clh*cw| <= max(cw,ch) */
            long err = labs(clw * ch - clh * cw);
            assert(err <= (cw > ch ? cw : ch));
            assert(r.right - r.left >= 136 && r.bottom - r.top >= 39);
            bool left = edge == NP_SZ_LEFT || edge == NP_SZ_TOPLEFT || edge == NP_SZ_BOTTOMLEFT;
            bool top = edge == NP_SZ_TOP || edge == NP_SZ_TOPLEFT || edge == NP_SZ_TOPRIGHT;
            assert(left ? r.right == start.right : r.left == start.left);
            assert(top ? r.bottom == start.bottom : r.top == start.top);
            /* Side edges keep the dragged dimension when above the minimum. */
            if ((edge == NP_SZ_LEFT || edge == NP_SZ_RIGHT) && clh >= 39 && w - fw >= 136) assert(r.right - r.left == w);
            if ((edge == NP_SZ_TOP || edge == NP_SZ_BOTTOM) && w >= 136 && (r.right - r.left) > 136) assert(r.bottom - r.top == h);
            cases++;
          }
  /* Corners follow the larger proposed scale. */
  np_sizing_rect r = {0, 0, 16 + 580, 59 + 400};
  assert(np_aspect_sizing(NP_SZ_BOTTOMRIGHT, &r, 16, 59, 0, 290, 551, 136, 39));
  assert(r.right - 16 == 580 && labs((r.bottom - 59) - 1102) <= 1);
  /* Borderless snap uses design units and keeps the anchored edge. */
  r = (np_sizing_rect){30, 20, 851, 380};
  assert(np_aspect_sizing_snap(NP_SZ_LEFT, &r, 0, 0, 0, 800, 500, 136, 39, 1));
  assert(r.left == 51 && r.right == 851 && r.bottom == 520);
  assert(np_snap_resize_scale(0.44, 1) == 0.44);
  assert(np_snap_resize_scale(0.55, 1) == 0.5);
  assert(np_snap_resize_scale(1.1, 1) == 1);
  assert(np_snap_resize_scale(1.89, 1) == 1.89);
  assert(np_snap_resize_scale(1.94, 1) == 2);
  /* The half steps from 1x snap too (1.5x, 2.5x), 0.75x does not, and
     no snapping without a 1x (an adaptive face). */
  assert(np_snap_resize_scale(1.42, 1) == 1.5 && np_snap_resize_scale(1.58, 1) == 1.5);
  assert(np_snap_resize_scale(1.3, 1) == 1.3 && np_snap_resize_scale(1.7, 1) == 1.7);
  assert(np_snap_resize_scale(2.55, 1) == 2.5 && np_snap_resize_scale(0.75, 1) == 0.75);
  assert(np_snap_resize_scale(1.47, 0) == 1.47 && np_snap_resize_scale(2.03, 0) == 2.03);
  assert(np_snap_resize_scale(3.0, 2) == 3.0);                       /* 1.5x of a 2.0 one_x */
  /* Invalid input is refused unchanged. */
  np_sizing_rect same = {1, 2, 3, 4};
  assert(!np_aspect_sizing(0, &same, 0, 0, 0, 1, 1, 0, 0) && !np_aspect_sizing(NP_SZ_LEFT, &same, 0, 0, 0, 0, 1, 0, 0));
  assert(same.left == 1 && same.top == 2 && same.right == 3 && same.bottom == 4);
  /* A bitmap skin always keeps its aspect; an adaptive
     face stretches freely unless Keep Proportions is on, and Ctrl held
     during the drag switches between the two. */
  for (int adaptive = 0; adaptive < 2; adaptive++)
    for (int keep = 0; keep < 2; keep++)
      for (int ctrl = 0; ctrl < 2; ctrl++) {
        bool want = !adaptive || (keep ? !ctrl : ctrl);
        assert(np_keep_proportions(adaptive, keep, ctrl) == want);
      }
  assert(!np_keep_proportions(true, false, false) && np_keep_proportions(true, false, true));
  assert(np_keep_proportions(true, true, false) && !np_keep_proportions(true, true, true));
  /* A kept adaptive face takes its design aspect (15C adaptive 588x354)
     from a freely stretched window: dragging the bottom edge of a tall
     window makes the width follow. */
  np_sizing_rect tall = {50, 60, 50 + 16 + 588, 60 + 59 + 900};
  assert(np_aspect_sizing(NP_SZ_BOTTOM, &tall, 16, 59, 0, 588, 354, 136, 39));
  assert(tall.bottom - tall.top == 59 + 900 && labs((tall.right - tall.left - 16) - lround(588 * 900 / 354.0)) <= 1);
  /* 1x is 600 px in the largest dimension at 96 dpi (the 15C
     adaptive design 558x350 and the wide 97 adaptive 916x810 both scale by
     their larger side), 300 px on the HP-01 (design 444x514), the monitor's
     dpi scales it (150% = 144), and a lower or missing dpi means 96. */
  assert(np_one_x_scale("15c", 558, 350, 96) == 600.0 / 558);
  assert(np_one_x_scale("97", 916, 810, 96) == 600.0 / 916);
  assert(np_one_x_scale("01", 444, 514, 96) == 300.0 / 514);
  assert(np_one_x_scale("01", 444, 514, 144) == 450.0 / 514);
  assert(np_one_x_scale("35", 324, 598, 144) == 900.0 / 598);
  assert(np_one_x_scale("35", 324, 598, 72) == 600.0 / 598);
  assert(np_one_x_scale(NULL, 0, 0, 96) == 1.0);
  printf("one-x scale: 600 px largest dimension at 96 dpi (300 on the 01), dpi-scaled\n");
  /* A calculator opens, and View > Default Size goes, at the
     largest zoom of at least 1x that keeps it within half the screen's
     height, any zoom, not only the menu's; 1x where that is already more;
     never more than fits the work area. The setups: Windows 11 with its
     48-px taskbar and a 16x59 frame (borders, title and menu bars) at 100%,
     both scaled with the display. Faces: the 41CX (portrait, 327x619), the
     HP-01 (444x514, 1x is 300 px) and the 15C (landscape, 566x350). */
  struct { const char *name; long w, h; int percent; } screens[] = {
    {"1080p 100%", 1920, 1080, 100}, {"1080p 125%", 1920, 1080, 125}, {"1080p 150%", 1920, 1080, 150},
    {"1440p 100%", 2560, 1440, 100}, {"4K 100%", 3840, 2160, 100}, {"4K 150%", 3840, 2160, 150}};
  struct { const char *model; long w, h; } faces[] = {{"41cx", 327, 619}, {"01", 444, 514}, {"15c", 566, 350}};
  /* Expected zoom per face and screen, from the rule by hand: the 41CX is
     600 px tall at 1x, so half of 1080 is under 1x up to 150% (1x), and 4K
     at 100% gives 1080/600 = 1.8x, the example; the 15C at 1080p 150%
     is 557 px tall at 1x, over half, so 1x. */
  const double want[3][6] = {{1, 1, 1, 1.2, 1.8, 1.2},
                             {1.8, 1.44, 1.2, 2.4, 3.6, 2.4},
                             {540 / 371.024735, 540 / 463.780919, 1,
                              720 / 371.024735, 1080 / 371.024735, 1080 / 556.537102}};
  printf("opening size (zoom: calculator width x height, window height of screen height):\n");
  for (unsigned f = 0; f < 3; f++)
    for (unsigned k = 0; k < 6; k++) {
      int dpi = 96 * screens[k].percent / 100;
      double one = np_one_x_scale(faces[f].model, faces[f].w, faces[f].h, dpi);
      double one_w = faces[f].w * one, one_h = faces[f].h * one;
      long frame_w = lround(16 * screens[k].percent / 100.0), frame_h = lround(59 * screens[k].percent / 100.0);
      long work_w = screens[k].w, work_h = screens[k].h - 48 * screens[k].percent / 100;
      double zoom = np_default_zoom(one_w, one_h, frame_w, frame_h, work_w, work_h, screens[k].h);
      long cw = lround(one_w * zoom), ch = lround(one_h * zoom);
      assert(fabs(zoom - want[f][k]) < 1e-6);
      assert(zoom >= 1 && (zoom == 1 || ch <= screens[k].h / 2 + 1) && np_zoom_fits(zoom, one_w, one_h, frame_w, frame_h, work_w, work_h));
      printf("  %-5s %-11s %.2fx: %4ld x %4ld, window %4ld of %ld\n", faces[f].model, screens[k].name, zoom, cw, ch,
             ch + frame_h, screens[k].h);
    }
  /* 1080p at 150% opens the 41CX at 1x, 900 of its 1080 pixels: the window
     (989) fits the work area (1008) with no margin. */
  {
    double one = np_one_x_scale("41cx", 327, 619, 144);
    assert(np_zoom_fits(1, 327 * one, 619 * one, 24, 89, 1920, 1008));
    assert(!np_zoom_fits(1.5, 327 * one, 619 * one, 24, 89, 1920, 1008));
  }
  /* Where 1x does not fit (a 768-px screen at 150%), the largest that does,
     and the size items above it are grayed. */
  {
    double one = np_one_x_scale("41cx", 327, 619, 144), one_w = 327 * one, one_h = 619 * one;
    double zoom = np_default_zoom(one_w, one_h, 24, 89, 1366, 696, 768);
    assert(zoom < 1 && np_zoom_fits(zoom, one_w, one_h, 24, 89, 1366, 696) &&
           !np_zoom_fits(zoom + 0.002, one_w, one_h, 24, 89, 1366, 696));
    assert(lround(one_h * zoom) + 89 == 696);                      /* fills the work area's height */
    double steps[NP_ZOOM_STEPS_MAX];
    int count = np_zoom_step_list(np_zoom_largest(one_w, one_h, 24, 89, 1366, 696), steps), enabled = 0;
    assert(count == 7 && steps[count - 1] == 3);                    /* up to 3x, to gray */
    for (int i = 0; i < count; i++) enabled += np_zoom_fits(steps[i], one_w, one_h, 24, 89, 1366, 696);
    assert(enabled == 1);                                           /* 0.5x only */
  }
  /* A large work area offers more sizes. A 4K monitor at
     100% (3840 x 2160, a 2112-px work area) with a Voyager (1x is 600 px
     wide): every 0.5x up to the largest that fits, 3.5x, ..., all of them
     enabled, and the next 0.5x would not fit. A 1080p screen stops at 3x. */
  {
    double one = np_one_x_scale("15c", 1289, 797, 96), one_w = 1289 * one, one_h = 797 * one;
    double steps[NP_ZOOM_STEPS_MAX], small[NP_ZOOM_STEPS_MAX];
    int count = np_zoom_step_list(np_zoom_largest(one_w, one_h, 16, 59, 3840, 2112), steps);
    int fewer = np_zoom_step_list(np_zoom_largest(one_w, one_h, 16, 59, 1920, 1032), small);
    assert(count > fewer && fewer == 7 && steps[count - 1] >= 5);
    for (int i = 0; i < count; i++) assert(np_zoom_fits(steps[i], one_w, one_h, 16, 59, 3840, 2112));
    assert(!np_zoom_fits(steps[count - 1] + 0.5, one_w, one_h, 16, 59, 3840, 2112));
    for (int i = 2; i < count; i++) assert(steps[i] == 1 + 0.5 * (i - 2));
    printf("4K at 100%%, a Voyager: %d sizes, up to %gx (1080p: %d, up to %gx)\n", count, steps[count - 1], fewer, small[fewer - 1]);
  }
  /* Every size offered on a large display must survive closing the window.
     ModelZoom stores ten-thousandths of 1x. Zero means no usable value. */
  {
    double steps[NP_ZOOM_STEPS_MAX];
    int count = np_zoom_step_list(32, steps);
    assert(steps[count - 1] > 8);
    for (int i = 0; i < count; i++)
      assert(np_zoom_decode(np_zoom_encode(steps[i])) == steps[i]);
    assert(np_zoom_encode(0.1) == 1000 && np_zoom_encode(32) == 320000);
    assert(np_zoom_encode(0.099) == 0 && np_zoom_encode(32.1) == 0);
    assert(np_zoom_encode(NAN) == 0);
    assert(np_zoom_decode(999) == 0 && np_zoom_decode(320001) == 0);
    assert(np_zoom_encode(1.23456) == 12346);
  }
  /* Zoom In and Zoom Out go to the next step up or down, from
     a step or from a size between steps; a size within 0.5% of a step is
     that step. */
  {
    double s[NP_ZOOM_STEPS_MAX];
    int n = np_zoom_step_list(1, s);                               /* 0.5x ... 3x */
    assert(np_zoom_step_in(s, n, 1) == 3 && np_zoom_step_out(s, n, 1) == 1);
    assert(np_zoom_step_in(s, n, 0.5) == 1 && np_zoom_step_out(s, n, 0.5) == -1);
    assert(np_zoom_step_in(s, n, 3) == -1 && np_zoom_step_out(s, n, 3) == 5);
    assert(np_zoom_step_in(s, n, 1.8) == 4 && np_zoom_step_out(s, n, 1.8) == 3);   /* the opening size on a 2160-px screen */
    assert(np_zoom_step_in(s, n, 0.3) == 0 && np_zoom_step_out(s, n, 4) == 6);
    /* Zoom Out in a window larger than the screen has room for: the largest size that fits, not nowhere. */
    const bool all[NP_ZOOM_STEPS_MAX] = {true, true, true, true, true, true, true}, small[NP_ZOOM_STEPS_MAX] = {true, true}, none[NP_ZOOM_STEPS_MAX] = {false};
    assert(np_zoom_step_out_fitting(s, all, n, 1) == 1 && np_zoom_step_out_fitting(s, small, n, 3) == 1);
    assert(np_zoom_step_out_fitting(s, none, n, 3) == -1 && np_zoom_step_out_fitting(s, small, n, 0.5) == -1);
    n = np_zoom_step_list(5.2, s);                                 /* 4K: past 3x */
    assert(np_zoom_step_in(s, n, 3) == 7 && s[7] == 3.5 && np_zoom_step_in(s, n, 5) == -1);
    assert(np_zoom_step_in(s, n, 1.996) == 5 && np_zoom_step_out(s, n, 2.004) == 3); /* rounding at 2x */
    /* The size shown is a step, or named between two of them. */
    int before;
    char label[16];
    assert(np_zoom_step_shown(s, n, 1.996, &before) == 4);         /* 2x, checked */
    assert(np_zoom_step_shown(s, n, 0.8333, &before) == -1 && before == 2);  /* 0.75x, 0.83x, 1x */
    np_zoom_label(label, sizeof label, 0.8333);
    assert(!strcmp(label, "0.83x"));
    assert(np_zoom_step_shown(s, n, 0.3, &before) == -1 && before == 0);
    assert(np_zoom_step_shown(s, n, 9, &before) == -1 && before == n);
    np_zoom_label(label, sizeof label, 1.5);
    assert(!strcmp(label, "1.5x"));
    np_zoom_label(label, sizeof label, 2.996);
    assert(!strcmp(label, "3x"));
  }
  /* A face with no size opens at 1x. */
  assert(np_default_zoom(0, 0, 16, 59, 1920, 1032, 1080) == 1);
  printf("PASS aspect sizing: %u edge/size/frame cases keep the skin aspect, anchors and minimum; "
         "keep-proportions rule (8 cases) and an adaptive face kept at its design aspect\n", cases);
  return 0;
}
