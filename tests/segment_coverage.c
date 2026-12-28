/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "segment_coverage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#ifdef NP_COVERAGE_ALLOC_FAILURE
static int fail_after=-1;
void *__real_calloc(size_t,size_t);
void *__wrap_calloc(size_t count,size_t size) {
  if(fail_after==0)return NULL;
  if(fail_after>0)fail_after--;
  return __real_calloc(count,size);
}
#endif
int main(void) {
  uint32_t source[]={0xffff0000,0xff00ff00,0xffffffff,0xffffffff};
  uint32_t colors[]={0xff0000,0x00ff00,0xff0000},bits[]={1,2,4};
  uint8_t mask[4];
  np_segment_coverage *c=np_segment_coverage_create(source,2,2,0,0,2,2,1,1,colors,bits,3);assert(c);
  np_segment_coverage_mask(c,0,mask);assert(mask[0]==0);
  np_segment_coverage_mask(c,1,mask);assert(mask[0]==64);
  np_segment_coverage_mask(c,4,mask);assert(mask[0]==64);
  np_segment_coverage_mask(c,5,mask);assert(mask[0]==64); /* equal-color aliases never double-count */
  np_segment_coverage_mask(c,7,mask);assert(mask[0]==128);
  np_segment_coverage_mask(c,8,mask);assert(mask[0]==0);
  assert(np_segment_coverage_blend(0xff000000,0xffffffff,0)==0xff000000);
  assert(np_segment_coverage_blend(0xff000000,0xffffffff,255)==0xffffffff);
  assert(np_segment_coverage_blend(0xff000000,0xffffffff,128)==0xff808080);
  np_segment_coverage_free(c);
  source[0]=0x80ff0000;
  c=np_segment_coverage_create(source,2,2,0,0,2,2,2,2,colors,bits,3);assert(c);
  np_segment_coverage_mask(c,1,mask);assert(mask[0]==128 && mask[1]==0 && mask[2]==0 && mask[3]==0);
  np_segment_coverage_free(c);
  c=np_segment_coverage_create(source,2,2,-1,-1,2,2,2,2,colors,bits,3);assert(c);
  np_segment_coverage_mask(c,1,mask);assert(mask[0]==0 && mask[1]==0 && mask[2]==0 && mask[3]==128);
  np_segment_coverage_free(c);
  assert(!np_segment_coverage_create(source,2,2,0,0,2,2,513,1,colors,bits,3));
  assert(!np_segment_coverage_create(source,2,2,0,0,0,2,1,1,colors,bits,3));
  source[0]=0xffff0000;source[1]=0xff00ff00;
  c=np_segment_coverage_create(source,2,1,0,0,2,1,1,1,colors,bits,2);assert(c);
  uint32_t dst[3]={0xff123456,0xffffffff,0xffabcdef};
  np_segment_coverage_draw(c,0,dst,3,1,1,0,0xff000000);assert(dst[1]==0xffffffff);
  np_segment_coverage_draw(c,3,dst,3,1,1,0,0xff000000);
  assert(dst[1]==0xff000000); /* 128+128 clamps, blended once, not two darkening passes */
  assert(dst[0]==0xff123456 && dst[2]==0xffabcdef);
  np_segment_coverage_draw(c,3,dst,3,1,INT_MAX,INT_MIN,0xff000000);
  assert(dst[0]==0xff123456 && dst[2]==0xffabcdef);
  np_segment_coverage_free(c);
  c=np_segment_coverage_create(source,2,1,0,0,2,1,1,1,NULL,NULL,0);assert(c);
  np_segment_coverage_mask(c,UINT32_MAX,mask);assert(mask[0]==0);np_segment_coverage_free(c);
  uint32_t atlas[] = {0x20000000, 0xe0000000, 0x80000000, 0x00000000};
  c=np_segment_coverage_create_alpha(atlas,2,2,2,1,2,1,bits,2);assert(c);
  np_segment_coverage_mask(c,1,mask);assert(mask[0]==32 && mask[1]==224);
  np_segment_coverage_mask(c,2,mask);assert(mask[0]==128 && mask[1]==0);
  np_segment_coverage_free(c);
  c=np_segment_coverage_create_alpha(atlas,2,2,2,1,1,2,bits,2);assert(c);
  np_segment_coverage_mask(c,1,mask);assert(mask[0]==128 && mask[1]==128);
  np_segment_coverage_mask(c,2,mask);assert(mask[0]==64 && mask[1]==64);
  np_segment_coverage_free(c);
  assert(!np_segment_coverage_create_alpha(atlas,2,2,2,2,2,1,bits,2));
  /* A bar past the cell is drawn there, at its own size. The mask and the bounds keep to the cell. */
  const int bars[]={0,0,1,1, 1,1,2,2};
  int box[4];
  uint32_t area[9]={0};
  c=np_segment_coverage_create_rects(bars,bits,2,2,2,2,2);assert(c);
  np_segment_coverage_mask(c,3,mask);assert(mask[0]==255 && mask[1]==0 && mask[2]==0 && mask[3]==255);
  assert(np_segment_coverage_bounds(c,2,box) && box[0]==1 && box[1]==1 && box[2]==2 && box[3]==2);
  np_segment_coverage_draw(c,2,area,3,3,0,0,0xffffffff);
  assert(!area[0] && area[4]==0xffffffff && area[5]==0xffffffff && area[7]==0xffffffff && area[8]==0xffffffff && !area[2]);
  np_segment_coverage_free(c);
#ifdef NP_COVERAGE_ALLOC_FAILURE
  for(int i=0;i<2;i++) {
    fail_after=i;
    assert(!np_segment_coverage_create(source,2,1,0,0,2,1,1,1,colors,bits,2));
  }
  fail_after=-1;
  c=np_segment_coverage_create(source,2,1,0,0,2,1,1,1,colors,bits,2);assert(c);
  fail_after=0; /* Render succeeds even when every future allocation would fail. */
  np_segment_coverage_draw(c,3,dst,3,1,1,0,0xffffffff);assert(dst[1]==0xffffffff);
  np_segment_coverage_mask(c,3,mask);assert(mask[0]==255);
  np_segment_coverage_free(c);fail_after=-1;
#endif
  puts("PASS exact-color coverage, aliases, off/unknown bits, alpha, clipping, blend, bounds");
}
