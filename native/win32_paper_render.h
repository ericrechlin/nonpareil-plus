/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included by win32.c. The face and the Printer window share the font
   renderer. The embedded paper also uses the face's scaling settings. */

/* Embedded paper at window resolution.  The core bakes the tape into the
   skin with nearest sampling at skin resolution (168 dots onto e.g. 222 px
   on the HP-97, so every third dot doubles), and scaling the face can only
   enlarge that.  Here the paper rectangle is redrawn from the dot image
   itself with the selected algorithm, at every size including 1x. */
/* Printer paper style "HP printer font (smooth)": HPprinter.ttf (teenix.org;
   see third_party/hpprinter) is embedded as RCDATA 2 and loaded privately. */
static bool printer_font_available(void) {
  static int state; /* 0 unknown, 1 loaded, -1 unavailable */
  if(!state) {
    HRSRC r=FindResourceA(NULL,MAKEINTRESOURCEA(2),MAKEINTRESOURCEA(10)); /* RT_RCDATA */
    HGLOBAL g=r?LoadResource(NULL,r):NULL;void *data=g?LockResource(g):NULL;DWORD fonts=0;
    state=data&&AddFontMemResourceEx(data,SizeofResource(NULL,r),NULL,&fonts)&&fonts?1:-1;
  }
  return state>0;
}
static void paper_missing_glyph(const np_app *a,np_paper_text_kind kind,int code) {
  static bool logged[NP_PAPER_TEXT_HELIOS+1][128];
  if(code<0||code>=128||logged[kind][code])return;
  logged[kind][code]=true;
  char message[160];
  snprintf(message,sizeof message,"Nonpareil+: the HP printer font has no glyph for %s code %d (%s); drawing the ROM dot pattern.\n",
           kind==NP_PAPER_TEXT_PICK?"PICK":"HP-10",code,np_paper_code_name(a,code));
  OutputDebugStringA(message);fputs(message,stderr);
}
/* Draw the paper as text in the HP printer font, falling back to ROM dots
   per cell (unknown pattern, missing glyph) or per line (not decodable).
   The font is itself a slanted 5x7 dot design: its dot centres are 107
   units apart horizontally (column 0 at x=53) and 86 vertically (bottom
   row at y=37), so each glyph is transformed onto the paper's dot grid.
   GDI's own antialiasing renders dots of about one pixel far too light, so
   the text layer is drawn S times larger without antialiasing and box
   filtered down to exact coverage, then cached until the paper or the size
   changes. */
/* Geometry of a paper image: pixel pitch of one dot (px, py) and the roll
   dot row shown at the top of the image. The roll is the blank lead line,
   then each printed line's slot of ten rows: two blank feed rows above its
   eight dot rows (paper_render.h). The embedded paper and the Printer Paper
   window differ only in these. */
