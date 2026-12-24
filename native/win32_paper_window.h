/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included by win32.c after the renderer, clipboard and file dialogs.
   The paper menu and its commands also serve the embedded paper. */
static int paper_scroll;
static unsigned paper_revision_seen, paper_lines_seen;
static int paper_width_seen, paper_height_seen;

/* Use the client width to set the pitch on both axes. Round each grid edge
   against that pitch so dots fill the width even at fractional scales. */
static int paper_edge(int dots,int width) {
  return (int)(((int64_t)dots*width+NP_PAPER_WIDTH/2)/NP_PAPER_WIDTH);
}
static int paper_roll_pixels(unsigned lines,int width) {
  return paper_edge(np_paper_tape_rows(lines),width);
}
static void paper_update(HWND w) {
  RECT r;GetClientRect(w,&r);
  int old_max=paper_roll_pixels(paper_lines_seen,paper_width_seen)-paper_height_seen;if(old_max<0)old_max=0;
  bool at_bottom=paper_scroll>=old_max;
  if(paper_app_seen!=app){paper_scroll=0;at_bottom=true;}
  int total=app?paper_roll_pixels(app->paper_lines,r.right):0,max=total-r.bottom;if(max<0)max=0;
  if(at_bottom)paper_scroll=max;
  else if(paper_width_seen>0 && paper_width_seen!=r.right)
    paper_scroll=(int)lround(paper_scroll*(double)r.right/paper_width_seen);
  if(paper_scroll>max)paper_scroll=max;
  if(paper_scroll<0)paper_scroll=0;
  paper_app_seen=app;paper_lines_seen=app?app->paper_lines:0;
  paper_revision_seen=app?app->paper_revision:0;paper_width_seen=r.right;paper_height_seen=r.bottom;
  SCROLLINFO si={sizeof si,SIF_RANGE|SIF_PAGE|SIF_POS|SIF_DISABLENOSCROLL,0,total?total-1:0,(UINT)r.bottom,paper_scroll,0};
  SetScrollInfo(w,SB_VERT,&si,TRUE);
}
static void confirm_paper_tear(HWND w) {
  np_app *printer = app;
  if (printer && printer->paper_lines && MessageBoxA(w, "Tear off the printed paper?", "Printer",
      MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES && app == printer) {
    np_paper_clear(app);
    InvalidateRect(w,NULL,FALSE);
  }
}
/* Printer paper as plain text (np_paper_text, doc/native/printer-text.md):
   Unicode on the clipboard, a UTF-8 file, CR LF line ends. */
static HMENU paper_context_menu(void) {
  HMENU m=CreatePopupMenu();
  if(!m)return NULL;
  AppendMenuA(m,MF_STRING,PAPER_COPY_TEXT,"Copy as Text");
  AppendMenuA(m,MF_STRING,PAPER_SAVE_TEXT,"Save as Text...");
  AppendMenuA(m,MF_SEPARATOR,0,NULL);
  AppendMenuA(m,MF_STRING,PAPER_SAVE,"Export Image...");
  AppendMenuA(m,MF_STRING,PAPER_CLEAR,"Tear Off Paper");
  return m;
}
static char *paper_text_or_notice(HWND w,size_t *size) {
  char *text=app?np_paper_text(app,"\r\n",size):NULL;
  if(!text)MessageBoxA(w,app&&app->paper_lines?"This paper cannot be read as text.":"There is no printed paper.","Printer",MB_ICONINFORMATION);
  return text;
}
static bool paper_copy_text(HWND w) {
  size_t size=0;char *text=paper_text_or_notice(w,&size);
  if(!text)return false;
  int count=MultiByteToWideChar(CP_UTF8,0,text,(int)size+1,NULL,0);
  HGLOBAL block=count>0?GlobalAlloc(GMEM_MOVEABLE,(size_t)count*sizeof(wchar_t)):NULL;
  bool ok=false;
  wchar_t *wide=block?GlobalLock(block):NULL;
  if(wide) {
    bool converted=MultiByteToWideChar(CP_UTF8,0,text,(int)size+1,wide,count)==count;GlobalUnlock(block);
    if(converted&&clipboard_open_and_empty(w)) {ok=SetClipboardData(CF_UNICODETEXT,block)!=NULL;CloseClipboard();}
  }
  if(!ok&&block)GlobalFree(block);
  free(text);
  if(!ok)MessageBoxA(w,"Could not put the paper's text on the clipboard.","Printer",MB_ICONERROR);
  return ok;
}
static bool paper_save_text(HWND w,char *path) {
  size_t size=0;char *text=paper_text_or_notice(w,&size);
  if(!text)return false;
  bool ok=true;
  if(choose(w,path,true,"Text file (*.txt)\0*.txt\0\0")) {
    ok=np_write_file_atomic(path,text,size);   /* the file there before stays until all of the new one is written */
    if(!ok)MessageBoxA(w,"The text file could not be written.","Printer",MB_ICONERROR);
  }
  free(text);
  return ok;
}
static bool face_paper_press;
static LRESULT CALLBACK paperproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  static int wheel_remainder;
  if(msg==WM_ERASEBKGND)return 1;
  if(msg==WM_CREATE) {
    paper_app_seen=NULL;paper_lines_seen=0;paper_width_seen=paper_height_seen=0;paper_scroll=0;wheel_remainder=0;
    paper_update(w);SetTimer(w,1,250,NULL);return 0;
  }
  if(msg==WM_SIZE) {if(wp!=SIZE_MINIMIZED){paper_update(w);InvalidateRect(w,NULL,FALSE);}return 0;}
  if(msg==WM_TIMER) {
    if(paper_app_seen!=app || (app && app->paper_revision!=paper_revision_seen)) {
      paper_update(w);InvalidateRect(w,NULL,FALSE);
    }
    return 0;
  }
  if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP) {
    RECT r;GetClientRect(w,&r);
    int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
    bool on_roll=app && app->paper_lines && PtInRect(&r,(POINT){x,y}) &&
                 y+paper_scroll < paper_roll_pixels(app->paper_lines,r.right);
    if(msg==WM_LBUTTONDOWN) {
      if(on_roll)SetCapture(w);
    } else if(GetCapture()==w) {
      ReleaseCapture();
      if(on_roll)confirm_paper_tear(w);
    }
    return 0;
  }
  if(msg==WM_CONTEXTMENU) {
    /* The tape's own menu: its text (doc/native/printer-text.md), its image, tearing it off. */
    HMENU menu=paper_context_menu();POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(p.x==-1&&p.y==-1){p.x=p.y=0;ClientToScreen(w,&p);}
    UINT command=menu?TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,w,NULL):0;
    if(menu)DestroyMenu(menu);
    if(command)SendMessage(GetWindow(w,GW_OWNER),WM_COMMAND,command,0);
    return 0;
  }
  if(msg==WM_VSCROLL || msg==WM_MOUSEWHEEL) {
    RECT r;GetClientRect(w,&r);
    if(msg==WM_MOUSEWHEEL) {
      wheel_remainder+=GET_WHEEL_DELTA_WPARAM(wp)*40;
      paper_scroll-=wheel_remainder/WHEEL_DELTA;
      wheel_remainder%=WHEEL_DELTA;
    }
    else switch(LOWORD(wp)) {
      case SB_TOP:paper_scroll=0;break;
      case SB_BOTTOM:paper_scroll=paper_roll_pixels(paper_lines_seen,r.right);break;
      case SB_LINEUP:paper_scroll-=paper_edge(NP_PAPER_SLOT_ROWS,r.right);break;
      case SB_LINEDOWN:paper_scroll+=paper_edge(NP_PAPER_SLOT_ROWS,r.right);break;
      case SB_PAGEUP:paper_scroll-=r.bottom;break;
      case SB_PAGEDOWN:paper_scroll+=r.bottom;break;
      case SB_THUMBTRACK:case SB_THUMBPOSITION: {
        SCROLLINFO si={sizeof si,SIF_TRACKPOS};GetScrollInfo(w,SB_VERT,&si);paper_scroll=si.nTrackPos;break;
      }
    }
    int max=paper_roll_pixels(paper_lines_seen,r.right)-r.bottom;if(max<0)max=0;
    if(paper_scroll<0)paper_scroll=0;if(paper_scroll>max)paper_scroll=max;
    SetScrollPos(w,SB_VERT,paper_scroll,TRUE);InvalidateRect(w,NULL,FALSE);return 0;
  }
  if(msg==WM_PAINT) {
    PAINTSTRUCT ps;HDC target=BeginPaint(w,&ps);RECT r;GetClientRect(w,&r);
    HBITMAP bitmap=NULL;HGDIOBJ old=NULL;HDC buffer=begin_buffer(target,r,&bitmap,&old);
    HDC dc=buffer?buffer:target;FillRect(dc,&r,(HBRUSH)GetStockObject(WHITE_BRUSH));
    /* Printer paper style "HP printer font (smooth)": same renderer as the
       embedded paper at this window's dot pitch, cached until the tape,
       scroll position or viewport dimensions change. The style
       is the open printer's own (np_paper_font_draw, as paint_paper_text). */
    bool text=false;
    COLORREF ink=paper_ink(RGB(0,0,0));
    if(app && app->paper && np_paper_font_draw(app,np_ws_paper_font(window_settings.flags),np_ws_paper_font_41(window_settings.flags)) &&
       printer_font_available() && r.right>0 && r.bottom>0) {
      np_paper_text_kind kind=np_paper_text_kind_of(app);
      static uint32_t *image;static size_t image_size;static const np_app *seen_app;
      static unsigned seen_revision,seen_lines;static int seen_scroll=-1,seen_width,seen_height;
      static COLORREF seen_ink;
      int width=r.right;
      double pitch=width/(double)NP_PAPER_WIDTH;
      text=true;
      if(!image||seen_ink!=ink||seen_app!=app||seen_revision!=app->paper_revision||seen_lines!=app->paper_lines||
         seen_scroll!=paper_scroll||seen_width!=width||seen_height!=r.bottom) {
        size_t need=(size_t)width*r.bottom*sizeof *image;
        if(need>image_size){uint32_t *next=realloc(image,need);if(next){image=next;image_size=need;}else text=false;}
        paper_geometry g={width,r.bottom,pitch,pitch,paper_scroll/pitch};
        if(text&&!paper_text_render(dc,app,kind,g,image,RGB(255,255,255),ink))text=false;
        if(text){seen_ink=ink;seen_app=app;seen_revision=app->paper_revision;seen_lines=app->paper_lines;seen_scroll=paper_scroll;seen_width=width;seen_height=r.bottom;}
        else seen_app=NULL;
      }
      if(text) {
        BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof bi.bmiHeader;bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-r.bottom;
        bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
        SetDIBitsToDevice(dc,0,0,width,r.bottom,0,0,0,r.bottom,image,&bi,DIB_RGB_COLORS);
      }
    }
    HBRUSH blue_brush=!text&&ink ? CreateSolidBrush(ink) : NULL;
    HBRUSH dot_brush=blue_brush ? blue_brush : (HBRUSH)GetStockObject(BLACK_BRUSH);
    if(!text && app && app->paper)for(unsigned l=0;l<app->paper_lines;l++) {
      int row=np_paper_line_row(l)+NP_PAPER_FEED_ROWS;
      if(paper_edge(row+NP_PAPER_INK_ROWS,r.right)<=paper_scroll)continue;
      if(paper_edge(row,r.right)-paper_scroll>=r.bottom)break;
      for(int x=0;x<NP_PAPER_WIDTH;x++)for(int y=0;y<NP_PAPER_INK_ROWS;y++)
        if(app->paper[l*NP_PAPER_WIDTH+x]&(1u<<y)) {
          RECT dot={paper_edge(x,r.right),paper_edge(row+y,r.right)-paper_scroll,
                    paper_edge(x+1,r.right),paper_edge(row+y+1,r.right)-paper_scroll};
          FillRect(dc,&dot,dot_brush);
        }
    }
    if(blue_brush)DeleteObject(blue_brush);
    if(buffer)end_buffer(target,buffer,r,bitmap,old);EndPaint(w,&ps);return 0;
  }
  if(msg==WM_DESTROY) {KillTimer(w,1);paper_window=NULL;return 0;}
  return DefWindowProc(w,msg,wp,lp);
}
