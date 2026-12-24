/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "paper_render.h"
#include "face.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"paper:%d: %s\n",__LINE__,#x);exit(1);}} while(0)
static void parse(const char *text,bool valid) {
 char name[64];snprintf(name,sizeof name,"paper-parser-test-%ld.kml",(long)getpid());   /* the rows run side by side */
 FILE *f=fopen(name,"wb");CHECK(f);fputs(text,f);CHECK(!fclose(f));
 kml_t *k=read_kml_file(name);CHECK((k!=NULL)==valid);if(k)free_kml(k);remove(name);
}
static void tap(np_app *a,int key) {
 sim_key(a->sim,key,true);sim_advance(a->sim,1000);sim_key(a->sim,key,false);sim_advance(a->sim,200000);
}
static void check_paper_input(np_app *a) {
  const char *model = a->kml->model;
  bool hp10 = !strcmp(model, "10"), hp19c = !strcmp(model, "19c");
  if (!strcmp(model, "95c")) sim_set_switch(a->sim, 2, 1);
  sim_advance(a->sim, 200000);
  unsigned before = a->paper_lines;
  size_t size = before * NP_PAPER_WIDTH;
  uint8_t *printed = malloc(size);
  CHECK(printed && before);
  memcpy(printed, a->paper, size);
  int x = a->kml->paper_button_offset.x + a->kml->paper_button_size.width / 2;
  int y = a->kml->paper_button_offset.y + a->kml->paper_button_size.height / 2;
  if (hp10 || hp19c) {
    CHECK(!a->kml->has_paper_button);
    /* A face can still declare a latch rectangle: it is not a paper advance.
       Simulate that metadata on bare case and check both the hover and pointer paths. */
    a->kml->has_paper_button = true;
    a->kml->paper_button_offset = (kml_offset_t){0, 0};
    a->kml->paper_button_size = (kml_size_t){1, 1};
    CHECK(!np_paper_button_at(a, 0, 0) && !np_control_at(a, 0, 0));
    np_pointer(a, 0, 0, true);
    CHECK(!a->paper_button_pointers && a->pressed == NP_NO_KEY);
    np_pointer(a, 0, 0, false);
    a->kml->has_paper_button = false;
    CHECK(a->paper_lines == before);
    if (hp19c) tap(a, 25);            /* g SPC */
    tap(a, hp10 ? 11 : 65);
  } else {
    CHECK(np_paper_button_at(a, x, y) && np_control_at(a, x, y));
    np_pointer(a, x, y, true);
    np_pointer(a, x, y, false);
    sim_advance(a->sim, 200000);
  }
  fprintf(stderr, "HP-%s: %u lines before feed, %u after\n", model, before, a->paper_lines);
  CHECK(a->paper_lines == before + 1);
  if (hp19c) {
    tap(a, 25);
    sim_key(a->sim, 65, true);
    sim_advance(a->sim, 100000);
    sim_key(a->sim, 65, false);
    sim_advance(a->sim, 200000);
    CHECK(a->paper_lines > before + 2);
  } else if (!hp10) {
    /* The button held for three seconds, through the hosts' tick, feeds at most
       one line per carriage cycle, and nothing more once released. */
    np_pointer(a, x, y, true);
    for (int i = 0; i < 190; i++) np_tick(a, 1.0 / 60);
    np_pointer(a, x, y, false);
    unsigned held = a->paper_lines;
    for (int i = 0; i < 120; i++) np_tick(a, 1.0 / 60);
    CHECK(held >= before + 4 && held <= before + 6 && a->paper_lines == held && !a->paper_pending);
  }
  CHECK(!memcmp(printed, a->paper, size));
  free(printed);
  for (size_t i = size; i < a->paper_lines * NP_PAPER_WIDTH; i++) CHECK(a->paper[i] == 0);
  if (!strcmp(model, "97")) {
    /* Owner's handbook p. 132: feed between 123 and 456 preserves digit entry. */
    tap(a, -51);
    tap(a, -52); tap(a, -53); tap(a, -54);
    np_pointer(a, x, y, true);
    np_pointer(a, x, y, false);
    sim_advance(a->sim, 200000);
    tap(a, -42); tap(a, -43); tap(a, -44);
    CHECK(strstr(np_display_text(a), "123456"));
  }
}

