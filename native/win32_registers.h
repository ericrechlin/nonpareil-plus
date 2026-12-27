/* SPDX-License-Identifier: GPL-2.0-or-later
 * Include once in the owning Win32 UI translation unit. All simulator access
 * stays on that thread; neither opening nor editing changes Run/Pause. */
#ifndef NP_WIN32_REGISTERS_H
#define NP_WIN32_REGISTERS_H
#include <windows.h>
#include <windowsx.h>
#include "register_rows.h"
#include "win32_ux.h"
/* Disjoint control IDs allow a viewport taller than the old twenty rows. */
/* Not 1 and 2: those are what Enter and Esc send, wherever the focus is. */
#define NP_RW_COPY_ID 101
#define NP_RW_DISCARD_ID 102
#define NP_RW_EDIT_ID 1000
#define NP_RW_APPLY_ID 10000
#define NP_RW_LABEL_ID 20000
#define NP_RW_MAX_ROWS 4096
struct np_rw_slot { HWND label, edit, apply, decoded; bool dirty; };
static struct {
  HWND window;
  struct np_rw_slot *slots;
  int capacity;
  HWND status, copy, discard;
  HFONT font;
  np_app **app;
  sim_t *sim;
  uint64_t topology;
  np_register_rows rows;
  int top, visible;
  bool updating;
} np_rw;
static np_app *np_rw_app(void) {return np_rw.app?*np_rw.app:NULL;}
static bool np_rw_dirty(void) {
  for(int i=0;i<np_rw.capacity;i++)if(np_rw.slots[i].dirty)return true;
  return false;
}
static void np_rw_status(const char *s) {SetWindowTextA(np_rw.status,s);}
static void np_rw_refresh(void);
static bool np_rw_grow(int count) {
  if(count<=np_rw.capacity)return true;
  struct np_rw_slot *slots=realloc(np_rw.slots,(size_t)count*sizeof *slots);
  if(!slots)return false;
  np_rw.slots=slots;
  HINSTANCE inst=GetModuleHandle(NULL);
  while(np_rw.capacity<count) {
    int i=np_rw.capacity;
    struct np_rw_slot *slot=&slots[i];memset(slot,0,sizeof *slot);
    slot->label=CreateWindowA("STATIC","",WS_CHILD|SS_NOPREFIX,0,0,0,0,np_rw.window,(HMENU)(INT_PTR)(NP_RW_LABEL_ID+i),inst,NULL);
    slot->edit=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT","",WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,0,0,0,0,np_rw.window,(HMENU)(INT_PTR)(NP_RW_EDIT_ID+i),inst,NULL);
    slot->apply=CreateWindowA("BUTTON","Apply",WS_CHILD|WS_TABSTOP,0,0,0,0,np_rw.window,(HMENU)(INT_PTR)(NP_RW_APPLY_ID+i),inst,NULL);
    slot->decoded=CreateWindowA("STATIC","",WS_CHILD|SS_NOPREFIX,0,0,0,0,np_rw.window,NULL,inst,NULL);
    HWND controls[]={slot->label,slot->edit,slot->apply,slot->decoded};
    if(!slot->label||!slot->edit||!slot->apply||!slot->decoded) {
      for(int j=0;j<4;j++)if(controls[j])DestroyWindow(controls[j]);
      memset(slot,0,sizeof *slot);return false;
    }
    for(int j=0;j<4;j++)SendMessage(controls[j],WM_SETFONT,(WPARAM)(np_rw.font?np_rw.font:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    SendMessage(slot->edit,EM_SETLIMITTEXT,128,0);
    ++np_rw.capacity;
  }
  return true;
}
static void np_rw_discard(void) {
  for(int i=0;i<np_rw.capacity;i++)np_rw.slots[i].dirty=false;
}
static void np_rw_layout(void) {
  RECT r;GetClientRect(np_rw.window,&r);
  int visible=(r.bottom-92)/32;
  if(visible<1)visible=1;
  if(visible>NP_RW_MAX_ROWS)visible=NP_RW_MAX_ROWS;
  if(visible>(int)np_rw.rows.count)visible=(int)np_rw.rows.count;
  bool updating=np_rw.updating;np_rw.updating=true;
  if(!np_rw_grow(visible)) {
    visible=np_rw.capacity;
    np_rw_status("Unable to allocate more register controls.");
  }
  np_rw.updating=updating;
  np_rw.visible=visible;
  /* Never clamp top on resize: hidden drafts retain their slot and register.
     Keep the scroll position representable even near the final register. */
  SCROLLINFO si={0};si.cbSize=sizeof si;si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;
  si.nMax=np_rw.rows.count?(int)np_rw.rows.count-1:0;
  if(si.nMax<np_rw.top+visible-1)si.nMax=np_rw.top+visible-1;
  si.nPage=visible;si.nPos=np_rw.top;SetScrollInfo(np_rw.window,SB_VERT,&si,TRUE);
  MoveWindow(np_rw.copy,12,10,125,26,TRUE);
  MoveWindow(np_rw.discard,145,10,125,26,TRUE);
  MoveWindow(np_rw.status,12,r.bottom-43,r.right>24?r.right-24:1,39,TRUE);
  int usable=r.right-24-24-64; /* margins, three gaps, Apply */
  if(usable<3)usable=3;
  int label=usable*38/100,edit=usable*30/100,decoded=usable-label-edit;
  int edit_x=12+label+8,apply_x=edit_x+edit+8,decoded_x=apply_x+64+8;
  for(int i=0;i<np_rw.capacity;i++) {
    struct np_rw_slot *slot=&np_rw.slots[i];
    int y=44+i*32;
    bool shown=i<visible && np_rw.top+i<(int)np_rw.rows.count;
    HWND controls[]={slot->label,slot->edit,slot->apply,slot->decoded};
    for(int j=0;j<4;j++)ShowWindow(controls[j],shown?SW_SHOW:SW_HIDE);
    if(!shown)continue;
    MoveWindow(slot->label,12,y+4,label,24,TRUE);
    MoveWindow(slot->edit,edit_x,y,edit,26,TRUE);
    MoveWindow(slot->apply,apply_x,y,64,26,TRUE);
    MoveWindow(slot->decoded,decoded_x,y+4,decoded,24,TRUE);
  }
}
static void np_win32_registers_changed(void) {
  if(!np_rw.window)return;
  if(np_rw_dirty()){
    hold_tool(np_rw.window,true);
    EnableWindow(np_rw.discard,TRUE);
    np_rw_status("Configuration changed. Copy or discard the pending edits.");
    return;
  }
  if(IsChild(np_rw.window,GetFocus()))SetFocus(np_rw.window);
  np_rw.updating=true;
  np_rw_discard();
  np_app *a=np_rw_app();np_rw.sim=a?a->sim:NULL;np_rw.topology=np_rr_topology(a);np_rw.top=0;
  bool ok=np_rr_build(a,&np_rw.rows);
  np_rw_status(ok?"Live values. Edit hexadecimal, then Apply. Run/Pause is unchanged.":"Unable to allocate register rows.");
  np_rw_layout();np_rw.updating=false;np_rw_refresh();
}
static bool np_rw_wait_for_board(void) {
  np_app *a=np_rw_app();
  return a && np_lp_present(a->sim) && strcmp(tool_model,np_active_model(a)) && np_rw_dirty();
}
static void np_rw_refresh(void) {
  if(held_draft(np_rw.window)||np_rw_wait_for_board())return;
  np_app *a=np_rw_app();
  if((a?a->sim:NULL)!=np_rw.sim || np_rr_topology(a)!=np_rw.topology) {np_win32_registers_changed();return;}
  np_rw.updating=true;
  for(int i=0;i<np_rw.visible && np_rw.top+i<(int)np_rw.rows.count;i++) {
    np_register_row *row=&np_rw.rows.rows[np_rw.top+i];
    char label[180];snprintf(label,sizeof label,"%s",row->label);
    /* ANSI text uses ASCII only, including the separation marker. */
    if(row->gap)snprintf(label,sizeof label,"-- %s",row->label);
    SetWindowTextA(np_rw.slots[i].label,label);
    char value[256]="unreadable",decoded[64]="";uint64_t raw=0;
    bool read=row->kind==NP_RR_DISPLAY;
    if(read)snprintf(value,sizeof value,"%s",a?np_display_text(a):"");
    else if((read=np_rr_read(a,row,&raw))) {
      snprintf(value,sizeof value,"%0*llX",(row->bits+3)/4,(unsigned long long)raw);
      if(row->decode)np_debug_value(raw,row->alpha,decoded);
    }
    bool editable=read && row->kind!=NP_RR_DISPLAY;
    SendMessage(np_rw.slots[i].edit,EM_SETREADONLY,!editable,0);
    EnableWindow(np_rw.slots[i].apply,editable);
    if(!np_rw.slots[i].dirty && GetFocus()!=np_rw.slots[i].edit) {
      char old[256];GetWindowTextA(np_rw.slots[i].edit,old,sizeof old);
      if(strcmp(old,value))SetWindowTextA(np_rw.slots[i].edit,value);
    }
    SetWindowTextA(np_rw.slots[i].decoded,decoded);
  }
  np_rw.updating=false;
}
static void np_rw_copy(void) {
  np_app *a=np_rw_app();if(!a)return;
  /* One bounded line per enumerated row; do not parse the report to build UI. */
  size_t capacity=np_rw.rows.count*448+128;
  char *text=malloc(capacity);if(!text){np_rw_status("Copy allocation failed.");return;}
  size_t used=(size_t)snprintf(text,capacity,"Registers: %s\r\n",a->kml->model);
  for(size_t i=0;i<np_rw.rows.count;i++) {
    np_register_row *row=&np_rw.rows.rows[i];uint64_t value;
    char raw[256]="unreadable",decoded[64]="";
    if(row->kind==NP_RR_DISPLAY)snprintf(raw,sizeof raw,"%s",np_display_text(a));
    else if(np_rr_read(a,row,&value)) {
      snprintf(raw,sizeof raw,"0x%0*llX",(row->bits+3)/4,(unsigned long long)value);
      if(row->decode)np_debug_value(value,row->alpha,decoded);
    }
    int n=snprintf(text+used,capacity-used,"%s%s = %s%s%s\r\n",row->gap?"\r\n":"",row->label,raw,*decoded?"  ":"",decoded);
    if(n<0 || (size_t)n>=capacity-used){free(text);np_rw_status("Register report too large.");return;}
    used+=(size_t)n;
  }
  HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,used+1);
  void *dst=memory?GlobalLock(memory):NULL;
  if(!dst){if(memory)GlobalFree(memory);free(text);np_rw_status("Clipboard allocation failed.");return;}
  memcpy(dst,text,used+1);GlobalUnlock(memory);free(text);
  bool ok=false;
  if(OpenClipboard(np_rw.window)) {
    if(EmptyClipboard() && SetClipboardData(CF_TEXT,memory))ok=true;
    CloseClipboard();
  }
  if(!ok)GlobalFree(memory);
  np_rw_status(ok?"Registers copied as plain text.":"Could not access clipboard.");
}
static LRESULT CALLBACK np_rw_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  switch(msg) {
  case WM_CREATE: {
    np_rw.window=w;
    NONCLIENTMETRICSA metrics={0};metrics.cbSize=sizeof metrics;
    if(SystemParametersInfoA(SPI_GETNONCLIENTMETRICS,sizeof metrics,&metrics,0))
      np_rw.font=CreateFontIndirectA(&metrics.lfMessageFont);
    HINSTANCE inst=GetModuleHandle(NULL);
    np_rw.copy=CreateWindowA("BUTTON","Copy registers",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,0,0,w,(HMENU)NP_RW_COPY_ID,inst,NULL);
    np_rw.discard=CreateWindowA("BUTTON","Discard edits",WS_CHILD|WS_VISIBLE|WS_TABSTOP,0,0,0,0,w,(HMENU)NP_RW_DISCARD_ID,inst,NULL);
    np_rw.status=CreateWindowA("STATIC","",WS_CHILD|WS_VISIBLE,0,0,0,0,w,(HMENU)3,inst,NULL);
    for(HWND child=GetWindow(w,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))
      SendMessage(child,WM_SETFONT,(WPARAM)(np_rw.font?np_rw.font:GetStockObject(DEFAULT_GUI_FONT)),TRUE);
    np_win32_registers_changed();SetTimer(w,1,100,NULL);return 0;
  }
  case WM_CTLCOLORSTATIC:
  case WM_CTLCOLORBTN:
    SetTextColor((HDC)wp,GetSysColor(COLOR_BTNTEXT));
    SetBkColor((HDC)wp,GetSysColor(COLOR_BTNFACE));
    return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
  case WM_SYSCOLORCHANGE:
  case WM_THEMECHANGED:
    RedrawWindow(w,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);return 0;
  case WM_TIMER:np_rw_refresh();return 0;
  case WM_SIZE:np_rw_layout();np_rw_refresh();return 0;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO*)lp)->ptMinTrackSize.x=800;((MINMAXINFO*)lp)->ptMinTrackSize.y=300;return 0;
  case WM_COMMAND: {
    int id=LOWORD(wp),event=HIWORD(wp);
    if(held_draft(w)) {
      if(id==NP_RW_DISCARD_ID && event==BN_CLICKED){hold_tool(w,false);np_rw_discard();np_win32_registers_changed();}
      return 0;
    }
    if(id>=NP_RW_EDIT_ID && id<NP_RW_EDIT_ID+np_rw.capacity && event==EN_CHANGE && !np_rw.updating) {
      np_rw.slots[id-NP_RW_EDIT_ID].dirty=true;return 0;
    }
    if(event!=BN_CLICKED)break;
    if(np_rw_wait_for_board())return 0;
    if(np_rr_topology(np_rw_app())!=np_rw.topology) {
      np_win32_registers_changed();return 0;
    }
    if(id==NP_RW_COPY_ID){np_rw_copy();return 0;}
    if(id==NP_RW_DISCARD_ID){np_rw_discard();np_rw_refresh();np_rw_status("Edits discarded; Run/Pause unchanged.");return 0;}
    if(id>=NP_RW_APPLY_ID && id<NP_RW_APPLY_ID+np_rw.visible) {
      int i=id-NP_RW_APPLY_ID;size_t n=(size_t)(np_rw.top+i);
      if(n>=np_rw.rows.count)return 0;
      char value[160];GetWindowTextA(np_rw.slots[i].edit,value,sizeof value);
      if(np_rr_write(np_rw_app(),&np_rw.rows.rows[n],value)) {
        np_rw.slots[i].dirty=false;np_rw_status("Register written; Run/Pause unchanged.");np_rw_refresh();
      }else np_rw_status("Write rejected. Use hexadecimal within the register's valid range.");
      return 0;
    }
    break;
  }
  case WM_MOUSEWHEEL:
    SendMessage(w,WM_VSCROLL,GET_WHEEL_DELTA_WPARAM(wp)>0?SB_LINEUP:SB_LINEDOWN,0);return 0;
  case WM_VSCROLL: {
    if(np_rw_dirty()){np_rw_status("Apply or discard pending edits before scrolling.");return 0;}
    SCROLLINFO si={0};si.cbSize=sizeof si;si.fMask=SIF_ALL;GetScrollInfo(w,SB_VERT,&si);
    int top=np_rw.top;
    switch(LOWORD(wp)) {
    case SB_LINEUP:top--;break;case SB_LINEDOWN:top++;break;
    case SB_PAGEUP:top-=np_rw.visible;break;case SB_PAGEDOWN:top+=np_rw.visible;break;
    case SB_THUMBTRACK:top=si.nTrackPos;break;case SB_TOP:top=0;break;case SB_BOTTOM:top=si.nMax;break;
    default:return 0;
    }
    int max=(int)np_rw.rows.count-np_rw.visible;if(max<0)max=0;
    if(top<0)top=0;
    if(top>max)top=max;
    /* A recycled field must never retain focus on a different register. */
    SetFocus(w);np_rw.top=top;np_rw_layout();np_rw_refresh();return 0;
  }
  case WM_CLOSE:if(tool_may_close(w,NP_EDIT_REGISTERS))DestroyWindow(w);return 0;
  case WM_DESTROY:
    KillTimer(w,1);free(np_rw.rows.rows);np_rw.rows.rows=NULL;np_rw.rows.count=0;
    free(np_rw.slots);
    if(np_rw.font)DeleteObject(np_rw.font);
    memset(&np_rw,0,sizeof np_rw);return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}
