/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool regular_file(const char *path) {
  struct stat s;
  return !stat(path, &s) && S_ISREG(s.st_mode);
}
static bool rect_inside(np_app *a) {
  kml_t *k=a->kml;
  return k->display_offset.x>=0 && k->display_offset.y>=0 &&
         k->display_size.width>0 && k->display_size.height>0 &&
         k->display_offset.x<=a->width-k->display_size.width &&
         k->display_offset.y<=a->height-k->display_size.height;
}
static bool ann_ink(np_app *a,int x,int y) {
  if(x<0 || y<0 || x>=a->aw || y>=a->ah)return false;
  uint32_t c=a->ann[y*a->aw+x];
  return (c>>24)>128 && (c&0xffffff)<0x808080;
}
static bool compare(const char *id,np_app *a,np_app *b) {
  kml_t *x=a->kml,*y=b->kml;
  int scale=(!strcmp(id,"41c")||!strcmp(id,"41cv")||!strcmp(id,"41cx"))?2:1;
  if(x->display_size.width*scale!=y->display_size.width ||
     x->display_size.height*scale!=y->display_size.height ||
     x->display_digits!=y->display_digits ||
     x->digit_size.width*scale!=y->digit_size.width || x->digit_size.height*scale!=y->digit_size.height ||
     x->digit_offset.x*scale!=y->digit_offset.x || x->digit_offset.y*scale!=y->digit_offset.y ||
     !rect_inside(a) || !rect_inside(b)) {
    fprintf(stderr,"%s: display geometry differs or clips outside canvas\n",id);return false;
  }
  bool ok=true;
  for(int row=0;row<y->digit_size.height;row+=scale)for(int col=0;col<y->digit_size.width;col+=scale)
    if(a->segment_masks[(row/scale)*x->digit_size.width+col/scale]!=
       b->segment_masks[row*y->digit_size.width+col]) {
      fprintf(stderr,"%s: scaled segment masks differ\n",id);return false;
    }
  bool ann_ok=true;
  for(int d=0;d<KML_MAX_ANNUNCIATOR;d++) {
    kml_annunciator_t *p=x->annunciator[d],*q=y->annunciator[d];
    if(!!p!=!!q){ann_ok=false;continue;}
    if(!p)continue;
    if(p->size.width*scale!=q->size.width || p->size.height*scale!=q->size.height ||
       p->offset.x*scale!=q->offset.x || p->offset.y*scale!=q->offset.y){ann_ok=false;continue;}
    for(int row=0;row<q->size.height;row++)for(int col=0;col<q->size.width;col++)
      if(ann_ink(a,p->offset.x+col/scale,p->offset.y+row/scale)!=ann_ink(b,q->offset.x+col,q->offset.y+row))ann_ok=false;
  }
  if(!ann_ok){fprintf(stderr,"%s: annunciator geometry/ink masks differ\n",id);ok=false;}
  // Blank, each segment bit including ANN, all lit, varied digits, then
  // each annunciator individually. These are rendered by the real frontend.
  for(int pattern=0;pattern<36;pattern++) {
    memset(a->display,0,sizeof a->display);memset(b->display,0,sizeof b->display);
    for(int d=0;d<15;d++) {
      segment_bitmap_t bits=0;
      if(pattern>=1 && pattern<=18)bits=UINT32_C(1)<<(pattern-1);
      else if(pattern==19)bits=UINT32_C(0x3ffff);
      else if(pattern==20)bits=(d&1)?UINT32_C(0x15555):UINT32_C(0x2aaaa);
      else if(pattern>=21 && d==pattern-21)bits=SEGMENT_ANN;
      a->display[d]=b->display[d]=bits;
    }
    a->dirty=b->dirty=true;
    if(!np_render(a)||!np_render(b)){fprintf(stderr,"%s: render failed\n",id);return false;}
    for(int row=0;row<x->display_size.height;row++) {
      const uint32_t *ap=a->pixels+(x->display_offset.y+row)*a->width+x->display_offset.x;
      const uint32_t *bp=b->pixels+(y->display_offset.y+row*scale)*b->width+y->display_offset.x;
      if(scale==2) {
        // Compare area-averaged rendered coverage. The larger glyph is sampled
        // afresh by the native antialiaser, so its edge pixels are not a bitmap zoom.
        for(int col=0;col<x->display_size.width;col++)for(int channel=0;channel<3;channel++) {
          unsigned sum=0;
          for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
            sum+=(bp[dy*b->width+col*2+dx]>>(channel*8))&255;
          int delta=(int)(sum/4)-(int)((ap[col]>>(channel*8))&255);
          if(abs(delta)>64) {
            fprintf(stderr,"%s: scaled render coverage differs pattern=%d x=%d y=%d delta=%d\n",id,pattern,col,row,delta);
            return false;
          }
        }
      } else if(memcmp(ap,bp,(size_t)x->display_size.width*sizeof *ap)) {
        int col=0;while(col<x->display_size.width&&ap[col]==bp[col])col++;
        fprintf(stderr,"%s: rendered display differs pattern=%d x=%d y=%d stock=%08x variant=%08x\n",id,pattern,col,row,ap[col],bp[col]);
        return false;
      }
    }
  }
  return ok;
}
static bool overlap(int x,int y,int w,int h,int bx,int by,int bw,int bh) {
  return x<bx+bw && bx<x+w && y<by+bh && by<y+h;
}
static bool touch(const char *id,const char *path,np_app *a) {
  // This is geometry coverage, not a program consisting of five presses of
  // every calculator key. np_pointer's minimum-hold simulation honors STOP.
  sim_stop(a->sim);
  bool ok=true;
  for(int i=0;i<KML_MAX_BUTTON;i++) {
    kml_button_t *b=a->kml->button[i];
    if(!b || b->virtual || b->user_keycode==NP_NO_KEY)continue;
    int w=b->size.width,h=b->size.height;
    if(b->image_fn) {
      char image[4096];const char *slash=strrchr(path,'/');
      size_t prefix=slash?(size_t)(slash+1-path):0;
      if(prefix+strlen(b->image_fn)>=sizeof image)return false;
      memcpy(image,path,prefix);strcpy(image+prefix,b->image_fn);
      FILE *f=fopen(image,"rb");unsigned char header[24];
      bool valid=f&&fread(header,1,sizeof header,f)==sizeof header;
      if(f)fclose(f);
      if(!valid){fprintf(stderr,"%s: cannot inspect key image %s\n",id,image);ok=false;continue;}
      w=(int)((uint32_t)header[16]<<24|(uint32_t)header[17]<<16|(uint32_t)header[18]<<8|header[19]);
      h=(int)((uint32_t)header[20]<<24|(uint32_t)header[21]<<16|(uint32_t)header[22]<<8|header[23]);
      if(w!=b->size.width||h!=b->size.height) {
        fprintf(stderr,"%s: key %d image %dx%d differs from hitbox %dx%d\n",id,b->user_keycode,w,h,b->size.width,b->size.height);ok=false;
      }
    }
    if(w<2||h<2||b->offset.x<0||b->offset.y<0||
       b->offset.x>a->width-w||b->offset.y>a->height-h) {
      fprintf(stderr,"%s: key %d image outside canvas\n",id,b->user_keycode);ok=false;continue;
    }
    bool switch_overlap=false;
    for(int j=0;j<KML_MAX_SWITCH;j++) {
      kml_switch_t *sw=a->kml->kswitch[j];
      if(sw&&overlap(b->offset.x,b->offset.y,w,h,sw->offset.x,sw->offset.y,sw->size.width,sw->size.height)) {
        fprintf(stderr,"%s: key %d overlaps switch %d\n",id,b->user_keycode,j);ok=false;switch_overlap=true;
      }
    }
    if(switch_overlap)continue;
    int points[5][2]={{w/2,h/2},{1,1},{w-2,1},{1,h-2},{w-2,h-2}};
    for(unsigned j=0;j<5;j++) {
      int x=b->offset.x+points[j][0],y=b->offset.y+points[j][1];
      // PICK queues key events even with the ACT stopped. Start each independent
      // hit test with an empty controller FIFO; do not run arbitrary ROM keys.
      if(a->printer_chip && sim_get_chip_info(a->sim,a->printer_chip)->type==CHIP_WOODSTOCK_PICK)
        sim_event(a->sim,a->printer_chip,event_reset,0,0,NULL);
      np_pointer(a,x,y,true);bool hit=a->pressed==b->user_keycode;
      int actual=a->pressed;np_pointer(a,x,y,false);
      if(!hit||a->pressed!=NP_NO_KEY) {
        fprintf(stderr,"%s: visual key %d point %u (%d,%d) hit %d, release=%d\n",id,b->user_keycode,j,x,y,actual,a->pressed);ok=false;
      }
    }
  }
  return ok;
}
static kml_button_t *host_button(np_app *a,int key) {
  for(kml_scancode_t *s=a->kml->first_scancode;s;s=s->next) {
    if(s->scancode!=key && !(key==13 && (s->scancode==65293 || s->scancode==65421)))continue;
    for(kml_command_list_t *c=s->commands;c;c=c->next)
      if(c->cmd==KML_CMD_MAP && (!c->arg1 || c->arg1==s->scancode))
        for(int i=0;i<KML_MAX_BUTTON;i++)
          if(a->kml->button[i] && a->kml->button[i]->user_keycode==c->arg2)return a->kml->button[i];
  }
  return NULL;
}
static bool same_commands(kml_command_list_t *a,kml_command_list_t *b) {
  while(a&&b) {
    if(a->cmd!=b->cmd || a->arg1!=b->arg1 || a->arg2!=b->arg2 ||
       !same_commands(a->then_part,b->then_part) || !same_commands(a->else_part,b->else_part))return false;
    a=a->next;b=b->next;
  }
  return !a&&!b;
}
static bool keypad(const char *id,np_app *stock,np_app *variant) {
  kml_scancode_t *a=stock->kml->first_scancode,*b=variant->kml->first_scancode;
  for(;a&&b;a=a->next,b=b->next)
    if(a->scancode!=b->scancode || !same_commands(a->commands,b->commands)) {
      fprintf(stderr,"%s: host scancode mapping changed\n",id);return false;
    }
  if(a||b)return false;
  kml_button_t *digit[10];
  for(int d=0;d<10;d++) {
    digit[d]=host_button(variant,'0'+d);
    kml_button_t *old=host_button(stock,'0'+d);
    if(!digit[d]||!old||old->user_keycode!=digit[d]->user_keycode)return false;
  }
  for(int row=0;row<3;row++)for(int col=0;col<3;col++) {
    int d=7-3*row+col;
    if(digit[d]->offset.y!=digit[7-3*row]->offset.y ||
       digit[d]->offset.x!=digit[7+col]->offset.x ||
       (col && digit[d]->offset.x<=digit[d-1]->offset.x) ||
       (row && digit[d]->offset.y<=digit[d+3]->offset.y)) {
      fprintf(stderr,"%s: numeric keypad row/column scrambled at %d\n",id,d);return false;
    }
  }
  if(digit[0]->offset.y<=digit[1]->offset.y)return false;
  return true;
}
static bool pointer_math(const char *id,const char *path) {
  np_app *a=np_open(path);if(!a)return false;
  sim_advance(a->sim,100000);
  int keys[]={8,8,'2',13,'3','+'};
  for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++) {
    kml_button_t *b=host_button(a,keys[i]);
    if(!b && keys[i]==8)continue; /* Classic35 boots ready, no Backspace binding. */
    if(!b){fprintf(stderr,"%s: missing arithmetic host key %d\n",id,keys[i]);np_close(a);return false;}
    np_pointer(a,b->offset.x+b->size.width/2,b->offset.y+b->size.height/2,true);
    sim_advance(a->sim,2000);np_pointer(a,0,0,false);sim_advance(a->sim,8000);
  }
  const char *display=np_display_text(a);
  bool ok=strtod(display,NULL)==5.0;
  fprintf(stderr,"%s reflow pointer 2 ENTER 3 +: %s (%s)\n",id,display,ok?"PASS":"FAIL");
  np_close(a);return ok;
}
static bool write_preview(const char *directory,const char *id,np_app *a) {
  // A labeled all-segments test pattern makes display and annunciator geometry
  // visible in headless previews. This is not a claimed ROM calculation result.
  for(int d=0;d<15;d++)a->display[d]=UINT32_C(0x3ffff);
  a->dirty=true;
  char path[4096];int n=snprintf(path,sizeof path,"%s/%s.ppm",directory,id);
  if(n<0||(size_t)n>=sizeof path||!np_render(a))return false;
  FILE*f=fopen(path,"wb");if(!f)return false;
  bool ok=fprintf(f,"P6\n%d %d\n255\n",a->width,a->height)>0;
  for(int y=0;y<a->height;y++)for(int x=0;x<a->width;x++) {
    uint32_t c=a->pixels[y*a->width+x];unsigned char rgb[3]={c>>16,c>>8,c};
    if(fwrite(rgb,1,3,f)!=3)ok=false;
  }
  return fclose(f)==0&&ok;
}
int main(int argc,char **argv) {
  if(argc!=3&&argc!=4){fprintf(stderr,"usage: %s ASSET_ROOT EXPECTED_CANONICAL_COUNT [PREVIEW_DIRECTORY]\n",argv[0]);return 2;}
  char *end;errno=0;unsigned long expected=strtoul(argv[2],&end,10);
  if(errno||*end||expected==0||expected>1024)return 2;
  DIR *dir=opendir(argv[1]);if(!dir){perror(argv[1]);return 1;}
  unsigned seen=0,passed=0,failed=0;struct dirent *entry;
  while((entry=readdir(dir))) {
    if(entry->d_name[0]=='.')continue;
    char stock[4096],variant[4096];const char *id=entry->d_name;
    int n=snprintf(stock,sizeof stock,"%s/%s/%s.kml",argv[1],id,id);
    if(n<0||(size_t)n>=sizeof stock){failed++;continue;}
    if(!regular_file(stock))continue; // Canonical identity is directory/id.kml.
    seen++;
    np_app *a=np_open(stock);
    if(!a){fprintf(stderr,"%s: cannot open stock: %s\n",id,np_open_error());failed++;continue;}
    const char *orientation=a->width>a->height?"portrait":"landscape";
    n=snprintf(variant,sizeof variant,"%s/%s-%s/%s.kml",argv[1],id,orientation,id);
    if(n<0||(size_t)n>=sizeof variant||!regular_file(variant)) {
      fprintf(stderr,"%s: missing expected %s variant\n",id,orientation);np_close(a);failed++;continue;
    }
    np_app *b=np_open(variant);
    if(!b){fprintf(stderr,"%s: cannot open variant: %s\n",id,np_open_error());np_close(a);failed++;continue;}
    bool opposite=!strcmp(orientation,"portrait")?b->height>b->width:b->width>b->height;
    if(!opposite)fprintf(stderr,"%s: variant has wrong orientation\n",id);
    bool pixels=compare(id,a,b);
    bool keys=touch(id,variant,b);
    bool numeric=keypad(id,a,b);
    bool math=(strcmp(id,"35")&&strcmp(id,"41cv")) || pointer_math(id,variant);
    bool preview=argc!=4 || write_preview(argv[3],id,b);
    if(pixels&&keys&&opposite&&numeric&&math&&preview)passed++;else failed++;
    np_close(a);np_close(b);
  }
  closedir(dir);
  fprintf(stderr,"layout render: canonical=%u expected=%lu passed=%u failed=%u\n",seen,expected,passed,failed);
  return failed||seen!=expected||passed!=expected?1:0;
}