/* One more printed line, by a key of each model. */
static void print_line(np_app *a) {
 const char *m=a->kml->model;
 if(!strcmp(m,"10"))tap(a,54);
 else if(!strcmp(m,"95c")){tap(a,61);tap(a,31);}
 else tap(a,!strcmp(m,"19c")?65:-14);
}
/* A printout after its last line has arrived: white paper from its top edge to the foot of the paper area over the
   area's whole width, the printed lines on it in their place, and np_printed_paper_at says where it is.
   The print is smoothed: a pixel is paper (0xf8), ink (0x20) or between them by the share of it that dots cover.
   A dot is wider than a pixel at every size here, and an upright stroke is several dots high, so it covers some
   pixel by half or more: darker than the middle of the two, 0x8c. The first line's dots begin two feed rows below
   its slot; the last line has moved one slot up from the print line (ink_bottom), which is below the foot of the
   paper area. */
static void check_printed_paper(const np_app *a) {
 kml_offset_t p=a->kml->paper_offset;kml_size_t s=a->kml->paper_size;int top=-1,first=-1,ink=0;
 const np_face_printhead *head=&a->printer.geometry;
 CHECK(head->pitch>1 && head->tile.y>=p.y+s.height);   /* the carriage is below: what is dark up here is print */
 for(int y=p.y;y<p.y+s.height && top<0;y++)if(np_printed_paper_at(a,p.x,y))top=y;
 CHECK(top>p.y+1 && top<p.y+s.height-4);   /* shorter than the paper area */
 for(int x=p.x+3;x<p.x+s.width-3;x++) {
   CHECK(a->pixels[(top+1)*a->width+x]==0xfffffff8);
   CHECK(a->pixels[(top-2)*a->width+x]!=0xfffffff8);
 }
 for(int y=top;y<p.y+s.height;y++)for(int x=p.x;x<p.x+s.width;x++) {
   if((a->pixels[y*a->width+x]&255)>=0x8c)continue;
   ink++;if(first<0)first=y;
 }
 CHECK(ink>0);
 int rows=(int)a->paper_lines*NP_PAPER_SLOT_ROWS;   /* the printed lines are one picture, its foot and height whole pixels */
 double foot=round(head->ink_bottom-NP_PAPER_SLOT_ROWS*head->pitch),height=round(rows*head->pitch);
 double expected=foot-height*(rows-NP_PAPER_FEED_ROWS)/rows;
 if(fabs(first-expected)>1)fprintf(stderr,"the first dot is at y %d, its line's dots begin at %.1f\n",first,expected);
 CHECK(fabs(first-expected)<=1);
 CHECK(np_printed_paper_at(a,p.x,p.y+s.height-1));
 CHECK(!np_printed_paper_at(a,p.x+s.width,p.y+s.height-1));
 CHECK(!np_printed_paper_at(a,p.x,p.y));   /* the unfilled part of the paper area */
}
/* The picture before the first line, with the switches where they stay. */
static uint32_t *picture(np_app *a) {
 size_t size=(size_t)a->width*a->height*4;uint32_t *copy=malloc(size);CHECK(copy);
 a->dirty=true;CHECK(np_render(a));memcpy(copy,a->pixels,size);return copy;
}
static void model(const char *path) {
 np_skin_info info;char error[512];CHECK(np_skin_preflight(path,&info,error,sizeof error));
 np_app *a=np_open(path);CHECK(a);CHECK(a->kml->has_paper && a->printer_chip);
 CHECK(info.width==a->width && info.height==a->height && info.orientation==a->kml->orientation);
 CHECK(np_paper_region_valid(a->kml,a->width,a->height,true));
 sim_advance(a->sim,100000);np_paper_clear(a);np_render(a);CHECK(!a->dirty);
 uint32_t *empty=NULL;
 if(!strcmp(a->kml->model,"10")) {
   sim_set_switch(a->sim,2,1);empty=picture(a);tap(a,52);tap(a,54);tap(a,53);tap(a,54);tap(a,34);
 } else if(!strcmp(a->kml->model,"95c")) {
   /* Its PRINT functions (the printer is a reconstruction): the start-up
      key (SEE 1), then f A lists program A (tests/paper_text.c). */
   tap(a,55);sim_advance(a->sim,3000000);np_paper_clear(a);
   sim_set_switch(a->sim,1,0);sim_set_switch(a->sim,2,0);empty=picture(a);
   tap(a,61);tap(a,31);sim_advance(a->sim,500000);
 } else {
   bool sting=!strcmp(a->kml->model,"19c");sim_set_switch(a->sim,sting?2:1,0);empty=picture(a);
   const int keys[]={'0','2',13,'3','+'};
   for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++) {
     np_key(a,keys[i],true);sim_advance(a->sim,1000);
     np_key(a,keys[i],false);sim_advance(a->sim,100000);
   }
   CHECK(strchr(np_display_text(a),'5'));np_render(a);CHECK(!a->dirty);
   tap(a,sting?65:-14);
 }
 CHECK(a->paper_lines>0);CHECK(a->printer.back);   /* every built-in face prints with the moving printhead */
 /* A line leaves the printer some lines after it is printed: print until the first ones are out on the paper. */
 const np_face_printhead *head=&a->printer.geometry;
 double inside=(head->ink_bottom-(a->kml->paper_offset.y+a->kml->paper_size.height))/(NP_PAPER_SLOT_ROWS*head->pitch);
 for(int i=0;i<12 && a->paper_lines<inside+1;i++)print_line(a);
 CHECK(a->paper_lines>=inside+1);
 np_paper_tick(a,30);a->dirty=true;CHECK(np_render(a));CHECK(!a->paper_pending);
 /* On every paper model with its real ROM printout: the
    roll is a blank lead line, then each line's slot of two blank feed rows
    above its eight ink rows. No ink renders on a roll row whose index is 0
    or 1 modulo 10 and the newest line's ink reaches the bottom edge; and
    these tapes are shorter than the paper window, so the visible paper is
    the whole roll - it opens with ten blank rows and its first ink lies at
    row 12..19, one whole blank line above the first printed line. */
 {
   int visible=np_paper_visible_dot_rows(a);CHECK(visible>=20);
   uint32_t *dots=malloc((size_t)visible*NP_PAPER_WIDTH*4);CHECK(dots);
   CHECK(np_paper_visible_dots(a,dots,visible));
   unsigned lines=a->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:a->paper_lines;
   int first=np_paper_tape_rows(lines)-visible;int ink=0,first_ink=-1;
   CHECK(first==0 && visible==np_paper_tape_rows(lines));
   for(int y=0;y<visible;y++)for(int x=0;x<NP_PAPER_WIDTH;x++) {
     if(dots[(size_t)y*NP_PAPER_WIDTH+x]==0xff202020){ink++;CHECK((first+y)%10>=2);if(first_ink<0)first_ink=first+y;}
   }
   CHECK(ink>0 && first_ink>=12 && first_ink<20);
   free(dots);
 }
 const char *evidence=getenv("NP_PAPER_EVIDENCE");
 if(evidence) {
   char output[4096];CHECK(snprintf(output,sizeof output,"%s/%s-paper.ppm",evidence,a->kml->model)<(int)sizeof output);
   FILE *f=fopen(output,"wb");CHECK(f);fprintf(f,"P6\n%d %d\n255\n",a->width,a->height);
   for(int i=0;i<a->width*a->height;i++) {uint32_t pixel=a->pixels[i];unsigned char rgb[]={pixel>>16,pixel>>8,pixel};CHECK(fwrite(rgb,1,3,f)==3);}
   CHECK(!fclose(f));
 }

 size_t size=(size_t)a->width*a->height*4;uint32_t *previous=malloc(size);CHECK(previous);memcpy(previous,a->pixels,size);
 size_t bytes=(size_t)a->paper_lines*NP_PAPER_WIDTH;uint8_t *tape=malloc(bytes);CHECK(tape);memcpy(tape,a->paper,bytes);
 a->dirty=true;CHECK(np_render(a));CHECK(!memcmp(tape,a->paper,bytes));free(tape);CHECK(!memcmp(previous,a->pixels,size));
 kml_offset_t p=a->kml->paper_offset;kml_size_t s=a->kml->paper_size;
 check_printed_paper(a);
 if(!strcmp(a->kml->model,"10")) {
   /* The HP-10 in windows of another ratio, widened, narrowed and both: the paper follows its face, with the
      printed lines on it. */
   const double windows[][2]={{1.42,1},{0.71,1},{1.42,1.49}};int W0=a->width,H0=a->height;kml_size_t s0=s;
   for(unsigned i=0;i<sizeof windows/sizeof windows[0];i++) {
     int W=(int)lround(W0*windows[i][0]),H=(int)lround(H0*windows[i][1]);
     CHECK(np_set_render_size(a,W,H) && a->width==W && a->height==H);a->dirty=true;CHECK(np_render(a));
     kml_offset_t q=a->kml->paper_offset;kml_size_t t=a->kml->paper_size;double sx=(double)W/W0,sy=(double)H/H0;
     CHECK(abs(q.x-(int)lround(p.x*sx))<=1 && abs(q.y-(int)lround(p.y*sy))<=1);
     CHECK(abs(t.width-(int)lround(s0.width*sx))<=2 && abs(t.height-(int)lround(s0.height*sy))<=2);
     check_printed_paper(a);
   }
   CHECK(np_set_render_size(a,W0,H0) && a->width==W0 && a->height==H0);a->dirty=true;CHECK(np_render(a));
   CHECK(!memcmp(previous,a->pixels,size));
 }
 np_paper_clear(a);CHECK(!np_printed_paper_at(a,p.x,p.y+s.height-1));CHECK(a->dirty||a->paper_dirty);CHECK(np_render(a));
 /* The cleared printer is as before the first line. Outside it neither the printing nor the clearing changed
    anything but the display. */
 np_face_box cover=a->printer.geometry.cover;kml_offset_t d=a->kml->display_offset;kml_size_t ds=a->kml->display_size;
 for(int y=0;y<a->height;y++)for(int x=0;x<a->width;x++) {
   bool inside=x>=cover.x && x<cover.x+cover.w && y>=cover.y && y<cover.y+cover.h;
   CHECK(a->pixels[y*a->width+x]==(inside?empty:previous)[y*a->width+x]);
   bool display=x>=d.x && x<d.x+ds.width && y>=d.y && y<d.y+ds.height;
   CHECK(inside || display || previous[y*a->width+x]==empty[y*a->width+x]);
 }
 free(empty);
 /* Keep the geometry comparison above independent of additional feed rows. */
 print_line(a);
 check_paper_input(a);
 free(previous);printf("PASS %s: ROM-driven paper rendered behind one blank lead line; controls unchanged; full tape retained; clear repaints\n",path);np_close(a);
}
/* A Default Topcat face in Compact mode, which crops the top half of the paper: the paper
   (the moving printhead's) lies inside the view, a printed line comes out at the print line, the
   ink inside the view, and clearing it there works. NP_PAPER_EVIDENCE gets the view. */
