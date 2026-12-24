/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdio.h>
#include <string.h>
#define CHECK(c) do{if(!(c)){fprintf(stderr,"line %d: %s\n",__LINE__,#c);return 1;}}while(0)
static void host(np_app*a,int k){np_key(a,k,true);sim_advance(a->sim,1000);np_key(a,k,false);sim_advance(a->sim,30000);}
static uint64_t last_pixels(np_app*a){
 kml_t*k=a->kml;int x=k->display_offset.x+k->digit_offset.x+13*k->digit_size.width,y=k->display_offset.y+k->digit_offset.y;
 uint64_t h=1469598103934665603ULL;
 for(int j=0;j<k->digit_size.height;j++)for(int i=0;i<k->digit_size.width;i++){h^=a->pixels[(y+j)*a->width+x+i];h*=1099511628211ULL;}
 return h;
}
int main(int argc,char**argv){
 CHECK(argc==2);
 for(int negative=0;negative<2;negative++){
  np_app*a=np_open(argv[1]);CHECK(a);CHECK(!strcmp(a->kml->model,"19c"));
  kml_t*k=a->kml;
  CHECK(k->digit_offset.x+14*k->digit_size.width<=k->display_size.width);
  CHECK(k->digit_offset.y+k->digit_size.height<=k->display_size.height);
  CHECK(k->display_offset.x+k->display_size.width<=a->width);
  CHECK(k->display_offset.y+k->display_size.height<=a->height);
  sim_advance(a->sim,100000);host(a,'1');host(a,'e');if(negative)host(a,'c');host(a,'2');host(a,'3');
  char compact[64];int n=0;const char*t=np_display_text(a);for(;*t;t++)if(*t!=' ')compact[n++]=*t;compact[n]=0;
  CHECK(!strcmp(compact,negative?"1.-23":"1.23"));
  CHECK(a->display[13]==0x4f); /* independent seven-segment digit 3 */
  a->dirty=true;CHECK(np_render(a));uint64_t rendered=last_pixels(a);
  segment_bitmap_t saved=a->display[13];a->display[13]=0;a->dirty=true;CHECK(np_render(a));
  CHECK(rendered!=last_pixels(a));a->display[13]=saved;
  np_close(a);
 }
 puts("PASS HP19C +23/-23 exponent Copy text, rendered last digit and geometry");return 0;
}
