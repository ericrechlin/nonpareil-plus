/* SPDX-License-Identifier: GPL-2.0-or-later
 * Opt-in GUI acceptance: production card painter on this process's own HWND.
 * NOT a CTest. Does not load cards, save user state, or access the clipboard.
 * BMPs are actual GDI backing surfaces painted through WM_PAINT, not desktop
 * screenshots. Human title/ID/label review remains required.
 * Cases (cases.tsv: model, orientation, KML, staged card): six frozen skins x
 * two scales. Each shows the staged card's labels as text, then, when the
 * card has a drawing (<card>.vector beside it), as its drawn diagram, the
 * click that switches them (np_cl_band_click, as the window's mouse handler
 * calls it) and the setting. There is no scanned card art:
 * the scan placement, binding and fault controls this harness once ran are
 * gone with it, and the corpus mode with them. */
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include "app.h"
#include "face.h"
/* Harness-only interception. Runtime source is included unchanged. */
static bool paint_tracking,font_failure_enabled,dib_failure_enabled;
static int font_fail_once,font_failures,draw_count,label_draw_count;
static WCHAR drawn_id[96];
static RECT tracked_cells[5],tracked_band;static unsigned label_cells_seen,raster_ink_checks;
static bool log_text_lines;
static bool corpus_mode;static unsigned corpus_failures,corpus_warnings;
static void verify_text_line(HDC dc,LPCWSTR text,int count,LPRECT rect,UINT flags);
static void verify_region_input(int index,int sx,int sy,int sw,int sh,const void *bits,const BITMAPINFO *info);
typedef struct {int x,y,w,h,sx,sy,sw,sh,result;} draw_record;
static draw_record draws[10];
static int visual_stretch(HDC dc,int x,int y,int w,int h,int sx,int sy,int sw,int sh,
                          const void *bits,const BITMAPINFO *info,UINT usage,DWORD operation) {
  int result;
  if(paint_tracking)verify_region_input(draw_count,sx,sy,sw,sh,bits,info);
  if(paint_tracking && dib_failure_enabled && draw_count==1)result=GDI_ERROR;
  else result=StretchDIBits(dc,x,y,w,h,sx,sy,sw,sh,bits,info,usage,operation);
  if(paint_tracking && draw_count<10)draws[draw_count++]=(draw_record){x,y,w,h,sx,sy,sw,sh,result};
  return result;
}
static int visual_text(HDC dc,LPCWSTR text,int count,LPRECT rect,UINT flags) {
  if(paint_tracking) {
    if(flags&DT_RIGHT){wcsncpy(drawn_id,text,95);drawn_id[95]=0;}
    if(flags&DT_CENTER){label_draw_count++;verify_text_line(dc,text,count,rect,flags);}
  }
  return DrawTextW(dc,text,count,rect,flags);
}
#define StretchDIBits visual_stretch
#define DrawTextW visual_text
#define CreateFontW(...) (font_fail_once ? (font_fail_once=0,font_failures++,(HFONT)NULL) : CreateFontW(__VA_ARGS__))
static unsigned calculator_number;   /* No calculator switches during a card dialog. */
#include "win32_cards.h"
#undef CreateFontW
#undef DrawTextW
#undef StretchDIBits
#ifndef NP_CARD_VISUAL_BUILD_ID
#error Harness must be built with its source fingerprint
#endif
#define REQUIRE(x) do{if(!(x)){fprintf(stderr,"visual:%d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Rendered-result assertion. Fatal in sample mode (as REQUIRE); in corpus mode
 * it is recorded and the run continues, so one card cannot hide the rest. The
 * process still exits nonzero at the end when any corpus check failed. */