typedef struct { int width,height; double px,py,first; } paper_geometry;
static COLORREF paper_ink(COLORREF standard) {
  return (window_settings.flags&NP_WS_BLUE_PRINT)
    ? RGB((NP_PAPER_BLUE_RGB>>16)&255,(NP_PAPER_BLUE_RGB>>8)&255,NP_PAPER_BLUE_RGB&255)
    : standard;
}
static void paper_text_layer(HDC dc,const np_app *a,int S,paper_geometry g,np_paper_text_kind kind) {
  double px=S*g.px,py=S*g.py;
  double sx=px/107.0,sy=py/86.0;
  int height=(int)lround(1024.0*sy);if(height<1)height=1;
  HFONT font=CreateFontW(-height,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_TT_ONLY_PRECIS,
                         CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,DEFAULT_PITCH,L"HPprinter");
  HBRUSH ink=(HBRUSH)GetStockObject(BLACK_BRUSH);
  unsigned lines=a->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:a->paper_lines;
  int prior=SetGraphicsMode(dc,GM_ADVANCED);HGDIOBJ old_font=SelectObject(dc,font);
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(0,0,0));SetTextAlign(dc,TA_BASELINE|TA_LEFT);
  #define DOT(col,row) do{RECT d={(int)lround((col)*px),line_top+(int)lround((row)*py),(int)lround(((col)+1)*px),line_top+(int)lround(((row)+1)*py)};FillRect(dc,&d,ink);}while(0)
  for(int line=np_paper_first_line(g.first);line<(int)lines;line++) {
    int line_top=(int)lround((np_paper_line_row(line)-g.first)*py);
    if(line_top>=S*g.height)break;
    if(line_top+10*py<0)continue;
    const uint8_t *tape=a->paper+(size_t)line*NP_PAPER_WIDTH;
    np_paper_cell cells[NP_PAPER_TEXT_CELLS];
    int count=np_paper_line_cells(a,(unsigned)line,cells,NP_PAPER_TEXT_CELLS);
    if(count<0) { /* not text: the whole line as ROM dots */
      for(int x=0;x<NP_PAPER_WIDTH;x++)for(int y=0;y<8;y++)if(tape[x]&(1u<<y))DOT(x,y+NP_PAPER_FEED_ROWS);
      continue;
    }
    int saved=SaveDC(dc);
    if(saved)IntersectClipRect(dc,0,line_top+(int)lround(NP_PAPER_FEED_ROWS*py),
                             S*g.width,line_top+(int)lround(NP_PAPER_SLOT_ROWS*py));
    for(int i=0;i<count;i++) {
      np_paper_cell *cell=&cells[i];
      if(cell->glyph==' ')continue;
      if(!cell->glyph) {
        if(cell->code>=0)paper_missing_glyph(a,kind,cell->code);
        for(int x=0;x<5;x++)for(int y=0;y<8;y++)if(tape[cell->column+x]&(1u<<y))DOT(cell->column+x,y+NP_PAPER_FEED_ROWS);
        continue;
      }
      double x0=(cell->column+0.5)*px-53.0*sx; /* font column 0 centre -> data column 0 centre */
      double baseline=line_top+(NP_PAPER_FEED_ROWS+6.5)*py+37.0*sy; /* The ink rows start two feed rows down */
      XFORM t={(FLOAT)(sx/sy),0,0,1,(FLOAT)x0,(FLOAT)baseline};SetWorldTransform(dc,&t);
      wchar_t text=(wchar_t)cell->glyph;TextOutW(dc,0,0,&text,1);
      XFORM identity={1,0,0,1,0,0};SetWorldTransform(dc,&identity);
    }
    if(saved)RestoreDC(dc,saved);
  }
  #undef DOT
  SelectObject(dc,old_font);SetGraphicsMode(dc,prior);DeleteObject(font);
}
/* The font's dots are smaller than the dot pitch (and its digits' smaller
   than its letters'), so its text reads lighter than the ROM rendering.
   Scale each font-drawn cell's coverage so the cell carries the same ink
   as the ROM rendering of that character: its ink dots times one dot's
   area. Bisection finds the gain under clamping at full ink. */
static void paper_text_density(const np_app *a,float *cover,paper_geometry g) {
  unsigned lines=a->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:a->paper_lines;
  int w=g.width,h=g.height;
  for(int line=np_paper_first_line(g.first);line<(int)lines;line++) {
    double line_top=(np_paper_line_row(line)-g.first)*g.py;
    if(line_top>=h)break;
    if(line_top+10*g.py<0)continue;
    np_paper_cell cells[NP_PAPER_TEXT_CELLS];
    int count=np_paper_line_cells(a,(unsigned)line,cells,NP_PAPER_TEXT_CELLS);
    const uint8_t *tape=a->paper+(size_t)line*NP_PAPER_WIDTH;
    for(int i=0;i<count;i++) {
      if(!cells[i].glyph||cells[i].glyph==' ')continue;
      int dots=0;for(int x=0;x<5;x++)for(int y=0;y<8;y++)dots+=(tape[cells[i].column+x]>>y)&1;
      int x0=(int)lround((cells[i].column-2)*g.px),x1=(int)lround((cells[i].column+5)*g.px); /* the 7-column cell: no overlap */
      int y0=(int)floor(line_top+NP_PAPER_FEED_ROWS*g.py),y1=(int)ceil(line_top+NP_PAPER_SLOT_ROWS*g.py); /* The cell's eight ink rows */
      /* A cell cut by the image edge is scaled by its whole-cell ink. */
      bool clipped=y0<0||y1>h;
      if(x0<0)x0=0;if(y0<0)y0=0;if(x1>w)x1=w;if(y1>h)y1=h;
      if(clipped||x0>=x1||y0>=y1)continue;
      double have=0;for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)have+=cover[(size_t)y*w+x];
      double want=dots*g.px*g.py;
      if(have<=0||want<=have)continue;
      double lo=1,hi=8;
      for(int k=0;k<24;k++){double gain=(lo+hi)/2,sum=0;for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){double c=cover[(size_t)y*w+x]*gain;sum+=c>1?1:c;}if(sum<want)lo=gain;else hi=gain;}
      for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){float *c=&cover[(size_t)y*w+x];*c=*c*(float)lo>1?1:*c*(float)lo;}
    }
  }
}
/* Render the paper text into image (g.width x g.height, 0x00RRGGBB): the
   layer is drawn S times larger without antialiasing, box filtered to
   coverage, density-matched, and blended ink over paper. */
