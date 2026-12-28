/* SPDX-License-Identifier: GPL-2.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <commctrl.h>
#include "win32_theme.h"
#include "app.h"
#include "hp75_screen_fonts.h"
#include "hp41_font.h"
#include "firmware.h"
#include "panamatik.h"
#include "win32_settings.h"
#include "keymap.h"
#include "resample.h"
#include "paper_render.h"
#include "icon_raster.h"
#include "paper_text.h"
#include <math.h>
#include <wchar.h>
static np_resample_cache face_scale_cache,paper_scale_cache;
#include "win32_paste.h"
#include "win32_ctrl_copy.h"
#include "win32_ux.h"
#include "pause_notice.h"
#include "continuous_memory.h"
#include "about_text.h"   /* 194: Help > About names the release version */
#include "win32_cli.h"
#include "headless.h"
#include "program_editor.h"
#include "back_diagram.h"
#include "tool_edits.h"
#include "win32_tick.h"
#include "win32_calculators.h"
#include "skin_switch.h"
#include "arch.h"
#include "debug.h"
#include "user_registers.h"
#include "trace.h"
#include "breakpoint.h"
#include "hp41_program.h"
#include "module_info.h"
#include "memory_edit.h"
#include "nut_ram.h"
#include "flag_info.h"
#include "dis_dialect.h"
static void debug_refresh(void);
static void card_tools_changed(void);
static void db_calculator_changed(void);
static void pd_calculator_changed(void);
static void capabilities_menu(HWND w);
static void fit_scale(HWND w, double scale);
static void remember_scale(HWND w);
static void orientation_remember(void);
static void breakpoint_refresh(HWND w);
#include "audio.h"
#include "hp_docs.h"
#include "menu_separators.h"
#include "aspect_sizing.h"
#include "face.h"
#include "overlay.h"
#include "hpil_tcp.h"
#include "hpil_serial.h"
#include "thermal_serial.h"
#include "infrared_udp.h"
#include "state_io.h"
#include "file_claim.h"
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <io.h>
#include <fcntl.h>
#include <stdlib.h>
#include <windowsx.h>
static np_app *app;
/* A key on a Panamatik board can switch calculators before the front end
   gets a vote. Retain an unfinished editor as a read-only window. */
static char tool_model[64];
static bool held_draft(HWND w) {
  return w && GetPropA(w,"NpEarlierTool")!=NULL;
}
static BOOL CALLBACK hold_control(HWND w,LPARAM hold) {
  char name[32];
  GetClassNameA(w,name,sizeof name);
  if(!_stricmp(name,"Edit")) {
    if(hold && !(GetWindowLongA(w,GWL_STYLE)&ES_READONLY)) {
      SetPropA(w,"NpWritable",(HANDLE)1);
      SendMessage(w,EM_SETREADONLY,TRUE,0);
    } else if(!hold && RemovePropA(w,"NpWritable"))SendMessage(w,EM_SETREADONLY,FALSE,0);
  } else if(hold && !(GetWindowLongA(w,GWL_STYLE)&WS_DISABLED)) {
    SetPropA(w,"NpEnabled",(HANDLE)1);
    EnableWindow(w,FALSE);
  } else if(!hold && RemovePropA(w,"NpEnabled"))EnableWindow(w,TRUE);
  return TRUE;
}
static void hold_tool(HWND w,bool hold) {
  if(!w||held_draft(w)==hold)return;
  char title[256];
  GetWindowTextA(w,title,sizeof title);
  if(hold) {
    SetPropA(w,"NpEarlierTool",(HANDLE)1);
    char label[400];
    snprintf(label,sizeof label,"%s - Unapplied edits for HP-%s (read only)",title,tool_model);
    SetWindowTextA(w,label);
  } else {
    RemovePropA(w,"NpEarlierTool");
    char *suffix=strstr(title," - Unapplied edits for HP-");
    if(suffix){*suffix=0;SetWindowTextA(w,title);}
  }
  EnumChildWindows(w,hold_control,hold);
}
static bool asking_tool;
static bool tool_may_close(HWND w,np_tool_edit edit);
#include "win32_registers.h"
static unsigned calculator_number;   /* moves on with every calculator this window opens or closes */
static HMENU main_menu,known_menu,firmware_menu,skin_menu,variant_menu,view_menu,overlay_menu,speed_menu;
/* Help > HP Documentation and the menu holding it. */
static HMENU docs_menu,help_menu;
static np_doc_link docs_links[NP_DOCS_MAX];
static size_t docs_count;
static bool overlay_menu_shown;
static np_window_settings window_settings;
static void select_skin(HWND w, const char *path);
static bool load_state(HWND w,const char *path,const char *state,const char *original,bool saved,bool *resumed);
static bool state_open(HWND w,const char *path);
static HWND settings_window;
static HANDLE instance_mutex;
static bool debug_pacs;
static char current_skin[4096],calculators_root[4096],pac_search_root[4096];
static np_known_calculators known_calculators;
/* The calculator in front was started new: a file under its autosave name, of the one before it in this session, is not
   its own. The next save renames that file, to MODEL-kept-TIME.nst beside it, and it is never deleted. */
static bool autosave_not_own;
static bool autosave_path(char *path,size_t size);
static void autosave_resumed(const char *state,const char *copy);
static void autosave_own(void);
/* The SHA-256 of what the calculator in front went on from; empty: a new one, or another state file. touched: something was
   done with it since. */
typedef struct {char name[MAX_PATH],hash[65],from[65];unsigned long long size;long long time;int same;} own_file;   /* a file as this program wrote it: win32_settings_ui.h */
static char autosave_from[65];
static own_file session_file;   /* the session's file as written or taken over */
static bool autosave_touched;
/* The file that the calculator in front was last saved in or opened from; empty: a new one. */
static char front_file[4096];
static void front_file_is(const char *path) {
  DWORD n=*path?GetFullPathNameA(path,sizeof front_file,front_file,NULL):0;
  if(!n||n>=sizeof front_file)front_file[0]=0;
}
static bool autosave_checkpoint(HWND w,bool cancellable);
static bool tools_may_go(HWND w);
static void follow_calculator(HWND w,bool board);
static bool changes_may_go(HWND w,bool closing);
static bool paper_keep(np_app *a);
static bool paper_may_go(HWND w);
static void paper_resume(np_app *a);
static void paper_keep_timer(HWND w,ULONGLONG now);
static bool latest_state(const char *model,char *out,size_t size,FILETIME *when,bool *autosaved);
static void state_remember(const char *model,const char *path);
static bool clipboard_busy(void);
static void clipboard_cancel(HWND w,bool announce);
static void settings_show(HWND w);
static void settings_apply_window(HWND w);
static void shape_window(HWND w);
static void known_refresh(void);
/* File names. The program's names are char strings. win32.manifest asks for UTF-8 as their code page, which
   Windows 10 1903 and later grant, so that a file or folder may have any name; an earlier Windows keeps its own
   code page, and there only names within it can be used. */
/* An environment variable as such a string. Not GetEnvironmentVariableA: the length it returns can be that of the
   wide text, which cuts a UTF-8 name short. Returns the length, 0 when there is none or no room. */
static DWORD environment_text(const char *variable,char *out,size_t size) {
  WCHAR name[64],value[4096];
  if(size)out[0]=0;
  if(!MultiByteToWideChar(CP_UTF8,0,variable,-1,name,ARRAYSIZE(name)))return 0;
  DWORD n=GetEnvironmentVariableW(name,value,ARRAYSIZE(value));
  if(!n||n>=ARRAYSIZE(value))return 0;
  int bytes=WideCharToMultiByte(CP_ACP,0,value,-1,out,(int)size,NULL,NULL);
  if(bytes<=0){if(size)out[0]=0;return 0;}
  return (DWORD)bytes-1;
}
/* Startup timing: with NP_STARTUP_LOG naming a file, each step of the start appends its time in
   milliseconds since the process began (GetProcessTimes' creation time) and its name. */
static void startup_mark(const char *what) {
  char path[1024];
  if(!environment_text("NP_STARTUP_LOG",path,sizeof path))return;
  FILETIME created,exited,kernel,user,now;
  if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return;
  GetSystemTimeAsFileTime(&now);
  ULARGE_INTEGER a={.LowPart=created.dwLowDateTime,.HighPart=created.dwHighDateTime},b={.LowPart=now.dwLowDateTime,.HighPart=now.dwHighDateTime};
  FILE *log=fopen(path,"a");if(!log)return;
  fprintf(log,"%6llu ms  %s\n",(unsigned long long)((b.QuadPart-a.QuadPart)/10000),what);fclose(log);
}
static void back_remember(void);   /* The Back Label window */
static void back_follow(void);
static void back_repaint(void);
static void rotate_orientation(HWND w);
/* Rotate Orientation in a maximized window keeps it maximized and fits the other face in it: the
   other face is held by a lock that is not saved, until the window leaves the maximized state. */
static bool maximized_turn;
static HMENU np_main_menu(HWND w) {return main_menu?main_menu:GetMenu(w);}


static HWND user_stack_window, debug_window, paper_window,
    breakpoint_window, hpil_window, module_window, wand_window,
    infrared_window, thermal_window, serial_window, thermal_serial_window, trace_window, stepn_window, module_info_window, memory_edit_window;
 static bool memory_view;
 static ULONGLONG last_tick;
static ULONGLONG last_debug_refresh;
static uint64_t last_debug_stop;
static bool main_timer_active;
 static bool paused;
/* Banner shown when a calculator key is pressed while paused. */
static np_pause_notice pause_notice;
static bool pause_notice_drawn;
/* The first switch-on of a Continuous Memory model shows Error / Pr Error
   (continuous_memory.h). After a fresh start the note explains it while the
   message is shown, until a calculator key clears it or 15 s pass; a resumed
   calculator never shows the message, so never the note. */
static uint64_t cm_notice_until;
static bool cm_notice_drawn;
/* What a second window on the same calculator says (keeper_follow in
   win32_settings_ui.h), across the top like the notes above, for 15 s or until
   a calculator key. */
static char keeper_notice[400];
static uint64_t keeper_notice_until;
static bool keeper_notice_drawn, keeper_notice_new;
static void pause_notice_key(HWND w,bool calculator_key) {
  if(calculator_key&&cm_notice_until){cm_notice_until=0;InvalidateRect(w,NULL,FALSE);}
  if(calculator_key&&keeper_notice_until){keeper_notice_until=0;InvalidateRect(w,NULL,FALSE);}
  if(np_pause_notice_key(&pause_notice,paused,calculator_key,GetTickCount64()))InvalidateRect(w,NULL,FALSE);
}
static double selected_speed=1.0;
static bool turbo_f12;
static void apply_selected_speed(void) {
  bool faster = selected_speed != 0 && turbo_f12;
  if (app) np_set_speed(app, faster ? 16.0 : selected_speed);
}
enum {
  OPEN = 100,
  SAVE,
  RESTORE,
  QUIT,
  RESET,
  PAUSE,
  DEBUG,
  STEP,
  ABOUT,
  CARD_OPEN,
  CARD_NEW,
  CARD_SAVE,
  PAPER,
  PAPER_SAVE,
  PAPER_CLEAR,
  PAPER_COPY_TEXT,
  PAPER_SAVE_TEXT,
  MODULE_OPEN,
  MEMORY,
  /* IDs 119/120 and 126 belonged to File's Get and Put HP-41 User Programs and the HP-41
     Program Catalog, now Program Memory's Import, Export and Export All. */
  BREAKPOINTS = 121,
  DUMP_OPEN,
  DUMP_SAVE,
  HPIL,
  MODULE_REMOVE,
  INFRARED = 127,
  LOD_OPEN,
  LOD_SAVE,
  /* IDs 130/131 belonged to the retired standalone debugger windows. */
  DIALECT_BASE = 132,
  /* Clipboard display copies (Edit menu). */
  COPY_DISPLAY_TEXT = 140,
  COPY_DISPLAY_IMAGE = 141,
  TRACE_STEPS = 142,
  SPEED_BASE = 144,
  MODULE_PAGES = 150,
  MODULE_REPORT = 151,
  MEMORY_EDIT = 152,
  THERMAL_UDP = 153,
  PILBOX_SERIAL = 154,
  THERMAL_SERIAL = 155,
  PRINTER_MODE_BASE = 156, /* MAN, TRACE, NORM: shared API values 0..2 */
  /* Recent Calculators entries are appended dynamically using
     RECENT_BASE + index (bounded MRU of RECENT_MAX entries).  The gap
     below DIALECT_BASE keeps dialect ids stable at 132.... */
  SELECT_SKIN = 159,
  RECENT_BASE = 160,
  RECENT_MAX = 8,
  /* The Help > HP-41 Back Faceplate entry is gone; View > Back
     Faceplate (BACK_VIEW) shows the back on every model that has one. */
  MAXIMUM_SPEED = 171,
  CARD_LIBRARY = 172, SETTINGS = 173, ROTATE_ORIENTATION = 174, COPY_DISPLAY_VALUE = 175, PASTE_STACK = 176, HP41_NEW = 177,
  CARD41_READ = 178, CARD41_WRITE = 179, BACK_VIEW = 180, KEYBOARD_HELP = 181, PROGRAM_LIBRARY = 183, KEEP_PROPORTIONS = 184, ORIENTATION_LOCK = 185, STEP_MULTIPLE = 186,
  PROGRAM_MEMORY = 188, MAGNIFY_DISPLAY = 189, FIRMWARE_ITEM = 190, FACTORY_RESET = 194, CARD_LABEL = 203, CARD_RECORD = 204, USER_STACK = 205, PROGRAM_DEBUGGER = 208, DEFAULT_SIZE = 209, NUT_RAM = 210, HP75_MODULES = 196,
  /* Panamatik: File > Firmware's board settings. */
  LP_NO_SLEEP = 218, LP_GUISE = 219,
  /* View > Zoom's sizes: 0.5x, 0.75x, 1x, then every 0.5x up to the largest
     the monitor holds (np_zoom_step_list, aspect_sizing.h), rebuilt as the menu opens. */
  ZOOM_BASE = 6000, ZOOM_LAST = ZOOM_BASE + NP_ZOOM_STEPS_MAX - 1,
  /* The size shown, between two of them, grayed. */
  ZOOM_SHOWN = ZOOM_LAST + 1,
  /* View > Zoom's Zoom In and Zoom Out. */
  ZOOM_IN = 220, ZOOM_OUT = 221, COMPACT_MODE = 222,
  /* Help > Show Keyboard Mappings. */
  KEYMAP_LABELS = 223, KNOWN_BASE = 30000,
  /* Help > HP Documentation's links, rebuilt as the menu opens. */
  DOCS_BASE = 28000,
  /* File > New Window: a second Nonpareil+ process. */
  NEW_WINDOW = 225, WAND_WINDOW = 226,
  /* View > Variant entries are catalog indexes (VARIANT_BASE..),
     the default appearance last; bounded by NP_KNOWN_MAX. */
  VARIANT_BASE = 1000, VARIANT_DEFAULT = VARIANT_BASE + NP_KNOWN_MAX,
  /* View > Overlay (HP-41 only): the plain faceplate, then the
     overlay library's entries by index (overlays\overlays.xml), then Browse... */
  OVERLAY_DEFAULT = 4000, OVERLAY_BUILTIN = 4001, OVERLAY_BROWSE = 4999,
  /* View > Overlay's section for the modules plugged in: their overlays (np_overlay_module_entries) */
  OVERLAY_MODULE = 5100, OVERLAY_MODULE_MAX = 16,
  /* View > HP-75 Large Screen: np_hp75_screen_sizes (from BASE + 1), and
     the key hints */
  HP75_SCREEN_BASE = 5000, HP75_SCREEN_LAST = 5009, HP75_KEY_HINTS = 5010,
  /* Tools > HP-75 HP-IL Devices: the drives, the printer and DOSLINK */
  HP75_HPIL = 5011,
  /* Tools > Load Program... */
  HP75_LOAD = 5013,
  /* View > HP-75 Large Screen > Font: NP_HP75_FONT_ values */
  HP75_FONT_BASE = 5020, HP75_FONT_LAST = 5029,
  /* View > HP-41 Display Font: np_hp41_font_name's values */
  HP41_FONT_BASE = 5040, HP41_FONT_LAST = 5049
 };

/* The emulation speed is remembered per model, like the
   variant choice: a registry value named by the model under
   Software\NonpareilPlus\ModelSpeed. A model with no saved speed (or one
   this release no longer offers) runs at the default, 1x. The value set,
   its labels and its text form are np_ux_speed_* (win32_ux.h). */
static void speed_save(const char *model, double ratio) {
  HKEY key;
  if(!model||np_ux_speed_index(ratio)<0)return;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\ModelSpeed",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  const char *text=np_ux_speed_text(ratio);
  RegSetValueExA(key,model,0,REG_SZ,(const BYTE*)text,(DWORD)strlen(text)+1);
  RegCloseKey(key);
}
static double speed_load(const char *model) {
  HKEY key;DWORD type=0,n=32;char text[32]={0};
  if(!model||RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\ModelSpeed",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)
    return np_ux_speed_values[NP_UX_SPEED_DEFAULT];
  bool ok=RegQueryValueExA(key,model,NULL,&type,(BYTE*)text,&n)==ERROR_SUCCESS&&type==REG_SZ&&n>1&&n<sizeof text;
  RegCloseKey(key);
  return ok?np_ux_speed_parse(text):np_ux_speed_values[NP_UX_SPEED_DEFAULT];
}
/* Tick the menu the speed handlers tick, for a speed restored on open. */
static void speed_menu_sync(HWND w) {
  HMENU m=np_main_menu(w);if(!m)return;
  int index=np_ux_speed_index(selected_speed);
  if(index>=0&&index<NP_UX_SPEED_COUNT-1) {
    CheckMenuRadioItem(m,SPEED_BASE,SPEED_BASE+NP_UX_SPEED_COUNT-2,SPEED_BASE+index,MF_BYCOMMAND);
    CheckMenuItem(m,MAXIMUM_SPEED,MF_BYCOMMAND|MF_UNCHECKED);
  } else {
    for(int i=0;i<NP_UX_SPEED_COUNT-1;i++)CheckMenuItem(m,SPEED_BASE+i,MF_BYCOMMAND|MF_UNCHECKED);
    CheckMenuItem(m,MAXIMUM_SPEED,MF_BYCOMMAND|MF_CHECKED);
  }
}

static void rebuild_recent_menu(HWND w);

/* Presentation stays on the UI thread; buffers never contain simulator state. */
static HFONT ui_font,listing_font;
static HHOOK font_hook;
static bool sizing_programmatically;
static np_app *paper_app_seen;
static BOOL CALLBACK font_child(HWND w, LPARAM unused) {
  (void)unused;
  if(!SendMessage(w,WM_GETFONT,0,0)) SendMessage(w,WM_SETFONT,(WPARAM)ui_font,TRUE);
  return TRUE;
}
static LRESULT CALLBACK font_activation(int code, WPARAM wp, LPARAM lp) {
  if(code==HCBT_ACTIVATE) {
    np_theme_activate((HWND)wp);
    EnumChildWindows((HWND)wp,font_child,0);
  }
  return CallNextHookEx(font_hook,code,wp,lp);
}
/* Listings (RAM, disassembly, ROM pages, module report) use a modern
   monospace face at the system message-font size: Consolas, else Courier New. */
static HFONT create_listing_font(LONG height) {
  static const wchar_t *faces[]={L"Consolas",L"Courier New"};
  HDC dc=GetDC(NULL);HFONT result=NULL;
  for(int i=0;i<2&&!result;i++) {
    HFONT f=CreateFontW(height,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
      CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH|FF_MODERN,faces[i]);
    wchar_t face[LF_FACESIZE]={0};HGDIOBJ old=SelectObject(dc,f);GetTextFaceW(dc,LF_FACESIZE,face);SelectObject(dc,old);
    if(!_wcsicmp(face,faces[i]))result=f;else DeleteObject(f);
  }
  ReleaseDC(NULL,dc);
  return result?result:(HFONT)GetStockObject(ANSI_FIXED_FONT);
}
/* Allow GDI to substitute a scalable face with calculator glyphs
 * when Consolas is unavailable. The caller owns a successful font. */
static HFONT calculator_value_font(void) {
  LOGFONTW font = {0};
  GetObjectW(ui_font,sizeof font,&font);
  wcscpy(font.lfFaceName,L"Consolas");
  font.lfOutPrecision = OUT_TT_ONLY_PRECIS;
  font.lfPitchAndFamily = FIXED_PITCH|FF_MODERN;
  font.lfCharSet = DEFAULT_CHARSET;
  HFONT result=CreateFontIndirectW(&font);
  return result ? result : listing_font;
}
/* Listing windows: a captioned frame holding one read-only control (id 1).
   A bare top-level EDIT cannot have a caption of its own: its window text
   is both the caption and the contents. */
static LRESULT CALLBACK listing_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_SIZE){MoveWindow(GetDlgItem(w,1),0,0,LOWORD(lp),HIWORD(lp),TRUE);return 0;}
  if(msg==WM_SETFOCUS){SetFocus(GetDlgItem(w,1));return 0;}
  /* Read-only edits paint like statics (grey); a listing reads as a document. */
  if(msg==WM_CTLCOLORSTATIC){SetBkColor((HDC)wp,GetSysColor(COLOR_WINDOW));SetTextColor((HDC)wp,GetSysColor(COLOR_WINDOWTEXT));return (LRESULT)GetSysColorBrush(COLOR_WINDOW);}
  if(msg==WM_DESTROY){HWND *slot=(HWND *)GetWindowLongPtrA(w,GWLP_USERDATA);if(slot&&*slot==w)*slot=NULL;return 0;}
  return DefWindowProcA(w,msg,wp,lp);
}
/* What a restore or V41 import had to adapt (np_state_notice), e.g. a V41
   configuration whose modules were moved to keep their addresses. */
static void state_notice(HWND w,const char *title) {
  const char *text=np_state_notice();
  if(text&&text[0])MessageBoxA(w,text,title,MB_OK|MB_ICONINFORMATION);
}
/* Every Tools window gets the same frame (win32_ux.h): tool caption,
   close button only, resizable when it holds a listing. */
/* A window whose controls have fixed places is laid out for a screen at 100%, while its text is in the
   system's font, which grows with the screen's scale: at 150% the labels no longer fitted their places.
   tool_scale gives such a window and every control in it the screen's scale. It is called once, when the
   window has made its controls. */
typedef struct { HWND frame; int dpi; HFONT font; } tool_scaling;
static BOOL CALLBACK tool_scale_child(HWND child,LPARAM lp) {
  const tool_scaling *s=(const tool_scaling *)lp;RECT r,dropped;char cls[16]="";
  if(GetParent(child)!=s->frame||!GetWindowRect(child,&r))return TRUE;
  /* A drop-down list's own height is its list's. */
  GetClassNameA(child,cls,sizeof cls);
  if(!lstrcmpiA(cls,"ComboBox")&&SendMessageA(child,CB_GETDROPPEDCONTROLRECT,0,(LPARAM)&dropped)&&dropped.bottom>r.bottom)r.bottom=dropped.bottom;
  MapWindowPoints(NULL,s->frame,(POINT *)&r,2);
  MoveWindow(child,MulDiv(r.left,s->dpi,96),MulDiv(r.top,s->dpi,96),MulDiv(r.right-r.left,s->dpi,96),MulDiv(r.bottom-r.top,s->dpi,96),FALSE);
  if(s->font)SendMessageA(child,WM_SETFONT,(WPARAM)s->font,FALSE);
  return TRUE;
}
/* The program's font for a window that cannot take the screen's full scale. */
static HFONT tool_fitted_font(int dpi,int screen_dpi) {
  static HFONT font;static int made_dpi;LOGFONTW f;
  if(font&&made_dpi==dpi)return font;
  if(!GetObjectW(ui_font,sizeof f,&f))return NULL;
  f.lfHeight=MulDiv(f.lfHeight,dpi,screen_dpi);f.lfWidth=0;
  HFONT next=CreateFontIndirectW(&f);   /* an earlier size may still be in use by an open window: it stays */
  if(next){font=next;made_dpi=dpi;}
  return next;
}
static void tool_scale(HWND frame) {
  HDC dc=GetDC(NULL);tool_scaling s={frame,dc?GetDeviceCaps(dc,LOGPIXELSX):96,NULL};RECT outer,client;int screen_dpi=s.dpi;
  MONITORINFO monitor={sizeof monitor};
  if(dc)ReleaseDC(NULL,dc);
  if(!frame||!GetWindowRect(frame,&outer)||!GetClientRect(frame,&client))return;
  /* The client area the layout was made for: the window's size less a frame of a screen at 100%. */
  int frame_w=outer.right-outer.left-client.right,frame_h=outer.bottom-outer.top-client.bottom;
  int design_w=outer.right-outer.left-MulDiv(frame_w,96,s.dpi),design_h=outer.bottom-outer.top-MulDiv(frame_h,96,s.dpi);
  /* No larger than the screen has room for: a tall window (Settings) takes less than the screen's scale rather than
     have its OK button below the edge. */
  bool known=GetMonitorInfo(MonitorFromWindow(frame,MONITOR_DEFAULTTONEAREST),&monitor)!=0;
  int room_w=monitor.rcWork.right-monitor.rcWork.left-frame_w,room_h=monitor.rcWork.bottom-monitor.rcWork.top-frame_h;
  if(known&&design_w>0&&design_h>0&&room_w>0&&room_h>0) {
    if(room_w*96/design_w<s.dpi)s.dpi=room_w*96/design_w;
    if(room_h*96/design_h<s.dpi)s.dpi=room_h*96/design_h;
  }
  if(s.dpi!=screen_dpi)s.font=tool_fitted_font(s.dpi,screen_dpi);
  if(s.dpi!=96||s.font) {
    EnumChildWindows(frame,tool_scale_child,(LPARAM)&s);
    SetWindowPos(frame,NULL,0,0,MulDiv(design_w,s.dpi,96)+frame_w,MulDiv(design_h,s.dpi,96)+frame_h,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    InvalidateRect(frame,NULL,TRUE);
  }
  if(known&&GetWindowRect(frame,&outer)) {   /* and all of it on the screen */
    int x=outer.left,y=outer.top;
    if(outer.right>monitor.rcWork.right)x-=outer.right-monitor.rcWork.right;
    if(outer.bottom>monitor.rcWork.bottom)y-=outer.bottom-monitor.rcWork.bottom;
    if(x<monitor.rcWork.left)x=monitor.rcWork.left;
    if(y<monitor.rcWork.top)y=monitor.rcWork.top;
    if(x!=outer.left||y!=outer.top)SetWindowPos(frame,NULL,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
  }
}
static HWND tool_create(HWND owner,int tool,const char *cls,const char *title,int x,int y,int width,int height,DWORD extra,void *param) {
  HWND frame=CreateWindowExA(np_ux_tool_ex_style(),cls,title?title:np_ux_tools[tool].title,
    (DWORD)np_ux_tool_style(np_ux_tools[tool].frame)|extra,x,y,width,height,owner,NULL,GetModuleHandle(NULL),param);
  if(np_ux_tools[tool].frame==NP_UX_TOOL_FIXED)tool_scale(frame);
  return frame;
}
static HWND listing_open(HWND owner,HWND *slot,const char *title,int x,int y,int width,int height,bool list,DWORD extra) {
  if(IsWindow(*slot)){SetWindowTextA(*slot,title);ShowWindow(*slot,SW_SHOW);return *slot;}
  HWND frame=tool_create(owner,NP_UX_DISASSEMBLY /* any sizable listing */,"NonpareilListing",title,x,y,width,height,0,NULL);
  if(!frame)return NULL;
  SetWindowLongPtrA(frame,GWLP_USERDATA,(LONG_PTR)slot);
  RECT c;GetClientRect(frame,&c);
  HWND child=list
    ? CreateWindowExA(0,"LISTBOX","",WS_CHILD|WS_VISIBLE|LBS_NOINTEGRALHEIGHT|extra,0,0,c.right,c.bottom,frame,(HMENU)1,GetModuleHandle(NULL),NULL)
    /* Unicode EDIT: ASCII listings set via the A API convert losslessly, and
       UTF-8 text (HP-41 Unicode FAT names) can be set with SetDlgItemTextW. */
    : CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL|WS_VSCROLL|extra,0,0,c.right,c.bottom,frame,(HMENU)1,GetModuleHandle(NULL),NULL);
  SendMessage(child,WM_SETFONT,(WPARAM)listing_font,FALSE);
  *slot=frame;ShowWindow(frame,SW_SHOW);
  return frame;
}
/* Replace a listing's text only when it changed, keeping the scroll position:
   live views refresh several times a second and must stay readable. */
static void listing_text(HWND frame,const char *text) {
  HWND e=GetDlgItem(frame,1);if(!e)return;
  int n=GetWindowTextLengthA(e);size_t len=strlen(text);
  if((size_t)n==len){char *old=malloc(len+1);if(old){GetWindowTextA(e,old,(int)len+1);bool same=!strcmp(old,text);free(old);if(same)return;}}
  int first=(int)SendMessage(e,EM_GETFIRSTVISIBLELINE,0,0);
  SendMessage(e,WM_SETREDRAW,FALSE,0);SetWindowTextA(e,text);
  SendMessage(e,EM_LINESCROLL,0,first);SendMessage(e,WM_SETREDRAW,TRUE,0);InvalidateRect(e,NULL,TRUE);
}
#include "win32_cards.h"
#include "win32_programs.h"
#include "win32_program_memory.h"
/* Window sizing works in design units: a bitmap skin's pixels, or an
   adaptive face's design size (its rendered size follows the window). */
static int base_width(void){return app&&np_is_adaptive(app)?np_face_design_width(app->face):app?app->width:0;}
static int base_height(void){return app&&np_is_adaptive(app)?np_face_design_height(app->face):app?app->height:0;}
/* The scale fit_scale last sized the window to, with the client size and
   design size it produced: while both are unchanged that exact
   scale is the window's, not one measured back from the rounded client size,
   which can come out a little smaller and so shrank the window by a pixel at
   every rotation. */
static struct {double scale;LONG width,height;int base_w,base_h;} fitted;
static double current_scale(HWND w) {
  RECT r;GetClientRect(w,&r);
  if(!app || !base_width() || !base_height())return 1;
  if(fitted.scale>0&&r.right==fitted.width&&r.bottom==fitted.height&&
     base_width()==fitted.base_w&&base_height()==fitted.base_h)return fitted.scale;
  double x=(double)r.right/base_width(),y=(double)(r.bottom-np_cl_strip_height())/base_height();
  return x<y?x:y;
}
static bool same_path(const char *a,const char *b);
static const np_known_calculator *variant_entry(const np_known_calculators *catalog,const char *model);
static const char *current_pack(void) {
  for(unsigned i=0;app && i<known_calculators.count;i++) {
    const np_known_calculator *item=&known_calculators.item[i];
    if(item->pac[0] && !strcmp(item->id,app->kml->model) && same_path(item->path,current_skin))return item->pac;
  }
  return "";
}
/* Bitmap pac presets use physical source pixels. Other skins retain the
   model- and DPI-dependent design size. */
static double one_x_scale(HWND w) {
  if(app && !np_is_adaptive(app) && *current_pack())return 1;
  typedef UINT (WINAPI *window_dpi_fn)(HWND);
  window_dpi_fn window_dpi=(window_dpi_fn)(void *)GetProcAddress(GetModuleHandleA("user32.dll"),"GetDpiForWindow");
  int dpi;
  if(window_dpi)dpi=(int)window_dpi(w);
  else {
    HDC dc=GetDC(w);dpi=dc?GetDeviceCaps(dc,LOGPIXELSX):96;if(dc)ReleaseDC(w,dc);
  }
  /* 1x is measured on the whole face, so a zoom keeps its key
     size in Compact mode. */
  int whole_w=app&&np_is_adaptive(app)?np_face_whole_width(app->face):base_width();
  int whole_h=app&&np_is_adaptive(app)?np_face_whole_height(app->face):base_height();
  return np_one_x_scale(app&&app->kml?app->kml->model:NULL,whole_w,whole_h,dpi);
}
static void scale_name(char name[96],const char *pack) {
  snprintf(name,96,"%s/%s",app->kml->model,pack);
}
static double read_zoom(HKEY key,const char *name) {
  DWORD value=0,type=0,size=sizeof value;
  return RegQueryValueExA(key,name,NULL,&type,(BYTE*)&value,&size)==ERROR_SUCCESS &&
    type==REG_DWORD && size==sizeof value ? np_zoom_decode(value) : 0;
}
/* The size each model was last shown at, as a multiple of 1x, so
   that redrawing a face never changes it: HKCU\Software\NonpareilPlus\
   ModelZoom, <model>/<pack> = zoom x 10000. The earlier ModelScale values,
   multiples of the face's drawing size, are not read. */
#define ZOOM_KEY "Software\\NonpareilPlus\\ModelZoom"
static void remember_scale(HWND w) {
  if(!app || sizing_programmatically || IsIconic(w) || IsZoomed(w))return;
  orientation_remember();
  DWORD value=np_zoom_encode(current_scale(w)/one_x_scale(w));
  if(!value)return;
  HKEY key;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,ZOOM_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)==ERROR_SUCCESS) {
    char name[96];scale_name(name,current_pack());
    RegSetValueExA(key,name,0,REG_DWORD,(BYTE*)&value,sizeof(value));RegCloseKey(key);
  }
}
/* View > Default Size forgets the model's size, so it opens by the rule
   (default_scale) again, on whatever screen it is next shown. */
static void forget_scale(void) {
  HKEY key;
  if(!app || RegOpenKeyExA(HKEY_CURRENT_USER,ZOOM_KEY,0,KEY_SET_VALUE,&key)!=ERROR_SUCCESS)return;
  char name[96];scale_name(name,current_pack());RegDeleteValueA(key,name);RegCloseKey(key);
}
static void fit_scale(HWND w,double scale);
/* View > Keep Proportions for adaptive faces, on by
   default, remembered in
   HKCU\Software\NonpareilPlus\KeepProportions. */
static bool keep_proportions = true;
static void resize_adaptive_client(HWND w) {
  if (!app || !np_is_adaptive(app) || IsIconic(w)) return;
  if (maximized_turn && (!IsZoomed(w) || !np_orientation_lock(app))) {   /* the window's own shape decides again */
    if (np_orientation_lock(app) && !IsZoomed(w)) np_set_orientation_lock(app, 0);
    maximized_turn = false;
  }
  RECT client;
  GetClientRect(w, &client);
  int height = client.bottom - np_cl_strip_height();
  if ((keep_proportions || maximized_turn) && IsZoomed(w))
    np_set_render_size_fitted(app, client.right, height);
  else if (client.right > 0 && height > 0)
    np_set_render_size(app, client.right, height);
}
static void keep_proportions_load(void) {
  HKEY key;DWORD value=0,type=0,size=sizeof value;
  if(RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus",0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS) {
    if(RegQueryValueExA(key,"KeepProportions",NULL,&type,(BYTE*)&value,&size)==ERROR_SUCCESS&&type==REG_DWORD&&size==sizeof value)
      keep_proportions=value==1;
    RegCloseKey(key);
  }
}
static void keep_proportions_toggle(HWND w) {
  keep_proportions=!keep_proportions;
  HKEY key;DWORD value=keep_proportions;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)==ERROR_SUCCESS) {
    RegSetValueExA(key,"KeepProportions",0,REG_DWORD,(BYTE*)&value,sizeof value);RegCloseKey(key);
  }
  /* Turning it on brings a stretched adaptive face back to its natural
     proportions at the current (smaller) scale. */
  if (IsZoomed(w)) { resize_adaptive_client(w); InvalidateRect(w,NULL,FALSE); }
  else if(keep_proportions&&app&&np_is_adaptive(app)&&!IsIconic(w)){fit_scale(w,current_scale(w));remember_scale(w);}
}
/* 0.16: View > Lock Orientation keeps an adaptive skin in the
   orientation it shows (it used to lock the model's standard
   one) instead of turning portrait in a tall window and landscape in a wide
   one; Rotate Orientation still turns it, and the lock follows (as on
   Android). Remembered per model in
   HKCU\\Software\\NonpareilPlus\\OrientationLock (value = model, "L" or "P";
   absent = the window's shape chooses). */