#define CHECK(x) do{if(!(x)){if(!corpus_mode){fprintf(stderr,"visual:%d: %s\n",__LINE__,#x);exit(1);} \
  corpus_failures++;fprintf(stderr,"visual:%d: CORPUS_FAIL %s\n",__LINE__,#x);if(report)fprintf(report,"CORPUS_FAIL line=%d %s\n",__LINE__,#x);}}while(0)
static FILE *exclusive_file(const char *path) {
  int fd=_open(path,_O_CREAT|_O_EXCL|_O_WRONLY|_O_BINARY,_S_IREAD|_S_IWRITE);
  if(fd<0)return NULL;FILE *f=_fdopen(fd,"wb");if(!f)_close(fd);return f;
}
static np_app *calculator;
static HWND window;
static HDC surface;
static HBITMAP bitmap;
static HGDIOBJ prior_bitmap;
static uint32_t *pixels;
static int width,height,paint_count,view_width,view_height,view_x,view_y;
static size_t saved_bytes;
static unsigned saved_images;
static HANDLE finished;
static DWORD WINAPI watchdog(void *unused) {
  (void)unused;if(WaitForSingleObject(finished,180000)==WAIT_TIMEOUT)ExitProcess(124);return 0;
}
static RECT content;
static FILE *report;
static bool visible_ink(uint32_t pixel){return (pixel&255)>90 || ((pixel>>8)&255)>90 || ((pixel>>16)&255)>90;}
static void verify_region_input(int index,int sx,int sy,int sw,int sh,const void *bits,const BITMAPINFO *info) {(void)index;(void)sx;(void)sy;(void)sw;(void)sh;(void)bits;(void)info;}
static void verify_text_line(HDC dc,LPCWSTR text,int count,LPRECT rect,UINT flags) {
  REQUIRE((flags&DT_SINGLELINE) && (flags&DT_NOCLIP) && !wcschr(text,L'\n'));
  int key=-1;RECT cell={0};
  for(int i=0;i<5;i++){
    RECT candidate=tracked_cells[i];
    if(dc!=surface)OffsetRect(&candidate,-tracked_band.left,-tracked_band.top);
    if(rect->left>=candidate.left && rect->right<=candidate.right &&
       rect->top>=candidate.top && rect->bottom<=candidate.bottom){key=i;cell=candidate;break;}
  }
  REQUIRE(key>=0);label_cells_seen|=1u<<key;
  SIZE size;TEXTMETRICW metrics;REQUIRE(GetTextMetricsW(dc,&metrics));
  REQUIRE(GetTextExtentPoint32W(dc,text,(int)wcslen(text),&size));
  CHECK(size.cx<=rect->right-rect->left && metrics.tmHeight<=rect->bottom-rect->top);
  /* Draw the same line without any cell clipping into a larger independent
   * DIB. Clipping in production cannot hide a failed glyph-bounds assertion. */
  int w=cell.right-cell.left+16,h=cell.bottom-cell.top+16;
  HDC probe=CreateCompatibleDC(dc);REQUIRE(probe);
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;uint32_t *data=NULL;
  HBITMAP bm=CreateDIBSection(probe,&bi,DIB_RGB_COLORS,(void **)&data,NULL,0);REQUIRE(bm && data);
  HGDIOBJ old_bitmap=SelectObject(probe,bm),old_font=SelectObject(probe,GetCurrentObject(dc,OBJ_FONT));
  memset(data,0,(size_t)w*h*4);SetTextColor(probe,RGB(255,255,255));SetBkMode(probe,TRANSPARENT);
  RECT local={rect->left-cell.left+8,rect->top-cell.top+8,rect->right-cell.left+8,rect->bottom-cell.top+8};
  DrawTextW(probe,text,count,&local,flags|DT_NOCLIP);GdiFlush();unsigned ink=0;bool contained=true;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(data[y*w+x]&0xffffff) {
    ink++;if(!(x>=8 && x<w-8 && y>=8 && y<h-8))contained=false;
  }
  CHECK(contained);
  if(*text)CHECK(ink);
  if(log_text_lines) {
    char utf8[768];REQUIRE(WideCharToMultiByte(CP_UTF8,0,text,-1,utf8,sizeof utf8,NULL,NULL));
    fprintf(report,"TEXT_INK key=%c text=%s fontheight=%ld line=%ld,%ld,%ld,%ld cell=%ld,%ld,%ld,%ld unclipped-pixels=%u contained=%s\n",
      'A'+key,utf8,metrics.tmHeight,rect->left,rect->top,rect->right,rect->bottom,cell.left,cell.top,cell.right,cell.bottom,ink,contained?"PASS":"FAIL");
  }
  raster_ink_checks++;
  SelectObject(probe,old_font);SelectObject(probe,old_bitmap);DeleteObject(bm);DeleteDC(probe);
}
static LRESULT CALLBACK view_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_PAINT) {
    PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);
    np_render(calculator); /* same base-skin render as the production shell */
    BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=calculator->width;bi.bmiHeader.biHeight=-calculator->height;
    bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
    RECT client={0,0,width,height};FillRect(surface,&client,(HBRUSH)GetStockObject(DKGRAY_BRUSH));
    /* Current integrated shell base-image setup (frozen source in staging). */
    SetStretchBltMode(surface,HALFTONE);SetBrushOrgEx(surface,0,0,NULL);
    StretchDIBits(surface,content.left,content.top,content.right-content.left,content.bottom-content.top,
      0,0,calculator->width,calculator->height,calculator->pixels,&bi,DIB_RGB_COLORS,SRCCOPY);
    draw_count=label_draw_count=font_failures=0;label_cells_seen=0;drawn_id[0]=0;
    np_card_geometry tracking;REQUIRE(np_cl_geometry(&tracking));
    tracked_band=np_cl_rect(tracking.band,content,calculator);
    for(int k=0;k<5;k++)tracked_cells[k]=np_cl_rect(tracking.label[k],content,calculator);
    font_fail_once=font_failure_enabled?1:0;paint_tracking=true;
    np_cl_paint(surface,client,content); /* unchanged production painter */
    paint_tracking=false;
    BitBlt(dc,0,0,view_width,view_height,surface,view_x,view_y,SRCCOPY);GdiFlush();paint_count++;
    EndPaint(w,&ps);return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}
