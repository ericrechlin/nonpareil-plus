/* SPDX-License-Identifier: GPL-2.0-or-later
 * GDI measurement/drawing adapter; portable card_text.c owns all line layout. */
#ifndef NP_WIN32_CARD_TEXT_H
#define NP_WIN32_CARD_TEXT_H
#include "card_text.h"
#include "card_vector.h"
#include <math.h>
typedef struct {HDC dc;HFONT font;HGDIOBJ original;int em;} np_cl_text_context;
static bool np_cl_text_measure(void *opaque,const char *text,int em,np_card_text_metrics *out) {
  np_cl_text_context *c=opaque;
  if(c->em!=em || !c->font) {
    HFONT next=CreateFontW(-em,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    if(!next)return false;
    SelectObject(c->dc,next);if(c->font)DeleteObject(c->font);c->font=next;c->em=em;
  }
  WCHAR wide[NP_CARD_TEXT_BYTES];if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,wide,NP_CARD_TEXT_BYTES))return false;
  SIZE size;TEXTMETRICW m;int n=(int)wcslen(wide);
  if(!GetTextMetricsW(c->dc,&m) || !GetTextExtentPoint32W(c->dc,wide,n,&size))return false;
  /* Font-cell vertical bounds and conservative side bearings, not just advance.
   * One extra pixel per side covers integer origin/antialias rounding. */
  double left=-1,right=size.cx+1;ABC abc;
  if(n && GetCharABCWidthsW(c->dc,wide[0],wide[0],&abc) && abc.abcA<left)left=abc.abcA;
  if(n && GetCharABCWidthsW(c->dc,wide[n-1],wide[n-1],&abc) && size.cx-abc.abcC>right)right=size.cx-abc.abcC;
  *out=(np_card_text_metrics){size.cx,left,right,m.tmAscent,m.tmDescent,m.tmHeight};return true;
}
static bool np_cl_draw_label(HDC dc,RECT cell,int desired,const char *text) {
  if(!*text)return true;
  int saved=SaveDC(dc);if(!saved)return false;
  IntersectClipRect(dc,cell.left,cell.top,cell.right,cell.bottom);
  np_cl_text_context context={dc,NULL,GetCurrentObject(dc,OBJ_FONT),0};
  np_card_text_box box={cell.left+1,cell.top+1,cell.right-cell.left-2,cell.bottom-cell.top-2};
  if(desired<8)desired=8;if(desired>128)desired=128;
  np_card_text_layout layout;
  /* "UPPER; f: LOWER": the shifted function first, in gold. */
  bool ok=np_card_text_fit_shifted(text,box,desired,8,NP_CARD_TEXT_LINES,NP_CARD_TEXT_CENTER,np_cl_text_measure,&context,&layout);
  if(ok)for(unsigned i=0;i<layout.count;i++) {
    np_card_text_run *run=&layout.runs[i];WCHAR wide[NP_CARD_TEXT_BYTES];np_cl_wide(run->text,wide,NP_CARD_TEXT_BYTES);
    TEXTMETRICW metrics;SIZE size;
    if(!GetTextMetricsW(dc,&metrics) || !GetTextExtentPoint32W(dc,wide,(int)wcslen(wide),&size)){ok=false;break;}
    int left=(int)floor(run->x+.5),top=(int)floor(run->baseline-metrics.tmAscent+.5);
    RECT line={left,top,left+size.cx,top+metrics.tmHeight};
    if(line.left<cell.left || line.right>cell.right || line.top<cell.top || line.bottom>cell.bottom){ok=false;break;}
    /* Wrapping and ellipsis are already complete. Never ask GDI to rewrap or
     * silently clip a partial extra line. Test harness probes unclipped ink. */
    SetTextColor(dc,run->gold?RGB((NP_CARD_VECTOR_YELLOW >> 16) & 255,
                                  (NP_CARD_VECTOR_YELLOW >> 8) & 255, NP_CARD_VECTOR_YELLOW & 255):RGB(255,255,255));
    DrawTextW(dc,wide,-1,&line,DT_CENTER|DT_SINGLELINE|DT_NOPREFIX|DT_NOCLIP);
  }
  SelectObject(dc,context.original);if(context.font)DeleteObject(context.font);RestoreDC(dc,saved);return ok;
}
#endif
