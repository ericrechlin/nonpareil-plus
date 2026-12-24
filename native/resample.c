/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "resample.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif
#define NP_RESAMPLE_LIMIT 16384
#define NP_RESAMPLE_BYTES (256u*1024u*1024u)
static void *array(size_t n,size_t size) {
  if(!n||size>NP_RESAMPLE_BYTES/n)return NULL;
  return malloc(n*size);
}
static double kernel(double x) {
  x=fabs(x);if(x<1e-12)return 1;if(x>=3)return 0;
  const double pi=3.14159265358979323846;
  return sin(pi*x)*sin(pi*x/3)/(pi*pi*x*x/3);
}
void np_resample_axis_free(np_resample_axis *a) {
  if(!a)return;free(a->indices);free(a->weights);memset(a,0,sizeof *a);
}
static bool axis_range(np_resample_axis *out,int source,int numerator,int denominator,int first,int count) {
  double scale=fmax(1.0,(double)numerator/denominator),radius=3*scale;
  bool identity=numerator==denominator;
  int taps=identity?1:(int)ceil(2*radius);
  np_resample_axis a={source,count,taps,NULL,NULL};size_t n=(size_t)count*taps;
  a.indices=array(n,sizeof *a.indices);a.weights=array(n,sizeof *a.weights);
  if(!a.indices||!a.weights){np_resample_axis_free(&a);return false;}
  for(int x=0;x<count;x++) {
    double center=((double)first+x+.5)*numerator/denominator-.5;
    int start=identity?first+x:(int)ceil(center-radius);
    double sum=0;
    for(int j=0;j<taps;j++) {
      int sx=start+j;size_t at=(size_t)x*taps+j;
      a.indices[at]=sx<0?0:sx>=source?source-1:sx;
      double weight=identity?1:kernel((sx-center)/scale);
      a.weights[at]=(float)weight;sum+=weight;
    }
    if(fabs(sum)<1e-12){np_resample_axis_free(&a);return false;}
    for(int j=0;j<taps;j++)a.weights[(size_t)x*taps+j]/=(float)sum;
  }
  *out=a;return true;
}
bool np_resample_axis_init(np_resample_axis *out,int source,int destination) {
  if(!out||source<1||destination<1||source>NP_RESAMPLE_LIMIT||destination>NP_RESAMPLE_LIMIT)return false;
  /* General image scaling uses Lanczos even for integer enlargements. */
  return axis_range(out,source,source,destination,0,destination);
}
struct np_resample_impl {
  const uint32_t *source;uint64_t revision;
  int width,height,out_width,out_height;
  np_resample_options options;
  np_resample_axis x,y;
  uint32_t *pixels,*previous;
  float *tmp,*row;
  size_t translucent;
};
void np_resample_free(np_resample_cache *cache) {
  if(!cache)return;
  if(cache->impl){
    np_resample_axis_free(&cache->impl->x);np_resample_axis_free(&cache->impl->y);
    free(cache->impl->pixels);free(cache->impl->previous);
    free(cache->impl->tmp);free(cache->impl->row);free(cache->impl);
  }
  cache->impl=NULL;
}
static float clamp(float v,float top){return v<0?0:v>top?top:v;}
static unsigned byte(float v){return (unsigned)(clamp(v,255)+.5f);}
static bool same_options(np_resample_options a,np_resample_options b) {
  return a.color_key==b.color_key&&a.flatten==b.flatten&&a.key==b.key&&a.background==b.background;
}
/* Inclusive source bounds -> half-open output bounds. Include zero-weight taps
 * too: conservative expansion is cheap and avoids floating-point assumptions. */
