/* SPDX-License-Identifier: GPL-2.0-or-later
   Developer-only visual oracle: source assets and live firmware display states,
   plus all-on/off and alternating/neighbor patterns. No production app changes. */
#include "app.h"
#include "platform.h"
#include "segment_coverage.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static uint32_t rgb(color_t *c,uint32_t fallback) {
  return c?0xff000000u|(uint32_t)c->r<<16|(uint32_t)c->g<<8|c->b:fallback;
}
static void ppm(const char *dir,const char *model,const char *pattern,const char *kind,
                uint32_t *pixels,int w,int h) {
  char path[4096];snprintf(path,sizeof path,"%s/%s-%s-%s.ppm",dir,model,pattern,kind);
  FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n%d %d\n255\n",w,h);
  for(size_t i=0;i<(size_t)w*h;i++) {unsigned char p[]={pixels[i]>>16,pixels[i]>>8,pixels[i]};assert(fwrite(p,1,3,f)==3);}
  assert(!fclose(f));
}
static np_segment_coverage *create(np_app *a,int scale) {
  kml_t *k=a->kml;uint32_t colors[17],bits[17];size_t n=0;
  for(int i=0;i<KML_MAX_SEGMENT;i++)if(k->segment[i]) {
    colors[n]=rgb(&k->segment[i]->color,0)&0xffffff;bits[n++]=1u<<i;
  }
  return np_segment_coverage_create(a->segments,a->sw,a->sh,k->segment_image_offset.x,
    k->segment_image_offset.y,k->segment_image_size.width,k->segment_image_size.height,
    k->digit_size.width*scale,k->digit_size.height*scale,colors,bits,n);
}
static void render(np_app *a,np_segment_coverage *c,uint32_t *out,int scale) {
  kml_t *k=a->kml;int w=k->display_size.width*scale,h=k->display_size.height*scale;
  uint32_t bg=rgb(k->display_color[0],0xffa5af91),fg=rgb(k->display_color[2],0xff000000);
  for(size_t i=0;i<(size_t)w*h;i++)out[i]=bg;
  for(int d=0;d<k->display_digits && d<15;d++) {
    if(c)np_segment_coverage_draw(c,(uint32_t)a->display[d],out,w,h,
       (k->digit_offset.x+d*k->digit_size.width)*scale,k->digit_offset.y*scale,fg);
    else for(int y=0;y<k->digit_size.height;y++)for(int x=0;x<k->digit_size.width;x++)
      if(a->segment_masks[y*k->digit_size.width+x]&a->display[d]) {
        int dx=k->digit_offset.x+d*k->digit_size.width+x,dy=k->digit_offset.y+y;
        if(dx>=0 && dy>=0 && dx<w && dy<h)out[dy*w+dx]=fg;
      }
    kml_annunciator_t *an=k->annunciator[d];
    if(an && (a->display[d]&SEGMENT_ANN))for(int y=0;y<an->size.height;y++)for(int x=0;x<an->size.width;x++) {
      int sx=an->offset.x+x,sy=an->offset.y+y;
      if(sx<0 || sy<0 || sx>=a->aw || sy>=a->ah)continue;
      uint32_t p=a->ann[sy*a->aw+sx];
      if((p>>24)<=128 || (p&0xffffff)>=0x808080)continue;
      for(int yy=0;yy<scale;yy++)for(int xx=0;xx<scale;xx++) {
        int dx=sx*scale+xx,dy=sy*scale+yy;
        if(dx>=0 && dy>=0 && dx<w && dy<h)out[dy*w+dx]=fg;
      }
    }
  }
}
int main(int argc,char **argv) {
  assert(argc>=3);
  for(int arg=2;arg<argc;arg++) {
    np_app *a=np_open(argv[arg]);if(!a){fprintf(stderr,"Open failed: %s: %s\n",argv[arg],np_open_error());return 1;}kml_t *k=a->kml;
    sim_advance(a->sim,500000);
    if(calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_VOYAGER) {
      sim_key(a->sim,41,true);sim_advance(a->sim,20000);
      sim_key(a->sim,41,false);sim_advance(a->sim,100000);
      const int keys[]={8,'1','2','3','4','5','6','7','8','9'};
      for(size_t i=0;i<sizeof keys/sizeof *keys;i++) {
        np_key(a,keys[i],true);sim_advance(a->sim,1000);
        np_key(a,keys[i],false);sim_advance(a->sim,20000);
      }
    }
    np_render(a);
    segment_bitmap_t live[15];memcpy(live,a->display,sizeof live);
    int w=k->display_size.width,h=k->display_size.height;
    uint32_t *old=malloc((size_t)w*h*4),*aa=malloc((size_t)w*h*4),*large=malloc((size_t)w*h*16);
    assert(old && aa && large);
    clock_t begin=clock();np_segment_coverage *c=create(a,1);assert(c);
    double build=1000.0*(clock()-begin)/CLOCKS_PER_SEC;
    np_segment_coverage *c2=create(a,2);assert(c2);
    const char *patterns[]={"firmware","all-on","alternating","neighbors","off"};
    for(int pattern=0;pattern<5;pattern++) {
      for(int d=0;d<15;d++)a->display[d]=pattern==0?live[d]:pattern==1?UINT32_MAX:
        pattern==2?(d%2?0:UINT32_MAX):pattern==3?(d%3==0?1:d%3==1?2:3):0;
      a->dirty=true;np_render(a);
      render(a,NULL,old,1);render(a,c,aa,1);render(a,c2,large,2);
      /* Actual production pixels must agree with the separate cache compositor. */
      for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
        int sx=k->display_offset.x+x,sy=k->display_offset.y+y;
        if(sx>=0 && sy>=0 && sx<a->width && sy<a->height)
          assert(aa[y*w+x]==a->pixels[sy*a->width+sx]);
      }
      if(pattern==4)assert(!memcmp(old,aa,(size_t)w*h*4));
      ppm(argv[1],k->model,patterns[pattern],"point",old,w,h);
      ppm(argv[1],k->model,patterns[pattern],"coverage",aa,w,h);
      ppm(argv[1],k->model,patterns[pattern],"direct2x",large,w*2,h*2);
    }
    for(int d=0;d<15;d++)a->display[d]=UINT32_MAX;
    begin=clock();for(int i=0;i<2000;i++)render(a,c,aa,1);
    double render_us=1e6*(clock()-begin)/CLOCKS_PER_SEC/2000;
    printf("%s bytes=%zu build_ms=%.3f render_us=%.3f (%dx%d digit, %d digits)\n",k->model,
      np_segment_coverage_bytes(c),build,render_us,k->digit_size.width,k->digit_size.height,k->display_digits);
    free(old);free(aa);free(large);np_segment_coverage_free(c);np_segment_coverage_free(c2);np_close(a);
  }
}
