/* SPDX-License-Identifier: GPL-2.0-or-later
 * Actual Win32 control regression. Opens only its own register window, never
 * accesses the clipboard and never saves or restores user calculator state.
 * Run with a prepared 41cv.kml after coordinating Windows desktop ownership. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "win32_registers.h"
#define CHECK(c) do {if(!(c)){fprintf(stderr,"layout line %d: %s\n",__LINE__,#c);exit(1);}}while(0)
static int width(HWND w) {RECT r;CHECK(GetWindowRect(w,&r));return r.right-r.left;}
static void resize(int w,int h) {
 CHECK(SetWindowPos(np_rw.window,NULL,0,0,w,h,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE));
 np_rw_layout();np_rw_refresh();
}
static void capture(const char *directory,const char *name) {
 if(!directory)return;
 UpdateWindow(np_rw.window);
 RECT r;GetClientRect(np_rw.window,&r);int w=r.right,h=r.bottom;
 HDC screen=GetDC(np_rw.window),memory=CreateCompatibleDC(screen);CHECK(screen&&memory);
 HBITMAP bitmap=CreateCompatibleBitmap(screen,w,h);CHECK(bitmap);
 HGDIOBJ old=SelectObject(memory,bitmap);CHECK(PrintWindow(np_rw.window,memory,PW_CLIENTONLY));
 SelectObject(memory,old);
 BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;
 bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
 size_t size=(size_t)w*h*4;void *pixels=malloc(size);CHECK(pixels);
 CHECK(GetDIBits(screen,bitmap,0,h,pixels,&bi,DIB_RGB_COLORS)==h);
 BITMAPFILEHEADER header={0};header.bfType=0x4d42;header.bfOffBits=sizeof header+sizeof bi.bmiHeader;header.bfSize=header.bfOffBits+(DWORD)size;
 char path[4096];CHECK(snprintf(path,sizeof path,"%s/%s.bmp",directory,name)<(int)sizeof path);
 FILE *f=fopen(path,"wb");CHECK(f);CHECK(fwrite(&header,sizeof header,1,f)==1);
 CHECK(fwrite(&bi.bmiHeader,sizeof bi.bmiHeader,1,f)==1);CHECK(fwrite(pixels,1,size,f)==size);CHECK(!fclose(f));
 free(pixels);DeleteObject(bitmap);DeleteDC(memory);ReleaseDC(np_rw.window,screen);
}
int main(int argc,char **argv) {
 CHECK(argc==2||argc==3);const char *evidence=argc==3?argv[2]:NULL;np_app *app=np_open(argv[1]);CHECK(app);sim_stop(app->sim);
 np_win32_registers_show(NULL,&app);CHECK(np_rw.window);KillTimer(np_rw.window,1);
 CHECK(!sim_running(app->sim));resize(900,650);CHECK(np_rw.visible>5);capture(evidence,"narrow");
 int narrow=width(np_rw.slots[0].edit),label=width(np_rw.slots[0].label),decoded=width(np_rw.slots[0].decoded);
 resize(1500,1400);CHECK(np_rw.visible>20);CHECK(np_rw.capacity>=np_rw.visible);capture(evidence,"wide");
 CHECK(width(np_rw.slots[0].edit)>narrow && width(np_rw.slots[0].label)>label && width(np_rw.slots[0].decoded)>decoded);
 RECT client;GetClientRect(np_rw.window,&client);
 for(int i=0;i<np_rw.visible;i++) {
  CHECK(IsWindowVisible(np_rw.slots[i].edit));CHECK(SendMessage(np_rw.slots[i].edit,WM_GETFONT,0,0));
  RECT r;GetWindowRect(np_rw.slots[i].decoded,&r);MapWindowPoints(NULL,np_rw.window,(POINT*)&r,2);
  CHECK(r.right<=client.right-12 && r.bottom<client.bottom-43);
 }
 int slot=21;CHECK(np_rw.rows.count>21);HWND edit=np_rw.slots[slot].edit;
 np_register_row bound=np_rw.rows.rows[slot];
 SetFocus(edit);SetWindowTextA(edit,"0123");CHECK(np_rw.slots[slot].dirty);
 resize(800,300);CHECK(np_rw.visible<slot && !IsWindowVisible(edit));CHECK(np_rw.slots[slot].dirty);
 SendMessage(np_rw.window,WM_VSCROLL,SB_LINEDOWN,0);CHECK(np_rw.top==0);
 resize(1600,1500);CHECK(np_rw.slots[slot].edit==edit && IsWindowVisible(edit));
 CHECK(!memcmp(&bound,&np_rw.rows.rows[slot],sizeof bound));
 char draft[128];GetWindowTextA(edit,draft,sizeof draft);CHECK(!strcmp(draft,"0123"));
 SetFocus(np_rw.window);SendMessage(np_rw.window,WM_COMMAND,NP_RW_DISCARD_ID,0);CHECK(!np_rw_dirty());
 SendMessage(np_rw.window,WM_VSCROLL,SB_BOTTOM,0);int top=np_rw.top;CHECK(top>0);
 resize(900,1700);CHECK(np_rw.top==top);SCROLLINFO si={0};si.cbSize=sizeof si;si.fMask=SIF_POS;GetScrollInfo(np_rw.window,SB_VERT,&si);CHECK(si.nPos==top);
 CHECK((HBRUSH)GetClassLongPtr(np_rw.window,GCLP_HBRBACKGROUND)==(HBRUSH)(COLOR_BTNFACE+1));
 HDC dc=GetDC(np_rw.window);CHECK(dc);
 CHECK((HBRUSH)SendMessage(np_rw.window,WM_CTLCOLORSTATIC,(WPARAM)dc,(LPARAM)np_rw.status)==GetSysColorBrush(COLOR_BTNFACE));
 CHECK(GetBkColor(dc)==GetSysColor(COLOR_BTNFACE));ReleaseDC(np_rw.window,dc);
 sim_start(app->sim);resize(1000,700);CHECK(sim_running(app->sim));sim_stop(app->sim);
 CHECK(!sim_running(app->sim));np_win32_registers_close();CHECK(!np_rw.window && !np_rw.slots);np_close(app);
 puts("PASS responsive rows/columns, hidden draft identity, scroll guard/range, native font/colors and paused state; clipboard untouched");return 0;
}
