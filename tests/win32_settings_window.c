/* SPDX-License-Identifier: GPL-2.0-or-later
 * Run only on a root-coordinated Windows desktop. Uses process-local temp prefs.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
/* The included production scale helper must never mutate the user's registry,
   even if a test assertion or an unexpected close takes an alternate path. */
static bool private_registry;   /* set only while HKEY_CURRENT_USER is redirected to a scratch key */
#define RegCreateKeyExA(...) (private_registry ? RegCreateKeyExA(__VA_ARGS__) : ERROR_ACCESS_DENIED)
#define RegSetValueExA(...) (private_registry ? RegSetValueExA(__VA_ARGS__) : ERROR_ACCESS_DENIED)
static int (WINAPI *real_message_box)(HWND,LPCSTR,LPCSTR,UINT)=MessageBoxA;
static int WINAPI injected_message_box(HWND,LPCSTR,LPCSTR,UINT);
#define MessageBoxA injected_message_box
static bool use_test_control;
static SHORT test_control_state;
static SHORT WINAPI test_key_state(int key) {
  return use_test_control ? (key == VK_CONTROL ? test_control_state : 0) : GetKeyState(key);
}
#define GetKeyState test_key_state
#define WinMain np_settings_application_main
/* Don't Save, whenever a state takes the place of a changed calculator: win32_review.c tests the question. */
static INT_PTR CALLBACK changes_ask_dialog(HWND,UINT,WPARAM,LPARAM);
static INT_PTR injected_dialog_box(HINSTANCE module,LPCDLGTEMPLATEA dialog,HWND owner,DLGPROC proc,LPARAM lp) {
  return proc==changes_ask_dialog?IDNO:DialogBoxIndirectParamA(module,dialog,owner,proc,lp);
}
#undef DialogBoxIndirectParamA
#define DialogBoxIndirectParamA injected_dialog_box
#include "../native/win32.c"
#undef WinMain
#undef GetKeyState
#include <assert.h>
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "helios.h"
static bool inject_timer_error;
static bool capture_restore_notice;
static char restore_notice[1024];
static unsigned nested_timer_calls;
static int WINAPI injected_message_box(HWND w,LPCSTR text,LPCSTR caption,UINT flags) {
  if(capture_restore_notice&&!strcmp(caption,"Restore state")) {
    snprintf(restore_notice,sizeof restore_notice,"%s",text);return IDOK;
  }
  if(inject_timer_error&&!strcmp(caption,"Autosave")) {
    assert(main_timer_active);uint64_t cycles=sim_get_cycle_count(app->sim);ULONGLONG tick=last_tick;
    SendMessage(w,WM_TIMER,1,0);nested_timer_calls++;
    assert(main_timer_active&&last_tick==tick&&sim_get_cycle_count(app->sim)==cycles);
    /* Model the later timestamp written by a nested callback in the old code. */
    last_tick=GetTickCount64()+1000;inject_timer_error=false;return IDOK;
  }
  return real_message_box(w,text,caption,flags);
}
static uint64_t file_hash(const char *path) {
  FILE *f=fopen(path,"rb");assert(f);uint64_t hash=1469598103934665603ULL;int c;
  while((c=fgetc(f))!=EOF)hash=(hash^(unsigned char)c)*1099511628211ULL;
  assert(!ferror(f));fclose(f);return hash;
}
static void restore_peripheral_session(HWND w) {
  const unsigned char raw[] = {0xc0,0,0xf7,0,'N','P','T','E','S','T',0x12,0x83,0x13,0x40,0xc0,0,0x0d};
  FILE *f=fopen("peripheral-session.raw","wb");
  assert(f&&fwrite(raw,1,sizeof raw,f)==sizeof raw&&!fclose(f));
  sim_stop(app->sim);
  assert(np_hp41_import_raw(app,"peripheral-session.raw"));
  uint64_t status,value=UINT64_C(0x12345000000002),actual=0;
  assert(sim_read_ram(app->sim,0xd,&status));
  unsigned r00=(unsigned)(status>>12)&0x3ff;
  assert(r00>=0xc0&&sim_write_ram(app->sim,r00,&value));
  assert(np_state_save(app,"peripheral-base.nst"));
  f=fopen("peripheral-base.nst","rb");
  FILE *legacy=fopen("legacy-peripherals.nst","wb");
  assert(f&&legacy);
  char line[8192];
  bool inserted=false;
  while(fgets(line,sizeof line,f)){
    assert(fputs(line,legacy)>=0);
    if(strstr(line,"<state ")){
      assert(fputs("  <module port=\"3\" path=\"HPIL.MOD\"><chip name=\"HP-IL controller\"><registers/></chip></module>\n",legacy)>=0);
      inserted=true;
    }
  }
  assert(!ferror(f)&&!fclose(f)&&!fclose(legacy)&&inserted);
  uint64_t original=file_hash("legacy-peripherals.nst");
  assert(sim_write_ram(app->sim,r00,&actual));
  capture_restore_notice=true;
  assert(settings_restore_state(w,"legacy-peripherals.nst"));
  capture_restore_notice=false;
  assert(strstr(restore_notice,"82143A Printer in port 1")&&
         strstr(restore_notice,"82160A HP-IL Module from port 3")&&
         strstr(restore_notice,"cannot be installed together"));
  assert(np_capabilities(app)&NP_CAP_PRINTER82143);
  assert(!plugin_module_get_by_port(app->sim,3));
  assert(sim_read_ram(app->sim,r00,&actual)&&actual==value);
  np_program_info program;
  assert(np_hp41_programs(app,&program,1)==1&&!strcmp(program.name,"NPTEST"));
  assert(file_hash("legacy-peripherals.nst")==original);
  puts("PASS Windows restore dialog, lowest port, register R00, NPTEST program and original file bytes");
}
static void expect_alternate_sevens(const char *normal,const char *skin,unsigned expected,bool cleanup) {
  char pattern[4096];assert(snprintf(pattern,sizeof pattern,"%s-before-restore-*.nst",normal)<sizeof pattern);
  WIN32_FIND_DATAA info;HANDLE search=FindFirstFileA(pattern,&info);assert(search!=INVALID_HANDLE_VALUE);unsigned count=0;
  do {char path[4096];snprintf(path,sizeof path,"%s",normal);settings_parent(path);size_t length=strlen(path);assert(snprintf(path+length,sizeof path-length,"\\%s",info.cFileName)<sizeof path-length);
    np_app *probe=np_open(skin);assert(probe);sim_stop(probe->sim);assert(np_state_restore(probe,path));assert(strchr(np_display_text(probe),'7'));np_close(probe);count++;
    if(cleanup)assert(DeleteFileA(path));
  }while(FindNextFileA(search,&info));FindClose(search);assert(count==expected);
}
static DWORD WINAPI watchdog(void *event) {
  if(WaitForSingleObject((HANDLE)event,45000)==WAIT_TIMEOUT) {
    fputs("FAIL internal 45-second bound\n",stderr);fflush(stderr);
    TerminateProcess(GetCurrentProcess(),124);
  }
  return 0;
}
static void tap(np_app *a,int keycode) {np_key(a,keycode,true);sim_advance(a->sim,1000);np_key(a,keycode,false);sim_advance(a->sim,20000);}
/* Whether a child of the dialog shows this text (the paper style's label). */
static BOOL CALLBACK child_shows(HWND child,LPARAM want) {char text[64];GetWindowTextA(child,text,sizeof text);return strcmp(text,(const char *)want)?TRUE:FALSE;}
static bool child_text(HWND parent,const char *text) {return !EnumChildWindows(parent,child_shows,(LPARAM)text);}
/* The HP-97 prints on demand (its printer switch in MAN, as tests/paper_text.c
   and the web tests set it): "2 ENTER 3 +" is silent, then PRINTx, a face key
   code given to the simulator, prints "5.00  ***". */
