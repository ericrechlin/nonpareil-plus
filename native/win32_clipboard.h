/* SPDX-License-Identifier: GPL-2.0-or-later
 * Included by win32.c after its existing clipboard allocation helper.
 */
#include <wchar.h>
#include "win32_model_title.h"
static np_win_paste paste_replay;
static uint64_t paste_generation=1;
static char paste_notice[384];
#define NP_PASTE_NOTICE (WM_APP+72)
static bool clipboard_busy(void) {return paste_replay.active;}
static void clipboard_cancel(HWND w,bool announce) {
  bool active=paste_replay.active;
  np_wp_cancel(&paste_replay,app,"Input or calculator context changed.");
  if(++paste_generation==0)++paste_generation;
  if(active&&app)np_set_model_caption(w, app);
  if(active&&announce) {
    snprintf(paste_notice,sizeof paste_notice,"Paste cancelled. Any input already entered remains on the calculator.");
    PostMessage(w,NP_PASTE_NOTICE,0,0);
  }
}
/* np_cc_writer publishing UTF-8 as CF_UNICODETEXT (ctx is the owner HWND). */
static bool clipboard_unicode_writer(void *ctx,const char *text,size_t bytes) {
  (void)bytes;HWND w=(HWND)ctx;
  wchar_t wide[NP_VALUE_CAPACITY];int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,-1,wide,NP_VALUE_CAPACITY);
  HGLOBAL block=count?GlobalAlloc(GMEM_MOVEABLE,(size_t)count*sizeof *wide):NULL;
  bool ok=false;
  if(block) {
    void *out=GlobalLock(block);
    if(out) {
      memcpy(out,wide,(size_t)count*sizeof *wide);GlobalUnlock(block);
      if(clipboard_open_and_empty(w)){ok=SetClipboardData(CF_UNICODETEXT,block)!=NULL;CloseClipboard();}
    }
    if(!ok)GlobalFree(block);
  }
  return ok;
}
static bool clipboard_copy_value(HWND w) {
  char value[NP_VALUE_CAPACITY];np_value_kind kind=np_display_value(app,value,sizeof value);
  if(kind==NP_VALUE_ERROR||kind==NP_VALUE_EMPTY) {
    MessageBoxA(w,kind==NP_VALUE_EMPTY?"The display is empty.":"This display cannot be converted to a value. Copy Display as Text is still available.","Copy Display as Value",MB_OK|MB_ICONINFORMATION);return false;
  }
  bool ok=clipboard_unicode_writer(w,value,strlen(value)+1);
  if(!ok)MessageBoxA(w,"Could not publish the display value to the clipboard.","Copy Display as Value",MB_OK|MB_ICONERROR);
  return ok;
}

static bool clipboard_read_text(HWND w,char out[NP_PASTE_MAX_TEXT+1],char *error,size_t size) {
  out[0]=0;bool ok=false;
  if(!OpenClipboard(w)){snprintf(error,size,"The clipboard is busy.");return false;}
  HANDLE data=GetClipboardData(CF_UNICODETEXT);
  if(!data){snprintf(error,size,"The clipboard does not contain Unicode text.");CloseClipboard();return false;}
  SIZE_T bytes=GlobalSize(data);const wchar_t *text=GlobalLock(data);
  if(text) {
    size_t bound=bytes/sizeof *text;if(bound>NP_PASTE_MAX_TEXT+1)bound=NP_PASTE_MAX_TEXT+1;
    const wchar_t *end=wmemchr(text,L'\0',bound);
    if(end&&end>text) {
      int length=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,(int)(end-text),out,NP_PASTE_MAX_TEXT,NULL,NULL);
      if(length>0){out[length]=0;ok=true;}
    }
    GlobalUnlock(data);
  }
  CloseClipboard();
  if(!ok){out[0]=0;snprintf(error,size,"Clipboard text is empty, invalid Unicode, or exceeds 4096 UTF-8 bytes.");}
  return ok;
}
static void clipboard_paste(HWND w) {
  clipboard_cancel(w,false);
  if(!app||!sim_running(app->sim)||paused) {
    MessageBoxA(w,"Open and resume the calculator before pasting.","Paste as entry into X",MB_OK|MB_ICONINFORMATION);return;
  }
  char text[NP_PASTE_MAX_TEXT+1],error[256];
  uint64_t generation=paste_generation;sim_t *sim=app->sim;
  if(!clipboard_read_text(w,text,error,sizeof error)){MessageBoxA(w,error,"Paste as entry into X",MB_OK|MB_ICONERROR);return;}
  if(!app||app->sim!=sim||paste_generation!=generation){MessageBoxA(w,"The calculator changed while opening the clipboard. Paste again.","Paste as entry into X",MB_OK|MB_ICONINFORMATION);return;}
  if(!np_wp_begin(&paste_replay,app,text,paste_generation,GetTickCount64(),error,sizeof error)) {
    MessageBoxA(w,error,"Paste as entry into X",MB_OK|MB_ICONERROR);return;
  }
  SetWindowTextA(w,"Pasting into calculator - Escape or other input cancels");
}
static void clipboard_tick(HWND w,ULONGLONG now) {
  if(!paste_replay.active)return;
  if(!IsWindowEnabled(w)||GetForegroundWindow()!=w){clipboard_cancel(w,true);return;}
  int result=np_wp_tick(&paste_replay,app,paste_generation,now);
  if(result==NP_WP_COMPLETE)np_set_model_caption(w, app);
  if(result==NP_WP_CANCELLED) {
    if(app)np_set_model_caption(w, app);
    snprintf(paste_notice,sizeof paste_notice,"Paste stopped: %s Any input already entered remains on the calculator.",paste_replay.reason);
    PostMessage(w,NP_PASTE_NOTICE,0,0);
  }
}
static void clipboard_show_notice(HWND w) {
  if(!paste_notice[0])return;char message[sizeof paste_notice];memcpy(message,paste_notice,sizeof message);paste_notice[0]=0;
  MessageBoxA(w,message,"Paste as entry into X",MB_OK|MB_ICONINFORMATION);
}
