/* SPDX-License-Identifier: GPL-2.0-or-later
 * Private noninteractive station only. No foreground UI acceptance claim.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "win32_paste.h"
#define RegCreateKeyExA(...) ERROR_ACCESS_DENIED
#define RegSetValueExA(...) ERROR_ACCESS_DENIED
static np_app *app;
static bool paused;
static HWINSTA private_station;
static HDESK private_desktop;
static char station_name[96],desktop_name[96];
static unsigned notices;
static bool object_name(HANDLE object,const char *expected) {
 char name[256];DWORD needed=0;
 return GetUserObjectInformationA(object,UOI_NAME,name,sizeof name,&needed)&&!strcmp(name,expected);
}
static bool isolated(void) {
 return private_station&&private_desktop&&GetProcessWindowStation()==private_station&&
  GetThreadDesktop(GetCurrentThreadId())==private_desktop&&object_name(private_station,station_name)&&
  object_name(private_desktop,desktop_name)&&strcmp(station_name,"WinSta0");
}
static BOOL safe_open(HWND w) {if(!isolated())return FALSE;return OpenClipboard(w);}
#define OpenClipboard safe_open
static int test_notice(HWND w,const char *text,const char *caption,UINT flags) {
 (void)w;(void)flags;notices++;printf("NOTICE %s: %s\n",caption,text);return IDOK;
}
#define MessageBoxA test_notice
static bool clipboard_open_and_empty(HWND w) {
 if(!OpenClipboard(w))return false;
 if(!EmptyClipboard()){CloseClipboard();return false;}return true;
}
#include "win32_clipboard.h"
static DWORD WINAPI watchdog(void *event) {
 if(WaitForSingleObject(event,45000)==WAIT_TIMEOUT){fputs("FAIL 45s bound\n",stderr);fflush(stderr);TerminateProcess(GetCurrentProcess(),124);}return 0;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s (Win32 %lu)\n",__LINE__,#x,GetLastError());goto cleanup;}}while(0)
static bool publish(HWND w,const wchar_t *text,size_t count) {
 if(!isolated())return false;
 HGLOBAL h=GlobalAlloc(GMEM_MOVEABLE,count*sizeof *text);if(!h)return false;
 void *p=GlobalLock(h);if(!p){GlobalFree(h);return false;}memcpy(p,text,count*sizeof *text);GlobalUnlock(h);
 if(!clipboard_open_and_empty(w)){GlobalFree(h);return false;}
 bool ok=SetClipboardData(CF_UNICODETEXT,h)!=NULL;CloseClipboard();if(!ok)GlobalFree(h);return ok;
}
int main(int argc,char **argv) {
 int result=1;HWND w=NULL;HANDLE done=NULL,guard=NULL;
 HWINSTA original_station=GetProcessWindowStation();HDESK original_desktop=GetThreadDesktop(GetCurrentThreadId());
 bool station_switched=false,desktop_switched=false;
 CHECK(argc==2);setbuf(stdout,NULL);
 done=CreateEventA(NULL,TRUE,FALSE,NULL);CHECK(done);guard=CreateThread(NULL,0,watchdog,done,0,NULL);CHECK(guard);
 snprintf(station_name,sizeof station_name,"np-clipboard-%lu-%llu",GetCurrentProcessId(),(unsigned long long)GetTickCount64());
 snprintf(desktop_name,sizeof desktop_name,"np-desktop-%lu",GetCurrentProcessId());
 private_station=CreateWindowStationA(station_name,0,WINSTA_ALL_ACCESS,NULL);CHECK(private_station);CHECK(GetLastError()!=ERROR_ALREADY_EXISTS);
 CHECK(object_name(private_station,station_name));CHECK(SetProcessWindowStation(private_station));station_switched=true;
 private_desktop=CreateDesktopA(desktop_name,NULL,NULL,0,DESKTOP_CREATEWINDOW|DESKTOP_READOBJECTS|DESKTOP_WRITEOBJECTS,NULL);CHECK(private_desktop);
 CHECK(SetThreadDesktop(private_desktop));desktop_switched=true;CHECK(isolated());
 printf("ISOLATED station=%s handle=%p desktop=%s handle=%p original_station=%p original_desktop=%p\n",station_name,private_station,desktop_name,private_desktop,original_station,original_desktop);
 /* First HWND and first clipboard call occur only after successful verification.
    No SwitchDesktop, production endpoint, registry, or user input APIs. */
 w=CreateWindowA("STATIC","Private clipboard evidence",WS_POPUP,0,0,10,10,NULL,NULL,GetModuleHandle(NULL),NULL);CHECK(w);
 app=np_open(argv[1]);CHECK(app);sim_advance(app->sim,100000);
 CHECK(publish(w,L"2\n3",4));clipboard_paste(w);CHECK(paste_replay.active);
 /* Deliberately test queue separately: private station cannot promise the
    production foreground guard. Never override GetForegroundWindow. */
 uint64_t now=GetTickCount64();
 for(unsigned i=0;i<10000&&paste_replay.active;i++){now+=16;np_tick(app,.016);CHECK(np_wp_tick(&paste_replay,app,paste_generation,now)!=NP_WP_CANCELLED);}
 CHECK(!paste_replay.active);np_key(app,'+',true);sim_advance(app->sim,4000);np_key(app,'+',false);sim_advance(app->sim,20000);
 CHECK(clipboard_copy_value(w));char text[NP_PASTE_MAX_TEXT+1],error[256];CHECK(clipboard_read_text(w,text,error,sizeof error));CHECK(strtod(text,NULL)==5);
 puts("PASS private Unicode clipboard read/write + separately driven production queue: 2 ENTER 3 + = 5");
 CHECK(publish(w,L"12\ninvalid",11));uint64_t cycles=sim_get_cycle_count(app->sim);clipboard_paste(w);CHECK(!paste_replay.active&&sim_get_cycle_count(app->sim)==cycles);
 wchar_t invalid[]={0xd800,0};CHECK(publish(w,invalid,2));CHECK(!clipboard_read_text(w,text,error,sizeof error));
 wchar_t huge[4098];for(size_t i=0;i<4098;i++)huge[i]=0x20ac;huge[4097]=0;CHECK(publish(w,huge,4098));CHECK(!clipboard_read_text(w,text,error,sizeof error));
 for(size_t i=0;i<4098;i++)huge[i]=L'1';CHECK(publish(w,huge,4098));CHECK(!clipboard_read_text(w,text,error,sizeof error));
 CHECK(publish(w,L"3",2));sim_stop(app->sim);paused=true;clipboard_paste(w);CHECK(!paste_replay.active&&!sim_running(app->sim)&&sim_get_cycle_count(app->sim)==cycles);
 puts("PASS invalid second line, invalid UTF16, oversized UTF8, missing bounded terminator, paused refusal");
 CHECK(notices>=2);result=0;
cleanup:
 if(app){np_wp_cancel(&paste_replay,app,"cleanup");np_close(app);app=NULL;}
 if(w){if(!DestroyWindow(w))result=1;w=NULL;}
 if(desktop_switched){if(!SetThreadDesktop(original_desktop))result=1;}
 if(station_switched){if(!SetProcessWindowStation(original_station))result=1;}
 if(GetThreadDesktop(GetCurrentThreadId())!=original_desktop||GetProcessWindowStation()!=original_station)result=1;
 if(private_desktop&&!CloseDesktop(private_desktop))result=1;
 if(private_station&&!CloseWindowStation(private_station))result=1;
 printf("RESTORE original station/thread desktop; private HWND/station/desktop closed: exit=%d\n",result);
 if(done)SetEvent(done);if(guard){WaitForSingleObject(guard,1000);CloseHandle(guard);}if(done)CloseHandle(done);return result;
}