static char orientation_lock_load(const char *model) {
  HKEY key;char value[4]="";DWORD type=0,size=sizeof value;
  if(!model||RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\OrientationLock",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return 0;
  if(RegQueryValueExA(key,model,NULL,&type,(BYTE*)value,&size)!=ERROR_SUCCESS||type!=REG_SZ)value[0]=0;
  RegCloseKey(key);
  return value[0]=='L'||value[0]=='P'?value[0]:0;
}
static void orientation_lock_save(const char *model,char lock) {
  HKEY key;
  if(!model||RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\OrientationLock",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  if(lock){char value[2]={lock,0};RegSetValueExA(key,model,0,REG_SZ,(const BYTE*)value,2);}
  else RegDeleteValueA(key,model);
  RegCloseKey(key);
}
/* The orientation each adaptive model with two faces was last shown in, locked or not
   (Rotate Orientation, or a window dragged to the other shape), remembered like its size
   and Compact: HKCU\\Software\\NonpareilPlus\\ShownOrientation (value = model, "L" or "P";
   absent = the model's standard one). */
static char orientation_shown_load(const char *model) {
  HKEY key;char value[4]="";DWORD type=0,size=sizeof value;
  if(!model||RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\ShownOrientation",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return 0;
  if(RegQueryValueExA(key,model,NULL,&type,(BYTE*)value,&size)!=ERROR_SUCCESS||type!=REG_SZ)value[0]=0;
  RegCloseKey(key);
  return value[0]=='L'||value[0]=='P'?value[0]:0;
}
static void orientation_shown_save(const char *model,char shown) {
  HKEY key;
  if(!model||(shown!='L'&&shown!='P')||RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\ShownOrientation",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  char value[2]={shown,0};RegSetValueExA(key,model,0,REG_SZ,(const BYTE*)value,2);
  RegCloseKey(key);
}
static void orientation_remember(void) {
  if(app&&np_is_adaptive(app)&&np_has_two_orientations(app))orientation_shown_save(app->kml->model,np_shown_orientation(app));
}
/* The opened calculator's saved lock; a locked skin starts on the locked face
   at its design size, so the window opens in that orientation. Without a lock
   it opens in the orientation it was last shown in. */
static void orientation_apply(void) {
  if(!app||!np_is_adaptive(app))return;
  char lock=orientation_lock_load(app->kml->model);
  np_set_orientation_lock(app,lock);
  if(lock)np_show_locked_face(app);
  else np_show_orientation(app,orientation_shown_load(app->kml->model));
}
/* View > Magnify Display grows the digits inside the
   display glass. Remembered per model and orientation in
   HKCU\Software\NonpareilPlus\MagnifyDisplayOrientation (value =
   "model L" or "model P", "1"; absent = off). */
static bool magnify_value(const char *model,char orientation,char *name,size_t size) {
  return model&&(orientation=='L'||orientation=='P')&&
         snprintf(name,size,"%s %c",model,orientation)<(int)size;
}
static bool magnify_load(const char *model,char orientation) {
  HKEY key;char name[80],value[4]="";DWORD type=0,size=sizeof value;
  if(!magnify_value(model,orientation,name,sizeof name)||
     RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\MagnifyDisplayOrientation",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  if(RegQueryValueExA(key,name,NULL,&type,(BYTE*)value,&size)!=ERROR_SUCCESS||type!=REG_SZ)value[0]=0;
  RegCloseKey(key);
  return value[0]=='1';
}
static void magnify_save(const char *model,char orientation,bool on) {
  HKEY key;char name[80];
  if(!magnify_value(model,orientation,name,sizeof name)||
     RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\MagnifyDisplayOrientation",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  if(on){char value[2]="1";RegSetValueExA(key,name,0,REG_SZ,(const BYTE*)value,2);}
  else RegDeleteValueA(key,name);
  RegCloseKey(key);
}
/* View > Compact Mode, remembered per model in
   HKCU\Software\NonpareilPlus\CompactMode (value = model, DWORD 1;
   absent = off). Grayed for a face without a compact view (Photo,
   Classic). */
#define COMPACT_KEY "Software\\NonpareilPlus\\CompactMode"
static bool compact_load(const char *model) {
  HKEY key;DWORD value=0,type=0,size=sizeof value;
  if(!model||RegOpenKeyExA(HKEY_CURRENT_USER,COMPACT_KEY,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  if(RegQueryValueExA(key,model,NULL,&type,(BYTE*)&value,&size)!=ERROR_SUCCESS||type!=REG_DWORD)value=0;
  RegCloseKey(key);
  return value==1;
}
static void compact_save(const char *model,bool on) {
  HKEY key;
  if(!model||RegCreateKeyExA(HKEY_CURRENT_USER,COMPACT_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  DWORD value=1;
  if(on)RegSetValueExA(key,model,0,REG_DWORD,(const BYTE*)&value,sizeof value);
  else RegDeleteValueA(key,model);
  RegCloseKey(key);
}
static void compact_menu_sync(HWND w) {
  EnableMenuItem(np_main_menu(w),COMPACT_MODE,MF_BYCOMMAND|(app&&np_has_compact(app)?MF_ENABLED:MF_GRAYED));
  CheckMenuItem(np_main_menu(w),COMPACT_MODE,MF_BYCOMMAND|(app&&np_compact(app)?MF_CHECKED:MF_UNCHECKED));
}
/* The opened calculator's saved choice, before its window is sized. */
static void keymap_labels_apply(HWND w);
static void compact_apply(HWND w) {
  if(app)np_set_compact(app,compact_load(app->kml->model));
  compact_menu_sync(w);
  keymap_labels_apply(w);
}
/* Help > Show Keyboard Mappings, the computer keys printed on
   the keys, remembered per model in HKCU\Software\NonpareilPlus\KeyboardMappings
   (value = model, DWORD 1; absent = off). Grayed but on a default face. */
#define KEYMAP_LABELS_KEY "Software\\NonpareilPlus\\KeyboardMappings"
static bool keymap_labels_load(const char *model) {
  HKEY key;DWORD value=0,type=0,size=sizeof value;
  if(!model||RegOpenKeyExA(HKEY_CURRENT_USER,KEYMAP_LABELS_KEY,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  if(RegQueryValueExA(key,model,NULL,&type,(BYTE*)&value,&size)!=ERROR_SUCCESS||type!=REG_DWORD)value=0;
  RegCloseKey(key);
  return value==1;
}
static void keymap_labels_save(const char *model,bool on) {
  HKEY key;
  if(!model||RegCreateKeyExA(HKEY_CURRENT_USER,KEYMAP_LABELS_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  DWORD value=1;
  if(on)RegSetValueExA(key,model,0,REG_DWORD,(const BYTE*)&value,sizeof value);
  else RegDeleteValueA(key,model);
  RegCloseKey(key);
}
static void keymap_labels_menu_sync(HWND w) {
  EnableMenuItem(np_main_menu(w),KEYMAP_LABELS,MF_BYCOMMAND|(app&&np_has_keymap_labels(app)?MF_ENABLED:MF_GRAYED));
  CheckMenuItem(np_main_menu(w),KEYMAP_LABELS,MF_BYCOMMAND|(app&&np_keymap_labels(app)?MF_CHECKED:MF_UNCHECKED));
}
static void keymap_labels_apply(HWND w) {
  if(app)np_set_keymap_labels(app,keymap_labels_load(app->kml->model));
  keymap_labels_menu_sync(w);
}
/* The opened calculator's saved choices (np_open built it unmagnified): each
   orientation's, the shown one's applied now. */
static void magnify_apply(HWND w) {
  if(!app)return;
  np_set_magnify_orientation(app,'L',magnify_load(app->kml->model,'L'));
  np_set_magnify_orientation(app,'P',magnify_load(app->kml->model,'P'));
  CheckMenuItem(np_main_menu(w),MAGNIFY_DISPLAY,MF_BYCOMMAND|(np_magnify(app)?MF_CHECKED:MF_UNCHECKED));
  InvalidateRect(w,NULL,FALSE);
}
/* The window's geometry for the size rules (aspect_sizing.h): the calculator
   at 1x, the frame around it (borders, a menu row, the card strip) and the
   monitor the window is on. */
typedef struct { double one, one_w, one_h; long frame_w, frame_h, work_w, work_h, screen_h; } zoom_geometry;
static zoom_geometry window_zoom_geometry(HWND w) {
  zoom_geometry g;
  MONITORINFO monitor={sizeof monitor};GetMonitorInfo(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&monitor);
  RECT frame={0,0,0,0};AdjustWindowRect(&frame,(DWORD)GetWindowLongPtr(w,GWL_STYLE),GetMenu(w)!=NULL);
  g.one=one_x_scale(w);g.one_w=base_width()*g.one;g.one_h=base_height()*g.one;
  g.frame_w=frame.right-frame.left;g.frame_h=frame.bottom-frame.top+np_cl_strip_height();
  g.work_w=monitor.rcWork.right-monitor.rcWork.left;g.work_h=monitor.rcWork.bottom-monitor.rcWork.top;
  g.screen_h=monitor.rcMonitor.bottom-monitor.rcMonitor.top;
  return g;
}
/* The largest scale at which the window fits the monitor's work area. */
static double largest_scale(HWND w) {
  zoom_geometry g=window_zoom_geometry(w);
  return g.one*np_zoom_largest(g.one_w,g.one_h,g.frame_w,g.frame_h,g.work_w,g.work_h);
}
/* The size a model opens at when it has no saved size, and View > Default
   Size: np_default_zoom, the largest of at least 1x that keeps the
   calculator within half the screen's height. */
static double default_scale(HWND w) {
  zoom_geometry g=window_zoom_geometry(w);
  return g.one*np_default_zoom(g.one_w,g.one_h,g.frame_w,g.frame_h,g.work_w,g.work_h,g.screen_h);
}
/* Gray the size items whose window would not fit the monitor's work area. */
static double zoom_steps[NP_ZOOM_STEPS_MAX];
static int zoom_step_count;
/* Help > HP Documentation for the open calculator (native/hp_docs.c): its
   manuals, then its applications books (a submenu when there are more than
   three) and Users' Library Solutions, then the books of the card in the
   reader and of the installed modules. Grayed without a calculator. */
static void docs_menu_refresh(void) {
  /* DeleteMenu destroys a submenu too. */
  while (GetMenuItemCount(docs_menu) > 0) DeleteMenu(docs_menu, 0, MF_BYPOSITION);
  docs_count = np_docs_links(app, docs_links, NP_DOCS_MAX);
  /* In the core's order: a submenu's entry comes before the links it holds. */
  HMENU subs[3] = {docs_menu, NULL, NULL};
  for (size_t i = 0; i < docs_count; i++) {
    const np_doc_link *d = &docs_links[i];
    HMENU in = d->menu >= 0 && d->menu < 3 && subs[d->menu] ? subs[d->menu] : docs_menu;
    if (d->separator) AppendMenuA(in, MF_SEPARATOR, 0, NULL);
    if (d->submenu > 0) {
      if (d->submenu < 3) {
        subs[d->submenu] = CreatePopupMenu();
        AppendMenuA(in, MF_POPUP, (UINT_PTR)subs[d->submenu], d->title);
      }
      continue;
    }
    /* & is a mnemonic marker in a menu: double it to show it. */
    char label[256]; size_t o = 0;
    for (const char *c = d->title; *c && o + 2 < sizeof label; c++) { if (*c == '&') label[o++] = '&'; label[o++] = *c; }
    label[o] = 0;
    AppendMenuA(in, MF_STRING, DOCS_BASE + (UINT)i, label);
  }
}

static HMENU zoom_popup;
/* The sizes for this calculator on this monitor. */
static void zoom_steps_update(zoom_geometry g) {
  zoom_step_count=np_zoom_step_list(app?np_zoom_largest(g.one_w,g.one_h,g.frame_w,g.frame_h,g.work_w,g.work_h):0,zoom_steps);
}
static bool zoom_step_fits(zoom_geometry g,int step) {
  return app&&step>=0&&step<zoom_step_count&&np_zoom_fits(zoom_steps[step],g.one_w,g.one_h,g.frame_w,g.frame_h,g.work_w,g.work_h);
}
/* The size Zoom In or Zoom Out goes to, from the size shown
   (any size: a dragged window lies between steps); -1 with none that fits. */
static int zoom_step_toward(HWND w,bool in) {
  if(!app)return -1;
  zoom_geometry g=window_zoom_geometry(w);
  zoom_steps_update(g);
  double zoom=current_scale(w)/one_x_scale(w);
  bool fits[NP_ZOOM_STEPS_MAX];
  for(int i=0;i<zoom_step_count;i++)fits[i]=zoom_step_fits(g,i);
  int step=in?np_zoom_step_in(zoom_steps,zoom_step_count,zoom):np_zoom_step_out_fitting(zoom_steps,fits,zoom_step_count,zoom);
  return zoom_step_fits(g,step)?step:-1;
}
/* View > Zoom's sizes, for the monitor the window is on now: rebuilt each time View opens.
   The size shown is checked, or, between two sizes (a dragged window),
   named there ("0.83x"), and checked too. Choosing it keeps the size. */
static void zoom_sizes_build(HWND w,zoom_geometry g) {
  if(!zoom_popup)return;
  for(int i=GetMenuItemCount(zoom_popup)-1;i>=0;i--) {
    UINT id=GetMenuItemID(zoom_popup,i);
    if(id>=ZOOM_BASE&&id<=ZOOM_SHOWN)DeleteMenu(zoom_popup,(UINT)i,MF_BYPOSITION);
  }
  zoom_steps_update(g);
  bool showing=app&&w;
  int before=-1,shown=showing?np_zoom_step_shown(zoom_steps,zoom_step_count,current_scale(w)/one_x_scale(w),&before):-1;
  for(int i=0;i<=zoom_step_count;i++) {
    char label[16];
    if(showing&&shown<0&&i==before) {
      np_zoom_label(label,sizeof label,current_scale(w)/one_x_scale(w));
      AppendMenuA(zoom_popup,MF_STRING|MF_CHECKED,ZOOM_SHOWN,label);
    }
    if(i==zoom_step_count)break;
    snprintf(label,sizeof label,"%gx",zoom_steps[i]);
    AppendMenuA(zoom_popup,MF_STRING|(zoom_step_fits(g,i)?MF_ENABLED:MF_GRAYED)|(i==shown?MF_CHECKED:0),ZOOM_BASE+i,label);
  }
}
static void zoom_menu_refresh(HWND w) {
  zoom_geometry g=window_zoom_geometry(w);
  zoom_sizes_build(w,g);
  EnableMenuItem(np_main_menu(w),ZOOM_IN,MF_BYCOMMAND|(zoom_step_toward(w,true)>=0?MF_ENABLED:MF_GRAYED));
  EnableMenuItem(np_main_menu(w),ZOOM_OUT,MF_BYCOMMAND|(zoom_step_toward(w,false)>=0?MF_ENABLED:MF_GRAYED));
  EnableMenuItem(np_main_menu(w),DEFAULT_SIZE,MF_BYCOMMAND|(app?MF_ENABLED:MF_GRAYED));
}
static void fit_scale(HWND w,double scale) {
  if(!app)return;
  bool automatic=scale<=0;
  if(automatic) {
    HKEY key;double zoom=0;
    if(RegOpenKeyExA(HKEY_CURRENT_USER,ZOOM_KEY,0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS) {
      char name[96];
      scale_name(name,current_pack());zoom=read_zoom(key,name);
      RegCloseKey(key);
    }
    if(zoom){double most=largest_scale(w);scale=zoom*one_x_scale(w);if(scale>most)scale=most;}
    else scale=default_scale(w);
  }
  if(scale<.1)scale=.1;
  RECT r={0,0,(LONG)(base_width()*scale+.5),(LONG)(base_height()*scale+.5)+np_cl_strip_height()};
  AdjustWindowRect(&r,(DWORD)GetWindowLongPtr(w,GWL_STYLE),GetMenu(w)!=NULL);
  sizing_programmatically=true;
  SetWindowPos(w,NULL,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER);
  /* AdjustWindowRect assumes a single menu row. Narrow portrait skins can
     wrap the menu; compensate using the actual client area after layout. */
  RECT client,outer;GetClientRect(w,&client);GetWindowRect(w,&outer);
  int desired_width=(int)(base_width()*scale+.5),desired_height=(int)(base_height()*scale+.5)+np_cl_strip_height();
  if(client.right!=desired_width || client.bottom!=desired_height)
    SetWindowPos(w,NULL,0,0,outer.right-outer.left+desired_width-client.right,
      outer.bottom-outer.top+desired_height-client.bottom,SWP_NOMOVE|SWP_NOZORDER);
  sizing_programmatically=false;
  GetClientRect(w,&client);
  fitted.scale=scale;fitted.width=client.right;fitted.height=client.bottom;
  fitted.base_w=base_width();fitted.base_h=base_height();
  /* SetWindowPos sends no WM_SIZE when the size is unchanged. */
  resize_adaptive_client(w);
  shape_window(w);InvalidateRect(w,NULL,FALSE);UpdateWindow(w);
}
/* Snapshot the static menus, keeping popup handles alive when hidden. */
typedef struct { HMENU menu; MENUITEMINFOA info; char text[160]; } menu_entry;
static menu_entry conditional[100];static unsigned conditional_count;
static HMENU capability_menus[2], printer_mode_popup, hp75_screen_popup, hp41_font_popup;
static unsigned last_capabilities=~0u;
static void capture_capability_menus(HMENU file, HMENU tools) {
  capability_menus[0]=file; capability_menus[1]=tools;
  for(unsigned j=0;j<2;j++) {
    HMENU m=capability_menus[j];
    for(int i=0;i<GetMenuItemCount(m)&&conditional_count<100;i++) {
      menu_entry *e=&conditional[conditional_count++];e->menu=m;
      e->info.cbSize=sizeof(e->info);e->info.fMask=MIIM_FTYPE|MIIM_ID|MIIM_SUBMENU|MIIM_STRING|MIIM_STATE;
      e->info.dwTypeData=e->text;e->info.cch=sizeof(e->text);
      GetMenuItemInfoA(m,i,TRUE,&e->info);
    }
  }
}
static bool menu_capable(UINT id,HMENU sub,unsigned cap) {
  bool hp41=cap&NP_CAP_HP41,card=cap&NP_CAP_CARD,printer=cap&NP_CAP_PRINTER;
  if(sub && sub==printer_mode_popup)return cap&NP_CAP_PRINTER82143;
  switch(id) {
  case LOD_OPEN:case LOD_SAVE:
  case DUMP_OPEN:case DUMP_SAVE:case MODULE_OPEN:case MODULE_REMOVE:
  case MODULE_PAGES:case MODULE_REPORT:case MEMORY_EDIT:case HP41_NEW:
  case CARD41_READ:case CARD41_WRITE:return hp41;   /* 147: the 82104A items, 41 series only; On every 41 */
  case PROGRAM_DEBUGGER:
  case PROGRAM_MEMORY:return cap&NP_CAP_PROGRAM_MEMORY;
  case PROGRAM_LIBRARY:return cap&NP_CAP_PROGRAM_LIBRARY;
  case WAND_WINDOW:return cap&NP_CAP_HP41_WAND;
  case NUT_RAM:return cap&NP_CAP_NUT_RAM;
  case HP75_MODULES:case HP75_HPIL:case HP75_LOAD:return cap&NP_CAP_HP75;
  /* The HP-75C has no RPN stack. */
  case USER_STACK:return !(cap&NP_CAP_HP75);
  case HPIL:case PILBOX_SERIAL:return cap&NP_CAP_HPIL;
  case INFRARED:return cap&NP_CAP_INFRARED;
  case THERMAL_UDP:case THERMAL_SERIAL:return cap&NP_CAP_PRINTER82143;
  case MEMORY:return cap&NP_CAP_MEMORY;
  case CARD_LIBRARY:return card || hp41;
  case CARD_OPEN:case CARD_NEW:case CARD_LABEL:case CARD_RECORD:case CARD_SAVE:return card;
  case PAPER:case PAPER_SAVE:case PAPER_CLEAR:case PAPER_COPY_TEXT:case PAPER_SAVE_TEXT:return printer;
  default:return true;
  }
}
/* Hidden items must not leave leading, trailing or doubled separators. */
static void normalize_separators(HMENU m) {
  int n=GetMenuItemCount(m);if(n<=0||n>256)return;
  bool separator[256],remove[256];
  /* Not GetMenuState: for a popup its high byte is the item count, which
     overlaps MF_SEPARATOR once a submenu has eight or more items. */
  for(int i=0;i<n;i++){MENUITEMINFOA info={sizeof info};info.fMask=MIIM_FTYPE;
    separator[i]=GetMenuItemInfoA(m,(UINT)i,TRUE,&info)&&(info.fType&MFT_SEPARATOR);}
  np_menu_separator_plan(separator,(size_t)n,remove);
  for(int i=n-1;i>=0;i--)if(remove[i])RemoveMenu(m,(UINT)i,MF_BYPOSITION);
}
/* With no calculator open, the commands that act on one
   are grayed rather than doing nothing (File > Open Calculator opens one). Set when a
   calculator opens or closes, so the state is right before any menu shows, and again
   on WM_INITMENUPOPUP. */
static void calculator_menus(HWND w) {
  static const UINT need_calculator[]={SAVE,RESTORE,PAUSE,RESET,FACTORY_RESET,
    COPY_DISPLAY_VALUE,COPY_DISPLAY_TEXT,COPY_DISPLAY_IMAGE,PASTE_STACK,USER_STACK,DEBUG,
    KEYBOARD_HELP};   /* Help > Keyboard describes the open calculator's keys */
  HMENU top=np_main_menu(w);
  UINT state=MF_BYCOMMAND|(app?MF_ENABLED:MF_GRAYED);
  for(unsigned i=0;i<sizeof need_calculator/sizeof need_calculator[0];i++)
    EnableMenuItem(top,need_calculator[i],state);
  /* Select Skin, Emulation speed and Zoom are submenus: found by handle, wherever they are. */
  for(int m=0;top&&m<GetMenuItemCount(top);m++) {
    HMENU parent=GetSubMenu(top,m);
    for(int i=0;parent&&i<GetMenuItemCount(parent);i++) {
      HMENU sub=GetSubMenu(parent,i);
      if(sub&&(sub==skin_menu||sub==speed_menu||sub==zoom_popup))EnableMenuItem(parent,(UINT)i,MF_BYPOSITION|(app?MF_ENABLED:MF_GRAYED));
    }
  }
}
static void capabilities_menu(HWND w) {
  unsigned cap=np_capabilities(app);
  if (wand_window && !(cap & NP_CAP_HP41_WAND)) DestroyWindow(wand_window);
  np_pl_sync(cap);
  if (np_pm.window && app && strcmp(np_pm.model, np_pm_model()))
    np_pm_refresh(false);
  else if (np_pm.window && app && app->programs_read != np_pm.programs_read)
    np_pm_memory_changed();
  static int had_calculator=-1;
  if(had_calculator!=(app!=NULL)){had_calculator=app!=NULL;calculator_menus(w);}
  /* The HP-41's display lettering, after Variant, while an HP-41 is open. */
  int font_at=-1;
  for(int i=0;i<GetMenuItemCount(view_menu);i++)if(GetSubMenu(view_menu,i)==hp41_font_popup)font_at=i;
  if(np_hp41_font_applies(app)&&font_at<0)
    {AppendMenuA(view_menu,MF_POPUP,(UINT_PTR)hp41_font_popup,"HP-41 Display Font");DrawMenuBar(w);}
  else if(!np_hp41_font_applies(app)&&font_at>=0)RemoveMenu(view_menu,(UINT)font_at,MF_BYPOSITION);
  if(!conditional_count || cap==last_capabilities)return;
  last_capabilities=cap;
  for(unsigned j=0;j<2;j++)while(GetMenuItemCount(capability_menus[j])>0)
    RemoveMenu(capability_menus[j],0,MF_BYPOSITION);
  for(unsigned i=0;i<conditional_count;i++) {
    menu_entry *e=&conditional[i];
    if(menu_capable(e->info.wID,e->info.hSubMenu,cap)) {
      MENUITEMINFOA info=e->info;info.dwTypeData=e->text;
      InsertMenuItemA(e->menu,GetMenuItemCount(e->menu),TRUE,&info);
    }
  }
  for(unsigned j=0;j<2;j++)normalize_separators(capability_menus[j]);
  /* HP-75 Large Screen is the last item of View, after
     Variant (and Overlay), while a Large Screen face is open. */
  int large_at=-1;
  for(int i=0;i<GetMenuItemCount(view_menu);i++)if(GetSubMenu(view_menu,i)==hp75_screen_popup)large_at=i;
  if((cap&NP_CAP_HP75_LARGE_SCREEN)&&large_at<0)
    AppendMenuA(view_menu,MF_POPUP,(UINT_PTR)hp75_screen_popup,"HP-75 Large Screen");
  else if(!(cap&NP_CAP_HP75_LARGE_SCREEN)&&large_at>=0)RemoveMenu(view_menu,(UINT)large_at,MF_BYPOSITION);
  rebuild_recent_menu(w);DrawMenuBar(w);
}
/* Paint a whole frame offscreen, then expose it with one BitBlt. */
static HDC begin_buffer(HDC target,RECT r,HBITMAP *bitmap,HGDIOBJ *old) {
  if(r.right<=0 || r.bottom<=0)return NULL;
  HDC dc=CreateCompatibleDC(target);if(!dc)return NULL;
  *bitmap=CreateCompatibleBitmap(target,r.right,r.bottom);
  if(!*bitmap){DeleteDC(dc);return NULL;}
  *old=SelectObject(dc,*bitmap);return dc;
}
static void end_buffer(HDC target,HDC buffer,RECT r,HBITMAP bitmap,HGDIOBJ old) {
  BitBlt(target,0,0,r.right,r.bottom,buffer,0,0,SRCCOPY);
  SelectObject(buffer,old);DeleteObject(bitmap);DeleteDC(buffer);
}
static const char hp65_card_open_filter[] =
    "HP-65 program card (*.prog; *.txt; *.dat)\0*.prog;*.txt;*.dat\0"
    "Magnetic card (*.xml)\0*.xml\0All files\0*.*\0\0";
static const char *card_open_filter(void) {
  return app && app->kml && strcmp(app->kml->model, "65") == 0
             ? hp65_card_open_filter
             : "Magnetic card (*.xml)\0*.xml\0All files\0*.*\0\0";
}
static bool card_returned(void) {
  return app && app->card && !app->card_busy;
}
static const char *card_save_filter(void) {
  return app && app->kml && strcmp(app->kml->model, "65") == 0
             ? "HP-65 program card (*.prog)\0*.prog\0\0"
             : "Magnetic card (*.xml)\0*.xml\0\0";
}
/* A tool window's question or file dialog leaves the main window usable, so another calculator may be open when it is
   answered. The answer was about the one before it: it counts as a cancelled question then. */
static int ask_calculator(HWND w, const char *text, const char *title, UINT flags) {
  const unsigned asked = calculator_number;
  int answer = MessageBoxA(w, text, title, flags);
  return asked == calculator_number ? answer : IDCANCEL;
}
static const char *choose_title;   /* of the next file dialog; NULL: the system's */
static bool choose(HWND w, char *path, bool save, const char *filter) {
  OPENFILENAMEA o = {0};
  o.lpstrTitle = choose_title;
  choose_title = NULL;
  o.lStructSize = sizeof o;
  o.hwndOwner = w;
  o.lpstrFilter = filter;
  o.lpstrFile = path;
  o.nMaxFile = 4096;
  o.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
            (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
  /* The first listed filter's extension is the default for typed names. */
  const char *extensions[] = {"nst", "xml", "pbm", "raw", "d41", "lod",
                               "prog", "txt", "dat", "png", "nov"};
  for (unsigned i = 0; i < sizeof extensions / sizeof extensions[0]; i++) {
    char pattern[12];
    snprintf(pattern, sizeof pattern, "*.%s", extensions[i]);
    if (strstr(filter, pattern))
      o.lpstrDefExt = extensions[i];
  }
  /* Wine checks OFN_FILEMUSTEXIST before adding .prog. Check the resulting
     filename here instead, before Insert Card can change anything. */
  bool program_card = !save && filter == hp65_card_open_filter;
  if (program_card) {
    o.lpstrDefExt = "prog";
    o.Flags &= ~OFN_FILEMUSTEXIST;
  }
  const unsigned asked = calculator_number;
  if (!(save ? GetSaveFileNameA(&o) : GetOpenFileNameA(&o)) || asked != calculator_number)
    return false;
  if (program_card) {
    DWORD attributes = GetFileAttributesA(path);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
      MessageBoxA(w, "Cannot find the card file. Check the name and try again.", "Insert Card", MB_ICONERROR);
      return false;
    }
  }
  return true;
}
/* File > Save State As, and Save in the question at close. path: the name offered, may be "". False: not saved. */
static bool state_save_as(HWND w,char *path) {
  if(!choose(w,path,true,"Nonpareil state (*.nst)\0*.nst\0\0"))return false;
  np_release(app);
  if(!np_state_save(app,path)) {
    MessageBoxA(w,"Cannot save state. Check the path and free space. The previous state file has been preserved.","Save state",MB_ICONERROR);
    return false;
  }
  autosave_touched|=np_changed(app);
  np_set_saved(app);front_file_is(path);
  state_remember(app->kml->model,path);
  return true;
}
/* ----- View > Overlay --------------------------------
   Keyboard overlays relabel the faceplate round the keys (native/overlay.h,
   doc/native/overlay-format.md). They are files: overlays\overlays.xml beside nonpareil.exe
   lists them, a family per keyboard. The submenu lists the
   open calculator's overlays, built again when another calculator opens, and is in the View
   menu only while a calculator with overlays (an HP-41, an HP-15C) is open. */
static char overlay_index_error[512];
static void overlay_library_load(void) {
  char path[4096];
  DWORD n=GetModuleFileNameA(NULL,path,sizeof path);
  char *slash=n&&n<sizeof path?strrchr(path,'\\'):NULL;
  if(!slash||(size_t)(slash-path)+sizeof "\\overlays\\overlays.xml">sizeof path)return;
  strcpy(slash,"\\overlays\\overlays.xml");
  if(GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES){snprintf(overlay_index_error,sizeof overlay_index_error,"No overlays\\overlays.xml beside nonpareil.exe");return;}
  np_overlay_library_open(path,overlay_index_error,sizeof overlay_index_error);
}
/* The overlays for the calculator open: its keyboard's family, its model. */
static char overlay_menu_fits[OVERLAY_BROWSE-OVERLAY_BUILTIN+1];
static size_t overlay_menu_count(void) {
  size_t count=np_overlay_count();
  return count>OVERLAY_BROWSE-OVERLAY_BUILTIN?OVERLAY_BROWSE-OVERLAY_BUILTIN:count;
}
/* The overlays made for the HP-41 modules plugged in, as the menu lists them (library indexes). */
static int overlay_module_items[OVERLAY_MODULE_MAX];
static size_t overlay_module_count;
static size_t overlay_module_entries(int *items) {
  return app?np_overlay_module_entries(app,items,OVERLAY_MODULE_MAX):0;
}
static void overlay_menu_build(void) {
  overlay_menu=CreatePopupMenu();
  AppendMenuA(overlay_menu,MF_STRING,OVERLAY_DEFAULT,"&Default");
  size_t count=overlay_menu_count();
  for(size_t i=0;i<count;i++)overlay_menu_fits[i]=app&&np_overlay_entry_fits(app,i)?'y':'n';
  overlay_menu_fits[count]=0;
  bool grouped=np_overlay_menu_grouped(app);
  for(size_t i=0;i<count;i++)
    if((!grouped||!np_overlay_entry_at(i)->group)&&overlay_menu_fits[i]=='y')AppendMenuA(overlay_menu,MF_STRING,OVERLAY_BUILTIN+(UINT)i,np_overlay_entry_at(i)->name);
  for(size_t g=0;grouped&&g<np_overlay_group_count();g++) {
    if(!app||!np_overlay_group_fits(app,g))continue;
    HMENU sub=CreatePopupMenu();unsigned n=0;
    for(size_t i=0;i<count;i++)
      if(overlay_menu_fits[i]=='y'&&np_overlay_entry_at(i)->group&&!strcmp(np_overlay_entry_at(i)->group,np_overlay_group_name(g))){AppendMenuA(sub,MF_STRING,OVERLAY_BUILTIN+(UINT)i,np_overlay_entry_at(i)->name);n++;}
    if(n)AppendMenuA(overlay_menu,MF_POPUP,(UINT_PTR)sub,np_overlay_group_name(g));else DestroyMenu(sub);
  }
  /* The plugged-in modules' overlays, at the top level, in a section of their own before Browse... */
  overlay_module_count=overlay_module_entries(overlay_module_items);
  if(overlay_module_count)AppendMenuA(overlay_menu,MF_SEPARATOR,0,NULL);
  for(size_t k=0;k<overlay_module_count;k++)
    AppendMenuA(overlay_menu,MF_STRING,OVERLAY_MODULE+(UINT)k,np_overlay_entry_at((size_t)overlay_module_items[k])->name);
  /* A missing or broken index leaves Default and Browse...; the reason shows, grayed. */
  if(*overlay_index_error)AppendMenuA(overlay_menu,MF_STRING|MF_GRAYED,0,overlay_index_error);
  AppendMenuA(overlay_menu,MF_SEPARATOR,0,NULL);
  AppendMenuA(overlay_menu,MF_STRING,OVERLAY_BROWSE,"&Browse...");
}
/* Show the submenu while a calculator with overlays is open (an HP-41, an HP-15C), and tick the overlay in use. */
static void overlay_menu_sync(void) {
  bool want=app&&np_overlay_available(app);
  if(want) {   /* another calculator, another list: built again */
    size_t count=overlay_menu_count();bool same=strlen(overlay_menu_fits)==count;
    for(size_t i=0;same&&i<count;i++)same=overlay_menu_fits[i]==(np_overlay_entry_fits(app,i)?'y':'n');
    int items[OVERLAY_MODULE_MAX];size_t modules=overlay_module_entries(items);   /* modules plugged in or out */
    same=same&&modules==overlay_module_count&&!memcmp(items,overlay_module_items,modules*sizeof *items);
    if(!same) {
      if(overlay_menu_shown)
        for(int i=GetMenuItemCount(view_menu)-1;i>=0;i--)if(GetSubMenu(view_menu,i)==overlay_menu)RemoveMenu(view_menu,(UINT)i,MF_BYPOSITION);
      overlay_menu_shown=false;
      DestroyMenu(overlay_menu);
      overlay_menu_build();
    }
  }
  if(want&&!overlay_menu_shown) {
    int at=0,n=GetMenuItemCount(view_menu);
    for(int i=0;i<n;i++)if(GetMenuItemID(view_menu,i)==BACK_VIEW)at=i+1;
    /* Variant follows Back Faceplate; Overlay joins after it. */
    for(int i=at;i<n;i++){HMENU sub=GetSubMenu(view_menu,i);if(sub&&sub!=overlay_menu&&sub!=hp75_screen_popup&&sub!=hp41_font_popup)at=i+1;else break;}
    InsertMenuA(view_menu,(UINT)at,MF_BYPOSITION|MF_POPUP,(UINT_PTR)overlay_menu,"&Overlay");
    overlay_menu_shown=true;
  } else if(!want&&overlay_menu_shown) {
    for(int i=GetMenuItemCount(view_menu)-1;i>=0;i--)if(GetSubMenu(view_menu,i)==overlay_menu)RemoveMenu(view_menu,(UINT)i,MF_BYPOSITION);
    overlay_menu_shown=false;
  }
  if(!want)return;
  int choice=np_overlay_choice(app);bool adaptive=np_is_adaptive(app);
  CheckMenuItem(overlay_menu,OVERLAY_DEFAULT,MF_BYCOMMAND|(choice==-1?MF_CHECKED:MF_UNCHECKED));
  for(size_t i=0;i<np_overlay_count()&&i<OVERLAY_BROWSE-OVERLAY_BUILTIN;i++)
    CheckMenuItem(overlay_menu,OVERLAY_BUILTIN+(UINT)i,MF_BYCOMMAND|(choice==(int)i?MF_CHECKED:MF_UNCHECKED));
  for(size_t k=0;k<overlay_module_count;k++)
    CheckMenuItem(overlay_menu,OVERLAY_MODULE+(UINT)k,MF_BYCOMMAND|(choice==overlay_module_items[k]?MF_CHECKED:MF_UNCHECKED));
  /* The skins of Eric Smith's with bitmap faces have no faceplate to relabel. */
  for(int i=0;i<GetMenuItemCount(view_menu);i++)
    if(GetSubMenu(view_menu,i)==overlay_menu)EnableMenuItem(view_menu,(UINT)i,MF_BYPOSITION|(adaptive?MF_ENABLED:MF_GRAYED));
}
static void overlay_failed(HWND w,const char *error) {
  MessageBoxA(w,error&&*error?error:"This overlay cannot be shown.","Overlay",MB_OK|MB_ICONERROR);
}
static void overlay_choose(HWND w,int index) {
  char error[512]={0};
  if(!app||!np_overlay_choose(app,index,error,sizeof error)){overlay_failed(w,error);return;}
  InvalidateRect(w,NULL,FALSE);
}
static void overlay_browse(HWND w) {
  char path[4096]={0},error[512]={0};
  if(!app||!choose(w,path,false,"Keyboard overlay (*.nov)\0*.nov\0All files\0*.*\0\0"))return;
  FILE *f=fopen(path,"rb");
  if(!f){overlay_failed(w,"Cannot open that file.");return;}
  fseek(f,0,SEEK_END);long length=ftell(f);fseek(f,0,SEEK_SET);
  char *text=length>=0&&length<=(8L<<20)?malloc((size_t)length+1):NULL;
  if(!text||fread(text,1,(size_t)length,f)!=(size_t)length){fclose(f);free(text);overlay_failed(w,"Cannot read that file (an overlay is at most 8 MB of text).");return;}
  fclose(f);text[length]=0;
  if(!np_overlay_choose_text(app,text,(size_t)length,error,sizeof error))overlay_failed(w,error);
  else InvalidateRect(w,NULL,FALSE);
  free(text);
}
static LRESULT CALLBACK traceproc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  switch(msg) {
  case WM_CREATE: {
    HINSTANCE h=GetModuleHandle(NULL);
    /* ids 10..14: NP_TRACE bits 0..4; 15: append; 16: V41 "Opcode" (bit 5). */
    const char *names[]={"CPU registers","Clock registers","IR registers","Octal addresses","HP-IL frames","Append to file","Opcode (numeric)","Module labels"};
    for(int i=0;i<8;i++)CreateWindowA("BUTTON",names[i],WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,12+(i%2)*225,12+(i/2)*30,220,25,w,(HMENU)(INT_PTR)(10+i),h,0);
    CheckDlgButton(w,16,BST_CHECKED);
    CreateWindowA("STATIC","ROM range (hex)",WS_CHILD|WS_VISIBLE,12,140,119,22,w,NULL,h,0);
    CreateWindowA("EDIT","0000",WS_CHILD|WS_VISIBLE|WS_BORDER,136,137,60,24,w,(HMENU)20,h,0);
    CreateWindowA("STATIC","to",WS_CHILD|WS_VISIBLE,202,140,24,22,w,NULL,h,0);
    CreateWindowA("EDIT","FFFF",WS_CHILD|WS_VISIBLE|WS_BORDER,228,137,60,24,w,(HMENU)21,h,0);
    CreateWindowA("STATIC","Bank",WS_CHILD|WS_VISIBLE,310,140,42,22,w,NULL,h,0);
    HWND banks=CreateWindowA("COMBOBOX","",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,355,136,80,140,w,(HMENU)22,h,0);
    const char *choices[]={"All","1","2","3","4"};
    for(int i=0;i<5;i++)SendMessageA(banks,CB_ADDSTRING,0,(LPARAM)choices[i]);
    SendMessage(banks,CB_SETCURSEL,0,0);
    CreateWindowA("BUTTON","Start trace...",WS_CHILD|WS_VISIBLE,12,177,140,28,w,(HMENU)3,h,0);
    CreateWindowA("BUTTON","Stop trace",WS_CHILD|WS_VISIBLE,165,177,120,28,w,(HMENU)4,h,0);
    CreateWindowA("STATIC","Trace inactive (64 MiB limit per session)",WS_CHILD|WS_VISIBLE,12,214,440,45,w,(HMENU)5,h,0);
    SetTimer(w,1,500,NULL);return 0;
  }
  case WM_TIMER:
    if (IsWindowVisible(w)) {
      char old[192]; GetDlgItemTextA(w,5,old,sizeof old);
      const char *current = np_trace_status(app);
      if (strcmp(old,current)) SetDlgItemTextA(w,5,current);
    }
    return 0;
  case WM_COMMAND:
    if(!app)return 0;
    if(LOWORD(wp)==3) {
      char path[4096]="";bool append=IsDlgButtonChecked(w,15)==BST_CHECKED;
      /* Append uses an open dialog so an existing file is selected without
         an incorrect overwrite confirmation. New uses the save dialog. */
      char lo[32],hi[32];
      GetDlgItemTextA(w,20,lo,sizeof lo);GetDlgItemTextA(w,21,hi,sizeof hi);
      if(!*lo || !*hi || strlen(lo)>4 || strlen(hi)>4 ||
         strspn(lo,"0123456789abcdefABCDEF")!=strlen(lo) || strspn(hi,"0123456789abcdefABCDEF")!=strlen(hi) ||
         strtoul(lo,NULL,16)>strtoul(hi,NULL,16)){
        MessageBoxA(w,"Enter an inclusive hex range from 0000 to FFFF.","Instruction trace",MB_OK|MB_ICONINFORMATION);
        return 0;
      }
      int selected=(int)SendDlgItemMessage(w,22,CB_GETCURSEL,0,0);
      int bank=selected>0?selected-1:SIM_BP_ANY_BANK;
      if(choose(w,path,!append,"Trace text (*.txt)\0*.txt\0All files\0*.*\0\0")) {
        unsigned flags=0;for(int i=0;i<5;i++)if(IsDlgButtonChecked(w,10+i)==BST_CHECKED)flags|=1u<<i;
        if(IsDlgButtonChecked(w,16)==BST_CHECKED)flags|=NP_TRACE_OPCODE;
        if(IsDlgButtonChecked(w,17)==BST_CHECKED)flags|=NP_TRACE_LABELS;
        if(!np_trace_start_filtered(app,path,append,flags,64u*1024u*1024u,bank,strtoul(lo,NULL,16),strtoul(hi,NULL,16)))MessageBoxA(w,"Cannot start trace. Stop any active trace and check the destination.","Trace",MB_OK|MB_ICONERROR);
        else for(int id=20;id<=21;id++)SendDlgItemMessage(w,id,EM_SETMODIFY,FALSE,0);
      }
    } else if(LOWORD(wp)==4)np_trace_stop(app);
    return 0;
  case WM_CLOSE:ShowWindow(w,SW_HIDE);return 0;
  case WM_DESTROY:KillTimer(w,1);return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}
/* Android's "Step multiple instructions" on Windows too — a count
   prompt (default 100) that runs np_debug_steps and reports how many ran. */
static LRESULT CALLBACK stepnproc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  switch(msg) {
  case WM_CREATE: {
    HINSTANCE h=GetModuleHandle(NULL);
    CreateWindowA("STATIC","Instructions (1-100000):",WS_CHILD|WS_VISIBLE,12,14,190,22,w,0,h,0);
    CreateWindowA("EDIT","100",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_NUMBER,210,12,90,24,w,(HMENU)1,h,0);
    CreateWindowA("BUTTON","Step",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,315,10,90,26,w,(HMENU)2,h,0);
    CreateWindowA("STATIC","",WS_CHILD|WS_VISIBLE,12,48,390,22,w,(HMENU)3,h,0);
    return 0;
  }
  case WM_COMMAND:
    if(!app)return 0;
    if(LOWORD(wp)==2) {
      char text[32],*end;GetDlgItemTextA(w,1,text,sizeof text);
      unsigned long n=strtoul(text,&end,10);
      if(!*text||*end||n<1||n>100000){MessageBoxA(w,"Enter 1 through 100000 instructions.","Step count",MB_OK);return 0;}
      SendDlgItemMessage(w,1,EM_SETMODIFY,FALSE,0);
      unsigned done=np_debug_steps(app,(unsigned)n);paused=true;debug_refresh();
      char result[80];snprintf(result,sizeof result,"Stepped %u instruction(s); paused",done);
      SetDlgItemTextA(w,3,result);
      CheckMenuItem(np_main_menu(GetWindow(w,GW_OWNER)),PAUSE,MF_BYCOMMAND|MF_CHECKED);
    }
    return 0;
  case WM_CLOSE:ShowWindow(w,SW_HIDE);return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}

static bool load(HWND w, const char *path);
static void recent_touch(const char *path);
static void rebuild_recent_menu(HWND w);
/* Title-bar and taskbar icons for the running model, always rendered from
   that model's DEFAULT prepared skin (calculators/<model>/<model>.kml),
   never from a rotated or custom skin. With no calculator, or no default
   skin for the model, the class icon (the executable's icon)
   shows instead. Sizes follow the system metrics (32/16 at 100%, 48/24 at
   150%). */
static HICON model_icon_big,model_icon_small;static char model_icon_id[64];
static HICON icon_from_face(const uint32_t *face,int width,int height,int size) {
  if(size<16)size=16;if(size>256)size=256;
  uint32_t *argb=malloc((size_t)size*size*sizeof *argb);HICON icon=NULL;
  size_t n=np_icon_dib(argb,size,NULL,0);uint8_t *dib=n?malloc(n):NULL;
  if(argb&&dib&&np_icon_fit(face,width,height,size,argb)&&np_icon_dib(argb,size,dib,n)==n)
    icon=CreateIconFromResourceEx(dib,(DWORD)n,TRUE,0x00030000,size,size,LR_DEFAULTCOLOR);
  free(dib);free(argb);return icon;
}
static bool same_path(const char *a,const char *b) {
  char x[4096],y[4096];
  if(!GetFullPathNameA(a,sizeof x,x,NULL)||!GetFullPathNameA(b,sizeof y,y,NULL))return false;
  for(char *p=x;*p;p++)if(*p=='/')*p='\\';
  for(char *p=y;*p;p++)if(*p=='/')*p='\\';
  return !_stricmp(x,y);
}
static void model_icons(HWND w) {
  const char *model=app&&app->kml&&app->kml->model?app->kml->model:"";
  if(!strcmp(model,model_icon_id))return;
  snprintf(model_icon_id,sizeof model_icon_id,"%s",model);
  HICON big=NULL,small=NULL;char path[4096];
  /* The icon from the model's default face (its adaptive face). */
  const np_known_calculator *face=*model?np_known_find(&known_calculators,model):NULL;
  if(face&&!strcmp(face->id,model)&&snprintf(path,sizeof path,"%s",face->path)<(int)sizeof path&&np_known_file(path)) {
    np_app *source=same_path(path,current_skin)?app:np_open(path);
    if(source&&np_render(source)&&!strcmp(source->kml->model,model)) {
      big=icon_from_face(source->pixels,source->width,source->height,GetSystemMetrics(SM_CXICON));
      small=icon_from_face(source->pixels,source->width,source->height,GetSystemMetrics(SM_CXSMICON));
    }
    if(source&&source!=app)np_close(source);
  }
  /* NULL reverts to the class icon. */
  SendMessage(w,WM_SETICON,ICON_BIG,(LPARAM)big);SendMessage(w,WM_SETICON,ICON_SMALL,(LPARAM)small);
  if(model_icon_big)DestroyIcon(model_icon_big);
  if(model_icon_small)DestroyIcon(model_icon_small);
  model_icon_big=big;model_icon_small=small;
}
/* 0.16, Windows' half of "Load skin...": a KML from outside the
   package (an old Nonpareil release skin, an upstream one) has no ROM beside
   it. File > Open then runs the model's shipped calculator with that skin
   (np_known_rom: the .ncd beside the model's default face). */
static bool shipped_rom(const char *path,char *rom,size_t size) {
  np_skin_info info;char error[256];
  return np_skin_preflight(path,&info,error,sizeof error)&&np_known_rom(&known_calculators,info.model,rom,size);
}
static bool load(HWND w, const char *path) { return tools_may_go(w)&&load_state(w,path,NULL,NULL,false,NULL); }
/* With a state file, the calculator takes the place of the one in front only once it holds that state. */
static bool load_state(HWND w,const char *path,const char *state,const char *original,bool saved,bool *resumed) {
  /* Open State already asked about changes. Resume has a copy so its original
     filename remains available for finding modules beside the saved state. */
  const bool opening=state&&!original;
  clipboard_cancel(w,false);
  np_app *next = np_open(path);
  if(!next){char rom[4096];if(shipped_rom(path,rom,sizeof rom))next=np_open_rom(path,rom);}
  if (!next) {
    MessageBoxA(w,
                np_open_error(),
                "Nonpareil+", MB_ICONERROR);
    return false;
  }
  np_known_firmware_faces(&known_calculators,next);
  char notice[1024]="";
  if(state) {
    bool ok=np_state_restore_copy(next,state,original?original:state);
    snprintf(notice,sizeof notice,"%s",np_state_notice());
    if(!ok) {
      np_close(next);
      if(original&&resumed){
        // Only Choose Calculator and Recent try an automatic recovery.
        // A failed restore may have touched the candidate. Start over with
        // a clean instance and leave the saved file for autosave_write to keep.
        const unsigned before=calculator_number;
        *resumed=false;
        char message[1200];
        snprintf(message,sizeof message,"Cannot restore the saved state. %s\n\n"
                 "The file will be kept. A new calculator will start instead.",
                 *notice?notice:"Check the calculator model, file and module paths.");
        MessageBoxA(w,message,"Choose Calculator",MB_OK|MB_ICONWARNING);
        return before==calculator_number && load_state(w,path,NULL,NULL,saved,NULL);
      }
      MessageBoxA(w,*notice?notice:"Cannot restore this state. Check the calculator model, file and module paths.",
                  "Restore state",MB_OK|MB_ICONERROR);
      return false;
    }
    np_set_saved(next);
  }
  if((!saved&&!autosave_checkpoint(w,true))||(!opening&&!changes_may_go(w,false))||!paper_may_go(w)){
    np_close(next);return false;
  }
  np_resample_free(&face_scale_cache);np_resample_free(&paper_scale_cache);
  back_remember();
  paper_keep(app);
  np_close(app);
  np_audio_silence();
  snprintf(current_skin,sizeof current_skin,"%s",path);
  app = next;autosave_from[0]=0;autosave_not_own=!opening;
  front_file_is(original?original:state?state:"");
  if(opening)autosave_own();   /* Open State has already kept the replaced file. */
  if(original&&!*notice)autosave_resumed(original,state);
  paper_app_seen=NULL;
  paper_resume(app);
  turbo_f12=false;
  selected_speed=speed_load(app->kml->model);
  np_set_speed(app,selected_speed);speed_menu_sync(w);
  paused = state&&!sim_running(app->sim);
  cm_notice_until=np_continuous_memory_note(app->kml->model)?GetTickCount64()+15000:0;
  CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
  np_set_model_caption(w, app);model_icons(w);follow_calculator(w,false);
  orientation_apply();magnify_apply(w);compact_apply(w);
  fit_scale(w,0);
  InvalidateRect(w, NULL, FALSE);
  recent_touch(path);
  rebuild_recent_menu(w);
  if(*notice)MessageBoxA(w,notice,"Restore state",MB_OK|MB_ICONINFORMATION);
  return true;
}

/* Open a Known Calculator, resuming its latest saved state when the
   policy says so (Settings > General). Recent Calculators does the same; Open
   Calculator and a KML file on the command line stay fresh. The chosen state is copied first, because the outgoing
   calculator's autosave may be the very file that would be resumed. */
static const np_known_calculator *variant_entry(const np_known_calculators *catalog,const char *model);
static bool known_open(HWND w,const np_known_calculator *item) {
  if(!tools_may_go(w))return false;
  unsigned policy=window_settings.flags&(NP_WS_KNOWN_RESUME|NP_WS_KNOWN_FRESH);
  char state[4096];FILETIME when={0};bool autosaved=false,resume=false;
  /* The same calculator again: it is saved first, so that this is what the question offers, and only once. */
  const bool again=!(policy&NP_WS_KNOWN_FRESH)&&app&&!strcmp(app->kml->model,item->id);
  const unsigned before=calculator_number;
  if(again&&!autosave_checkpoint(w,true))return false;
  if(!(policy&NP_WS_KNOWN_FRESH)&&latest_state(item->id,state,sizeof state,&when,&autosaved)) {
    if(policy&NP_WS_KNOWN_RESUME)resume=true;
    else {
      FILETIME local;SYSTEMTIME t;FileTimeToLocalFileTime(&when,&local);FileTimeToSystemTime(&local,&t);
      char message[4600];const char *name=strrchr(state,'\\');name=name?name+1:state;
      snprintf(message,sizeof message,"Resume %s from its latest saved state?\n\n%s\n%s, saved %04u-%02u-%02u %02u:%02u\n\n"
               "Yes: resume it.  No: start a new calculator.\n(Settings > General > Choose Calculator can make this automatic.)",
               item->title,name,autosaved?"Recovery autosave":"Your saved state",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute);
      int answer=MessageBoxA(w,message,"Choose Calculator",MB_YESNOCANCEL|MB_ICONQUESTION);
      if(answer==IDCANCEL||before!=calculator_number)return false;
      resume=answer==IDYES;
    }
  }
  char copy[MAX_PATH]="",folder[MAX_PATH];WIN32_FILE_ATTRIBUTE_DATA data;
  if(resume&&GetFileAttributesExA(state,GetFileExInfoStandard,&data))when=data.ftLastWriteTime;
  if(resume&&(!GetTempPathA(sizeof folder,folder)||!GetTempFileNameA(folder,"nps",0,copy)||!CopyFileA(state,copy,FALSE))) {
    if(copy[0])DeleteFileA(copy);
    MessageBoxA(w,"Cannot read the saved state. A new calculator is started instead.","Choose Calculator",MB_OK|MB_ICONWARNING);
    resume=false;copy[0]=0;
  }
  bool loaded=load_state(w,item->path,resume?copy:NULL,resume?state:NULL,again,&resume);
  if(resume&&loaded) {
    /* While Save Changes was open, another writer could have replaced the
       file even with the same date. Claim only the copy we actually resumed. */
    char own[4096];
    if(autosave_path(own,sizeof own)&&!_stricmp(own,state)&&GetFileAttributesExA(own,GetFileExInfoStandard,&data)&&
       !CompareFileTime(&data.ftLastWriteTime,&when)&&*autosave_from) {
      autosave_own();
      autosave_not_own=strcmp(session_file.hash,autosave_from)!=0;
    }
  }
  if(copy[0])DeleteFileA(copy);
  return loaded;
}

/* Keep the last selected appearance per calculator. Pac preferences retain
   the 0.83 identifier even when installation uses short folder names. */
static void variant_save(const char *model,const char *folder) {
  HKEY key;
  if(!model||RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\ModelVariant",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  if(folder&&*folder)RegSetValueExA(key,model,0,REG_SZ,(const BYTE*)folder,(DWORD)strlen(folder)+1);
  else RegDeleteValueA(key,model);
  RegCloseKey(key);
}
static bool variant_load(const char *model,char *folder,size_t size) {
  HKEY key;DWORD type=0,n=(DWORD)size;
  if(!model||!size||RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\ModelVariant",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  bool ok=RegQueryValueExA(key,model,NULL,&type,(BYTE*)folder,&n)==ERROR_SUCCESS&&type==REG_SZ&&n>1;
  RegCloseKey(key);
  return ok;
}
/* The catalog entry of the model's remembered variant, when it is still a
   skin of the model; NULL keeps the model's default face. */
static const np_known_calculator *variant_entry(const np_known_calculators *catalog,const char *model) {
  char folder[NP_PAC_SKIN_NAME_SIZE];
  if(!variant_load(model,folder,sizeof folder))return NULL;
  const np_known_calculator *item=np_known_folder(catalog,folder);
  return item&&!strcmp(item->id,model)&&np_known_kind_of(item)==NP_KNOWN_SKIN?item:NULL;
}
static void variant_choose(HWND w,int index) {
  if(!app||!app->kml)return;
  const np_known_calculator *item=index<0?np_known_find(&known_calculators,app->kml->model):&known_calculators.item[index];
  if(!item||strcmp(item->id,app->kml->model)||same_path(current_skin,item->path))return;
  select_skin(w,item->path);
  if(same_path(current_skin,item->path)) {
    const char *end=strrchr(item->path,'/'),*start=end;
    while(start>item->path&&start[-1]!='/'&&start[-1]!='\\')start--;
    char folder[NP_PAC_SKIN_NAME_SIZE];
    if(item->pac[0])np_known_pac_skin_name(item,folder,sizeof folder);
    else snprintf(folder,sizeof folder,"%.*s",(int)(end-start),start);
    variant_save(app->kml->model,folder);
  }
}

static int appearance_variant_count(const char *pack) {
  int n=0;
  for(unsigned i=0;app && i<known_calculators.count;i++) {
    const np_known_calculator *v=&known_calculators.item[i];
    if(strcmp(v->id,app->kml->model) || strcmp(v->pac,pack))continue;
    if(*pack ? v->pac_variant[0]!=0 : np_known_kind_of(v)==NP_KNOWN_SKIN)n++;
  }
  return n;
}
static void appearance_refresh(HMENU menu) {
  while(GetMenuItemCount(menu)>0)DeleteMenu(menu,0,MF_BYPOSITION);
  if(app && app->kml) {
    const np_known_calculator *standard=np_known_find(&known_calculators,app->kml->model);
    const char *pack=current_pack();
    for(unsigned i=0;i<known_calculators.count;i++) {
      const np_known_calculator *v=&known_calculators.item[i];
      if(strcmp(v->id,app->kml->model))continue;
      bool base=v==standard;
      const char *name=v->label[0]?v->label:v->title;
      bool checked=same_path(current_skin,v->path);
      char caption[384];
      if(menu==skin_menu) {
        if((!base && !v->pac[0]) || v->pac_variant[0])continue;
        if(base){name="Default";checked=!*pack;}
        else {
          if(v->pac_title[0])name=v->pac_title;
          checked=!strcmp(v->pac,pack);
        }
        int count=appearance_variant_count(v->pac);
        char variants[32]="";
        if(count)snprintf(variants,sizeof variants,", %d Variants",count+1);
        snprintf(caption,sizeof caption,"%s (%s, %s%s)",name,v->adaptive?"Adaptive":"Bitmap",
          v->rotates?"Follows Rotation":v->orientation==KML_ORIENTATION_HORIZONTAL?"Horizontal":"Vertical",variants);
        name=caption;
      }else{
        if(strcmp(v->pac,pack) || (!base && np_known_kind_of(v)!=NP_KNOWN_SKIN))continue;
        if(*pack && !v->pac_variant[0] && !v->label[0])name="Default";
      }
      AppendMenuA(menu,MF_STRING|(checked?MF_CHECKED:0),base?VARIANT_DEFAULT:VARIANT_BASE+i,name);
    }
  }
  if(menu==skin_menu){
    if(GetMenuItemCount(menu))AppendMenuA(menu,MF_SEPARATOR,0,NULL);
    AppendMenuA(menu,MF_STRING,SELECT_SKIN,"Browse...");
  }
}
/* Explicit skin change preserves the current machine; File Open remains fresh. */
static void select_skin(HWND w, const char *path) {
  clipboard_cancel(w,false);
  char error[512];
  if(!np_select_skin(app,path,error,sizeof error)) {
    MessageBoxA(w,error,"Select skin",MB_ICONERROR);return;
  }
  snprintf(current_skin,sizeof current_skin,"%s",path);
  paused=!sim_running(app->sim);
  CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
  np_set_model_caption(w, app);model_icons(w);
  orientation_apply();magnify_apply(w);compact_apply(w);
  fit_scale(w,0);
  last_tick=GetTickCount64();
  debug_refresh();
  if(IsWindow(breakpoint_window)) {
    breakpoint_refresh(breakpoint_window);
  }
  if(IsWindow(paper_window))InvalidateRect(paper_window,NULL,TRUE);
  /* A face can have a back label of its own (the Collector's Editions'). */
  back_repaint();
  InvalidateRect(w,NULL,FALSE);
}

/* Use an isolated candidate for every model attempt, so a failed import
   cannot change the current calculator or its peripheral connections. */
static void load_lod(HWND w, const char *document) {
  clipboard_cancel(w,false);
  char executable[4096] = "";
  DWORD length=GetModuleFileNameA(NULL,executable,sizeof executable);
  if(!length||length>=sizeof executable)executable[0]=0;
  else {char *slash=strrchr(executable,'\\');if(slash)*slash=0;else executable[0]=0;}
  /* Reuse the bounded LOD parser to select NUT-C/CV/CX. Each attempt is
     isolated; no failed document can replace the current calculator. */
  const char *models[] = {"41c", "41cv", "41cx"};
  const char *roots[] = {"faceplates", "all-calculators",
                        "build\\all-calculators", "build\\calculators"};
  /* Each model's adaptive face first, the default, then its stock
     skin: a tree without stock skins still imports and opens the console. */
  const char *faces[] = {"-adaptive", ""};
  np_app *candidate = NULL;
  char skin[4096] = "";
  for (unsigned m = 0; m < 3 && !candidate; m++) {
    if (!document[0] && m != 1) continue;
    for (unsigned q = 0; q < 12 && !candidate; q++) {
      unsigned r = q / 2; const char *face = faces[q % 2];
      int n;
      if (r < 2) {
        if (!executable[0]) continue;
        n = snprintf(skin, sizeof skin, "%s\\%s\\%s%s\\%s.kml",
                     executable, roots[r], models[m], face, models[m]);
      } else {
        n = snprintf(skin, sizeof skin, "%s\\%s%s\\%s.kml",
                     roots[r - 2], models[m], face, models[m]);
      }
      if (n <= 0 || (size_t)n >= sizeof skin ||
          GetFileAttributesA(skin) == INVALID_FILE_ATTRIBUTES) continue;
      np_app *trial = np_open(skin);
      if (trial && (!document[0] || np_hp41_import_lod(trial, document)))
        candidate = trial;
      else np_close(trial);
    }
  }
  if (!candidate) {
    char why[900];
    snprintf(why, sizeof why, "Cannot open the V41 configuration or find its prepared calculator.\n"
                   "Keep faceplates/41c, 41cv and 41cx (or their -adaptive faces) beside nonpareil.exe (or use build/all-calculators). Check the .lod file and its MOD/RAW sidecars.\n"
                   "%s%s"
                   "The current calculator was preserved.", np_hp41_lod_error(), *np_hp41_lod_error() ? "\n" : "");
    MessageBoxA(w, why, "V41 configuration", MB_ICONERROR);
  } else {
    if(!tools_may_go(w)||!autosave_checkpoint(w,true)||!changes_may_go(w,false)||!paper_may_go(w)){np_close(candidate);return;}
    snprintf(current_skin,sizeof current_skin,"%s",skin);
    np_resample_free(&face_scale_cache);np_resample_free(&paper_scale_cache);
    back_remember();
    paper_keep(app);
    np_close(app);
    np_audio_silence();
    np_set_changed(candidate,false);   /* as its file has it */
    np_known_firmware_faces(&known_calculators,candidate);
    app = candidate;autosave_from[0]=0;autosave_not_own=true;paper_app_seen=NULL;front_file_is(document);
    paper_resume(app);
    turbo_f12=false;
    selected_speed = speed_load(app->kml->model);
    np_set_speed(app, selected_speed);
    speed_menu_sync(w);
    paused = !sim_running(app->sim);
    CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
    np_set_model_caption(w, app);model_icons(w);follow_calculator(w,false);
    orientation_apply();magnify_apply(w);compact_apply(w);
    fit_scale(w,0);
    InvalidateRect(w, NULL, FALSE);
    recent_touch(document[0] ? document : skin);
    rebuild_recent_menu(w);
    state_notice(w, "V41 configuration");
  }
}
static void load_document(HWND w, const char *path) {
  const char *name=path;
  for(const char *p=path;*p;p++)if(*p=='/'||*p=='\\')name=p+1;
  const char *extension=strrchr(name,'.');
  if(extension&&!_stricmp(extension,".lod"))load_lod(w,path);
  else if(extension&&!_stricmp(extension,".nst"))state_open(w,path);
  else load(w,path);
}
/* File > Recent Calculators: a calculator opens as from Choose Calculator, with the entry's own skin; a file as before. */
static void recent_open(HWND w,const char *entry) {
  np_known_calculator item={0};np_skin_info info;char error[256];
  snprintf(item.path,sizeof item.path,"%s",entry);   /* the list changes while it opens */
  const char *extension=strrchr(item.path,'.');
  if(!extension||_stricmp(extension,".kml")||!np_skin_preflight(item.path,&info,error,sizeof error)){load_document(w,item.path);return;}
  const np_known_calculator *known=np_known_find(&known_calculators,info.model);
  snprintf(item.id,sizeof item.id,"%s",info.model);
  snprintf(item.title,sizeof item.title,"%s",known?known->title:info.model);
  known_open(w,&item);
}

/* Dialect preference lives in Settings; architecture fallback is shared-core policy. */
/* The menu is on the screen now. Its entries must stay then: the window keeps its size and what it shows, and a
   click on a line would mean whatever entry had taken its place. */
typedef struct { HMENU menu;HWND window; } shown_menu;
static BOOL CALLBACK shown_menu_window(HWND window,LPARAM lp) {
  shown_menu *m=(shown_menu *)lp;
  if(!IsWindowVisible(window)||GetClassLong(window,GCW_ATOM)!=0x8000 /* the class of menus */||
     (HMENU)SendMessageA(window,0x01E1 /* MN_GETHMENU */,0,0)!=m->menu)return TRUE;
  m->window=window;return FALSE;
}
static bool menu_is_open(HMENU menu) {
  shown_menu m={menu,NULL};
  EnumThreadWindows(GetCurrentThreadId(),shown_menu_window,(LPARAM)&m);
  return m.window!=NULL;
}
/* The firmware of a calculator is looked for on a thread of its own, as soon as the calculator is open, when it
   gets another skin or firmware, when the window becomes active and when File opens: opening a menu reads no
   file. File and its submenu show the list there is; what the thread finds meanwhile completes them
   (FIRMWARE_READY), a submenu that is open once it is closed. The submenu and its commands use the same names. */
#define FIRMWARE_READY (WM_APP+44)
static int firmware_choices;
static bool firmware_wanted;        /* look again: files may have changed */
static bool firmware_kept;          /* found while the submenu was open */
static HANDLE firmware_thread;
static np_firmware_search *firmware_search;
static HWND firmware_notify;
static DWORD WINAPI firmware_worker(LPVOID unused) {
  (void)unused;
  np_firmware_search_run(firmware_search);
  PostMessage(firmware_notify,FIRMWARE_READY,0,0);
  return 0;
}
/* From the window's timer. The thread has a copy of what it needs, so the calculator may close or change meanwhile. */
static void firmware_look(HWND w) {
  bool current;
  if(!app||firmware_thread)return;
  np_firmware_listed(app,&current);
  if(current&&!firmware_wanted)return;
  firmware_wanted=false;
  firmware_search=np_firmware_search_new(app);
  if(!firmware_search)return;
  firmware_notify=w;
  firmware_thread=CreateThread(NULL,0,firmware_worker,NULL,0,NULL);
  if(!firmware_thread){np_firmware_search_run(firmware_search);PostMessage(w,FIRMWARE_READY,0,0);}   /* no thread: here */
}
/* Before the first list, Firmware is there for a model with built-in choices. */
static void firmware_item(HWND w) {
  int listed=np_firmware_listed(app,NULL);
  firmware_choices=listed>0?listed:0;
  if(firmware_choices==1 && !strcmp(np_firmware_current(app),np_firmware_name(app,0)))
    firmware_choices=0;
  bool enabled=firmware_choices || (listed<0 && np_firmware_has_family(app)) || (app && np_lp_present(app->sim));
  HMENU top=np_main_menu(w);
  for(int m=0;top&&m<GetMenuItemCount(top);m++) {
    HMENU parent=GetSubMenu(top,m);
    for(int i=0;parent&&i<GetMenuItemCount(parent);i++)
      if(GetSubMenu(parent,i)==firmware_menu)EnableMenuItem(parent,(UINT)i,MF_BYPOSITION|(enabled?MF_ENABLED:MF_GRAYED));
  }
}
static void firmware_refresh(void) {
  while(GetMenuItemCount(firmware_menu)>0)DeleteMenu(firmware_menu,0,MF_BYPOSITION);
  if(!app)return;
  if(np_firmware_listed(app,NULL)<0 && np_firmware_has_family(app))
    AppendMenuA(firmware_menu,MF_STRING|MF_GRAYED,0,"Looking for firmware...");
  const char *now=np_firmware_current(app);
  for(int i=0;i<firmware_choices;i++)
    AppendMenuA(firmware_menu,MF_STRING|(!strcmp(np_firmware_name(app,i),now)?MF_CHECKED:0),FIRMWARE_ITEM,np_firmware_label(app,i));
  /* Panamatik's calculators can be kept from sleeping; one
     setting for all of them, offered while one runs. */
  if(np_lp_present(app->sim)) {
    if(GetMenuItemCount(firmware_menu))AppendMenuA(firmware_menu,MF_SEPARATOR,0,NULL);
    AppendMenuA(firmware_menu,MF_STRING|(np_lp_keep_awake()?MF_CHECKED:0),LP_NO_SLEEP,"Disable Sleep Mode");
    /* The default face shows the keys of the calculator picked on the firmware's menu. */
    AppendMenuA(firmware_menu,MF_STRING|(np_lp_guise()?MF_CHECKED:0),LP_GUISE,"Show Panamatik Calculator's Keys");
  }
}
/* Panamatik: Disable Sleep Mode, kept for every Panamatik calculator. */
/* Panamatik settings, kept for every Panamatik calculator: Disable Sleep Mode ("DisableSleep",
   off unless set) and Show Panamatik Calculator's Keys ("ShowKeys", on unless cleared). */
static bool lp_setting_load(const char *name,bool otherwise) {
  HKEY key;char value[4]="";DWORD type=0,size=sizeof value;
  if(RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\Panamatik",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return otherwise;
  if(RegQueryValueExA(key,name,NULL,&type,(BYTE*)value,&size)!=ERROR_SUCCESS||type!=REG_SZ)value[0]=0;
  RegCloseKey(key);
  return value[0]?value[0]=='1':otherwise;
}
static void lp_setting_save(const char *name,bool on) {
  HKEY key;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\Panamatik",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  char value[2]={on?'1':'0',0};
  RegSetValueExA(key,name,0,REG_SZ,(const BYTE*)value,2);
  RegCloseKey(key);
}
/* The HP-75's settings: HKCU\Software\NonpareilPlus\HP75,
   text values. ScreenFont names the Large Screen's font. */
#define HP75_SETTINGS_KEY "Software\\NonpareilPlus\\HP75"
static void hp75_setting_text(const char *name,char *out,DWORD size) {
  HKEY key;DWORD type=0,n=size;
  if(!size)return;
  out[0]=0;
  if(RegOpenKeyExA(HKEY_CURRENT_USER,HP75_SETTINGS_KEY,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return;
  if(RegQueryValueExA(key,name,NULL,&type,(BYTE*)out,&n)!=ERROR_SUCCESS||type!=REG_SZ||n>=size)out[0]=0;
  RegCloseKey(key);
  out[size-1]=0;
}
static void hp75_setting_set(const char *name,const char *value) {
  HKEY key;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,HP75_SETTINGS_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  RegSetValueExA(key,name,0,REG_SZ,(const BYTE*)value,(DWORD)strlen(value)+1);
  RegCloseKey(key);
}
/* The HP-41's display font, by its name: HKCU\Software\NonpareilPlus\HP41. */
#define HP41_SETTINGS_KEY "Software\\NonpareilPlus\\HP41"
static void hp41_font_load(void) {
  char value[64]={0};DWORD type=0,n=sizeof value-1;HKEY key;
  if(RegOpenKeyExA(HKEY_CURRENT_USER,HP41_SETTINGS_KEY,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return;
  if(RegQueryValueExA(key,"DisplayFont",NULL,&type,(BYTE*)value,&n)==ERROR_SUCCESS&&type==REG_SZ)
    np_hp41_set_font(NULL,np_hp41_font_find(value));
  RegCloseKey(key);
}
static void hp41_font_save(void) {
  const char *value=np_hp41_font_name(np_hp41_font());HKEY key;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,HP41_SETTINGS_KEY,0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  RegSetValueExA(key,"DisplayFont",0,REG_SZ,(const BYTE*)value,(DWORD)strlen(value)+1);
  RegCloseKey(key);
}
static void hp41_font_menu(void) {
  for(int i=0;np_hp41_font_name(i);i++)
    CheckMenuItem(hp41_font_popup,HP41_FONT_BASE+i,MF_BYCOMMAND|(np_hp41_font()==i?MF_CHECKED:MF_UNCHECKED));
}
static void hp75_settings_load(void) {
  char value[64];
  hp75_setting_text("ScreenFont",value,sizeof value);
  np_hp75_set_screen_font(NULL,np_hp75_screen_font_find(value));
}
/* File > Settings, "Clock from the computer": one setting for the HP-41 and the HP-75,
   HKCU\Software\NonpareilPlus, HostClock "0" or "1". It has its own value because an earlier
   version refuses a settings file with a flag it does not know. */
static bool registry_flag(const char *path,char *flag) {
  HKEY key;char value[4]="";DWORD type=0,size=sizeof value;
  if(RegOpenKeyExA(HKEY_CURRENT_USER,path,0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  bool found=RegQueryValueExA(key,"HostClock",NULL,&type,(BYTE*)value,&size)==ERROR_SUCCESS&&type==REG_SZ;
  RegCloseKey(key);
  if(found)*flag=value[0];
  return found;
}
static void host_clock_set(bool on) {
  np_hp41_set_host_clock(on);np_hp75_set_host_clock(on);
}
static void host_clock_save(bool on) {
  HKEY key;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return;
  char value[2]={on?'1':'0',0};
  RegSetValueExA(key,"HostClock",0,REG_SZ,(const BYTE*)value,2);
  RegCloseKey(key);
}
/* Until the value is written, the HP-41's and HP-75's own values of earlier versions decide:
   off if either was turned off. They stay for those versions. */
static void host_clock_load(void) {
  char flag='1';
  if(!registry_flag("Software\\NonpareilPlus",&flag)) {
    char hp41='1',hp75='1';
    registry_flag("Software\\NonpareilPlus\\HP41",&hp41);
    registry_flag(HP75_SETTINGS_KEY,&hp75);
    flag=hp41=='0'||hp75=='0'?'0':'1';
    host_clock_save(flag!='0');
  }
  host_clock_set(flag!='0');
}
static void firmware_apply(HWND w,const char *name,bool confirm) {
  if(!name||!strcmp(name,np_firmware_current(app)))return;
  char message[512];
  snprintf(message,sizeof message,"Switch to %s?\n\nThis clears the calculator's memory (as a battery change) and starts it afresh.",np_firmware_label_of(name));
  if(confirm && MessageBoxA(w,message,"Firmware",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
  clipboard_cancel(w,false);
  if(!tools_may_go(w)||!autosave_checkpoint(w,true))return;
  if(!np_firmware_select(app,name)) {MessageBoxA(w,"The firmware could not be loaded. Nothing changed.","Firmware",MB_ICONERROR);return;}
  follow_calculator(w,false);
  paused=!sim_running(app->sim);
  CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
  last_tick=GetTickCount64();
  debug_refresh();
  if(IsWindow(breakpoint_window))breakpoint_refresh(breakpoint_window);
  InvalidateRect(w,NULL,FALSE);
}
/* The thread is done. A click already made in the submenu goes first: it means the names shown until now. */
static void firmware_ready(HWND w) {
  MSG click;
  if(!firmware_search)return;
  firmware_kept=menu_is_open(firmware_menu);
  if(firmware_kept)return;   /* WM_UNINITMENUPOPUP comes back to it */
  if(PeekMessage(&click,w,WM_MENUCOMMAND,WM_MENUCOMMAND,PM_NOREMOVE)){PostMessage(w,FIRMWARE_READY,0,0);return;}
  if(firmware_thread){WaitForSingleObject(firmware_thread,INFINITE);CloseHandle(firmware_thread);firmware_thread=NULL;}
  bool other=np_firmware_search_use(app,firmware_search)==NP_FIRMWARE_NEW;
  np_firmware_search_free(firmware_search);firmware_search=NULL;
  if(other){firmware_item(w);firmware_refresh();}
}
static void firmware_choose(HWND w,int i) {
  const char *entry=app?np_firmware_name(app,i):NULL;
  if(!entry)return;
  char name[256];
  snprintf(name,sizeof name,"%s",entry);
  firmware_apply(w,name,true);
}
#include "win32_paper_render.h"
/* ----- Back Label window ----------------------
   View > Back Label opens the model's back label in a window of its own (it
   used to replace the calculator in the emulator window):
   not modal, resizable, one per calculator, owned by the calculator window
   and sharing the sizable Tools windows' frame (win32_ux.h). The first time
   it is as wide as the emulator window for a wide label or as tall for a
   tall one, at the label's proportions, never more than half the monitor's
   work area in either dimension (back_window.h, host-tested); its size and
   position are then remembered per model. A reflowable label (the Voyagers'
   and the Classics', np_back_diagram_reflowable) lets the window take any
   shape and shows the layout for that shape; a fixed one (the HP-41s') keeps
   its proportions when dragged. The window follows the calculator's model
   and closes when the model has no back label. Every label is drawn by the
   core (back_diagram.h; since 0.16 the Voyagers too, so no back
   photographs remain). */
#include "back_window.h"
static HWND back_window;
static char back_model[64];   /* the model whose label the window shows (app is gone by WM_DESTROY) */
static uint32_t *back_pixels, *back_frame;
static size_t back_frame_capacity;
static int back_width,back_height;
static double back_scale;
static char back_loaded[64];
static bool back_available(void){return app&&app->kml&&np_back_diagram_available(app->kml->model);}
/* 0.16: the back is vector (the core's draw list and filled
   paths), so it is painted at the size it is shown
   (np_back_diagram_render_view) and copied 1:1, never stretched: sharp at any
   window size. Only during a live drag of the window's edge (between
   WM_ENTERSIZEMOVE and WM_EXITSIZEMOVE) is the last paint stretched, with the
   exact size painted once the drag pauses (BACK_TIMER, 150 ms) and on release.
   Any other size change (opening, the remembered size, following the model,
   a DPI change) paints the exact size at once. */
#define BACK_TIMER 53
static bool back_exact_now,back_live_resize;
/* The size last painted stretched: BACK_TIMER is armed when it changes, not on
   every paint of the same size. */
static int back_stretched_w,back_stretched_h;
static bool back_render(const char *model,double scale,int w,int h) {
  uint32_t *pixels=np_back_diagram_render_view(model,scale,0,0,w,h);
  if(!pixels)return false;
  free(back_pixels);
  back_pixels=pixels;back_width=w;back_height=h;back_scale=scale;
  snprintf(back_loaded,sizeof back_loaded,"%s",model);
  return true;
}
/* Composite into one CPU bitmap so even large live previews need only one
   transfer to the window. The last vector raster stays available during drag. */
static bool back_present(HDC dc,int width,int height,int w,int h) {
  const uint32_t *pixels=back_pixels;
  if(width!=w||height!=h||w!=back_width||h!=back_height) {
    size_t count=(size_t)width*height;
    if(count>back_frame_capacity) {
      uint32_t *frame=realloc(back_frame,count*sizeof *frame);
      if(!frame)return false;
      back_frame=frame;
      back_frame_capacity=count;
    }
    int *columns=malloc((size_t)width*sizeof *columns);
    if(!columns)return false;
    int x0=(width-w)/2,y0=(height-h)/2;
    int left=x0>0?x0:0,right=x0+w<width?x0+w:width;
    for(int x=left;x<right;x++)columns[x]=(int)((int64_t)(x-x0)*back_width/w);
    int previous=-1;
    for(int y=0;y<height;y++) {
      uint32_t *row=back_frame+(size_t)y*width;
      int src_y=y>=y0&&y<y0+h?(int)((int64_t)(y-y0)*back_height/h):-1;
      if(y>0&&src_y==previous) {
        memcpy(row,row-width,(size_t)width*sizeof *row);
        continue;
      }
      previous=src_y;
      if(src_y<0) {
        for(int x=0;x<width;x++)row[x]=0x001e1e1e;
        continue;
      }
      const uint32_t *src=back_pixels+(size_t)src_y*back_width;
      for(int x=0;x<left;x++)row[x]=0x001e1e1e;
      for(int x=left;x<right;x++)row[x]=src[columns[x]];
      for(int x=right;x<width;x++)row[x]=0x001e1e1e;
    }
    free(columns);
    pixels=back_frame;
  }
  BITMAPINFO bi={0};
  bi.bmiHeader.biSize=sizeof bi.bmiHeader;
  bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-height;
  bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  SetDIBitsToDevice(dc,0,0,width,height,0,0,0,height,pixels,&bi,DIB_RGB_COLORS);
  return true;
}
static bool paint_back(HWND window,HDC dc,RECT r) {
  /* In a portrait window a Voyager's label shows its regions
     stacked for the tall shape (np_back_diagram_orient); other labels as they are. */
  const char *base=app&&app->kml?np_back_diagram_id(app->kml->model,app->kml->title):"";
  bool portrait=r.bottom>r.right;
  const char *model=np_back_diagram_orient(base,portrait);
  bool reflow_preview=back_pixels&&back_live_resize&&!back_exact_now&&
    strcmp(back_loaded,model)&&!strcmp(back_loaded,np_back_diagram_orient(base,!portrait));
  if(reflow_preview)model=back_loaded;
  int dw=0,dh=0;if(!np_back_diagram_size(model,&dw,&dh)||dw<=0||dh<=0)return false;
  int width=r.right>0?r.right:1,height=r.bottom>0?r.bottom:1;
  double scale=(double)width/dw;if((double)height/dh<scale)scale=(double)height/dh;
  if(scale<1.0/64)scale=1.0/64;if(scale>16)scale=16;
  int w=(int)lround(dw*scale),h=(int)lround(dh*scale);if(w<1)w=1;if(h<1)h=1;
  /* Nearby scales can round to the same bitmap size. Keep the scale in the
     cache key so the settled paint samples the label at the requested scale. */
  bool same_model=back_pixels&&!strcmp(back_loaded,model);
  bool exact=!reflow_preview&&same_model&&back_width==w&&back_height==h&&back_scale==scale;
  if(!exact&&(!same_model||back_exact_now||!back_live_resize))exact=back_render(model,scale,w,h);
  back_exact_now=false;
  if(!back_pixels||strcmp(back_loaded,model))return false;
  if(exact)back_stretched_w=back_stretched_h=0;
  else if(w!=back_stretched_w||h!=back_stretched_h) {
    back_stretched_w=w;back_stretched_h=h;
    SetTimer(window,BACK_TIMER,150,NULL);
  }
  return back_present(dc,width,height,w,h);
}
/* Size and position are remembered per model in the registry, as the other
   per-model choices are: Software\NonpareilPlus\BackLabelWindow, value =
   model, "left top right bottom". */
static bool back_rect_store(const char *model,const RECT *r) {
  HKEY key;char text[96];
  if(!model||!*model)return false;
  snprintf(text,sizeof text,"%ld %ld %ld %ld",(long)r->left,(long)r->top,(long)r->right,(long)r->bottom);
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\BackLabelWindow",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return false;
  bool ok=RegSetValueExA(key,model,0,REG_SZ,(const BYTE*)text,(DWORD)strlen(text)+1)==ERROR_SUCCESS;
  RegCloseKey(key);return ok;
}
static bool back_rect_load(const char *model,RECT *r) {
  HKEY key;char text[96]="";DWORD type=0,n=sizeof text;
  if(!model||!*model||RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\BackLabelWindow",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
  bool ok=RegQueryValueExA(key,model,NULL,&type,(BYTE*)text,&n)==ERROR_SUCCESS&&type==REG_SZ&&n>1&&n<sizeof text;
  RegCloseKey(key);
  if(!ok)return false;
  long value[4];const char *p=text;char *end;
  for(int i=0;i<4;i++){value[i]=strtol(p,&end,10);if(end==p)return false;p=end;}
  *r=(RECT){value[0],value[1],value[2],value[3]};return true;
}
static np_back_rect back_rect_from_win32(RECT r) {
  return (np_back_rect){r.left,r.top,r.right,r.bottom};
}
/* Whether a remembered window is still where the user can find it: enough of
   it on the monitor it is on (np_back_rect_usable). */
static bool back_rect_on_screen(const RECT *r) {
  MONITORINFO monitor={sizeof monitor};
  HMONITOR on=MonitorFromRect(r,MONITOR_DEFAULTTONULL);
  if(!on||!GetMonitorInfo(on,&monitor))return false;
  np_back_rect rect=back_rect_from_win32(*r),work=back_rect_from_win32(monitor.rcWork);
  return np_back_rect_usable(&rect,&work);
}
/* The window's rectangle now (its drag ended, it closed, its model is being left). */
static void back_remember(void) {
  RECT r;
  if(!IsWindow(back_window)||!back_model[0])return;
  GetWindowRect(back_window,&r);back_rect_store(back_model,&r);
}
/* The window's rectangle for a model: the remembered one while it is still
   on a monitor, else where it opens by default (np_back_window_place). */
static bool back_rect_for(const char *model,HWND owner,np_back_rect *out) {
  RECT remembered;MONITORINFO monitor={sizeof monitor};int dw=0,dh=0;
  if(!np_back_diagram_size(model,&dw,&dh))return false;
  if(back_rect_load(model,&remembered)&&back_rect_on_screen(&remembered)){*out=back_rect_from_win32(remembered);return true;}
  RECT bounds,frame={0,0,0,0};
  if(!GetWindowRect(owner,&bounds)||!GetMonitorInfo(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&monitor))return false;
  np_back_rect emulator=back_rect_from_win32(bounds),work=back_rect_from_win32(monitor.rcWork);
  AdjustWindowRectEx(&frame,(DWORD)np_ux_tool_style(NP_UX_TOOL_SIZABLE),FALSE,(DWORD)np_ux_tool_ex_style());
  return np_back_window_place(&emulator,dw,dh,frame.right-frame.left,frame.bottom-frame.top,&work,out);
}
static LRESULT CALLBACK backproc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
  switch(msg) {
  case WM_ERASEBKGND:return 1;
  case WM_GETMINMAXINFO:
    ((MINMAXINFO *)lp)->ptMinTrackSize.x=NP_BACK_WINDOW_MIN_W;((MINMAXINFO *)lp)->ptMinTrackSize.y=NP_BACK_WINDOW_MIN_H;return 0;
  case WM_SIZING:
    /* A fixed label keeps its proportions while its edge is dragged, so it
       fills the window with no bars (as the calculator window does); a
       reflowable one takes any shape. */
    if(app&&app->kml&&!np_back_diagram_reflowable(app->kml->model)) {
      int dw=0,dh=0;RECT outer,client,*proposed=(RECT *)lp;
      GetWindowRect(w,&outer);GetClientRect(w,&client);
      if(np_back_diagram_size(app->kml->model,&dw,&dh)&&
         np_aspect_sizing((int)wp,(np_sizing_rect *)proposed,(outer.right-outer.left)-client.right,(outer.bottom-outer.top)-client.bottom,0,dw,dh,
                          NP_BACK_WINDOW_MIN_W,NP_BACK_WINDOW_MIN_H))return TRUE;
    }
    break;
  case WM_SIZE:
    if(wp!=SIZE_MINIMIZED) {
      InvalidateRect(w,NULL,FALSE);
      if(back_live_resize)UpdateWindow(w);
    }
    return 0;
  case WM_ENTERSIZEMOVE:back_live_resize=true;return 0;
  case WM_EXITSIZEMOVE:
    back_remember();
    /* The drag is over, so paint at the exact size now. */
    back_live_resize=false;KillTimer(w,BACK_TIMER);back_exact_now=true;InvalidateRect(w,NULL,FALSE);UpdateWindow(w);return 0;
  case WM_TIMER:
    if(wp==BACK_TIMER){KillTimer(w,BACK_TIMER);back_exact_now=true;InvalidateRect(w,NULL,FALSE);return 0;}
    break;
  case WM_PAINT: {
    PAINTSTRUCT ps;HDC target=BeginPaint(w,&ps);RECT r;GetClientRect(w,&r);
    if(!paint_back(w,target,r))FillRect(target,&r,(HBRUSH)(COLOR_BTNFACE+1));
    EndPaint(w,&ps);return 0;
  }
  case WM_DESTROY:
    back_remember();KillTimer(w,BACK_TIMER);back_live_resize=back_exact_now=false;
    back_stretched_w=back_stretched_h=0;
    free(back_pixels);free(back_frame);
    back_pixels=back_frame=NULL;back_frame_capacity=0;back_loaded[0]=0;back_window=NULL;return 0;
  }
  return DefWindowProcA(w,msg,wp,lp);
}
static void back_register(void) {
  WNDCLASSA wc={0};wc.lpfnWndProc=backproc;wc.hInstance=GetModuleHandle(NULL);wc.lpszClassName="NonpareilBackLabel";
  wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(1));
  RegisterClassA(&wc);
}
/* View > Back Label: open the window, or bring the open one forward, leaving
   the keyboard with the calculator (one window per calculator). */
/* File > New Window starts this executable again with no arguments, as a
   bare start (Choose Calculator in its own window). With Single Instance on, that start
   would only bring this window forward, so the item is grayed then (WM_INITMENUPOPUP). */
#define NEW_WINDOW_MARK "NP_NEW_WINDOW"
static void new_window(HWND w) {
  WCHAR self[MAX_PATH+2],command[MAX_PATH+4];
  DWORD n=GetModuleFileNameW(NULL,self,MAX_PATH);
  STARTUPINFOW start={sizeof start};PROCESS_INFORMATION process;
  if(n&&n<MAX_PATH){
    swprintf(command,sizeof command/sizeof command[0],L"\"%ls\"",self);
    SetEnvironmentVariableA(NEW_WINDOW_MARK,"1");   /* an empty window, also with Reopen Last Calculator On Start */
    BOOL started=CreateProcessW(self,command,NULL,NULL,FALSE,0,NULL,NULL,&start,&process);
    SetEnvironmentVariableA(NEW_WINDOW_MARK,NULL);
    if(started){
      CloseHandle(process.hThread);CloseHandle(process.hProcess);return;
    }
  }
  MessageBoxA(w,"Nonpareil+ could not start a new window.","New Window",MB_OK|MB_ICONERROR);
}
static void back_open(HWND owner) {
  if(!back_available())return;
  if(IsWindow(back_window)) {
    SetWindowPos(back_window,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);return;
  }
  np_back_rect rect;
  if(!back_rect_for(app->kml->model,owner,&rect))return;
  snprintf(back_model,sizeof back_model,"%s",app->kml->model);
  back_window=CreateWindowExA((DWORD)np_ux_tool_ex_style(),"NonpareilBackLabel","Back Label",(DWORD)np_ux_tool_style(NP_UX_TOOL_SIZABLE),
                              rect.left,rect.top,(int)(rect.right-rect.left),(int)(rect.bottom-rect.top),owner,NULL,GetModuleHandle(NULL),NULL);
  if(!back_window)return;
  ShowWindow(back_window,SW_SHOWNOACTIVATE);UpdateWindow(back_window);
}
static void back_repaint(void) {
  if(IsWindow(back_window))InvalidateRect(back_window,NULL,FALSE);
}
/* Remembered bounds are for opening a closed label. An open one stays put. */
static void back_follow(void) {
  if(!IsWindow(back_window))return;
  if(!back_available()){DestroyWindow(back_window);return;}
  snprintf(back_model,sizeof back_model,"%s",app->kml->model);
  back_loaded[0]=0;
  InvalidateRect(back_window,NULL,FALSE);UpdateWindow(back_window);
}
/* ----- Aspect-ratio-preserving rendering --------------------------------
   The calculator is drawn centered in the client area at the largest
   size that preserves the skin's aspect ratio; the remaining space is
   filled with the window background.  Pointer coordinates use the
   inverse of the same mapping, so clicks always land on the drawn
   calculator regardless of window shape. */
static void content_rect(HWND w, RECT *out) {
  RECT r;
  GetClientRect(w, &r);
  if (!app || !app->width || !app->height || !r.right || !r.bottom) {
    *out = r;
    return;
  }
  int strip=np_cl_strip_height();
  r.bottom-=strip;
  if(r.bottom<1)r.bottom=1;
  double scale = r.right / (double)app->width;
  if (r.bottom / (double)app->height < scale)
    scale = r.bottom / (double)app->height;
  long dw = (long)(app->width * scale), dh = (long)(app->height * scale);
  out->left = (r.right - dw) / 2;
  out->top = strip + (r.bottom - dh) / 2;
  out->right = out->left + dw;
  out->bottom = out->top + dh;
}

/* Adaptive faces normally resolve to the client size. When a live resize
   is scaling an older bitmap, the ordinary paint path handles filtering. */
static bool printer_client_cover(HWND window, RECT *cover) {
  if (!app || !app->printer.back || pause_notice_drawn || cm_notice_drawn)
    return false;
  RECT content;
  content_rect(window, &content);
  if (content.right - content.left != app->width || content.bottom - content.top != app->height)
    return false;
  np_face_box box = app->printer.geometry.cover;
  *cover = (RECT){content.left + box.x, content.top + box.y,
                  content.left + box.x + box.w, content.top + box.y + box.h};
  return true;
}

static void paint_printer_cover(HDC dc, RECT rect) {
  np_face_box box = app->printer.geometry.cover;
  BITMAPINFO bi = {0};
  bi.bmiHeader.biSize = sizeof bi.bmiHeader;
  bi.bmiHeader.biWidth = app->width;
  bi.bmiHeader.biHeight = -box.h;
  bi.bmiHeader.biPlanes = 1;
  bi.bmiHeader.biBitCount = 32;
  const uint32_t *rows = app->pixels + (size_t)box.y * app->width;
  StretchDIBits(dc, rect.left, rect.top, box.w, box.h, box.x, 0, box.w, box.h,
                rows, &bi, DIB_RGB_COLORS, SRCCOPY);
}


/* ----- Copy Display to clipboard -----------------------------------------
   Text comes from the shared np_display_text() decoder (chargen-based,
   radix-aware, with a 7-segment fallback).  Image is the calculator's
   actual display area cropped from the rendered skin, as a 32-bpp
   bottom-up DIB. */
static bool clipboard_open_and_empty(HWND w) {
  if (!OpenClipboard(w))
    return false;
  if (!EmptyClipboard()) {
    CloseClipboard();
    return false;
  }
  return true;
}

/* Clipboard writer for np_copy_display_text (win32_ctrl_copy.h); host tests
   inject a capture writer instead and never touch a clipboard. */
static bool clipboard_text_writer(void *ctx, const char *text, size_t bytes) {
  HWND w = (HWND)ctx;
  HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!mem)
    return false;
  char *dst = GlobalLock(mem);
  if (!dst) {
    GlobalFree(mem);
    return false;
  }
  memcpy(dst, text, bytes);
  GlobalUnlock(mem);
  if (!clipboard_open_and_empty(w)) {
    GlobalFree(mem);
    return false;
  }
  bool ok = SetClipboardData(CF_TEXT, mem) != NULL; /* owns mem on success */
  if (!ok)
    GlobalFree(mem);
  CloseClipboard();
  return ok;
}

static bool copy_display_text(HWND w) {
  if (!app || !np_display_text(app)) {
    MessageBoxA(w, "Open a calculator first.", "Copy Display",
                MB_ICONINFORMATION);
    return false;
  }
  return np_copy_display_text(app, clipboard_text_writer, w);
}

/* Copy shortcuts (win32_ctrl_copy.h): Ctrl+C copies the
   display as a value (or as text when it holds none), Ctrl+Shift+C as text,
   Ctrl+Alt+C (left Alt) as an image. Ctrl alone does nothing. */
static bool clipboard_unicode_writer(void *ctx, const char *text, size_t bytes);
static bool copy_shortcut(HWND w, WPARAM wp, LPARAM lp) {
  np_cc_mods m = {(GetKeyState(VK_CONTROL) & 0x8000) != 0, (GetKeyState(VK_SHIFT) & 0x8000) != 0,
                  (GetKeyState(VK_LMENU) & 0x8000) != 0, (GetKeyState(VK_RMENU) & 0x8000) != 0,
                  ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0};
  np_cc_action action = np_cc_chord(wp == 'C', (lp >> 30) & 1, m);
  if (action == NP_CC_COPY_TEXT)
    SendMessage(w, WM_COMMAND, COPY_DISPLAY_TEXT, 0);
  else if (action == NP_CC_COPY_IMAGE)
    SendMessage(w, WM_COMMAND, COPY_DISPLAY_IMAGE, 0);
  else if (action == NP_CC_COPY_VALUE && app &&
           !np_copy_display_shortcut(app, clipboard_unicode_writer, clipboard_text_writer, w))
    MessageBoxA(w, "Could not copy the display.", "Copy Display", MB_ICONERROR);
  return action != NP_CC_NONE;
}

static bool copy_display_image(HWND w) {
  np_render(app);
  kml_t *k = app->kml;
  int dx = k->display_offset.x, dy = k->display_offset.y;
  int dw = k->display_size.width, dh = k->display_size.height;
  if (dw <= 0 || dh <= 0 || dx < 0 || dy < 0 ||
      dx + dw > app->width || dy + dh > app->height)
    return false;
  /* packed DIB: bottom-up 32-bpp rows so every paste target accepts it */
  size_t pixels = (size_t)dw * dh;
  HGLOBAL mem =
      GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + pixels * 4);
  if (!mem)
    return false;
  char *base = (char *)GlobalLock(mem);
  if (!base) {
    GlobalFree(mem);
    return false;
  }
  BITMAPINFOHEADER *h = (BITMAPINFOHEADER *)base;
  memset(h, 0, sizeof *h);
  h->biSize = sizeof *h;
  h->biWidth = dw;
  h->biHeight = dh; /* positive: bottom-up */
  h->biPlanes = 1;
  h->biBitCount = 32;
  h->biCompression = BI_RGB;
  h->biSizeImage = (DWORD)(pixels * 4);
  uint32_t *dst = (uint32_t *)(base + sizeof *h);
  for (int y = 0; y < dh; y++)
    memcpy(dst + (size_t)(dh - 1 - y) * dw,
           app->pixels + (size_t)(dy + y) * app->width + dx,
           (size_t)dw * 4);
  GlobalUnlock(mem);
  if (!clipboard_open_and_empty(w)) {
    GlobalFree(mem);
    return false;
  }
  bool ok = SetClipboardData(CF_DIB, mem) != NULL;
  if (!ok)
    GlobalFree(mem);
  CloseClipboard();
  return ok;
}

#include "win32_clipboard.h"

/* ----- Recent Calculators (bounded MRU; Was Recent Documents) ----
   Persisted as plain lines in %APPDATA%\NonpareilPlus\recent.cfg using
   only kernel32 and user32: no registry, no extra DLL dependencies.
   The file is replaced atomically so a crash cannot truncate the list. */
static char recent_paths[RECENT_MAX][4096];
static int recent_count;

static bool recent_file(char *path, size_t size) {
  char appdata[MAX_PATH];
  if (!environment_text("APPDATA", appdata, sizeof appdata))
    return false;
  char dir[MAX_PATH];
  if (snprintf(dir, sizeof dir, "%s\\NonpareilPlus", appdata) >=
      (int)sizeof dir)
    return false;
  CreateDirectoryA(dir, NULL); /* ERROR_ALREADY_EXISTS is fine */
  return snprintf(path, size, "%s\\recent.cfg", dir) < (int)size;
}

/* The list stays as it is when there is no file to read. */
static void recent_load(void) {
  char path[MAX_PATH];
  if (!recent_file(path, sizeof path))
    return;
  HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE)
    return;
  static char buf[RECENT_MAX * 4200];
  DWORD got = 0;
  ReadFile(f, buf, sizeof buf - 1, &got, NULL);
  CloseHandle(f);
  buf[got] = '\0';
  recent_count = 0;
  char *cursor = buf;
  while (recent_count < RECENT_MAX && cursor && *cursor) {
    char *line = cursor;
    char *end = strpbrk(cursor, "\r\n");
    if (end) {
      *end = '\0';
      cursor = end + 1;
    } else
      cursor = NULL;
    size_t len = strlen(line);
    while (len && (line[len - 1] == '\r' || line[len - 1] == '\n'))
      line[--len] = '\0';
    if (*line && len < sizeof recent_paths[0]) {
      strcpy(recent_paths[recent_count],line);
      recent_count++;
    }
  }
}

static void recent_save(void) {
  char path[MAX_PATH];
  if (!recent_file(path, sizeof path))
    return;
  char dir[MAX_PATH];
  if (snprintf(dir, sizeof dir, "%s", path) >= (int)sizeof dir)
    return;
  char *slash = strrchr(dir, '\\');
  if (!slash)
    return;
  *slash = '\0'; /* dir now holds %APPDATA%\NonpareilPlus */
  char tmp[MAX_PATH];
  /* unique temporary name in the same directory, so the final
     MoveFileExA replace never crosses volumes */
  if (!GetTempFileNameA(dir, "rcs", 0, tmp))
    return;
  HANDLE f = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, NULL);
  if (f == INVALID_HANDLE_VALUE) {
    DeleteFileA(tmp);
    return;
  }
  bool ok = true;
  for (int i = 0; ok && i < recent_count; i++) {
    DWORD written = 0;
    DWORD length = (DWORD)strlen(recent_paths[i]);
    ok = WriteFile(f, recent_paths[i], length, &written, NULL) && written == length;
    if (ok) ok = WriteFile(f, "\r\n", 2, &written, NULL) && written == 2;
  }
  if (ok && !FlushFileBuffers(f)) ok = false;
  if (!CloseHandle(f)) ok = false;
  if (!ok) {
    DeleteFileA(tmp);
    return;
  }
  if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING))
    DeleteFileA(tmp);
}

/* Every window has its own copy of the list: a change starts from what the others have saved. */
static void recent_touch(const char *path) {
  /* The caller may point into recent_paths itself. Preserve the selected
     path before shifting the entries that contain it. */
  char selected[4096];
  snprintf(selected, sizeof selected, "%s", path);
  path = selected;
  recent_load();
  int existing = -1;
  for (int i = 0; i < recent_count; i++)
    if (lstrcmpiA(recent_paths[i], path) == 0)
      existing = i;
  if (existing == 0)
    return;
  int shift = existing > 0 ? existing :
              recent_count < RECENT_MAX ? recent_count : RECENT_MAX - 1;
  if (shift)
    memmove(recent_paths + 1, recent_paths,
            (size_t)shift * sizeof recent_paths[0]);
  if (existing < 0 && recent_count < RECENT_MAX)
    recent_count++;
  strncpy(recent_paths[0], path, sizeof recent_paths[0] - 1);
  recent_paths[0][sizeof recent_paths[0] - 1] = '\0';
  recent_save();
}

static void recent_forget(const char *path) {
  char selected[4096];   /* path may point into the list */
  snprintf(selected, sizeof selected, "%s", path);
  recent_load();
  for (int i = 0; i < recent_count; i++) {
    if (lstrcmpiA(recent_paths[i], selected)) continue;
    memmove(recent_paths + i, recent_paths + i + 1, (size_t)(recent_count - 1 - i) * sizeof recent_paths[0]);
    recent_count--;
    break;
  }
  recent_save();
}

/* A Recent Calculators entry by the calculator's full name, as the window's
   caption gives it ("HP-15C Programmable Scientific Calculator"), with its face's name when it
   isn't the Default one ("... (DM Style)"). A file that isn't one of the calculators here (a
   KML of the user's own, a V41 configuration, a saved state) shows its file name. */
static bool recent_same_path(const char *a, const char *b) {
  char x[4096], y[4096];
  if (!GetFullPathNameA(a, sizeof x, x, NULL)) snprintf(x, sizeof x, "%s", a);
  if (!GetFullPathNameA(b, sizeof y, y, NULL)) snprintf(y, sizeof y, "%s", b);
  for (char *p = x; *p; p++) if (*p == '/') *p = '\\';
  for (char *p = y; *p; p++) if (*p == '/') *p = '\\';
  return !lstrcmpiA(x, y);
}
static void recent_name(const char *path, char *out, size_t size) {
  for (unsigned i = 0; i < known_calculators.count; i++) {
    const np_known_calculator *item = &known_calculators.item[i];
    if (!item->title[0] || !recent_same_path(item->path, path)) continue;
    const char *face = item->pac_title[0] ? item->pac_title : item->label;
    if (*face && _stricmp(face, "Default"))
      snprintf(out, size, "%s%s (%s)", np_model_title_prefix(item->title), item->title, face);
    else
      snprintf(out, size, "%s%s", np_model_title_prefix(item->title), item->title);
    return;
  }
  const char *base = path;
  for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') base = p + 1;
  snprintf(out, size, "%s", base);
}

static void rebuild_recent_menu(HWND w) {
  HMENU file = GetSubMenu(np_main_menu(w), 0);
  HMENU recent = NULL;
  for (int i = GetMenuItemCount(file) - 1; i >= 0; i--) {
    char label[64];
    if (GetMenuStringA(file, i, label, sizeof label, MF_BYPOSITION) &&
        strcmp(label, "&Recent Calculators") == 0)
      recent = GetSubMenu(file, i);
  }
  if (!recent)
    return;
  for (int i = GetMenuItemCount(recent) - 1; i >= 0; i--)
    RemoveMenu(recent, i, MF_BYPOSITION);
  if (!recent_count) {
    AppendMenuA(recent, MF_STRING | MF_DISABLED | MF_GRAYED, 0, "(empty)");
    return;
  }
  for (int i = 0; i < recent_count; i++) {
    char name[320], label[700];
    recent_name(recent_paths[i], name, sizeof name);
    size_t used = (size_t)snprintf(label, sizeof label, "&%d ", i + 1);
    for (const char *p = name; *p && used + 2 < sizeof label; p++) {   /* a name's & is not a mnemonic */
      if (*p == '&') label[used++] = '&';
      label[used++] = *p;
    }
    label[used] = 0;
    AppendMenuA(recent, MF_STRING, RECENT_BASE + i, label);
  }
}

#include "win32_user_registers.h"
#include "win32_nut_ram.h"
#include "win32_debugger.h"
#include "win32_program_debugger.h"
static void legacy_debug_refresh(void) {
  if (user_stack_window) refresh_user_stack();
  if (nut_ram_window) nut_ram_refresh(false);
  if (app && debug_window) {
    char text[65536];
    if (memory_view)
      np_memory_debug(app, text, sizeof text);
    else
      np_debug(app, text, sizeof text);
    listing_text(debug_window, text);
  }
}
static void debug_refresh(void) {
  pd_refresh();
  db_refresh();
  legacy_debug_refresh();
}
static void breakpoint_refresh(HWND w) {
  int selected=(int)SendDlgItemMessage(w,5,LB_GETCURSEL,0,0);
  SendDlgItemMessage(w,5,LB_RESETCONTENT,0,0);
  if(!app)return;
  CheckDlgButton(w,8,sim_breakpoints_enabled(app->sim)?BST_CHECKED:BST_UNCHECKED);
  for(int i=0;i<sim_breakpoint_count(app->sim);i++) {
    char label[160],line[180];bool enabled;
    np_breakpoint_format(app,i,label,sizeof label);
    sim_breakpoint_get(app->sim,i,NULL,NULL,&enabled);
    snprintf(line,sizeof line,"[%c] %s",enabled?'x':' ',label);
    SendDlgItemMessageA(w,5,LB_ADDSTRING,0,(LPARAM)line);
  }
  if(selected>=0)SendDlgItemMessage(w,5,LB_SETCURSEL,selected,0);
}
static LRESULT CALLBACK breakpointproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    HINSTANCE instance = GetModuleHandle(NULL);
    CreateWindowA("STATIC","Hex, octal (50400o), 2#5100, HP-41 name or @moduleLabel",WS_CHILD|WS_VISIBLE,12,12,430,22,w,0,instance,0);
    CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"0000",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,12,38,210,26,w,(HMENU)1,instance,0);
    CreateWindowA("BUTTON","Set",WS_CHILD|WS_VISIBLE|WS_TABSTOP,232,38,90,28,w,(HMENU)2,instance,0);
    CreateWindowA("BUTTON","Clear address",WS_CHILD|WS_VISIBLE|WS_TABSTOP,332,38,110,28,w,(HMENU)3,instance,0);
    CreateWindowA("LISTBOX","",WS_CHILD|WS_VISIBLE|WS_BORDER|WS_VSCROLL|LBS_NOTIFY,12,80,430,160,w,(HMENU)5,instance,0);
    CreateWindowA("BUTTON","Enable / disable",WS_CHILD|WS_VISIBLE,12,250,140,28,w,(HMENU)6,instance,0);
    CreateWindowA("BUTTON","Remove selected",WS_CHILD|WS_VISIBLE,162,250,140,28,w,(HMENU)7,instance,0);
    CreateWindowA("BUTTON","Enable breakpoints",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,12,288,220,26,w,(HMENU)8,instance,0);
    CreateWindowA("STATIC","Run or Edit > Pause resumes from a breakpoint.",WS_CHILD|WS_VISIBLE,12,325,430,42,w,(HMENU)4,instance,0);
    breakpoint_refresh(w);return 0;
  }
  if(msg==WM_SHOWWINDOW&&wp){breakpoint_refresh(w);return 0;}
  if(msg==WM_COMMAND&&app) {
    int id=LOWORD(wp);bool ok=true;
    if(id==2||id==3) {
      WCHAR input[128]; char text[512];
      GetDlgItemTextW(w,1,input,ARRAYSIZE(input));
      if (!WideCharToMultiByte(CP_UTF8,0,input,-1,text,sizeof text,NULL,NULL)) return 0;
      if(id==2)ok=np_breakpoint_set(app,text);
      else {int bank;addr_t address;ok=np_breakpoint_parse(app,text,&bank,&address);if(ok)sim_clear_breakpoint_bank(app->sim,address,bank);}
      SetDlgItemTextA(w,4,ok?"Breakpoint list updated.":"Invalid address/name, or breakpoint list is full.");
    } else if(id==6||id==7) {
      int index=(int)SendDlgItemMessage(w,5,LB_GETCURSEL,0,0),bank;addr_t address;bool enabled;
      if(sim_breakpoint_get(app->sim,index,&address,&bank,&enabled)) {
        if(id==6)sim_breakpoint_set_enabled(app->sim,index,!enabled);
        else sim_clear_breakpoint_bank(app->sim,address,bank);
      }
    } else if(id==8)sim_breakpoints_enable(app->sim,IsDlgButtonChecked(w,8)==BST_CHECKED);
    else return DefWindowProc(w,msg,wp,lp);
    breakpoint_refresh(w);return 0;
  }
  if(msg==WM_DESTROY){breakpoint_window=NULL;return 0;}
  return DefWindowProc(w,msg,wp,lp);
}
/* A link form follows the calculator. Discard returns to the values the
   window opened with, or those of its last successful connection. */
static char link_values[NP_EDIT_SERIAL-NP_EDIT_HPIL+1][3][256];
static void link_accept(HWND w, np_tool_edit edit) {
  for (int id = 1; id <= (edit == NP_EDIT_HPIL ? 3 : 2); id++) {
    char *value = link_values[edit-NP_EDIT_HPIL][id-1];
    GetDlgItemTextA(w, id, value, sizeof link_values[0][0]);
    SendDlgItemMessage(w, id, EM_SETMODIFY, FALSE, 0);
  }
}
static LRESULT CALLBACK hpilproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE) {
    HINSTANCE inst = GetModuleHandle(NULL);
    const char *labels[] = {"Peer IPv4 address", "Outgoing TCP port",
                            "Incoming TCP port"};
    const char *defaults[] = {"127.0.0.1", "60001", "60000"};
    for (int i = 0; i < 3; i++) {
      CreateWindowA("STATIC", labels[i], WS_CHILD | WS_VISIBLE, 12, 16 + i * 35,
                    155, 25, w, NULL, inst, NULL);
      CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", defaults[i],
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 175,
                      12 + i * 35, 180, 26, w, (HMENU)(INT_PTR)(i + 1), inst,
                      NULL);
    }
    CreateWindowA("BUTTON", "Connect", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 12,
                  125, 100, 28, w, (HMENU)4, inst, NULL);
    CreateWindowA("BUTTON", "Disconnect", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                  125, 125, 110, 28, w, (HMENU)5, inst, NULL);
    CreateWindowA("STATIC", "Load the HP-IL module before connecting.",
                  WS_CHILD | WS_VISIBLE, 12, 170, 430, 55, w, (HMENU)6, inst,
                  NULL);
    CreateWindowA("BUTTON","Automatic IDY frames",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,12,225,280,26,w,(HMENU)7,inst,NULL);
    CheckDlgButton(w,7,app&&np_hpil_auto_idy_enabled(app->hpil_chip)?BST_CHECKED:BST_UNCHECKED);
    link_accept(w, NP_EDIT_HPIL);
    SetTimer(w, 1, 250, NULL);
    return 0;
  }
  if(msg==WM_COMMAND&&LOWORD(wp)==7&&app){np_hpil_auto_idy(app->hpil_chip,IsDlgButtonChecked(w,7)==BST_CHECKED);return 0;}
  if (msg == WM_TIMER) {
    EnableWindow(GetDlgItem(w,7),app&&app->hpil_chip&&!np_is_hp75(app)); /* IDY frames: the HP-41's HP-IL module */
    CheckDlgButton(w,7,app&&np_hpil_auto_idy_enabled(app->hpil_chip)?BST_CHECKED:BST_UNCHECKED);
    char text[240];
    snprintf(text, sizeof text, "Incoming port %u. %s",
             app ? np_hpil_tcp_port(app->hpil_link) : 0,
             app ? np_hpil_tcp_status(app->hpil_link) : "No calculator");
    SetDlgItemTextA(w, 6, text);
    return 0;
  }
  if (msg == WM_COMMAND && (LOWORD(wp) == 4 || LOWORD(wp) == 5)) {
    if (!app || !app->hpil_chip) {
      MessageBoxA(w, "Load an HP-41 and its HP-IL module first.", "HP-IL",
                  MB_ICONINFORMATION);
      return 0;
    }
    if (LOWORD(wp) == 5) {
      np_hpil_tcp_close(app->hpil_link);
      app->hpil_link = NULL;
      return 0;
    }
    char peer[64], out[16], in[16], *end1, *end2;
    GetDlgItemTextA(w, 1, peer, sizeof peer);
    GetDlgItemTextA(w, 2, out, sizeof out);
    GetDlgItemTextA(w, 3, in, sizeof in);
    unsigned long outgoing = strtoul(out, &end1, 10),
                  incoming = strtoul(in, &end2, 10);
    if (!*out || !*in || *end1 || *end2 || !outgoing || outgoing > 65535 ||
        incoming > 65535) {
      MessageBoxA(w,
                  "Enter valid TCP ports from 1 to 65535 (incoming 0 chooses a "
                  "free port).",
                  "HP-IL", MB_ICONERROR);
      return 0;
    }
    np_hpil_tcp_close(app->hpil_link);
    np_hpil_serial_close(app->hpil_serial_link);app->hpil_serial_link=NULL;
    app->hpil_link = np_hpil_tcp_open(app->sim, app->hpil_chip, peer,
                                      (unsigned)outgoing, (unsigned)incoming);
    if (!app->hpil_link)
      MessageBoxA(w,
                  "Cannot connect. Check the IPv4 address, peer, and incoming "
                  "port availability.",
                  "HP-IL", MB_ICONERROR);
    else link_accept(w, NP_EDIT_HPIL);
    return 0;
  }
  if(msg==WM_CLOSE&&!tool_may_close(w,NP_EDIT_HPIL))return 0;
  if (msg == WM_DESTROY) {
    KillTimer(w, 1);
    hpil_window = NULL;
    return 0;
  }
  return DefWindowProc(w, msg, wp, lp);
}
static LRESULT CALLBACK infraredproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_CREATE)
    SetWindowLongPtr(w,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT *)lp)->lpCreateParams);
  bool thermal=GetWindowLongPtr(w,GWLP_USERDATA)!=0;
  np_infrared_udp **link=app?(thermal?&app->thermal_link:&app->infrared_link):NULL;
  chip_t *chip=app?(thermal?app->printer_chip:app->infrared_chip):NULL;
  if (msg == WM_CREATE) {
    HINSTANCE inst = GetModuleHandle(NULL);
    const char *labels[] = {"Printer IPv4 address", "UDP port"};
    const char *values[] = {"127.0.0.1", "5025"};
    for (int i = 0; i < 2; i++) {
      CreateWindowA("STATIC", labels[i], WS_CHILD | WS_VISIBLE, 12, 16 + i * 35,
                    155, 25, w, NULL, inst, NULL);
      CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", values[i],
                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 175,
                      12 + i * 35, 180, 26, w, (HMENU)(INT_PTR)(i + 1), inst,
                      NULL);
    }
    CreateWindowA("BUTTON", "Connect", WS_CHILD | WS_VISIBLE | WS_TABSTOP, 12,
                  90, 100, 28, w, (HMENU)4, inst, NULL);
    CreateWindowA("BUTTON", "Disconnect", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                  125, 90, 110, 28, w, (HMENU)5, inst, NULL);
    CreateWindowA("STATIC", thermal?"Load the 82143A printer module first.":"Load the infrared printer module first.",
                  WS_CHILD | WS_VISIBLE, 12, 135, 430, 55, w, (HMENU)6, inst,
                  NULL);
    link_accept(w, thermal ? NP_EDIT_THERMAL : NP_EDIT_INFRARED);
    SetTimer(w, 1, 250, NULL);
    return 0;
  }
  if (msg == WM_TIMER) {
    SetDlgItemTextA(w, 6,
                    app ? np_infrared_udp_status(*link)
                        : "No calculator");
    return 0;
  }
  if (msg == WM_COMMAND && (LOWORD(wp) == 4 || LOWORD(wp) == 5)) {
    if (!app)
      return 0;
    if (LOWORD(wp) == 5) {
      np_infrared_udp_close(*link);
      *link = NULL;
      return 0;
    }
    char peer[64], port[16], *end;
    GetDlgItemTextA(w, 1, peer, sizeof peer);
    GetDlgItemTextA(w, 2, port, sizeof port);
    unsigned long number = strtoul(port, &end, 10);
    if (!chip || !*port || *end || !number || number > 65535) {
      MessageBoxA(
          w, "Load the matching printer module and enter a valid UDP port (1-65535).",
          "Printer connection", MB_ICONERROR);
      return 0;
    }
    np_infrared_udp_close(*link);
    if(thermal){np_thermal_serial_close(app->thermal_serial_link);app->thermal_serial_link=NULL;}
    *link = thermal ? np_thermal_udp_open(chip,peer,(unsigned)number)
                    : np_infrared_udp_open(chip,peer,(unsigned)number);
    if (!*link)
      MessageBoxA(w, "Cannot connect. Check the IPv4 address and port.",
                  "Printer connection", MB_ICONERROR);
    else link_accept(w, thermal ? NP_EDIT_THERMAL : NP_EDIT_INFRARED);
    return 0;
  }
  if(msg==WM_CLOSE&&!tool_may_close(w,thermal?NP_EDIT_THERMAL:NP_EDIT_INFRARED))return 0;
  if (msg == WM_DESTROY) {
    KillTimer(w, 1);
    if(thermal)thermal_window=NULL;else infrared_window=NULL;
    return 0;
  }
  return DefWindowProc(w, msg, wp, lp);
}
static LRESULT CALLBACK serialproc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 if(msg==WM_CREATE)SetWindowLongPtr(w,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT *)lp)->lpCreateParams);
 bool thermal=GetWindowLongPtr(w,GWLP_USERDATA)!=0;
 if(msg==WM_CREATE){
  HINSTANCE inst=GetModuleHandle(NULL);
  CreateWindowA("STATIC",thermal?"Printer serial device":"PIL-Box serial device",WS_CHILD|WS_VISIBLE,12,16,180,24,w,NULL,inst,NULL);
  CreateWindowA("EDIT","COM3",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,200,12,240,26,w,(HMENU)1,inst,NULL);
  CreateWindowA("STATIC",thermal?"Baud (default 9600)":"Baud (115200 or 230400)",WS_CHILD|WS_VISIBLE,12,53,185,24,w,NULL,inst,NULL);
  CreateWindowA("EDIT",thermal?"9600":"115200",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,200,49,150,26,w,(HMENU)2,inst,NULL);
  CreateWindowA("BUTTON","Connect",WS_CHILD|WS_VISIBLE,12,90,110,28,w,(HMENU)3,inst,NULL);
  CreateWindowA("BUTTON","Disconnect",WS_CHILD|WS_VISIBLE,134,90,110,28,w,(HMENU)4,inst,NULL);
  CreateWindowA("STATIC","Load the matching module first.",WS_CHILD|WS_VISIBLE,12,136,430,65,w,(HMENU)5,inst,NULL);
  link_accept(w, thermal ? NP_EDIT_SERIAL : NP_EDIT_PILBOX);
  SetTimer(w,1,250,NULL);return 0;
 }
 if(msg==WM_TIMER){SetDlgItemTextA(w,5,!app?"No calculator":thermal?np_thermal_serial_status(app->thermal_serial_link):np_hpil_serial_status(app->hpil_serial_link));return 0;}
 if(msg==WM_COMMAND&&app&&(LOWORD(wp)==3||LOWORD(wp)==4)){
  if(LOWORD(wp)==4){
   if(thermal){np_thermal_serial_close(app->thermal_serial_link);app->thermal_serial_link=NULL;}
   else{np_hpil_serial_close(app->hpil_serial_link);app->hpil_serial_link=NULL;}
   return 0;
  }
  char path[256],baud[24],*end;GetDlgItemTextA(w,1,path,sizeof path);GetDlgItemTextA(w,2,baud,sizeof baud);
  unsigned long rate=strtoul(baud,&end,10);
  bool supported=thermal?(rate==1200||rate==2400||rate==4800||rate==9600||rate==19200||rate==38400||rate==57600||rate==115200):(rate==115200||rate==230400);
  if(!*path||!*baud||*end||!supported||!(thermal?app->printer_chip:app->hpil_chip)){
   MessageBoxA(w,"Load the matching module and enter a serial device and supported baud rate.","Serial connection",MB_ICONERROR);return 0;
  }
  bool connected;
  if(thermal){
   np_thermal_serial_close(app->thermal_serial_link);app->thermal_serial_link=NULL;
   np_infrared_udp_close(app->thermal_link);app->thermal_link=NULL;
   app->thermal_serial_link=np_thermal_serial_open(app->printer_chip,path,(unsigned)rate);connected=app->thermal_serial_link!=NULL;
  }else{
   np_hpil_serial_close(app->hpil_serial_link);app->hpil_serial_link=NULL;
   np_hpil_tcp_close(app->hpil_link);app->hpil_link=NULL;
   app->hpil_serial_link=np_hpil_serial_open(app->sim,app->hpil_chip,path,(unsigned)rate);connected=app->hpil_serial_link!=NULL;
  }
  if(connected)link_accept(w, thermal ? NP_EDIT_SERIAL : NP_EDIT_PILBOX);
  if(!connected)MessageBoxA(w,"Cannot open serial device. Check its name, baud rate and availability.","Serial connection",MB_ICONERROR);
  return 0;
 }
 if(msg==WM_CLOSE&&!tool_may_close(w,thermal?NP_EDIT_SERIAL:NP_EDIT_PILBOX))return 0;
 if(msg==WM_DESTROY){KillTimer(w,1);if(thermal)thermal_serial_window=NULL;else serial_window=NULL;return 0;}
 return DefWindowProc(w,msg,wp,lp);
}
static bool memory_number(HWND w,int id,unsigned radix,uint64_t limit,uint64_t *out) {
 char text[64];GetDlgItemTextA(w,id,text,sizeof text);uint64_t value=0;
 if(!*text)return false;
 for(char *p=text;*p;p++) {
  unsigned d=*p>='0'&&*p<='9'?*p-'0':*p>='a'&&*p<='f'?*p-'a'+10:*p>='A'&&*p<='F'?*p-'A'+10:99;
  if(d>=radix||d>limit||value>(limit-d)/radix)return false;value=value*radix+d;
 }
 *out=value;return true;
}
static void memory_editor_refresh(HWND w) {
 if(!app)return;
 if(GetWindowLongPtr(w,GWLP_USERDATA)&1){
  bool hide=SendDlgItemMessage(w,15,BM_GETCHECK,0,0)==BST_CHECKED;
  size_t need=np_mem_blocks(app,hide,NULL,0);
  if(need<=4u*1024u*1024u){char *report=malloc(need+1);if(report){np_mem_blocks(app,hide,report,need+1);SetDlgItemTextA(w,20,report);free(report);}}
 }else{
  char report[65536]={0};np_mem_status status=np_mem_report(app,report,sizeof report);
  if(status!=NP_MEM_OK&&status!=NP_MEM_NO_ROOM)snprintf(report,sizeof report,"%s",np_mem_status_text(status));
  SetDlgItemTextA(w,20,report);
 }
 char alpha[NP_MEM_ALPHA_CAPACITY+1];
 if(!SendDlgItemMessage(w,7,EM_GETMODIFY,0,0)&&np_mem_alpha_read(app,alpha)==NP_MEM_OK)SetDlgItemTextA(w,7,alpha);
}
static LRESULT CALLBACK memoryeditproc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
 if(msg==WM_CREATE) {
  HINSTANCE h=GetModuleHandle(NULL);
  CreateWindowA("STATIC","RAM address (hex) / 56-bit value (hex)",WS_CHILD|WS_VISIBLE,12,12,430,22,w,0,h,0);
  CreateWindowA("EDIT","003",WS_CHILD|WS_VISIBLE|WS_BORDER,12,38,80,24,w,(HMENU)1,h,0);
  CreateWindowA("EDIT","00000000000000",WS_CHILD|WS_VISIBLE|WS_BORDER,102,38,210,24,w,(HMENU)2,h,0);
  CreateWindowA("BUTTON","Read",WS_CHILD|WS_VISIBLE,322,38,90,26,w,(HMENU)3,h,0);
  CreateWindowA("BUTTON","Write",WS_CHILD|WS_VISIBLE,422,38,90,26,w,(HMENU)4,h,0);
  CreateWindowA("STATIC","Flag (decimal)",WS_CHILD|WS_VISIBLE,12,78,130,22,w,0,h,0);
  CreateWindowA("EDIT","00",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_NUMBER,152,76,55,24,w,(HMENU)5,h,0);
  CreateWindowA("BUTTON","Set",WS_CHILD|WS_VISIBLE,222,76,90,26,w,(HMENU)6,h,0);
  CreateWindowA("BUTTON","Clear",WS_CHILD|WS_VISIBLE,322,76,90,26,w,(HMENU)8,h,0);
  CreateWindowA("STATIC","ALPHA",WS_CHILD|WS_VISIBLE,12,115,80,22,w,0,h,0);
  CreateWindowA("EDIT","",WS_CHILD|WS_VISIBLE|WS_BORDER,92,112,320,24,w,(HMENU)7,h,0);
  SendDlgItemMessage(w,7,EM_SETLIMITTEXT,NP_MEM_ALPHA_CAPACITY,0);
  SendDlgItemMessage(w,1,EM_SETLIMITTEXT,3,0);SendDlgItemMessage(w,2,EM_SETLIMITTEXT,14,0);SendDlgItemMessage(w,5,EM_SETLIMITTEXT,2,0);
  CreateWindowA("BUTTON","Write ALPHA",WS_CHILD|WS_VISIBLE,422,112,110,26,w,(HMENU)9,h,0);
  CreateWindowA("STATIC","X-memory file header (hex)",WS_CHILD|WS_VISIBLE,12,151,230,22,w,0,h,0);
  CreateWindowA("EDIT","",WS_CHILD|WS_VISIBLE|WS_BORDER,242,148,80,24,w,(HMENU)10,h,0);
  SendDlgItemMessage(w,10,EM_SETLIMITTEXT,3,0);
  CreateWindowA("BUTTON","Repair checksum",WS_CHILD|WS_VISIBLE,332,148,160,26,w,(HMENU)11,h,0);
  CreateWindowA("BUTTON","Refresh",WS_CHILD|WS_VISIBLE,12,184,100,26,w,(HMENU)12,h,0);
  CreateWindowA("BUTTON","RAM blocks",WS_CHILD|WS_VISIBLE,125,184,130,26,w,(HMENU)14,h,0);
  CreateWindowA("BUTTON","Hide empty registers",WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,265,184,230,26,w,(HMENU)15,h,0);
  SendDlgItemMessage(w,15,BM_SETCHECK,BST_CHECKED,0);
  CreateWindowA("STATIC","Edits leave execution paused.",WS_CHILD|WS_VISIBLE,12,220,510,22,w,(HMENU)13,h,0);
  CreateWindowA("EDIT","",WS_CHILD|WS_VISIBLE|WS_BORDER|ES_MULTILINE|ES_READONLY|WS_VSCROLL,12,250,530,325,w,(HMENU)20,h,0);
  memory_editor_refresh(w);return 0;
 }
 if(msg==WM_COMMAND&&app) {
  int id=LOWORD(wp);if(id<3||id>15||id==5||id==7||id==10||id==13)return DefWindowProc(w,msg,wp,lp);
  np_mem_status status=NP_MEM_BAD_VALUE;uint64_t address,value;
  if(id==4||id==6||id==8||id==9||id==11){
   np_release(app);sim_stop(app->sim);paused=true;
   CheckMenuItem(np_main_menu(GetWindow(w,GW_OWNER)),PAUSE,MF_BYCOMMAND|MF_CHECKED);
  }
  if(id==3||id==4){
   if(memory_number(w,1,16,0x3ff,&address)) {
    if(id==3){status=np_mem_read_register(app,(unsigned)address,&value);if(status==NP_MEM_OK){char text[20];snprintf(text,sizeof text,"%014llX",(unsigned long long)value);SetDlgItemTextA(w,2,text);}}
    else if(memory_number(w,2,16,UINT64_C(0xffffffffffffff),&value))status=np_mem_write_register(app,(unsigned)address,value);
   }
  }else if(id==6||id==8){if(memory_number(w,5,10,55,&address))status=np_mem_flag_write(app,(unsigned)address,id==6);}
  else if(id==9){char text[NP_MEM_ALPHA_CAPACITY+1];GetDlgItemTextA(w,7,text,sizeof text);status=np_mem_alpha_write(app,text);}
  else if(id==11){if(memory_number(w,10,16,0x3ff,&address))status=np_mem_xm_repair_checksum(app,(unsigned)address);}
  else if(id==14){LONG_PTR blocks=GetWindowLongPtr(w,GWLP_USERDATA)^1;SetWindowLongPtr(w,GWLP_USERDATA,blocks);SetDlgItemTextA(w,14,blocks?"Flags / ALPHA":"RAM blocks");status=NP_MEM_OK;}
  else if(id==12||id==15)status=NP_MEM_OK;
  if(status==NP_MEM_OK) {
   if(id==3||id==4)SendDlgItemMessage(w,1,EM_SETMODIFY,FALSE,0);
   int field=(id==3||id==4)?2:(id==6||id==8)?5:id==9?7:id==11?10:0;
   if(field)SendDlgItemMessage(w,field,EM_SETMODIFY,FALSE,0);
  }
  SetDlgItemTextA(w,13,np_mem_status_text(status));memory_editor_refresh(w);debug_refresh();return 0;
 }
 if(msg==WM_SHOWWINDOW&&wp){memory_editor_refresh(w);return 0;}
 if(msg==WM_CLOSE&&!tool_may_close(w,NP_EDIT_RAM))return 0;
 if(msg==WM_DESTROY)memory_edit_window=NULL;
 return DefWindowProc(w,msg,wp,lp);
}
#include "win32_modules.h"
#include "win32_wand.h"
/* Synchronous reads must reach the open tools before the next command,
   including Export. The HP-67/97 can finish later, on a timer tick. */
static void card_tools_changed(void) {
  if (!app) return;
  if (np_pm.window && app->programs_read != np_pm.programs_read) np_pm_memory_changed();
  if (wand_window) wand_fill();
  if (memory_edit_window) memory_editor_refresh(memory_edit_window);
  if (np_rw.window) np_rw_refresh();
  debug_refresh();
}
#include "win32_hp75_modules.h"
#include "win32_hp75_hpil.h"
static bool module_dialog_message(MSG *msg) {
  return (module_window && IsDialogMessage(module_window,msg)) ||
         (hp75_module_window && IsDialogMessage(hp75_module_window,msg)) ||
         (hp75_hpil_window && IsDialogMessage(hp75_hpil_window,msg));
}
#include "win32_hp75_load.h"
#include "win32_paper_window.h"
static void hp75_screen_menu(void) {
  if(!hp75_screen_popup)return;
  int choice=np_hp75_screen_choice(app);
  for(unsigned i=0;i<np_hp75_screen_size_count;i++)
    CheckMenuItem(hp75_screen_popup,HP75_SCREEN_BASE+1+i,MF_BYCOMMAND|(choice==(int)i+1?MF_CHECKED:MF_UNCHECKED));
  CheckMenuItem(hp75_screen_popup,HP75_KEY_HINTS,MF_BYCOMMAND|(np_hp75_key_hints(app)?MF_CHECKED:MF_UNCHECKED));
  for(int i=0;i<NP_HP75_FONT_COUNT;i++)
    CheckMenuItem(hp75_screen_popup,HP75_FONT_BASE+i,MF_BYCOMMAND|(np_hp75_screen_font()==i?MF_CHECKED:MF_UNCHECKED));
}
static void printer_mode_menu(HWND w) {
  int mode = np_printer_mode(app, -1);
  for (int i = 0; i < 3; i++)
    CheckMenuItem(np_main_menu(w), PRINTER_MODE_BASE + i,
                  MF_BYCOMMAND | (mode == i ? MF_CHECKED : MF_UNCHECKED));
}
static bool module_report_full;
static void show_module_report(HWND w,bool full) {
  module_report_full=full;
  if(IsWindow(module_info_window))SetDlgItemTextW(module_info_window,1,L"");
  size_t need=full?np_module_report(app,NULL,0):np_module_pages(app,NULL,0);
  if(need>4u*1024u*1024u){MessageBoxA(w,"Module report is too large.","Module information",MB_ICONERROR);return;}
  char *text=malloc(need+1);if(!text)return;
  if(full)np_module_report(app,text,need+1);else np_module_pages(app,text,need+1);
  listing_open(w,&module_info_window,np_ux_tools[full?NP_UX_MODULE_INFO:NP_UX_ROM_PAGES].title,150,150,820,680,false,WS_HSCROLL|ES_AUTOHSCROLL);
  /* The report is UTF-8 (V41 R9N Unicode FAT names). */
  int wide_len=MultiByteToWideChar(CP_UTF8,0,text,-1,NULL,0);
  wchar_t *wide=wide_len>0?malloc((size_t)wide_len*sizeof *wide):NULL;
  if(wide&&MultiByteToWideChar(CP_UTF8,0,text,-1,wide,wide_len)>0)SetDlgItemTextW(module_info_window,1,wide);
  else SetDlgItemTextA(module_info_window,1,text);
  free(wide);free(text);
}

static HWND link_editor(np_tool_edit edit) {
  HWND links[]={hpil_window,serial_window,infrared_window,thermal_window,thermal_serial_window};
  return links[edit-NP_EDIT_HPIL];
}

static bool tool_pending(void *context,np_tool_edit edit) {
  (void)context;
  switch(edit) {
  case NP_EDIT_PROGRAM:return np_pm_has_edits();
  case NP_EDIT_STACK:
    if(!user_stack_window)return false;
    for(int i=0;i<STACK_ROWS;i++)if(stack_panel.stack_dirty[i])return true;
    return stack_panel.register_dirty || matrices.dirty;
  case NP_EDIT_REGISTERS:return np_rw.window && np_rw_dirty();
  case NP_EDIT_DEBUGGER:return debugger.window && debugger.edit_list && SendMessage(db_control(DB_VALUE),EM_GETMODIFY,0,0);
  case NP_EDIT_HPIL:case NP_EDIT_PILBOX:case NP_EDIT_INFRARED:case NP_EDIT_THERMAL:case NP_EDIT_SERIAL:{
    HWND link=link_editor(edit);
    if(IsWindowVisible(link))for(int i=1;i<=(edit==NP_EDIT_HPIL?3:2);i++)
      if(SendDlgItemMessage(link,i,EM_GETMODIFY,0,0))return true;
    return false;
  }
  case NP_EDIT_COUNT:return false;
  case NP_EDIT_NUT:return nut_ram_window && TreeView_GetEditControl(nut_ram.tree);
  case NP_EDIT_RAM:return memory_edit_window && SendDlgItemMessage(memory_edit_window,2,EM_GETMODIFY,0,0);
  case NP_EDIT_ALPHA:return memory_edit_window && SendDlgItemMessage(memory_edit_window,7,EM_GETMODIFY,0,0);
  case NP_EDIT_FLAG:return false; /* Windows applies Set and Clear immediately. */
  }
  return false;
}

/* Only a user's Close comes through here. An approved change of calculator
   already covered all its windows in one question. */
static INT_PTR CALLBACK close_tool_dialog(HWND d,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_INITDIALOG) {
    char title[256],text[400];
    GetWindowTextA(GetWindow(d,GW_OWNER),title,sizeof title);
    SetWindowTextA(d,"Unapplied edits");
    SetWindowPos(d,NULL,0,0,460,168,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    snprintf(text,sizeof text,lp?"Apply your edits before closing %s?":"Discard your edits and close %s?",title);
    modules_control(d,"STATIC",text,SS_EDITCONTROL|SS_NOPREFIX,16,14,416,58,0);
    if(lp)modules_control(d,"BUTTON","Apply",WS_TABSTOP,86,80,100,28,IDYES);
    modules_control(d,"BUTTON","Discard edits",WS_TABSTOP,194,80,130,28,IDNO);
    HWND cancel=modules_control(d,"BUTTON","Cancel",BS_DEFPUSHBUTTON|WS_TABSTOP,332,80,96,28,IDCANCEL);
    tool_scale(d);
    SendMessage(d,DM_SETDEFID,IDCANCEL,0);
    SetFocus(cancel);
    return FALSE;
  }
  if(msg==WM_COMMAND&&HIWORD(wp)==BN_CLICKED&&(LOWORD(wp)==IDYES||LOWORD(wp)==IDNO||LOWORD(wp)==IDCANCEL)) {
    EndDialog(d,LOWORD(wp));
    return TRUE;
  }
  return FALSE;
}

static bool window_pending(np_tool_edit edit) {
  return tool_pending(NULL,edit)||(edit==NP_EDIT_RAM&&tool_pending(NULL,NP_EDIT_ALPHA));
}

/* Use each window's normal validation and write path. Stop on the first
   rejected value, leaving that and all remaining fields in the window. */
static bool apply_tool(HWND w,np_tool_edit edit) {
  switch(edit) {
  case NP_EDIT_PROGRAM:return np_pm_apply_pending();
  case NP_EDIT_STACK:
    if(stack_panel.owner!=calculator_number)return false;
    for(int i=0;i<STACK_ROWS;i++)if(stack_panel.stack_dirty[i]) {
      stack_set(i);
      if(stack_panel.stack_dirty[i])return false;
    }
    if(stack_panel.register_dirty)stack_set(-1);
    if(!stack_panel.register_dirty&&matrices.dirty)matrix_set();
    break;
  case NP_EDIT_REGISTERS:
    for(int i=0;i<np_rw.visible;i++)if(np_rw.slots[i].dirty) {
      SendMessage(w,WM_COMMAND,NP_RW_APPLY_ID+i,0);
      if(np_rw.slots[i].dirty)return false;
    }
    break;
  case NP_EDIT_DEBUGGER:SendMessage(w,WM_COMMAND,DB_WRITE,0);break;
  case NP_EDIT_RAM:
    if(tool_pending(NULL,NP_EDIT_RAM))SendMessage(w,WM_COMMAND,4,0);
    if(!tool_pending(NULL,NP_EDIT_RAM)&&tool_pending(NULL,NP_EDIT_ALPHA))SendMessage(w,WM_COMMAND,9,0);
    break;
  default:return false;
  }
  return !window_pending(edit);
}

static bool tool_may_close(HWND w,np_tool_edit edit) {
  if(asking_tool)return false;
  if(!app||!window_pending(edit))return true;
  /* Connecting to a device is a separate action, never a side effect of Close. */
  bool apply=!held_draft(w)&&edit<NP_EDIT_HPIL&&
             (edit!=NP_EDIT_PROGRAM||(np_pm.ready&&!np_pm.changed_under_draft));
  struct { DLGTEMPLATE t; WORD menu,cls,title; } tpl={{0},0,0,0};
  tpl.t.style=DS_MODALFRAME|DS_CENTER|WS_POPUP|WS_CAPTION|WS_SYSMENU;
  tpl.t.cx=218;tpl.t.cy=82;
  const unsigned before=calculator_number;
  asking_tool=true;
  int answer=(int)DialogBoxIndirectParamA(GetModuleHandle(NULL),&tpl.t,w,close_tool_dialog,apply);
  bool close=false;
  if(before==calculator_number&&IsWindow(w)&&app) {
    close=answer==IDNO||(answer==IDYES&&apply&&!held_draft(w)&&apply_tool(w,edit));
  }
  asking_tool=false;
  return close&&before==calculator_number&&IsWindow(w);
}

/* Leave drafts in place until the switch actually succeeds. A canceled question
   or a bad file must leave the editor usable on the current calculator. */
static bool tools_may_go(HWND w) {
  if(asking_tool)return false;
  if(!app)return true;
  char message[512];WCHAR question[512];
  if(!np_tool_question(message,sizeof message,NULL,tool_pending))return true;
  MultiByteToWideChar(CP_UTF8,0,message,-1,question,ARRAYSIZE(question));
  const unsigned before=calculator_number;
  asking_tool=true;
  int answer=MessageBoxW(w,question,L"Discard edits?",MB_OKCANCEL|MB_ICONQUESTION|MB_DEFBUTTON2);
  asking_tool=false;
  return answer==IDOK && before==calculator_number;
}

/* Use the menu's test on the final calculator, including any restored modules.
   A restore can reuse both the model name and the application pointer. */
static void follow_calculator(HWND w,bool board) {
  const struct { HWND window; np_tool_edit edit; } editors[]={
    {np_pm.window,NP_EDIT_PROGRAM},{user_stack_window,NP_EDIT_STACK},
    {np_rw.window,NP_EDIT_REGISTERS},{debugger.window,NP_EDIT_DEBUGGER}
  };
  for(unsigned i=0;i<ARRAYSIZE(editors);i++){
    HWND editor=editors[i].window;
    hold_tool(editor,board&&(held_draft(editor)||tool_pending(NULL,editors[i].edit)));
  }
  if(held_draft(np_rw.window))EnableWindow(np_rw.discard,TRUE);
  snprintf(tool_model,sizeof tool_model,"%s",np_active_model(app));
  ++calculator_number;
  unsigned cap=np_capabilities(app);
  const struct { HWND window; UINT command; } tools[]={
    {np_pm.window,PROGRAM_MEMORY},{pd.window,PROGRAM_DEBUGGER},{user_stack_window,USER_STACK},
    {nut_ram_window,NUT_RAM},{debug_window,MEMORY},{memory_edit_window,MEMORY_EDIT},
    {module_window,MODULE_OPEN},{module_info_window,MODULE_REPORT},
    {hp75_module_window,HP75_MODULES},{hp75_hpil_window,HP75_HPIL},{paper_window,PAPER},
    {hpil_window,HPIL},{serial_window,PILBOX_SERIAL},{infrared_window,INFRARED},
    {thermal_window,THERMAL_UDP},{thermal_serial_window,THERMAL_SERIAL}
  };
  if(nut_ram_window && TreeView_GetEditControl(nut_ram.tree))TreeView_EndEditLabelNow(nut_ram.tree,TRUE);
  for(unsigned i=0;i<ARRAYSIZE(tools);i++)
    if(IsWindow(tools[i].window)&&!held_draft(tools[i].window)&&!menu_capable(tools[i].command,NULL,cap))DestroyWindow(tools[i].window);
  if(np_pm.window&&!held_draft(np_pm.window))np_pm_follow();
  if(np_cl.window && !menu_capable(CARD_LIBRARY,NULL,cap))SendMessage(np_cl.window,WM_CLOSE,0,0);
  np_cl_clear_active();
  if(IsWindowVisible(np_pl.window)){np_pl.model[0]=0;np_pl_status("");}
  capabilities_menu(w);
  if(!held_draft(np_rw.window)){np_rw_discard();np_win32_registers_changed();}
  if(user_stack_window&&!held_draft(user_stack_window))matrices.dirty=false;
  if(debug_window)SetWindowTextA(debug_window,(cap&NP_CAP_HP41)?"RAM and HP-41 Stack":"RAM");
  if(memory_edit_window) {
    SetDlgItemTextA(memory_edit_window,1,"003");
    SetDlgItemTextA(memory_edit_window,2,"");
    SetDlgItemTextA(memory_edit_window,5,"00");
    SetDlgItemTextA(memory_edit_window,7,"");
    SetDlgItemTextA(memory_edit_window,10,"");
    SetDlgItemTextA(memory_edit_window,13,"Edits leave execution paused.");
    memory_editor_refresh(memory_edit_window);
  }
  for(int p=1;p<=4;p++)modules_pending[p]=-1;
  if(module_window) {
    modules_status(module_window,"");
    modules_refresh(module_window);
    if(module_browser_window)browser_fill();
  }
  if(module_info_window)show_module_report(w,module_report_full);
  if(hp75_module_window){hp75_modules_status(hp75_module_window,"");hp75_modules_refresh(hp75_module_window);}
  if(hp75_hpil_window){hp75_hpil_status(hp75_hpil_window,"");hp75_hpil_refresh(hp75_hpil_window);}
  if(breakpoint_window) {
    SetDlgItemTextA(breakpoint_window,1,"0000");
    SetDlgItemTextA(breakpoint_window,4,"Run or Edit > Pause resumes from a breakpoint.");
    SendDlgItemMessage(breakpoint_window,5,LB_SETCURSEL,(WPARAM)-1,0);
    breakpoint_refresh(breakpoint_window);
  }
  if(stepn_window){
    SetDlgItemTextA(stepn_window,1,"100");SetDlgItemTextA(stepn_window,3,"");
  }
  if(trace_window){
    SetDlgItemTextA(trace_window,20,"0000");SetDlgItemTextA(trace_window,21,"FFFF");
    SendDlgItemMessage(trace_window,22,CB_SETCURSEL,0,0);
  }
  for(int i=NP_EDIT_HPIL;i<=NP_EDIT_SERIAL;i++){
    HWND link=link_editor((np_tool_edit)i);
    if(!link)continue;
    for(int id=1;id<=(i==NP_EDIT_HPIL?3:2);id++)
      if(SendDlgItemMessage(link,id,EM_GETMODIFY,0,0))SetDlgItemTextA(link,id,link_values[i-NP_EDIT_HPIL][id-1]);
  }
  HWND timers[]={trace_window,hpil_window,serial_window,infrared_window,thermal_window,thermal_serial_window};
  for(unsigned i=0;i<ARRAYSIZE(timers);i++)if(IsWindow(timers[i]))SendMessage(timers[i],WM_TIMER,1,0);
  if(paper_window){InvalidateRect(paper_window,NULL,TRUE);UpdateWindow(paper_window);}
  db_calculator_changed();
  pd_refresh();
  legacy_debug_refresh();
  back_follow();
}

#include "win32_settings_ui.h"
static void about_open_licenses(HWND owner) {
  WCHAR path[4096];
  DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
  WCHAR *leaf = length && length < ARRAYSIZE(path) ? wcsrchr(path, L'\\') : NULL;
  if (leaf && ARRAYSIZE(path) - (leaf + 1 - path) >= ARRAYSIZE(L"LICENSES\\index.html")) {
    wcscpy(leaf + 1, L"LICENSES\\index.html");
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES &&
        (INT_PTR)ShellExecuteW(owner, L"open", path, NULL, NULL, SW_SHOWNORMAL) > 32)
      return;
  }
  MessageBoxW(owner, L"The bundled license index could not be opened.",
              L"Licenses and credits", MB_OK | MB_ICONERROR);
}

static INT_PTR CALLBACK about_dialog(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_INITDIALOG:
    if (debug_pacs) {
      HWND details = GetDlgItem(dialog, NP_ABOUT_DETAILS);
      ShowWindow(GetDlgItem(dialog, NP_ABOUT_TEXT), SW_HIDE);
      SetWindowTextW(details, (const WCHAR *)lp);
      ShowWindow(details, SW_SHOW);
    } else {
      ShowWindow(GetDlgItem(dialog, NP_ABOUT_DETAILS), SW_HIDE);
      SetDlgItemTextW(dialog, NP_ABOUT_TEXT, (const WCHAR *)lp);
    }
    SetFocus(GetDlgItem(dialog, IDOK));
    return FALSE;
  case WM_COMMAND:
    switch (LOWORD(wp)) {
    case IDOK:
    case IDCANCEL:
      EndDialog(dialog, LOWORD(wp));
      return TRUE;
    case NP_ABOUT_LICENSES:
      about_open_licenses(dialog);
      return TRUE;
    }
    break;
  }
  return FALSE;
}

static void about_show(HWND owner) {
  char text[8192];
  WCHAR wide[8192];
  size_t used=np_about_windows(text,sizeof text);
  if (used >= sizeof text) return;
  if (debug_pacs && pac_search_root[0]) {
    used+=snprintf(text+used,sizeof text-used,
                   "\n\nFaceplate pacs searched beside faceplates in %s"
                   "\n(faceplate-pacs and */faceplate-pacs).",pac_search_root);
    for (unsigned i=0; i<known_calculators.count && used<sizeof text-1; ++i) {
      const np_known_calculator *item=&known_calculators.item[i];
      if (!item->pac[0]) continue;
      unsigned j=0;
      while (j<i && strcmp(item->pac,known_calculators.item[j].pac)) j++;
      if (j==i) {
        char path[4096];
        strcpy(path,item->path);settings_parent(path);settings_parent(path);
        const char *title=item->pac_title[0]?item->pac_title:item->label;
        used+=snprintf(text+used,sizeof text-used,"\n%s: %s/manifest.xml",title,path);
      }
    }
  } else if (debug_pacs) snprintf(text+used,sizeof text-used,"\n\nCould not locate faceplates or calculators beside the executable or in the working directory.");
  if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, ARRAYSIZE(wide))) return;

  DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(NP_ABOUT_DIALOG),
                  owner, about_dialog, (LPARAM)wide);
}

