/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Actual Windows/GDI acceptance using the production window procedures.
 * Paper is a deterministic fixture, not a firmware/printer conformance test. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#define WinMain presentation_application_main
#include "../native/win32.c"
#undef WinMain
int main(int argc,char **argv) {
  assert(argc==2);SetProcessDPIAware();
  INITCOMMONCONTROLSEX controls={sizeof controls,ICC_STANDARD_CLASSES};assert(InitCommonControlsEx(&controls));
  char controls_path[MAX_PATH];assert(GetModuleFileNameA(GetModuleHandleA("comctl32.dll"),controls_path,sizeof controls_path));
  assert(strstr(controls_path,"WinSxS") || strstr(controls_path,"winsxs"));
  puts("PASS: common-controls v6 activation from Windows side-by-side assembly");
  HKEY test_key;char test_path[128];snprintf(test_path,sizeof test_path,"Software\\NonpareilPresentationTest-%lu",GetCurrentProcessId());
  assert(RegCreateKeyExA(HKEY_CURRENT_USER,test_path,0,NULL,0,KEY_ALL_ACCESS,NULL,&test_key,NULL)==ERROR_SUCCESS);
  assert(RegOverridePredefKey(HKEY_CURRENT_USER,test_key)==ERROR_SUCCESS);
  app=np_open(argv[1]);assert(app);sim_stop(app->sim);paused=true;
  HINSTANCE instance=GetModuleHandle(NULL);
  WNDCLASSA wc={0};wc.lpfnWndProc=wndproc;wc.hInstance=instance;wc.lpszClassName="PresentationTest";assert(RegisterClassA(&wc));
  HMENU menu=CreateMenu();for(int i=0;i<5;i++)AppendMenuA(menu,MF_POPUP,(UINT_PTR)CreatePopupMenu(),"Test");
  HWND w=CreateWindowA(wc.lpszClassName,"Nonpareil presentation acceptance",WS_OVERLAPPEDWINDOW,50,50,600,600,NULL,menu,instance,NULL);assert(w);
  KillTimer(w,1);ShowWindow(w,SW_SHOW);fit_scale(w,1);UpdateWindow(w);
  SendMessage(w,WM_COMMAND,MAXIMUM_SPEED,0);assert(app->speed_ratio==0);
  SendMessage(w,WM_KEYDOWN,VK_TAB,0);assert(app->speed_ratio==0);
  SendMessage(w,WM_KEYUP,VK_TAB,0);assert(app->speed_ratio==0);
  SendMessage(w,WM_COMMAND,SPEED_BASE+2,0);assert(app->speed_ratio==1);
  assert(!sim_running(app->sim));puts("PASS: Maximum, Tab preservation and paused state");
  app->dirty=false;
  RECT one;GetClientRect(w,&one);
  assert(one.right==app->width && one.bottom==app->height);
  SendMessage(w,WM_COMMAND,ZOOM_BASE+4,0);RECT two;GetClientRect(w,&two);assert(zoom_steps[4]==2);
  /* 1x is not the design size (600 px in the largest dimension, DPI-scaled), so 2x is twice
   one_x_scale times the design size, to a pixel of rounding. */
  double two_x=2*one_x_scale(w);
  assert(abs((int)two.right-(int)(one.right*two_x+.5))<=1 && abs((int)two.bottom-(int)(one.bottom*two_x+.5))<=1);
  assert(!GetUpdateRect(w,NULL,FALSE)); /* size command painted synchronously */
  SendMessage(w,WM_COMMAND,ZOOM_BASE+2,0);assert(!GetUpdateRect(w,NULL,FALSE));assert(zoom_steps[2]==1);
  /* Zoom In and Out step from 1x, and from a dragged size go
     to the next step up or down. */
  SendMessage(w,WM_COMMAND,ZOOM_IN,0);assert(fabs(current_scale(w)/one_x_scale(w)-1.5)<.01);
  SendMessage(w,WM_COMMAND,ZOOM_OUT,0);SendMessage(w,WM_COMMAND,ZOOM_OUT,0);
  assert(fabs(current_scale(w)/one_x_scale(w)-.75)<.01);
  fit_scale(w,1.2*one_x_scale(w));SendMessage(w,WM_COMMAND,ZOOM_IN,0);assert(fabs(current_scale(w)/one_x_scale(w)-1.5)<.01);
  fit_scale(w,1.2*one_x_scale(w));SendMessage(w,WM_COMMAND,ZOOM_OUT,0);assert(fabs(current_scale(w)/one_x_scale(w)-1)<.01);
  SendMessage(w,WM_KEYDOWN,VK_OEM_PLUS,0);  /* Ctrl is up: the calculator's key, no zoom */
  assert(fabs(current_scale(w)/one_x_scale(w)-1)<.01);
  puts("PASS: Zoom In and Zoom Out step through the sizes, from a step or between steps");
  SetWindowPos(w,NULL,0,0,701,503,SWP_NOMOVE|SWP_NOZORDER);
  assert(GetUpdateRect(w,NULL,FALSE));UpdateWindow(w);
  assert(!GetUpdateRect(w,NULL,FALSE));
  HDC dc=GetDC(w);assert(SendMessage(w,WM_ERASEBKGND,(WPARAM)dc,0)==1);ReleaseDC(w,dc);
  puts("PASS: paused single/double/arbitrary resize invalidation and immediate size-command paint");
  wc.lpfnWndProc=paperproc;wc.lpszClassName="PresentationPaperTest";assert(RegisterClassA(&wc));
  HWND paper=CreateWindowA(wc.lpszClassName,"Paper acceptance",WS_OVERLAPPEDWINDOW|WS_VSCROLL,80,80,380,350,w,NULL,instance,NULL);assert(paper);
  KillTimer(paper,1);ShowWindow(paper,SW_SHOW);
  free(app->paper);app->paper=calloc(NP_PAPER_LINES,NP_PAPER_WIDTH);assert(app->paper);
  app->paper_lines=100;app->paper_revision++;SendMessage(paper,WM_TIMER,1,0);UpdateWindow(paper);
  RECT r;GetClientRect(paper,&r);assert(paper_scroll==paper_roll_pixels(app->paper_lines,r.right)-r.bottom); /* the roll: its blank lead line, then the lines */
  app->paper_lines++;app->paper_revision++;SendMessage(paper,WM_TIMER,1,0);
  assert(paper_scroll==paper_roll_pixels(app->paper_lines,r.right)-r.bottom);
  SendMessage(paper,WM_VSCROLL,SB_TOP,0);assert(paper_scroll==0);
  app->paper_lines++;app->paper_revision++;SendMessage(paper,WM_TIMER,1,0);assert(paper_scroll==0);
  UpdateWindow(paper);assert(!GetUpdateRect(paper,NULL,FALSE));SendMessage(paper,WM_TIMER,1,0);
  assert(!GetUpdateRect(paper,NULL,FALSE));
  dc=GetDC(paper);assert(SendMessage(paper,WM_ERASEBKGND,(WPARAM)dc,0)==1);ReleaseDC(paper,dc);
  SendMessage(paper,WM_VSCROLL,SB_BOTTOM,0);assert(paper_scroll==paper_roll_pixels(app->paper_lines,r.right)-r.bottom);
  app->paper_lines=0;app->paper_revision++;SendMessage(paper,WM_TIMER,1,0);assert(!paper_scroll);
  puts("PASS: paper bottom-follow, scrolled-up preservation, no idle repaint, clear/clamp, erase suppression");
  DWORD objects=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
  for(int i=0;i<32;i++) {InvalidateRect(w,NULL,FALSE);UpdateWindow(w);InvalidateRect(paper,NULL,FALSE);UpdateWindow(paper);}
  assert(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=objects+2);
  puts("PASS: repeated calculator/paper buffer paints retain no GDI objects");

  /* Interactive sizing keeps the skin aspect (no bars). WM_SIZING
     goes through the production wndproc; the result is applied as Windows
     would, then the client must match the skin aspect within rounding. */
  const int edges[]={WMSZ_RIGHT,WMSZ_LEFT,WMSZ_BOTTOM,WMSZ_TOP,WMSZ_BOTTOMRIGHT,WMSZ_TOPLEFT,WMSZ_TOPRIGHT,WMSZ_BOTTOMLEFT};
  const int deltas[][2]={{173,0},{-91,0},{0,137},{0,-64},{211,59},{-40,180},{97,-33},{-120,-70}};
  for(unsigned i=0;i<8;i++) {
    RECT outer;GetWindowRect(w,&outer);RECT proposed=outer;
    bool left=edges[i]==WMSZ_LEFT||edges[i]==WMSZ_TOPLEFT||edges[i]==WMSZ_BOTTOMLEFT;
    bool top=edges[i]==WMSZ_TOP||edges[i]==WMSZ_TOPLEFT||edges[i]==WMSZ_TOPRIGHT;
    if(left)proposed.left-=deltas[i][0];else proposed.right+=deltas[i][0];
    if(top)proposed.top-=deltas[i][1];else proposed.bottom+=deltas[i][1];
    RECT asked=proposed;
    assert(SendMessage(w,WM_SIZING,edges[i],(LPARAM)&proposed)==TRUE);
    assert(left?proposed.right==asked.right:proposed.left==asked.left);
    assert(top?proposed.bottom==asked.bottom:proposed.top==asked.top);
    SetWindowPos(w,NULL,proposed.left,proposed.top,proposed.right-proposed.left,proposed.bottom-proposed.top,SWP_NOZORDER);
    RECT client;GetClientRect(w,&client);
    long err=labs((long)client.right*app->height-(long)(client.bottom-np_cl_strip_height())*app->width);
    if(err>(app->width>app->height?app->width:app->height)){fprintf(stderr,"edge %d client %ldx%ld skin %dx%d\n",edges[i],client.right,client.bottom,app->width,app->height);assert(0);}
    RECT content;content_rect(w,&content);
    assert(content.left<=1&&content.right>=client.right-1&&content.bottom>=client.bottom-1);
  }
  puts("PASS: interactive sizing (all eight edges) keeps the skin aspect with no bars");

  DestroyWindow(paper);DestroyWindow(w);
  assert(RegOverridePredefKey(HKEY_CURRENT_USER,NULL)==ERROR_SUCCESS);RegCloseKey(test_key);
  RegDeleteTreeA(HKEY_CURRENT_USER,test_path);return 0;
}
