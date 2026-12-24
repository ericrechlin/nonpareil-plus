/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"text:%d:%s\n",__LINE__,#x);exit(1);}}while(0)
static bool measure(void *ctx,const char *s,int em,np_card_text_metrics *m) {
  if(ctx)return false;
  double advance=0;for(const unsigned char *p=(const unsigned char *)s;*p;p++)if((*p&0xc0)!=0x80)advance+=(*p<128?.6:1.1)*em;
  *m=(np_card_text_metrics){advance,-2,advance+1,em*.8,em*.2,em+2};return true;
}
static void bounds(np_card_text_layout *r,np_card_text_box b) {
  for(unsigned i=0;i<r->count;i++) {
    np_card_text_run *line=&r->runs[i];np_card_text_metrics m;CHECK(measure(NULL,line->text,r->font_px,&m));
    CHECK(line->ink.x>=b.x-1e-8 && line->ink.y>=b.y-1e-8);
    CHECK(line->ink.x+line->ink.w<=b.x+b.w+1e-8 && line->ink.y+line->ink.h<=b.y+b.h+1e-8);
    CHECK(line->x>=b.x && line->x+m.advance<=b.x+b.w+1e-8);
    CHECK(line->box.y>=b.y && line->box.y+line->box.h<=b.y+b.h+1e-8);
    if(i)CHECK(line->box.y>=r->runs[i-1].box.y+r->runs[i-1].box.h-1e-8);
  }
}
#define ELLIPSIS "\xe2\x80\xa6"
/* Independent statement of the wrap policy: a line may end only at LF/end,
 * at whitespace (not right after a word ending in ':'), or after ;,/- inside
 * a word. Written separately from card_text.c's implementation. */
static bool legal_end(const char *t,size_t start,size_t e) {
  if(!t[e] || t[e]=='\n')return true;
  if(e<=start || t[e-1]==' ')return false;
  if(t[e]==' ')return t[e-1]!=':';
  return strchr(";,/-",t[e-1]) && e-1>start && t[e-2]!=' ';
}
static size_t word_stop(const char *t,size_t start) {
  size_t e=start+1;while(((unsigned char)t[e]&0xc0)==0x80)e++;
  while(!legal_end(t,start,e)){e++;while(((unsigned char)t[e]&0xc0)==0x80)e++;}
  return e;
}
/* Every run is a whole-word slice of the label in order. An ellipsized run is
 * either a shortened single word (layout continues after that word) or, as
 * the final run, a truncation. Never a bare mid-word split. */