static void print97(np_app *a) {
  sim_advance(a->sim,100000);np_paper_clear(a);sim_set_switch(a->sim,1,0);
  const int keys[]={'0','2',13,'3','+'};
  for(int i=0;i<5;i++){np_key(a,keys[i],true);sim_advance(a->sim,1000);np_key(a,keys[i],false);sim_advance(a->sim,100000);}
  assert(a->paper_lines==0);
  sim_key(a->sim,-14,true);sim_advance(a->sim,1000);sim_key(a->sim,-14,false);sim_advance(a->sim,700000);
  assert(a->paper_lines==1);
}
/* One 82143A line, a byte at a time, then its end of line (tests/paper_text.c). */
static void print82143a(np_app *a,const char *text) {
  sim_advance(a->sim,200000);np_paper_clear(a);
  uint8_t bytes[64];size_t n=0;
  for(const char *p=text;*p;p++)bytes[n++]=(uint8_t)*p;
  bytes[n++]=0xe0;
  for(size_t i=0;i<n;i++) {
    nut_reg_t *r=get_chip_data(a->sim->first_chip);
    r->c[0]=bytes[i]&15;r->c[1]=bytes[i]>>4;
    r->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](a->sim,0x007);
  }
  assert(a->paper_lines==1);
}
#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif
/* The Printer Paper window's client pixels as it paints them: a malloc'd BGRA
   array W x H (alpha unused), painted now and read through PrintWindow;
   where PrintWindow leaves the buffer untouched (Wine), from the window itself. */