static void affected(const np_resample_axis *a,int low,int high,int *first,int *end) {
  *first=a->destination;*end=0;
  for(int x=0;x<a->destination;x++)for(int k=0;k<a->taps;k++) {
    int i=a->indices[(size_t)x*a->taps+k];
    if(i>=low&&i<=high){if(x<*first)*first=x;*end=x+1;break;}
  }
}
static void render(np_resample_impl *p,const uint32_t *source,int left,int top,int right,int bottom,bool full) {
  int width=p->width,ow=p->out_width;
  if(width==ow&&p->height==p->out_height&&!p->options.color_key&&!p->options.flatten) {
    for(int y=top;y<=bottom;y++)memcpy(p->pixels+(size_t)y*ow+left,source+(size_t)y*width+left,(size_t)(right-left+1)*4);
    return;
  }
  int x0,x1,y0,y1;affected(&p->x,left,right,&x0,&x1);affected(&p->y,top,bottom,&y0,&y1);
  for(int y=top;y<=bottom;y++) {
    if(!full&&!memcmp(source+(size_t)y*width,p->previous+(size_t)y*width,(size_t)width*4))continue;
    /* Decode once per row instead of once per horizontal tap. Float channel
       lanes permit ordinary compiler SIMD, with identical full/dirty order. */
    for(int x=0;x<width;x++) {
      uint32_t v=source[(size_t)y*width+x];
      float a=p->options.color_key&&(v&0xffffff)==(p->options.key&0xffffff)?0:(float)(v>>24);
      for(int c=0;c<3;c++)p->row[x*4+c]=p->translucent?((v>>(8*c))&255)*(a/255.f):(float)((v>>(8*c))&255);
      p->row[x*4+3]=a;
    }
    for(int x=x0;x<x1;x++) {
      float sum[4]={0};size_t base=(size_t)x*p->x.taps;
#if defined(__SSE2__)
      __m128 accum=_mm_setzero_ps();
      if(p->x.taps==6) {
#define ADD_COLUMN(k) accum=_mm_add_ps(accum,_mm_mul_ps(_mm_loadu_ps(p->row+p->x.indices[base+k]*4),_mm_set1_ps(p->x.weights[base+k])))
        ADD_COLUMN(0);ADD_COLUMN(1);ADD_COLUMN(2);ADD_COLUMN(3);ADD_COLUMN(4);ADD_COLUMN(5);
#undef ADD_COLUMN
      } else for(int k=0;k<p->x.taps;k++)accum=_mm_add_ps(accum,_mm_mul_ps(_mm_loadu_ps(p->row+p->x.indices[base+k]*4),_mm_set1_ps(p->x.weights[base+k])));
      _mm_storeu_ps(sum,accum);
#else
      for(int k=0;k<p->x.taps;k++) {
        const float *v=p->row+p->x.indices[base+k]*4;float weight=p->x.weights[base+k];
        for(int c=0;c<4;c++)sum[c]+=v[c]*weight;
      }
#endif
      memcpy(p->tmp+((size_t)y*ow+x)*4,sum,sizeof sum);
    }
  }
  for(int y=y0;y<y1;y++) {
#if defined(__SSE2__)
    const float *rows[6];__m128 weights[6];
    if(p->y.taps==6)for(int k=0;k<6;k++) {
      rows[k]=p->tmp+(size_t)p->y.indices[(size_t)y*6+k]*ow*4;
      weights[k]=_mm_set1_ps(p->y.weights[(size_t)y*6+k]);
    }
#endif
    for(int x=x0;x<x1;x++) {
    float sum[4]={0};size_t base=(size_t)y*p->y.taps;
#if defined(__SSE2__)
    __m128 accum=_mm_setzero_ps();
    if(p->y.taps==6) {
#define ADD_ROW(k) accum=_mm_add_ps(accum,_mm_mul_ps(_mm_loadu_ps(rows[k]+x*4),weights[k]))
      ADD_ROW(0);ADD_ROW(1);ADD_ROW(2);ADD_ROW(3);ADD_ROW(4);ADD_ROW(5);
#undef ADD_ROW
    } else for(int k=0;k<p->y.taps;k++) {
      const float *v=p->tmp+((size_t)p->y.indices[base+k]*ow+x)*4;
      accum=_mm_add_ps(accum,_mm_mul_ps(_mm_loadu_ps(v),_mm_set1_ps(p->y.weights[base+k])));
    }
    _mm_storeu_ps(sum,accum);
#else
    for(int k=0;k<p->y.taps;k++) {
      const float *v=p->tmp+((size_t)p->y.indices[base+k]*ow+x)*4;float weight=p->y.weights[base+k];
      for(int c=0;c<4;c++)sum[c]+=v[c]*weight;
    }
#endif
    if(!p->translucent) {
#if defined(__SSE2__)
      __m128i ints=_mm_cvttps_epi32(_mm_add_ps(_mm_loadu_ps(sum),_mm_set1_ps(.5f)));
      ints=_mm_packs_epi32(ints,ints);ints=_mm_packus_epi16(ints,ints);
      p->pixels[(size_t)y*ow+x]=0xff000000|((uint32_t)_mm_cvtsi128_si32(ints)&0xffffff);
#else
      p->pixels[(size_t)y*ow+x]=0xff000000|byte(sum[0])|(byte(sum[1])<<8)|(byte(sum[2])<<16);
#endif
      continue;
    }
    float a=clamp(sum[3],255);uint32_t pixel=p->options.flatten?0xff000000:byte(a)<<24;
#if defined(__SSE2__)
    /* Four channel clamps/conversions in parallel; SSE2 is baseline on Win64.
       The scalar fallback uses the same float operation and summation order. */
    __m128 channels=_mm_min_ps(_mm_max_ps(_mm_loadu_ps(sum),_mm_setzero_ps()),_mm_set1_ps(a));
    if(p->options.flatten) {
      uint32_t bg=p->options.background;
      __m128 background=_mm_set_ps(0,(float)((bg>>16)&255),(float)((bg>>8)&255),(float)(bg&255));
      channels=_mm_add_ps(channels,_mm_mul_ps(background,_mm_set1_ps(1-a/255.f)));
    } else channels=_mm_mul_ps(channels,_mm_set1_ps(a>1e-8f?255.f/a:0));
    channels=_mm_min_ps(_mm_max_ps(channels,_mm_setzero_ps()),_mm_set1_ps(255));
    __m128i ints=_mm_cvttps_epi32(_mm_add_ps(channels,_mm_set1_ps(.5f)));
    ints=_mm_packs_epi32(ints,ints);ints=_mm_packus_epi16(ints,ints);
    pixel|=(uint32_t)_mm_cvtsi128_si32(ints)&0xffffff;
#else
    for(int c=0;c<3;c++) {
      float channel=clamp(sum[c],a);
      if(p->options.flatten)channel+=((p->options.background>>(8*c))&255)*(1-a/255.f);
      else channel*=a>1e-8f?255.f/a:0;
      pixel|=byte(channel)<<(8*c);
    }
#endif
    p->pixels[(size_t)y*ow+x]=pixel;
    }
  }
}
static bool translucent(uint32_t v,np_resample_options options) {
  return (v>>24)!=255||(options.color_key&&(v&0xffffff)==(options.key&0xffffff));
}
const uint32_t *np_resample_get(np_resample_cache *cache,const uint32_t *source,
 int width,int height,uint64_t revision,int ow,int oh,np_resample_options options) {
  if(!cache||!source||width<1||height<1||ow<1||oh<1||width>NP_RESAMPLE_LIMIT||height>NP_RESAMPLE_LIMIT||ow>NP_RESAMPLE_LIMIT||oh>NP_RESAMPLE_LIMIT)return NULL;
  np_resample_impl *old=cache->impl;
  bool shape=old&&old->width==width&&old->height==height&&old->out_width==ow&&old->out_height==oh;
  if(shape&&same_options(old->options,options)) {
    if(old->source==source&&old->revision==revision)return old->pixels;
    int left=width,right=-1,top=height,bottom=-1;size_t count=old->translucent;
    for(int y=0;y<height;y++) {
      const uint32_t *s=source+(size_t)y*width,*prev=old->previous+(size_t)y*width;
      if(!memcmp(s,prev,(size_t)width*4))continue;
      if(y<top)top=y;bottom=y;
      int l=0,r=width-1;while(l<width&&s[l]==prev[l])l++;while(r>l&&s[r]==prev[r])r--;
      if(l<left)left=l;if(r>right)right=r;
      for(int x=l;x<=r;x++){count-=translucent(prev[x],options);count+=translucent(s[x],options);}
    }
    if(right>=left) {
      bool opacity_changed=(!count)!=(!old->translucent);old->translucent=count;
      bool full=opacity_changed||(size_t)(right-left+1)*(bottom-top+1)>(size_t)width*height/2;
      if(full){left=top=0;right=width-1;bottom=height-1;}
      render(old,source,left,top,right,bottom,full);
      for(int y=top;y<=bottom;y++)memcpy(old->previous+(size_t)y*width+left,source+(size_t)y*width+left,(size_t)(right-left+1)*4);
      cache->builds++;
    }
    old->source=source;old->revision=revision;return old->pixels;
  }
  np_resample_impl *p=calloc(1,sizeof *p);if(!p)return NULL;
  p->width=width;p->height=height;p->out_width=ow;p->out_height=oh;p->source=source;p->revision=revision;p->options=options;
  p->pixels=array((size_t)ow*oh,sizeof *p->pixels);
  p->previous=array((size_t)width*height,sizeof *p->previous);
  p->tmp=array((size_t)ow*height,4*sizeof *p->tmp);p->row=array(width,4*sizeof *p->row);
  if(!p->pixels||!p->previous||!p->tmp||!p->row||
     !np_resample_axis_init(&p->x,width,ow)||!np_resample_axis_init(&p->y,height,oh)) {
    np_resample_cache failed={p,0};np_resample_free(&failed);return NULL;
  }
  for(size_t i=0;i<(size_t)width*height;i++)p->translucent+=translucent(source[i],options);
  render(p,source,0,0,width-1,height-1,true);memcpy(p->previous,source,(size_t)width*height*4);
  np_resample_free(cache);cache->impl=p;cache->builds++;return p->pixels;
}