static void whole_words(const char *label,const np_card_text_layout *r) {
  char t[NP_CARD_TEXT_BYTES];strcpy(t,label);size_t n=strlen(t);
  while(n && (t[n-1]==' ' || t[n-1]=='\n'))t[--n]=0;
  size_t pos=0;
  for(unsigned i=0;i<r->count;i++) {
    const char *s=r->runs[i].text;size_t len=strlen(s);
    while(t[pos]==' ')pos++;
    if(!len){CHECK(t[pos]=='\n');pos++;continue;}
    bool ellipsis=len>=3 && !memcmp(s+len-3,ELLIPSIS,3);size_t body=ellipsis?len-3:len;
    CHECK(!strncmp(t+pos,s,body));
    if(!ellipsis){pos+=body;CHECK(legal_end(t,pos-body,pos));if(t[pos]=='\n')pos++;}
    else if(i+1<r->count){size_t e=word_stop(t,pos);CHECK(body<e-pos);pos=e;if(t[pos]=='\n')pos++;}
    else {CHECK(r->ellipsized);return;}
  }
  if(!r->ellipsized){while(t[pos]==' ' || t[pos]=='\n')pos++;CHECK(pos==n);}
}
static int muldiv(int v,int num,int den){long long p=(long long)v*num;long long q=p/den,rem=p%den;return (int)(q+(2*rem>=den));}
static void real_labels(void) {
  /* Labels from pacs/<pac>/manifest.xml of the cards the frontends are tested with. */
  const char *cards[][6]={
    {"CL01","Absorbance to percent; f: clear","Percent to absorbance","Standard; f: patient ID","Unknown; f: print toggle","Concentration; f: reprint"},
    {"BD19A","F\nf: OL","P","V","U","GP"},
    {"STD08A","\xc2\xb0K","\xc2\xb0R","\xc2\xb0""F","\xc2\xb0""C",""}};
  const char *titles[]={"Beer's Law (side 1/2)","Break-Even Analysis","Temperature Conversion"};
  /* Real web card_band_geometry per skin (doc/native/evidence/release-0.12/web/
   * card-band/results.json): skin size, title, A-E cells. */
  struct {const char *name;int w,h;int title[4];int cell[5][4];} skins[]={
    {"65-stock",320,680,{12,125,296,12},{{12,138,57,42},{72,138,57,42},{132,138,57,42},{192,138,57,42},{252,138,57,42}}},
    {"65-rotated",1316,752,{40,163,596,24},{{40,188,118,87},{160,188,118,87},{280,188,118,87},{400,188,118,87},{521,188,116,87}}},
    {"67-stock",290,629,{12,125,266,12},{{12,138,51,29},{66,138,51,29},{120,138,51,29},{174,138,51,29},{228,138,51,29}}},
    {"67-rotated",1198,709,{40,156,536,24},{{40,181,106,61},{148,181,106,61},{256,181,106,61},{364,181,106,61},{473,181,104,61}}},
    {"97-stock",588,354,{12,133,191,12},{{11,146,35,18},{49,146,37,18},{88,146,37,18},{127,146,37,18},{166,146,37,18}}},
    {"97-rotated",690,1403,{40,302,386,24},{{39,327,72,39},{115,327,76,39},{193,327,76,39},{271,327,76,39},{349,327,76,39}}}};
  unsigned geometries=0,fits=0,ellipsized=0;
  for(unsigned s=0;s<6;s++)for(int percent=100;percent>=75;percent-=25) {
    /* 75%: Win32 np_cl_rect MulDiv mapping into a 3/4-size content rect. */
    int cw=skins[s].w*percent/100,ch=skins[s].h*percent/100;
    #define SX(v) muldiv((v),cw,skins[s].w)
    #define SY(v) muldiv((v),ch,skins[s].h)
    int tx=SX(skins[s].title[0]),ty=SY(skins[s].title[1]);
    int tw=SX(skins[s].title[0]+skins[s].title[2])-tx,th=SY(skins[s].title[1]+skins[s].title[3])-ty;
    geometries++;
    for(unsigned c=0;c<3;c++) {
      if((s<2)!=(c==2))continue; /* HP-65 skins carry STD08A; 67/97 carry CL01/BD19A */
      /* Web heading: full ID reserved, name may only ellipsize at a word end. */
      np_card_text_heading_layout h;np_card_text_box title={tx,ty,tw,th};char id[32];snprintf(id,sizeof id,"[%s]",cards[c][0]);
      CHECK(np_card_text_heading(titles[c],id,title,th-1>6?th-1:6,6,measure,NULL,&h));
      CHECK(h.id.count==1 && !h.id.ellipsized && !strcmp(h.id.runs[0].text,id));bounds(&h.id,title);bounds(&h.name,title);
      whole_words(titles[c],&h.name);
      for(unsigned k=0;k<5;k++) {
        int x=SX(skins[s].cell[k][0]),y=SY(skins[s].cell[k][1]);
        int w=SX(skins[s].cell[k][0]+skins[s].cell[k][2])-x,hh=SY(skins[s].cell[k][1]+skins[s].cell[k][3])-y;
        for(int frontend=0;frontend<2;frontend++) {
          /* 0: web/app.js (cell box, round(1.2*title), min 6). 1: Win32 np_cl_draw_label
           * (1px inset, title*3/4 clamped 8..128, min 8). */
          np_card_text_box box=frontend?(np_card_text_box){x+1,y+1,w-2,hh-2}:(np_card_text_box){x,y,w,hh};
          int desired=frontend?th*3/4:(int)lround(th*1.2);
          if(frontend){if(desired<8)desired=8;}else if(desired<6)desired=6;
          np_card_text_layout out;const char *label=cards[c][k+1];
          CHECK(np_card_text_fit(label,box,desired,frontend?8:6,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
          bounds(&out,box);whole_words(label,&out);fits++;ellipsized+=out.ellipsized;
          for(unsigned i=0;i<out.count;i++){size_t n=strlen(out.runs[i].text);CHECK(!n || out.runs[i].text[n-1]!=':');}
        }
      }
    }
    #undef SX
    #undef SY
  }
  /* 65 skins: STD08A; 67/97 skins: CL01 and BD19A. 5 labels x 2 frontends x 100/75%. */
  CHECK(geometries==12 && fits==(2*1+4*2)*2*5*2);
  printf("real labels: %u geometries, %u fits (%u ellipsized)\n",geometries,fits,ellipsized);
}
static void policy(void) {
  np_card_text_layout out;
  /* Shrink first: the whole word fits at 8px, so no ellipsis and no split. */
  CHECK(np_card_text_fit("Concentration",(np_card_text_box){0,0,70,40},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.font_px==8 && out.count==1 && !out.ellipsized && !strcmp(out.runs[0].text,"Concentration"));
  /* Too wide even at the minimum: ellipsize the word itself. */
  CHECK(np_card_text_fit("Concentration",(np_card_text_box){0,0,60,40},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.font_px==8 && out.count==1 && out.ellipsized && !strcmp(out.runs[0].text,"Concentrat" ELLIPSIS));
  /* A shortened word does not end the label: the next words still wrap. */
  CHECK(np_card_text_fit("Concentration; f: reprint",(np_card_text_box){0,0,60,40},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==2 && !strcmp(out.runs[0].text,"Concentrat" ELLIPSIS) && !strcmp(out.runs[1].text,"f: reprint"));
  whole_words("Concentration; f: reprint",&out);
  /* Breaks at whitespace; "f:" stays with its function. */
  CHECK(np_card_text_fit("Absorbance to percent; f: clear",(np_card_text_box){0,0,100,40},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.font_px==9 && out.count==2 && !strcmp(out.runs[0].text,"Absorbance to") && !strcmp(out.runs[1].text,"percent; f: clear"));
  CHECK(np_card_text_fit("Standard; f: patient ID",(np_card_text_box){0,0,70,40},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==3 && !strcmp(out.runs[0].text,"Standard;") && !strcmp(out.runs[1].text,"f: patient") && !strcmp(out.runs[2].text,"ID"));
  /* After a hyphen inside a word; then shrink so "Analysis" stays whole. */
  CHECK(np_card_text_fit("Break-Even Analysis",(np_card_text_box){0,0,45,60},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.font_px==8 && out.count==3 && !strcmp(out.runs[0].text,"Break-") && !strcmp(out.runs[1].text,"Even") && !strcmp(out.runs[2].text,"Analysis"));
  /* After '/' and ',' inside a word; a leading minus is not a break. */
  CHECK(np_card_text_fit("Albumin/globulin",(np_card_text_box){0,0,50,40},9,9,8,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==2 && !strcmp(out.runs[0].text,"Albumin/") && !strcmp(out.runs[1].text,"globulin"));
  CHECK(np_card_text_fit("x,y,z",(np_card_text_box){0,0,18,60},9,9,8,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==3 && !strcmp(out.runs[0].text,"x,") && !strcmp(out.runs[2].text,"z"));
  CHECK(np_card_text_fit("-abcdef",(np_card_text_box){0,0,30,40},9,8,8,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==1 && out.ellipsized);whole_words("-abcdef",&out);
  /* Overflow truncates at a word end, not inside the next word. */
  CHECK(np_card_text_fit("Percent to absorbance",(np_card_text_box){0,0,50,40},9,8,1,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==1 && out.ellipsized && !strcmp(out.runs[0].text,"Percent" ELLIPSIS));
  /* Unicode words wrap whole; a long unspaced CJK run is one word. */
  CHECK(np_card_text_fit("Caf\xc3\xa9 cr\xc3\xa8me br\xc3\xbbl\xc3\xa9""e",(np_card_text_box){0,0,45,60},9,9,8,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==3 && !strcmp(out.runs[1].text,"cr\xc3\xa8me"));whole_words("Caf\xc3\xa9 cr\xc3\xa8me br\xc3\xbbl\xc3\xa9""e",&out);
  CHECK(np_card_text_fit("\xe6\xb8\xa9\xe5\xba\xa6\n\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e",(np_card_text_box){0,0,60,40},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==2 && !out.ellipsized);
  CHECK(np_card_text_fit("\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e",(np_card_text_box){0,0,40,60},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==1 && out.ellipsized);
  CHECK(np_card_text_fit("\xc2\xb0K",(np_card_text_box){0,0,30,20},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==1 && !strcmp(out.runs[0].text,"\xc2\xb0K") && !out.ellipsized);
  /* Empty and whitespace-only labels: success with zero runs. */
  const char *empty[]={"","   ","\n\n"," \n \n "};
  for(unsigned i=0;i<4;i++){CHECK(np_card_text_fit(empty[i],(np_card_text_box){0,0,30,20},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));CHECK(out.count==0 && !out.ellipsized);}
  /* Explicit blank line inside a label is preserved. */
  CHECK(np_card_text_fit("A\n\nB",(np_card_text_box){0,0,60,60},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));
  CHECK(out.count==3 && !strcmp(out.runs[1].text,""));
  puts("word-wrap policy: whole words, f: kept, shrink-then-ellipsize, word-end truncation, Unicode/empty PASS");
}
/* "UPPER; f: LOWER" lays out LOWER first in gold, UPPER below in white, no "f:". */
static void shifted(void) {
  np_card_text_box b={0,0,400,200};np_card_text_layout out;
  CHECK(np_card_text_fit_shifted("Absorbance; f: clear",b,20,8,4,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==2);
  CHECK(out.runs[0].gold && !strcmp(out.runs[0].text,"clear"));
  CHECK(!out.runs[1].gold && !strcmp(out.runs[1].text,"Absorbance"));
  CHECK(out.runs[1].box.y>=out.runs[0].box.y+out.runs[0].box.h-1e-8);
  bounds(&out,b);
  CHECK(np_card_text_fit_shifted("Percent to absorbance",b,20,8,4,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==1 && !out.runs[0].gold && !strcmp(out.runs[0].text,"Percent to absorbance"));
  CHECK(np_card_text_fit_shifted("Upper; f: ",b,20,8,4,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==1 && !out.runs[0].gold && !strcmp(out.runs[0].text,"Upper"));
  CHECK(np_card_text_fit_shifted("; f: clear",b,20,8,4,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==1 && out.runs[0].gold && !strcmp(out.runs[0].text,"clear"));
  /* The other form the cards print: UPPER, a LF, then "f: LOWER" (BD19A). */
  CHECK(np_card_text_fit_shifted("F\nf: OL",b,20,8,4,NP_CARD_TEXT_LEFT,measure,NULL,&out));
  CHECK(out.count==2 && out.runs[0].gold && !strcmp(out.runs[0].text,"OL"));
  CHECK(!out.runs[1].gold && !strcmp(out.runs[1].text,"F"));
  bounds(&out,b);
}
int main(void) {
  policy();real_labels();shifted();
  const char *labels[]={"Absorbance to percent; f: clear","Percent to absorbance","Standard; f: patient ID","Unknown; f: print toggle","Concentration; f: reprint","DAY\n(0=SUN)","LongWordWithoutAnySpaceAtAll0123456789","温度\n日本語", "M", ""};
  int widths[]={58,52,37},heights[]={42,29,18};unsigned cases=0,ellipsized=0;
  for(int model=0;model<3;model++)for(int rotated=0;rotated<2;rotated++)for(int percent=75;percent<=100;percent+=25) {
    double scale=(rotated+1)*percent/100.0;
    np_card_text_box b={13.25,19.5,floor(widths[model]*scale)-2,floor((heights[model]+(rotated?1.5:0))*scale)-2};
    int desired=(int)(9*scale);if(desired<8)desired=8;
    for(unsigned i=0;i<sizeof labels/sizeof labels[0];i++) {
      np_card_text_layout out;CHECK(np_card_text_fit(labels[i],b,desired,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));bounds(&out,b);
      CHECK(out.font_px>=8);ellipsized+=out.ellipsized;
      if(out.ellipsized){bool marked=false;for(unsigned j=0;j<out.count;j++)marked|=strstr(out.runs[j].text,ELLIPSIS)!=NULL;CHECK(marked);}
      whole_words(labels[i],&out);
    }
    np_card_text_heading_layout h;np_card_text_box title={10,10,(model==2?195:model==1?270:300)*scale,12*scale};
    CHECK(np_card_text_heading("Very long application pac title requiring truncation","[ID97-123456789012345678]",title,(int)(12*scale),6,measure,NULL,&h));
    CHECK(h.id.count==1 && !h.id.ellipsized && !strcmp(h.id.runs[0].text,"[ID97-123456789012345678]"));bounds(&h.id,title);bounds(&h.name,title);
    if(h.name.count)CHECK(h.name.runs[0].ink.x+h.name.runs[0].ink.w<h.id.runs[0].ink.x);
    cases++;
  }
  CHECK(cases==12 && ellipsized);
  np_card_text_box box={0,0,36,18};np_card_text_layout out,before;
  memset(&out,0x5a,sizeof out);before=out;
  CHECK(!np_card_text_fit("text",box,9,8,8,NP_CARD_TEXT_CENTER,measure,(void *)1,&out));CHECK(!memcmp(&before,&out,sizeof out));
  CHECK(!np_card_text_fit("\xc0\x80",box,9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));CHECK(!memcmp(&before,&out,sizeof out));
  CHECK(!np_card_text_fit("text",(np_card_text_box){0,0,1,1},9,8,8,NP_CARD_TEXT_CENTER,measure,NULL,&out));CHECK(!memcmp(&before,&out,sizeof out));
  CHECK(np_card_text_fit("\xf0\x9f\x98\x80\xf0\x9f\x98\x80\xf0\x9f\x98\x80",box,9,8,1,NP_CARD_TEXT_CENTER,measure,NULL,&out));bounds(&out,box);
  CHECK(np_card_text_fit("A\r\nB\tC",(np_card_text_box){0,0,200,40},9,8,8,NP_CARD_TEXT_LEFT,measure,NULL,&out));CHECK(out.count==2 && !strcmp(out.runs[1].text,"B C"));
  puts("Portable measured fitter:12 geometries, long/UTF8/multiline labels, full ID, overhang/vertical bounds, ellipsis and unchanged failure output PASS (synthetic measurement; no font/visual acceptance)");return 0;
}