static bool paper_text_render(HDC dc,const np_app *a,np_paper_text_kind kind,paper_geometry g,uint32_t *image,COLORREF paper,COLORREF ink) {
  int S=8;while(S>2&&(double)g.width*g.height*S*S*4>32e6)S--;
  int bw=g.width*S,bh=g.height*S;
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof bi.bmiHeader;bi.bmiHeader.biWidth=bw;bi.bmiHeader.biHeight=-bh;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  void *bits=NULL;HDC mem=CreateCompatibleDC(dc);HBITMAP dib=mem?CreateDIBSection(mem,&bi,DIB_RGB_COLORS,&bits,NULL,0):NULL;
  float *cover=malloc((size_t)g.width*g.height*sizeof *cover);
  if(!dib||!bits||!cover){free(cover);if(dib)DeleteObject(dib);if(mem)DeleteDC(mem);return false;}
  HGDIOBJ old=SelectObject(mem,dib);
  RECT all={0,0,bw,bh};FillRect(mem,&all,(HBRUSH)GetStockObject(WHITE_BRUSH));
  paper_text_layer(mem,a,S,g,kind);GdiFlush();
  const uint32_t *src=bits;
  for(int y=0;y<g.height;y++)for(int x=0;x<g.width;x++) {
    unsigned dark=0;
    for(int j=0;j<S;j++){const uint32_t *row=src+(size_t)(y*S+j)*bw+x*S;for(int i=0;i<S;i++)dark+=255u-(row[i]&0xff);}
    cover[(size_t)y*g.width+x]=(float)(dark/(255.0*S*S));
  }
  paper_text_density(a,cover,g);
  int pr=GetRValue(paper),pg=GetGValue(paper),pb=GetBValue(paper),ir=GetRValue(ink),ig=GetGValue(ink),ib=GetBValue(ink);
  for(size_t i=0;i<(size_t)g.width*g.height;i++) {
    double c=cover[i];
    int r=(int)lround(pr+(ir-pr)*c),gg=(int)lround(pg+(ig-pg)*c),b=(int)lround(pb+(ib-pb)*c);
    image[i]=(uint32_t)r<<16|(uint32_t)gg<<8|(uint32_t)b;
  }
  free(cover);SelectObject(mem,old);DeleteObject(dib);DeleteDC(mem);
  return true;
}
static bool animated_paper_font(const np_app *a, unsigned first, int lines,
                                int samples, uint32_t *pixels) {
  paper_geometry g = {NP_PAPER_WIDTH * samples, lines * NP_PAPER_SLOT_ROWS * samples,
                      samples, samples, np_paper_line_row(first)};
  if (!paper_text_render(NULL,a,np_paper_text_kind_of(a),g,pixels,RGB(255,255,255),RGB(0,0,0)))
    return false;
  for (size_t i = 0; i < (size_t)g.width * g.height; i++)
    pixels[i] |= 0xff000000u;
  return true;
}

