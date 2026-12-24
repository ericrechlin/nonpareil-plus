/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Modeless program listing. The simulator owns execution and breakpoints,
 * including when the window is closed. */
#include "program_translate.h"

enum { PD_LIST=600, PD_PROGRAM, PD_STATUS };
static struct {
  HWND window, list, programs, status;
  HFONT font;
  np_mnemonic_fonts mnemonics;
  sim_t *sim;
  unsigned program;
  sim_program_position current;
  char last_status[160], model[64];
  uint64_t version, fetch;
  bool multiple;
} pd;

static void pd_calculator_changed(void) { pd.sim = NULL; }

static void pd_add_row(unsigned number,const char *name,const char *codes,void *ctx) {
  WCHAR wide[512];
  char row[600];
  snprintf(row,sizeof row,"%03u\t%s\t%.160s%s",number,name,codes,strlen(codes)>160?"…":"");
  np_pm_wide(row,wide,ARRAYSIZE(wide));
  SendMessageW((HWND)ctx,LB_ADDSTRING,0,(LPARAM)wide);
}

static void pd_rows(void) {
  HWND list = pd.list;
  int cursor = (int)SendMessage(list,LB_GETCURSEL,0,0);
  int top = (int)SendMessage(list,LB_GETTOPINDEX,0,0);
  SendMessage(list,WM_SETREDRAW,FALSE,0);
  SendMessage(list,LB_RESETCONTENT,0,0);
  int count=np_debug_program_rows(app,pd.program,pd_add_row,list);
  pd.last_status[0]=0;
  SetWindowTextA(pd.status,count<0 ? "Program listing unavailable" : !count ? "No stored steps" : "");
  if (cursor>=0) SendMessage(list,LB_SETCURSEL,cursor,0);
  if (top>0) SendMessage(list,LB_SETTOPINDEX,top,0);
  SendMessage(list,WM_SETREDRAW,TRUE,0);
  InvalidateRect(list,NULL,TRUE);
}

static void pd_rom_entry(unsigned key,const char *name,void *unused) {
  char label[80];
  snprintf(label,sizeof label,"%s  (ROM %u#%04X)",name,key/NP_HP41_ROM_PROGRAM,key&0xffff);
  int row=(int)SendMessageA(pd.programs,CB_ADDSTRING,0,(LPARAM)label);
  if (row>=0) SendMessage(pd.programs,CB_SETITEMDATA,row,key);
}
static void pd_select_program(void) {
  int count=(int)SendMessage(pd.programs,CB_GETCOUNT,0,0);
  for (int i=0;i<count;i++)
    if ((unsigned)SendMessage(pd.programs,CB_GETITEMDATA,i,0)==pd.program) {
      SendMessage(pd.programs,CB_SETCURSEL,i,0);
      return;
    }
  pd.program=0;
  SendMessage(pd.programs,CB_SETCURSEL,0,0);
}

static void pd_catalog(void) {
  SendMessage(pd.programs,CB_RESETCONTENT,0,0);
  size_t count=np_progmem_catalog(app,NULL,0);
  np_program_info *items=count ? calloc(count,sizeof *items) : NULL;
  if (items) {
    np_progmem_catalog(app,items,count);
    for (size_t i=0;i<count;i++) {
      WCHAR name[64];
      if (!MultiByteToWideChar(CP_UTF8,0,items[i].name,-1,name,ARRAYSIZE(name))) continue;
      int row=(int)SendMessageW(pd.programs,CB_ADDSTRING,0,(LPARAM)name);
      SendMessage(pd.programs,CB_SETITEMDATA,row,i);
    }
    free(items);
  }
  if (np_progmem_catalog_for(app)==NP_PROGMEM_HP41_CATALOG)
    np_hp41_rom_catalog(app->sim,pd_rom_entry,NULL);
  pd_select_program();
}