static void render(void) {
  int before=paint_count;REQUIRE(RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW));
  REQUIRE(paint_count>before);GdiFlush();
}
static void write_bmp(const char *directory,const char *name,const uint32_t *data,int w,int h) {
  saved_bytes+=54+(size_t)w*h*4;REQUIRE(saved_bytes<=500u*1024*1024);saved_images++; /* 12MiB reserved for logs/metadata under512MiB total */
  char path[4096];REQUIRE(snprintf(path,sizeof path,"%s\\%s.bmp",directory,name)<(int)sizeof path);
  FILE *f=exclusive_file(path);REQUIRE(f);
  BITMAPFILEHEADER fh={0};BITMAPINFOHEADER ih={0};
  fh.bfType=0x4d42;fh.bfOffBits=sizeof fh+sizeof ih;fh.bfSize=fh.bfOffBits+w*h*4;
  ih.biSize=sizeof ih;ih.biWidth=w;ih.biHeight=-h;ih.biPlanes=1;ih.biBitCount=32;ih.biCompression=BI_RGB;
  REQUIRE(fwrite(&fh,sizeof fh,1,f)==1 && fwrite(&ih,sizeof ih,1,f)==1);
  REQUIRE(fwrite(data,4,(size_t)w*h,f)==(size_t)w*h);REQUIRE(!fclose(f));
}
static void save_bmp(const char *directory,const char *name) {
  write_bmp(directory,name,pixels,width,height);
  /* Capture only this HWND's visible client. Oversized 1x skins pan through
   * overlapping corners rather than shrinking away the requested scale. */
  int xs[2]={0,width-view_width},ys[2]={0,height-view_height};
  for(int y=0;y<(ys[1]?2:1);y++)for(int x=0;x<(xs[1]?2:1);x++) {
    view_x=xs[x];view_y=ys[y];render();Sleep(120);
    HDC dc=GetDC(window),copy=CreateCompatibleDC(dc);REQUIRE(dc && copy);
    BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=view_width;bi.bmiHeader.biHeight=-view_height;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
    uint32_t *captured=NULL;HBITMAP bm=CreateDIBSection(copy,&bi,DIB_RGB_COLORS,(void **)&captured,NULL,0);REQUIRE(bm && captured);
    HGDIOBJ old=SelectObject(copy,bm);REQUIRE(BitBlt(copy,0,0,view_width,view_height,dc,0,0,SRCCOPY));GdiFlush();
    /* Visible client must agree with the production WM_PAINT backing surface. */
    for(int cy=0;cy<view_height;cy++)for(int cx=0;cx<view_width;cx++)
      REQUIRE((captured[cy*view_width+cx]&0xffffff)==(pixels[(cy+view_y)*width+cx+view_x]&0xffffff));
    char suffix[128];snprintf(suffix,sizeof suffix,"%s-visible-%d-%d",name,x,y);
    write_bmp(directory,suffix,captured,view_width,view_height);
    SelectObject(copy,old);DeleteObject(bm);DeleteDC(copy);ReleaseDC(window,dc);
  }
  view_x=view_y=0;render();
}
static void save_band(const char *directory,const char *name,RECT band) {
  REQUIRE(band.right<=view_width && band.bottom<=view_height && view_x==0 && view_y==0);
  int w=band.right-band.left,h=band.bottom-band.top;
  HDC dc=GetDC(window),copy=CreateCompatibleDC(dc);REQUIRE(dc && copy);
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
  uint32_t *captured=NULL;HBITMAP bm=CreateDIBSection(copy,&bi,DIB_RGB_COLORS,(void **)&captured,NULL,0);REQUIRE(bm && captured);
  HGDIOBJ old=SelectObject(copy,bm);REQUIRE(BitBlt(copy,0,0,w,h,dc,band.left,band.top,SRCCOPY));GdiFlush();
  for(int y=0;y<h;y++)for(int x=0;x<w;x++)REQUIRE((captured[y*w+x]&0xffffff)==(pixels[(band.top+y)*width+band.left+x]&0xffffff));
  write_bmp(directory,name,captured,w,h);
  SelectObject(copy,old);DeleteObject(bm);DeleteDC(copy);ReleaseDC(window,dc);
}
static bool inside(RECT r,int x,int y){return x>=r.left && x<r.right && y>=r.top && y<r.bottom;}
static void outside_unchanged(const uint32_t *baseline,RECT band) {
  for(int y=0;y<height;y++)for(int x=0;x<width;x++)if(!inside(band,x,y))
    REQUIRE((pixels[y*width+x]&0xffffff)==(baseline[y*width+x]&0xffffff));
}
static void text_present(RECT r) {
  unsigned ink=0;REQUIRE(r.left>=0 && r.top>=0 && r.right<=width && r.bottom<=height);
  for(int y=r.top;y<r.bottom;y++)for(int x=r.left;x<r.right;x++)
    if(((pixels[y*width+x] >> 16) & 255) > 128)ink++;
  REQUIRE(ink);
}
static void check_title_metrics(np_card_geometry g,const np_card_entry *entry,bool ellipsis_expected,bool art) {
  RECT title=np_cl_rect(g.title,content,calculator);int desired=title.bottom-title.top;
  if(art) {
    /* 39744297: the title and the printed ID come from the card's own picture
     * The title rectangle holds the picture's ink and ground. */
    CHECK(!drawn_id[0]);
    REQUIRE(title.left>=0 && title.top>=0 && title.right<=width && title.bottom<=height && title.right>title.left && title.bottom>title.top);
    uint32_t first=pixels[title.top*width+title.left]&0xffffff;unsigned other=0;
    for(int y=title.top;y<title.bottom;y++)for(int x=title.left;x<title.right;x++)if((pixels[y*width+x]&0xffffff)!=first)other++;
    CHECK(other>0);
    return;
  }
  int pad=desired>=12?1:0;title.top+=pad;title.bottom-=pad;
  WCHAR id[96],identifier[32],name[80];np_cl_wide(np_card_display_name(entry),identifier,32);
  swprintf(id,96,L"[%ls]",identifier);
  np_cl_wide(entry->title,name,80);
  HFONT font=np_cl_fit_font(surface,title.bottom-title.top,desired,id,title.right-title.left);REQUIRE(font);
  HGDIOBJ old=SelectObject(surface,font);TEXTMETRICW metric;SIZE extent,name_extent;
  REQUIRE(GetTextMetricsW(surface,&metric));REQUIRE(GetTextExtentPoint32W(surface,id,(int)wcslen(id),&extent));
  REQUIRE(GetTextExtentPoint32W(surface,name,(int)wcslen(name),&name_extent));
  CHECK(metric.tmHeight<=title.bottom-title.top && extent.cx<=title.right-title.left);
  if(art)CHECK(metric.tmHeight>=8);
  CHECK(!wcscmp(drawn_id,id));
  RECT drawn={0,0,0,0};REQUIRE(DrawTextW(surface,id,-1,&drawn,DT_SINGLELINE|DT_NOPREFIX|DT_CALCRECT));
  CHECK(drawn.bottom-drawn.top<=title.bottom-title.top && drawn.right-drawn.left<=title.right-title.left);
  int name_room=title.right-title.left-extent.cx-3;
  if(ellipsis_expected){
    if(!(name_extent.cx>name_room))fprintf(stderr,"visual: long title: name_extent=%ld name_room=%d idwidth=%ld titlewidth=%d height=%ld id=%ls name=%ls\n",(long)name_extent.cx,name_room,(long)extent.cx,(int)(title.right-title.left),(long)metric.tmHeight,id,name);
    REQUIRE(name_extent.cx>name_room);
  }
  fprintf(report,"METRICS id=%s lineheight=%ld availableheight=%ld idwidth=%ld titlewidth=%ld nameroom=%d ellipsis=%s\n",
    entry->card,metric.tmHeight,title.bottom-title.top,extent.cx,title.right-title.left,name_room,ellipsis_expected?"required":"optional");
  SelectObject(surface,old);DeleteObject(font);
}
static void label_pixels_equal(const uint32_t *text,np_card_geometry g) {
  for(int i=0;i<5;i++) {
    RECT c=np_cl_rect(g.label[i],content,calculator);
    for(int y=c.top;y<c.bottom;y++)for(int x=c.left;x<c.right;x++)REQUIRE(pixels[y*width+x]==text[y*width+x]);
  }
}
/* Own HWND and backing DIB for one skin and scale. */
static void open_view(const char *tag,const char *kml,int scale,const int face_size[2]) {
  calculator=np_open(kml);REQUIRE(calculator);REQUIRE(!strcmp(calculator->kml->model,tag));
  if(face_size && face_size[0]) {
    /* Adaptive skin: laid out at the scaled face size; the skin is the canvas. */
    REQUIRE(np_is_adaptive(calculator));
    REQUIRE(np_set_render_size(calculator,(face_size[0]*scale+50)/100,(face_size[1]*scale+50)/100));
    width=calculator->width+24;height=calculator->height+24;
  } else {
    width=(calculator->width*scale+99)/100+24;height=(calculator->height*scale+99)/100+24;
  }
  REQUIRE(width>24 && height>24 && width<=4096 && height<=4096);
  content=(RECT){12,12,width-12,height-12};
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=width;
  bi.bmiHeader.biHeight=-height;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
  surface=CreateCompatibleDC(NULL);REQUIRE(surface);
  bitmap=CreateDIBSection(surface,&bi,DIB_RGB_COLORS,(void **)&pixels,NULL,0);REQUIRE(bitmap && pixels);
  prior_bitmap=SelectObject(surface,bitmap);
  MONITORINFO monitor={.cbSize=sizeof monitor};POINT origin={0,0};
  REQUIRE(GetMonitorInfo(MonitorFromPoint(origin,MONITOR_DEFAULTTOPRIMARY),&monitor));
  RECT frame={0,0,0,0};REQUIRE(AdjustWindowRect(&frame,WS_OVERLAPPEDWINDOW,FALSE));
  view_width=monitor.rcWork.right-monitor.rcWork.left-48-(frame.right-frame.left);
  view_height=monitor.rcWork.bottom-monitor.rcWork.top-48-(frame.bottom-frame.top);
  if(view_width>width)view_width=width;if(view_height>height)view_height=height;
  REQUIRE(view_width>=200 && view_height>=240 && width<=2*view_width && height<=2*view_height);
  view_x=view_y=0;
  RECT outer={0,0,view_width,view_height};REQUIRE(AdjustWindowRect(&outer,WS_OVERLAPPEDWINDOW,FALSE));
  /* No focus taken (the user's standing rule): WS_EX_NOACTIVATE and
   * SW_SHOWNOACTIVATE. The window is shown only because RedrawWindow paints
   * visible windows; every check reads this process's own backing surface. */
  window=CreateWindowExA(WS_EX_NOACTIVATE,"NPCardVisualAcceptance","Nonpareil isolated card acceptance",WS_OVERLAPPEDWINDOW,
    monitor.rcWork.left+24,monitor.rcWork.top+24,outer.right-outer.left,outer.bottom-outer.top,NULL,NULL,GetModuleHandle(NULL),NULL);REQUIRE(window);
  np_cl.status=CreateWindowA("STATIC","",WS_CHILD,0,0,0,0,window,NULL,NULL,NULL);REQUIRE(np_cl.status);
  np_cl.window=window;np_cl.owner=window;np_cl.app=&calculator;np_cl.font=(HFONT)GetStockObject(DEFAULT_GUI_FONT);
  np_cl.selected_library=-1;np_cl.selected_index=-1;np_cl.listed_kind=np_cl_kind();
}
static void close_view(void) {
  DWORD own_pid=0;GetWindowThreadProcessId(window,&own_pid);REQUIRE(own_pid==GetCurrentProcessId());
  np_cl.window=NULL;np_cl.owner=NULL;REQUIRE(DestroyWindow(window));REQUIRE(!IsWindow(window));
  fprintf(report,"OWN_WINDOW released pid=%lu hwnd=%p\n",own_pid,(void *)window);np_cl_close();window=NULL;
  SelectObject(surface,prior_bitmap);DeleteObject(bitmap);DeleteDC(surface);surface=NULL;
  np_close(calculator);calculator=NULL;
}
static void click_card(np_card_geometry g,bool expect_switch) {
  bool before=np_cl.show_text;
  bool used=np_cl_band_click(g.band.x+g.band.w/2,g.band.y+g.band.h/2);
  REQUIRE(used==expect_switch && (np_cl.show_text!=before)==expect_switch);
}
/* One staged card on one skin at one scale: text, the drawing (when the card has
 * one), the click that switches them, and the eject. */