static uint32_t *paper_pixels(HWND window,int *W,int *H) {
  RECT c;assert(GetClientRect(window,&c));*W=c.right;*H=c.bottom;assert(*W>0&&*H>0);
  BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=*W;bi.bmiHeader.biHeight=-*H;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  void *bits=NULL;HDC dc=CreateCompatibleDC(NULL);assert(dc);
  HBITMAP dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,NULL,0);assert(dib&&bits);
  HGDIOBJ old=SelectObject(dc,dib);
  memset(bits,0xee,(size_t)*W**H*4);
  RedrawWindow(window,NULL,NULL,RDW_ERASE|RDW_INVALIDATE|RDW_UPDATENOW);
  BOOL printed=PrintWindow(window,dc,PW_CLIENTONLY|PW_RENDERFULLCONTENT);GdiFlush();
  bool painted=false;const uint32_t *seen=bits;
  for(size_t i=0;i<(size_t)*W**H;i++)if(seen[i]!=0xeeeeeeeeu){painted=true;break;}
  if(!painted){HDC own=GetDC(window);printed=own&&BitBlt(dc,0,0,*W,*H,own,0,0,SRCCOPY);if(own)ReleaseDC(window,own);GdiFlush();painted=printed!=FALSE;}
  uint32_t *copy=painted?malloc((size_t)*W**H*sizeof *copy):NULL;
  if(copy)memcpy(copy,bits,(size_t)*W**H*4);
  SelectObject(dc,old);DeleteObject(dib);DeleteDC(dc);return copy;
}
/* Ink pixels (every channel under 128), white pixels, and the pixels two captures differ in. */
static bool dark(uint32_t p) {return (p&0xff)<128&&(p&0xff00)<0x8000&&(p&0xff0000)<0x800000;}
static int dark_pixels(const uint32_t *p,int W,int H) {int n=0;for(size_t i=0;i<(size_t)W*H;i++)n+=dark(p[i]);return n;}
static int white_pixels(const uint32_t *p,int W,int H) {int n=0;for(size_t i=0;i<(size_t)W*H;i++)n+=(p[i]&0xffffff)==0xffffff;return n;}
static int differ_pixels(const uint32_t *a,const uint32_t *b,int W,int H) {int n=0;for(size_t i=0;i<(size_t)W*H;i++)n+=(a[i]&0xffffff)!=(b[i]&0xffffff);return n;}
/* The ink pixels the ROM dots of the whole tape paint in the window, where one
   dot is a 2 x 2 block: four per ink dot of the stored columns. */
static int tape_ink(const np_app *a) {
  int dots=0;
  for(unsigned l=0;l<a->paper_lines;l++)for(int x=0;x<NP_PAPER_WIDTH;x++)for(int y=0;y<8;y++)dots+=(a->paper[(size_t)l*NP_PAPER_WIDTH+x]>>y)&1;
  return dots*4;
}
/* Every label, check box and button of a window with fixed places shows its whole text, and no control
   reaches outside the window: at any scale of the screen. */