/* A state file: File > Open State, dropped on the window, or named on the command line. */
static bool state_open(HWND w,const char *path) {
  if(!settings_restore_state(w,path))return false;
  state_remember(app->kml->model,path);
  return true;
}

/* When a press was made, for np_input_time: its message's time. A character is
   posted only as its WM_KEYDOWN is handled, so it has that one's. */
static void press_time(UINT msg) {
  static double key_time;
  if (msg == WM_KEYDOWN) key_time = (DWORD)GetMessageTime() / 1000.0;
  if (msg == WM_KEYDOWN || msg == WM_CHAR) np_input_time(app, key_time);
  else if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)
    np_input_time(app, (DWORD)GetMessageTime() / 1000.0);
}
static LRESULT CALLBACK wndproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  press_time(msg);
  /* What opens a calculator needs the startup read of the catalog to be done. Of the menus, only
     Choose Calculator itself waits for it, for two seconds at most (known_menu_open). */
  if(known_thread&&(msg==WM_COMMAND||msg==WM_COPYDATA||msg==WM_DROPFILES))known_join();
  switch (msg) {
  case KNOWN_READY:
    if(menu_is_open(known_menu))known_join();   /* listed when it is closed */
    else known_refresh();
    rebuild_recent_menu(w);return 0;
  case WM_UNINITMENUPOPUP:
    if((HMENU)wp==known_menu&&!known_thread&&known_listed!=known_menu)known_refresh();
    if((HMENU)wp==firmware_menu&&firmware_kept)PostMessage(w,FIRMWARE_READY,0,0);
    break;
  case FIRMWARE_READY:firmware_ready(w);return 0;
  case WM_ACTIVATEAPP:
    if(wp)firmware_wanted=true;   /* files may have been put beside a calculator meanwhile */
    break;
  case WM_SETTINGCHANGE:
    /* The main class is ANSI. User32 translates the broadcast string. */
    if (wp == SPI_SETHIGHCONTRAST || !lp || !lstrcmpiA((LPCSTR)lp, "ImmersiveColorSet"))
      np_theme_refresh();
    break;
  case NP_PASTE_NOTICE:clipboard_show_notice(w);return 0;
  case WM_APP+41:
    clipboard_cancel(w,false);
    {
    RECT r;GetClientRect(w,&r);
    double sx=app?r.right/(double)base_width():1;
    double sy=app?(r.bottom-(int)wp)/(double)base_height():1;
    if((int)wp!=np_cl_strip_height())fit_scale(w,sx<sy?sx:sy);
    last_tick=GetTickCount64();card_tools_changed();return 0;
  }
  case WM_ERASEBKGND:return 1;
  case WM_NCCALCSIZE:
    /* No title bar means no strip of frame either; the client area
       takes the sizing border too (a menu bar, if shown, keeps its place). */
    if(wp&&!(window_settings.flags&NP_WS_TITLE)&&!IsZoomed(w)) {
      RECT *r=&((NCCALCSIZE_PARAMS*)lp)->rgrc[0];RECT outer=*r;
      LRESULT result=DefWindowProcA(w,msg,wp,lp);
      r->left=outer.left;r->right=outer.right;r->bottom=outer.bottom;
      if(!GetMenu(w))r->top=outer.top;
      return result;
    }
    break;
  case WM_NCHITTEST:
    /* The sizing border is now inside the client area: keep its grips. */
    if(!(window_settings.flags&NP_WS_TITLE)&&!IsZoomed(w)) {
      LRESULT hit=DefWindowProcA(w,msg,wp,lp);
      /* The client owns the drag when both bars are gone. This also keeps
         the resize loop in Nonpareil on Wine, whose window manager otherwise
         handles the non-client drag without sending WM_SIZING. */
      if(borderless_resize(w))return hit;
      if(hit==HTCLIENT) {
        RECT o;GetWindowRect(w,&o);int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp),b=6;
        bool l=x<o.left+b,rt=x>=o.right-b,t=y<o.top+b,bt=y>=o.bottom-b;
        if(t&&l)return HTTOPLEFT;if(t&&rt)return HTTOPRIGHT;if(bt&&l)return HTBOTTOMLEFT;if(bt&&rt)return HTBOTTOMRIGHT;
        if(l)return HTLEFT;if(rt)return HTRIGHT;if(t)return HTTOP;if(bt)return HTBOTTOM;
      }
      return hit;
    }
    break;
  case WM_GETMINMAXINFO: {
    MINMAXINFO *limits=(MINMAXINFO*)lp;
    limits->ptMaxTrackSize.x=8192;limits->ptMaxTrackSize.y=8192;return 0;
  }
  case WM_SIZING:
    /* Keep the skin's aspect while the user drags, so there are no bars.
       The frame is measured on the live window (a wrapped menu bar counts).
       An adaptive face takes any shape (re-laid out on WM_SIZE) unless Keep
       Proportions is on; Ctrl held during the drag switches. The
       sizing loop keeps the thread's key state current, so GetKeyState
       sees Ctrl pressed before or during the drag. */
    if(app&&app->width>0&&app->height>0) {
      RECT outer,client,*proposed=(RECT*)lp;
      GetWindowRect(w,&outer);
      GetClientRect(w,&client);
      long frame_w=outer.right-outer.left-client.right;
      long frame_h=outer.bottom-outer.top-client.bottom;
      int strip=np_cl_strip_height();
      long min_w=GetSystemMetrics(SM_CXMINTRACK),min_h=GetSystemMetrics(SM_CYMINTRACK);
      /* Bitmap faces snap to the 0.5x and half-step sizes;
         an adaptive face takes any size. */
      double snap=borderless_resize(w)&&!np_is_adaptive(app)?one_x_scale(w):0;
      np_sizing_rect r={proposed->left,proposed->top,proposed->right,proposed->bottom};
      if(np_keep_proportions(np_is_adaptive(app),keep_proportions,GetKeyState(VK_CONTROL)<0)) {
        np_aspect_sizing_snap((int)wp,&r,frame_w,frame_h,strip,
                              base_width(),base_height(),min_w,min_h,snap);
      } else if(snap>0) {
        /* Snap only the axes this edge is dragging. */
        int edge=(int)wp;
        if(edge!=WMSZ_TOP&&edge!=WMSZ_BOTTOM) {
          long width=frame_w+lround(base_width()*np_snap_resize_scale(
            (r.right-r.left-frame_w)/(double)base_width(),snap));
          if(width>=min_w) {
            if(edge==WMSZ_LEFT||edge==WMSZ_TOPLEFT||edge==WMSZ_BOTTOMLEFT)r.left=r.right-width;
            else r.right=r.left+width;
          }
        }
        if(edge!=WMSZ_LEFT&&edge!=WMSZ_RIGHT) {
          long height=frame_h+strip+lround(base_height()*np_snap_resize_scale(
            (r.bottom-r.top-frame_h-strip)/(double)base_height(),snap));
          if(height>=min_h) {
            if(edge==WMSZ_TOP||edge==WMSZ_TOPLEFT||edge==WMSZ_TOPRIGHT)r.top=r.bottom-height;
            else r.bottom=r.top+height;
          }
        }
      } else break;
      *proposed=(RECT){r.left,r.top,r.right,r.bottom};
      return TRUE;
    }
    break;
  case WM_DPICHANGED: {
    const RECT *next=(const RECT *)lp;
    bool keep_pixels=app && !np_is_adaptive(app) && *current_pack() && !IsZoomed(w) && !IsIconic(w);
    double scale=keep_pixels?current_scale(w):0;
    SetWindowPos(w,NULL,next->left,next->top,next->right-next->left,next->bottom-next->top,
                 SWP_NOZORDER|SWP_NOACTIVATE);
    if(keep_pixels)fit_scale(w,scale);
    return 0;
  }
  case WM_SIZE:
    if(wp!=SIZE_MINIMIZED) {
      resize_adaptive_client(w);
      shape_window(w);
      InvalidateRect(w,NULL,FALSE);
    }
    return 0;
  case WM_ENTERSIZEMOVE:clipboard_cancel(w,false);return 0;
  case WM_ENTERMENULOOP:clipboard_cancel(w,false);return 0;
  case WM_EXITSIZEMOVE:
    remember_scale(w);
    return 0;
  case WM_MENUCOMMAND:
    if((HMENU)lp==firmware_menu) {
      UINT id=GetMenuItemID(firmware_menu,(int)wp);
      if(id==FIRMWARE_ITEM)firmware_choose(w,(int)wp);
      else if(id==LP_NO_SLEEP || id==LP_GUISE)SendMessage(w,WM_COMMAND,id,0);
      return 0;
    }
    break;
  case WM_INITMENUPOPUP:
    if (app) CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(sim_running(app->sim)?MF_UNCHECKED:MF_CHECKED));
    if (GetMenuState((HMENU)wp,CARD_NEW,MF_BYCOMMAND)!=(UINT)-1) {
      ModifyMenuA((HMENU)wp,CARD_NEW,MF_BYCOMMAND|MF_STRING,CARD_NEW,
                  np_card_band(app) ? "Remove Card" : "Insert Blank Card");   /* a shown card too (548c) */
      EnableMenuItem((HMENU)wp,CARD_RECORD,MF_BYCOMMAND|(np_card_writable(app) && !app->card_busy ? MF_ENABLED : MF_GRAYED));
      EnableMenuItem((HMENU)wp,CARD_LABEL,MF_BYCOMMAND|(np_card_band(app) ? MF_ENABLED : MF_GRAYED));
      EnableMenuItem((HMENU)wp,CARD_SAVE,MF_BYCOMMAND|(card_returned() ? MF_ENABLED : MF_GRAYED));
    }
    if((HMENU)wp==known_menu)known_menu_open();
    if((HMENU)wp==docs_menu)docs_menu_refresh();
    if((HMENU)wp==help_menu) {
      np_doc_link first[1];
      EnableMenuItem(help_menu,0,MF_BYPOSITION|(np_docs_links(app,first,1)?MF_ENABLED:MF_GRAYED));
    }
    if((HMENU)wp==firmware_menu)firmware_refresh();
    if((HMENU)wp==variant_menu || (HMENU)wp==skin_menu)appearance_refresh((HMENU)wp);
    printer_mode_menu(w);
    if((HMENU)wp==hp75_screen_popup)hp75_screen_menu();
    if((HMENU)wp==hp41_font_popup)hp41_font_menu();
    if((HMENU)wp==view_menu){overlay_menu_sync();zoom_menu_refresh(w);compact_menu_sync(w);}
    keymap_labels_menu_sync(w);
    EnableMenuItem(np_main_menu(w),BACK_VIEW,MF_BYCOMMAND|(back_available()?MF_ENABLED:MF_GRAYED));
    /* Checked while the label's window is open. */
    CheckMenuItem(np_main_menu(w),BACK_VIEW,MF_BYCOMMAND|(IsWindow(back_window)?MF_CHECKED:MF_UNCHECKED));
    EnableMenuItem(np_main_menu(w),KEEP_PROPORTIONS,MF_BYCOMMAND|(app&&np_is_adaptive(app)?MF_ENABLED:MF_GRAYED));
    EnableMenuItem(np_main_menu(w),ORIENTATION_LOCK,MF_BYCOMMAND|(app&&np_has_two_orientations(app)?MF_ENABLED:MF_GRAYED));
    if((HMENU)wp==view_menu) {
      char pair[4096];
      bool can_rotate=app&&(np_has_two_orientations(app)||
                           (!np_is_adaptive(app)&&paired_orientation(pair,sizeof pair)));
      EnableMenuItem(view_menu,ROTATE_ORIENTATION,MF_BYCOMMAND|(can_rotate?MF_ENABLED:MF_GRAYED));
    }
    /* Read Card and Write Card move a program card's contents (.raw) in and out
       of program memory directly, so they work on any HP-41, with or without the 82104A
       (147 had grayed Read Card without it). */
    {
      int variants=appearance_variant_count(current_pack());
      HMENU top=np_main_menu(w);
      for(int m=0;top&&m<GetMenuItemCount(top);m++) {
        HMENU parent=GetSubMenu(top,m);
        for(int i=0;parent&&i<GetMenuItemCount(parent);i++) {
          HMENU sub=GetSubMenu(parent,i);
          if(sub==firmware_menu && parent==(HMENU)wp) {firmware_wanted=true;firmware_item(w);}
          if(sub==variant_menu)EnableMenuItem(parent,(UINT)i,MF_BYPOSITION|(variants>0?MF_ENABLED:MF_GRAYED));
        }
      }
    }
    calculator_menus(w);
    /* With Single Instance, a new process would only bring this window forward. */
    EnableMenuItem(np_main_menu(w),NEW_WINDOW,MF_BYCOMMAND|((window_settings.flags&NP_WS_SINGLE)?MF_GRAYED:MF_ENABLED));
    CheckMenuItem(np_main_menu(w),ORIENTATION_LOCK,MF_BYCOMMAND|(app&&np_orientation_lock(app)?MF_CHECKED:MF_UNCHECKED));
    CheckMenuItem(np_main_menu(w),KEEP_PROPORTIONS,MF_BYCOMMAND|(keep_proportions?MF_CHECKED:MF_UNCHECKED));
    /* Magnify Display needs an open calculator (every model has
       a display); the choice is remembered per model. */
    /* The HP-75C's LCD line already fills its glass: Magnify Display has no digits to grow. */
    EnableMenuItem(np_main_menu(w),MAGNIFY_DISPLAY,MF_BYCOMMAND|(app&&!np_is_hp75(app)?MF_ENABLED:MF_GRAYED));
    CheckMenuItem(np_main_menu(w),MAGNIFY_DISPLAY,MF_BYCOMMAND|(app&&np_magnify(app)?MF_CHECKED:MF_UNCHECKED));
    return 0;
  case WM_CREATE:
    last_tick = GetTickCount64();
    SetTimer(w, 1, 16, NULL);
    DragAcceptFiles(w, TRUE);
    return 0;
  case WM_DROPFILES: {   /* the first file dropped: a state, or a file into the HP-75 */
    char path[4096] = "";
    HDROP drop = (HDROP)wp;
    bool got = DragQueryFileA(drop, 0, path, sizeof path) > 0;
    DragFinish(drop);
    const char *extension = strrchr(path, '.');
    if (!got || !IsWindowEnabled(w)) return 0;
    if (extension && !_stricmp(extension, ".nst")) {
      SetForegroundWindow(w);
      state_open(w, path);
    } else if (app && np_is_hp75(app)) {
      SetForegroundWindow(w);
      hp75_load_path(w, path);
    }
    return 0;
  }
  case WM_TIMER: {
    if(main_timer_active)return 0;
    main_timer_active=true;
    ULONGLONG now = GetTickCount64();
    autosave_timer(w,now);
    keeper_timer(now);
    firmware_look(w);
    paper_keep_timer(w,now);
    now=GetTickCount64();
    if (app) {
      np_tick(app, np_win32_timer_seconds(now, last_tick));
      if(np_lp_present(app->sim) && strcmp(tool_model,np_active_model(app)))
        follow_calculator(w,true);
      np_lp_guise_update(app);     /* the board's calculator changed: the face is redrawn (dirty) */
    }
    if (app && np_hp75_doslink_error(app)) {
      MessageBoxA(w, "The output file could not be written completely. Check the folder and free space, use Clear pointer and send again.",
                  "DOSLINK", MB_OK | MB_ICONWARNING);
      now = GetTickCount64();
    }
    capabilities_menu(w);
    if (app) {
      clipboard_tick(w,now);
      if (paused && sim_running(app->sim)) {
        paused=false;
        np_pause_notice_clear(&pause_notice);
        CheckMenuItem(np_main_menu(w), PAUSE, MF_BYCOMMAND | MF_UNCHECKED);
      }
      uint64_t stops=sim_debug_stop_count(app->sim);
      bool fresh_stop=stops!=last_debug_stop;
      last_debug_stop=stops;
      if ((!paused || fresh_stop) && !sim_running(app->sim)) {
        debugger.browsing=false;
        sim_debug_record *record = sim_record_current(app->sim);
        if (record && record->program_stopped) pd_show(w);
        else {
          bool hit = sim_breakpoint_matches_current(app->sim) || (record && record->event_hits);
          if (hit) db_show(w);
          if (record && record->event_hits) {
            for (unsigned i=0;i<ARRAYSIZE(db_events);i++)
              if (record->event_hits & db_events[i].bit) {db_message(db_events[i].name);break;}
          } else db_message(record && record->stop_reason ? record->stop_reason : hit ? "Breakpoint hit" : "Execution stopped");
        }
        paused = true;
        CheckMenuItem(np_main_menu(w), PAUSE, MF_BYCOMMAND | MF_CHECKED);
        debug_refresh();
        last_debug_refresh = now;
      }
      /* Live debugger views: refresh a few times per second while any
         inspector is open, running or paused. */
      if ((user_stack_window || debug_window || nut_ram_window) &&
          now - last_debug_refresh >= 250) {
        legacy_debug_refresh();
        last_debug_refresh = now;
      }
      if (app->dirty ||
          (pause_notice_drawn && !np_pause_notice_visible(&pause_notice, paused, now)) ||
          (cm_notice_drawn && now >= cm_notice_until) ||
          (keeper_notice_drawn && now >= keeper_notice_until) || keeper_notice_new)
        InvalidateRect(w, NULL, FALSE);
      else if (app->paper_dirty) {
        RECT cover;
        InvalidateRect(w, printer_client_cover(w, &cover) ? &cover : NULL, FALSE);
      }
    }
    np_audio_allow_beep(!(window_settings.flags&NP_WS_BEEP_DISABLED) || !np_beep_supported(app));
    np_audio_mute(paused);
    np_audio_pump();
    last_tick = now;
    main_timer_active=false;
    return 0;
  }
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    if (app && app->printer.back) {
      bool blue = (window_settings.flags & NP_WS_BLUE_PRINT) != 0;
      bool font = np_paper_font_draw(app, np_ws_paper_font(window_settings.flags),
                                    np_ws_paper_font_41(window_settings.flags)) &&
                  printer_font_available();
      if (app->paper_blue != blue || (app->paper_font_raster != NULL) != font) {
        app->paper_blue = blue;
        app->paper_font_raster = font ? animated_paper_font : NULL;
        app->paper_dirty = true;
      }
      RECT cover;
      if (!app->dirty && printer_client_cover(w, &cover) &&
          ps.rcPaint.left >= cover.left && ps.rcPaint.top >= cover.top &&
          ps.rcPaint.right <= cover.right && ps.rcPaint.bottom <= cover.bottom) {
        np_render(app);
        paint_printer_cover(dc, cover);
        EndPaint(w, &ps);
        return 0;
      }
    }
    RECT r;
    GetClientRect(w, &r);
    HBITMAP buffer_bitmap=NULL;HGDIOBJ old_bitmap=NULL;
    HDC buffer=begin_buffer(dc,r,&buffer_bitmap,&old_bitmap);
    HDC target=dc;if(buffer)dc=buffer;
    FillRect(dc,&r,np_theme.dark ? np_theme.panel : (HBRUSH)(COLOR_WINDOW+1));
    if (app) {
      np_set_bitmap_ground(app, np_theme.dark);
      np_render(app);
      BITMAPINFO bi = {0};
      bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      bi.bmiHeader.biWidth = app->width;
      bi.bmiHeader.biHeight = -app->height;
      bi.bmiHeader.biPlanes = 1;
      bi.bmiHeader.biBitCount = 32;
      bi.bmiHeader.biCompression = BI_RGB;
      RECT c;
      content_rect(w, &c);
      FillRect(dc, &r, np_theme.dark ? np_theme.panel : (HBRUSH)(COLOR_WINDOW + 1));
      int dw=c.right-c.left,dh=c.bottom-c.top;
      bool integer=dw>=app->width&&dh>=app->height&&dw%app->width==0&&dh%app->height==0;
      const uint32_t *scaled=NULL;
      if(window_settings.scaling==NP_WS_LANCZOS&&!integer) {
        COLORREF bg=GetSysColor(COLOR_WINDOW);
        np_resample_options options={false,true,0,(uint32_t)GetRValue(bg)<<16|(uint32_t)GetGValue(bg)<<8|GetBValue(bg)};
        scaled=np_resample_get(&face_scale_cache,app->pixels,app->width,app->height,
                               app->rendered_frames,dw,dh,options);
      }
      if(dw==app->width && dh==app->height) {
        SetDIBitsToDevice(dc,c.left,c.top,dw,dh,0,0,0,dh,app->pixels,&bi,DIB_RGB_COLORS);
      } else if(scaled) {
        bi.bmiHeader.biWidth=dw;bi.bmiHeader.biHeight=-dh;
        SetDIBitsToDevice(dc,c.left,c.top,dw,dh,0,0,0,dh,scaled,&bi,DIB_RGB_COLORS);
      } else {
        /* Allocation failure retains a usable rendering path. Integer sizes
           are exact nearest replication; HALFTONE remains explicitly selectable. */
        int mode=window_settings.scaling==NP_WS_NEAREST||integer?COLORONCOLOR:HALFTONE;
        SetStretchBltMode(dc,mode);SetBrushOrgEx(dc,0,0,NULL);
        StretchDIBits(dc,c.left,c.top,dw,dh,0,0,app->width,app->height,app->pixels,&bi,DIB_RGB_COLORS,SRCCOPY);
      }
      paint_paper(dc,c,dw,dh);
      np_cl.app=&app;np_cl.owner=w;
      np_cl_paint(dc,r,c);
      pause_notice_drawn=np_pause_notice_visible(&pause_notice,paused,GetTickCount64());
      const char *cm_note=np_continuous_memory_note(app->kml->model);
      cm_notice_drawn=!pause_notice_drawn&&cm_note&&GetTickCount64()<cm_notice_until&&
                      np_continuous_memory_message(np_display_text(app));
      keeper_notice_new=false;
      keeper_notice_drawn=!pause_notice_drawn&&!cm_notice_drawn&&keeper_notice[0]&&GetTickCount64()<keeper_notice_until;
      if(pause_notice_drawn||cm_notice_drawn||keeper_notice_drawn) {
        /* Not modal: a banner across the top of the calculator. */
        static const char paused_text[]=NP_PAUSE_NOTICE_TEXT ".\nEdit > Pause resumes it.";
        const char *notice=pause_notice_drawn?paused_text:cm_notice_drawn?cm_note:keeper_notice;
        HGDIOBJ old_font=SelectObject(dc,ui_font);TEXTMETRICA tm;GetTextMetricsA(dc,&tm);
        RECT text={c.left+tm.tmAveCharWidth,0,c.right-tm.tmAveCharWidth,0};
        DrawTextA(dc,notice,-1,&text,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX|DT_CALCRECT);
        int height=text.bottom-text.top;
        RECT band={c.left,c.top,c.right,c.top+height+tm.tmHeight};
        HBRUSH fill=CreateSolidBrush(RGB(40,40,40));FillRect(dc,&band,fill);DeleteObject(fill);
        text.left=c.left+tm.tmAveCharWidth;text.right=c.right-tm.tmAveCharWidth;
        text.top=c.top+tm.tmHeight/2;text.bottom=text.top+height;
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));
        DrawTextA(dc,notice,-1,&text,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
        SelectObject(dc,old_font);
      }
    } else {
      /* Start screen: system message font, not the DC's bitmap System font. */
      HGDIOBJ old_font=SelectObject(dc,ui_font);SetBkMode(dc,TRANSPARENT);
      SetTextColor(dc,np_theme.dark ? NP_THEME_TEXT : GetSysColor(COLOR_WINDOWTEXT));
      RECT t=r;InflateRect(&t,-24,0);t.top+=32;
      DrawTextA(dc,"No calculator is open.\n\nFile > Choose Calculator lists the bundled models.\n"
                   "File > Open Calculator opens a prepared Nonpareil KML skin.",
                -1,&t,DT_CENTER|DT_WORDBREAK|DT_NOPREFIX);
      SelectObject(dc,old_font);
    }
    paint_resize_grip(dc);
    if(buffer)end_buffer(target,buffer,r,buffer_bitmap,old_bitmap);
    EndPaint(w, &ps);
    return 0;
  }
  case WM_CONTEXTMENU:
    clipboard_cancel(w,false);
    settings_context_menu(w,lp);return 0;
  case WM_SETCURSOR:
    /* A hand over a key or a switch, the arrow elsewhere in the face
       (np_cursor_hand; the letterbox and the back faceplate are not keys). */
    if((HWND)wp==w&&LOWORD(lp)==HTCLIENT) {
      POINT p;RECT c;GetCursorPos(&p);ScreenToClient(w,&p);
      int edge=borderless_drag.edge;
      if(!edge&&borderless_resize(w))edge=resize_edge(w,p);
      if(edge) {
        LPCTSTR cursors[]={NULL,IDC_SIZEWE,IDC_SIZEWE,IDC_SIZENS,IDC_SIZENWSE,
                           IDC_SIZENESW,IDC_SIZENS,IDC_SIZENESW,IDC_SIZENWSE};
        SetCursor(LoadCursor(NULL,cursors[edge]));
        return TRUE;
      }
      content_rect(w,&c);
      SetCursor(LoadCursor(NULL,np_cursor_hand(app,p.x,p.y,c.left,c.top,c.right,c.bottom,false)?IDC_HAND:IDC_ARROW));
      return TRUE;
    }
    break;
  case WM_MOUSEMOVE:
    if(borderless_drag.edge) {
      resize_drag_move(w,(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
      return 0;
    }
    if(app&&(wp&MK_LBUTTON)&&GetCapture()==w) {
      /* Mouse drag-off: the key stays latched down (keyboard-mapping.md). */
      int x=-1,y=-1;
      settings_skin_point(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp),&x,&y);
      unsigned before=np_latched_count(app);
      np_pointer_move(app,0,x,y);
      if(np_latched_count(app)!=before)InvalidateRect(w,NULL,FALSE);
    }
    if(window_settings.flags&NP_WS_FOLLOWS_MOUSE){TRACKMOUSEEVENT event={sizeof event,TME_HOVER,w,250};TrackMouseEvent(&event);}return 0;
  case WM_MOUSEHOVER:
    if((window_settings.flags&NP_WS_FOLLOWS_MOUSE)&&IsWindowEnabled(w)) {
      POINT p;GetCursorPos(&p);if(GetAncestor(WindowFromPoint(p),GA_ROOT)==w)SetForegroundWindow(w);
    }return 0;
  case WM_COPYDATA:return settings_receive_document(w,(const COPYDATASTRUCT*)lp);
  /* The end of the Windows session (sign out, shut down, restart) closes no window: after
     WM_ENDSESSION the process is ended, with neither WM_CLOSE nor WM_DESTROY. What those keep
     is kept here, and without a question, since nobody may be there to answer one. */
  case WM_ENDSESSION:
    if(wp&&app) {
      clipboard_cancel(w,false);
      if(window_settings.flags&NP_WS_EXIT_SAVE) {
        char path[4096];
        np_release(app);
        if(!app->card_busy&&autosave_path(path,sizeof path))autosave_write(path,false);
      }
      last_closed_note();
      remember_scale(w);
      paper_keep(app);
    }
    return 0;
  case WM_CLOSE: {
    clipboard_cancel(w,false);
    if(!tools_may_go(w))return 0;
    if((window_settings.flags&NP_WS_EXIT_SAVE)?!autosave_save(w,true):!changes_may_go(w,true))return 0;
    /* A dialog can dispatch WM_TIMER. Do not let the HP-75 write to its
       disc after saving the calculator that will resume the transfer. */
    bool was_active=main_timer_active;
    main_timer_active=true;
    if(!paper_may_go(w)) {
      main_timer_active=was_active;
      last_tick=GetTickCount64();
      return 0;
    }
    if((window_settings.flags&NP_WS_EXIT_SAVE)&&app&&companion)keeper_closing_note(w);
    last_closed_note();
    DestroyWindow(w);return 0;
  }
  case WM_LBUTTONDOWN:
    clipboard_cancel(w,false);
    if(resize_drag_begin(w,(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}))return 0;
    int paper_x,paper_y;
    face_paper_press=settings_skin_point(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp),&paper_x,&paper_y)
                     && np_printed_paper_at(app,paper_x,paper_y);
    if(face_paper_press){SetCapture(w);return 0;}
    if(!(window_settings.flags&NP_WS_TITLE)&&settings_drag_point(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp))) {
      ReleaseCapture();SendMessage(w,WM_NCLBUTTONDOWN,HTCAPTION,0);return 0;
    }
    if (app) {
      RECT c;
      content_rect(w, &c);
      SetCapture(w);
      int cx = GET_X_LPARAM(lp), cy = GET_Y_LPARAM(lp);
      if (c.right > c.left && c.bottom > c.top && cx >= c.left &&
          cx < c.right && cy >= c.top && cy < c.bottom) {
        int sx = (int)((long long)(cx - c.left) * app->width / (c.right - c.left));
        int sy = (int)((long long)(cy - c.top) * app->height / (c.bottom - c.top));
        if(np_cl_band_click(sx, sy)) {ReleaseCapture();return 0;}   /* the card: its diagram or its text */
        pause_notice_key(w, np_point_on_key(app, sx, sy));
        np_pointer(app, sx, sy, true);
      }
    }
    return 0;
  case WM_LBUTTONUP:
    if(face_paper_press){
      int x,y;
      ReleaseCapture();
      if(settings_skin_point(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp),&x,&y) && np_printed_paper_at(app,x,y))
        confirm_paper_tear(w);
      return 0;
    }
    if(borderless_drag.edge) {
      resize_drag_move(w,(POINT){GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
      resize_drag_end(w,false);
      return 0;
    }
    if (app) {
      if(np_has_rollover(app)) np_pointer_id(app,0,0,0,false);
      else np_release(app);
    }
    ReleaseCapture();
    return 0;
  case WM_KILLFOCUS:
    clipboard_cancel(w,true);
    turbo_f12=false;apply_selected_speed();
    if(app) np_release(app);
    return 0;
  case WM_CANCELMODE:
    if(borderless_drag.edge){resize_drag_end(w,true);return 0;}
    break;
  case WM_CAPTURECHANGED:
    face_paper_press=false;
    if(borderless_drag.edge){resize_drag_end(w,false);return 0;}
    if (app) {
      if(np_has_rollover(app)) np_pointer_id(app,0,0,0,false);
      else np_release(app);
    }
    return 0;
  case WM_SYSKEYDOWN:
    if(copy_shortcut(w,wp,lp))return 0;                      /* Ctrl+Alt+C */
    break;
  case WM_RBUTTONDOWN:
    clipboard_cancel(w,false);
    { /* Emu48-style latch: right-click holds a key down (keyboard-mapping.md). */
      int x,y;
      if(app&&settings_skin_point(w,GET_X_LPARAM(lp),GET_Y_LPARAM(lp),&x,&y)&&np_pointer_latch(app,x,y))
        InvalidateRect(w,NULL,FALSE);
    }
    break;
  case WM_KEYDOWN:
    {static bool first_key;if(!first_key){first_key=true;startup_mark("first key");}}
    if(borderless_drag.edge&&wp==VK_ESCAPE){resize_drag_end(w,true);return 0;}
    if(copy_shortcut(w,wp,lp))return 0;                      /* Ctrl+C, Ctrl+Shift+C, Ctrl+Alt+C */
    /* Ctrl+= (or Ctrl++), Ctrl+- and Ctrl+0 zoom in, out and
       to the default size, as in a browser; never Ctrl+Alt (AltGr). */
    if((GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)) {
      UINT zoom_command=wp==VK_OEM_PLUS||wp==VK_ADD?ZOOM_IN:wp==VK_OEM_MINUS||wp==VK_SUBTRACT?ZOOM_OUT:
                        wp=='0'||wp==VK_NUMPAD0?DEFAULT_SIZE:0;
      if(zoom_command){if(app&&!(lp&(1L<<30)))SendMessage(w,WM_COMMAND,zoom_command,0);return 0;}
    }
    if(wp=='C'&&(GetKeyState(VK_CONTROL)&0x8000))return 0;     /* C repeat */
    if(wp==VK_ESCAPE&&clipboard_busy()){clipboard_cancel(w,true);return 0;}
    if(wp=='V'&&(GetKeyState(VK_CONTROL)&0x8000)) {
      if(!(lp&(1L<<30)))SendMessage(w,WM_COMMAND,PASTE_STACK,0);
      return 0;
    }
    clipboard_cancel(w,false);
    if(app && wp==VK_F12){if(!(lp&(1L<<30)))turbo_f12=true;apply_selected_speed();return 0;}
    /* The HP-75C's SHIFT, CTL and LOCK: the PC's Shift, Ctrl and Caps Lock on
       their own (doc/native/hp75.md) */
    if (app && np_is_hp75(app) && (wp == VK_SHIFT || wp == VK_CONTROL || wp == VK_CAPITAL)) {
      if (!(lp & (1L << 30)))
        np_key_identity(app, 0x10000+((lp>>16)&0x1ff), wp == VK_SHIFT ? NP_HOST_SHIFT :
                        wp == VK_CONTROL ? NP_HOST_CTRL :
                        (GetKeyState(VK_CAPITAL) & 1) ? NP_HOST_CAPS_LOCK : NP_HOST_CAPS_LOCK_OFF, true);
      return 0;
    }
    /* Shift prefixes by physical key: Tab, Shift+Tab, and the key left of 1
       (scan code 0x29, a dead key on many non-US layouts). */
    if (app && wp == VK_TAB) {
      if (lp & (1L << 30)) return 0;
      /* Ctrl+Tab is no key of a calculator; on the HP-75C Tab is TAB, whatever is held. */
      if ((GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_SHIFT) & 0x8000) && !np_is_hp75(app)) return 0;
      int host=(GetKeyState(VK_SHIFT)&0x8000)?NP_HOST_BACKTAB:NP_HOST_TAB;
      pause_notice_key(w, np_host_key_mapped(app, host));
      np_key_identity(app, 0x10000+((lp>>16)&0x1ff), host, true);
      return 0;
    }
    if (app && ((lp>>16)&0x1ff) == 0x29) {
      pause_notice_key(w, np_host_key_mapped(app, '`'));
      np_key_identity(app, 0x10000+0x29, '`', true);
      return 0;
    }
    if (app && np_is_hp75(app)) {
      /* Emu75's chords: Shift+F1 to F11, Ctrl+Delete (-LINE). F12 stays
         the turbo key here. */
      bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0, ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
      int host = shift && !ctrl && wp >= VK_F1 && wp <= VK_F11 ? NP_HOST_SHIFT_F1 + (int)wp - VK_F1 :
                 ctrl && wp == VK_DELETE ? NP_HOST_CTRL_DELETE : 0;
      if (host) {
        np_key_identity(app, 0x10000+((lp>>16)&0x1ff), host, true);
        return 0;
      }
    }
    if (app && wp >= VK_F1 && wp <= VK_F11) {
      pause_notice_key(w, np_host_key_mapped(app, 0x1001 + (int)wp - VK_F1));
      np_key_identity(app, 0x10000+((lp>>16)&0x1ff), 0x1001 + (int)wp - VK_F1, true);
      return 0;
    }
    if (app && wp == VK_DELETE) {
      pause_notice_key(w, np_host_key_mapped(app, 127));
      np_key_identity(app, 0x10000+((lp>>16)&0x1ff), 127, true);
      return 0;
    }
    if (app && np_is_hp75(app)) {
      /* The HP-75C's cursor and editing keys, as Emu75 maps them. */
      int host = wp == VK_LEFT ? NP_HOST_LEFT : wp == VK_RIGHT ? NP_HOST_RIGHT :
                 wp == VK_UP ? NP_HOST_UP : wp == VK_DOWN ? NP_HOST_DOWN :
                 wp == VK_HOME ? NP_HOST_HOME : wp == VK_END ? NP_HOST_END :
                 wp == VK_PRIOR ? NP_HOST_PAGE_UP : wp == VK_INSERT ? NP_HOST_INSERT : 0;
      if (host) {
        np_key_identity(app, 0x10000+((lp>>16)&0x1ff), host, true);
        return 0;
      }
    }
    if (app && wp == VK_NEXT) {
      pause_notice_key(w, np_host_key_mapped(app, 0x1100));
      np_key_identity(app, 0x10000+((lp>>16)&0x1ff), 0x1100, true);
      return 0;
    }
    break;
  case WM_CHAR:
    if(wp==9||wp==22||wp==3)return 0; /* Tab (shift), Ctrl+V, Ctrl+C */
    if(wp==31&&(GetKeyState(VK_CONTROL)&0x8000))return 0; /* Ctrl+-: zoom out */
    if(((lp>>16)&0x1ff)==0x29)return 0; /* backtick key: handled as a shift */
    clipboard_cancel(w,false);
    if (app) {
      /* Ctrl+Backspace arrives as character 127: the HP-75's -LINE */
      int host = wp == 127 && np_is_hp75(app) ? NP_HOST_CTRL_BACKSPACE : (int)wp;
      pause_notice_key(w, np_host_key_mapped(app, host));
      np_key_identity(app, 0x10000+((lp>>16)&0x1ff), host, true);
    }
    return 0;
  case WM_KEYUP:
    if(wp==VK_F12){turbo_f12=false;apply_selected_speed();return 0;}
    if (app) {
      if(np_has_rollover(app)) np_key_identity(app,0x10000+((lp>>16)&0x1ff),0,false);
      else np_release(app);
    }
    return 0;
  case WM_COMMAND: {
    if(LOWORD(wp)!=PASTE_STACK)clipboard_cancel(w,false);
    char path[4096] = {0};
    if (app && LOWORD(wp) >= HP75_SCREEN_BASE && LOWORD(wp) <= HP75_SCREEN_LAST) {
      unsigned i = LOWORD(wp) - HP75_SCREEN_BASE;
      if (i == 0) np_hp75_set_screen_size(app, 0, 0);
      else if (i <= np_hp75_screen_size_count)
        np_hp75_set_screen_size(app, np_hp75_screen_sizes[i-1].cols, np_hp75_screen_sizes[i-1].rows);
      InvalidateRect(w, NULL, FALSE);
      return 0;
    }
    if (LOWORD(wp) == HP75_LOAD) {
      if (app && np_is_hp75(app)) hp75_load_choose(w);
      return 0;
    }
    if (LOWORD(wp) == HP75_HPIL) {
      if (app && np_is_hp75(app)) hp75_hpil_show(w);
      return 0;
    }
    if (LOWORD(wp) >= HP41_FONT_BASE && LOWORD(wp) <= HP41_FONT_LAST) {
      np_hp41_set_font(app, LOWORD(wp) - HP41_FONT_BASE);
      hp41_font_save();
      hp41_font_menu();
      InvalidateRect(w, NULL, FALSE);
      return 0;
    }
    if (LOWORD(wp) >= HP75_FONT_BASE && LOWORD(wp) < HP75_FONT_BASE + NP_HP75_FONT_COUNT) {
      int font = LOWORD(wp) - HP75_FONT_BASE;
      np_hp75_set_screen_font(app, font);
      hp75_setting_set("ScreenFont", np_hp75_screen_font_name(font));
      hp75_screen_menu();
      InvalidateRect(w, NULL, FALSE);
      return 0;
    }
    if (app && LOWORD(wp) == HP75_KEY_HINTS) {
      np_hp75_set_key_hints(app, !np_hp75_key_hints(app));
      InvalidateRect(w, NULL, FALSE);
      return 0;
    }
    if (LOWORD(wp) >= PRINTER_MODE_BASE && LOWORD(wp) < PRINTER_MODE_BASE + 3) {
      if (np_printer_mode(app, (int)LOWORD(wp) - PRINTER_MODE_BASE) < 0)
        MessageBoxA(w, "Load the HP-41 82143A printer module to change its physical mode switch.",
                    "82143A printer mode", MB_OK | MB_ICONINFORMATION);
      printer_mode_menu(w);
      return 0;
    }
    if(LOWORD(wp)==MAXIMUM_SPEED) {
      selected_speed=0;apply_selected_speed();
      if(app&&app->kml)speed_save(app->kml->model,0);
      for(int i=0;i<NP_UX_SPEED_COUNT-1;i++)
        CheckMenuItem(np_main_menu(w),SPEED_BASE+i,MF_BYCOMMAND|MF_UNCHECKED);
      CheckMenuItem(np_main_menu(w),MAXIMUM_SPEED,MF_BYCOMMAND|MF_CHECKED);return 0;
    }
    if(LOWORD(wp)>=SPEED_BASE&&LOWORD(wp)<SPEED_BASE+NP_UX_SPEED_COUNT-1){
      selected_speed=np_ux_speed_values[LOWORD(wp)-SPEED_BASE];
      apply_selected_speed();
      if(app&&app->kml)speed_save(app->kml->model,selected_speed);
      CheckMenuRadioItem(np_main_menu(w),SPEED_BASE,SPEED_BASE+NP_UX_SPEED_COUNT-2,LOWORD(wp),MF_BYCOMMAND);
      CheckMenuItem(np_main_menu(w),MAXIMUM_SPEED,MF_BYCOMMAND|MF_UNCHECKED);
      return 0;
    }

    if (LOWORD(wp) >= RECENT_BASE &&
        LOWORD(wp) - RECENT_BASE < (unsigned)recent_count) {
      int i = LOWORD(wp) - RECENT_BASE;
      if (GetFileAttributesA(recent_paths[i]) == INVALID_FILE_ATTRIBUTES) {
        char msg[4200], gone[4096];
        snprintf(gone, sizeof gone, "%s", recent_paths[i]);
        snprintf(msg, sizeof msg,
                 "This document is no longer available:\n%s\n\n"
                 "Remove it from the Recent Calculators list?",
                 gone);
        if (MessageBoxA(w, msg, "Recent Calculators",
                        MB_YESNO | MB_ICONQUESTION) == IDYES) {
          recent_forget(gone);
          rebuild_recent_menu(w);
        }
      } else
        recent_open(w, recent_paths[i]);
      return 0;
    }
    if(LOWORD(wp)>=DOCS_BASE&&LOWORD(wp)<DOCS_BASE+docs_count) {
      const char *url=docs_links[LOWORD(wp)-DOCS_BASE].url;
      if(url)ShellExecuteA(w,"open",url,NULL,NULL,SW_SHOWNORMAL);
      return 0;
    }
    if(LOWORD(wp)>=KNOWN_BASE&&LOWORD(wp)<KNOWN_BASE+known_calculators.count) {
      const np_known_calculator *item=&known_calculators.item[LOWORD(wp)-KNOWN_BASE];
      const np_known_calculator *variant=variant_entry(&known_calculators,item->id);
      known_open(w,variant?variant:item);return 0;
    }
    switch (LOWORD(wp)) {
    case SETTINGS:settings_show(w);break;
    case ROTATE_ORIENTATION:rotate_orientation(w);break;
    case KEEP_PROPORTIONS:keep_proportions_toggle(w);break;
    case ORIENTATION_LOCK:
      if(app&&np_has_two_orientations(app)) {
        /* Lock the orientation shown, which is already the
           window's shape, so nothing turns or resizes. */
        char lock=np_orientation_lock(app)?0:np_shown_orientation(app);
        maximized_turn=false;   /* the lock is the user's now, and saved */
        np_set_orientation_lock(app,lock);orientation_lock_save(app->kml->model,lock);
        resize_adaptive_client(w);
        if(keep_proportions&&!IsIconic(w)&&!IsZoomed(w)){fit_scale(w,current_scale(w));remember_scale(w);}
        shape_window(w);InvalidateRect(w,NULL,FALSE);
      }
      break;
    case MAGNIFY_DISPLAY:
      if(app) {
        bool on=!np_magnify(app);
        np_set_magnify(app,on);magnify_save(app->kml->model,np_shown_orientation(app),on);
        CheckMenuItem(np_main_menu(w),MAGNIFY_DISPLAY,MF_BYCOMMAND|(on?MF_CHECKED:MF_UNCHECKED));
        InvalidateRect(w,NULL,FALSE);UpdateWindow(w);
      }
      break;
    case COMPACT_MODE:
      /* The keys keep their size; the window shrinks or grows
         around them. */
      if(app&&np_has_compact(app)) {
        bool on=!np_compact(app);
        double scale=current_scale(w);
        np_set_compact(app,on);compact_save(app->kml->model,on);compact_menu_sync(w);
        if(IsZoomed(w)||IsIconic(w))resize_adaptive_client(w);
        else {fit_scale(w,scale);remember_scale(w);}
        shape_window(w);InvalidateRect(w,NULL,FALSE);UpdateWindow(w);
      }
      break;
    case KEYMAP_LABELS:
      /* The faceplate is laid out again with the names; the window keeps its size. */
      if(app&&np_has_keymap_labels(app)) {
        bool on=!np_keymap_labels(app);
        np_set_keymap_labels(app,on);keymap_labels_save(app->kml->model,on);keymap_labels_menu_sync(w);
        InvalidateRect(w,NULL,FALSE);UpdateWindow(w);
      }
      break;
    case COPY_DISPLAY_VALUE:clipboard_copy_value(w);break;
    case PASTE_STACK:clipboard_paste(w);break;
    case COPY_DISPLAY_TEXT:
      if (!app)
        MessageBoxA(w, "Open a calculator first.", "Copy Display",
                    MB_ICONINFORMATION);
      else if (!copy_display_text(w))
        MessageBoxA(w, "Could not copy the display text.", "Copy Display",
                    MB_ICONERROR);
      break;
    case COPY_DISPLAY_IMAGE:
      if (!app)
        MessageBoxA(w, "Open a calculator first.", "Copy Display",
                    MB_ICONINFORMATION);
      else if (!copy_display_image(w))
        MessageBoxA(w, "Could not copy the display image.", "Copy Display",
                    MB_ICONERROR);
      break;
    case OPEN:
      if (choose(w, path, false, "Calculator or V41 configuration\0*.kml;*.lod\0Calculator skin (*.kml)\0*.kml\0V41 configuration (*.lod)\0*.lod\0\0"))
        load_document(w, path);
      break;
    case LP_NO_SLEEP:
      np_lp_set_keep_awake(!np_lp_keep_awake());
      lp_setting_save("DisableSleep",np_lp_keep_awake());
      break;
    case LP_GUISE:
      np_set_lp_guise(!np_lp_guise());
      lp_setting_save("ShowKeys",np_lp_guise());
      if(app&&np_lp_guise_update(app))InvalidateRect(w,NULL,FALSE);
      break;
    case OVERLAY_DEFAULT:overlay_choose(w,-1);break;
    case OVERLAY_BROWSE:overlay_browse(w);break;
    case VARIANT_DEFAULT:
      if(app&&app->kml) {
        const np_known_calculator *standard=np_known_find(&known_calculators,app->kml->model);
        if(standard&&!same_path(current_skin,standard->path)) {
          select_skin(w,standard->path);
          if(same_path(current_skin,standard->path))variant_save(app->kml->model,NULL);
        }
      }
      break;
    default:
      /* The size items: multiples of 1x (600 px on the long edge at 100%, 300
         on the HP-01). One that would not fit is grayed (WM_INITMENUPOPUP). */
      if((LOWORD(wp)==ZOOM_IN||LOWORD(wp)==ZOOM_OUT)&&app) {
        int step=zoom_step_toward(w,LOWORD(wp)==ZOOM_IN);
        if(step>=0){fit_scale(w,zoom_steps[step]*one_x_scale(w));remember_scale(w);}
        break;
      }
      if(LOWORD(wp)>=ZOOM_BASE&&LOWORD(wp)<=ZOOM_LAST) {
        if(app)zoom_steps_update(window_zoom_geometry(w));   /* as View > Zoom lists them */
        if(app&&LOWORD(wp)-ZOOM_BASE<zoom_step_count){fit_scale(w,zoom_steps[LOWORD(wp)-ZOOM_BASE]*one_x_scale(w));remember_scale(w);}
      }
      else if(LOWORD(wp)>=VARIANT_BASE&&LOWORD(wp)<VARIANT_BASE+NP_KNOWN_MAX)variant_choose(w,LOWORD(wp)-VARIANT_BASE);
      else if(LOWORD(wp)>=OVERLAY_BUILTIN&&LOWORD(wp)<OVERLAY_BROWSE&&LOWORD(wp)<OVERLAY_BUILTIN+np_overlay_count())overlay_choose(w,LOWORD(wp)-OVERLAY_BUILTIN);
      else if(LOWORD(wp)>=OVERLAY_MODULE&&LOWORD(wp)<OVERLAY_MODULE+overlay_module_count)overlay_choose(w,overlay_module_items[LOWORD(wp)-OVERLAY_MODULE]);
      break;
    case SELECT_SKIN:
      if(app && choose(w,path,false,"Calculator skin (*.kml)\0*.kml\0\0"))select_skin(w,path);
      break;
    case SAVE:
      if(app)state_save_as(w,path);
      break;
    case RESTORE:
      if (app) { /* starts at what was put aside for this calculator, the first time in a session */
        static bool asked;
        if (!asked) autosave_newest(path, sizeof path, "kept");
        asked = true;
      }
      if (app && choose(w, path, false, "Nonpareil state (*.nst)\0*.nst\0\0")) {
        state_open(w,path);
      }
      break;
    case LOD_OPEN:
      if(choose(w,path,false,"V41 configuration (*.lod)\0*.lod\0\0"))
        load_lod(w,path);
      break;
    case LOD_SAVE:
      if(app&&choose(w,path,true,"V41 configuration (*.lod)\0*.lod\0\0")) {
        if(!np_hp41_export_lod(app,path))
          MessageBoxA(w,"Cannot export LOD. Check the destination folder, installed module files, and HP-41 configuration.","V41 export",MB_ICONERROR);
        else {recent_touch(path);rebuild_recent_menu(w);}
      }
      break;
    case DUMP_OPEN:
      if (app && choose(w, path, false,
                        "DM41 dump (*.d41)\0*.d41\0All files\0*.*\0\0")) {
        if (tools_may_go(w) && dump_import(w, path)) {
          follow_calculator(w,false);
          MessageBoxA(w,
                      "Dump imported. Press ON to resume the calculator. "
                      "Modules are configured separately.",
                      "DM41 import", MB_OK);
        }
      }
      break;
    case DUMP_SAVE:
      if (app && choose(w, path, true, "DM41 dump (*.d41)\0*.d41\0\0") &&
          !np_hp41_export_dump(app, path))
        MessageBoxA(w, "Cannot export this calculator as a DM41 dump.",
                    "DM41 export", MB_ICONERROR);
      break;
    case MODULE_OPEN:
      if (app && choose(w, path, false, "HP-41 module (*.mod)\0*.mod\0\0")) {
        char why[200];
        if(!np_module_load_checked(app,path,why,sizeof why))
          MessageBoxA(w,*why?why:"Cannot load module. Select a MOD1 or MOD2 file for an HP-41 with a free port.","Modules",MB_ICONERROR);
        else {np_cl_clear_active();np_win32_registers_changed();capabilities_menu(w);}
      }
      break;
    case CARD_LIBRARY:
      np_cl_show(w,&app,ui_font);
      break;
    case PROGRAM_LIBRARY:
      /* HP's application books for the program loader. */
      np_pl_show(w,&app,ui_font);
      break;
    case PROGRAM_MEMORY:
      /* The model's program steps, editable. */
      np_win32_program_memory_show(w,&app,ui_font,210,160);
      break;
    case CARD_OPEN:
      if (app && choose(w, path, false, card_open_filter()) && np_cl_confirm_card(w,&app,path)) {
        np_cl_clear_active();
        if(!np_card_insert(app, path, false, false))
        MessageBoxA(w,
                    "Cannot insert card. Check format, reader availability, "
                    "and whether a card is already in use.",
                    "Card reader", MB_ICONERROR);
        else card_tools_changed();
      }
      break;
    case CARD_NEW:
      if (app && !np_card_band(app) && !np_cl_confirm_card(w,&app,NULL)) break;
      np_cl_clear_active();
      if (app && !(np_card_band(app) ? np_card_remove(app) : np_card_insert(app, NULL, true, false)))
        MessageBoxA(w, "Card reader unavailable or busy.", "Card reader",
                    MB_ICONERROR);
      else card_tools_changed();
      break;
    case CARD_RECORD:
      if (!np_card_record(app)) MessageBoxA(w,"Set W/PRGM and use a writable card with the reader idle.","Write to Card",MB_OK);
      break;
    case CARD_LABEL:
      if (np_card_band(app) && DialogBoxParamW(GetModuleHandle(NULL),MAKEINTRESOURCEW(401),
                                               w,np_cl_label_dialog,(LPARAM)app)==IDOK)
        np_cl_clear_active();
      break;
    case CARD_SAVE:
      if (card_returned() && choose(w, path, true, card_save_filter()) &&
          !np_card_save(app, path))
        MessageBoxA(
            w, "No completed card to save, or the file could not be written.",
            "Card reader", MB_ICONERROR);
      break;
    case PAPER:
      if (!paper_window)
        paper_window = tool_create(w, NP_UX_PAPER, "NonpareilPaper", NULL,
                                   CW_USEDEFAULT, CW_USEDEFAULT, 380, 600, WS_VSCROLL, NULL);
      ShowWindow(paper_window, SW_SHOW);
      break;
    case PAPER_SAVE:
      /* PNG by default; PBM stays available. The format follows the extension. */
      if (app && choose(w, path, true, "PNG image (*.png)\0*.png\0Portable bitmap (*.pbm)\0*.pbm\0\0")) {
        const char *dot = strrchr(path, '.');
        bool pbm = dot && !_stricmp(dot, ".pbm");
        if (!(pbm ? np_paper_save(app, path) : np_paper_save_png(app, path, (window_settings.flags&NP_WS_BLUE_PRINT)!=0)))
          MessageBoxA(w, "No paper to export, or the file could not be written.",
                      "Printer", MB_ICONERROR);
      }
      break;
    case PAPER_CLEAR:
      confirm_paper_tear(w);
      break;
    case PAPER_COPY_TEXT:
      paper_copy_text(w);
      break;
    case PAPER_SAVE_TEXT:
      paper_save_text(w, path);
      break;
    case RESET:
      if (app && MessageBoxA(w, "Reset the calculator?", "Nonpareil+",
                             MB_YESNO | MB_ICONQUESTION) == IDYES) {
        np_cl_clear_active();
        if(np_has_rollover(app)) np_release(app);
        sim_reset(app->sim);
      }
      break;
    case FACTORY_RESET:factory_reset_dialog(w);break;
    case PAUSE:
      np_pause_notice_clear(&pause_notice);
      if (app) {
        paused = sim_running(app->sim);
        if (paused) {
          np_release(app);
          sim_stop(app->sim);
        } else
          sim_debug_resume(app->sim);
        CheckMenuItem(np_main_menu(w), PAUSE,
                      MF_BYCOMMAND | (paused ? MF_CHECKED : MF_UNCHECKED));
        db_message("");db_refresh();
      }
      break;
    case DEFAULT_SIZE:
      /* Back to the size the model opens at with no saved
         size. The saved size is dropped, so the model keeps opening by the
         rule until it is resized again. */
      if (app) {
        fit_scale(w,default_scale(w));
        forget_scale();
      }
      break;
    case HP41_NEW:
      if (app) {
        /* V41 File/New (R9L): new session, asking whether to remove modules. */
        if (!tools_may_go(w)) break;
        bool modules = sim_get_next_module(app->sim, NULL) != NULL;
        int answer = ask_calculator(w, modules ?
            "Start a new HP-41 session with cleared calculator memory.\n\nRemove the plug-in modules too?" :
            "Clear calculator memory and start a new HP-41 session?",
            "New HP-41 session", modules ? MB_YESNOCANCEL | MB_ICONQUESTION :
                                           MB_OKCANCEL | MB_DEFBUTTON2 | MB_ICONQUESTION);
        if (modules ? answer != IDYES && answer != IDNO : answer != IDOK)
          break;
        if (!np_hp41_new(app, answer == IDYES))
          MessageBoxA(w, "Cannot start a new session: a module file is "
                         "unavailable. Nothing changed.", "New HP-41 session",
                      MB_ICONERROR);
        else {
          follow_calculator(w,false);
          InvalidateRect(w, NULL, FALSE);
        }
      }
      break;
    case WAND_WINDOW:
      show_wand(w);
      break;
    case MODULE_REMOVE:
      if (app) modules_show(w);
      break;
    case BACK_VIEW:
      /* The label in a window of its own; the calculator window keeps showing the calculator. */
      back_open(w);
      break;
    case NEW_WINDOW:
      new_window(w);
      break;
    case CARD41_READ:
      card41_read(w);
      break;
    case CARD41_WRITE:
      card41_write(w);
      break;
    case THERMAL_SERIAL:
      if(!IsWindow(thermal_serial_window))thermal_serial_window=tool_create(w,NP_UX_THERMAL_SERIAL,"NonpareilSerial",NULL,CW_USEDEFAULT,CW_USEDEFAULT,480,260,0,(void *)1);
      ShowWindow(thermal_serial_window,SW_SHOW);break;
    case PILBOX_SERIAL:
      if(!IsWindow(serial_window))serial_window=tool_create(w,NP_UX_PILBOX_SERIAL,"NonpareilSerial",NULL,CW_USEDEFAULT,CW_USEDEFAULT,480,260,0,NULL);
      ShowWindow(serial_window,SW_SHOW);break;
    case THERMAL_UDP:
      if(!IsWindow(thermal_window))thermal_window=tool_create(w,NP_UX_THERMAL_UDP,"NonpareilInfrared",NULL,CW_USEDEFAULT,CW_USEDEFAULT,480,245,0,(void *)1);
      ShowWindow(thermal_window,SW_SHOW);
      break;
    case INFRARED:
      if (!IsWindow(infrared_window))
        infrared_window = tool_create(w, NP_UX_INFRARED, "NonpareilInfrared", NULL,
                                      CW_USEDEFAULT, CW_USEDEFAULT, 480, 245, 0, NULL);
      ShowWindow(infrared_window, SW_SHOW);
      break;
    case HPIL:
      if (!IsWindow(hpil_window))
        hpil_window = tool_create(w, NP_UX_HPIL, "NonpareilHpil", NULL,
                                  160, 160, 480, 300, WS_VISIBLE, NULL);
      ShowWindow(hpil_window, SW_SHOW);
      break;
    case BREAKPOINTS:
      if (!IsWindow(breakpoint_window))
        breakpoint_window = tool_create(w, NP_UX_BREAKPOINTS, "NonpareilBreakpoints", NULL,
                                        160, 160, 480, 415, WS_VISIBLE, NULL);
      ShowWindow(breakpoint_window, SW_SHOW);
      break;
    case USER_STACK:
      if (app && !np_is_hp75(app)) show_user_stack(w);
      break;
    case NUT_RAM:
      if (app) show_nut_ram(w);
      break;
    case HP75_MODULES:
      if (app) hp75_modules_show(w);
      break;
    case PROGRAM_DEBUGGER: pd_show(w); break;
    case DEBUG:
      if(app)db_show(w);
      break;
    case MEMORY:
      if (app) {
        sim_stop(app->sim);
        paused = true;
        CheckMenuItem(np_main_menu(w), PAUSE, MF_BYCOMMAND | MF_CHECKED);
        listing_open(w, &debug_window, LOWORD(wp) == MEMORY && (np_capabilities(app) & NP_CAP_HP41) ? "RAM and HP-41 Stack" : "RAM",
                     100, 100, 560, 700, false, 0);
        memory_view = LOWORD(wp) == MEMORY;
        debug_refresh();
      }
      break;
    case MEMORY_EDIT:
      if(app){np_release(app);sim_stop(app->sim);paused=true;CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|MF_CHECKED);if(!IsWindow(memory_edit_window))memory_edit_window=tool_create(w,NP_UX_MEMORY_EDITOR,"NonpareilMemoryEdit",NULL,170,170,570,640,0,NULL);ShowWindow(memory_edit_window,SW_SHOW);}
      break;
    case MODULE_PAGES:
    case MODULE_REPORT:
      if(app)show_module_report(w,LOWORD(wp)==MODULE_REPORT);
      break;
    case TRACE_STEPS:
      if (!IsWindow(trace_window))trace_window=tool_create(w,NP_UX_TRACE,"NonpareilTrace",NULL,180,180,480,310,0,NULL);
      ShowWindow(trace_window,SW_SHOW);
      break;
    case STEP_MULTIPLE:
      if (!IsWindow(stepn_window))stepn_window=tool_create(w,NP_UX_TRACE,"NonpareilStepN","Step Multiple Instructions",180,180,430,120,0,NULL);
      ShowWindow(stepn_window,SW_SHOW);
      break;
    case STEP:
      if (app) {
        db_show(w);
        db_execute(w, DB_INTO);
      }
      break;
    case KEYBOARD_HELP: {
      /* Generated from the shared keymap table (native/keymaps.txt). */
      static char help[16384];
      size_t n=np_keyboard_intro(app,np_get_keymap_scheme(),help,sizeof help);
      if(n<sizeof help) {
        n+=(size_t)snprintf(help+n,sizeof help-n,"\nHold F12 for 16x emulation speed.\n\n");
        if(n<sizeof help)np_keyboard_help(app,np_get_keymap_scheme(),help+n,sizeof help-n);
      }
      /* Legends are UTF-8 (x\u2277y, \u221ax): show them through the wide API. */
      static wchar_t wide[16384];
      if(MultiByteToWideChar(CP_UTF8,0,help,-1,wide,(int)(sizeof wide/sizeof wide[0])))
        MessageBoxW(w,wide,L"Keyboard",MB_OK);
      else MessageBoxA(w,help,"Keyboard",MB_OK);
      break;
    }
    case ABOUT:
      about_show(w);
      break;
    case QUIT:
      SendMessage(w,WM_CLOSE,0,0);
      break;
    }
    return 0;
  }
  case WM_DESTROY:
    clipboard_cancel(w,false);
    remember_scale(w);
    KillTimer(w, 1);
    np_cl_close();np_pl_close();np_win32_program_memory_close();
    if(pd.window)DestroyWindow(pd.window);
    if(debugger.window)DestroyWindow(debugger.window);
    np_win32_registers_close();
    np_audio_close();
    np_resample_free(&face_scale_cache);np_resample_free(&paper_scale_cache);
    paper_keep(app);
    np_close(app);
    app = NULL;calculator_number++;
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcA(w, msg, wp, lp);
}
/* Resolve the command line (win32_cli.h) before any window exists,
   so the instance policy knows which calculator is wanted. A calculator
   folder name follows the Choose Calculator resume policy; a .kml or .lod
   path opens fresh. */
