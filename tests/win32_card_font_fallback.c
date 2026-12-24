/* SPDX-License-Identifier: GPL-2.0-or-later
 * Host-side deterministic GDI doubles around the actual np_cl_paint body.
 * This checks fallback/control flow, not Windows rendering or font readability. */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "card_presentation.h"
#include "card_vector.h"
typedef void GsfInfile;
#include "util.h"
#include "display.h"
#include "kml.h"
#define CHECK(x) do {if(!(x)){fprintf(stderr,"font-fallback:%d:%s\n",__LINE__,#x);exit(1);}}while(0)
typedef int HDC;
typedef intptr_t HFONT;
typedef intptr_t HGDIOBJ;
typedef intptr_t HBRUSH;
typedef intptr_t HRGN;
typedef int LONG;
typedef wchar_t WCHAR;
typedef struct {int left,top,right,bottom;} RECT;
typedef struct {int tmHeight;} TEXTMETRICW;
typedef struct {int cx,cy;} SIZE;
typedef struct {unsigned biSize,biWidth;LONG biHeight;int biPlanes,biBitCount,biCompression;} BITMAPINFOHEADER;
typedef struct {BITMAPINFOHEADER bmiHeader;} BITMAPINFO;
typedef struct {char title[80],name[32],labels[5][40];unsigned clipped;} np_card_slot;
typedef struct {kml_t *kml;void *sim,*card;np_card_slot slot;} np_app;
static np_app app;
static const np_card_slot *np_card_band(const np_app *a) { return a->card ? &a->slot : NULL; }   /* no shown card here */
static bool np_card_band_hp65(const np_app *a) { return !strcmp(a->kml->model,"65"); }
static void np_cl_bind_slot(np_app *a) { (void)a; }
static void np_cl_clip_holder(HDC dc,RECT band,const np_card_geometry *g) {}
static void np_cl_clip_text(HDC dc,RECT band,bool hp65,unsigned clipped) {}
static struct {bool active,show_text,has_drawn;void *active_sim;int active_library,active_index;void *libraries[1];
  np_card_vector drawn;} np_cl;
static int mode,fits,labels_drawn,drawn_cells,restores,deleted,stock_brush_colors;
static bool contoured;
static intptr_t selected,saved_layer_object;
static WCHAR drawn_id[96];
/* DRAWN: the card has a drawing, shown; SWITCHED: the same card after a click
 * shows its labels as text; NO_ART: no drawing at all. */
enum {NULL_FONT,FAILED_PICTURE,FAILED_BLIT,DRAWN,SWITCHED,NO_ART,UNNAMED};
enum {HEADING_FONT=10,LABEL_FONT=12};
enum {HOLDER_REGION=13,ERROR=0,NULLREGION=1,RGN_AND=1,SIMPLEREGION=2};
static const WCHAR *expected_heading;
#define DC_BRUSH 1
#define TRANSPARENT 1
#define RGB(r,g,b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16)
#define DT_RIGHT 1
#define DT_SINGLELINE 2
#define DT_VCENTER 4
#define DT_NOPREFIX 8
#define DT_LEFT 16
#define DT_END_ELLIPSIS 32
#define DT_CENTER 64
#define DT_WORDBREAK 128
#define HALFTONE 1
#define BI_RGB 0
#define DIB_RGB_COLORS 0
#define SRCCOPY 0
#define GDI_ERROR (-1)
static np_app *np_cl_app(void){return &app;}
static bool np_cl_geometry(np_card_geometry *g) {
  *g=(np_card_geometry){.band={0,0,300,60},.title={0,0,300,14}};
  for(int i=0;i<5;i++)g->label[i]=(np_card_rect){i*60,16,58,44};
  if(contoured)g->clip.count=4;
  return true;
}
/* A curved holder's opening (native/win32_cards.h's np_cl_paint_band_layer): the contour in
 * band pixels, its coverage mask, and the layer blended over the face. */
