/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_text.h"
#include <math.h>
#include <string.h>
static double maximum(double a,double b){return a>b?a:b;}
static double minimum(double a,double b){return a<b?a:b;}
static bool box_ok(np_card_text_box b){return isfinite(b.x)&&isfinite(b.y)&&isfinite(b.w)&&isfinite(b.h)&&b.w>0&&b.h>0&&fabs(b.x)<1e7&&fabs(b.y)<1e7&&b.w<1e6&&b.h<1e6;}
static bool normalized(const char *s,char out[NP_CARD_TEXT_BYTES]) {
  if(!s || strlen(s)>=NP_CARD_TEXT_BYTES)return false;
  unsigned n=0;
  for(unsigned i=0;s[i];) {
    unsigned char c=(unsigned char)s[i];unsigned length=1,code=c;
    if(c>=0xc2 && c<=0xdf){length=2;code=c&31;}
    else if(c>=0xe0 && c<=0xef){length=3;code=c&15;}
    else if(c>=0xf0 && c<=0xf4){length=4;code=c&7;}
    else if(c>=128)return false;
    for(unsigned j=1;j<length;j++){unsigned char next=(unsigned char)s[i+j];if(!next || (next&0xc0)!=0x80)return false;code=(code<<6)|(next&63);}
    if((length==2&&code<128)||(length==3&&code<2048)||(length==4&&code<65536)||code>0x10ffff||(code>=0xd800&&code<=0xdfff))return false;
    if(c=='\r'){out[n++]='\n';i++;if(s[i]=='\n')i++;}
    else if(c=='\t'){out[n++]=' ';i++;}
    else {if(c<32 && c!='\n')return false;memcpy(out+n,s+i,length);n+=length;i+=length;}
  }
  while(n && (out[n-1]==' ' || out[n-1]=='\n'))n--;
  out[n]=0;return true;
}
static unsigned next_char(const char *s,unsigned i){i++;while(((unsigned char)s[i]&0xc0)==0x80)i++;return i;}
static void trim(char *s){size_t n=strlen(s);while(n && s[n-1]==' ')s[--n]=0;}
static void pop_char(char *s){size_t n=strlen(s);if(!n)return;n--;while(n && ((unsigned char)s[n]&0xc0)==0x80)n--;s[n]=0;}
static bool metrics(np_card_text_measure f,void *ctx,const char *s,int em,np_card_text_metrics *m) {
  if(!f(ctx,s,em,m))return false;
  return isfinite(m->advance)&&isfinite(m->ink_left)&&isfinite(m->ink_right)&&isfinite(m->ascent)&&isfinite(m->descent)&&isfinite(m->line_height)&&
    m->advance>=0 && m->advance<1e7 && m->ink_right>=m->ink_left && fabs(m->ink_left)<1e7 && fabs(m->ink_right)<1e7 &&
    m->ascent>=0 && m->descent>=0 && m->line_height>0 && maximum(m->line_height,m->ascent+m->descent)<1e6;
}
static double span(np_card_text_metrics m){return maximum(m.advance,m.ink_right)-minimum(0,m.ink_left);}
static double height(np_card_text_metrics m){return maximum(m.line_height,m.ascent+m.descent);}
static void place(np_card_text_run *r,const char *s,np_card_text_metrics m,np_card_text_box b,double y,np_card_text_align align) {
  double spare=b.w-span(m),h=height(m);
  strcpy(r->text,s);r->x=b.x-minimum(0,m.ink_left)+(align==NP_CARD_TEXT_CENTER?spare/2:align==NP_CARD_TEXT_RIGHT?spare:0);
  r->baseline=y+(h-m.ascent-m.descent)/2+m.ascent;
  r->ink=(np_card_text_box){r->x+m.ink_left,r->baseline-m.ascent,m.ink_right-m.ink_left,m.ascent+m.descent};
  r->box=(np_card_text_box){b.x,y,b.w,h};
}
/* Line-break opportunity: may a line that starts at `start` end at byte p?
 * Lines end only between words: at whitespace, after ';' ',' '/' '-' inside a
 * word (Break-|Even, a/|b), at LF or at the end. A space after a word ending
 * in ':' is not a break, so key-prefix labels stay together ("f: clear").
 * Never inside a word; UTF-8 continuation bytes are never ASCII. */
static bool breakable(const char *t,unsigned start,unsigned p) {
  if(p<=start)return false;
  char c=t[p],prev=t[p-1];
  if(!c || c=='\n')return true;
  if(prev==' ')return false;
  if(c==' ')return prev!=':';
  return (prev==';' || prev==',' || prev=='/' || prev=='-') && p-1>start && t[p-2]!=' ';
}
static unsigned word_end(const char *t,unsigned start) {
  unsigned p=next_char(t,start);while(!breakable(t,start,p))p=next_char(t,p);return p;
}
static bool fits(np_card_text_metrics m,np_card_text_box b,double y){return span(m)<=b.w && height(m)<=b.y+b.h-y;}
/* Measure t[start,end) with trailing spaces removed; empty lines measure " ". */
static bool slice(np_card_text_measure f,void *ctx,const char *t,unsigned start,unsigned end,int em,
                  char line[NP_CARD_TEXT_BYTES],np_card_text_metrics *m) {
  memcpy(line,t+start,end-start);line[end-start]=0;trim(line);
  return metrics(f,ctx,*line?line:" ",em,m);
}
/* Largest prefix of `line` (whole characters) that fits with an appended
 * ellipsis; the prefix may become empty ("…" alone). 1 placed, 0 no fit. */
