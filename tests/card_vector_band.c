/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_vector.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s\n", __LINE__, #x); return 1; } } while (0)
enum { W = 619, H = 100 };
static uint32_t front[W*H], back[W*H];

static int ink(int left, int top, int right, int bottom) {
  int count = 0;
  for (int y = top; y < bottom; y++)
    for (int x = left; x < right; x++)
      if ((front[y*W+x] >> 16 & 255) > 128) count++;
  return count;
}

static bool whole_card(const np_card_vector *card, uint32_t *pixels) {
  double a=card->col_a ? card->col_a/10000.0 : .142;
  double pitch=card->col_pitch ? card->col_pitch/10000.0 : .172;
  return np_card_vector_inserted(card,pixels,W,H,false,a*W,(a+4*pitch)*W);
}

/* Bare printed stock exercises the rounded corner, the cut and the four straight edges. */
static int clean_corner_coverage(void) {
  int height = (int)lround(W / NP_CARD_VECTOR_ASPECT);
  const uint32_t background = 0xffa1b2c3u;
  for (int hp65 = 0; hp65 <= 1; hp65++) {
    np_card_vector bare = {.hp65=hp65, .no_badge=true};
    CHECK(np_card_vector_paint(&bare,front,W,height,0));
    CHECK(np_card_vector_paint(&bare,back,W,height,background));
    int cut = 0, round = 0;
    for (int y = 0; y < height; y++)
      for (int x = 0; x < W; x++) {
        uint32_t p = front[y*W+x];
        unsigned alpha = p >> 24;
        if (!alpha) CHECK(back[y*W+x] == background);
        else {
          CHECK((p & 0xffffffu) == (NP_CARD_STOCK & 0xffffffu));
          if (alpha == 255) CHECK(back[y*W+x] == NP_CARD_STOCK);
          else {
            cut += x < W/10 && y < height/2;
            round += x > W*9/10 && y < height/2;
            for (int shift = 0; shift < 24; shift += 8) {
              unsigned stock = (NP_CARD_STOCK >> shift) & 255;
              unsigned ground = (background >> shift) & 255;
              unsigned expected = (stock * alpha + ground * (255 - alpha) + 127) / 255;
              CHECK(((back[y*W+x] >> shift) & 255) == expected);
            }
          }
        }
      }
    CHECK(cut && round);
  }
  return 0;
}

static int cross_model_fit(void) {
  /* The same card and key spacing behind shallow and deep HP-67 openings. */
  enum { width = 584, height = 76 };
  uint32_t hp65[width * height], hp67[width * height];
  const double first = 59, last = 525;
  const np_card_clip clip = {.count=4,.point={{5,0},{579,0},{584,76},{0,76}}};
  np_card_vector a = {.hp65=true, .source_hp65=true}, b = {0};
  const int middle = height/2*width + width/2;
  CHECK(np_card_vector_paint(&a,hp65,width,height,0));
  CHECK(np_card_vector_paint(&b,hp67,width,height,0));
  CHECK(hp65[middle] == 0xff242423 && hp67[middle] == hp65[middle]);
  CHECK(np_card_vector_inserted_in_holder(&a,hp65,width,height,true,first,last,&clip));
  CHECK(np_card_vector_inserted_in_holder(&b,hp67,width,height,true,first,last,&clip));
  CHECK(hp65[middle] == 0xff242423 && hp67[middle] == hp65[middle]);
  for (int k = 0; k < 5; k++) strcpy(a.label[1][k], "I");
  CHECK(np_card_vector_inserted_in_holder(&a,hp65,width,height,true,first,last,&clip));
  for (int x = 0; x < width; x++)
    CHECK((hp65[height/2*width+x] >> 24) == (hp67[height/2*width+x] >> 24));
  for (int k = 0; k < 5; k++) {
    double center = first + k * (last-first)/4, sum = 0;
    int count = 0;
    for (int y = 0; y < height; y++)
      for (int x = (int)center - 30; x <= (int)center + 30; x++)
        if ((hp65[y*width+x] >> 16 & 255) > 180) { sum += x + 0.5; count++; }
    CHECK(count > 0 && fabs(sum/count-center) < 1.5);
  }
  enum { deep = 108 };
  uint32_t full[width * deep];
  const np_card_clip opening = {.count=4,.point={{5,0},{579,0},{584,deep},{0,deep}}};
  CHECK(np_card_vector_inserted_in_holder(&a,full,width,deep,true,first,last,&opening));
  int shallow_rows = 0, deep_rows = 0;
  int center = (int)lround((first+last)*0.5);
  for (int y = 0; y < deep; y++) {
    deep_rows += (full[y*width+center] >> 16 & 255) > 180;
    if (y < height) shallow_rows += (hp65[y*width+center] >> 16 & 255) > 180;
  }
  CHECK(deep_rows > 0 && shallow_rows == deep_rows);
  return 0;
}

