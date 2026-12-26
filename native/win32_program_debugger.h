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
  int quiet;   /* the window itself changes the list */
} pd;

static void pd_calculator_changed(void) { pd.sim = NULL; }

static void pd_add_row(unsigned number,const char *step,const char *name,const char *codes,void *ctx) {
  (void)number;
  WCHAR wide[512];
  char code[520];
  snprintf(code,sizeof code,"%.160s%s",codes,strlen(codes)>160?"…":"");
  LVITEMW item={.mask=LVIF_TEXT,.iItem=INT_MAX,.pszText=L""};
  int row=(int)SendMessageW((HWND)ctx,LVM_INSERTITEMW,0,(LPARAM)&item);
  const char *cells[]={step,code,name};
  for (int i=0;i<3;i++) {
    np_pm_wide(cells[i],wide,ARRAYSIZE(wide));
    item.iSubItem=i+1;
    item.pszText=wide;
    SendMessageW((HWND)ctx,LVM_SETITEMTEXTW,row,(LPARAM)&item);
  }
}

static int pd_selected(void) {return ListView_GetNextItem(pd.list,-1,LVNI_SELECTED);}
/* No row for -1. */
static void pd_select(int row) {
  pd.quiet++;
  ListView_SetItemState(pd.list,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
  if (row>=0) {
    ListView_SetItemState(pd.list,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(pd.list,row,FALSE);
  }
  pd.quiet--;
}

static void pd_rows(void) {
  HWND list = pd.list;
  int cursor = pd_selected(), top = ListView_GetTopIndex(list);
  pd.quiet++;
  SendMessage(list,WM_SETREDRAW,FALSE,0);
  ListView_DeleteAllItems(list);
  int count=np_debug_program_rows(app,pd.program,pd_add_row,list);
  pd.last_status[0]=0;
  SetWindowTextA(pd.status,count<0 ? "Program listing unavailable" : !count ? "No stored steps" : "");
  if (cursor>=0 && cursor<count) pd_select(cursor);
  if (top>0 && top<count) {   /* from the end, so that this row is the first one shown */
    ListView_EnsureVisible(list,count-1,FALSE);
    ListView_EnsureVisible(list,top,FALSE);
  }
  SendMessage(list,WM_SETREDRAW,TRUE,0);
  InvalidateRect(list,NULL,TRUE);
  pd.quiet--;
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
    np_step_list_heading(pd.list,true,np_progmem_catalog_for(app)==NP_PROGMEM_HP41_CATALOG);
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
    pd_select((int)pd.current.number-1);
    InvalidateRect(pd.list,NULL,FALSE);
  }
  int row=pd_selected();
  bool has_rows=ListView_GetItemCount(pd.list)>0;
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
    int digits=0;   /* as many as the list shows */
    WCHAR first[32]=L"";
    LVITEMW item={.iSubItem=1,.pszText=first,.cchTextMax=ARRAYSIZE(first)};
    SendMessageW(pd.list,LVM_GETITEMTEXTW,0,(LPARAM)&item);
    for (const WCHAR *c=first;*c;c++) digits=iswdigit(*c) ? digits+1 : 0;
    snprintf(status,sizeof status,"%s %0*u%s   %s",active ? "Running at step" : "Step",digits,here.number,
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
    pd.list=np_step_list_create(w,PD_LIST,true,pd.font,ui_font);
    HWND enable=CreateWindowA("BUTTON","Enable breakpoints",base|BS_AUTOCHECKBOX,0,0,1,1,w,(HMENU)DB_ENABLE,h,NULL);
    pd.status=CreateWindowA("STATIC","",WS_CHILD|WS_VISIBLE|SS_NOPREFIX,0,0,1,1,w,(HMENU)PD_STATUS,h,NULL);
    SendMessage(pd.programs,WM_SETFONT,(WPARAM)ui_font,FALSE);
    SendMessage(enable,WM_SETFONT,(WPARAM)ui_font,FALSE);
    SendMessage(pd.status,WM_SETFONT,(WPARAM)ui_font,FALSE);
    pd_refresh();
    SetTimer(w,1,200,NULL);
    return 0;
  }
  case WM_SIZE: {
    RECT area; GetClientRect(w,&area);
    int width=area.right, h=area.bottom;
    int margin=np_pm_px(8), unit=(width-np_pm_px(20))/4;
    for (int i=0;i<7;i++)
      MoveWindow(GetDlgItem(w,db_actions[i].id),margin+i%4*unit,margin+i/4*np_pm_px(32),unit-np_pm_px(4),np_pm_px(28),TRUE);
    MoveWindow(GetDlgItem(w,DB_ENABLE),margin,h-np_pm_px(28),np_pm_px(155),np_pm_px(24),TRUE);
    MoveWindow(pd.status,margin,h-np_pm_px(52),width-2*margin,np_pm_px(22),TRUE);
    MoveWindow(pd.programs,margin,np_pm_px(75),width-2*margin,np_pm_px(240),TRUE);
    int y=np_pm_px(pd.multiple ? 106 : 75);
    MoveWindow(pd.list,margin,y,width-2*margin,max(np_pm_px(40),h-y-np_pm_px(60)),TRUE);
    np_step_list_columns(pd.list,true,pd.multiple,width-2*margin);
    return 0;
  }
  case WM_GETMINMAXINFO: ((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){np_pm_px(360),np_pm_px(250)};return 0;
  case WM_TIMER: pd_refresh();return 0;
  case WM_NOTIFY: {
    const NMLISTVIEW *change=(const NMLISTVIEW*)lp;
    if (change->hdr.idFrom==PD_LIST && change->hdr.code==LVN_ITEMCHANGED && !pd.quiet &&
        ((change->uOldState^change->uNewState)&LVIS_SELECTED)) pd_refresh();
    break;
  }
  case WM_MEASUREITEM:
    if (wp!=PD_LIST) break;
    ((MEASUREITEMSTRUCT*)lp)->itemHeight=np_step_row_height(w,pd.font,ui_font);
    return TRUE;
  case WM_DRAWITEM: {
    DRAWITEMSTRUCT *d=(DRAWITEMSTRUCT*)lp;
    if (d->CtlID!=PD_LIST) break;
    sim_program_position at={pd.program,d->itemID+1};
    int mark=app ? sim_program_breakpoint(app->sim,at) : 0;
    db_row_marks(d,at.number && at.program==pd.current.program && at.number==pd.current.number,
                 mark==1 ? '*' : mark==2 ? '-' : ' ',np_pm_px(12));
    np_step_draw_cells(d,true,pd.font,&pd.mnemonics);
    return TRUE;
  }
  case WM_COMMAND: {
    int id=LOWORD(wp);
    if (!app || pd.sim!=app->sim) {pd_refresh();return 0;}
    sim_debug_record *r=sim_record_current(app->sim);
    int row=pd_selected();
    sim_program_position target={pd.program,row+1};
    if (id==PD_PROGRAM && HIWORD(wp)==CBN_SELCHANGE) {
      int index=(int)SendMessage(pd.programs,CB_GETCURSEL,0,0);
      pd.program=(unsigned)SendMessage(pd.programs,CB_GETITEMDATA,index,0);
      pd_rows();
      pd_select(pd.current.program==pd.program && pd.current.number ? (int)pd.current.number-1 : 0);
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
  cls.hCursor=LoadCursor(NULL,IDC_ARROW);
  cls.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
  RegisterClassA(&cls);
  /* The frame of Program Memory: sizable, without an icon or minimize and maximize buttons. */
  RECT at;
  GetWindowRect(owner,&at);
  int x=at.left+40,y=at.top+40,width=450,height=530;
  np_pm_place(&x,&y,&width,&height);
  HWND window=tool_create(owner,NP_UX_PROGRAM_MEMORY,cls.lpszClassName,"Program Debugger",x,y,width,height,
                          WS_CLIPCHILDREN,NULL);
  if (window) ShowWindow(window,SW_SHOW);
}