static void pd_refresh(void) {
  if (!pd.window || !app) return;
  sim_debug_record *r=sim_program_open(app->sim);
  if (!r || !sim_debug_user_step_limit(app->sim)) { DestroyWindow(pd.window); return; }
  const char *active_model=np_active_model(app);
  bool changed=pd.sim!=app->sim || strcmp(pd.model,active_model);
  if (changed) {
    snprintf(pd.model,sizeof pd.model,"%s",active_model);
    pd.sim=app->sim;
    r->program_view=r->step_firmware!=NULL;
    char model[64],title[120];
    snprintf(model,sizeof model,"%s",np_active_model(app));
    CharUpperBuffA(model,(DWORD)strlen(model));
    snprintf(title,sizeof title,"HP-%s Program Debugger",model);
    SetWindowTextA(pd.window,title);
    HWND owner=GetWindow(pd.window,GW_OWNER);
    for (int size=ICON_SMALL;size<=ICON_BIG;size++)
      SendMessage(pd.window,WM_SETICON,size,SendMessage(owner,WM_GETICON,size,0));
    np_progmem_catalog_kind kind=np_progmem_catalog_for(app);
    pd.multiple=kind==NP_PROGMEM_HP41_CATALOG || kind==NP_PROGMEM_HP95C_SLOTS;
    ShowWindow(pd.programs,pd.multiple ? SW_SHOW : SW_HIDE);
    pd.program=sim_program_display_position(app->sim).program;
    SendMessage(pd.window,WM_SIZE,0,0);
  }
  sim_program_position here=sim_program_display_position(app->sim);
  bool moved=changed || here.program!=pd.current.program || here.number!=pd.current.number || pd.fetch!=r->fetch_cycle;
  pd.current=here;
  pd.fetch=r->fetch_cycle;
  uint64_t version=sim_program_storage_version(app->sim);
  bool edited=changed || pd.version!=version;
  pd.version=version;
  if (edited && pd.multiple) pd_catalog();
  bool follow=moved && pd.program!=pd.current.program;
  if (follow) {
    pd.program=pd.current.program;
    pd_select_program();
  }
  if (edited || follow) pd_rows();
  if (moved) {
    SendMessage(pd.list,LB_SETCURSEL,(int)pd.current.number-1,0);
    InvalidateRect(pd.list,NULL,FALSE);
  }
  int row=(int)SendMessage(pd.list,LB_GETCURSEL,0,0);
  bool has_rows=SendMessage(pd.list,LB_GETCOUNT,0,0)>0;
  unsigned actions=np_debug_actions(app,true,row>=0,has_rows);
  for (int i=0;i<7;i++) {
    HWND button=GetDlgItem(pd.window,db_actions[i].id);
    bool enabled=(actions & (1u<<i))!=0;
    if (!!IsWindowEnabled(button)!=enabled) EnableWindow(button,enabled);
  }
  bool active=(actions & (1u<<NP_DB_BREAK))!=0;
  if (has_rows) {
    char status[160], elapsed[80];
    np_program_elapsed_text(app->sim,elapsed);
    snprintf(status,sizeof status,"%s %03u%s   %s",active ? "Running at step" : "Step",here.number,
             here.number ? "" : " (top of program)",elapsed);
    if (strcmp(status,pd.last_status)) {
      strcpy(pd.last_status,status);
      SetWindowTextA(pd.status,status);
    }
  }
  int state=r->program_disabled ? BST_UNCHECKED : BST_CHECKED;
  EnableWindow(GetDlgItem(pd.window,DB_ENABLE),(actions & (1u<<NP_DB_MASTER))!=0);
  if (IsDlgButtonChecked(pd.window,DB_ENABLE)!=state) CheckDlgButton(pd.window,DB_ENABLE,state);
}