static int ellipsize(char line[NP_CARD_TEXT_BYTES],np_card_text_box b,double y,int em,np_card_text_align align,
                     np_card_text_measure f,void *ctx,np_card_text_run *run) {
  for(;;) {
    char candidate[NP_CARD_TEXT_BYTES];size_t n=strlen(line);
    if(n+3<sizeof candidate) {
      memcpy(candidate,line,n);memcpy(candidate+n,"\xe2\x80\xa6",4);np_card_text_metrics m;
      if(!metrics(f,ctx,candidate,em,&m))return -1;
      if(fits(m,b,y)){place(run,candidate,m,b,y,align);return 1;}
    }
    if(!*line)return 0;
    pop_char(line);trim(line);
  }
}
/* -1 callback failure, 0 cannot fit in full, 1 complete/admitted ellipsis.
 * Without `ellipsis` every word must fit whole, so the caller shrinks first.
 * With it (minimum font only), a word wider than the box is shortened to
 * "Concentrat…" and layout continues; text beyond the last line ellipsizes
 * that line at a word boundary (inside a word only if it holds one word). */
static int layout(const char *text,np_card_text_box b,int em,unsigned limit,np_card_text_align align,np_card_text_measure f,void *ctx,bool ellipsis,unsigned gold_end,np_card_text_layout *out) {
  np_card_text_layout result={0};result.font_px=em;unsigned position=0;double y=b.y;
  char line[NP_CARD_TEXT_BYTES];np_card_text_metrics m;
  while(text[position] && result.count<limit) {
    while(text[position]==' ')position++;
    if(!text[position])break;
    if(text[position]=='\n') {
      if(!metrics(f,ctx," ",em,&m))return -1;
      if(!fits(m,b,y))break;
      place(&result.runs[result.count],"",m,b,y,align);result.runs[result.count].gold=position<gold_end;result.count++;
      y+=height(m);position++;continue;
    }
    unsigned best=position;char fitted[NP_CARD_TEXT_BYTES]={0};np_card_text_metrics bm={0};
    for(unsigned p=next_char(text,position);;p=next_char(text,p)) {
      if(breakable(text,position,p)) {
        if(!slice(f,ctx,text,position,p,em,line,&m))return -1;
        if(!fits(m,b,y))break;
        best=p;bm=m;strcpy(fitted,line);
      }
      if(!text[p] || text[p]=='\n')break;
    }
    if(best==position) {
      /* The first word alone does not fit. */
      if(!ellipsis)return 0;
      unsigned end=word_end(text,position);
      memcpy(line,text+position,end-position);line[end-position]=0;trim(line);
      int status=ellipsize(line,b,y,em,align,f,ctx,&result.runs[result.count]);
      if(status<0)return -1;
      if(!status)break;
      result.runs[result.count].gold=position<gold_end;
      result.ellipsized=true;y+=result.runs[result.count].box.h;result.count++;
      position=end;if(text[position]=='\n')position++;
      continue;
    }
    place(&result.runs[result.count],fitted,bm,b,y,align);result.runs[result.count].gold=position<gold_end;result.count++;y+=height(bm);
    position=best;if(text[position]=='\n')position++;
  }
  while(text[position]==' ' || text[position]=='\n')position++;
  if(!text[position]){*out=result;return 1;}
  if(!ellipsis)return 0;
  /* Text remains: end the last line with an ellipsis, dropping whole words
   * first. If nothing fit at all, attempt an ellipsis alone. */
  if(!result.count) {
    line[0]=0;int status=ellipsize(line,b,b.y,em,align,f,ctx,&result.runs[0]);
    if(status<=0)return status;
    result.runs[0].gold=0<gold_end;result.count=1;result.ellipsized=true;*out=result;return 1;
  }
  unsigned index=result.count-1;np_card_text_run *last=&result.runs[index];y=last->box.y;
  strcpy(line,last->text);
  size_t n=strlen(line);
  if(n>=3 && !memcmp(line+n-3,"\xe2\x80\xa6",3)){result.ellipsized=true;*out=result;return 1;}
  for(;;) {
    char candidate[NP_CARD_TEXT_BYTES];n=strlen(line);
    if(n+3<sizeof candidate) {
      memcpy(candidate,line,n);memcpy(candidate+n,"\xe2\x80\xa6",4);
      if(!metrics(f,ctx,candidate,em,&m))return -1;
      if(fits(m,b,y)){place(last,candidate,m,b,y,align);result.ellipsized=true;*out=result;return 1;}
    }
    unsigned cut=0;
    for(unsigned p=next_char(line,0);p<n;p=next_char(line,p))if(breakable(line,0,p))cut=p;
    if(!cut)break;
    line[cut]=0;trim(line);
  }
  /* A single word cannot take an ellipsis whole: shorten that word. */
  int status=ellipsize(line,b,y,em,align,f,ctx,last);
  if(status<=0)return status;
  result.ellipsized=true;*out=result;return 1;
}
/* Fit normalized input; the runs that start before gold_end are gold. */
static bool fit(const char *text,np_card_text_box b,int desired,int least,unsigned lines,np_card_text_align align,np_card_text_measure f,void *ctx,unsigned gold_end,np_card_text_layout *out) {
  char input[NP_CARD_TEXT_BYTES];if(!out || !f || !box_ok(b) || least<1 || desired<least || desired>128 || !lines || lines>NP_CARD_TEXT_LINES || align>NP_CARD_TEXT_RIGHT || align<NP_CARD_TEXT_LEFT || !normalized(text,input))return false;
  for(int em=desired;em>=least;em--){np_card_text_layout r;int status=layout(input,b,em,lines,align,f,ctx,false,gold_end,&r);if(status<0)return false;if(status>0){*out=r;return true;}}
  np_card_text_layout r;if(layout(input,b,least,lines,align,f,ctx,true,gold_end,&r)!=1)return false;*out=r;return true;
}
bool np_card_text_fit(const char *text,np_card_text_box b,int desired,int least,unsigned lines,np_card_text_align align,np_card_text_measure f,void *ctx,np_card_text_layout *out) {
  return fit(text,b,desired,least,lines,align,f,ctx,0,out);
}
/* "UPPER; f: LOWER" (the Card Library's 67/97 label form):
 * LOWER, the shifted function, is set first, in gold, and UPPER below it in white, with
 * no "f:". Any other label is laid out as np_card_text_fit. */
