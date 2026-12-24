/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_vector.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", tag, __LINE__, #x); exit(1); } } while (0)

static const char *tag;

static bool inside(const np_card_clip *clip, double x, double y) {
  bool inside = false;
  for (int i = 0, j = clip->count - 1; i < clip->count; j = i++) {
    double ax = clip->point[i].x, ay = clip->point[i].y;
    double bx = clip->point[j].x, by = clip->point[j].y;
    if ((ay > y) != (by > y) && x < ax + (bx - ax) * (y - ay) / (by - ay))
      inside = !inside;
  }
  return inside;
}

/* Compare the unmasked raster with the same stock drawn through an opening
   that admits no printing. Find ink components, then check their entire
   bounding boxes, including a half-pixel of clearance around every box. */
static int verify_boxes(const np_card_clip *clip, int w, int h,
                        const uint32_t *printed, const uint32_t *stock) {
  bool *pending = calloc((size_t)w * h, sizeof *pending);
  int *queue = malloc((size_t)w * h * sizeof *queue);
  CHECK(pending && queue);
  for (int i = 0; i < w * h; i++) pending[i] = printed[i] != stock[i];
  int elements = 0;
  for (int i = 0; i < w * h; i++) {
    if (!pending[i]) continue;
    int left = i % w, right = left, top = i / w, bottom = top;
    int end = 1;
    queue[0] = i;
    pending[i] = false;
    for (int n = 0; n < end; n++) {
      int x = queue[n] % w, y = queue[n] / w;
      if (x < left) left = x;
      if (x > right) right = x;
      if (y < top) top = y;
      if (y > bottom) bottom = y;
      for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
          int nx = x + dx, ny = y + dy;
          if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
          int next = ny * w + nx;
          if (pending[next]) {
            pending[next] = false;
            queue[end++] = next;
          }
        }
    }
    for (int y = top; y <= bottom + 1; y++) {
      CHECK(inside(clip, left - 0.5, y));
      CHECK(inside(clip, right + 1.5, y));
    }
    elements++;
  }
  free(pending);
  free(queue);
  return elements;
}

static void verify_card(const np_card_vector *card, bool legacy, int minimum) {
  /* Band sizes from the natural and stretched portrait and landscape layouts,
     with both stepped end contours represented in band-local coordinates. */
  const int sizes[][2] = {{634,107}, {322,59}, {634,107}, {395,72}};
  const np_card_clip hidden = {.count=4,
    .point={{-8,0},{-4,0},{-4,100},{-8,100}}};
  int total = 0;
  for (int layout = 0; layout < 4; layout++) {
    int w = sizes[layout][0], h = sizes[layout][1];
    int shoulder = layout < 2 ? 4 : 2;
    np_card_clip clip = {.count=8, .point={
      {shoulder,0},{w-shoulder,0},{w-2,h/3},{w-1,2*h/3},
      {w,h+2},{0,h+2},{1,2*h/3},{2,h/3}}};
    double first = .116 * w, last = .895 * w;
    size_t bytes = (size_t)w * h * sizeof(uint32_t);
    uint32_t *printed = malloc(bytes), *stock = malloc(bytes);
    CHECK(printed && stock);

    np_card_vector base = *card;
    base.title[0] = base.id[0] = '\0';
    memset(base.label, 0, sizeof base.label);
    base.graphic_count = 0;
    CHECK(np_card_vector_inserted_in_holder(&base, stock, w, h, true, first, last, &hidden));
    if (legacy) {
      np_card_vector old = *card;
      old.no_badge = true;
      old.edge[0] = '\0';
      CHECK(np_card_vector_inserted(&old, printed, w, h, true, first, last));
    } else {
      CHECK(np_card_vector_inserted_in_holder(card, printed, w, h, true, first, last, &clip));
    }
    int count = verify_boxes(&clip, w, h, printed, stock);
    CHECK(count >= minimum);
    total += count;

    /* A disconnected graphic wider than the opening cannot be moved into
       it. Both lobes disappear together, including after a reversal. */
    if (!legacy && !card->writing_surface && card->graphic_count < NP_CARD_VECTOR_GRAPHICS) {
      np_card_vector extra = *card;
      extra.graphic[extra.graphic_count++].path =
        "M 10 450 L 1000 450 L 1000 650 L 10 650 Z M 9000 450 L 9990 450 L 9990 650 L 9000 650 Z";
      CHECK(np_card_vector_inserted_in_holder(&extra, stock, w, h, true, first, last, &clip));
      CHECK(!memcmp(printed, stock, bytes));
    }
    free(printed);
    free(stock);
  }
  printf("PASS %s: %d ink boxes clear both edges across four layouts\n", tag, total);
}

static void verify_transmission_title(const np_card_vector *card) {
  /* Actual HP-65 portrait opening at 812 × 1509. The 117-row card is
     compressed into 107 rows. Nearest-row sampling skipped most of the
     first ink row of TRANSMISSION even though it sat below the opening. */
  enum { width = 634, height = 107 };
  const np_card_clip clip = {.count=4,.point={{4,0},{630,0},{634,110},{0,110}}};
  uint32_t pixels[width * height];
  CHECK(np_card_vector_inserted_in_holder(card, pixels, width, height, true, 75, 567, &clip));
  unsigned top_ink = 0;
  for (int x = 144; x < 324; x++)
    top_ink += ((pixels[15 * width + x] >> 16) & 255) < 243;
  printf("%s TRANSMISSION: %u above-threshold ink pixels in the first cap row\n",
         top_ink >= 75 ? "PASS" : "FAIL", top_ink);
  CHECK(top_ink >= 75);
}

int main(int argc, char **argv) {
  tag = "usage";
  CHECK(argc == 4 || (argc == 5 && !strcmp(argv[4], "--legacy")));
  bool legacy = argc == 5;
  for (int hp65 = 1; hp65 >= 0; hp65--) {
    np_card_vector blank = {.hp65=hp65, .writing_surface=true, .badge_right=hp65, .tab_intact={true,true}};
    tag = hp65 ? "HP-65 blank" : "HP-67 blank";
    verify_card(&blank, legacy, hp65 ? 5 : 2);
    blank.tab_intact[0] = blank.tab_intact[1] = false;
    tag = hp65 ? "HP-65 clipped-tab writable stock" : "HP-67 clipped-tab writable stock";
    strcpy(blank.title, "FIELD NOTES");
    strcpy(blank.label[1][4], "RESULT");
    verify_card(&blank, legacy, 5);
  }

  const char *ids[] = {"EE2-06A1", "Math2-01A", "SD12A", "SD12A-2"};
  for (int i = 0; i < 4; i++) {
    np_card_vector card;
    tag = ids[i];
    CHECK(np_card_vector_load(argv[i < 2 ? i + 1 : 3], ids[i], &card));
    if (!legacy && i == 0) verify_transmission_title(&card);
    verify_card(&card, legacy, 5);
    np_card_vector_free(&card);
  }
  return 0;
}