static void compact_printout(const char *path) {
 np_app *a=np_open(path);CHECK(a);CHECK(a->kml->has_paper && a->printer_chip && np_has_compact(a));
 sim_advance(a->sim,100000);np_paper_clear(a);
 np_set_compact(a,true);CHECK(np_compact(a));
 int w=np_face_design_width(a->face),h=np_face_design_height(a->face);
 CHECK(np_face_whole_height(a->face)>h);
 CHECK(np_set_render_size(a,w,h) && a->width==w && a->height==h);a->dirty=true;CHECK(np_render(a));
 CHECK(a->printer.back);   /* the moving printhead's layers were prepared */
 kml_offset_t p=a->kml->paper_offset;kml_size_t s=a->kml->paper_size;
 CHECK(p.x>=0 && p.y>=0 && s.width>0 && s.height>0 && p.x+s.width<=w && p.y+s.height<=h);
 sim_set_switch(a->sim,1,0);
 const int keys[]={'0','2',13,'3','+'};
 for(unsigned i=0;i<sizeof keys/sizeof keys[0];i++) {
   np_key(a,keys[i],true);sim_advance(a->sim,1000);
   np_key(a,keys[i],false);sim_advance(a->sim,100000);
 }
 a->dirty=true;np_render(a);
 size_t bytes=(size_t)w*h*4;uint32_t *before=malloc(bytes);CHECK(before);memcpy(before,a->pixels,bytes);
 tap(a,-14);sim_advance(a->sim,2000000);
 CHECK(a->paper_lines>0);
 np_paper_tick(a,30);a->dirty=true;CHECK(np_render(a));
 const char *evidence=getenv("NP_PAPER_EVIDENCE");
 if(evidence) {
   char output[4096];CHECK(snprintf(output,sizeof output,"%s/%s-paper-compact.ppm",evidence,a->kml->model)<(int)sizeof output);
   FILE *f=fopen(output,"wb");CHECK(f);fprintf(f,"P6\n%d %d\n255\n",a->width,a->height);
   for(int i=0;i<a->width*a->height;i++) {uint32_t pixel=a->pixels[i];unsigned char rgb[]={pixel>>16,pixel>>8,pixel};CHECK(fwrite(rgb,1,3,f)==3);}
   CHECK(!fclose(f));
 }
 /* What the printout changed, the display apart: inside the printer (paper and head) only, with
    dark ink in it. */
 np_face_box cover=a->printer.geometry.cover;int ink=0;
 for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
   uint32_t v=a->pixels[y*w+x];
   kml_offset_t d=a->kml->display_offset;kml_size_t ds=a->kml->display_size;
   if(v==before[y*w+x] || (x>=d.x && x<d.x+ds.width && y>=d.y && y<d.y+ds.height))continue;
   CHECK(x>=cover.x && x<cover.x+cover.w && y>=cover.y && y<cover.y+cover.h);
   if(((v>>16&255)+(v>>8&255)+(v&255))<3*0x70)ink++;
 }
 free(before);
 CHECK(ink>0);
 int line=(int)a->printer.geometry.ink_bottom-2;
 bool at_line=false;for(int x=p.x;x<p.x+s.width;x++)at_line|=np_printed_paper_at(a,x,line);
 CHECK(at_line);
 np_paper_clear(a);a->dirty=true;CHECK(np_render(a));
 for(int x=p.x;x<p.x+s.width;x++)CHECK(!np_printed_paper_at(a,x,line));
 printf("PASS %s: Compact %dx%d, the paper %d,%d %dx%d in view, %d ink pixels, printed at the print line\n",
        path,w,h,p.x,p.y,s.width,s.height,ink);
 np_close(a);
}
int main(int argc,char **argv) {
 parse("global orientation \"horizontal\" end paper offset 1 2 size 168 40 end",true);
 parse("global orientation \"vertical\" end",true);
 const char *bad[]={"global orientation \"diagonal\" end","global orientation \"horizontal\" orientation \"vertical\" end",
 "paper offset -1 0 size 1 1 end","paper offset 0 0 size 0 1 end","paper offset 4095 0 size 2 1 end",
 "paper offset 0 0 size 168 40 end paper offset 1 1 size 1 1 end","paper offset 0 0 end"};
 for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++)parse(bad[i],false);
 kml_t k={0};k.has_paper=true;k.paper_size=(kml_size_t){168,10};
 np_app a={0};a.kml=&k;a.width=168;a.height=10;a.pixels=calloc(168*10,4);a.paper=calloc(NP_PAPER_WIDTH*2,1);CHECK(a.pixels&&a.paper);
 a.paper_lines=2;a.paper[0]=255;a.paper[NP_PAPER_WIDTH+167]=255;np_paper_render(&a);
 /* Feed before print: the byte's ink renders at rows 2..9 of its
    slot, so the canvas (showing line 1) opens with two blank feed rows. */
 CHECK(a.pixels[0]==0xfffffff8 && a.pixels[167]==0xfffffff8);CHECK(a.pixels[2*168+167]==0xff202020);CHECK(a.pixels[9*168+167]==0xff202020);
 /* The dot image is the unscaled source of the skin rendering: same rows. */
 CHECK(np_paper_dot_rows(&k)==10);uint32_t dots[168*10];CHECK(!np_paper_dots(&a,dots,9));CHECK(np_paper_dots(&a,dots,10));
 for(int y=0;y<10;y++)for(int x=0;x<168;x++)CHECK(dots[y*168+x]==a.pixels[y*168+x]);
 CHECK(dots[167]==0xfffffff8 && dots[1*168+167]==0xfffffff8 && dots[2*168+167]==0xff202020 && dots[9*168+167]==0xff202020 && dots[0]==0xfffffff8);
 k.display_size=(kml_size_t){1,1};CHECK(!np_paper_region_valid(&k,168,10,true));
 k.display_size.width=0;
 kml_button_t button={0};button.size=(kml_size_t){1,1};k.button[0]=&button;CHECK(!np_paper_region_valid(&k,168,10,true));k.button[0]=NULL;
 kml_switch_t sw={0};sw.size=(kml_size_t){1,1};k.kswitch[0]=&sw;CHECK(!np_paper_region_valid(&k,168,10,true));k.kswitch[0]=NULL;
 k.paper_size.width=169;CHECK(!np_paper_region_valid(&k,168,10,false));
 free(a.pixels);free(a.paper);