static void np_win32_registers_show(HWND owner,np_app **current_app) {
  np_rw.app=current_app;
  if(np_rw.window){ShowWindow(np_rw.window,SW_RESTORE);SetForegroundWindow(np_rw.window);return;}
  WNDCLASSA cls={0};cls.lpfnWndProc=np_rw_proc;cls.hInstance=GetModuleHandle(NULL);
  cls.lpszClassName="NonpareilLiveRegisters";cls.hCursor=LoadCursor(NULL,IDC_ARROW);
  cls.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassA(&cls);
  /* Same frame as every Tools window (win32_ux.h). */
  CreateWindowExA(WS_EX_CONTROLPARENT|(DWORD)np_ux_tool_ex_style(),cls.lpszClassName,np_ux_tools[NP_UX_REGISTERS].title,
                 (DWORD)np_ux_tool_style(np_ux_tools[NP_UX_REGISTERS].frame)|WS_VSCROLL|WS_VISIBLE,
                 CW_USEDEFAULT,CW_USEDEFAULT,900,760,owner,NULL,cls.hInstance,NULL);
}
static void np_win32_registers_close(void) {if(np_rw.window)DestroyWindow(np_rw.window);}
/* Call from the owner message loop for standard Tab traversal of edit fields. */
static bool np_win32_registers_message(MSG *msg) {
  if(np_rw.window && msg->message==WM_KEYDOWN && msg->wParam==VK_RETURN) {
    for(int i=0;i<np_rw.visible;i++)if(msg->hwnd==np_rw.slots[i].edit) {
      SendMessage(np_rw.window,WM_COMMAND,NP_RW_APPLY_ID+i,0);return true;
    }
  }
  return np_rw.window && IsDialogMessage(np_rw.window,msg);
}
#endif