static bool paint_paper_text(HDC dc,int left,int top,int pw,int full,int rows) {
  /* The style the open printer's own setting selects (np_paper_font_draw):
     the built-in printers' choice, and on the HP-41's
     thermal 82143A only the HP-41's own choice of the font (off by
     default). */
  if(!np_paper_font_draw(app,np_ws_paper_font(window_settings.flags),np_ws_paper_font_41(window_settings.flags))||
     !printer_font_available()||pw<=0||full<=0)return false;
  np_paper_text_kind kind=np_paper_text_kind_of(app);
  static uint32_t *image;static size_t image_size;
  static const np_app *seen_app;static unsigned seen_revision,seen_lines;static int seen_pw,seen_full,seen_rows;
  static COLORREF seen_ink;
  COLORREF ink=paper_ink(RGB(0x20,0x20,0x20));
  if(!image||ink!=seen_ink||app!=seen_app||app->paper_revision!=seen_revision||app->paper_lines!=seen_lines||
     pw!=seen_pw||full!=seen_full||rows!=seen_rows) {
    size_t need=(size_t)pw*full*sizeof *image;
    if(need>image_size){uint32_t *next=realloc(image,need);if(!next)return false;image=next;image_size=need;}
    unsigned lines=app->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:app->paper_lines;
    paper_geometry g={pw,full,(double)pw/NP_PAPER_WIDTH,(double)full/rows,(double)np_paper_tape_rows(lines)-rows};
    if(!paper_text_render(dc,app,kind,g,image,RGB(255,255,248),ink)){seen_app=NULL;return false;}
    seen_ink=ink;seen_app=app;seen_revision=app->paper_revision;seen_lines=app->paper_lines;seen_pw=pw;seen_full=full;seen_rows=rows;
  }
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof bi.bmiHeader;bi.bmiHeader.biWidth=pw;bi.bmiHeader.biHeight=-full;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  SetDIBitsToDevice(dc,left,top,pw,full,0,0,0,full,image,&bi,DIB_RGB_COLORS);
  return true;
}
static void paint_paper(HDC dc,RECT c,int dw,int dh) {
  if(!app||!app->kml||!app->kml->has_paper||app->printer.back||app->width<=0||app->height<=0)return;
  int rows=np_paper_dot_rows(app->kml);if(rows<=0||rows>4096)return;
  /* Only the visible paper is drawn (one line, growing to the whole
     rectangle), bottom anchored; visible rows are the bottom rows of the tape. */
  int visible=np_paper_visible_dot_rows(app);if(visible<=0||visible>rows)return;
  static uint32_t *dots;static int dot_rows;static uint64_t revision;
  static const np_app *seen_app;static unsigned seen_paper,seen_lines;static int seen_rows;
  if(rows!=dot_rows){uint32_t *next=realloc(dots,(size_t)rows*NP_PAPER_WIDTH*sizeof *next);if(!next)return;dots=next;dot_rows=rows;}
  if(!np_paper_visible_dots(app,dots,visible))return;
  bool blue=(window_settings.flags&NP_WS_BLUE_PRINT)!=0;
  static bool seen_blue;
  if(blue)
    for(size_t i=0;i<(size_t)visible*NP_PAPER_WIDTH;i++)
      if(dots[i]==0xff202020u)dots[i]=0xff000000u|NP_PAPER_BLUE_RGB;
  if(blue!=seen_blue||app!=seen_app||app->paper_revision!=seen_paper||app->paper_lines!=seen_lines||visible!=seen_rows){
    revision++;seen_blue=blue;seen_app=app;seen_paper=app->paper_revision;seen_lines=app->paper_lines;seen_rows=visible;}
  kml_offset_t p=app->kml->paper_offset;kml_size_t s=app->kml->paper_size;
  double sx=(double)dw/app->width,sy=(double)dh/app->height;
  int left=c.left+(int)lround(p.x*sx),top=c.top+(int)lround(p.y*sy);
  int right=c.left+(int)lround((p.x+s.width)*sx),bottom=c.top+(int)lround((p.y+s.height)*sy);
  int pw=right-left,ph=bottom-top;if(pw<=0||ph<=0)return;
  /* Same geometry as the core: one dot is s.width/168 skin pixels in both
     axes; the image is top-aligned and its last row may be cut off. */
  int full=(int)lround((double)visible*pw/NP_PAPER_WIDTH);if(full>ph)full=ph;
  int ptop=bottom-full;
  int saved=SaveDC(dc);IntersectClipRect(dc,left,top,right,bottom);
  if(paint_paper_text(dc,left,ptop,pw,full,visible)){RestoreDC(dc,saved);return;}
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof bi.bmiHeader;bi.bmiHeader.biPlanes=1;
  bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  const uint32_t *scaled=NULL;
  if(window_settings.scaling==NP_WS_LANCZOS) {
    np_resample_options options={false,true,0,0xfffff8};
    scaled=np_resample_get(&paper_scale_cache,dots,NP_PAPER_WIDTH,visible,revision,pw,full,options);
  }
  if(scaled) {
    bi.bmiHeader.biWidth=pw;bi.bmiHeader.biHeight=-full;
    SetDIBitsToDevice(dc,left,ptop,pw,full,0,0,0,full,scaled,&bi,DIB_RGB_COLORS);
  } else {
    bi.bmiHeader.biWidth=NP_PAPER_WIDTH;bi.bmiHeader.biHeight=-visible;
    SetStretchBltMode(dc,window_settings.scaling==NP_WS_NEAREST?COLORONCOLOR:HALFTONE);SetBrushOrgEx(dc,0,0,NULL);
    StretchDIBits(dc,left,ptop,pw,full,0,0,NP_PAPER_WIDTH,visible,dots,&bi,DIB_RGB_COLORS,SRCCOPY);
  }
  RestoreDC(dc,saved);
}