typedef struct {
  char document[4096],model[64],usage[700];
  bool console,has_known;
  np_cli files;
  np_known_calculator known;
} startup_request;
static const char startup_usage[]=
  "Usage: nonpareil.exe [calculator | state.nst | skin.kml | configuration.lod] [/console]\n"
  "       nonpareil.exe /model calculator [/console]\n"
  "       nonpareil.exe calculator [/mod path] [/program path]\n"
  "       nonpareil.exe calculator /keys \"...\" [/show] [/expect text] [/switch n=pos] [/timeout seconds]\n\n"
  "A calculator name is a folder under faceplates, such as 15c, 41cx, 35-v1 or 15c-adaptive. "
  "Quote paths containing spaces. Paths must be representable in the Windows system code page.";
static bool startup_exists(const char *path){return GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES;}
static void startup_beside(const char *name,char *out,size_t size) {
  char executable[4096];DWORD n=GetModuleFileNameA(NULL,executable,sizeof executable);
  snprintf(out,size,"%s",name);
  if(!n||n>=sizeof executable||strchr(name,'/')||strchr(name,'\\')||strchr(name,':')||startup_exists(name))return;
  char *slash=strrchr(executable,'\\');if(!slash)return;*slash=0;
  char beside[4096];if(snprintf(beside,sizeof beside,"%s\\%s",executable,name)<(int)sizeof beside&&startup_exists(beside))snprintf(out,size,"%s",beside);
}
typedef struct {
  int argc;
  char *argv[64],storage[64][4096];
  bool headless;
} command_line_args;
static bool wide_headless(const wchar_t *arg) {
  if(*arg!=L'/' && *arg!=L'-')return false;
  const wchar_t *name=arg+(*arg==L'-' && arg[1]==L'-'?2:1);
  size_t n=wcscspn(name,L":=");
  static const wchar_t *const options[]={L"keys",L"show",L"switch",L"expect",L"timeout"};
  for(size_t i=0;i<sizeof options/sizeof *options;i++)
    if(wcslen(options[i])==n && !_wcsnicmp(name,options[i],n))return true;
  return false;
}
static void read_arguments(command_line_args *args) {
  int argc=0;wchar_t **wide=CommandLineToArgvW(GetCommandLineW(),&argc);
  args->headless=false;
  for(int i=1;wide && i<argc;i++)if(wide_headless(wide[i]))args->headless=true;
  bool converted=wide&&argc>=1&&argc<=64;
  for(int i=0;converted&&i<argc;i++) {
    /* UTF-8 has every character, and takes neither the flag nor the question. */
    const bool utf8=GetACP()==CP_UTF8;
    BOOL substituted=FALSE;args->argv[i]=args->storage[i];
    converted=WideCharToMultiByte(CP_ACP,utf8?WC_ERR_INVALID_CHARS:WC_NO_BEST_FIT_CHARS,wide[i],-1,args->argv[i],sizeof args->storage[i],NULL,utf8?NULL:&substituted)&&!substituted;
  }
  if(wide)LocalFree(wide);
  args->argc=converted?argc:0;
}
static void startup_arguments(startup_request *r, command_line_args *args) {
  memset(r,0,sizeof *r);
  np_cli cli;
  if(!args->argc){snprintf(r->usage,sizeof r->usage,"%s",startup_usage);return;}
  if(!np_cli_parse(args->argc,args->argv,&cli)){snprintf(r->usage,sizeof r->usage,"%s\n\n%s",cli.message,startup_usage);return;}
  r->files=cli;
  r->console=cli.console;
  debug_pacs=cli.debug_pacs;
  char path[4096]="";
  /* A calculator named by its model or folder is looked up in the catalog, read now, before the
     window; any other start reads it once the window shows. */
  if(cli.kind==NP_CLI_BARE||cli.kind==NP_CLI_MODEL)known_refresh();
  if(cli.kind==NP_CLI_BARE) {
    if(np_cli_model_id(cli.value))cli.kind=NP_CLI_MODEL;
    else{snprintf(r->usage,sizeof r->usage,"No calculator is named %s.\n\n%s",cli.value,startup_usage);return;}
  }
  if(cli.kind==NP_CLI_MODEL) {
    /* A folder name keeps its exact meaning ("15c" is calculators/15c,
       "15c-adaptive" its adaptive face); a model with no such folder opens
       its default face, so "15c" works in a tree without stock skins. */
    const np_known_calculator *item=np_known_folder(&known_calculators,cli.value);
    if(!item)item=variant_entry(&known_calculators,cli.value);
    if(!item)item=np_known_find(&known_calculators,cli.value);
    if(!item){snprintf(r->usage,sizeof r->usage,"No calculator is named %s. Use File > Choose Calculator to browse the available calculators.\n\n%s",cli.value,startup_usage);return;}
    r->known=*item;r->has_known=true;
    snprintf(path,sizeof path,"%s",item->path);snprintf(r->model,sizeof r->model,"%s",item->id);
  } else if(cli.kind==NP_CLI_LOD) {
    if(!path[0])startup_beside(cli.value,path,sizeof path);
  } else if(cli.kind==NP_CLI_STATE) {
    snprintf(path,sizeof path,"%s",cli.value);   /* no model: a window that shows it already would come forward without the file */
  } else if(cli.kind==NP_CLI_KML) {
    snprintf(path,sizeof path,"%s",cli.value);
    np_skin_info info;char error[256];
    if(np_skin_preflight(path,&info,error,sizeof error))snprintf(r->model,sizeof r->model,"%s",info.model);
  }
  if(path[0]&&!GetFullPathNameA(path,sizeof r->document,r->document,NULL))snprintf(r->document,sizeof r->document,"%s",path);
}
static bool redirected_stream(DWORD stream) {
  DWORD type=GetFileType(GetStdHandle(stream));
  return type==FILE_TYPE_DISK || type==FILE_TYPE_PIPE;
}
static void command_streams(void) {
  bool out=redirected_stream(STD_OUTPUT_HANDLE),err=redirected_stream(STD_ERROR_HANDLE);
  if((!out||!err) && AttachConsole(ATTACH_PARENT_PROCESS)) {
    if(!out)freopen("CONOUT$","w",stdout);
    if(!err)freopen("CONOUT$","w",stderr);
  }
  if(out)_setmode(_fileno(stdout),_O_BINARY);
  if(err)_setmode(_fileno(stderr),_O_BINARY);
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR args,
                   int show) {
  startup_mark("WinMain");
  const bool new_one=GetEnvironmentVariableA(NEW_WINDOW_MARK,NULL,0)!=0;
  SetEnvironmentVariableA(NEW_WINDOW_MARK,NULL);
  static command_line_args command;
  read_arguments(&command);
  if(command.headless) {
    command_streams();
    if(!command.argc){fputs(startup_usage,stderr);return 2;}
    known_find_root();
    return np_headless_run(command.argc,command.argv,calculators_root[0]?calculators_root:NULL);
  }
  np_theme_init();
  window_settings=np_ws_defaults();settings_load();
  /* the HP-75C's HP-IL drive, printer and DOSLINK (doc/native/hp75.md) */
  {char dir[4096];np_hp75_hpil h={.devices=NP_HP75_PRINTER};
   if(hp75_hpil_folder(dir,sizeof dir)){
     h.devices|=NP_HP75_DISC|NP_HP75_DOSLINK;
     snprintf(h.disc[0],sizeof h.disc[0],"%s\\HDRIVE1.DAT",dir);
     snprintf(h.dos_in,sizeof h.dos_in,"%s\\EMU_IN.DAT",dir);
     snprintf(h.dos_out,sizeof h.dos_out,"%s\\EMU_OUT.DAT",dir);}
   hp75_hpil_settings_load(&h);   /* the files chosen in HP-75 HP-IL Devices */
   np_hp75_hpil_defaults(&h);}
  hp75_settings_load();
  hp41_font_load();
  np_lp_set_keep_awake(lp_setting_load("DisableSleep",false));
  np_set_lp_guise(lp_setting_load("ShowKeys",true));
  host_clock_load();   /* before a calculator opens: a cold start may set the clock */
  overlay_library_load();   /* before a calculator opens: a saved state names its overlay */
  static startup_request request;startup_arguments(&request,&command);
  if(request.usage[0])MessageBoxA(NULL,request.usage,"Command line",MB_ICONERROR);
  if(!settings_single_instance(request.document,request.model)) {
    if(request.files.nprograms||request.files.nmods) {
      command_streams();
      fputs("nonpareil.exe: Single Instance skipped --program and --mod.\n",stderr);
    }
    return 0;
  }
  SetProcessDPIAware();
  INITCOMMONCONTROLSEX controls={sizeof controls,ICC_STANDARD_CLASSES|ICC_LISTVIEW_CLASSES|ICC_TAB_CLASSES|ICC_TREEVIEW_CLASSES};InitCommonControlsEx(&controls);
  NONCLIENTMETRICSA metrics={sizeof metrics};
  if(SystemParametersInfoA(SPI_GETNONCLIENTMETRICS,sizeof metrics,&metrics,0))ui_font=CreateFontIndirectA(&metrics.lfMessageFont);
  if(!ui_font)ui_font=(HFONT)GetStockObject(DEFAULT_GUI_FONT);
  listing_font=create_listing_font(metrics.lfMessageFont.lfHeight?metrics.lfMessageFont.lfHeight:-15);
  font_hook=SetWindowsHookExA(WH_CBT,font_activation,NULL,GetCurrentThreadId());
  np_audio_open();
  WNDCLASSA wc = {0};
  wc.lpfnWndProc = wndproc;
  wc.hInstance = instance;
  wc.lpszClassName = "NonpareilNative";
  wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  wc.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(1));
  wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
  RegisterClassA(&wc);
  WNDCLASSA pwc = wc;
  pwc.lpfnWndProc = paperproc;
  pwc.lpszClassName = "NonpareilPaper";
  RegisterClassA(&pwc);
  WNDCLASSA bwc = wc;
  bwc.lpfnWndProc = breakpointproc;
  bwc.lpszClassName = "NonpareilBreakpoints";
  RegisterClassA(&bwc);
  WNDCLASSA hwc = wc;
  hwc.lpfnWndProc = hpilproc;
  hwc.lpszClassName = "NonpareilHpil";
  RegisterClassA(&hwc);
  WNDCLASSA iwc = wc;
  iwc.lpfnWndProc = infraredproc;
  iwc.lpszClassName = "NonpareilInfrared";
  RegisterClassA(&iwc);
  WNDCLASSA swc=wc;swc.lpfnWndProc=serialproc;swc.lpszClassName="NonpareilSerial";RegisterClassA(&swc);
  WNDCLASSA mwc = wc;
  mwc.lpfnWndProc = moduleproc;
  mwc.lpszClassName = "NonpareilModules";
  RegisterClassA(&mwc);
  WNDCLASSA h75wc=wc;h75wc.lpfnWndProc=hp75_moduleproc;h75wc.lpszClassName="NonpareilHp75Modules";RegisterClassA(&h75wc);
  WNDCLASSA h75ilwc=wc;h75ilwc.lpfnWndProc=hp75_hpilproc;h75ilwc.lpszClassName="NonpareilHp75Hpil";RegisterClassA(&h75ilwc);
  WNDCLASSA pmwc = wc;
  pmwc.lpfnWndProc = np_pm_proc;
  pmwc.lpszClassName = "NonpareilProgramMemory";
  RegisterClassA(&pmwc);
  WNDCLASSA twc = wc;
  twc.lpfnWndProc = traceproc;
  twc.lpszClassName = "NonpareilTrace";
  RegisterClassA(&twc);
  WNDCLASSA swc2=wc;swc2.lpfnWndProc=stepnproc;swc2.lpszClassName="NonpareilStepN";RegisterClassA(&swc2);
  WNDCLASSA mewc = wc; mewc.lpfnWndProc=memoryeditproc; mewc.lpszClassName="NonpareilMemoryEdit"; RegisterClassA(&mewc);
  back_register();   /* The Back Label window */
  HMENU menu = CreateMenu(), file = CreatePopupMenu(), edit = CreatePopupMenu(),
        tools = CreatePopupMenu(), view = CreatePopupMenu(),
        help = CreatePopupMenu();
  known_menu=CreatePopupMenu();
  /* A second Nonpareil+ window, a process of its own (the two are
     kept apart: one keeps a calculator's autosave and paper, the other saves separately). */
  AppendMenuA(file, MF_STRING, NEW_WINDOW, "&New Window");
  AppendMenuA(file, MF_SEPARATOR, 0, NULL);
  AppendMenuA(file,MF_POPUP,(UINT_PTR)known_menu,"&Choose Calculator");
  AppendMenuA(file, MF_STRING, OPEN, "&Open Calculator...");
  skin_menu=CreatePopupMenu();
  AppendMenuA(file,MF_POPUP,(UINT_PTR)skin_menu,"Select s&kin");
  /* Firmware lives here, not in a menu of its own. */
  firmware_menu=CreatePopupMenu();
  /* Menu positions do not share the command ID range with the other menus. */
  MENUINFO firmware_info={.cbSize=sizeof firmware_info,.fMask=MIM_STYLE,.dwStyle=MNS_NOTIFYBYPOS};
  SetMenuInfo(firmware_menu,&firmware_info);
  AppendMenuA(file,MF_POPUP,(UINT_PTR)firmware_menu,"F&irmware");
  /* The model's appearance versions, remembered per model; the submenu is
     in View (see np_ux_view_menu). */
  variant_menu=CreatePopupMenu();
  HMENU recent = CreatePopupMenu();
  AppendMenuA(file, MF_POPUP | MF_STRING, (UINT_PTR)recent,
              "&Recent Calculators");
  AppendMenuA(file, MF_SEPARATOR, 0, NULL);
  AppendMenuA(file, MF_STRING, RESTORE, "Open S&tate...");
  AppendMenuA(file, MF_STRING, SAVE, "&Save State As...");
  AppendMenuA(file, MF_STRING, HP41_NEW, "New &HP-41 Session...");
  AppendMenuA(file, MF_STRING, LOD_OPEN, "Import &V41 Configuration...");
  AppendMenuA(file, MF_STRING, LOD_SAVE, "&Export V41 Configuration...");
  AppendMenuA(file, MF_STRING, DUMP_OPEN, "Import HP-41 &DM41 Dump...");
  AppendMenuA(file, MF_STRING, DUMP_SAVE, "Export HP-41 D&M41 Dump...");
  AppendMenuA(file, MF_SEPARATOR, 0, NULL);
  AppendMenuA(file,MF_STRING,SETTINGS,"Settin&gs...");
  AppendMenuA(file, MF_STRING, QUIT, "E&xit");
  /* Labels and shortcut column from win32_ux.h. */
  static const UINT edit_ids[]={[NP_UX_EDIT_PAUSE]=PAUSE,[NP_UX_EDIT_RESET]=RESET,[NP_UX_EDIT_FACTORY_RESET]=FACTORY_RESET,
    [NP_UX_EDIT_COPY_VALUE]=COPY_DISPLAY_VALUE,[NP_UX_EDIT_COPY_TEXT]=COPY_DISPLAY_TEXT,
    [NP_UX_EDIT_COPY_IMAGE]=COPY_DISPLAY_IMAGE,[NP_UX_EDIT_PASTE]=PASTE_STACK};
  for(int i=0;i<NP_UX_EDIT_COUNT;i++)
    if(np_ux_edit_menu[i].command==NP_UX_EDIT_SEPARATOR)AppendMenuA(edit,MF_SEPARATOR,0,NULL);
    else AppendMenuA(edit,MF_STRING,edit_ids[np_ux_edit_menu[i].command],np_ux_edit_menu[i].label);
  /* The entries are np_ux_speed_* (win32_ux.h); Maximum (0) is separate. */
  HMENU speed=speed_menu=CreatePopupMenu();
  for(int i=0;i<NP_UX_SPEED_COUNT-1;i++)
    AppendMenuA(speed,MF_STRING|(i==NP_UX_SPEED_DEFAULT?MF_CHECKED:0),SPEED_BASE+i,np_ux_speed_labels[i]);
  AppendMenuA(speed,MF_STRING,MAXIMUM_SPEED,"Maximum (as fast as possible)");


  /* The programmable models' step viewer/editor. */
  AppendMenuA(tools, MF_STRING, PROGRAM_MEMORY, np_ux_tools[NP_UX_PROGRAM_MEMORY].menu);
  AppendMenuA(tools, MF_STRING, USER_STACK, np_ux_tools[NP_UX_STACK].menu);
  AppendMenuA(tools, MF_STRING, PROGRAM_DEBUGGER, "Program &Debugger...");
  AppendMenuA(tools, MF_STRING, DEBUG, "&Internal Debugger...");
  AppendMenuA(tools, MF_SEPARATOR, 0, NULL);
  AppendMenuA(tools, MF_STRING, CARD_LIBRARY, np_ux_tools[NP_UX_CARD_LIBRARY].menu);
  AppendMenuA(tools, MF_STRING, PROGRAM_LIBRARY, np_ux_tools[NP_UX_PROGRAM_LIBRARY].menu);
  AppendMenuA(tools, MF_STRING, HP75_LOAD, "Load Program...");   /* HP-75: its files from this computer */
  AppendMenuA(tools, MF_SEPARATOR, 0, NULL);
  /* The calculator-specific tools, in the groups, each after a separator.
     capabilities_menu hides what a calculator lacks and normalize_separators then drops the
     separator of a group left empty. The HP-75's items go in the slots
     marked "HP-75". */
                                                      /* 1: modules, after Program Library's separator */
  AppendMenuA(tools, MF_STRING, WAND_WINDOW, np_ux_tools[NP_UX_WAND].menu);
  AppendMenuA(tools, MF_STRING, MODULE_REMOVE, np_ux_tools[NP_UX_MODULES].menu);
  AppendMenuA(tools, MF_STRING, HP75_MODULES, np_ux_tools[NP_UX_HP75_MODULES].menu);   /* HP-75: HP-75 Modules */
  AppendMenuA(tools, MF_SEPARATOR, 0, NULL);          /* 2: the HP-41's memory and ROMs */
  AppendMenuA(tools, MF_STRING, NUT_RAM, np_ux_tools[NP_UX_NUT_RAM].menu);
  AppendMenuA(tools, MF_STRING, MODULE_PAGES, np_ux_tools[NP_UX_ROM_PAGES].menu);
  AppendMenuA(tools, MF_STRING, MODULE_REPORT, np_ux_tools[NP_UX_MODULE_INFO].menu);
  AppendMenuA(tools, MF_STRING, MEMORY_EDIT, np_ux_tools[NP_UX_MEMORY_EDITOR].menu);
  AppendMenuA(tools, MF_SEPARATOR, 0, NULL);          /* 3: cards */
  AppendMenuA(tools, MF_STRING, CARD41_READ, "Read Card...");   /* No module named */
  AppendMenuA(tools, MF_STRING, CARD41_WRITE, "Write Card...");
  AppendMenuA(tools, MF_STRING, CARD_OPEN, "Insert Card...");
  AppendMenuA(tools, MF_STRING, CARD_NEW, "Insert Blank Card");
  AppendMenuA(tools, MF_STRING, CARD_RECORD, "Write to Card");
  AppendMenuA(tools, MF_STRING, CARD_LABEL, "Label Card...");
  AppendMenuA(tools, MF_STRING, CARD_SAVE, "Save Returned Card...");
  AppendMenuA(tools, MF_SEPARATOR, 0, NULL);          /* 4: HP-IL */
  AppendMenuA(tools, MF_STRING, HPIL, np_ux_tools[NP_UX_HPIL].menu);
  AppendMenuA(tools, MF_STRING, PILBOX_SERIAL, np_ux_tools[NP_UX_PILBOX_SERIAL].menu);
  AppendMenuA(tools, MF_STRING, HP75_HPIL, np_ux_tools[NP_UX_HP75_HPIL].menu);   /* HP-75: HP-75 HP-IL Devices... */
  AppendMenuA(tools, MF_SEPARATOR, 0, NULL);          /* 5: printers and paper */
  AppendMenuA(tools, MF_STRING, INFRARED, np_ux_tools[NP_UX_INFRARED].menu);
  AppendMenuA(tools, MF_STRING, THERMAL_UDP, np_ux_tools[NP_UX_THERMAL_UDP].menu);
  AppendMenuA(tools, MF_STRING, THERMAL_SERIAL, np_ux_tools[NP_UX_THERMAL_SERIAL].menu);
  HMENU printer_mode = printer_mode_popup = CreatePopupMenu();
  AppendMenuA(printer_mode, MF_STRING, PRINTER_MODE_BASE, "MAN (manual)");
  AppendMenuA(printer_mode, MF_STRING, PRINTER_MODE_BASE + 2, "NORM (normal)");
  AppendMenuA(printer_mode, MF_STRING, PRINTER_MODE_BASE + 1, "TRACE");
  AppendMenuA(tools, MF_POPUP, (UINT_PTR)printer_mode, "82143A Printer Mode");
  AppendMenuA(tools, MF_STRING, PAPER, np_ux_tools[NP_UX_PAPER].menu);
  AppendMenuA(tools, MF_STRING, PAPER_SAVE, "Export Printer Paper...");
  AppendMenuA(tools, MF_STRING, PAPER_COPY_TEXT, "Copy Printer Paper as Text");
  AppendMenuA(tools, MF_STRING, PAPER_SAVE_TEXT, "Save Printer Paper as Text...");
  AppendMenuA(tools, MF_STRING, PAPER_CLEAR, "Clear Printer Paper");
  /* View > HP-75 Large Screen, appended to View by capabilities_menu while a Large Screen face is open. */
  hp41_font_popup = CreatePopupMenu();
  for (int i = 0; np_hp41_font_name(i); i++)
    AppendMenuA(hp41_font_popup, MF_STRING, HP41_FONT_BASE + i, np_hp41_font_name(i));
  HMENU hp75_screen = hp75_screen_popup = CreatePopupMenu();
  for (unsigned i = 0; i < np_hp75_screen_size_count; i++) {
    char label[32];
    snprintf(label, sizeof label, "%d x %d%s", np_hp75_screen_sizes[i].cols, np_hp75_screen_sizes[i].rows,
             i == NP_HP75_SCREEN_SIZE_DEFAULT ? " (default)" : "");
    AppendMenuA(hp75_screen, MF_STRING, HP75_SCREEN_BASE + 1 + i, label);
  }
  AppendMenuA(hp75_screen, MF_SEPARATOR, 0, NULL);
  AppendMenuA(hp75_screen, MF_STRING, HP75_KEY_HINTS, "Show Key Hints");
  HMENU hp75_font = CreatePopupMenu();
  for (int i = 0; i < NP_HP75_FONT_COUNT; i++) {
    if (i == NP_HP75_FONT_INCONSOLATA || i == NP_HP75_FONT_LCD)
      AppendMenuA(hp75_font, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hp75_font, MF_STRING, HP75_FONT_BASE + i, np_hp75_screen_font_name(i));
  }
  AppendMenuA(hp75_screen, MF_POPUP, (UINT_PTR)hp75_font, "Font");
  help_menu = help;
  docs_menu = CreatePopupMenu();
  AppendMenuA(help, MF_POPUP, (UINT_PTR)docs_menu, "HP &Documentation");
  AppendMenuA(help, MF_SEPARATOR, 0, NULL);
  AppendMenuA(help, MF_STRING, KEYBOARD_HELP, "&Keyboard...");
  AppendMenuA(help, MF_STRING, KEYMAP_LABELS, "Show Keyboard &Mappings");
  AppendMenuA(help, MF_STRING, ABOUT, "&About");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)file, "&File");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)edit, "&Edit");
  /* 149: Emulation Speed | Rotate, Lock, Keep Proportions | Zoom (Zoom
     In, Zoom Out, Default Zoom | 0.5x ... the monitor's largest) | Back Faceplate;
     Variant comes after Back Faceplate. The labels and order are
     np_ux_view_menu and np_ux_zoom_menu (win32_ux.h). */
  static const UINT view_ids[]={
    [NP_UX_VIEW_ROTATE]=ROTATE_ORIENTATION,[NP_UX_VIEW_LOCK]=ORIENTATION_LOCK,
    [NP_UX_VIEW_PROPORTIONS]=KEEP_PROPORTIONS,[NP_UX_VIEW_MAGNIFY]=MAGNIFY_DISPLAY,
    [NP_UX_VIEW_COMPACT]=COMPACT_MODE,[NP_UX_VIEW_BACK]=BACK_VIEW};
  static const UINT zoom_ids[]={[NP_UX_ZOOM_IN]=ZOOM_IN,[NP_UX_ZOOM_OUT]=ZOOM_OUT,[NP_UX_ZOOM_DEFAULT]=DEFAULT_SIZE};
  HMENU zoom=zoom_popup=CreatePopupMenu();
  for(int i=0;i<NP_UX_ZOOM_MENU_ITEMS;i++) {
    if(np_ux_zoom_menu[i].command==NP_UX_ZOOM_SEPARATOR)AppendMenuA(zoom,MF_SEPARATOR,0,NULL);
    else if(np_ux_zoom_menu[i].command==NP_UX_ZOOM_SIZES) {
      zoom_geometry none={0};zoom_sizes_build(NULL,none);   /* the sizes, last: rebuilt as View opens */
    } else AppendMenuA(zoom,MF_STRING,zoom_ids[np_ux_zoom_menu[i].command],np_ux_zoom_menu[i].label);
  }
  for(int i=0;i<NP_UX_VIEW_ITEMS;i++) {
    if(np_ux_view_menu[i].command==NP_UX_VIEW_SEPARATOR)AppendMenuA(view,MF_SEPARATOR,0,NULL);
    else if(np_ux_view_menu[i].command==NP_UX_VIEW_POPUP_SPEED)AppendMenuA(view,MF_POPUP,(UINT_PTR)speed,np_ux_view_menu[i].label);
    else if(np_ux_view_menu[i].command==NP_UX_VIEW_POPUP_VARIANT)AppendMenuA(view,MF_POPUP,(UINT_PTR)variant_menu,np_ux_view_menu[i].label);
    else if(np_ux_view_menu[i].command==NP_UX_VIEW_POPUP_ZOOM)AppendMenuA(view,MF_POPUP,(UINT_PTR)zoom,np_ux_view_menu[i].label);
    else AppendMenuA(view,MF_STRING,view_ids[np_ux_view_menu[i].command],np_ux_view_menu[i].label);
  }
  view_menu=view;overlay_menu_build();   /* View > Overlay joins the menu while a calculator with overlays is open */
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)view, "&View");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)tools, "&Tools");
  AppendMenuA(menu, MF_POPUP, (UINT_PTR)help, "&Help");
  main_menu=menu;keep_proportions_load();
  WNDCLASSA listing_class=wc;listing_class.lpfnWndProc=listing_proc;listing_class.lpszClassName="NonpareilListing";listing_class.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassA(&listing_class);
  WNDCLASSA settings_class=wc;settings_class.lpfnWndProc=settings_proc;settings_class.lpszClassName="NonpareilSettings";RegisterClassA(&settings_class);
  HWND w = CreateWindowA(wc.lpszClassName, "Nonpareil+",
                         WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 640,
                         480, NULL, menu, instance, NULL);
  /* Ask for the small drawing itself, avoiding a scaled copy of the large class icon. */
  HICON small = LoadImageA(instance, MAKEINTRESOURCEA(1), IMAGE_ICON,
                           GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
  if (small) SetClassLongPtrA(w, GCLP_HICONSM, (LONG_PTR)small);
  capture_capability_menus(file,tools);capabilities_menu(w);
  settings_apply_window(w);
  known_start(w);   /* the catalog, while the window shows */
  /* The window shows and paints first. Then the message loop starts: the
     catalog of Choose Calculator (every faceplate and pac: the bulk of the startup time, and on Windows
     the hourglass that stayed for it) is read on a thread (known_start), unless a calculator named on
     the command line had it read already. A calculator or file to open waits for it. */
  startup_mark("before ShowWindow");
  ShowWindow(w, show);
  UpdateWindow(w);GdiFlush();
  startup_mark("window painted");
  if(request.has_known||request.document[0]||request.console){
    HCURSOR was=SetCursor(LoadCursor(NULL,IDC_WAIT));known_refresh();SetCursor(was);
    startup_mark("catalog read");
  }
  recent_load();
  rebuild_recent_menu(w);
  autosave_tell_kept(w);
  if(request.has_known)known_open(w,&request.known);
  else if(request.document[0])load_document(w,request.document);
  else if(request.console&&!request.usage[0])load_lod(w,""); /* /console alone: the prepared HP-41CV */
  else if((window_settings.flags&NP_WS_REOPEN)&&!new_one&&!request.usage[0]&&!request.files.nmods&&!request.files.nprograms)
    last_closed_open(w);
  if(app&&request.console) {
    sim_stop(app->sim);
    paused=true;
    CheckMenuItem(np_main_menu(w), PAUSE, MF_BYCOMMAND | MF_CHECKED);
    SendMessage(w, WM_COMMAND, DEBUG, 0);
  }
  if(app) {
    const np_cli *files=&request.files;
    int nmods=files->nmods,nprograms=files->nprograms;
    if(nmods||nprograms) {
      int plugged=1;
      const bool keep=nprograms && np_used(app);
      if(nprograms&&!np_startup_can_load(app)) {
        MessageBoxA(w,"Switch the calculator on or stop the running program, then use File > Program Memory.","Command line",MB_ICONERROR);
        plugged=0;
      }
      for(int i=0;plugged&&i<nmods;i++) {
        char why[200]="";
        if(!np_mod_install(app,calculators_root,files->mods[i],why,sizeof why)) {
          MessageBoxA(w,why[0]?why:"The module could not be plugged in.","Command line",MB_ICONERROR);
          plugged=0;break;
        }
      }
      if(plugged && nprograms) {
        char copy[4400]="",message[256]="";
        own_file made={0};
        bool loaded=false,ok=true;
        /* A resumed exit save may belong to an earlier session. Keep the
           calculator in front, as Open State does for unsaved work. */
        if(keep && !front_keep(copy,sizeof copy,&made)) {
          MessageBoxA(w,"Cannot keep what this calculator holds now. Release any held key, and check the autosave folder and free space. Nothing was imported.",
                      "Command line",MB_ICONERROR);
        } else {
          for(int i=0;i<nprograms;i++) {
            bool changed=false;
            ok=np_program_file_load(app,files->programs[i],&changed,message,sizeof message);
            if(!ok)break;
            loaded|=changed;
          }
          if(*copy && !loaded)own_drop(app->kml->model,copy,&made);
          if(*copy && loaded) {
            char kept[4600];
            replaced_prune(app->kml->model,INVALID_HANDLE_VALUE,&made);
            snprintf(kept,sizeof kept,"The saved state was kept as:\n%s\n\nFile > Open State opens it.",copy);
            MessageBoxA(w,kept,"Command line",MB_OK);
          }
          if(!ok)MessageBoxA(w,message[0]?message:"The program could not be loaded.","Command line",MB_ICONERROR);
        }
      }
    }
  }
  startup_mark("message loop");
  MSG msg;
  while (GetMessage(&msg, NULL, 0, 0) > 0) {
    if(db_translate(&msg))continue;
    if (pd.window && (msg.hwnd==pd.window || IsChild(pd.window,msg.hwnd))) {
      if (db_shortcut(pd.window,&msg) || IsDialogMessage(pd.window,&msg)) continue;
    }
    if(wand_window && IsDialogMessageW(wand_window, &msg)) continue;
    if(module_dialog_message(&msg)) continue;
    if((IsWindow(settings_window)&&IsDialogMessage(settings_window,&msg))||(user_stack_window && IsDialogMessage(user_stack_window,&msg))||np_cl_message(&msg) || module_browser_message(&msg) || np_pl_message(&msg) || np_win32_registers_message(&msg) || np_win32_program_memory_message(&msg))continue;
    /* The key left of 1 is the second shift; keep it out of dead-key composition. */
    if(!((msg.message==WM_KEYDOWN||msg.message==WM_KEYUP)&&((msg.lParam>>16)&0x1ff)==0x29))
      TranslateMessage(&msg);
    DispatchMessage(&msg);
  }
  if(!(window_settings.flags&NP_WS_MENU)&&main_menu)DestroyMenu(main_menu);
  if(instance_mutex)CloseHandle(instance_mutex);
  if(font_hook)UnhookWindowsHookEx(font_hook);
  if(small)DestroyIcon(small);
  DeleteObject(np_theme.panel);
  DeleteObject(np_theme.field);
  DeleteObject(ui_font);
  return (int)msg.wParam;
}
