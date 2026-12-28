/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "segment_coverage.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#define NP_COVERAGE_GROUPS 17
struct np_segment_coverage {
  int width,height;             /* the cell */
  int plane_width,plane_height; /* the planes: the cell, or more when bars reach past it */
  size_t groups;
  uint32_t bits[NP_COVERAGE_GROUPS];
  uint8_t *planes;
};
_Static_assert(sizeof(struct np_segment_coverage)<=128,"Update preflight cache bound");
static int64_t low(int64_t a,int64_t b){return a<b?a:b;}
static int64_t high(int64_t a,int64_t b){return a>b?a:b;}
np_segment_coverage *np_segment_coverage_create(
    const uint32_t *source,int source_width,int source_height,
    int crop_x,int crop_y,int crop_width,int crop_height,
    int width,int height,const uint32_t *colors,const uint32_t *bits,size_t count) {
  if(!source || (count && (!colors || !bits)) || count>NP_COVERAGE_GROUPS ||
     source_width<=0 || source_height<=0 || source_width>4096 || source_height>4096 ||
     crop_width<=0 || crop_height<=0 || crop_width>4096 || crop_height>4096 ||
     width<=0 || height<=0 || width>512 || height>512)return NULL;
  np_segment_coverage *c=calloc(1,sizeof *c);if(!c)return NULL;
  c->width=c->plane_width=width;c->height=c->plane_height=height;
  uint32_t palette[NP_COVERAGE_GROUPS];
  for(size_t i=0;i<count;i++) {
    if(!bits[i])continue;
    size_t group=0;while(group<c->groups && palette[group]!=(colors[i]&0xffffff))group++;
    if(group==c->groups) {palette[group]=colors[i]&0xffffff;c->groups++;}
    c->bits[group]|=bits[i];
  }
  size_t pixels=(size_t)width*height;
  if(!c->groups)return c;
  c->planes=calloc(pixels,c->groups);
  if(!c->planes){free(c);return NULL;}
  /* All coordinates are integer rationals: source-pixel edges have units of
     destination width/height. No fixed sampling grid can miss a thin stroke. */
  uint64_t area=(uint64_t)crop_width*crop_height;
  for(int y=0;y<height;y++)for(int x=0;x<width;x++) {
    int64_t left=(int64_t)x*crop_width,right=(int64_t)(x+1)*crop_width;
    int64_t top=(int64_t)y*crop_height,bottom=(int64_t)(y+1)*crop_height;
    uint64_t sum[NP_COVERAGE_GROUPS]={0};
    int y0=(int)(top/height),y1=(int)((bottom+height-1)/height);
    int x0=(int)(left/width),x1=(int)((right+width-1)/width);
    for(int sy=y0;sy<y1;sy++)for(int sx=x0;sx<x1;sx++) {
      int64_t iy=(int64_t)crop_y+sy,ix=(int64_t)crop_x+sx;
      if(ix<0 || iy<0 || ix>=source_width || iy>=source_height)continue;
      uint32_t pixel=source[(size_t)iy*source_width+(size_t)ix];
      if(!(pixel>>24))continue;
      size_t g=0;while(g<c->groups && palette[g]!=(pixel&0xffffff))g++;
      if(g==c->groups)continue;
      uint64_t wx=(uint64_t)(low(right,(int64_t)(sx+1)*width)-high(left,(int64_t)sx*width));
      uint64_t wy=(uint64_t)(low(bottom,(int64_t)(sy+1)*height)-high(top,(int64_t)sy*height));
      sum[g]+=wx*wy*(pixel>>24);
    }
    for(size_t g=0;g<c->groups;g++)
      c->planes[g*pixels+(size_t)y*width+x]=(uint8_t)((sum[g]+area/2)/area);
  }
  return c;
}
np_segment_coverage *np_segment_coverage_create_alpha(
    const uint32_t *source, int source_width, int source_height,
    int cell_width, int cell_height, int width, int height,
    const uint32_t *bits, size_t count) {
  if (!source || !bits || !count || count > NP_COVERAGE_GROUPS ||
      cell_width < 1 || cell_width > 512 || cell_height < 1 || cell_height > 512 ||
      source_width != cell_width || source_height != cell_height * (int)count ||
      width < 1 || width > 512 || height < 1 || height > 512)
    return NULL;

  np_segment_coverage *cache = calloc(1, sizeof *cache);
  if (!cache) return NULL;
  cache->width = cache->plane_width = width;
  cache->height = cache->plane_height = height;
  cache->groups = count;
  memcpy(cache->bits, bits, count * sizeof *bits);
  size_t area = (size_t)width * height;
  size_t cell_area = (size_t)cell_width * cell_height;
  cache->planes = malloc(area * count);
  if (!cache->planes) {
    np_segment_coverage_free(cache);
    return NULL;
  }
  if (width == cell_width && height == cell_height) {
    for (size_t i = 0; i < area * count; ++i)
      cache->planes[i] = source[i] >> 24;
    return cache;
  }

  /* Area-filter each plane independently when Magnify changes the cell. */
  for (size_t i = 0; i < count; ++i) {
    const uint32_t *cell = source + i * cell_area;
    uint8_t *plane = cache->planes + i * area;
    for (int y = 0; y < height; ++y) {
      int top = y * cell_height, bottom = top + cell_height;
      for (int x = 0; x < width; ++x) {
        int left = x * cell_width, right = left + cell_width;
        uint32_t sum = 0;
        for (int sy = top / height; sy * height < bottom; ++sy) {
          int wy = low(bottom, (sy + 1) * height) - high(top, sy * height);
          for (int sx = left / width; sx * width < right; ++sx) {
            int wx = low(right, (sx + 1) * width) - high(left, sx * width);
            sum += (cell[sy * cell_width + sx] >> 24) * wx * wy;
          }
        }
        plane[y * width + x] = (sum + cell_area / 2) / cell_area;
      }
    }
  }
  return cache;
}
np_segment_coverage *np_segment_coverage_create_rects(
    const int *rect,const uint32_t *bits,size_t count,
    int design_width,int design_height,int width,int height) {
  if(!rect || !bits || !count || count>NP_COVERAGE_GROUPS ||
     design_width<=0 || design_height<=0 || design_width>4096 || design_height>4096 ||
     width<=0 || height<=0 || width>512 || height>512)return NULL;
  np_segment_coverage *c=calloc(1,sizeof *c);if(!c)return NULL;
  c->width=c->plane_width=width;c->height=c->plane_height=height;c->groups=count;
  for(size_t i=0;i<count;i++) {
    int64_t right=((int64_t)rect[4*i]+rect[4*i+2])*width,bottom=((int64_t)rect[4*i+1]+rect[4*i+3])*height;
    c->plane_width=(int)high(c->plane_width,low((right+design_width-1)/design_width,512));
    c->plane_height=(int)high(c->plane_height,low((bottom+design_height-1)/design_height,512));
  }
  size_t pixels=(size_t)c->plane_width*c->plane_height;
  c->planes=calloc(pixels,count);
  if(!c->planes){free(c);return NULL;}
  /* Exact overlap area in units of 1/(width*height) of a design pixel. */
  uint64_t area=(uint64_t)design_width*design_height;
  for(size_t g=0;g<count;g++) {
    c->bits[g]=bits[g];
    int64_t rx=rect[4*g],ry=rect[4*g+1],rw=rect[4*g+2],rh=rect[4*g+3];
    for(int y=0;y<c->plane_height;y++)for(int x=0;x<c->plane_width;x++) {
      int64_t left=(int64_t)x*design_width,right=(int64_t)(x+1)*design_width;
      int64_t top=(int64_t)y*design_height,bottom=(int64_t)(y+1)*design_height;
      int64_t ox=low(right,(rx+rw)*width)-high(left,rx*width);
      int64_t oy=low(bottom,(ry+rh)*height)-high(top,ry*height);
      if(ox<=0 || oy<=0)continue;
      uint64_t v=((uint64_t)ox*oy*255+area/2)/area;
      c->planes[g*pixels+(size_t)y*c->plane_width+x]=(uint8_t)(v>255?255:v);
    }
  }
  return c;
}
void np_segment_coverage_free(np_segment_coverage *c){if(c){free(c->planes);free(c);}}
size_t np_segment_coverage_bytes(const np_segment_coverage *c) {
  return c?sizeof *c+(size_t)c->plane_width*c->plane_height*c->groups:0;
}
void np_segment_coverage_mask(const np_segment_coverage *c,uint32_t active,uint8_t *out) {
  if(!c || !out)return;
  size_t pixels=(size_t)c->width*c->height;
  memset(out,0,pixels);
  for(size_t g=0;g<c->groups;g++)if(c->bits[g]&active) {
    const uint8_t *plane=c->planes+g*c->plane_width*c->plane_height;
    for(size_t p=0;p<pixels;p++) {
      unsigned value=out[p]+plane[p/c->width*c->plane_width+p%c->width];out[p]=value>255?255:(uint8_t)value;
    }
  }
}
uint32_t np_segment_coverage_blend(uint32_t bg,uint32_t fg,uint8_t coverage) {
  uint32_t out=0xff000000;
  for(unsigned shift=0;shift<24;shift+=8) {
    unsigned a=(bg>>shift)&255,b=(fg>>shift)&255;
    out|=((a*(255-coverage)+b*coverage+127)/255)<<shift;
  }
  return out;
}

