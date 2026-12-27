/* SPDX-License-Identifier: GPL-2.0-or-later
 * Win32-only presentation. Simulator/card API calls stay on the UI thread. */
#ifndef NP_WIN32_CARDS_H
#define NP_WIN32_CARDS_H
#include <math.h>
#include <stdatomic.h>
#include <wctype.h>
#include "win32_ux.h"
#include "card_library.h"
#include "card_catalog_limits.h"
#include "card_presentation.h"
#include "card_vector.h"
#define NP_CL_LIBRARIES NP_CARD_CATALOG_COLLECTIONS
typedef struct {
  atomic_uint references;
  atomic_bool done;
  np_card_hp41_job *job;
  const char *proof;
  sim_t *sim;
  int library, index;
} np_cl_validation;

#define NP_CL_VALIDATION_TIMER 0x4141
#define NP_CL_HP41_REFRESH_TIMER 0x4142
#define NP_CL_PREVIEW_RESIZE_TIMER 0x4143
static uint64_t np_cl_hp41_environment;
static struct {
  HWND window,owner,list,status,preview,search;
  HFONT font;
  np_app **app;
  np_card_library *libraries[NP_CL_LIBRARIES];
  char paths[NP_CL_LIBRARIES][4096];
  bool bundled[NP_CL_LIBRARIES];
  unsigned count;
  char notes[1024];   /* what discovery left out of the cards folder, and why */
  int selected_library,selected_index,active_library,active_index;
  sim_t *active_sim;
  bool active,all_models,rebuilding,show_text,has_drawn;
  np_card_vector drawn;   /* the drawn card, <card>.vector */
  np_card_vector previewed;   /* the selected card's drawing, shown in the window */
  bool has_preview,preview_text;
  HBITMAP preview_bitmap;
  int preview_width,preview_height;
  bool preview_resizing;
  int listed_kind;
  np_cl_validation *validation;
} np_cl;
/* Cards are drawn cards by default: the card shows its
 * drawing (<card>.vector), a click on the card in the window switches it to its
 * labels as text and back, and one setting says which a card starts with. A
 * card with no drawing shows its text and cannot be switched. The host may
 * seed/persist the setting. */
static void np_cl_free_pictures(void) {
  np_card_vector_free(&np_cl.drawn);np_cl.has_drawn=false;
}
static np_app *np_cl_app(void) {return np_cl.app?*np_cl.app:NULL;}
static bool np_cl_confirm_card(HWND w,np_app **current,const char *path) {
  np_app *a=*current;
  const char *warning=np_card_erase_warning(a,path);
  if(!warning)return true;
  sim_t *sim=a->sim;
  return MessageBoxA(w,warning,"Blank card",MB_OKCANCEL|MB_ICONWARNING|MB_DEFBUTTON2)==IDOK &&
         a==*current && sim==a->sim;
}
static void np_cl_wide(const char *s,WCHAR *out,int size) {
  if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,out,size))out[0]=0;
}
/* Standard Windows EDIT controls display CRLF. Stored labels use LF. */
static void np_cl_edit_wide(const char *s,WCHAR *out,int size) {
  char crlf[160];int n=0;
  const char *shift=strchr(s,'\n')?NULL:strstr(s,"; f:");
  while(*s && n+2<(int)sizeof crlf) {
    if(s==shift){crlf[n++]='\r';crlf[n++]='\n';s+=2;continue;}
    if(*s=='\n' && (!n || crlf[n-1]!='\r'))crlf[n++]='\r';
    crlf[n++]=*s++;
  }
  crlf[n]=0;np_cl_wide(crlf,out,size);
}
static void np_cl_edit_lf(WCHAR *s) {
  WCHAR *out=s;
  for(;*s;s++)if(*s!='\r' || s[1]!='\n')*out++=*s;
  *out=0;
}
static void np_cl_status(const char *s) {
  WCHAR text[sizeof np_cl.notes];
  np_cl_wide(s,text,ARRAYSIZE(text));
  SetWindowTextW(np_cl.status,text);
}
static bool np_cl_compatible(const np_card_entry *e) {
  np_app *a=np_cl_app();if(!a || !e)return false;
  return np_card_compatible(a,e);
}
static int np_cl_kind(void) {
  np_app *a=np_cl_app();if(!a)return -1;
  if(!strcmp(a->kml->model,"65"))return NP_CARD_HP65_PROG;
  if(np_capabilities(a)&NP_CAP_HP41_CARD_READER)return 3;
  if(np_capabilities(a)&NP_CAP_HP41)return 4;
  if(!strcmp(a->kml->model,"67"))return NP_CARD_HP67_XML;
  /* The two models share a card format but each lists its own Standard Pac. */
  if(!strcmp(a->kml->model,"97"))return 5;
  return -1;
}
static bool np_cl_rows(void);
static void np_cl_selection(void);
static void np_cl_clear_active(void) {
  np_cl.active=false;np_cl.active_sim=NULL;np_cl_free_pictures();
  if(np_cl.window) {
    if(np_cl.listed_kind!=np_cl_kind())np_cl_rows();
    else if(np_cl.validation || (np_capabilities(np_cl_app()) & NP_CAP_HP41))np_cl_selection();
  }
  if(np_cl.owner)InvalidateRect(np_cl.owner,NULL,FALSE);
}
/* Overlay stays in the loaded skin's card band. No extra client strip. */
static int np_cl_strip_height(void) {return 0;}
static bool np_cl_geometry(np_card_geometry *g) {
  np_app *a=np_cl_app();if(!a)return false;
  np_card_rect keys[5];
  for(int i=0;i<5;i++) {
    kml_button_t *key=NULL;
    for(int j=0;j<a->kml->button_count;j++)if(a->kml->button[j] && a->kml->button[j]->user_keycode==11+i){key=a->kml->button[j];break;}
    if(!key)return false;
    keys[i]=(np_card_rect){key->offset.x,key->offset.y,key->size.width,key->size.height};
  }
  if(!np_card_geometry_make_skin_cached(a, keys,g))return false;   /* every paint and click asks */
  if (g->clip.count && !g->clip.stock) {
    /* Expand the raster to the full width of the contour. Keep the text
       cells inside the original inscribed window. */
    double left = g->clip.point[0].x, right = left;
    for (int i = 1; i < g->clip.count; i++) {
      left = fmin(left, g->clip.point[i].x);
      right = fmax(right, g->clip.point[i].x);
    }
    g->band.x = (int)floor(left);
    g->band.w = (int)ceil(right) - g->band.x;
  }
  /* Custom skins may place other controls in the proposed gap. Never cover
   * any key or switch. Such skins keep labels in the library editor. */
  for(int j=0;j<a->kml->button_count;j++)if(a->kml->button[j]) {
    kml_button_t *k=a->kml->button[j];
    if(np_card_rect_overlap(g->band,(np_card_rect){k->offset.x,k->offset.y,k->size.width,k->size.height}))return false;
  }
  for(int j=0;j<KML_MAX_SWITCH;j++)if(a->kml->kswitch[j]) {
    kml_switch_t *k=a->kml->kswitch[j];
    if(np_card_rect_overlap(g->band,(np_card_rect){k->offset.x,k->offset.y,k->size.width,k->size.height}))return false;
  }
  if(np_card_rect_overlap(g->band,(np_card_rect){a->kml->display_offset.x,a->kml->display_offset.y,a->kml->display_size.width,a->kml->display_size.height}))return false;
  return true;
}
static RECT np_cl_rect(np_card_rect r,RECT content,np_app *a) {
  return (RECT){content.left+MulDiv(r.x,content.right-content.left,a->width),
    content.top+MulDiv(r.y,content.bottom-content.top,a->height),
    content.left+MulDiv(r.x+r.w,content.right-content.left,a->width),
    content.top+MulDiv(r.y+r.h,content.bottom-content.top,a->height)};
}
/* Fit actual GDI line metrics, not nominal em height. Optional required text
 * (the card ID) must fit in full; it is never sent through title ellipsis. */