static LRESULT CALLBACK pd_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  HWND owner=GetWindow(w,GW_OWNER);
  switch(msg) {
  case WM_CREATE: {
    pd.window=w;
    pd.font=calculator_value_font();
    np_mnemonic_fonts_open(&pd.mnemonics,ui_font);
    HINSTANCE h=GetModuleHandle(NULL);
    DWORD base=WS_CHILD|WS_VISIBLE|WS_TABSTOP;
    for (int i=0;i<7;i++) {
      char caption[48];
      db_button_caption(i,caption,sizeof caption);
      HWND button=CreateWindowA("BUTTON",caption,base,0,0,1,1,w,
                                 (HMENU)(INT_PTR)db_actions[i].id,h,NULL);
      SendMessage(button,WM_SETFONT,(WPARAM)ui_font,FALSE);
    }
    pd.programs=CreateWindowW(L"COMBOBOX",L"",base|CBS_DROPDOWNLIST|WS_VSCROLL,0,0,1,1,w,(HMENU)PD_PROGRAM,h,NULL);
    pd.list=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",base|WS_VSCROLL|LBS_HASSTRINGS|LBS_OWNERDRAWFIXED|
                            LBS_NOTIFY|LBS_NOINTEGRALHEIGHT,0,0,1,1,w,(HMENU)PD_LIST,h,NULL);
    HWND enable=CreateWindowA("BUTTON","Enable breakpoints",base|BS_AUTOCHECKBOX,0,0,1,1,w,(HMENU)DB_ENABLE,h,NULL);
    pd.status=CreateWindowA("STATIC","",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,0,0,1,1,w,(HMENU)PD_STATUS,h,NULL);
    SendMessage(pd.programs,WM_SETFONT,(WPARAM)ui_font,FALSE);
    SendMessage(enable,WM_SETFONT,(WPARAM)ui_font,FALSE);
    SendMessage(pd.list,WM_SETFONT,(WPARAM)pd.font,FALSE);
    SendMessage(pd.status,WM_SETFONT,(WPARAM)ui_font,FALSE);
    pd_refresh();
    SetTimer(w,1,200,NULL);
    return 0;
  }
  case WM_SIZE: {
    RECT area; GetClientRect(w,&area);
    int width=area.right, h=area.bottom;
    int unit=(width-20)/4;
    for (int i=0;i<7;i++) MoveWindow(GetDlgItem(w,db_actions[i].id),8+i%4*unit,8+i/4*32,unit-4,28,TRUE);
    MoveWindow(GetDlgItem(w,DB_ENABLE),8,h-28,155,24,TRUE);
    MoveWindow(pd.status,8,h-52,width-16,22,TRUE);
    MoveWindow(pd.programs,8,75,width-16,240,TRUE);
    int y=pd.multiple ? 106 : 75;
    MoveWindow(pd.list,8,y,width-16,max(20,h-y-60),TRUE);
    return 0;
  }
  case WM_GETMINMAXINFO: ((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){360,250};return 0;
  case WM_TIMER: pd_refresh();return 0;
  case WM_MEASUREITEM: {
    HDC dc=GetDC(w);HGDIOBJ old=SelectObject(dc,pd.font);
    TEXTMETRIC tm;GetTextMetrics(dc,&tm);SelectObject(dc,old);ReleaseDC(w,dc);
    ((MEASUREITEMSTRUCT*)lp)->itemHeight=tm.tmHeight+2;
    return TRUE;
  }
  case WM_DRAWITEM: {
    DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;
    if (d->CtlID!=PD_LIST) break;
    WCHAR text[512]=L"";
    sim_program_position at={pd.program,d->itemID+1};
    if (d->itemID!=(UINT)-1) SendMessageW(pd.list,LB_GETTEXT,d->itemID,(LPARAM)text);
    int mark=app ? sim_program_breakpoint(app->sim,at) : 0;
    db_marked_row(d,text,at.number && at.program==pd.current.program && at.number==pd.current.number,
                  mark==1 ? '*' : mark==2 ? '-' : ' ',&pd.mnemonics);
    return TRUE;
  }
  case WM_COMMAND: {
    int id=LOWORD(wp);
    if (!app || pd.sim!=app->sim) {pd_refresh();return 0;}
    sim_debug_record *r=sim_record_current(app->sim);
    int row=(int)SendMessage(pd.list,LB_GETCURSEL,0,0);
    sim_program_position target={pd.program,row+1};
    if (id==PD_PROGRAM && HIWORD(wp)==CBN_SELCHANGE) {
      int index=(int)SendMessage(pd.programs,CB_GETCURSEL,0,0);
      pd.program=(unsigned)SendMessage(pd.programs,CB_GETITEMDATA,index,0);
      pd_rows();
      SendMessage(pd.list,LB_SETCURSEL,pd.current.program==pd.program && pd.current.number ? pd.current.number-1 : 0,0);
    } else if (id==DB_ENABLE) r->program_disabled=IsDlgButtonChecked(w,id)!=BST_CHECKED;
    else if (id>=DB_RUN && id<=DB_TOGGLE) {
      if (!IsWindowEnabled(GetDlgItem(w,id))) return 0;
      if (!np_debug_action(app,true,id-DB_RUN,target.program,row>=0 ? (int)target.number : -1))
        SetWindowTextA(pd.status,"Command unavailable");
      paused=!sim_running(app->sim);
      CheckMenuItem(np_main_menu(owner),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
      InvalidateRect(pd.list,NULL,FALSE);
      debug_refresh();
    }
    pd_refresh();
    return 0;
  }
  case WM_DESTROY:
    if (app && app->sim==pd.sim) {
      sim_debug_record *r=sim_record_current(app->sim);
      if (r) {
        r->program_view=false;
        if (!debugger.window && !r->step_count && !r->event_mask && !r->program_disabled &&
            !r->program_command && !r->program_stopped && !r->profiling)
          sim_record_close(app->sim);
      }
    }
    np_mnemonic_fonts_close(&pd.mnemonics);
    if (pd.font!=listing_font) DeleteObject(pd.font);
    KillTimer(w,1);
    memset(&pd,0,sizeof pd);
    return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}

static void pd_show(HWND owner) {
  if (pd.window) {ShowWindow(pd.window,SW_RESTORE);SetForegroundWindow(pd.window);pd_refresh();return;}
  if (!app || !sim_debug_user_step_limit(app->sim)) return;
  WNDCLASSA cls={0};
  cls.lpfnWndProc=pd_proc;
  cls.hInstance=GetModuleHandle(NULL);
  cls.lpszClassName="NonpareilProgramDebugger";
  cls.hIcon=(HICON)GetClassLongPtr(owner,GCLP_HICON);
  cls.hCursor=LoadCursor(NULL,IDC_ARROW);
  cls.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
  RegisterClassA(&cls);
  CreateWindowExA(WS_EX_CONTROLPARENT,cls.lpszClassName,"Program Debugger",WS_OVERLAPPEDWINDOW|
                  WS_VISIBLE|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,450,530,owner,NULL,cls.hInstance,NULL);
}