void np_segment_coverage_size(const np_segment_coverage *c, int *width, int *height) {
  *width = c ? c->width : 0;
  *height = c ? c->height : 0;
}

bool np_segment_coverage_bounds(const np_segment_coverage *c, uint32_t active, int box[4]) {
  if (!c)
    return false;
  size_t count = (size_t)c->plane_width * c->plane_height;
  box[0] = c->width, box[1] = c->height, box[2] = box[3] = 0;
  for (size_t g = 0; g < c->groups; g++) {
    if (!(c->bits[g] & active))
      continue;
    for (size_t p = 0; p < count; p++)
      if (c->planes[g * count + p] >= 128) {
        int x = (int)(p % c->plane_width), y = (int)(p / c->plane_width);
        if (x >= c->width || y >= c->height) continue;
        if (x < box[0]) box[0] = x;
        if (y < box[1]) box[1] = y;
        if (x >= box[2]) box[2] = x + 1;
        if (y >= box[3]) box[3] = y + 1;
      }
  }
  return box[2] > box[0];
}

void np_segment_coverage_draw(const np_segment_coverage *c,uint32_t active,
                             uint32_t *pixels,int width,int height,int64_t x,int64_t y,
                             uint32_t foreground) {
  if(!c || !pixels || width<=0 || height<=0)return;
  if(x>=width || y>=height || x<=-(int64_t)c->plane_width || y<=-(int64_t)c->plane_height)return;
  const uint8_t *planes[NP_COVERAGE_GROUPS];size_t n=0;
  size_t count=(size_t)c->plane_width*c->plane_height;
  for(size_t g=0;g<c->groups;g++)if(c->bits[g]&active)planes[n++]=c->planes+g*count;
  if(!n)return;
  for(int cy=0;cy<c->plane_height;cy++) {
    int64_t dy=(int64_t)y+cy;if(dy<0 || dy>=height)continue;
    for(int cx=0;cx<c->plane_width;cx++) {
      int64_t dx=(int64_t)x+cx;if(dx<0 || dx>=width)continue;
      size_t p=(size_t)cy*c->plane_width+cx;unsigned coverage=0;
      for(size_t i=0;i<n;i++)coverage+=planes[i][p];
      if(coverage) {
        uint32_t *dst=&pixels[(size_t)dy*width+(size_t)dx];
        *dst=np_segment_coverage_blend(*dst,foreground,coverage>255?255:(uint8_t)coverage);
      }
    }
  }
}