static HFONT np_cl_fit_font(HDC dc,int height,int desired,const WCHAR *required,int width) {
  if(height<=0 || width<=0)return NULL;
  if(desired<1)desired=1;
  for(int em=desired;em>=1;em--) {
    HFONT font=CreateFontW(-em,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    if(!font)return NULL;
    HGDIOBJ previous=SelectObject(dc,font);TEXTMETRICW metrics;SIZE extent={0};
    bool fits=GetTextMetricsW(dc,&metrics) && metrics.tmHeight<=height;
    if(required)fits=fits && GetTextExtentPoint32W(dc,required,(int)wcslen(required),&extent) && extent.cx<=width;
    SelectObject(dc,previous);
    if(fits)return font;
    DeleteObject(font);
  }
  return NULL;
}
#include "win32_card_text.h"
static void np_cl_packaged(void);
static void np_cl_bind_slot(np_app *a) {
  if (np_cl.active && a->sim==np_cl.active_sim) return;
  np_cl_free_pictures();
  np_cl.active=true;
  np_cl.active_sim=a->sim;
  np_cl.active_library=np_cl.active_index=-1;
  np_cl.show_text=false;
  const np_card_slot *s=np_card_band(a);   /* the shown card first (548c) */
  if (!s) return;
  if (!s->labelled && *s->id) {
    if (!np_cl.count) np_cl_packaged();
    for (unsigned l=0; l<np_cl.count; l++)
      for (size_t i=0; i<np_card_count(np_cl.libraries[l]); i++) {
        const np_card_entry *e=np_card_entry_at(np_cl.libraries[l],i);
        if (strcmp(e->pac,s->pac) || strcmp(e->card,s->id) ||
            strcmp(e->file,s->file)) continue;
        np_cl.active_library=l;
        np_cl.active_index=i;
        char path[4096];
        if (np_card_data_path(np_cl.libraries[l],i,path,sizeof path))
          np_cl.has_drawn=np_card_vector_load_sidecar(path,&np_cl.drawn);
        goto ready;
      }
  }
ready:
  if (np_cl.has_drawn || s->labelled || !*s->id || s->source_hp65) {
    np_card_vector_slot(a,&np_cl.drawn,np_cl.has_drawn);
    np_cl.has_drawn=true;
  }
}

static void np_cl_clip_text(HDC dc, RECT band, bool hp65, unsigned clipped) {
  double outline[NP_CARD_OUTLINE_POINTS][2];
  POINT points[NP_CARD_OUTLINE_POINTS];
  int n = np_card_vector_outline(band.right-band.left, band.bottom-band.top, hp65, clipped, outline);
  for (int i = 0; i < n; i++)
    points[i] = (POINT){band.left + lround(outline[i][0]), band.top + lround(outline[i][1])};
  HRGN clip=CreatePolygonRgn(points,n,WINDING);
  if (clip) { ExtSelectClipRgn(dc,clip,RGN_AND); DeleteObject(clip); }
}

static np_card_clip np_cl_device_clip(const np_card_clip *clip, RECT content, const np_app *a,
                                       RECT band) {
  np_card_clip result = {.count = clip->count, .stock = clip->stock};
  double sx = (content.right - content.left) / (double)a->width;
  double sy = (content.bottom - content.top) / (double)a->height;
  for (int i = 0; i < clip->count; i++) {
    result.point[i].x = content.left + clip->point[i].x * sx - band.left;
    result.point[i].y = content.top + clip->point[i].y * sy - band.top;
  }
  return result;
}

static void np_cl_clip_holder(HDC dc, RECT band, const np_card_geometry *g) {
  if (g->insets[0] || g->insets[1] || g->insets[2] || g->insets[3]) {
    double scale = (band.right - band.left) / (double)g->band.w;
    POINT p[] = {{band.left + lround(g->insets[0]*scale), band.top},
                 {band.right - lround(g->insets[1]*scale), band.top},
                 {band.right - lround(g->insets[2]*scale), band.bottom},
                 {band.left + lround(g->insets[3]*scale), band.bottom}};
    HRGN clip = CreatePolygonRgn(p, 4, WINDING);
    if (clip) { ExtSelectClipRgn(dc, clip, RGN_AND); DeleteObject(clip); }
  }
}

static HBITMAP np_cl_card_dib(HDC layer, int w, int h, uint32_t **pixels) {
  BITMAPINFO bi = {0};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bi.bmiHeader.biWidth = w;
  bi.bmiHeader.biHeight = -h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  bi.bmiHeader.biCompression = BI_RGB;
  return CreateDIBSection(layer, &bi, DIB_RGB_COLORS, (void **)pixels, NULL, 0);
}

/* GDI consumes premultiplied pixels. The card buffer is straight ARGB
   until this point, so the holder can supply its own subpixel coverage. */
static bool np_cl_blend_layer(HDC dc, HDC layer, RECT band, uint32_t *pixels, const uint8_t *mask) {
  int w = band.right - band.left, h = band.bottom - band.top;
  for (size_t i = 0; i < (size_t)w * h; i++) {
    uint32_t p = pixels[i];
    unsigned alpha = p >> 24;
    if (mask) alpha = (alpha * mask[i] + 127) / 255;
    uint32_t premultiplied = alpha << 24;
    for (int shift = 0; shift < 24; shift += 8)
      premultiplied |= ((((p >> shift) & 255) * alpha + 127) / 255) << shift;
    pixels[i] = premultiplied;
  }
  BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
  return GdiAlphaBlend(dc, band.left, band.top, w, h, layer, 0, 0, w, h, blend);
}

static HBRUSH np_cl_stock_brush(HDC dc) {
  SetDCBrushColor(dc,RGB((NP_CARD_STOCK >> 16) & 255,(NP_CARD_STOCK >> 8) & 255,NP_CARD_STOCK & 255));
  return (HBRUSH)GetStockObject(DC_BRUSH);
}
static void np_cl_paint_text(HDC dc, np_app *a, RECT content, RECT band,
                             const np_card_geometry *g) {
  int saved=SaveDC(dc);if(!saved)return;
  RECT title=np_cl_rect(g->title,content,a);
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
  int size=title.bottom-title.top;
  int pad=size>=12?1:0;title.top+=pad;title.bottom-=pad;
  /* The card's printed name and side ("BD1-04A",
   * "BD1-04A-2"), the same string the library list and the web and Android
   * show (np_card_display_name). */
  const np_card_slot *s=np_card_band(a);
  WCHAR name[80],id[96],identifier[32];np_cl_wide(s->title,name,80);np_cl_wide(s->name,identifier,32);
  swprintf(id,96,*identifier ? L"[%ls]" : L"",identifier);
  HBRUSH stock=np_cl_stock_brush(dc);
  FillRect(dc,&band,stock);
  HFONT font=np_cl_fit_font(dc,title.bottom-title.top,size,id,title.right-title.left);
  if(!font){RestoreDC(dc,saved);return;}
  int label_size=size*3/4;if(label_size<1)label_size=1;
  SelectObject(dc,font);
  SIZE id_size;GetTextExtentPoint32W(dc,id,(int)wcslen(id),&id_size);
  RECT id_cell=title;id_cell.left=id_cell.right-id_size.cx;
  RECT name_cell=title;name_cell.right=id_cell.left-3;
  DrawTextW(dc,id,-1,&id_cell,DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
  if(name_cell.right>name_cell.left)
    DrawTextW(dc,name,-1,&name_cell,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
  for(int i=0;i<5;i++) {
    RECT cell=np_cl_rect(g->label[i],content,a);
    /* Also clears all partial regions if a GDI operation failed. */
    FillRect(dc,&cell,stock);
    np_cl_draw_label(dc,cell,label_size,s->labels[i]);
  }
  RestoreDC(dc,saved);if(font)DeleteObject(font);
}

/* Paint either version of the card in a layer. Apply the holder's coverage
   after the stock outline, so the face shows through the cuts and the bezel. */
static bool np_cl_paint_band_layer(HDC dc, np_app *a, RECT content, RECT band,
                                   const np_card_geometry *g, double key_a, double key_e) {
  int w = band.right - band.left, h = band.bottom - band.top;
  if (w < 1 || h < 1 || w > 16384 || h > 16384) return false;
  bool handheld = strcmp(a->kml->model, "97") != 0;
  np_card_clip opening = {0};
  uint8_t *mask = NULL;
  if (g->clip.count) {
    opening = np_cl_device_clip(&g->clip, content, a, band);
    mask = malloc((size_t)w * h);
    if (!mask || !np_card_clip_mask(&opening, w, h, mask)) {
      free(mask);
      return false;
    }
  } else if (!handheld || np_cl.drawn.source_hp65) {
    const int *inset = g->insets;
    double scale = np_cl.drawn.source_hp65 ? w / (double)g->band.w : 0;
    opening = (np_card_clip){.count=4,.point={
      {lround(inset[0]*scale),0}, {w-lround(inset[1]*scale),0},
      {w-lround(inset[2]*scale),h}, {lround(inset[3]*scale),h}
    }};
  }

  HDC layer = CreateCompatibleDC(dc);
  uint32_t *pixels = NULL;
  HBITMAP dib = layer ? np_cl_card_dib(layer, w, h, &pixels) : NULL;
  bool ok = false;
  if (dib) {
    HGDIOBJ old = SelectObject(layer, dib);
    bool picture = np_cl.has_drawn && !np_cl.show_text &&
      np_card_vector_inserted_in_holder(&np_cl.drawn, pixels, w, h, handheld, key_a, key_e,
                                         opening.count ? &opening : NULL);
    if (picture) ok = np_cl_blend_layer(dc, layer, band, pixels, opening.stock ? NULL : mask);
    if (!ok) {
      RECT local = content;
      OffsetRect(&local, -band.left, -band.top);
      np_cl_paint_text(layer, a, local, (RECT){0,0,w,h}, g);
      GdiFlush();
      ok = np_card_vector_clip(pixels, w, h, np_card_band_hp65(a), np_card_band(a)->clipped, 0) &&
        np_cl_blend_layer(dc, layer, band, pixels, mask);
    }
    SelectObject(layer, old);
    DeleteObject(dib);
  }
  if (layer) DeleteDC(layer);
  free(mask);
  return ok;
}

static void np_cl_paint(HDC dc,RECT client,RECT content) {
  (void)client;np_app *a=np_cl_app();np_card_geometry g;
  if(!np_card_band(a) || !np_cl_geometry(&g))return;
  np_cl_bind_slot(a);
  int saved=SaveDC(dc);if(!saved)return;
  RECT band=np_cl_rect(g.band,content,a);
  IntersectClipRect(dc,band.left,band.top,band.right,band.bottom);
  if (!g.clip.count) np_cl_clip_holder(dc, band, &g);
  RECT first=np_cl_rect(g.label[0],content,a),last=np_cl_rect(g.label[4],content,a);
  double key_a=(first.left+first.right)*0.5-band.left, key_e=(last.left+last.right)*0.5-band.left;
  np_cl.drawn.inserted_scale=a->kml->card_scale;
  if (!np_cl_paint_band_layer(dc, a, content, band, &g, key_a, key_e) && !g.clip.count) {
    np_cl_clip_text(dc, band, np_card_band_hp65(a), np_card_band(a)->clipped);
    np_cl_paint_text(dc, a, content, band, &g);
  }
  RestoreDC(dc,saved);
}
static INT_PTR CALLBACK np_cl_label_dialog(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  if (msg==WM_INITDIALOG) {
    np_app *a=(np_app *)lp;
    const np_card_slot *s=np_card_band(a);   /* Label Card letters the shown card first (548c) */
    SetWindowLongPtr(w,DWLP_USER,lp);
    SetDlgItemTextA(w,416,!strcmp(a->kml->model,"65")?
      "A-E: up to 3 lines each. Press Enter for a new line.":
      "A-E: up to 2 lines each. Press Enter for a new line.");
    for (int i=0; i<6; i++) {
      WCHAR value[80];
      if(i)np_cl_edit_wide(s->labels[i-1],value,80);
      else np_cl_wide(s->title,value,80);
      SetDlgItemTextW(w,410+i,value);
      SendDlgItemMessageW(w,410+i,EM_SETLIMITTEXT,i?42:79,0);
    }
    return TRUE;
  }
  if (msg!=WM_COMMAND) return FALSE;
  if (LOWORD(wp)==IDCANCEL) { EndDialog(w,IDCANCEL);return TRUE; }
  if (LOWORD(wp)!=IDOK) return FALSE;
  np_app *a=(np_app *)GetWindowLongPtr(w,DWLP_USER);
  char values[6][320];const char *labels[5];
  for (int i=0; i<6; i++) {
    WCHAR value[80];GetDlgItemTextW(w,410+i,value,80);np_cl_edit_lf(value);
    if (!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,values[i],320,NULL,NULL)) return TRUE;
    if (i) labels[i-1]=values[i];
  }
  if (np_card_label(a,values[0],labels)) EndDialog(w,IDOK);
  else MessageBoxW(w,L"Check the line limit and use at most 79 UTF-8 bytes for the title and 39 for each key.",L"Label Card",MB_OK);
  return TRUE;
}

/* The selected card starts with its drawing when available. A click switches
 * between drawing and text, as on the faceplate. */
static uint32_t np_cl_argb(COLORREF c) {
  return 0xff000000u|((uint32_t)GetRValue(c)<<16)|((uint32_t)GetGValue(c)<<8)|GetBValue(c);
}
static void np_cl_preview_text(HDC dc,RECT card,const np_card_entry *e) {
  FillRect(dc,&card,np_cl_stock_brush(dc));
  int w=card.right-card.left,h=card.bottom-card.top,pad=w/60;
  RECT title={card.left+2*pad,card.top+h/10,card.right-2*pad,card.top+h*3/10};
  WCHAR name[96],id[48],identifier[40];
  np_cl_wide(e->title,name,96);np_cl_wide(np_card_display_name(e),identifier,40);
  swprintf(id,48,L"[%ls]",identifier);
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
  HFONT font=np_cl_fit_font(dc,title.bottom-title.top,title.bottom-title.top,id,title.right-title.left);
  if(font) {
    HGDIOBJ previous=SelectObject(dc,font);SIZE id_size;
    GetTextExtentPoint32W(dc,id,(int)wcslen(id),&id_size);
    RECT id_cell=title,name_cell=title;id_cell.left=id_cell.right-id_size.cx;name_cell.right=id_cell.left-pad;
    DrawTextW(dc,id,-1,&id_cell,DT_RIGHT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    if(name_cell.right>name_cell.left)
      DrawTextW(dc,name,-1,&name_cell,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,previous);DeleteObject(font);
  }
  int top=title.bottom+h/10,size=(card.bottom-pad-top)/3;
  for(int i=0;i<5;i++) {
    RECT cell={card.left+pad+i*(w-2*pad)/5,top,card.left+pad+(i+1)*(w-2*pad)/5-pad/2,card.bottom-pad};
    np_cl_draw_label(dc,cell,size,e->key_labels[i]);
  }
}
static void np_cl_preview_reset(void) {
  if(np_cl.preview_bitmap)DeleteObject(np_cl.preview_bitmap);
  np_cl.preview_bitmap=NULL;
}
static void np_cl_preview_card(HDC dc,RECT card,const np_card_entry *e) {
  const int width=card.right-card.left,height=card.bottom-card.top;
  FillRect(dc,&card,GetSysColorBrush(COLOR_BTNFACE));
  if(np_cl.has_preview && !np_cl.preview_text) {
    uint32_t *pixels=malloc((size_t)width*height*sizeof *pixels);
    if(pixels && np_card_vector_paint(&np_cl.previewed,pixels,width,height,np_cl_argb(GetSysColor(COLOR_BTNFACE)))) {
      BITMAPINFO bi={0};
      bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-height;
      bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
      StretchDIBits(dc,card.left,card.top,width,height,0,0,width,height,pixels,&bi,DIB_RGB_COLORS,SRCCOPY);
      free(pixels);return;
    }
    free(pixels);
  }
  bool hp65 = e->kind == NP_CARD_HP65_PROG;
  HDC layer = CreateCompatibleDC(dc);
  uint32_t *pixels = NULL;
  HBITMAP dib = layer ? np_cl_card_dib(layer, width, height, &pixels) : NULL;
  bool ok = false;
  if (dib) {
    HGDIOBJ old = SelectObject(layer, dib);
    np_cl_preview_text(layer, (RECT){0,0,width,height}, e);
    GdiFlush();
    ok = np_card_vector_clip(pixels, width, height, hp65, 3, 0) &&
      np_cl_blend_layer(dc, layer, card, pixels, NULL);
    SelectObject(layer, old);
    DeleteObject(dib);
  }
  if (layer) DeleteDC(layer);
  if (ok) return;
  int saved=SaveDC(dc);
  if (!saved) return;
  np_cl_clip_text(dc,card,hp65,3);
  np_cl_preview_text(dc,card,e);
  RestoreDC(dc,saved);
}
static void np_cl_preview_paint(HWND w,HDC dc) {
  RECT r;GetClientRect(w,&r);
  HBRUSH face=GetSysColorBrush(COLOR_BTNFACE);
  const np_card_entry *e=np_cl.selected_library<0 ? NULL :
    np_card_entry_at(np_cl.libraries[np_cl.selected_library],np_cl.selected_index);
  /* Keep the selected card's complete image while the preview is resizing. */
  int width=r.right,height=(int)(width/NP_CARD_VECTOR_ASPECT+.5);
  if(height>r.bottom){height=r.bottom;width=(int)(height*NP_CARD_VECTOR_ASPECT+.5);}
  if(!e || width<8 || height<2){FillRect(dc,&r,face);return;}
  RECT card={(r.right-width)/2,(r.bottom-height)/2,0,0};
  card.right=card.left+width;card.bottom=card.top+height;
  HDC buffer=CreateCompatibleDC(dc);
  bool drawn=false;
  if(buffer) {
    if(!np_cl.preview_bitmap || (!np_cl.preview_resizing &&
        (width!=np_cl.preview_width || height!=np_cl.preview_height))) {
      HBITMAP bitmap=CreateCompatibleBitmap(dc,width,height);
      if(bitmap) {
        HGDIOBJ old=SelectObject(buffer,bitmap);
        np_cl_preview_card(buffer,(RECT){0,0,width,height},e);
        SelectObject(buffer,old);
        np_cl_preview_reset();
        np_cl.preview_bitmap=bitmap;
        np_cl.preview_width=width;np_cl.preview_height=height;
      }
    }
    if(np_cl.preview_bitmap) {
      HGDIOBJ old=SelectObject(buffer,np_cl.preview_bitmap);
      drawn=StretchBlt(dc,card.left,card.top,width,height,buffer,0,0,
                       np_cl.preview_width,np_cl.preview_height,SRCCOPY);
      SelectObject(buffer,old);
    }
    DeleteDC(buffer);
  }
  if(!drawn)np_cl_preview_card(dc,card,e);
  /* Clear the margins without erasing the card in the visible DC. */
  FillRect(dc,&(RECT){0,0,r.right,card.top},face);
  FillRect(dc,&(RECT){0,card.bottom,r.right,r.bottom},face);
  FillRect(dc,&(RECT){0,card.top,card.left,card.bottom},face);
  FillRect(dc,&(RECT){card.right,card.top,r.right,card.bottom},face);
}
static LRESULT CALLBACK np_cl_preview_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);np_cl_preview_paint(w,dc);EndPaint(w,&ps);return 0;}
  if(msg==WM_ERASEBKGND)return 1;
  if(msg==WM_SIZE){
    np_cl.preview_resizing=SetTimer(w,NP_CL_PREVIEW_RESIZE_TIMER,100,NULL)!=0;
    InvalidateRect(w,NULL,FALSE);return 0;
  }
  if(msg==WM_TIMER && wp==NP_CL_PREVIEW_RESIZE_TIMER){
    KillTimer(w,NP_CL_PREVIEW_RESIZE_TIMER);np_cl.preview_resizing=false;
    InvalidateRect(w,NULL,FALSE);return 0;
  }
  if(msg==WM_SYSCOLORCHANGE){np_cl_preview_reset();InvalidateRect(w,NULL,FALSE);return 0;}
  if(msg==WM_DESTROY){np_cl_preview_reset();np_cl.preview_resizing=false;return 0;}
  if(msg==WM_LBUTTONDOWN && np_cl.has_preview){
    np_cl.preview_text=!np_cl.preview_text;np_cl_preview_reset();InvalidateRect(w,NULL,FALSE);return 0;
  }
  if(msg==WM_SETCURSOR && np_cl.has_preview){SetCursor(LoadCursor(NULL,IDC_HAND));return TRUE;}
  return DefWindowProcW(w,msg,wp,lp);
}
static void np_cl_preview_load(void) {
  np_cl_preview_reset();
  np_card_vector_free(&np_cl.previewed);np_cl.has_preview=false;
  np_cl.preview_text=false;
  char path[4096];
  if(np_cl.selected_library>=0 &&
     np_card_data_path(np_cl.libraries[np_cl.selected_library],(size_t)np_cl.selected_index,path,sizeof path))
    np_cl.has_preview=np_card_vector_load_sidecar(path,&np_cl.previewed);
  if(np_cl.preview)InvalidateRect(np_cl.preview,NULL,FALSE);
}
static void np_cl_validation_release(np_cl_validation *validation) {
  if (validation && atomic_fetch_sub(&validation->references, 1) == 1) {
    np_card_hp41_job_free(validation->job);
    free(validation);
  }
}