static np_card_clip np_cl_device_clip(const np_card_clip *clip,RECT content,const np_app *a,RECT band) {
  CHECK(contoured && clip->count==4);
  return *clip;
}
bool np_card_clip_mask(const np_card_clip *clip,int width,int height,uint8_t *mask) {
  CHECK(contoured && clip->count==4 && width==300 && height==60);
  memset(mask,255,(size_t)width*height);
  return true;
}
typedef struct np_test_bitmap *HBITMAP;   /* a pointer, as in <windows.h>: the painter compares it with NULL */
typedef struct {int op,flags,alpha,format;} BLENDFUNCTION;
enum {AC_SRC_OVER=0,AC_SRC_ALPHA=1,LAYER_DC=7,LAYER_BITMAP=20};
static uint32_t layer_pixels[300*60];
static int layers_open;
static HDC CreateCompatibleDC(HDC dc){layers_open++;return LAYER_DC;}
static int DeleteDC(HDC dc){CHECK(dc==LAYER_DC);layers_open--;return 1;}
static HBITMAP CreateDIBSection(HDC dc,const BITMAPINFO *bi,int usage,void **bits,void *section,int offset) {
  CHECK(dc==LAYER_DC && bi->bmiHeader.biWidth==300 && bi->bmiHeader.biHeight==-60);
  *bits=layer_pixels;
  return (HBITMAP)(intptr_t)LAYER_BITMAP;
}
static void OffsetRect(RECT *r,int dx,int dy){r->left+=dx;r->right+=dx;r->top+=dy;r->bottom+=dy;}
static void GdiFlush(void){}
static int GdiAlphaBlend(HDC dc,int x,int y,int w,int h,HDC src,int sx,int sy,int sw,int sh,BLENDFUNCTION blend) {
  CHECK(src==LAYER_DC && w==300 && h==60);
  if(!fits) {
    CHECK(layer_pixels[0] == 0x80121212u);
    if(mode==FAILED_BLIT)return 0;
    drawn_cells++;
  }
  return 1;
}
static RECT np_cl_rect(np_card_rect r,RECT content,np_app *a){return (RECT){r.x,r.y,r.x+r.w,r.y+r.h};}
static void np_cl_wide(const char *s,WCHAR *out,int size){CHECK(mbstowcs(out,s,size)!=(size_t)-1);}
/* One heading, the card's printed name ([CL1-01A]), or its
 * id when the manifest has no name ([CL01]); no compound "; scan" heading. */