int main(int argc, char **argv) {
  CHECK(argc == 4 || argc == 5);
  np_card_vector a, b;
  CHECK(np_card_vector_load(argv[1], argv[2], &a));
  CHECK(np_card_vector_load(argv[1], argv[3], &b));
  CHECK(whole_card(&a, front));
  CHECK(whole_card(&b, back));
  CHECK(ink(W/8, 4, W*3/4, 40) > 100);
  if (argc == 4) CHECK(ink(W/8, 36, W*3/4, 64) > 100);
  CHECK(ink(W/8, 70, W*3/4, 98) > 100);
  if (!a.no_badge) CHECK(ink(3, 50, W/16, 96) > 50);
  /* The cut ends expose the holder, including on cards traced from a white page (left of
     the first box printed along the top edge). */
  CHECK(ink(0, 0, W/16, H/3) == 0);
  for (int i = 0; i < W*H; i++) CHECK(front[i] == back[W*H-1-i]);
  /* The card is 6.45:1, a little shallower than the band: its first and last rows. */
  int h = (int)lround(W / NP_CARD_VECTOR_ASPECT), top = (H - h + 1) / 2, bottom = top + h - 1;
  int near_end = W / 32;
  uint32_t cut = front[top*W+near_end];
  CHECK(cut == 0 && front[bottom*W+W-1-near_end] == 0);
  a.tab_intact[0] = a.tab_intact[1] = true;
  CHECK(whole_card(&a, front));
  CHECK(front[top*W+near_end] != cut && front[bottom*W+W-1-near_end] != cut);
  /* The code squares along the top edge are printed white, not cut out: the start square,
     and none where the code prints no square (place 1 of SD-12, code 12). */
  double squares[NP_CARD_CODE_PLACES];
  CHECK(np_card_vector_code_squares(&a, squares) >= 2);
  CHECK((front[top*W+(int)(squares[0]*W/10000)+2] >> 16 & 255) > 200);
  if (a.pac == 0 && a.card == 12)
    CHECK((front[top*W+(int)((NP_CARD_CODE_LEFT+NP_CARD_CODE_PITCH)*W/10000)+2] >> 16 & 255) < 100);
  if (a.pac == 0 && a.card == 12) {
    CHECK(cross_model_fit() == 0);
    CHECK(clean_corner_coverage() == 0);
    /* The single writable track uses its upper-left tab. Labeling the card
       leaves its opposite end rounded and its writing surface light. */
    np_card_vector writable = {.hp65 = true, .badge_right = true,
                               .writing_surface = true, .tab_intact = {true, true}};
    CHECK(np_card_vector_paint(&writable, front, W, h, 0));
    CHECK(front[near_end] != 0);
    uint32_t rounded = front[(h-1)*W+W-1-near_end];
    CHECK(rounded != 0 && front[(h-1)*W+W-1] == 0);
    writable.tab_intact[0] = false;
    strcpy(writable.label[1][0], "SUM");
    CHECK(np_card_vector_paint(&writable, back, W, h, 0));
    CHECK(back[near_end] == 0 && back[(h-1)*W+W-1-near_end] == rounded);
  }
  np_card_vector_free(&a);
  np_card_vector_free(&b);
  puts("Opposed legends, central title, ends, media tabs and rotation PASS");
  return 0;
}