static DWORD WINAPI np_cl_validation_run(void *data) {
  np_cl_validation *validation = data;
  if (atomic_load(&validation->references) > 1)
    validation->proof = np_card_hp41_job_run(validation->job);
  atomic_store(&validation->done, true);
  np_cl_validation_release(validation);
  return 0;
}

static void np_cl_validation_clear(void) {
  if (np_cl.window) KillTimer(np_cl.window, NP_CL_VALIDATION_TIMER);
  np_cl_validation_release(np_cl.validation);
  np_cl.validation = NULL;
}

static bool np_cl_validation_start(np_app *app, int library, int index) {
  np_cl_validation *validation = calloc(1, sizeof *validation);
  if (!validation) return false;
  atomic_init(&validation->references, 2);
  atomic_init(&validation->done, false);
  validation->sim = app->sim;
  validation->library = library;
  validation->index = index;
  char path[4200];
  if (np_card_data_path(np_cl.libraries[library], index, path, sizeof path))
    validation->job = np_card_hp41_job_create(app, path);
  if (!QueueUserWorkItem(np_cl_validation_run, validation, WT_EXECUTELONGFUNCTION)) {
    np_cl_validation_release(validation);
    np_cl_validation_release(validation);
    return false;
  }
  np_cl.validation = validation;
  SetTimer(np_cl.window, NP_CL_VALIDATION_TIMER, 35, NULL);
  return true;
}