bool np_resample_paper(const uint32_t *dots,int columns,int rows,
                       uint32_t *pixels,int width,int first,int height) {
  if(!dots||!pixels||columns<1||columns>NP_RESAMPLE_LIMIT||rows<1||rows>NP_RESAMPLE_LIMIT||
     width<1||width>NP_RESAMPLE_LIMIT||first<0||height<1||height>NP_RESAMPLE_LIMIT)
    return false;
  double pitch=(double)width/columns;
  if(first>(int)lround(rows*pitch)-height)return false;
  if(width%columns==0) {
    int scale=width/columns;
    for(int y=0;y<height;y++) {
      const uint32_t *row=dots+(size_t)((first+y)/scale)*columns;
      uint32_t *dest=pixels+(size_t)y*width;
      for(int x=0;x<columns;x++)
        for(int n=0;n<scale;n++)*dest++=row[x];
    }
    return true;
  }
  /* Filter down from the next integral dot pitch, as with Emu Web's
     Real Printer. Map the taps back to the original dots, so even a long
     roll at high zoom never needs the expanded bitmap in memory. */
  int scale=(width+columns-1)/columns;
  int expanded_width=columns*scale;
  np_resample_axis x={0},y={0};
  float *horizontal=NULL;
  if(!axis_range(&x,expanded_width,expanded_width,width,0,width)||
     !axis_range(&y,rows*scale,expanded_width,width,first,height))goto done;
  for(size_t i=0;i<(size_t)width*x.taps;i++)x.indices[i]/=scale;
  for(size_t i=0;i<(size_t)height*y.taps;i++)y.indices[i]/=scale;
  /* Taps are monotonic. Filter only the source rows this viewport can see. */
  int lo=y.indices[0],hi=y.indices[(size_t)height*y.taps-1];
  horizontal=array((size_t)(hi-lo+1)*width,sizeof *horizontal);
  if(!horizontal)goto done;
  for(int row=lo;row<=hi;row++)
    for(int col=0;col<width;col++) {
      size_t tap=(size_t)col*x.taps;
      float sum=0;
      for(int k=0;k<x.taps;k++)
        sum+=(dots[(size_t)row*columns+x.indices[tap+k]]&255)*x.weights[tap+k];
      horizontal[(size_t)(row-lo)*width+col]=sum;
    }
  for(int row=0;row<height;row++)
    for(int col=0;col<width;col++) {
      size_t tap=(size_t)row*y.taps;
      float sum=0;
      for(int k=0;k<y.taps;k++)
        sum+=horizontal[(size_t)(y.indices[tap+k]-lo)*width+col]*y.weights[tap+k];
      pixels[(size_t)row*width+col]=0xff000000u|byte(sum)*0x010101u;
    }
done:
  np_resample_axis_free(&x);
  np_resample_axis_free(&y);
  bool ok=horizontal!=NULL;
  free(horizontal);
  return ok;
}