/* The growing paper on the roll: a four-line
   window (168x40). The cleared tape is the blank lead line; each printed
   line grows the paper by one line; with three lines the window is full; a
   fourth scrolls the lead's first rows off the top, and by five the lead
   has left entirely. Every line inks column 0 throughout, so each dot is
   known: roll row R is ink iff R >= 12 and R%10 >= 2 and (R-10)/10 < lines,
   at column 0. The stored bytes never change. */
 kml_t kf={0};kf.has_paper=true;kf.paper_size=(kml_size_t){168,40};
 np_app f={0};f.kml=&kf;f.width=168;f.height=40;f.pixels=calloc(168*40,4);f.paper=calloc(NP_PAPER_WIDTH*5,1);CHECK(f.pixels&&f.paper);
 uint32_t full[168*40];
 for(unsigned lines=0;lines<=5;lines++) {
  f.paper_lines=lines;
  if(lines)f.paper[(lines-1)*NP_PAPER_WIDTH]=0xff;
  int visible=np_paper_visible_dot_rows(&f),tape=np_paper_tape_rows(lines);
  CHECK(visible==(tape<40?tape:40));
  int first=tape-visible;CHECK(first==(tape<40?0:tape-40));
  CHECK(np_paper_visible_top(&kf,visible)==40-visible);
  CHECK(np_paper_visible_dots(&f,full,visible));
  for(int y=0;y<visible;y++)for(int x=0;x<168;x++) {
   int row=first+y;
   bool ink=x==0 && row>=12 && row%10>=2 && (row-10)/10<(int)lines;
   CHECK(full[(size_t)y*168+x]==(ink?0xff202020:0xfffffff8));
  }
  CHECK(np_paper_dots(&f,full,40));
  for(int y=0;y<40;y++)for(int x=0;x<168;x++) {
   int row=np_paper_tape_rows(lines)-40+y;
   bool ink=x==0 && row>=12 && row%10>=2 && (row-10)/10<(int)lines;
   CHECK(full[(size_t)y*168+x]==(ink?0xff202020:0xfffffff8));
  }
 }
 for(unsigned l=0;l<5;l++)for(int x=0;x<NP_PAPER_WIDTH;x++)CHECK(f.paper[l*NP_PAPER_WIDTH+x]==(x?0:0xff));
 /* Where an image showing the roll from row `first` starts its lines (the
    rule the Win32 text layer, the page and Android share): the line whose
    slot holds that row, line 0 while the lead is at the top. */
 CHECK(np_paper_first_line(-30)==0 && np_paper_first_line(0)==0 && np_paper_first_line(9.5)==0 &&
       np_paper_first_line(10)==0 && np_paper_first_line(10.5)==0 && np_paper_first_line(19.9)==0 &&
       np_paper_first_line(20)==1 && np_paper_first_line(25)==1 && np_paper_first_line(29.9)==1 &&
       np_paper_first_line(30)==2 && np_paper_first_line(193)==18);
 for(double first=NP_PAPER_LEAD_ROWS;first<400;first+=0.5) {
  int line=np_paper_first_line(first);
  CHECK(np_paper_line_row((unsigned)line)<=first && first<np_paper_line_row((unsigned)line)+NP_PAPER_SLOT_ROWS);
 }
 free(f.pixels);free(f.paper);
 if(argc>1 && !strcmp(argv[1],"--legacy")) {
   for(int i=2;i<argc;i++) {
     np_skin_info info;char error[512];CHECK(np_skin_preflight(argv[i],&info,error,sizeof error));
     np_app *app=np_open(argv[i]);CHECK(app);
     CHECK(info.orientation==(info.width>=info.height?KML_ORIENTATION_HORIZONTAL:KML_ORIENTATION_VERTICAL));
     CHECK(info.orientation==app->kml->orientation && info.width==app->width && info.height==app->height);
     CHECK(np_render(app));np_close(app);
   }
   printf("PASS %d legacy skins: inferred orientation matches decoded canvas and renders\n",argc-2);
 } else if(argc>1 && !strcmp(argv[1],"--compact")) {
   for(int i=2;i<argc;i++)compact_printout(argv[i]);
 } else for(int i=1;i<argc;i++)model(argv[i]);return 0;
}