static void np_cl_selection(void) {
  if(np_cl.rebuilding)return;
  int row=ListView_GetNextItem(np_cl.list,-1,LVNI_SELECTED);
  if(row<0){
    /* ListView briefly deselects during focus/show and row transitions.
     * Keep the card shown until a different entry is actually selected. */
    if(np_cl.selected_library>=0)return;
    np_cl.selected_library=-1;np_cl.selected_index=-1;
    EnableWindow(GetDlgItem(np_cl.window,2102),FALSE);
    EnableWindow(GetDlgItem(np_cl.window,2108),FALSE);
    np_cl_preview_load();
    return;
  }
  LVITEMA item={0};item.mask=LVIF_PARAM;item.iItem=row;
  if(!ListView_GetItem(np_cl.list,&item))return;
  int library=(int)((unsigned)item.lParam>>16),index=(int)((unsigned)item.lParam&65535);
  const np_card_entry *e=np_card_entry_at(np_cl.libraries[library],index);
  if(library!=np_cl.selected_library || index!=np_cl.selected_index) {
    np_cl.selected_library=library;np_cl.selected_index=index;
    np_cl_preview_load();
    np_cl_status(e->provenance);
  }
  np_app *app = np_cl_app();
  unsigned caps = app ? np_capabilities(app) : 0;
  bool native = np_cl_compatible(e);
  if ((caps & NP_CAP_HP41) != 0) np_cl_hp41_environment = np_card_hp41_environment(app);
  bool owns_hp65 = (caps & NP_CAP_HP41_CARD_READER) && e->kind == NP_CARD_HP65_PROG &&
      !np_cl.bundled[library];
  if (np_cl.validation && (!owns_hp65 || np_cl.validation->sim != app->sim ||
      np_cl.validation->library != library || np_cl.validation->index != index))
    np_cl_validation_clear();
  char detail[384], ticket[NP_CARD_TRANSLATION_TICKET];
  const char *action = native ? "Load card" : "Incompatible";
  bool ready = native;
  if (caps & NP_CAP_HP41) {
    action = np_card_hp41_is_program(np_cl.libraries[library], index) ? "Translate card" : "Load card";
    ready = false;
    if (owns_hp65 && !np_cl.validation && !np_cl_validation_start(app, library, index)) {
      np_cl_status("The card reader preview could not start.");
    } else if (owns_hp65 && !atomic_load(&np_cl.validation->done)) {
      action = "Validating...";
      np_cl_status(e->provenance);
    } else {
      const char *proof = owns_hp65 ? np_cl.validation->proof : NULL;
      np_card_hp41_status status = np_card_hp41_preview(app, np_cl.libraries[library], index,
          np_cl.bundled[library], proof, ticket, detail, sizeof detail);
      ready = status == NP_CARD_HP41_READY;
      if (status == NP_CARD_HP41_INCOMPATIBLE) action = "Incompatible";
      np_cl_status(ready ? e->provenance : detail);
    }
  } else if (np_card_translation_candidate(app, e)) {
    ready = np_card_translation_offer(app, np_cl.libraries[library], index, np_cl.bundled[library],
                                      ticket, detail, sizeof detail);
    action = ready ? "Translate card" : "Incompatible";
    np_cl_status(ready ? e->provenance : detail);
  } else if (!native) {
    np_cl_status("This card is incompatible with the current calculator.");
  }
  SetWindowTextA(GetDlgItem(np_cl.window,2102), action);
  EnableWindow(GetDlgItem(np_cl.window,2102), ready);
  EnableWindow(GetDlgItem(np_cl.window,2108),np_card_can_show(app,e));

}
/* Rows hold (library << 16) | index; they list in np_card_entry_order (130). */
static const char *np_cl_filter_model(void) {
  np_app *a=np_cl_app();
  return !np_cl.all_models && a && a->kml ? a->kml->model : NULL;
}
static int np_cl_row_order(const void *x,const void *y) {
  unsigned a=*(const unsigned *)x,b=*(const unsigned *)y;
  int c=np_card_entry_order(np_card_entry_at(np_cl.libraries[a>>16],a&65535),
                            np_card_entry_at(np_cl.libraries[b>>16],b&65535),np_cl_filter_model());
  return c?c:(a<b?-1:a>b);
}
/* Match the web search fields, plus the abbreviated pac label in this list. */
static bool np_cl_matches(const np_card_entry *e,const WCHAR *query) {
  if(!*query)return true;
  char pac[NP_CARD_PAC_LABEL_SIZE], details[512];
  WCHAR wide[ARRAYSIZE(details)];
  np_card_pac_label(e,"",pac,sizeof pac);
  snprintf(details,sizeof details,"%s %s %s %s %s",e->pac_name,pac,e->card,
           np_card_display_name(e),e->title);
  np_cl_wide(details,wide,ARRAYSIZE(wide));
  CharLowerBuffW(wide,(DWORD)wcslen(wide));
  return wcsstr(wide,query)!=NULL;
}