typedef struct { HWND frame; int checked; } fits_state;
static BOOL CALLBACK fits_child(HWND child,LPARAM lp) {
  fits_state *s=(fits_state *)lp;char cls[32]="",text[512]="";RECT r,client,need;
  if(GetParent(child)!=s->frame)return TRUE;
  GetClassNameA(child,cls,sizeof cls);GetWindowTextA(child,text,sizeof text);
  assert(GetWindowRect(child,&r)&&GetClientRect(s->frame,&client));MapWindowPoints(NULL,s->frame,(POINT *)&r,2);
  if(r.left<0||r.top<0||r.right>client.right||r.bottom>client.bottom){printf("FAIL control '%s' reaches outside its window\n",text);fflush(stdout);assert(0);}
  bool label=!lstrcmpiA(cls,"Static"),button=!lstrcmpiA(cls,"Button");
  LONG style=GetWindowLongA(child,GWL_STYLE);
  if(!text[0]||!(label||button)||(label&&(style&(SS_ENDELLIPSIS|SS_PATHELLIPSIS))))return TRUE;
  HDC dc=GetDC(child);HFONT font=(HFONT)SendMessageA(child,WM_GETFONT,0,0);HGDIOBJ old=SelectObject(dc,font?font:ui_font);
  need=(RECT){0,0,r.right-r.left,0};
  DrawTextA(dc,text,-1,&need,DT_CALCRECT|(label?DT_WORDBREAK:DT_SINGLELINE));
  if(button)need.right+=MulDiv(20,GetDeviceCaps(dc,LOGPIXELSX),96);   /* the box of a check box, the ends of a group's line */
  SelectObject(dc,old);ReleaseDC(child,dc);
  if(need.right>r.right-r.left||need.bottom>r.bottom-r.top){printf("FAIL '%s' needs %ld x %ld, its control is %ld x %ld\n",text,need.right,need.bottom,r.right-r.left,r.bottom-r.top);fflush(stdout);assert(0);}
  s->checked++;return TRUE;
}
static int fits(HWND frame) {
  fits_state s={frame,0};assert(IsWindow(frame));
  EnumChildWindows(frame,font_child,0);   /* the font the window gets when it comes to the front */
  EnumChildWindows(frame,fits_child,(LPARAM)&s);return s.checked;
}
int main(int argc,char **argv) {
  /* 35.kml [97.kml 41cv.kml 82143a.mod]: the two printer models are optional. */
  assert(argc==2||argc==5||argc==6);HANDLE done=CreateEventA(NULL,TRUE,FALSE,NULL);assert(done);HANDLE guard=CreateThread(NULL,0,watchdog,done,0,NULL);assert(guard);SetProcessDPIAware();HINSTANCE instance=GetModuleHandle(NULL);
  char temp[MAX_PATH],folder[MAX_PATH];assert(GetTempPathA(sizeof temp,temp));assert(GetTempFileNameA(temp,"nps",0,folder));assert(DeleteFileA(folder));assert(CreateDirectoryA(folder,NULL));
  assert(SetEnvironmentVariableA("APPDATA",folder));assert(SetEnvironmentVariableA("LOCALAPPDATA",folder));
  window_settings=np_ws_defaults();ui_font=(HFONT)GetStockObject(DEFAULT_GUI_FONT);
  WNDCLASSA wc={0};wc.lpfnWndProc=wndproc;wc.hInstance=instance;wc.lpszClassName="NonpareilSettingsTestMain";wc.hCursor=LoadCursor(NULL,IDC_ARROW);assert(RegisterClassA(&wc));
  WNDCLASSA sc=wc;sc.lpfnWndProc=settings_proc;sc.lpszClassName="NonpareilSettings";assert(RegisterClassA(&sc));
  main_menu=CreateMenu();const char *names[]={"File","Edit","View","Tools","Help"};
  for(int i=0;i<5;i++){HMENU submenu=CreatePopupMenu();AppendMenuA(submenu,MF_STRING,SETTINGS,"Settings...");AppendMenuA(main_menu,MF_POPUP,(UINT_PTR)submenu,names[i]);}
  HWND w=CreateWindowA(wc.lpszClassName,"Settings acceptance",WS_OVERLAPPEDWINDOW,20,20,650,650,NULL,main_menu,instance,NULL);assert(w);KillTimer(w,1);
  {
    /* Before a calculator is open, so that the check runs first at any scale of the screen: the text of the
       windows with fixed places fits them, in the font the program uses (the system's, which grows with the scale). */
    HFONT stock=ui_font;NONCLIENTMETRICSA metrics={sizeof metrics};
    if(SystemParametersInfoA(SPI_GETNONCLIENTMETRICS,sizeof metrics,&metrics,0))ui_font=CreateFontIndirectA(&metrics.lfMessageFont);
    assert(ui_font);
    WNDCLASSA hc=wc;hc.lpfnWndProc=hpilproc;hc.lpszClassName="NonpareilHpil";assert(RegisterClassA(&hc));
    WNDCLASSA bc=wc;bc.lpfnWndProc=breakpointproc;bc.lpszClassName="NonpareilBreakpoints";assert(RegisterClassA(&bc));
    HDC screen=GetDC(NULL);int dpi=GetDeviceCaps(screen,LOGPIXELSX);ReleaseDC(NULL,screen);
    HWND hpil=tool_create(w,NP_UX_HPIL,"NonpareilHpil",NULL,160,160,480,300,0,NULL);int labels=fits(hpil);DestroyWindow(hpil);
    HWND points=tool_create(w,NP_UX_BREAKPOINTS,"NonpareilBreakpoints",NULL,160,160,480,415,0,NULL);labels+=fits(points);DestroyWindow(points);
    settings_show(w);labels+=fits(settings_window);SendMessage(settings_window,WM_COMMAND,IDCANCEL,0);assert(!settings_window&&IsWindowEnabled(w));
    assert(labels>=20);
    if(ui_font!=stock)DeleteObject(ui_font);
    ui_font=stock;
    printf("PASS at %d dpi the text of Virtual HP-IL, Breakpoints and Settings fits its controls (%d checked)\n",dpi,labels);fflush(stdout);
  }
  app=np_open(argv[1]);assert(app);snprintf(current_skin,sizeof current_skin,"%s",argv[1]);sim_advance(app->sim,100000);tap(app,'2');tap(app,13);tap(app,'3');tap(app,'+');sim_stop(app->sim);paused=true;assert(strchr(np_display_text(app),'5'));
  fit_scale(w,1);ShowWindow(w,SW_SHOW);UpdateWindow(w);sim_t *sim=app->sim;
  window_settings.flags=NP_WS_TOP;settings_apply_window(w);
  assert(!GetMenu(w)&&!(GetWindowLongPtr(w,GWL_STYLE)&WS_CAPTION));assert(GetWindowLongPtr(w,GWL_EXSTYLE)&WS_EX_TOPMOST);
  RECT content;content_rect(w,&content);
  for(unsigned i=0;i<KML_MAX_BUTTON;i++) {kml_button_t *b=app->kml->button[i];if(b&&!b->virtual&&b->size.width>0&&b->size.height>0){int x=content.left+(int)((int64_t)(b->offset.x+b->size.width/2)*(content.right-content.left)/app->width),y=content.top+(int)((int64_t)(b->offset.y+b->size.height/2)*(content.bottom-content.top)/app->height);assert(!settings_drag_point(w,x,y));}}
  window_settings=np_ws_defaults();settings_apply_window(w);assert(GetMenu(w)==main_menu);assert((GetWindowLongPtr(w,GWL_STYLE)&WS_CAPTION)==WS_CAPTION);assert(!(GetWindowLongPtr(w,GWL_EXSTYLE)&WS_EX_TOPMOST));assert(app->sim==sim&&!sim_running(sim));
  puts("PASS title/menu/topmost transitions and transformed key exclusion without replacing/resuming simulator");
  settings_show(w);assert(IsWindow(settings_window)&&!IsWindowEnabled(w));
  CheckDlgButton(settings_window,10,BST_CHECKED);CheckDlgButton(settings_window,13,BST_CHECKED);
  SendMessage(settings_window,WM_COMMAND,IDCANCEL,0);assert(IsWindowEnabled(w)&&window_settings.flags==(NP_WS_EXIT_SAVE|NP_WS_TITLE|NP_WS_MENU));
  settings_show(w);CheckDlgButton(settings_window,10,BST_CHECKED);SendMessage(settings_window,WM_COMMAND,IDOK,0);
  assert(!IsWindow(settings_window)&&IsWindowEnabled(w)&&(window_settings.flags&NP_WS_TOP));
  char settings_path[4096];assert(settings_file(settings_path,sizeof settings_path));np_window_settings restored=np_ws_defaults();assert(np_ws_read(settings_path,&restored)==1&&restored.flags==window_settings.flags);
  puts("PASS Settings Cancel leaves live state unchanged; OK persists whole record");
  /* "Clock from the computer" is one setting for the HP-41 and the HP-75. Before it is stored, the
     two earlier values decide (absent meant on): off if either was "0". */
  {
    const char *keys[3]={"Software\\NonpareilPlus","Software\\NonpareilPlus\\HP41",HP75_SETTINGS_KEY};
    static const char *old[3]={NULL,"0","1"};
    /* The registry this block reads and writes is a scratch key of its own. */
    char scratch[64];snprintf(scratch,sizeof scratch,"NonpareilPlusSettingsTest-%lu",GetCurrentProcessId());
    HKEY own;assert(RegOpenKeyExA(HKEY_CURRENT_USER,"Software",0,KEY_ALL_ACCESS,&own)==ERROR_SUCCESS);
    HKEY root;private_registry=true;
    assert(RegCreateKeyExA(own,scratch,0,NULL,0,KEY_ALL_ACCESS,NULL,&root,NULL)==ERROR_SUCCESS);
    assert(RegOverridePredefKey(HKEY_CURRENT_USER,root)==ERROR_SUCCESS);
    for(int hp41=0;hp41<3;hp41++)for(int hp75=0;hp75<3;hp75++) {
      const char *values[3]={NULL,old[hp41],old[hp75]};
      for(int k=0;k<3;k++) {
        RegDeleteKeyValueA(HKEY_CURRENT_USER,keys[k],"HostClock");
        if(values[k])assert(RegSetKeyValueA(HKEY_CURRENT_USER,keys[k],"HostClock",REG_SZ,values[k],2)==ERROR_SUCCESS);
      }
      bool expect=hp41!=1&&hp75!=1;char flag=0;
      host_clock_set(!expect);host_clock_load();
      assert(np_hp41_host_clock()==expect&&np_hp75_host_clock()==expect);
      assert(registry_flag(keys[0],&flag)&&flag==(expect?'1':'0'));
    }
    /* The last case stored "1": an earlier value turned off afterwards changes nothing. */
    assert(RegSetKeyValueA(HKEY_CURRENT_USER,keys[1],"HostClock",REG_SZ,"0",2)==ERROR_SUCCESS);
    host_clock_load();assert(np_hp41_host_clock()&&np_hp75_host_clock());
    for(int on=0;on<2;on++) {
      settings_show(w);assert(IsDlgButtonChecked(settings_window,45)==(on?BST_UNCHECKED:BST_CHECKED));
      CheckDlgButton(settings_window,45,on?BST_CHECKED:BST_UNCHECKED);
      SendMessage(settings_window,WM_COMMAND,IDCANCEL,0);
      assert(np_hp41_host_clock()==!on&&np_hp75_host_clock()==!on);
      settings_show(w);CheckDlgButton(settings_window,45,on?BST_CHECKED:BST_UNCHECKED);
      SendMessage(settings_window,WM_COMMAND,IDOK,0);
      assert(np_hp41_host_clock()==on&&np_hp75_host_clock()==on);
      host_clock_set(!on);host_clock_load();   /* as at the next start */
      assert(np_hp41_host_clock()==on&&np_hp75_host_clock()==on);
    }
    assert(RegOverridePredefKey(HKEY_CURRENT_USER,NULL)==ERROR_SUCCESS);private_registry=false;
    RegCloseKey(root);assert(RegDeleteTreeA(own,scratch)==ERROR_SUCCESS);RegCloseKey(own);
  }
  puts("PASS Clock from the computer: one setting for HP-41 and HP-75, earlier values carried over");
  /* A calculator the HP printer font never prints on
     is offered no paper style. The HP-35 has no printer: the dialog has no
     Printer paper row, Keyboard sits in its place, and OK keeps the stored
     choice, Dot matrix or the font. */
  assert(!(np_capabilities(app)&NP_CAP_PAPER_TEXT));
  {
    np_window_settings live=window_settings;
    for(int i=0;i<2;i++) {
      if(i)window_settings.flags&=~NP_WS_PAPER_DOTS;else window_settings.flags|=NP_WS_PAPER_DOTS;
      settings_show(w);assert(IsWindow(settings_window)&&!IsWindowEnabled(w));
      assert(!GetDlgItem(settings_window,41)&&!child_text(settings_window,"Printer paper:"));
      RECT kbd;assert(GetWindowRect(GetDlgItem(settings_window,43),&kbd));MapWindowPoints(NULL,settings_window,(POINT*)&kbd,2);
      assert(kbd.left==160&&kbd.top==425);
      SendMessage(settings_window,WM_COMMAND,IDOK,0);assert(!IsWindow(settings_window)&&IsWindowEnabled(w));
      assert(np_ws_paper_font(window_settings.flags)==(i!=0));
      char path[4096];np_window_settings stored=np_ws_defaults();
      assert(settings_file(path,sizeof path)&&np_ws_read(path,&stored)==1&&np_ws_paper_font(stored.flags)==(i!=0));
    }
    window_settings=live;
  }
  puts("PASS Settings without a font printer (HP-35): no Printer paper row, Keyboard in its place, OK keeps the stored choice");
  if(argc>=5) {
    /* A printer that prints in the font (the HP-97): the row is back, both
       choices are stored, and with the font on its paper is drawn in the font:
       in the embedded paper (paint_paper_text) and in the Printer Paper window
       (Tools > Printer Paper), as the user sees it. */
    np_app *hp35=app,*hp97=np_open(argv[2]);assert(hp97);app=hp97;
    assert(np_capabilities(app)&NP_CAP_PAPER_TEXT);
    settings_show(w);assert(IsWindow(settings_window)&&child_text(settings_window,"Printer paper:")&&GetDlgItem(settings_window,41));
    SendMessage(settings_window,WM_COMMAND,IDCANCEL,0);assert(IsWindowEnabled(w));
    for(int i=0;i<2;i++) {
      settings_show(w);assert(SendDlgItemMessage(settings_window,41,CB_SETCURSEL,i,0)==i);
      SendMessage(settings_window,WM_COMMAND,IDOK,0);
      assert(!IsWindow(settings_window)&&IsWindowEnabled(w)&&np_ws_paper_font(window_settings.flags)==(i==1));
    }
    WNDCLASSA pwc=wc;pwc.lpfnWndProc=paperproc;pwc.lpszClassName="NonpareilPaper";assert(RegisterClassA(&pwc));
    paper_window=tool_create(w,NP_UX_PAPER,"NonpareilPaper",NULL,40,40,380,200,WS_VSCROLL,NULL);assert(paper_window);
    KillTimer(paper_window,1);ShowWindow(paper_window,SW_SHOW);
    /* The paper's pitch is the client width over NP_PAPER_WIDTH (fractional when it does not divide), and a ROM dot
       is counted as 2x2 pixels below, so the client is made exactly two pixels per dot whatever this system's frame
       and scroll bar metrics (Windows themes and Wine differ) leave of a 380-pixel window. */
    {RECT client,outer;GetClientRect(paper_window,&client);GetWindowRect(paper_window,&outer);
     assert(SetWindowPos(paper_window,NULL,0,0,outer.right-outer.left+2*NP_PAPER_WIDTH-client.right,outer.bottom-outer.top,SWP_NOMOVE|SWP_NOZORDER));
     GetClientRect(paper_window,&client);assert(client.right==2*NP_PAPER_WIDTH);}
    HDC dc=CreateCompatibleDC(NULL);assert(dc&&printer_font_available());
    print97(hp97);
    int W,H,w2,h2,rom=tape_ink(hp97);
    paper_scroll=0;window_settings.flags&=~NP_WS_PAPER_DOTS;
    uint32_t *font=paper_pixels(paper_window,&W,&H);assert(font);
    paper_scroll=0;window_settings.flags|=NP_WS_PAPER_DOTS;
    uint32_t *dots=paper_pixels(paper_window,&w2,&h2);assert(dots&&W==w2&&H==h2);
    assert(rom>0&&dark_pixels(dots,W,H)==rom&&white_pixels(dots,W,H)==W*H-rom&&dark_pixels(font,W,H)!=rom&&differ_pixels(font,dots,W,H)>rom/4);
    /* The embedded paper path draws the font when the open printer's style
       says so (np_paper_font_draw decides inside it now). */
    window_settings.flags&=~NP_WS_PAPER_DOTS;
    int rows=np_paper_visible_dot_rows(hp97),pw=222,full=(int)lround((double)rows*pw/NP_PAPER_WIDTH);
    assert(rows>0&&full>0&&paint_paper_text(dc,0,0,pw,full,rows));
    free(font);free(dots);
    puts("PASS HP-97: Printer paper row, both choices stored; with the font on, the Printer Paper window and the embedded paper are drawn in the font");
    /* On the
       82143A the HP printer font is an option on the HP-41, off by default.
       With the built-in printers' style on and nothing stored for the HP-41,
       the Printer Paper window shows the ROM dots, pixel for pixel what the
       dot matrix setting draws; Settings offers the row with Dot matrix
       selected; choosing the font there stores only the HP-41's own choice
       (the HP-97's style is kept), and the window follows without a new
       line. */
    np_close(app);app=NULL;
    np_app *hp41=np_open(argv[3]);assert(hp41&&np_module_load(hp41,argv[4]));app=hp41;
    window_settings.flags&=~NP_WS_PAPER_DOTS;window_settings.flags&=~NP_WS_PAPER_FONT_41;
    assert((np_capabilities(app)&NP_CAP_PRINTER)&&(np_capabilities(app)&NP_CAP_PAPER_TEXT)&&np_ws_paper_font(window_settings.flags)&&!np_ws_paper_font_41(window_settings.flags));
    /* Drive the production window procedure with a process-local modifier
       state and explicit key events. This does not send global input. */
    use_test_control=true;
    selected_speed=2.0;np_set_speed(app,selected_speed);
    LPARAM tab=0x0f<<16;
    test_control_state=(SHORT)0x8000;
    SendMessage(w,WM_KEYDOWN,VK_TAB,tab);
    assert(app->speed_ratio==2.0&&app->held_input_count==0);
    SendMessage(w,WM_KEYUP,VK_TAB,tab);
    assert(app->speed_ratio==2.0&&app->held_input_count==0);
    SendMessage(w,WM_KEYDOWN,VK_TAB,tab);
    test_control_state=0;
    SendMessage(w,WM_KEYUP,VK_CONTROL,0);
    assert(app->speed_ratio==2.0&&app->held_input_count==0);
    SendMessage(w,WM_KEYDOWN,VK_TAB,tab|(1L<<30));
    assert(app->held_input_count==0);
    SendMessage(w,WM_KEYUP,VK_TAB,tab);
    SendMessage(w,WM_KEYDOWN,VK_TAB,tab);
    assert(app->held_input_count==1&&app->speed_ratio==2.0);
    SendMessage(w,WM_KEYUP,VK_TAB,tab);
    assert(app->held_input_count==0);
    SendMessage(w,WM_KEYDOWN,VK_F12,1);
    assert(app->speed_ratio==16.0&&app->held_input_count==0);
    SendMessage(w,WM_KEYUP,VK_F12,1);
    assert(app->speed_ratio==2.0);
    SendMessage(w,WM_KEYDOWN,VK_F12,1);
    assert(app->speed_ratio==16.0);
    SendMessage(w,WM_KILLFOCUS,0,0);
    assert(app->speed_ratio==2.0&&app->held_input_count==0);
    use_test_control=false;selected_speed=1.0;np_set_speed(app,selected_speed);
    puts("PASS F12 holds 16x until its release or focus loss; Ctrl+Tab changes nothing; Tab still issues calculator shift");
    print82143a(hp41,"12.0000 +");
    rom=tape_ink(hp41);
    /* The default: the built-in printers' style is the font, yet the HP-41
       prints the ROM dots. */
    paper_scroll=0;
    dots=paper_pixels(paper_window,&W,&H);assert(dots);
    assert(rom>0&&dark_pixels(dots,W,H)==rom&&white_pixels(dots,W,H)==W*H-rom);
    /* Settings offers the row with Dot matrix selected; the font is stored
       as the HP-41's own choice, beside the built-in printers' style. */
    settings_show(w);assert(IsWindow(settings_window)&&!IsWindowEnabled(w)&&GetDlgItem(settings_window,41)&&child_text(settings_window,"Printer paper:"));
    assert(SendDlgItemMessage(settings_window,41,CB_GETCURSEL,0,0)==0);
    assert(SendDlgItemMessage(settings_window,41,CB_SETCURSEL,1,0)==1);
    SendMessage(settings_window,WM_COMMAND,IDOK,0);
    assert(!IsWindow(settings_window)&&IsWindowEnabled(w)&&np_ws_paper_font_41(window_settings.flags)&&np_ws_paper_font(window_settings.flags));
    np_window_settings stored=np_ws_defaults();char path[4096];
    assert(settings_file(path,sizeof path)&&np_ws_read(path,&stored)==1&&np_ws_paper_font_41(stored.flags)&&np_ws_paper_font(stored.flags));
    paper_scroll=0;font=paper_pixels(paper_window,&w2,&h2);assert(font&&w2==W&&h2==H);
    assert(dark_pixels(font,W,H)!=rom&&differ_pixels(font,dots,W,H)>rom/4);
    free(font);
    /* Its tape decodes for the font, and the embedded-paper path draws it
       only from the HP-41's choice. */
    assert(np_paper_visible_dot_rows(hp41)==0&&np_paper_text_kind_of(app)==NP_PAPER_TEXT_HELIOS&&np_paper_font_optional(app));
    assert(paint_paper_text(dc,0,0,pw,120,60));
    /* Dot matrix again from the dialog: only the HP-41's bit is cleared. */
    settings_show(w);assert(SendDlgItemMessage(settings_window,41,CB_SETCURSEL,0,0)==0);
    SendMessage(settings_window,WM_COMMAND,IDOK,0);
    assert(!IsWindow(settings_window)&&IsWindowEnabled(w)&&!np_ws_paper_font_41(window_settings.flags)&&np_ws_paper_font(window_settings.flags));
    assert(!paint_paper_text(dc,0,0,pw,120,60));
    free(dots);
    DeleteDC(dc);DestroyWindow(paper_window);
    if(argc==6) {
      assert(GetFileAttributesA(argv[5])!=INVALID_FILE_ATTRIBUTES);
      restore_peripheral_session(w);
    }
    np_close(app);app=hp35;
    puts("PASS HP-41 with the thermal 82143A: the HP printer font is an option, off by default (the ROM dots while the built-in printers' style is the font); Settings offers the row, stores the HP-41's own choice, and the Printer Paper window follows it");
  }
  char state[4096];assert(autosave_path(state,sizeof state));assert(strstr(state,"Autosave")&&strstr(state,app->kml->model));
  uint64_t cycles=sim_get_cycle_count(sim);assert(autosave_save(w,true));assert(GetFileAttributesA(state)!=INVALID_FILE_ATTRIBUTES);assert(sim_get_cycle_count(sim)==cycles&&!sim_running(sim)&&strchr(np_display_text(app),'5'));
  puts("PASS unique session/model atomic recovery snapshot preserves paused display/cycles");
  uint64_t saved_five=file_hash(state);window_settings.flags|=NP_WS_AUTOSAVE;
  sim_start(app->sim);paused=false;tap(app,'7');sim_stop(app->sim);paused=true;assert(strchr(np_display_text(app),'7'));
  assert(settings_restore_state(w,state));assert(strchr(np_display_text(app),'5'));assert(file_hash(state)==saved_five);expect_alternate_sevens(state,argv[1],1,false);
  puts("PASS same-path restore reads old5, saves outgoing7 separately, original recovery bytes unchanged");
  char alias[4096];assert(snprintf(alias,sizeof alias,"%s.alias.nst",state)<sizeof alias);assert(CreateHardLinkA(alias,state,NULL));
  sim_start(app->sim);paused=false;tap(app,'7');sim_stop(app->sim);paused=true;assert(strchr(np_display_text(app),'7'));
  assert(settings_restore_state(w,alias));assert(strchr(np_display_text(app),'5'));assert(file_hash(state)==saved_five&&file_hash(alias)==saved_five);expect_alternate_sevens(state,argv[1],2,true);assert(DeleteFileA(alias));
  puts("PASS hardlink alias restore reads old5, saves outgoing7 separately, both selected identities unchanged");
  char blocked[4096];snprintf(blocked,sizeof blocked,"%s\\blocked-parent",folder);HANDLE block=CreateFileA(blocked,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);assert(block!=INVALID_HANDLE_VALUE);CloseHandle(block);
  assert(SetEnvironmentVariableA("LOCALAPPDATA",blocked));sim_start(app->sim);paused=false;
  last_tick=GetTickCount64();autosave_last=last_tick-60001;autosave_error_shown=false;inject_timer_error=true;cycles=sim_get_cycle_count(app->sim);
  SendMessage(w,WM_TIMER,1,0);
  assert(!inject_timer_error&&nested_timer_calls==1&&!main_timer_active&&autosave_error_shown&&sim_running(app->sim));
  assert(sim_get_cycle_count(app->sim)-cycles<10000);printf("PASS nested timer blocked inside autosave error UI; outer elapsed bounded, cycles delta=%llu\n",(unsigned long long)(sim_get_cycle_count(app->sim)-cycles));
  sim_stop(app->sim);paused=true;assert(SetEnvironmentVariableA("LOCALAPPDATA",folder));assert(DeleteFileA(blocked));window_settings.flags&=~NP_WS_AUTOSAVE;

  /* The end of the Windows session (sign out, shut down) closes no window: what Auto Save On Exit keeps is
     written at WM_ENDSESSION, only when the session does end, and only with that setting. */
  DeleteFileA(state);assert(GetFileAttributesA(state)==INVALID_FILE_ATTRIBUTES);window_settings.flags|=NP_WS_EXIT_SAVE;
  assert(SendMessage(w,WM_QUERYENDSESSION,0,0));
  SendMessage(w,WM_ENDSESSION,FALSE,0);assert(GetFileAttributesA(state)==INVALID_FILE_ATTRIBUTES);
  SendMessage(w,WM_ENDSESSION,TRUE,0);assert(GetFileAttributesA(state)!=INVALID_FILE_ATTRIBUTES);
  assert(DeleteFileA(state));window_settings.flags&=~NP_WS_EXIT_SAVE;
  SendMessage(w,WM_ENDSESSION,TRUE,0);assert(GetFileAttributesA(state)==INVALID_FILE_ATTRIBUTES);
  puts("PASS the end of the session saves the state with Auto Save On Exit, and only then");

  sim=app->sim; /* Successful state restore may replace the simulator. */
  char invalid[]="bad.kml\0extra";COPYDATASTRUCT bad={0x4e504f50u,sizeof invalid,invalid};assert(!SendMessage(w,WM_COPYDATA,0,(LPARAM)&bad));assert(app->sim==sim);
  puts("PASS malformed forwarded-document rejection preserves active model");
  window_settings=np_ws_defaults();settings_apply_window(w);sizing_programmatically=true;DestroyWindow(w);DeleteFileA(state);DeleteFileA(settings_path);
  char sub[4096];snprintf(sub,sizeof sub,"%s\\NonpareilPlus\\Autosave",folder);RemoveDirectoryA(sub);snprintf(sub,sizeof sub,"%s\\NonpareilPlus",folder);RemoveDirectoryA(sub);RemoveDirectoryA(folder);
  puts("ALL WINDOWS SETTINGS CHECKS PASS (registry writes disabled)");SetEvent(done);assert(WaitForSingleObject(guard,5000)==WAIT_OBJECT_0);CloseHandle(guard);CloseHandle(done);return 0;
}