static void case_run(const char *tag,const char *orientation,const char *kml,const char *card_path,const char *expect,
                     const char *directory,int scale,const int face_size[2]) {
  open_view(tag,kml,scale,face_size);
  /* The staged card's metadata only; never call np_card_load or np_card_insert. */
  char manifest[4096];REQUIRE(strlen(card_path)<sizeof manifest);strcpy(manifest,card_path);
  char *basename=strrchr(manifest,'\\');REQUIRE(basename);*basename=0;
  REQUIRE(strlen(manifest)+14<sizeof manifest);strcat(manifest,"\\manifest.xml");
  np_cl.libraries[0]=np_card_library_open(manifest);REQUIRE(np_cl.libraries[0] && np_card_count(np_cl.libraries[0])==1);np_cl.count=1;
  np_card_entry entry=*np_card_entry_at(np_cl.libraries[0],0);
  unsigned expected_labels=0;for(int k=0;k<5;k++)if(entry.key_labels[k][0])expected_labels|=1u<<k;
  np_card_entry long_entry=entry;snprintf(long_entry.card,sizeof long_entry.card,"ID%s-123456789012345678",tag);
  strcpy(long_entry.title,"VERY LONG APPLICATION PAC TITLE WHICH MUST ELLIPSIZE BEFORE THE CARD ID");   /* capitals: wider than the room beside even a short printed ID (the 67 CL1-01 at 100 %: 216 of 217 px in lower case) */strcpy(long_entry.file,"long-fixture.card");
  REQUIRE(np_card_library_add(np_cl.libraries[0],&long_entry));
  np_card_geometry g;REQUIRE(np_cl_geometry(&g));RECT band=np_cl_rect(g.band,content,calculator);
  ShowWindow(window,SW_SHOWNOACTIVATE);render();
  size_t bytes=(size_t)width*height*4;uint32_t *baseline=malloc(bytes),*text=malloc(bytes),*drawn=malloc(bytes);REQUIRE(baseline && text && drawn);
  unsigned skin_pixels=0;for(size_t i=0;i<(size_t)width*height;i++)if(pixels[i]&0xffffff)skin_pixels++;
  REQUIRE(skin_pixels>(unsigned)(width*height/10)); /* never accept an unrendered black skin */
  memcpy(baseline,pixels,bytes);save_bmp(directory,"default");
  RECT actual;GetClientRect(window,&actual);REQUIRE(actual.right==view_width && actual.bottom==view_height);
  RECT screen;GetWindowRect(window,&screen);MONITORINFO mi={.cbSize=sizeof mi};
  REQUIRE(GetMonitorInfo(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi));
  bool visible=screen.left>=mi.rcWork.left && screen.top>=mi.rcWork.top && screen.right<=mi.rcWork.right && screen.bottom<=mi.rcWork.bottom;
  fprintf(report,"CASE %s %s %d%% KML=%s card=%s canvas=%dx%d band=%ld,%ld,%ld,%ld full-window-fits=%s expect=%s\n",
    tag,orientation,scale,kml,card_path,width,height,band.left,band.top,band.right,band.bottom,
    visible?"yes":"NO (inspect full saved GDI surface)",expect);
  fprintf(report,"Expected source catalog heading: %s [%s]; labels copied unchanged from selected source manifest\n",entry.title,entry.card);
  calculator->card=calloc(1,1);
  REQUIRE(calculator->card);
  strcpy(calculator->slot.name,np_card_display_name(&entry));
  strcpy(calculator->slot.title,entry.title);
  memcpy(calculator->slot.labels,entry.key_labels,sizeof entry.key_labels);
  calculator->slot.clipped=3;
  np_cl.active=true;np_cl.active_sim=calculator->sim;np_cl.active_library=np_cl.active_index=0;
  /* The text band (no drawing loaded yet, or switched to text). */
  np_cl.has_drawn=false;np_cl.show_text=true;
  log_text_lines=true;render();log_text_lines=false;outside_unchanged(baseline,band);text_present(np_cl_rect(g.title,content,calculator));
  for(int i=0;i<5;i++)if(entry.key_labels[i][0])text_present(np_cl_rect(g.label[i],content,calculator));
  check_title_metrics(g,&entry,false,false);REQUIRE(label_cells_seen==expected_labels);
  memcpy(text,pixels,bytes);save_band(directory,"text",band);
  /* A card with no drawing cannot be switched: the click is not used. */
  click_card(g,false);render();REQUIRE(!memcmp(text,pixels,bytes));
  fprintf(report,"NO_DRAWING_CLICK a click on a card without a loaded drawing is ignored; the text band is unchanged PASS\n");
  /* The drawing, when the staged card has its <card>.vector beside it. */
  np_cl.has_drawn=np_card_vector_load_sidecar(card_path,&np_cl.drawn);
  bool has=!strcmp(expect,"drawn");
  REQUIRE(np_cl.has_drawn==has);
  if (has) np_card_vector_slot(calculator,&np_cl.drawn,true);
  if(has) {
    np_cl.show_text=false;render();outside_unchanged(baseline,band);check_title_metrics(g,&entry,false,true);
    REQUIRE(memcmp(text,pixels,bytes));memcpy(drawn,pixels,bytes);
    save_band(directory,"drawn",band);save_bmp(directory,"drawn-surface");
    fprintf(report,"DRAWN the drawing paints the five label cells under the card's heading PASS\n");
    click_card(g,true);render();REQUIRE(np_cl.show_text && !memcmp(text,pixels,bytes));save_band(directory,"click-text",band);
    click_card(g,true);render();REQUIRE(!np_cl.show_text && !memcmp(drawn,pixels,bytes));
    fprintf(report,"CLICK_SWITCH a click on the card switches it to the text band and back to the identical drawing PASS\n");
  } else {
    np_cl.show_text=false;render();REQUIRE(!memcmp(text,pixels,bytes));   /* nothing to draw: the text band either way */
    click_card(g,false);render();REQUIRE(!memcmp(text,pixels,bytes));
    fprintf(report,"NO_DRAWING this card has no drawing: its text stays and a click does nothing PASS\n");
  }
  strcpy(calculator->slot.name,np_card_display_name(&long_entry));
  strcpy(calculator->slot.title,long_entry.title);
  memcpy(calculator->slot.labels,long_entry.key_labels,sizeof long_entry.key_labels);
  np_cl.show_text=true;np_cl.active_index=1;render();outside_unchanged(baseline,band);check_title_metrics(g,&long_entry,true,false);
  fprintf(report,"Long title expected: %s [%s] (title ellipsis permitted; complete ID required)\n",long_entry.title,long_entry.card);
  save_band(directory,"long-title",band);
  if(np_cl.has_drawn){np_card_vector_free(&np_cl.drawn);np_cl.has_drawn=false;}
  np_cl_clear_active();render();REQUIRE(!memcmp(baseline,pixels,bytes));save_bmp(directory,"defaults-restored");
  fprintf(report,"EJECT the skin is restored exactly PASS\n");
  fprintf(report,"AUTOMATED raster invariants PASS; HUMAN glyph/title/ID/drawing/scale review PENDING\n");fflush(report);
  free(baseline);free(text);free(drawn);close_view();
}
static void parse_band(char *field,int out[4]) {
  REQUIRE(field && sscanf(field,"%d,%d,%d,%d",&out[0],&out[1],&out[2],&out[3])==4);
  REQUIRE(out[0]>=0 && out[1]>=0 && out[2]>0 && out[3]>0 && out[0]+out[2]<=4096 && out[1]+out[3]<=4096);
}
int main(int argc,char **argv) {
  if(argc!=3){fprintf(stderr,"Usage: np-win32-card-visual-test CASES.tsv NEW_OUTPUT_DIRECTORY\n");return 2;}
  finished=CreateEvent(NULL,TRUE,FALSE,NULL);REQUIRE(finished);
  HANDLE timer=CreateThread(NULL,0,watchdog,NULL,0,NULL);REQUIRE(timer);
  SetProcessDPIAware(); /* deterministic physical pixels; no global setting */
  REQUIRE(CreateDirectoryA(argv[2],NULL));
  char path[4096];REQUIRE(snprintf(path,sizeof path,"%s\\acceptance.txt",argv[2])<(int)sizeof path);
  report=exclusive_file(path);REQUIRE(report);fprintf(report,"BUILD_ID %s PID %lu\n",NP_CARD_VISUAL_BUILD_ID,GetCurrentProcessId());fputs("Production np_cl_paint WM_PAINT GDI artifacts; human review pending; no card execution claim.\n",report);
  WNDCLASSA wc={0};wc.lpfnWndProc=view_proc;wc.hInstance=GetModuleHandle(NULL);wc.lpszClassName="NPCardVisualAcceptance";
  wc.hCursor=LoadCursor(NULL,IDC_ARROW);REQUIRE(RegisterClassA(&wc));
  FILE *cases=fopen(argv[1],"r");REQUIRE(cases);char line[12288];int number=0;bool first=true;
  while(fgets(line,sizeof line,cases)) {
    if(first){first=false;REQUIRE(strncmp(line,"#np-card-visual-corpus\t",23));}   /* the corpus mode went with the scanned art */
    if(line[0]=='#' || line[0]=='\n')continue;
    /* model, orientation, KML, staged card, expect (drawn | text-only), and for an adaptive
     * skin the face size W,H (the skin is laid out at that size times the scale). */
    line[strcspn(line,"\r\n")]=0;char *f[6];
    for(int k=0;k<6;k++)f[k]=strtok(k?NULL:line,"\t");
    REQUIRE(f[4] && !strtok(NULL,"\t"));
    REQUIRE(!strcmp(f[0],"65") || !strcmp(f[0],"67") || !strcmp(f[0],"97"));
    bool adaptive=!strcmp(f[1],"portrait") || !strcmp(f[1],"landscape") || !strcmp(f[1],"adaptive");
    REQUIRE(adaptive || !strcmp(f[1],"stock") || !strcmp(f[1],"rotated"));
    REQUIRE(!strcmp(f[4],"drawn") || !strcmp(f[4],"text-only"));
    int face_size[2]={0,0};
    if(adaptive) {
      REQUIRE(f[5] && sscanf(f[5],"%d,%d",&face_size[0],&face_size[1])==2);
      REQUIRE(face_size[0]>=200 && face_size[1]>=200 && face_size[0]<=2048 && face_size[1]<=2048);
    } else REQUIRE(!f[5]);
    const char *card=strrchr(f[3],'\\');REQUIRE(card && card[1]);card++;
    for(int scale=100;scale>=75;scale-=25) {
      REQUIRE(snprintf(path,sizeof path,"%s\\%03d-%s-%s-%d-%s",argv[2],number,f[0],f[1],scale,card)<(int)sizeof path);
      REQUIRE(CreateDirectoryA(path,NULL));case_run(f[0],f[1],f[2],f[3],!strcmp(f[4],"drawn")?"drawn":"text-only",path,scale,adaptive?face_size:NULL);
    }
    REQUIRE(++number<=96);
  }
  REQUIRE(!ferror(cases));REQUIRE(!fclose(cases));
  REQUIRE(number>0);
  fprintf(report,"%d rows/%d scenarios; saved-images=%u BMP-bytes=%llu unclipped-glyph-checks=%u; automated checks do not replace independent visual review.\n",number,2*number,saved_images,(unsigned long long)saved_bytes,raster_ink_checks);
  REQUIRE(!fclose(report));UnregisterClassA(wc.lpszClassName,wc.hInstance);
  SetEvent(finished);REQUIRE(WaitForSingleObject(timer,5000)==WAIT_OBJECT_0);CloseHandle(timer);CloseHandle(finished);
  puts("Automated renderer checks complete; human visual acceptance remains PENDING.");return 0;
}