bool np_card_text_fit_shifted(const char *label,np_card_text_box b,int desired,int least,unsigned lines,np_card_text_align align,np_card_text_measure f,void *ctx,np_card_text_layout *out) {
  /* The two forms the cards print: "UPPER; f: LOWER" and "UPPER" then a LF and "f: LOWER". */
  const char *at=NULL,*semi=label?strstr(label,"; f:"):NULL,*lf=label?strstr(label,"\nf:"):NULL;
  size_t split_n=4;
  if(semi)at=semi;
  if(lf && (!at || lf<at)) {at=lf;split_n=3;}
  if(!at)return np_card_text_fit(label,b,desired,least,lines,align,f,ctx,out);
  size_t upper_n=(size_t)(at-label);
  const char *lower_start=at+split_n;
  while(*lower_start==' ')lower_start++;
  size_t lower_n=strlen(lower_start);
  if(upper_n+lower_n+2>=NP_CARD_TEXT_BYTES)return false;
  if(!lower_n) {   /* no shifted function: the unshifted label alone */
    char upper[NP_CARD_TEXT_BYTES];memcpy(upper,label,upper_n);upper[upper_n]=0;
    return np_card_text_fit(upper,b,desired,least,lines,align,f,ctx,out);
  }
  char text[NP_CARD_TEXT_BYTES];
  memcpy(text,lower_start,lower_n);text[lower_n]='\n';
  memcpy(text+lower_n+1,label,upper_n);text[lower_n+1+upper_n]=0;
  return fit(text,b,desired,least,lines,align,f,ctx,(unsigned)lower_n,out);
}
bool np_card_text_heading(const char *name,const char *id,np_card_text_box b,int desired,int least,np_card_text_measure f,void *ctx,np_card_text_heading_layout *out) {
  char n[NP_CARD_TEXT_BYTES],i[NP_CARD_TEXT_BYTES];
  if(!out || !f || !box_ok(b) || least<1 || desired<least || desired>128 || !normalized(name,n) || !normalized(id,i) || !*i || strchr(i,'\n'))return false;
  for(int em=desired;em>=least;em--) {
    np_card_text_metrics m;if(!metrics(f,ctx,i,em,&m))return false;
    if(span(m)>b.w || height(m)>b.h)continue;
    np_card_text_heading_layout r={0};r.font_px=em;r.id.font_px=em;r.id.count=1;
    place(&r.id.runs[0],i,m,b,b.y+(b.h-height(m))/2,NP_CARD_TEXT_RIGHT);
    double room=b.w-span(m)-3;
    if(room>0 && *n) {
      np_card_text_box nb={b.x,b.y,room,b.h};
      if(np_card_text_fit(n,nb,em,em,1,NP_CARD_TEXT_LEFT,f,ctx,&r.name))
        for(unsigned j=0;j<r.name.count;j++){double offset=(b.h-r.name.runs[j].box.h)/2;r.name.runs[j].baseline+=offset;r.name.runs[j].ink.y+=offset;r.name.runs[j].box.y+=offset;}
      /* Name may have no room even for ellipsis; never sacrifice the ID. */
    }
    *out=r;return true;
  }
  return false;
}