static HFONT np_cl_fit_font(HDC dc,int height,int desired,const WCHAR *required,int width) {
  if(!required)return LABEL_FONT;
  CHECK(!wcscmp(required,expected_heading));fits++;
  return mode==NULL_FONT?0:HEADING_FONT;
}
static int SaveDC(HDC dc){
  if(dc==LAYER_DC)saved_layer_object=selected;
  else CHECK(!selected);
  return 1;
}
static int RestoreDC(HDC dc,int saved){CHECK(saved==1);selected=dc==LAYER_DC?saved_layer_object:0;restores++;return 1;}
static HGDIOBJ select_object(HDC dc,HGDIOBJ object){HGDIOBJ old=selected;selected=object;return old;}
#define SelectObject(dc,object) select_object((dc),(HGDIOBJ)(object))
#define DeleteObject(object) delete_object((HGDIOBJ)(object))
static int delete_object(HGDIOBJ object) {
  CHECK(object && object!=selected);
  if(object==HEADING_FONT)deleted++;
  return 1;
}
static int GetTextExtentPoint32W(HDC dc,const WCHAR *text,int count,SIZE *size){size->cx=count*5;size->cy=10;return 1;}
static int DrawTextW(HDC dc,const WCHAR *text,int count,RECT *rect,unsigned flags) {
  if(flags&DT_CENTER){CHECK(selected==LABEL_FONT);labels_drawn++;}
  if(flags&DT_RIGHT){CHECK(wcslen(text)<96);wcscpy(drawn_id,text);}
  return 1;
}
bool np_card_vector_clip(uint32_t *pixels,int w,int h,bool hp65,unsigned clipped,uint32_t background) {
  CHECK(pixels==layer_pixels && w==300 && h==60 && !background);
  memset(pixels,0,(size_t)w*h*sizeof *pixels);
  return true;
}
/* The drawn card's painter is native/card_vector.c's; here only its use counts. */
bool np_card_vector_inserted_in_holder(const np_card_vector *card,uint32_t *pixels,
                                      int width,int height,bool handheld,
                                      double key_a,double key_e,const np_card_clip *clip) {
  CHECK(pixels && width==300 && height==60 && handheld && card==&np_cl.drawn);
  CHECK(contoured ? clip && clip->count==4 : clip==NULL);
  CHECK(card->inserted_scale == 99);
  memset(pixels,0xff,(size_t)width*height*sizeof *pixels);
  pixels[0]=0x80242424u;
  return mode!=FAILED_PICTURE;
}
#define IntersectClipRect(...) ((void)0)
#define FillRect(dc,r,brush) ((void)(dc),(void)(r),(void)(brush))
#define GetStockObject(brush) (brush)
#define CreateSolidBrush(...) ((HBRUSH)2)
#define SetBkMode(...) ((void)0)
#define SetTextColor(...) ((void)0)
static void SetDCBrushColor(HDC dc,uint32_t color) {
  CHECK(color==RGB(36,36,35));
  stock_brush_colors++;
}
static bool np_cl_draw_label(HDC dc,RECT cell,int desired,const char *text) {
  WCHAR wide[64];np_cl_wide(text,wide,64);HGDIOBJ old=SelectObject(dc,LABEL_FONT);
  DrawTextW(dc,wide,-1,&cell,DT_CENTER);SelectObject(dc,old);return true;
}
/* Generated test input is extracted verbatim from native/win32_cards.h. */
#include NP_CL_PAINT_SOURCE
int main(void) {
  kml_button_t keys[5]={0};kml_t kml={.model="67",.button_count=5,.card_scale=99};
  for(int i=0;i<5;i++){keys[i].user_keycode=11+i;keys[i].offset.x=i*60;keys[i].size.width=40;kml.button[i]=&keys[i];}
  app.kml=&kml;app.sim=&app;np_cl.active=true;np_cl.active_sim=app.sim;
  app.card=&app;strcpy(app.slot.title,"Beer law");
  for(int i=0;i<5;i++)strcpy(app.slot.labels[i],"function");
  for(mode=NULL_FONT;mode<=UNNAMED;mode++) {
    fits=labels_drawn=drawn_cells=restores=deleted=stock_brush_colors=0;drawn_id[0]=0;
    np_cl.has_drawn=mode!=NULL_FONT && mode!=NO_ART && mode!=UNNAMED;np_cl.show_text=mode==SWITCHED;
    strcpy(app.slot.name,mode==UNNAMED?"CL01":"CL1-01A");expected_heading=mode==UNNAMED?L"[CL01]":L"[CL1-01A]";
    np_cl_paint(1,(RECT){0,0,300,400},(RECT){0,0,300,400});
    /* np_cl_paint saves the DC once; the text card (every mode but DRAWN) saves it again inside. */
    CHECK(restores==1+(mode!=DRAWN) && !selected && fits==(mode!=DRAWN));
    CHECK(stock_brush_colors==(mode!=DRAWN));
    if(mode==NULL_FONT){CHECK(!drawn_id[0] && !labels_drawn && !drawn_cells && !deleted);continue;}
    if(mode==DRAWN) CHECK(!drawn_id[0] && drawn_cells==1 && labels_drawn==0 && deleted==0);
    else {
      CHECK(!wcscmp(drawn_id,expected_heading) && deleted==1);
      CHECK(drawn_cells==0 && labels_drawn==5);   /* switched to text, unreadable heading, or no drawing: the labels, same heading */
    }
  }
  mode=DRAWN;contoured=true;drawn_cells=restores=fits=0;
  np_cl.has_drawn=true;np_cl.show_text=false;
  strcpy(np_cl.drawn.edge,"Edge label");
  strcpy(np_cl.drawn.title,"Card title");
  np_cl_paint(1,(RECT){0,0,300,400},(RECT){0,0,300,400});
  CHECK(drawn_cells==1 && layers_open==0 && restores==1);
  puts("Complete card, contoured card, failed paint or blit, text toggle and missing font PASS");
  return 0;
}