static bool np_cl_rows(void) {
  WCHAR search[256];
  GetWindowTextW(np_cl.search,search,ARRAYSIZE(search));
  WCHAR *query=search;
  while(iswspace(*query))query++;
  size_t length=wcslen(query);
  while(length && iswspace(query[length-1]))query[--length]=0;
  CharLowerBuffW(query,(DWORD)length);
  size_t total=0;
  for(unsigned l=0;l<np_cl.count;l++)total+=np_card_count(np_cl.libraries[l]);
  unsigned *rows=malloc((total?total:1)*sizeof *rows);
  if(!rows)return false;
  const char *model=np_cl_filter_model();
  char pac[NP_CARD_PAC_LABEL_SIZE];
  size_t n=0;
  for(unsigned l=0;l<np_cl.count;l++)for(size_t i=0;i<np_card_count(np_cl.libraries[l]);i++) {
    const np_card_entry *e=np_card_entry_at(np_cl.libraries[l],i);
    if((np_cl.all_models || np_cl_kind()==4 || np_cl_compatible(e) || np_card_translation_candidate(np_cl_app(),e)) &&
       np_card_pac_label(e,model,pac,sizeof pac) &&
       np_cl_matches(e,query))rows[n++]=(l<<16)|(unsigned)i;
  }
  qsort(rows,n,sizeof *rows,np_cl_row_order);
  int selected=0, old_library=np_cl.selected_library, old_index=np_cl.selected_index;
  np_cl.rebuilding=true;np_cl.selected_library=np_cl.selected_index=-1;
  np_cl.listed_kind=np_cl_kind();
  SendMessageW(np_cl.list,WM_SETREDRAW,FALSE,0);
  ListView_DeleteAllItems(np_cl.list);
  for(size_t k=0;k<n;k++) {
    unsigned l=rows[k]>>16,i=rows[k]&65535;
    const np_card_entry *e=np_card_entry_at(np_cl.libraries[l],i);WCHAR text[256];
    LVITEMW item={0};item.mask=LVIF_TEXT|LVIF_PARAM;item.iItem=ListView_GetItemCount(np_cl.list);
    np_card_pac_label(e,model,pac,sizeof pac);
    np_cl_wide(pac,text,256);item.pszText=text;item.lParam=(LPARAM)((l<<16)|i);
    int row=(int)SendMessageW(np_cl.list,LVM_INSERTITEMW,0,(LPARAM)&item);
    if((int)l==old_library && (int)i==old_index && row>=0)selected=row;
    const char *values[]={np_card_display_name(e),e->title,e->kind==NP_CARD_HP65_PROG?"HP-65":"HP-67/97"};
    for(int c=0;c<3;c++){np_cl_wide(values[c],text,256);item.iSubItem=c+1;item.pszText=text;SendMessageW(np_cl.list,LVM_SETITEMTEXTW,row,(LPARAM)&item);}
  }
  free(rows);
  if(n) {
    ListView_SetItemState(np_cl.list,selected,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(np_cl.list,selected,FALSE);
  }
  SendMessageW(np_cl.list,WM_SETREDRAW,TRUE,0);
  RedrawWindow(np_cl.list,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
  np_cl.rebuilding=false;np_cl_selection();
  if(!n)np_cl_status(*query?"No cards match your search.":
                      "No cards for this calculator. Choose All models to see every card.");
  return true;
}
static size_t np_cl_card_count(void) {
  size_t count=0;
  for(unsigned i=0;i<np_cl.count;i++)count+=np_card_count(np_cl.libraries[i]);
  return count;
}
/* Discovery: every folder directly inside the cards folder that has a
 * manifest.xml is a collection: the bundled pacs and any a user adds. The bundled ones, which
 * the package's models.json lists (card_pacs), are admitted first, then the others by name.
 * A folder over the collection or card limit, or whose manifest.xml can't be read, is left
 * out and named in np_cl.notes; the rest still load, so the library is never emptied.
 * Folders already open are skipped. */
#define NP_CL_INVENTORY_BYTES (64u<<20)
#define NP_CL_INVENTORY_IDS 256
#define NP_CL_FOLDERS 4096
struct np_cl_folder {char name[260];bool bundled;};
static int np_cl_folder_order(const void *x,const void *y) {
  const struct np_cl_folder *a=x,*b=y;
  if(a->bundled!=b->bundled)return a->bundled?-1:1;
  return _stricmp(a->name,b->name);
}
static void np_cl_name(char *list,size_t size,const char *name,bool *full) {
  size_t used=strlen(list),need=strlen(name)+(used?2:0);
  if(*full)return;
  if(used+need+16>=size){strcat(list,used?", and more":"and more");*full=true;return;}
  if(used)strcat(list,", ");
  strcat(list,name);
}
static int np_cl_bundled(const char *inventory,char ids[][64]) {
  FILE *f=inventory?fopen(inventory,"rb"):NULL;
  if(!f)return 0;
  long size=fseek(f,0,SEEK_END)?-1:ftell(f);
  char *text=size>0 && size<(long)NP_CL_INVENTORY_BYTES && !fseek(f,0,SEEK_SET)?malloc((size_t)size):NULL;
  size_t n=text?fread(text,1,(size_t)size,f):0;
  bool whole=text && !ferror(f) && n==(size_t)size;
  fclose(f);
  int listed=whole?np_card_inventory_collections(text,n,ids,NP_CL_INVENTORY_IDS):0;
  free(text);
  return listed<0?0:listed>NP_CL_INVENTORY_IDS?NP_CL_INVENTORY_IDS:listed;
}
static void np_cl_discover(const char *directory,const char *inventory) {
  np_cl.notes[0]=0;
  char (*ids)[64]=calloc(NP_CL_INVENTORY_IDS,sizeof *ids);
  struct np_cl_folder *folders=calloc(NP_CL_FOLDERS,sizeof *folders);
  if(!ids || !folders){free(ids);free(folders);strcpy(np_cl.notes,"Card discovery ran out of memory.");return;}
  int bundled=np_cl_bundled(inventory,ids);
  size_t count=0;bool many=false;
  char pattern[4096];
  int n=snprintf(pattern,sizeof pattern,"%s\\*",directory);
  WIN32_FIND_DATAA entry;
  HANDLE search=n>0 && (size_t)n<sizeof pattern?FindFirstFileA(pattern,&entry):INVALID_HANDLE_VALUE;
  if(search!=INVALID_HANDLE_VALUE) {
    do {
      if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || !strcmp(entry.cFileName,".") ||
         !strcmp(entry.cFileName,"..") || strlen(entry.cFileName)>=sizeof folders->name)continue;
      char path[4096],full[4096];
      n=snprintf(path,sizeof path,"%s\\%s\\manifest.xml",directory,entry.cFileName);
      if(n<0 || (size_t)n>=sizeof path)continue;
      DWORD length=GetFullPathNameA(path,sizeof full,full,NULL);
      FILE *manifest=length && length<sizeof full?fopen(full,"rb"):NULL;   /* no manifest: not a collection */
      if(!manifest)continue;
      fclose(manifest);
      if(count==NP_CL_FOLDERS){many=true;break;}
      strcpy(folders[count].name,entry.cFileName);
      for(int i=0;i<bundled;i++)if(!_stricmp(ids[i],entry.cFileName))folders[count].bundled=true;
      count++;
    }while(FindNextFileA(search,&entry));
    FindClose(search);
  }
  qsort(folders,count,sizeof *folders,np_cl_folder_order);
  char unreadable[320]="",over[320]="";bool unreadable_full=false,over_full=false;
  size_t cards=np_cl_card_count();
  for(size_t i=0;i<count;i++) {
    char path[4096],full[4096];
    n=snprintf(path,sizeof path,"%s\\%s\\manifest.xml",directory,folders[i].name);
    DWORD length=n>0 && (size_t)n<sizeof path?GetFullPathNameA(path,sizeof full,full,NULL):0;
    if(!length || length>=sizeof full){np_cl_name(unreadable,sizeof unreadable,folders[i].name,&unreadable_full);continue;}
    bool open=false;
    for(unsigned k=0;k<np_cl.count;k++)if(!_stricmp(full,np_cl.paths[k]))open=true;
    if(open)continue;
    np_card_library *library=np_card_library_open(full);
    if(!library){np_cl_name(unreadable,sizeof unreadable,folders[i].name,&unreadable_full);continue;}
    if(np_cl.count==NP_CL_LIBRARIES || cards+np_card_count(library)>NP_CARD_CATALOG_CARDS) {
      np_card_library_close(library);np_cl_name(over,sizeof over,folders[i].name,&over_full);continue;
    }
    cards+=np_card_count(library);
    strcpy(np_cl.paths[np_cl.count],full);
    np_cl.bundled[np_cl.count]=folders[i].bundled;
    np_cl.libraries[np_cl.count++]=library;
  }
  if(many)np_cl_name(over,sizeof over,"folders past the first 4096",&over_full);
  if(*unreadable || *over) {
    char skipped[360]="",beyond[400]="";
    if(*unreadable)snprintf(skipped,sizeof skipped,"%s (manifest.xml can't be read)",unreadable);
    if(*over)snprintf(beyond,sizeof beyond,"%s (over the limit of %d collections or %d cards)",over,
                      NP_CL_LIBRARIES,NP_CARD_CATALOG_CARDS);
    snprintf(np_cl.notes,sizeof np_cl.notes,"Not loaded from the cards folder: %s%s%s",skipped,
             *skipped && *beyond?"; ":"",beyond);
  }
  free(ids);free(folders);
}
/* ---- end of the discovery section (tests/run_card_catalog_capacity.py) */
/* Search and filters above the list, the full-width preview below it, and
 * the selected card's provenance beside the action buttons. */
static void np_cl_layout(HWND w) {
  RECT r;GetClientRect(w,&r);int width=r.right,height=r.bottom;
  int card=(int)((width-20)/NP_CARD_VECTOR_ASPECT+.5);
  if(card>height/3)card=height/3;
  int list=height-42-card-12-62;
  RECT old_preview;
  GetWindowRect(np_cl.preview,&old_preview);
  MapWindowPoints(NULL,w,(POINT *)&old_preview,2);
  const int preview_top=height-62-card-6;
  const struct { HWND window; int x,y,width,height; UINT flags; } children[]={
    {GetDlgItem(w,2105),width-130,10,120,24,0},
    {np_cl.search,66,10,width-206,24,0},
    {np_cl.list,10,42,width-20,list>40?list:40,0},
    {np_cl.preview,10,preview_top,width-20,card,SWP_NOCOPYBITS},
    {np_cl.status,10,height-56,width-310,48,SWP_NOCOPYBITS},
    {GetDlgItem(w,2108),width-300,height-48,140,30,0},
    {GetDlgItem(w,2102),width-150,height-48,140,30,0},
  };
  /* Move the preview and status together. MoveWindow with repaint can copy or
     paint the preview into the status band's old location mid-layout. */
  HDWP layout=BeginDeferWindowPos(ARRAYSIZE(children));
  for(size_t i=0;layout&&i<ARRAYSIZE(children);i++)
    layout=DeferWindowPos(layout,children[i].window,NULL,children[i].x,children[i].y,
                         children[i].width,children[i].height,
                         SWP_NOZORDER|SWP_NOACTIVATE|children[i].flags);
  if(!layout||!EndDeferWindowPos(layout))return;
  /* Erase only where the old preview is exposed, including any portion
     now occupied by the status control. Its text does not cover those pixels. */
  HRGN exposed=CreateRectRgnIndirect(&old_preview);
  HRGN current=CreateRectRgn(10,preview_top,width-10,preview_top+card);
  if(exposed&&current&&CombineRgn(exposed,exposed,current,RGN_DIFF)>NULLREGION)
    RedrawWindow(w,NULL,exposed,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
  if(current)DeleteObject(current);
  if(exposed)DeleteObject(exposed);
}
static LRESULT CALLBACK np_cl_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  if (msg==WM_SHOWWINDOW) {
    if (wp) SetTimer(w, NP_CL_HP41_REFRESH_TIMER, 500, NULL);
    else KillTimer(w, NP_CL_HP41_REFRESH_TIMER);
  }
  if (msg==WM_TIMER && wp==NP_CL_HP41_REFRESH_TIMER) {
    np_app *app = np_cl_app();
    if ((np_capabilities(app) & NP_CAP_HP41) &&
        np_card_hp41_environment(app) != np_cl_hp41_environment)
      np_cl_selection();
    return 0;
  }
  if (msg==WM_TIMER && wp==NP_CL_VALIDATION_TIMER) {
    if (np_cl.validation && atomic_load(&np_cl.validation->done)) {
      KillTimer(w, NP_CL_VALIDATION_TIMER);
      np_cl_selection();
    }
    return 0;
  }
  if(msg==WM_SIZE){if(wp!=SIZE_MINIMIZED && np_cl.preview)np_cl_layout(w);return 0;}
  if(msg==WM_GETMINMAXINFO){MINMAXINFO *m=(MINMAXINFO*)lp;m->ptMinTrackSize.x=790;m->ptMinTrackSize.y=400;return 0;}
  if(msg==WM_NOTIFY && ((NMHDR*)lp)->idFrom==2100 && ((NMHDR*)lp)->code==LVN_ITEMCHANGED){np_cl_selection();return 0;}
  if(msg==WM_COMMAND) {
    if(LOWORD(wp)==2102 && np_cl.selected_library>=0) {
      const np_card_entry *e=np_card_entry_at(np_cl.libraries[np_cl.selected_library],np_cl.selected_index);
      if(np_card_translation_candidate(np_cl_app(),e)) {
        np_app *app=np_cl_app();
        int selected=np_cl.selected_library,index=np_cl.selected_index;
        np_card_library *library=np_cl.libraries[selected];
        bool bundled=np_cl.bundled[selected];
        char detail[384],ticket[NP_CARD_TRANSLATION_TICKET],title[64];WCHAR text[384],caption[64];
        bool hp41=(np_capabilities(app)&NP_CAP_HP41)!=0;
        const char *proof=NULL;
        if(hp41&&!bundled) {
          np_cl_validation *validation=np_cl.validation;
          if(!validation||validation->sim!=app->sim||validation->library!=selected||
             validation->index!=index||!atomic_load(&validation->done))return 0;
          proof=validation->proof;
          atomic_fetch_add(&validation->references,1);  /* held across the modal confirmation */
        }
        np_cl_validation *held=proof?np_cl.validation:NULL;
        bool ready=hp41?np_card_hp41_offer(app,library,index,bundled,proof,ticket,detail,sizeof detail):
                          np_card_translation_offer(app,library,index,bundled,ticket,detail,sizeof detail);
        if(!ready){np_cl_validation_release(held);np_cl_status(detail);return 0;}
        np_cl_wide(detail,text,ARRAYSIZE(text));
        snprintf(title,sizeof title,"Translate %s",np_card_display_name(e));
        np_cl_wide(title,caption,ARRAYSIZE(caption));
        unsigned owner=calculator_number;
        bool confirmed=MessageBoxW(w,text,caption,MB_OKCANCEL|MB_ICONQUESTION)==IDOK;
        if(!confirmed||owner!=calculator_number||app!=np_cl_app()||selected!=np_cl.selected_library||index!=np_cl.selected_index||
           (held&&held!=np_cl.validation)) {np_cl_validation_release(held);return 0;}
        int old_strip=np_cl_strip_height();
        bool loaded=hp41?np_card_hp41_load(app,library,index,bundled,proof,ticket,detail,sizeof detail):
                         np_card_translation_load(app,library,index,bundled,ticket,detail,sizeof detail);
        np_cl_validation_release(held);
        if(loaded) {
          np_cl_clear_active();
          if (np_card_band(app)) np_cl_bind_slot(app);
          InvalidateRect(np_cl.owner,NULL,FALSE);
          SendMessage(np_cl.owner,WM_APP+41,(WPARAM)old_strip,0);
        }
        np_cl_status(detail);
        return 0;
      }
      if(!np_cl_compatible(e)){np_cl_status("This card is not compatible with the current calculator.");return 0;}
      if(np_capabilities(np_cl_app())&NP_CAP_HP41_CARD_READER) {
        np_app *a=np_cl_app();
        int selected=np_cl.selected_library,index=np_cl.selected_index;
        np_card_library *library=np_cl.libraries[selected];
        char preview[256],current[256];WCHAR text[256];
        const WCHAR *title=np_card_hp41_is_program(library,index)?L"Translate card":L"Load card";
        bool ready=np_card_preview_hp41(a,library,index,preview,sizeof preview);
        np_cl_wide(preview,text,256);
        if(!ready) {MessageBoxW(w,text,title,MB_OK|MB_ICONWARNING);return 0;}
        unsigned owner=calculator_number;
        if(MessageBoxW(w,text,title,MB_OKCANCEL|MB_ICONQUESTION)!=IDOK||owner!=calculator_number)return 0;
        if(a!=np_cl_app()||selected!=np_cl.selected_library||index!=np_cl.selected_index||
           library!=np_cl.libraries[selected]||
           !np_card_preview_hp41(a,library,index,current,sizeof current)||strcmp(preview,current)){
          np_cl_status("Calculator memory or modules changed. Select the card again.");return 0;
        }
      } else {
        int selected=np_cl.selected_library,index=np_cl.selected_index;
        np_card_library *library=np_cl.libraries[selected];
        char path[4200];
        if(np_card_data_path(library,index,path,sizeof path) &&
           (!np_cl_confirm_card(w,np_cl.app,path) || selected!=np_cl.selected_library ||
            index!=np_cl.selected_index || library!=np_cl.libraries[selected]))return 0;
      }
      np_release(np_cl_app());
      int old_strip=np_cl_strip_height();bool running=sim_running(np_cl_app()->sim);
      if(!running)sim_start(np_cl_app()->sim);
      char message[256];
      bool loaded=np_card_load_report(np_cl_app(),np_cl.libraries[np_cl.selected_library],np_cl.selected_index,message,sizeof message);
      if(!running)sim_stop(np_cl_app()->sim);
      if(loaded) {
        np_cl.active=false;
        if (np_card_band(np_cl_app())) np_cl_bind_slot(np_cl_app());
        np_card_geometry geometry;
        np_cl_status(np_capabilities(np_cl_app())&NP_CAP_HP41_CARD_READER || *np_cl_app()->shown.id?message:np_cl_geometry(&geometry)?"Card loaded. Labels appear immediately above A-E.":"Card loaded. This skin has no safe A-E card band; the card shows here in the Card Library.");InvalidateRect(np_cl.owner,NULL,FALSE);
      } else {
        WCHAR text[ARRAYSIZE(message)];
        np_cl_clear_active();
        np_cl_wide(message,text,ARRAYSIZE(text));
        MessageBoxW(w,text,L"Load card",MB_ICONERROR);
      }
      SendMessage(np_cl.owner,WM_APP+41,(WPARAM)old_strip,0);
    }
    /* Show card puts the selected card on the band without a read. */
    if(LOWORD(wp)==2108 && np_cl.selected_library>=0) {
      char message[320];
      if(np_card_show(np_cl_app(),np_cl.libraries[np_cl.selected_library],(size_t)np_cl.selected_index,message,sizeof message)) {
        np_cl.active=false;np_cl_bind_slot(np_cl_app());
        np_cl_status(message);InvalidateRect(np_cl.owner,NULL,FALSE);
      } else np_cl_status(message);
      return 0;
    }
    if(LOWORD(wp)==2111 && HIWORD(wp)==EN_CHANGE && np_cl.search)np_cl_rows();
    if(LOWORD(wp)==2105){bool previous=np_cl.all_models;np_cl.all_models=SendMessage(GetDlgItem(w,2105),BM_GETCHECK,0,0)==BST_CHECKED;
      if(!np_cl_rows()){np_cl.all_models=previous;SendMessage(GetDlgItem(w,2105),BM_SETCHECK,previous?BST_CHECKED:BST_UNCHECKED,0);}}
    return 0;
  }
  if(msg==WM_CLOSE){np_cl_validation_clear();ShowWindow(w,SW_HIDE);return 0;}
  if(msg==WM_DESTROY){np_cl_validation_clear();np_cl.window=NULL;return 0;}
  return DefWindowProcA(w,msg,wp,lp);
}
/* A click on the card band (calculator face coordinates): switch the active card
 * between its drawn diagram and its labels as text. Only a card with a drawing
 * switches; the click is then used up. */
static bool np_cl_band_click(int x,int y) {
  np_app *a=np_cl_app();np_card_geometry g;
  if(!np_cl.active || !a || a->sim!=np_cl.active_sim || !np_cl.has_drawn || !np_cl_geometry(&g))return false;
  if(x<g.band.x || x>=g.band.x+g.band.w || y<g.band.y || y>=g.band.y+g.band.h)return false;
  if (g.clip.count) {
    RECT face = {0, 0, a->width, a->height};
    np_card_clip contour = np_cl_device_clip(&g.clip, face, a, (RECT){0});
    POINT point[NP_CARD_CLIP_MAX_POINTS];
    for (int i = 0; i < contour.count; i++)
      point[i] = (POINT){lround(contour.point[i].x), lround(contour.point[i].y)};
    HRGN clip = CreatePolygonRgn(point, contour.count, WINDING);
    if (!clip) return false;
    bool inside = PtInRegion(clip, x, y);
    DeleteObject(clip);
    if (!inside) return false;
  }
  np_cl.show_text=!np_cl.show_text;
  InvalidateRect(np_cl.owner,NULL,FALSE);return true;
}
/* The cards folder beside nonpareil.exe, and the package's models.json that lists the
 * bundled collections. */
static void np_cl_packaged(void) {
  if(np_cl.count)return;
  char cards[4096],inventory[4096];DWORD n=GetModuleFileNameA(NULL,cards,sizeof cards);
  char *p=n && n<sizeof cards?strrchr(cards,'\\'):NULL;
  if(!p || (size_t)(p-cards)+sizeof("\\models.json")>sizeof cards)return;
  *p=0;
  snprintf(inventory,sizeof inventory,"%s\\models.json",cards);
  strcat(cards,"\\cards");
  np_cl_discover(cards,inventory);
}
static void np_cl_show(HWND owner,np_app **current,HFONT font) {
  np_cl.owner=owner;np_cl.app=current;np_cl.font=font;
  if(np_cl.window){if(np_cl.listed_kind!=np_cl_kind())np_cl_rows();else np_cl_selection();ShowWindow(np_cl.window,SW_SHOW);SetForegroundWindow(np_cl.window);return;}
  np_cl.selected_library=np_cl.selected_index=-1;
  WNDCLASSA wc={0};wc.lpfnWndProc=np_cl_proc;wc.hInstance=GetModuleHandle(NULL);wc.lpszClassName="NonpareilCardLibrary";
  wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassA(&wc);
  np_cl.window=CreateWindowExA((DWORD)np_ux_tool_ex_style(),wc.lpszClassName,np_ux_tools[NP_UX_CARD_LIBRARY].title,(DWORD)np_ux_tool_style(np_ux_tools[NP_UX_CARD_LIBRARY].frame)|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,790,560,owner,NULL,wc.hInstance,NULL);
  HWND w=np_cl.window;if(!w)return;
  CreateWindowW(L"STATIC",L"&Search",WS_CHILD|WS_VISIBLE|SS_CENTERIMAGE,10,10,54,24,w,NULL,NULL,NULL);
  np_cl.search=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
       66,10,560,24,w,(HMENU)2111,NULL,NULL);
  SendMessageW(np_cl.search,EM_SETLIMITTEXT,255,0);
  CreateWindowA("BUTTON","All models",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,650,10,120,24,w,(HMENU)2105,NULL,NULL);
  np_cl.list=CreateWindowW(WC_LISTVIEWW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,10,42,750,328,w,(HMENU)2100,NULL,NULL);
  ListView_SetExtendedListViewStyle(np_cl.list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
  const WCHAR *columns[]={L"Pac",L"Card",L"Title",L"Calculator"};const int widths[]={100,100,410,110};
  for(int i=0;i<4;i++){LVCOLUMNW c={0};c.mask=LVCF_TEXT|LVCF_WIDTH;c.cx=widths[i];c.pszText=(WCHAR*)columns[i];SendMessageW(np_cl.list,LVM_INSERTCOLUMNW,i,(LPARAM)&c);}
  WNDCLASSW pc={0};pc.lpfnWndProc=np_cl_preview_proc;pc.hInstance=wc.hInstance;pc.lpszClassName=L"NonpareilCardPreview";
  pc.hCursor=LoadCursor(NULL,IDC_ARROW);RegisterClassW(&pc);
  np_cl.preview=CreateWindowW(pc.lpszClassName,L"Selected card",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,10,350,750,116,w,(HMENU)2140,NULL,NULL);
  CreateWindowA("BUTTON","Show card",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_DISABLED,470,480,140,30,w,(HMENU)2108,NULL,NULL);
  CreateWindowA("BUTTON","Load card",WS_CHILD|WS_VISIBLE|WS_TABSTOP,620,480,140,30,w,(HMENU)2102,NULL,NULL);
  np_cl.status=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,10,475,750,55,w,(HMENU)2130,NULL,NULL);
  for(HWND child=GetWindow(w,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))SendMessage(child,WM_SETFONT,(WPARAM)font,TRUE);
  np_cl_packaged();
  np_cl_rows();np_cl_layout(w);
  /* Discovery names come from FindFirstFileA, in the Windows code page. */
  if(np_cl.notes[0]) {
    WCHAR notes[sizeof np_cl.notes];
    if(MultiByteToWideChar(CP_ACP,0,np_cl.notes,-1,notes,ARRAYSIZE(notes)))
      SetWindowTextW(np_cl.status,notes);
  } else if(!np_cl.count)np_cl_status("No cards found. Put card collections in the cards folder beside nonpareil.exe and restart.");
  ShowWindow(w,SW_SHOW);SetForegroundWindow(w);
}
static bool np_cl_message(MSG *msg) {return np_cl.window && IsWindowVisible(np_cl.window) && IsDialogMessage(np_cl.window,msg);}
static void np_cl_close(void) {np_cl_free_pictures();np_card_vector_free(&np_cl.previewed);if(np_cl.window)DestroyWindow(np_cl.window);for(unsigned i=0;i<np_cl.count;i++)np_card_library_close(np_cl.libraries[i]);memset(&np_cl,0,sizeof np_cl);}
#endif
