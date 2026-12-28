/* SPDX-License-Identifier: GPL-2.0-or-later
 * Included by win32.c after its menu/load/geometry helpers. UI-thread only.
 */
static ULONGLONG autosave_last;
static bool autosave_error_shown;
static char autosave_identity[96];
static bool settings_directory(const char *variable,char *out,size_t size) {
  char base[4096];
  if(!environment_text(variable,base,sizeof base))return false;
  int used=snprintf(out,size,"%s\\NonpareilPlus",base);
  if(used<0||(size_t)used>=size)return false;
  return CreateDirectoryA(out,NULL)||GetLastError()==ERROR_ALREADY_EXISTS;
}
/* %APPDATA%\NonpareilPlus\HP-75: the HP-75C's HDRIVE1.DAT, EMU_OUT.DAT and EMU_IN.DAT */
static bool hp75_hpil_folder(char *out,size_t size) {
  char directory[4096];if(!settings_directory("APPDATA",directory,sizeof directory))return false;
  int n=snprintf(out,size,"%s\\HP-75",directory);
  return n>0&&(size_t)n<size&&(CreateDirectoryA(out,NULL)||GetLastError()==ERROR_ALREADY_EXISTS);
}
static bool settings_file(char *out,size_t size) {
  char directory[4096];if(!settings_directory("APPDATA",directory,sizeof directory))return false;
  int n=snprintf(out,size,"%s\\settings-v1.bin",directory);return n>0&&(size_t)n<size;
}
static void settings_load(void) {
  char path[4096];if(!settings_file(path,sizeof path))return;
  if(GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES)return;
  if(np_ws_read(path,&window_settings)!=1)
    MessageBoxA(NULL,"The saved settings could not be read. Defaults will be used; the file is preserved until you save Settings.","Settings",MB_OK|MB_ICONWARNING);
  np_dialect_set((np_dialect_t)window_settings.dialect);
  np_set_keymap_scheme((window_settings.flags&NP_WS_ALPHA_KEYS)?NP_KEYMAP_ALPHABETIC:NP_KEYMAP_SEMANTIC);
}
/* A reset checkpoint is separate from ordinary recovery and explicit saves.
   Its time is the lower bound for automatic recovery of this model. */
static bool factory_state_path(const char *model,char *path,size_t size,bool create) {
  if(!model||!np_known_id(model))return false;
  char directory[4096],folder[4096];
  if(!settings_directory("LOCALAPPDATA",directory,sizeof directory))return false;
  int n=snprintf(folder,sizeof folder,"%s\\FactoryReset",directory);
  if(n<0||n>=(int)sizeof folder)return false;
  if(create&&!CreateDirectoryA(folder,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
  n=snprintf(path,size,"%s\\%s.nst",folder,model);
  return n>0&&(size_t)n<size;
}
static void factory_reset_dialog(HWND w) {
  if(!app)return;
  np_app *current=app;
  sim_t *sim=app->sim;
  char model[64],name[64],message[400];
  if(!np_known_id(app->kml->model))return;
  snprintf(model,sizeof model,"%s",app->kml->model);
  snprintf(name,sizeof name,"%s",model);
  for(char *c=name;*c;c++)*c=(char)toupper((unsigned char)*c);
  unsigned caps=np_capabilities(app);
  const char *contents=(caps&(NP_CAP_PROGRAM_MEMORY|NP_CAP_PROGRAM_LIBRARY))?"programs and data":"data";
  const char *modules=(caps&(NP_CAP_HP41|NP_CAP_HP75))?" and remove any plug-in modules":"";
  snprintf(message,sizeof message,
           "Clear %s on the HP-%s%s?\n\n"
           "The current firmware, appearance and explicit state files are kept.",contents,name,modules);
  if(MessageBoxA(w,message,"Factory Reset",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONWARNING)!=IDOK)
    return;
  if(!IsWindow(w)||app!=current||app->sim!=sim||strcmp(app->kml->model,model))return;

  char path[4096];
  if(!tools_may_go(w))return;
  if(!factory_state_path(model,path,sizeof path,true)||!np_factory_reset(app,path)) {
    MessageBoxA(w,"Factory Reset could not save a fresh state. Release any key, finish any card transaction, "
                  "and check the recovery folder and free space. Your calculator and saved state were kept.",
                "Factory Reset",MB_OK|MB_ICONERROR);
    last_tick=GetTickCount64();
    return;
  }
  autosave_from[0]=0;front_file_is(path);
  follow_calculator(w,false);
  np_pause_notice_clear(&pause_notice);
  paused=!sim_running(app->sim);
  CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
  last_tick=GetTickCount64();
  InvalidateRect(w,NULL,FALSE);
}

/* The printed paper of each calculator model is kept between sessions, as on
   Android, in %LOCALAPPDATA%\NonpareilPlus\Paper\<model>.paper (np_paper_file): written when
   the calculator closes or another one opens, and two seconds after it changes while it runs,
   and read back whenever that model opens, whichever state it resumes. Clear Paper empties it. */
static const np_app *paper_kept_app;
static unsigned paper_kept_revision,paper_saved_revision; /* tried last; in the file */
static ULONGLONG paper_changed_at;
static bool paper_failed,paper_say; /* the last write failed; the timer is to say so */
static bool paper_keep_path(const np_app *a,char *path,size_t size) {
  char directory[4096],folder[4096];
  if(!a||!a->kml||!a->kml->model||!np_known_id(a->kml->model)||
     !settings_directory("LOCALAPPDATA",directory,sizeof directory))return false;
  int n=snprintf(folder,sizeof folder,"%s\\Paper",directory);
  if(n<0||n>=(int)sizeof folder||(!CreateDirectoryA(folder,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS))return false;
  n=snprintf(path,size,"%s\\%s.paper",folder,a->kml->model);
  return n>0&&(size_t)n<size;
}
/* One window keeps each calculator model's autosave and paper (the
   keeper, holding the claim "keeper:<model>", file_claim.h); another window on
   the same model is a companion. A companion runs as usual, but its autosave
   goes to a file of its own that Choose Calculator never resumes
   ("...-<model>.companion.nst", recovery only: File > Open State), it leaves
   the kept paper alone, and it says so. When the keeper closes or switches, a
   companion takes over within a few seconds and says that too. The HP-75's
   drive and DOSLINK files have claims of their own (np_hp75_hpil_refused). */
static np_claim *keeper;
static bool companion;
static ULONGLONG keeper_retry;
static void keeper_model_name(const np_app *a,char *name,size_t size) {
  snprintf(name,size,"HP-%s",a&&a->kml&&a->kml->model?a->kml->model:"");
  for(char *c=name;*c;c++)*c=(char)toupper((unsigned char)*c);
}
static void keeper_say(const char *text) {
  snprintf(keeper_notice,sizeof keeper_notice,"%s",text);
  keeper_notice_until=GetTickCount64()+15000;keeper_notice_new=true;
}
static void keeper_follow(np_app *a) {
  np_claim_release(keeper);keeper=NULL;companion=false;keeper_notice_until=0;keeper_notice[0]=0;
  if(!a||!a->kml||!a->kml->model||!np_known_id(a->kml->model))return;
  char claim[96],name[64],text[400];
  snprintf(claim,sizeof claim,"keeper:%s",a->kml->model);
  keeper=np_claim_name(claim);companion=!keeper;keeper_retry=GetTickCount64();
  keeper_model_name(a,name,sizeof name);
  int n=0;text[0]=0;
  if(companion)
    n=snprintf(text,sizeof text,"The %s is also open in another window, which keeps its %s. "
               "Changes here are saved separately. Use File > Save State As to keep them.",name,
               np_capabilities(a)&NP_CAP_PRINTER?"autosave and paper":"autosave");
  unsigned refused=np_hp75_hpil_refused(a);
  if(refused&&n>=0&&(size_t)n<sizeof text){
    /* the files, then the devices, as a list: "A", "A and B", "A, B and C" */
    static const struct {unsigned bit;const char *file,*device;} dev[]={
      {NP_HP75_DISC,"HDRIVE1's disc image","HDRIVE1"},{NP_HP75_DISC2,"HDRIVE2's disc image","HDRIVE2"},
      {NP_HP75_DOSLINK,"DOSLINK's output file","DOSLINK"}};
    char files[160]="",devices[64]="";
    int count=0,total=0;
    for(unsigned i=0;i<sizeof dev/sizeof dev[0];i++)if(refused&dev[i].bit)total++;
    for(unsigned i=0;i<sizeof dev/sizeof dev[0];i++){
      if(!(refused&dev[i].bit))continue;
      const char *join=!count?"":count==total-1?" and ":", ";
      count++;
      snprintf(files+strlen(files),sizeof files-strlen(files),"%s%s",join,dev[i].file);
      snprintf(devices+strlen(devices),sizeof devices-strlen(devices),"%s%s",join,dev[i].device);
    }
    snprintf(text+n,sizeof text-(size_t)n,"%s%s %s in use, so this HP-75 has no %s.",n?"\n":"",
             files,total==1?"is":"are",devices);
  }
  if(text[0])keeper_say(text);
}
/* From the main timer: a companion asks every 5 s whether the keeper has gone. */
static void keeper_timer(ULONGLONG now) {
  if(!companion||!app||now-keeper_retry<5000)return;
  keeper_retry=now;
  char claim[96],name[64],text[300];
  snprintf(claim,sizeof claim,"keeper:%s",app->kml->model);
  if(!(keeper=np_claim_name(claim)))return;
  /* Follow the first window's final roll unless this one printed too.
     In that case keep the other roll beside it before replacing anything. */
  char path[4096],copy[4096]="";
  if(app->paper) {
    if(!paper_keep_path(app,path,sizeof path))goto leave;
    bool exists=GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES;
    if(!exists&&GetLastError()!=ERROR_FILE_NOT_FOUND)goto leave;
    if(app->paper_revision==paper_saved_revision) {
      if(exists) {
        if(!np_paper_file(app,path,false))goto leave;
      } else if(app->paper_lines)np_paper_clear(app);
      paper_saved_revision=app->paper_revision;
    } else if(exists) {
      SYSTEMTIME t;GetLocalTime(&t);
      int n=snprintf(copy,sizeof copy,"%.*s-other-window-%04u%02u%02u-%02u%02u%02u%03u.paper",
                     (int)strlen(path)-6,path,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
      if(n<0||n>=(int)sizeof copy||!CopyFileA(path,copy,TRUE))goto leave;
    }
  }
  companion=false;autosave_from[0]=0;autosave_not_own=true; /* another name, perhaps with an earlier calculator of this session */
  paper_kept_app=app;paper_kept_revision=paper_saved_revision;paper_changed_at=0;
  keeper_model_name(app,name,sizeof name);
  snprintf(text,sizeof text,"This window now keeps the %s's %s.",name,
           np_capabilities(app)&NP_CAP_PRINTER?"autosave and paper":"autosave");
  if(*copy)snprintf(text+strlen(text),sizeof text-strlen(text)," The other window's paper was kept in %s.",copy);
  keeper_say(text);
  return;
leave:
  np_claim_release(keeper);keeper=NULL;
}
/* WM_CLOSE with Auto Save On Exit, after the save: where a companion's went. */
static void keeper_closing_note(HWND w) {
  char path[4096],name[64],text[4600];
  if(!autosave_path(path,sizeof path)||GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES)return;
  keeper_model_name(app,name,sizeof name);
  snprintf(text,sizeof text,"The %s is also open in another window, which keeps its autosave.\n\n"
           "This window's calculator was saved to:\n%s\n\nFile > Open State opens it.",name,path);
  MessageBoxA(w,text,"Auto Save On Exit",MB_OK|MB_ICONINFORMATION);
}
/* False: the paper of a is not in its file, and closing it would lose what is printed on it. */
static bool paper_keep(np_app *a) {
  char path[4096];
  if(a==app&&companion){paper_changed_at=0;return true;}  /* the keeper's roll is not ours to replace */
  paper_changed_at=0;
  if(!a||!a->paper||!a->kml||!a->kml->model||!np_known_id(a->kml->model))return true;
  const unsigned revision=a->paper_revision;
  if(a==paper_kept_app&&revision==paper_saved_revision)return true;
  bool kept=paper_keep_path(a,path,sizeof path)&&np_paper_file(a,path,true);
  bool news=a==paper_kept_app&&revision!=paper_kept_revision;
  /* A failed write waits for the next print, another calculator or the end: not for the next tick. */
  if(a==paper_kept_app) {
    paper_kept_revision=revision;
    if(kept)paper_saved_revision=revision;
  }
  if(kept)paper_failed=paper_say=false;
  else if(news&&!paper_failed)paper_failed=paper_say=true;
  return kept||!a->paper_lines||(a==paper_kept_app&&revision==paper_saved_revision);
}
static void paper_folder_name(char *out,size_t size) {
  char directory[4096];
  if(!settings_directory("LOCALAPPDATA",directory,sizeof directory))snprintf(directory,sizeof directory,"%%LOCALAPPDATA%%\\NonpareilPlus");
  snprintf(out,size,"%s\\Paper",directory);
}
static INT_PTR CALLBACK paper_ask_dialog(HWND d,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_INITDIALOG) {
    char folder[4200],name[64],text[4500];
    SetWindowTextA(d,"Printer Paper");
    SetWindowPos(d,NULL,0,0,556,214,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    paper_folder_name(folder,sizeof folder);keeper_model_name(app,name,sizeof name);
    snprintf(text,sizeof text,"The %s's printer paper cannot be saved in %s. Check the folder and the free space.\n\n"
             "If you continue without the paper, what is printed on it is lost.",name,folder);
    modules_control(d,"STATIC",text,SS_EDITCONTROL|SS_NOPREFIX,16,14,520,112,0);
    modules_control(d,"BUTTON","Try Again",WS_TABSTOP,16,140,100,28,IDRETRY);
    modules_control(d,"BUTTON","Save As...",WS_TABSTOP,124,140,100,28,IDYES);
    modules_control(d,"BUTTON","Continue Without Paper",WS_TABSTOP,232,140,196,28,IDNO);
    HWND cancel=modules_control(d,"BUTTON","Cancel",BS_DEFPUSHBUTTON|WS_TABSTOP,436,140,100,28,IDCANCEL);
    tool_scale(d);
    SendMessage(d,DM_SETDEFID,IDCANCEL,0);SetFocus(cancel);
    return FALSE;
  }
  if(msg==WM_COMMAND&&HIWORD(wp)==BN_CLICKED&&(LOWORD(wp)==IDRETRY||LOWORD(wp)==IDYES||LOWORD(wp)==IDNO||LOWORD(wp)==IDCANCEL)) {
    EndDialog(d,LOWORD(wp));
    return TRUE;
  }
  return FALSE;
}
static bool paper_save_elsewhere(HWND w) {
  char path[4096];
  snprintf(path,sizeof path,"%s-paper.png",app->kml->model);
  if(!choose(w,path,true,"PNG image (*.png)\0*.png\0Portable bitmap (*.pbm)\0*.pbm\0Text file (*.txt)\0*.txt\0\0"))return false;
  const char *dot=strrchr(path,'.');
  bool ok;
  if(dot&&!_stricmp(dot,".txt")) {
    size_t size=0;char *text=paper_text_or_notice(w,&size);
    if(!text)return false;
    ok=np_write_file_atomic(path,text,size);
    free(text);
  } else ok=dot&&!_stricmp(dot,".pbm")?np_paper_save(app,path):np_paper_save_png(app,path,(window_settings.flags&NP_WS_BLUE_PRINT)!=0);
  if(!ok)MessageBoxA(w,"No paper to export, or the file could not be written.","Printer",MB_ICONERROR);
  return ok;
}
/* Closing the window without Auto Save On Exit, or another calculator or state in its place, after a change that is in
   no file. lp: whether the window closes. */
static INT_PTR CALLBACK changes_ask_dialog(HWND d,UINT msg,WPARAM wp,LPARAM lp) {
  if(msg==WM_INITDIALOG) {
    char name[64],text[400];
    SetWindowTextA(d,"Save Changes");
    SetWindowPos(d,NULL,0,0,436,196,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    keeper_model_name(app,name,sizeof name);
    if(companion&&(window_settings.flags&NP_WS_AUTOSAVE))
      snprintf(text,sizeof text,"The %s is also open in another window, which keeps the automatic save.\n\n"
               "Do you want to save this copy under a name?",name);
    else {
      const char *loss=(np_capabilities(app)&(NP_CAP_PROGRAM_MEMORY|NP_CAP_PROGRAM_LIBRARY))?
        "If you don't save, its programs and data are lost.":"Unsaved changes will be lost.";
      snprintf(text,sizeof text,"Do you want to save the changes to the %s?\n\n%s\n\n"
               "Settings > General > %s saves without asking.",name,loss,lp?"Auto Save On Exit":"Auto Save Files");
    }
    modules_control(d,"STATIC",text,SS_EDITCONTROL|SS_NOPREFIX,16,14,400,96,0);
    HWND save=modules_control(d,"BUTTON","Save...",BS_DEFPUSHBUTTON|WS_TABSTOP,96,122,100,28,IDYES);
    modules_control(d,"BUTTON","Don't Save",WS_TABSTOP,204,122,100,28,IDNO);
    modules_control(d,"BUTTON","Cancel",WS_TABSTOP,312,122,100,28,IDCANCEL);
    tool_scale(d);
    SendMessage(d,DM_SETDEFID,IDYES,0);SetFocus(save);
    return FALSE;
  }
  if(msg==WM_COMMAND&&HIWORD(wp)==BN_CLICKED&&(LOWORD(wp)==IDYES||LOWORD(wp)==IDNO||LOWORD(wp)==IDCANCEL)) {
    EndDialog(d,LOWORD(wp));
    return TRUE;
  }
  return FALSE;
}
/* False: the calculator stays. Save asks for the file, and a save that is cancelled or fails keeps the calculator too.
   Not closing: autosave_checkpoint came just before. With Auto Save Files on its file is of this moment, also while a
   program is running; a companion's file is not offered again. */
static bool changes_may_go(HWND w,bool closing) {
  static bool asking;
  if(asking)return false;
  if(!closing&&(window_settings.flags&NP_WS_AUTOSAVE)&&!companion)return true;
  if(!np_changed(app))return true;
  struct { DLGTEMPLATE t; WORD menu,cls,title; } tpl={{0},0,0,0};
  tpl.t.style=DS_MODALFRAME|DS_CENTER|WS_POPUP|WS_CAPTION|WS_SYSMENU;
  tpl.t.cx=218;tpl.t.cy=92;
  const unsigned asked=calculator_number;
  asking=true;
  int answer=(int)DialogBoxIndirectParamA(GetModuleHandle(NULL),&tpl.t,w,changes_ask_dialog,closing);
  bool go=false;
  if(asked==calculator_number) {
    char path[4096];
    snprintf(path,sizeof path,"%s.nst",app->kml->model);
    go=answer==IDNO||(answer==IDYES&&state_save_as(w,path));
  }
  asking=false;
  last_tick=GetTickCount64();
  return go;
}
/* Before the calculator is closed or changed: its paper is saved, or the user is asked. False: stay with it. */
static bool paper_may_go(HWND w) {
  static bool asking;
  if(asking)return false;
  for(;;) {
    if(!app||paper_keep(app))return true;
    paper_failed=true;paper_say=false;  /* said here */
    struct { DLGTEMPLATE t; WORD menu,cls,title; } tpl={{0},0,0,0};
    tpl.t.style=DS_MODALFRAME|DS_CENTER|WS_POPUP|WS_CAPTION|WS_SYSMENU;
    tpl.t.cx=278;tpl.t.cy=100;
    const unsigned asked=calculator_number;
    asking=true;
    int answer=(int)DialogBoxIndirectParamA(GetModuleHandle(NULL),&tpl.t,w,paper_ask_dialog,0);
    bool saved=answer==IDYES&&asked==calculator_number&&paper_save_elsewhere(w);
    asking=false;
    last_tick=GetTickCount64();
    if(asked!=calculator_number)return false;
    if(saved||answer==IDNO)return true;
    if(answer!=IDRETRY&&answer!=IDYES)return false;
  }
}
static void paper_resume(np_app *a) {
  char path[4096];
  keeper_follow(a);  /* every switch of calculator passes here */
  if(a&&a->paper&&paper_keep_path(a,path,sizeof path))np_paper_file(a,path,false);
  paper_kept_app=a;paper_saved_revision=paper_kept_revision=a?a->paper_revision:0;paper_changed_at=0;
}
static void paper_keep_timer(HWND w,ULONGLONG now) {
  if(paper_say) {
    paper_say=false;
    char folder[4200],text[4500];
    paper_folder_name(folder,sizeof folder);
    snprintf(text,sizeof text,"Cannot save the printer paper in %s. Check the folder and the free space. "
             "Saving is tried again when something is printed or the calculator is closed.",folder);
    MessageBoxA(w,text,"Printer Paper",MB_OK|MB_ICONWARNING);
    return;
  }
  if(!app||app!=paper_kept_app||app->paper_revision==paper_kept_revision)return;
  if(!paper_changed_at)paper_changed_at=now;
  else if(now-paper_changed_at>=2000)paper_keep(app);
}
static bool autosave_path(char *path,size_t size) {
  char directory[4096],folder[4096];
  if(!app||!np_known_id(app->kml->model)||!settings_directory("LOCALAPPDATA",directory,sizeof directory))return false;
  int n=snprintf(folder,sizeof folder,"%s\\Autosave",directory);
  if(n<0||n>=(int)sizeof folder||(!CreateDirectoryA(folder,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS))return false;
  if(!autosave_identity[0]) {
    FILETIME time;GetSystemTimeAsFileTime(&time);
    snprintf(autosave_identity,sizeof autosave_identity,"%08lx%08lx-%lu",(unsigned long)time.dwHighDateTime,(unsigned long)time.dwLowDateTime,(unsigned long)GetCurrentProcessId());
  }
  n=snprintf(path,size,"%s\\%s-%s%s.nst",folder,autosave_identity,app->kml->model,companion?".companion":"");
  return n>0&&(size_t)n<size;
}
/* The newest "-kept-" (put aside) or "-saved-" (replaced by a state file) of this calculator; empty when there is none. */
static void autosave_newest(char *path,size_t size,const char *kind) {
  char directory[4096],pattern[4200],newest[MAX_PATH]="";
  WIN32_FIND_DATAA found;
  *path=0;
  if(!settings_directory("LOCALAPPDATA",directory,sizeof directory)||
     snprintf(pattern,sizeof pattern,"%s\\Autosave\\%s-%s-*.nst",directory,app->kml->model,kind)>=(int)sizeof pattern)return;
  HANDLE find=FindFirstFileA(pattern,&found);
  if(find==INVALID_HANDLE_VALUE)return;
  do if(strcmp(found.cFileName,newest)>0)snprintf(newest,sizeof newest,"%s",found.cFileName);
  while(FindNextFileA(find,&found));
  FindClose(find);
  if(snprintf(path,size,"%s\\Autosave\\%s",directory,newest)>=(int)size)*path=0;
}
/* LastState has "kept.MODEL" once something was put aside: its folder until the next start has told it, then an empty text. */
static bool kept_noted(const char *model,const char *folder) {
  HKEY key;char name[80];bool was;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\LastState",0,NULL,0,KEY_QUERY_VALUE|KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS)return true;
  snprintf(name,sizeof name,"kept.%s",model);
  was=RegQueryValueExA(key,name,NULL,NULL,NULL,NULL)==ERROR_SUCCESS;
  if(!folder)RegDeleteValueA(key,name);
  else if(!was)RegSetValueExA(key,name,0,REG_SZ,(const BYTE*)folder,(DWORD)strlen(folder)+1);
  RegCloseKey(key);return was;
}
static bool files_equal(const char *one,const char *other) {
  FILE *a=fopen(one,"rb"),*b=fopen(other,"rb");bool same=a&&b;int c;
  if(same)do{c=getc(a);same=c==getc(b);}while(same&&c!=EOF);
  if(a)fclose(a);
  if(b)fclose(b);
  return same;
}
/* What the program deletes in the Autosave folder. A name does not tell who made a file, so each one it makes is written
   down: its name, size, time in milliseconds since 1970 and SHA-256, a line each, the oldest first. Only a file in the list
   is ever deleted, and only while all of that still holds, looked at through a handle that keeps others from writing to it.
   So files of version 1.0, those the user put there or saved over, and all of them when a list cannot be read, stay.
   MODEL-saved.list has the copies made before a state file replaced a calculator, as on Linux: the newest five stay.
   MODEL-autosave.list has the automatic saves. Each session writes its own, and its line also has the SHA-256 of the
   content it went on from ("-": none) and whether nothing was done in it. The newest ten stay of those that a save came from:
   by content, not by name, because another window can have saved into the file meanwhile. All others stay. */
enum { SAVED_FILES = 5, AUTOSAVE_FILES = 10, OWN_FILES = 64 };
static bool own_time(HANDLE file,own_file *e) {
  BY_HANDLE_FILE_INFORMATION d;
  if(!GetFileInformationByHandle(file,&d)||(d.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
  e->size=(unsigned long long)d.nFileSizeHigh<<32|d.nFileSizeLow;
  e->time=(long long)(((unsigned long long)d.ftLastWriteTime.dwHighDateTime<<32|d.ftLastWriteTime.dwLowDateTime)/10000)-11644473600000LL;
  return true;
}
static bool own_hash(HANDLE file,char text[65]) {
  static BYTE bytes[65536];BYTE hash[32];DWORD got=0,size=sizeof hash;
  HCRYPTPROV provider=0;HCRYPTHASH sum=0;
  bool ok=CryptAcquireContextA(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)&&CryptCreateHash(provider,CALG_SHA_256,0,0,&sum);
  while(ok&&(ok=ReadFile(file,bytes,sizeof bytes,&got,NULL))&&got)ok=CryptHashData(sum,bytes,got,0);
  ok=ok&&CryptGetHashParam(sum,HP_HASHVAL,hash,&size,0)&&size==sizeof hash;
  if(sum)CryptDestroyHash(sum);
  if(provider)CryptReleaseContext(provider,0);
  for(int i=0;i<32&&ok;i++)snprintf(text+2*i,3,"%02x",hash[i]);
  return ok;
}
/* The file as it is now, open for reading, or alone and to be deleted. */
static HANDLE own_open(const char *path,own_file *e,bool alone) {
  HANDLE file=CreateFileA(path,GENERIC_READ|(alone?DELETE:0),alone?0:FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
  if(file!=INVALID_HANDLE_VALUE&&(!own_time(file,e)||!own_hash(file,e->hash))){CloseHandle(file);return INVALID_HANDLE_VALUE;}
  return file;
}
static bool own_look(const char *path,own_file *e) {
  const char *name=strrchr(path,'\\');
  HANDLE file=name&&strlen(name+1)<sizeof e->name&&!strchr(name,' ')?own_open(path,e,false):INVALID_HANDLE_VALUE;
  if(file==INVALID_HANDLE_VALUE)return false;
  CloseHandle(file);strcpy(e->name,name+1);
  return true;
}
/* The state file the user last saved or opened for the model (state_remember). */
static bool own_is_users(const char *model,const char *path) {
  HKEY key;char user[4096];DWORD type=0,length=sizeof user-1;bool same=false;
  LONG result=RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\LastState",0,KEY_QUERY_VALUE,&key);
  if(result!=ERROR_SUCCESS)return result!=ERROR_FILE_NOT_FOUND;
  result=RegQueryValueExA(key,model,NULL,&type,(BYTE*)user,&length);
  if(result==ERROR_SUCCESS&&type==REG_SZ){user[length]=0;same=!_stricmp(user,path);}
  else same=result!=ERROR_FILE_NOT_FOUND;   /* not known: the file stays */
  RegCloseKey(key);return same;
}
static bool own_same(const own_file *a,const own_file *b) { return a->size==b->size&&a->time==b->time&&!strcmp(a->hash,b->hash); }
static void own_delete(const char *folder,const char *model,const own_file *e) {
  char path[4400];own_file now;
  if(snprintf(path,sizeof path,"%s\\%s",folder,e->name)>=(int)sizeof path||own_is_users(model,path))return;
  HANDLE file=own_open(path,&now,true);
  if(file==INVALID_HANDLE_VALUE)return;
  FILE_DISPOSITION_INFO gone={TRUE};
  if(own_same(&now,e))SetFileInformationByHandle(file,FileDispositionInfo,&gone,sizeof gone);
  CloseHandle(file);
}
/* A copy made in this action, which then failed: gone only when it is still as it was looked at right after it was made. */
static void own_drop(const char *model,const char *path,const own_file *made) {
  char folder[4400];const char *slash=strrchr(path,'\\');
  if(!slash||!*made->name||strcmp(slash+1,made->name)||
     snprintf(folder,sizeof folder,"%.*s",(int)(slash-path),path)>=(int)sizeof folder)return;
  own_delete(folder,model,made);
}
/* MODEL-saved-DIGITS-DIGITS.nst */
static bool own_saved_name(const char *model,const char *name) {
  size_t n=strlen(model);
  if(strncmp(name,model,n)||strncmp(name+n,"-saved-",7))return false;
  name+=n+7;
  for(int part=0;part<2;part++) {
    size_t digits=strspn(name,"0123456789");
    if(!digits||(!part&&name[digits]!='-'))return false;
    name+=digits+!part;
  }
  return !strcmp(name,".nst");
}
static bool own_hex(const char *text) { return strlen(text)==64&&strspn(text,"0123456789abcdef")==64; }
/* How many lines the list has; -1: it is there and cannot be read. Nothing is known when it is damaged. */
static int own_read(const char *file,const char *model,bool saves,own_file rows[OWN_FILES]) {
  FILE *f=fopen(file,"r");int count=0;char line[600];
  if(!f)return GetFileAttributesA(file)==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND?0:-1;
  while(fgets(line,sizeof line,f)) {
    own_file e={0};int end=0;
    if(count==OWN_FILES||
       (saves?sscanf(line,"%259s %llu %lld %64s %64s %d %n",e.name,&e.size,&e.time,e.hash,e.from,&e.same,&end)!=6
             :sscanf(line,"%259s %llu %lld %64s %n",e.name,&e.size,&e.time,e.hash,&end)!=4)||line[end]||!own_hex(e.hash)||
       (saves&&!own_hex(e.from)&&strcmp(e.from,"-"))||strpbrk(e.name,"\\/:")||
       !(saves?np_autosave_for_model(e.name,model):own_saved_name(model,e.name))){count=0;break;}
    rows[count++]=e;
  }
  bool bad=ferror(f);fclose(f);
  return bad?-1:count;
}
static bool own_write(const char *file,bool saves,const own_file *rows,int count) {
  static char text[OWN_FILES*600];size_t n=0;
  for(int i=0;i<count;i++) {
    n+=(size_t)snprintf(text+n,sizeof text-n,"%s %llu %lld %s",rows[i].name,rows[i].size,rows[i].time,rows[i].hash);
    n+=(size_t)(saves?snprintf(text+n,sizeof text-n," %s %d\n",rows[i].from,rows[i].same):snprintf(text+n,sizeof text-n,"\n"));
  }
  return np_write_file_atomic(file,text,n);
}
static int own_take(own_file *rows,int count,int i) { memmove(rows+i,rows+i+1,(size_t)(count-i-1)*sizeof *rows);return count-1; }
static int own_add(own_file *rows,int count,const own_file *e) {
  for(int i=count;i-->0;)if(!_stricmp(rows[i].name,e->name))count=own_take(rows,count,i);
  if(count==OWN_FILES)count=own_take(rows,count,0);   /* no longer known: it stays */
  rows[count]=*e;
  return count+1;
}
/* As it was written, by its size and time. */
static bool own_there(const char *folder,const own_file *e) {
  char path[4400];own_file is;bool same=false;
  if(snprintf(path,sizeof path,"%s\\%s",folder,e->name)>=(int)sizeof path)return false;
  HANDLE file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
  if(file==INVALID_HANDLE_VALUE)return false;
  same=own_time(file,&is)&&is.size==e->size&&is.time==e->time;
  CloseHandle(file);return same;
}
/* An automatic save was written. */
static void autosave_listed(const char *path) {
  static own_file rows[OWN_FILES],gone[OWN_FILES];
  own_file now={0};int count,drop=0,held=1;
  char folder[4096],file[4200];const char *slash=strrchr(path,'\\'),*model=app->kml->model;
  if(!slash||snprintf(folder,sizeof folder,"%.*s",(int)(slash-path),path)>=(int)sizeof folder||
     snprintf(file,sizeof file,"%s\\%s-autosave.list",folder,model)>=(int)sizeof file||!own_look(path,&now)||
     !np_autosave_for_model(now.name,model)||(count=own_read(file,model,true,rows))<0)return;
  strcpy(now.from,*autosave_from?autosave_from:"-");
  now.same=*autosave_from&&!autosave_touched;
  count=own_add(rows,count,&now);
  /* From the newest back, each time to the one whose content it went on from. */
  for(int child=count-1,i=child-1;i>=0;i--) {
    if(strcmp(rows[i].hash,rows[child].from))continue;
    int before=i-1;
    while(rows[i].same&&before>=0&&(strcmp(rows[before].hash,rows[i].from)||!own_there(folder,&rows[before])))before--;
    if(rows[i].same&&before>=0) {   /* nothing was done in it: the one before it holds the same */
      strcpy(rows[child].from,rows[i].from);
      if(child==count-1)strcpy(autosave_from,rows[i].from);
    } else {
      held+=own_there(folder,&rows[i]);
      if(held<=AUTOSAVE_FILES){child=i;continue;}
      strcpy(rows[child].from,rows[i].from);
    }
    gone[drop++]=rows[i];count=own_take(rows,count,i);child--;
  }
  if(!own_write(file,true,rows,count))return;   /* before anything is deleted */
  for(int i=0;i<drop;i++)own_delete(folder,model,&gone[i]);
}
/* The calculator in front was resumed from a copy of this automatic save. */
static void autosave_resumed(const char *state,const char *copy) {
  char directory[4096],folder[4096];const char *name=strrchr(state,'\\');own_file is;
  autosave_from[0]=0;autosave_touched=false;
  if(name&&settings_directory("LOCALAPPDATA",directory,sizeof directory)&&
     snprintf(folder,sizeof folder,"%s\\Autosave",directory)<(int)sizeof folder&&strlen(folder)==(size_t)(name-state)&&
     !_strnicmp(folder,state,(size_t)(name-state))&&np_autosave_for_model(name+1,app->kml->model)&&own_look(copy,&is))
    strcpy(autosave_from,is.hash);
}
/* The copies of what state files replaced. The file just opened may be one of them: it is not counted, and stays. */
static bool settings_same_file(HANDLE selected,const char *path);
static void replaced_prune(const char *model,HANDLE opened,const own_file *made) {
  static own_file rows[OWN_FILES],gone[OWN_FILES];
  own_file now={0};int count,drop=0,held=0;
  char directory[4096],folder[4200],file[4300],path[4400];
  if(!settings_directory("LOCALAPPDATA",directory,sizeof directory)||
     snprintf(folder,sizeof folder,"%s\\Autosave",directory)>=(int)sizeof folder||
     snprintf(file,sizeof file,"%s\\%s-saved.list",folder,model)>=(int)sizeof file||
     (count=own_read(file,model,false,rows))<0)return;
  if(own_saved_name(model,made->name))count=own_add(rows,count,made);
  for(int i=count;i-->0;) {
    snprintf(path,sizeof path,"%s\\%s",folder,rows[i].name);
    if(!own_look(path,&now)||!own_same(&now,&rows[i])) {
      if(!settings_same_file(opened,path))count=own_take(rows,count,i);   /* gone, or the user's now */
      continue;
    }
    if(settings_same_file(opened,path)||++held<=SAVED_FILES)continue;
    gone[drop++]=rows[i];count=own_take(rows,count,i);
  }
  if(!own_write(file,false,rows,count))return;
  for(int i=0;i<drop;i++)own_delete(folder,model,&gone[i]);
}
/* Every write of the session's autosave. When the earlier file cannot be renamed nothing is written, and when the save
   fails it gets its name back. Nothing is written either as long as nothing was done with the new calculator. */
static void autosave_own(void) {
  char path[4096];
  memset(&session_file,0,sizeof session_file);
  if(autosave_path(path,sizeof path))own_look(path,&session_file);
}
static bool autosave_write(const char *path,bool automatic) {
  paper_keep(app);  /* Shutdown can end here, before the paper timer or WM_DESTROY. */
  char kept[4200]="";bool noted=true;
  autosave_touched|=np_changed(app);
  /* Another window, or the user, can have saved into the session's file since it was written here. */
  own_file there={0};
  bool other=autosave_not_own||!own_look(path,&there)||strcmp(there.name,session_file.name)||!own_same(&there,&session_file);
  if(GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES&&np_blank(app))return true;
  if(other&&GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES) {
    if(!np_used(app))return true;
    autosave_newest(kept,sizeof kept,"kept");
    if(*kept&&files_equal(path,kept))*kept=0;
    else {
      char folder[4096];const char *slash=strrchr(path,'\\');SYSTEMTIME t;GetLocalTime(&t);
      if(!slash||snprintf(folder,sizeof folder,"%.*s",(int)(slash-path),path)>=(int)sizeof folder||
         snprintf(kept,sizeof kept,"%s\\%s-kept-%04u%02u%02u-%02u%02u%02u%03u.nst",folder,app->kml->model,
                  t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds)>=(int)sizeof kept)return false;
      noted=kept_noted(app->kml->model,folder);   /* before it, for a crash in between */
      if(!MoveFileA(path,kept)){if(!noted)kept_noted(app->kml->model,NULL);return false;}
    }
  }
  if(!(automatic?np_state_save_auto(app,path):np_state_save(app,path))) {
    if(*kept&&MoveFileA(kept,path)&&!noted)kept_noted(app->kml->model,NULL);
    return false;
  }
  autosave_not_own=false;front_file_is(path);
  memset(&session_file,0,sizeof session_file);own_look(path,&session_file);
  if(!companion)autosave_listed(path);
  return true;
}
/* At the start, once for each model: what was put aside. */
static void autosave_tell_kept(HWND w) {
  HKEY key;char models[600]="",folder[4096]="",text[5000];
  if(RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\LastState",0,KEY_QUERY_VALUE|KEY_SET_VALUE,&key)!=ERROR_SUCCESS)return;
  for(DWORD i=0;;i++) {
    char name[80],value[4096];DWORD length=sizeof name,size=sizeof value-1,type=0;
    LONG result=RegEnumValueA(key,i,name,&length,NULL,&type,(BYTE*)value,&size);
    if(result==ERROR_MORE_DATA)continue;
    if(result!=ERROR_SUCCESS)break;
    value[size]=0;
    if(strncmp(name,"kept.",5)||type!=REG_SZ||!*value)continue;
    RegSetValueExA(key,name,0,REG_SZ,(const BYTE*)"",1);
    for(char *c=name;*c;c++)*c=(char)toupper((unsigned char)*c);
    size_t n=strlen(models);
    snprintf(models+n,sizeof models-n,"%sHP-%s",n?", ":"",name+5);
    snprintf(folder,sizeof folder,"%s",value);
  }
  RegCloseKey(key);
  if(!*models)return;
  snprintf(text,sizeof text,"%s: what was saved before, or by something else, was not replaced. It is kept in:\n%s\n\n"
           "File > Open State opens it: the files with \"-kept-\" and the time in their names.",models,folder);
  MessageBoxA(w,text,"Saved Calculator Kept",MB_OK|MB_ICONINFORMATION);
}
static bool autosave_save(HWND w,bool cancellable) {
  if(!app)return true;
  char path[4096];bool ok=(!cancellable||app->pressed==NP_NO_KEY)&&autosave_path(path,sizeof path)&&autosave_write(path,true);
  if(ok) {
    autosave_error_shown=false;
    if(!companion)np_set_saved(app);   /* a companion's file is not offered again: the question at close stays */
    return true;
  }
  if(cancellable||!autosave_error_shown) {
    autosave_error_shown=true;
    MessageBoxA(w,cancellable?
      "Recovery state could not be saved. The operation was cancelled and your calculator remains open. Release any held key, finish any card transaction, and check the autosave folder/free space or change Settings before trying again.":
      "Automatic recovery save failed. The previous snapshot is preserved. Check %LOCALAPPDATA%\\NonpareilPlus\\Autosave and free space. Saves will retry every 60 seconds.",
      "Autosave",MB_OK|MB_ICONERROR);
    autosave_error_shown=true;
    /* Modal error UI may pump nested messages; never catch up its wall time. */
    last_tick=GetTickCount64();
  }
  return false;
}
static bool autosave_checkpoint(HWND w,bool cancellable) {
  return !(window_settings.flags&NP_WS_AUTOSAVE)||autosave_save(w,cancellable);
}
/* Protect the selected state from both path aliases and checkpoint replacement.
   A separate owned recovery file captures outgoing state when the selected file
   is this session's normal autosave. The read handle denies writes/deletion for
   the entire checkpoint + restore, so identity-check failure also fails safely. */
static bool settings_same_file(HANDLE selected,const char *path) {
  HANDLE other=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
  if(other==INVALID_HANDLE_VALUE)return false;
  BY_HANDLE_FILE_INFORMATION a,b;
  bool same=GetFileInformationByHandle(selected,&a)&&GetFileInformationByHandle(other,&b)&&
    a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow;
  CloseHandle(other);return same;
}
static bool state_newer(const char *path,const FILETIME *selected,FILETIME *best,char *out,size_t size);
/* The calculator a state file was saved on, with the face last chosen for it; NULL when it is none of the catalog. */
static const np_known_calculator *state_calculator(const char *path) {
  char name[64];
  if(!np_firmware_named_by_state(path,name,sizeof name))return NULL;
  for(;;) {   /* "15c", or a model's other firmware: "15c-192" */
    const np_known_calculator *item=np_known_find(&known_calculators,name);
    if(item&&!_stricmp(item->id,name)) {
      const np_known_calculator *variant=variant_entry(&known_calculators,item->id);
      return variant?variant:item;
    }
    char *dash=strrchr(name,'-');
    if(!dash)return NULL;
    *dash=0;
  }
}
static bool replaced_name(const char *model,char *copy,size_t size) {
  char directory[4096];SYSTEMTIME t;GetLocalTime(&t);
  if(!settings_directory("LOCALAPPDATA",directory,sizeof directory))return false;
  int n=snprintf(copy,size,"%s\\Autosave",directory);
  if(n<0||(size_t)n>=size||(!CreateDirectoryA(copy,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS))return false;
  n=snprintf(copy,size,"%s\\Autosave\\%s-saved-%04u%02u%02u-%02u%02u%02u%03u.nst",directory,model,
             t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
  return n>0&&(size_t)n<size;
}
/* What a calculator held before a state file opens it: a copy of this session's autosave of it, in the same folder,
   the newest five of each calculator. An earlier session's autosave has a name of its own and stays anyway. The name does not
   begin as an autosave's (np_autosave_for_model), so it is never resumed by itself. copy is empty when there is nothing
   to keep, or when the file being opened is that autosave. */
static bool replaced_keep(const char *model,HANDLE opening,char *copy,size_t size,own_file *made) {
  char directory[4096],own[2][4200],held[4200]="";FILETIME when={0};
  *copy=0;
  if(!autosave_identity[0]||!settings_directory("LOCALAPPDATA",directory,sizeof directory))return true;
  for(int i=0;i<2;i++) {
    int n=snprintf(own[i],sizeof own[i],"%s\\Autosave\\%s-%s%s.nst",directory,autosave_identity,model,i?".companion":"");
    if(n>0&&n<(int)sizeof own[i])state_newer(own[i],NULL,&when,held,sizeof held);
  }
  if(!*held||settings_same_file(opening,held))return true;
  if(app&&!strcmp(app->kml->model,model)) {   /* one state file after another: the same contents are kept once */
    char last[4200];
    autosave_newest(last,sizeof last,"saved");
    if(*last&&files_equal(held,last))return true;
  }
  if(replaced_name(model,copy,size)&&CopyFileA(held,copy,TRUE)){own_look(copy,made);return true;}
  *copy=0;return false;
}
/* The same of the calculator in front as it is now, for what is in no file yet. */
static bool front_keep(char *copy,size_t size,own_file *made) {
  if(app->pressed==NP_NO_KEY&&!app->card_busy&&replaced_name(app->kml->model,copy,size)) {
    if(GetFileAttributesA(copy)==INVALID_FILE_ATTRIBUTES&&np_state_save(app,copy)){own_look(copy,made);return true;}
  }
  *copy=0;return false;
}
/* Reject only empty files and obvious plain text. Leave markup, leading
   whitespace, encoded XML and compressed files to the normal state reader. */
static bool state_plain_text(HANDLE file) {
  unsigned char prefix[64];DWORD n;
  if(!ReadFile(file,prefix,sizeof prefix,&n,NULL))return false;
  bool text=false;
  for(DWORD i=0;i<n;i++) {
    if(isspace(prefix[i]))continue;
    if(prefix[i]=='<'||prefix[i]<32||prefix[i]>=127)return false;
    text=true;
  }
  return !n||text;
}
/* A state of another calculator opens that one. */
static bool settings_restore_state(HWND w,const char *selected_path) {
  HANDLE selected=CreateFileA(selected_path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
  if(selected==INVALID_HANDLE_VALUE){MessageBoxA(w,"Cannot read and protect the selected state. Restore was cancelled.","Restore state",MB_OK|MB_ICONERROR);return false;}
  if(state_plain_text(selected)) {
    CloseHandle(selected);
    MessageBoxA(w,"Cannot read a Nonpareil state from this file.","Restore state",MB_OK|MB_ICONERROR);
    return false;
  }
  clipboard_cancel(w,false);
  if(!tools_may_go(w)){CloseHandle(selected);return false;}
  bool checkpoint=true,aside=false;
  if(app&&(window_settings.flags&NP_WS_AUTOSAVE)) {
    char normal[4096];
    if(autosave_path(normal,sizeof normal)&&settings_same_file(selected,normal)) {
      char alternate[4096];HANDLE reserve=INVALID_HANDLE_VALUE;static unsigned serial;
      for(unsigned attempt=0;attempt<32;attempt++) {
        int n=snprintf(alternate,sizeof alternate,"%s-before-restore-%llu-%u.nst",normal,(unsigned long long)GetTickCount64(),++serial);
        if(n<0||n>=(int)sizeof alternate)break;
        reserve=CreateFileA(alternate,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
        if(reserve!=INVALID_HANDLE_VALUE||GetLastError()!=ERROR_FILE_EXISTS)break;
      }
      checkpoint=reserve!=INVALID_HANDLE_VALUE;
      if(checkpoint) {
        own_file empty={0};
        CloseHandle(reserve);own_look(alternate,&empty);
        checkpoint=app&&app->pressed==NP_NO_KEY&&!app->card_busy&&np_state_save(app,alternate);
        if(!checkpoint&&app)own_drop(app->kml->model,alternate,&empty); /* Only our newly reserved file. */
        aside=checkpoint;
      }
      if(!checkpoint)MessageBoxA(w,"Cannot save the outgoing calculator to a separate recovery snapshot. Restore was cancelled; the selected recovery file is unchanged.","Restore state",MB_OK|MB_ICONERROR);
    } else checkpoint=autosave_checkpoint(w,true);
  }
  if(!checkpoint||(!aside&&!changes_may_go(w,false))){CloseHandle(selected);return false;}
  bool ok=false;
  char replaced[4400]="";own_file made={0};
  const np_known_calculator *of=state_calculator(selected_path);
  /* A new calculator no one has used holds nothing, and an earlier one's autosave is put aside by the next save. */
  if(app&&np_used(app)&&!aside&&(!of||!strcmp(of->id,app->kml->model))&&
     !(np_changed(app)?front_keep(replaced,sizeof replaced,&made):replaced_keep(app->kml->model,selected,replaced,sizeof replaced,&made))) {
    CloseHandle(selected);
    MessageBoxA(w,"Cannot keep what this calculator holds now. Release any held key, and check the autosave folder and free space. Restore was cancelled.",
                "Restore state",MB_OK|MB_ICONERROR);
    return false;
  }
  if(app){np_release(app);ok=np_state_restore(app,selected_path);if(ok){autosave_from[0]=0;np_set_saved(app);front_file_is(selected_path);}}
  char own[4096];
  if(ok&&autosave_path(own,sizeof own)&&settings_same_file(selected,own)){autosave_not_own=false;autosave_own();}
  if(ok)replaced_prune(app->kml->model,selected,&made);
  else if(*replaced)own_drop(app->kml->model,replaced,&made);
  if(!ok) {
    char why[1024]="";
    if(app)snprintf(why,sizeof why,"%s",np_state_notice());
    const np_known_calculator *item=state_calculator(selected_path);
    if(item&&(!app||strcmp(item->id,app->kml->model))) {
      char model[64],copy[4400];
      memset(&made,0,sizeof made);
      snprintf(model,sizeof model,"%s",item->id);
      if(!replaced_keep(model,selected,copy,sizeof copy,&made)) {
        CloseHandle(selected);
        MessageBoxA(w,"Cannot keep the state this calculator held before. Check the autosave folder and free space. Restore was cancelled.",
                    "Restore state",MB_OK|MB_ICONERROR);
        return false;
      }
      ok=load_state(w,item->path,selected_path,NULL,true,NULL);
      if(ok)replaced_prune(model,selected,&made);
      else if(*copy)own_drop(model,copy,&made);
      CloseHandle(selected);
      return ok;
    }
    CloseHandle(selected);
    MessageBoxA(w,*why?why:"Cannot restore this state. Check the calculator model, file and module paths.",
                "Restore state",MB_OK|MB_ICONERROR);
  }
  else {
    CloseHandle(selected);
    paused=!sim_running(app->sim);
    CheckMenuItem(np_main_menu(w),PAUSE,MF_BYCOMMAND|(paused?MF_CHECKED:MF_UNCHECKED));
    follow_calculator(w,false);
    state_notice(w,"Restore state");
  }
  return ok;
}
/* A DM41 dump replaces the memory of the HP-41 in front, which is kept first. One that cannot be read changes nothing. */
static bool dump_import(HWND w,const char *path) {
  char kept[4400]="";own_file made={0};
  if(np_used(app)&&!front_keep(kept,sizeof kept,&made)) {
    MessageBoxA(w,"Cannot keep what this calculator holds now. Release any held key, and check the autosave folder and free space. Nothing was imported.",
                "DM41 import",MB_OK|MB_ICONERROR);
    return false;
  }
  if(!np_hp41_import_dump(app,path)) {
    if(*kept)own_drop(app->kml->model,kept,&made);
    MessageBoxA(w,"Cannot import dump. Select the matching HP-41 memory configuration and a valid DM41 file.","DM41 import",MB_ICONERROR);
    return false;
  }
  autosave_from[0]=0;
  if(*kept)replaced_prune(app->kml->model,INVALID_HANDLE_VALUE,&made);
  return true;
}
/* Choose Calculator resumes a model's latest saved state.
   Candidates: that model's recovery autosaves (any session) and the state
   file the user last saved or opened for that model (remembered per model
   under HKCU\Software\NonpareilPlus\LastState). The newest by
   modification time wins. */
static void state_remember(const char *model,const char *path) {
  char full[4096];HKEY key;
  if(!model||!np_known_id(model)||!GetFullPathNameA(path,sizeof full,full,NULL))return;
  if(RegCreateKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\LastState",0,NULL,0,KEY_SET_VALUE,NULL,&key,NULL)==ERROR_SUCCESS) {
    char selected[80];FILETIME when;
    snprintf(selected,sizeof selected,"%s.selected",model);
    RegDeleteValueA(key,selected);
    if(RegSetValueExA(key,model,0,REG_SZ,(const BYTE*)full,(DWORD)strlen(full)+1)==ERROR_SUCCESS) {
      GetSystemTimeAsFileTime(&when);
      RegSetValueExA(key,selected,0,REG_BINARY,(const BYTE*)&when,sizeof when);
    }
    RegCloseKey(key);
  }
}
static bool state_newer(const char *path,const FILETIME *selected,FILETIME *best,char *out,size_t size) {
  WIN32_FILE_ATTRIBUTE_DATA data;
  if(!GetFileAttributesExA(path,GetFileExInfoStandard,&data)||(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))return false;
  FILETIME when=data.ftLastWriteTime;
  if(selected&&CompareFileTime(selected,&when)>0)when=*selected;
  if(out[0]&&CompareFileTime(&when,best)<=0)return false;
  *best=when;snprintf(out,size,"%s",path);return true;
}
static bool latest_state(const char *model,char *out,size_t size,FILETIME *when,bool *autosaved) {
  out[0]=0;*autosaved=false;char directory[4096],pattern[4200],fresh[4096];
  FILETIME reset_at={0};
  bool reset=factory_state_path(model,fresh,sizeof fresh,false)&&
             state_newer(fresh,NULL,when,out,size);
  if(reset){reset_at=*when;*autosaved=true;}
  if(settings_directory("LOCALAPPDATA",directory,sizeof directory)&&
     snprintf(pattern,sizeof pattern,"%s\\Autosave\\*.nst",directory)<(int)sizeof pattern) {
    WIN32_FIND_DATAA found;HANDLE find=FindFirstFileA(pattern,&found);
    if(find!=INVALID_HANDLE_VALUE) {
      do {
        char path[4200];
        if(np_autosave_for_model(found.cFileName,model)&&
           snprintf(path,sizeof path,"%s\\Autosave\\%s",directory,found.cFileName)<(int)sizeof path&&
           state_newer(path,NULL,when,out,size))*autosaved=true;
      } while(FindNextFileA(find,&found));
      FindClose(find);
    }
  }
  HKEY key;char user[4096];DWORD type=0,length=sizeof user;
  if(RegOpenKeyExA(HKEY_CURRENT_USER,"Software\\NonpareilPlus\\LastState",0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS) {
    if(RegQueryValueExA(key,model,NULL,&type,(BYTE*)user,&length)==ERROR_SUCCESS&&type==REG_SZ&&length>1&&length<=sizeof user) {
      user[length-1]=0;
      FILETIME chosen={0};char selected[80];DWORD n=sizeof chosen,kind=0;
      snprintf(selected,sizeof selected,"%s.selected",model);
      bool chosen_after_reset=reset&&
        RegQueryValueExA(key,selected,0,&kind,(BYTE*)&chosen,&n)==ERROR_SUCCESS&&
        kind==REG_BINARY&&n==sizeof chosen&&CompareFileTime(&chosen,&reset_at)>0;
      if((!reset||chosen_after_reset)&&state_newer(user,reset?&chosen:NULL,when,out,size))
        *autosaved=false;
    }
    RegCloseKey(key);
  }
  return out[0]!=0;
}
/* Settings > Reopen Last Calculator On Start. %LOCALAPPDATA%\NonpareilPlus\last-closed.txt names the calculator that was
   closed last in any window: its model, its skin and the file it was last saved in or opened from (none: an empty line),
   a line each. It is written also with the setting off, so that turning it on in one window counts for the others. */
static bool last_closed_path(char *path,size_t size) {
  char directory[4096];
  if(!settings_directory("LOCALAPPDATA",directory,sizeof directory))return false;
  int n=snprintf(path,size,"%s\\last-closed.txt",directory);
  return n>0&&(size_t)n<size;
}
static void last_closed_note(void) {
  static char skin[4096],text[3*4096];char path[4096];
  if(!app||!app->kml->model||!np_known_id(app->kml->model)||!last_closed_path(path,sizeof path))return;
  DWORD got=GetFullPathNameA(current_skin,sizeof skin,skin,NULL);
  if(!got||got>=sizeof skin)return;
  int n=snprintf(text,sizeof text,"%s\n%s\n%s\n",app->kml->model,skin,front_file);
  if(n>0&&n<(int)sizeof text)np_write_file_atomic(path,text,(size_t)n);
}
static bool last_closed_read(char model[64],char skin[4096],char state[4096]) {
  char path[4096];
  FILE *f=last_closed_path(path,sizeof path)?fopen(path,"rb"):NULL;
  if(!f)return false;
  bool ok=true;
  const struct {char *text;int size;} line[]={{model,64},{skin,4096},{state,4096}};
  for(int i=0;i<3&&ok;i++) {
    char *end=fgets(line[i].text,line[i].size,f)?strchr(line[i].text,'\n'):NULL;
    if(end)*end=0;else ok=false;
  }
  fclose(f);
  return ok&&np_known_id(model)&&*skin;
}
/* A calculator that is still open in another window is not opened twice. A file that is missing or cannot be read is
   named and left alone; the window then stays empty, as without the setting. */
static void last_closed_open(HWND w) {
  static char skin[4096],state[4096];char model[64],claim[96];
  if(!last_closed_read(model,skin,state))return;
  snprintf(claim,sizeof claim,"keeper:%s",model);
  np_claim *mine=np_claim_name(claim);
  if(!mine)return;
  HCURSOR was=SetCursor(LoadCursor(NULL,IDC_WAIT));known_refresh();SetCursor(was);
  if(GetFileAttributesA(skin)==INVALID_FILE_ATTRIBUTES) {   /* the program is in another folder now */
    const np_known_calculator *item=variant_entry(&known_calculators,model);
    if(!item)item=np_known_find(&known_calculators,model);
    if(item&&!strcmp(item->id,model))snprintf(skin,sizeof skin,"%s",item->path);
  }
  const char *file=*state?state:skin,*extension=strrchr(file,'.');
  HANDLE there=CreateFileA(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
  if(there==INVALID_HANDLE_VALUE) {
    char message[4300];
    snprintf(message,sizeof message,"The last calculator cannot be reopened. Its file is missing or cannot be read:\n%s",file);
    MessageBoxA(w,message,"Reopen Last Calculator",MB_OK|MB_ICONWARNING);
  } else {
    CloseHandle(there);
    if(!*state)load(w,skin);
    else if(extension&&!_stricmp(extension,".lod"))load_lod(w,state);
    else load_state(w,skin,state,state,false,NULL);
  }
  np_claim_release(mine);
}
static void autosave_timer(HWND w,ULONGLONG now) {
  if(!autosave_last){autosave_last=now;return;}
  if(!(window_settings.flags&NP_WS_AUTOSAVE)||now-autosave_last<60000)return;
  if(!np_win32_periodic_autosave_ready(app,clipboard_busy(),now))return;
  autosave_last=now;autosave_save(w,false);
}
/* With the title bar hidden the client area covers the whole
   window, so no sliver of title bar or sizing border shows at the top, and
   the window's outline follows an adaptive face's faceplate: the rounded
   corners (and any letterbox bars) are cut away rather than painted black.
   Windows 11's own rounding and border line are switched off to match. */
static int frame_thickness(void){return GetSystemMetrics(SM_CXSIZEFRAME)+GetSystemMetrics(SM_CXPADDEDBORDER);}
static void dwm_frame_look(HWND w,bool bare) {
  static HRESULT (WINAPI *set)(HWND,DWORD,LPCVOID,DWORD);static bool tried;
  if(!tried){tried=true;HMODULE dll=LoadLibraryA("dwmapi.dll");if(dll)set=(HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD))(void*)GetProcAddress(dll,"DwmSetWindowAttribute");}
  if(!set)return;
  DWORD corners=bare?1:0,border=bare?0xFFFFFFFEu:0xFFFFFFFFu; /* DONOTROUND, COLOR_NONE; DEFAULT */
  set(w,33,&corners,sizeof corners);set(w,34,&border,sizeof border);
}
static RECT resize_grip;

static bool borderless_resize(HWND w) {
  return app && !(window_settings.flags & (NP_WS_TITLE | NP_WS_MENU)) &&
         !IsZoomed(w) && !IsIconic(w);
}

/* Put the grip entirely inside the shaped region. Try the lower-right
   corner first, then inset it diagonally past rounded or clipped corners. */
static void update_resize_grip(HWND w, HRGN region, int dx, int dy) {
  SetRectEmpty(&resize_grip);
  if (!borderless_resize(w)) return;
  RECT client;
  GetClientRect(w, &client);
  const int size = 14, margin = 7;
  for (int inset = margin; inset + size <= client.right && inset + size <= client.bottom; inset++) {
    RECT grip = {client.right - inset - size, client.bottom - inset - size,
                 client.right - inset, client.bottom - inset};
    bool visible = true;
    for (int y = grip.top; region && y < grip.bottom; y++) {
      if (!PtInRegion(region, grip.left + dx, y + dy) ||
          !PtInRegion(region, grip.right - 1 + dx, y + dy)) {
        visible = false;
        break;
      }
    }
    if (visible) {
      resize_grip = grip;
      return;
    }
  }
}

static int resize_edge(HWND w, POINT point) {
  if (PtInRect(&resize_grip, point)) return WMSZ_BOTTOMRIGHT;
  RECT client;
  GetClientRect(w, &client);
  const int border = 6;
  bool left=point.x<border, right=point.x>=client.right-border;
  bool top=point.y<border, bottom=point.y>=client.bottom-border;
  if (top) return left?WMSZ_TOPLEFT:right?WMSZ_TOPRIGHT:WMSZ_TOP;
  if (bottom) return left?WMSZ_BOTTOMLEFT:right?WMSZ_BOTTOMRIGHT:WMSZ_BOTTOM;
  return left?WMSZ_LEFT:right?WMSZ_RIGHT:0;
}

static struct {
  int edge;
  POINT origin;
  RECT outer;
} borderless_drag;

static bool resize_drag_begin(HWND w, POINT point) {
  if (!borderless_resize(w)) return false;
  int edge=resize_edge(w,point);
  if (!edge) return false;
  ClientToScreen(w,&point);
  borderless_drag.origin=point;
  GetWindowRect(w,&borderless_drag.outer);
  SetCapture(w);
  if (GetCapture()!=w) return false;
  borderless_drag.edge=edge;
  return true;
}

static void resize_drag_move(HWND w, POINT point) {
  ClientToScreen(w,&point);
  long dx=point.x-borderless_drag.origin.x, dy=point.y-borderless_drag.origin.y;
  RECT r=borderless_drag.outer;
  int edge=borderless_drag.edge;
  bool left=edge==WMSZ_LEFT||edge==WMSZ_TOPLEFT||edge==WMSZ_BOTTOMLEFT;
  bool top=edge==WMSZ_TOP||edge==WMSZ_TOPLEFT||edge==WMSZ_TOPRIGHT;
  if (edge!=WMSZ_TOP&&edge!=WMSZ_BOTTOM) {
    long width=r.right-r.left+(left?-dx:dx);
    long min=GetSystemMetrics(SM_CXMINTRACK);
    if (width<min) width=min;
    if (left) r.left=r.right-width; else r.right=r.left+width;
  }
  if (edge!=WMSZ_LEFT&&edge!=WMSZ_RIGHT) {
    long height=r.bottom-r.top+(top?-dy:dy);
    long min=GetSystemMetrics(SM_CYMINTRACK);
    if (height<min) height=min;
    if (top) r.top=r.bottom-height; else r.bottom=r.top+height;
  }
  SendMessage(w,WM_SIZING,(WPARAM)edge,(LPARAM)&r);
  if (r.right-r.left>8192||r.bottom-r.top>8192) return;
  RECT old;
  GetWindowRect(w,&old);
  if (!EqualRect(&old,&r))
    SetWindowPos(w,NULL,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
}

static void resize_drag_end(HWND w, bool cancel) {
  borderless_drag.edge=0;
  if (cancel) {
    RECT r=borderless_drag.outer;
    SetWindowPos(w,NULL,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
  } else remember_scale(w);
  if (GetCapture()==w) ReleaseCapture();
}

static void paint_resize_grip(HDC dc) {
  if (IsRectEmpty(&resize_grip)) return;
  int x = resize_grip.right - 2, y = resize_grip.bottom - 2;
  HGDIOBJ old = SelectObject(dc, GetStockObject(DC_PEN));
  for (int i = 4; i <= 12; i += 4) {
    SetDCPenColor(dc, RGB(32,32,32));
    MoveToEx(dc, x - i, y, NULL);
    LineTo(dc, x, y - i);
    SetDCPenColor(dc, RGB(224,224,224));
    MoveToEx(dc, x - i - 1, y - 1, NULL);
    LineTo(dc, x - 1, y - i - 1);
  }
  SelectObject(dc, old);
}

static void shape_window(HWND w) {
  bool bare=!(window_settings.flags&NP_WS_TITLE);
  dwm_frame_look(w,bare);
  update_resize_grip(w,NULL,0,0);
  uint32_t outside;
  if(!bare||IsZoomed(w)||IsIconic(w)||!app||!np_is_adaptive(app)||!app->base||!np_face_background(app,&outside)){SetWindowRgn(w,NULL,TRUE);return;}
  int width=app->width,height=app->height;
  if(width<1||height<1){SetWindowRgn(w,NULL,TRUE);return;}
  RECT outer;GetWindowRect(w,&outer);POINT origin={0,0};ClientToScreen(w,&origin);
  int dx=origin.x-outer.left,dy=origin.y-outer.top;
  /* Keep the row's side margins and any recesses open to the top. Once
     a column enters the silhouette, matching interior pixels are opaque. */
  bool *entered=calloc((size_t)width,sizeof *entered);
  size_t cap=(size_t)height+1;
  RGNDATA *data=malloc(sizeof(RGNDATAHEADER)+cap*sizeof(RECT));
  if(!entered||!data){free(entered);free(data);SetWindowRgn(w,NULL,TRUE);return;}
  RECT *rects=(RECT*)data->Buffer;
  DWORD count=0;
  long long covered=0;
  bool previous_single=false;
  for(int y=0;y<height;y++) {
    const uint32_t *row=app->base+(size_t)y*width;
    int a=0,b=width-1;
    while(a<width&&((row[a]^outside)&0xffffffu)==0)a++;
    while(b>=a&&((row[b]^outside)&0xffffffu)==0)b--;
    if(a>b){previous_single=false;continue;}
    entered[a]=entered[b]=true;
    for(int x=a+1;x<b;x++)
      if(!entered[x]&&((row[x]^outside)&0xffffffu)!=0)entered[x]=true;
    DWORD row_start=count;
    int x=a;
    while(x<=b) {
      int start=x;
      while(x<=b&&entered[x])x++;
      covered+=x-start;
      if(previous_single&&start==a&&x==b+1&&rects[count-1].left==dx+start&&
         rects[count-1].right==dx+x) {
        rects[count-1].bottom++;
        break;
      }
      if(count+1>=cap) {
        cap*=2;
        RGNDATA *larger=realloc(data,sizeof(RGNDATAHEADER)+cap*sizeof(RECT));
        if(!larger){free(entered);free(data);SetWindowRgn(w,NULL,TRUE);return;}
        data=larger;
        rects=(RECT*)data->Buffer;
      }
      rects[count++]=(RECT){dx+start,dy+y,dx+x,dy+y+1};
      while(x<=b&&!entered[x])x++;
    }
    previous_single=count-row_start<=1;
  }
  free(entered);
  /* The card strip below the face stays inside the window. */
  RECT client;GetClientRect(w,&client);
  if(client.bottom>height&&count){rects[count].left=dx;rects[count].right=dx+client.right;rects[count].top=dy+height;rects[count].bottom=dy+client.bottom;count++;}
  /* A face whose own colour is the outside colour leaves nothing to cut. */
  if(!count||covered*2<(long long)width*height){free(data);SetWindowRgn(w,NULL,TRUE);return;}
  data->rdh.dwSize=sizeof(RGNDATAHEADER);data->rdh.iType=RDH_RECTANGLES;data->rdh.nCount=count;
  data->rdh.nRgnSize=count*sizeof(RECT);data->rdh.rcBound=(RECT){0,0,dx+client.right,dy+client.bottom};
  HRGN region=ExtCreateRegion(NULL,(DWORD)(sizeof(RGNDATAHEADER)+count*sizeof(RECT)),data);free(data);
  if(!region){SetWindowRgn(w,NULL,TRUE);return;}
  update_resize_grip(w,region,dx,dy);
  if(!SetWindowRgn(w,region,TRUE)) {
    DeleteObject(region);
    update_resize_grip(w,NULL,0,0);
  }
}
static void settings_apply_window(HWND w) {
  RECT before;GetClientRect(w,&before);
  LONG_PTR style=GetWindowLongPtr(w,GWL_STYLE);
  if(window_settings.flags&NP_WS_TITLE)style|=WS_CAPTION;else style&=~(LONG_PTR)WS_CAPTION;
  SetWindowLongPtr(w,GWL_STYLE,style);
  SetMenu(w,(window_settings.flags&NP_WS_MENU)?main_menu:NULL);
  SetWindowPos(w,(window_settings.flags&NP_WS_TOP)?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_FRAMECHANGED|SWP_NOACTIVATE);
  DrawMenuBar(w);
  if(app&&!IsIconic(w)&&!IsZoomed(w)) {
    RECT client,outer;GetClientRect(w,&client);GetWindowRect(w,&outer);
    if(!EqualRect(&before,&client))
      SetWindowPos(w,NULL,0,0,outer.right-outer.left+before.right-client.right,
                   outer.bottom-outer.top+before.bottom-client.bottom,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
  }
  shape_window(w);InvalidateRect(w,NULL,FALSE);
  autosave_last=GetTickCount64();
}
static void settings_parent(char *path) {
  char *last=NULL;for(char *p=path;*p;p++)if(*p=='/'||*p=='\\')last=p;
  if(last)*last=0;else *path=0;
}
/* Reading the catalog parses every faceplate's KML and ROM and every pac
   manifest, about a second on Windows, and it ran on each right-click and each opening of Choose
   Calculator. It is read again only when something changed under the folder holding the
   faceplates and the pacs (a change notification over its whole tree: a folder added, removed or
   renamed, a file written), or when that folder is another. Without a notification it is read each
   time, as before. */
static HANDLE known_watch=INVALID_HANDLE_VALUE;
static char known_watched[4096];
static bool known_read;
static HMENU known_listed;   /* the menu the catalog was last listed in */
static bool known_changed(const char *root) {
  if(!known_read||strcmp(root,known_watched)) {
    if(known_watch!=INVALID_HANDLE_VALUE)FindCloseChangeNotification(known_watch);
    snprintf(known_watched,sizeof known_watched,"%s",root);
    known_watch=root[0]?FindFirstChangeNotificationA(root,TRUE,FILE_NOTIFY_CHANGE_FILE_NAME|
        FILE_NOTIFY_CHANGE_DIR_NAME|FILE_NOTIFY_CHANGE_SIZE|FILE_NOTIFY_CHANGE_LAST_WRITE):INVALID_HANDLE_VALUE;
    return true;
  }
  if(known_watch==INVALID_HANDLE_VALUE)return true;
  if(WaitForSingleObject(known_watch,0)!=WAIT_OBJECT_0)return false;
  /* Re-armed before the read: a change during it is seen next time. */
  if(!FindNextChangeNotification(known_watch)){FindCloseChangeNotification(known_watch);known_watch=INVALID_HANDLE_VALUE;}
  return true;
}
/* The faceplates and the pacs beside them, into *out. The roots are passed in: this also runs on the
   catalog thread, which must touch none of the window's state. */
static void known_scan_all(const char *root,const char *pacroot,np_known_calculators *out) {
  np_known_scan(root,out);
  if (root[0]) {
    char packs[4096];
    if (snprintf(packs,sizeof packs,"%s/faceplate-pacs",pacroot)<(int)sizeof packs)
      np_known_pacs(packs,out);
    /* Explorer's Extract All creates an additional archive-named directory. */
    DIR *dir=opendir(pacroot);
    if (dir) {
      struct dirent *entry;
      while ((entry=readdir(dir))) {
        if (entry->d_name[0]=='.') continue;
        if (snprintf(packs,sizeof packs,"%s/%s/faceplate-pacs",pacroot,entry->d_name)<(int)sizeof packs)
          np_known_pacs(packs,out);
      }
      closedir(dir);
    }
  }
}
static void known_pac_root(void) {
  pac_search_root[0]=0;
  if (calculators_root[0]) {
    strcpy(pac_search_root,calculators_root);
    settings_parent(pac_search_root);
  }
}
static void known_read_catalog(void) {
  known_pac_root();
  known_scan_all(calculators_root,pac_search_root,&known_calculators);
}
/* Startup (the hourglass of a start was this read, a second or two on a tree with every face): the
   catalog is read on a thread of its own while the window shows and takes input, and its end is
   posted to the window (KNOWN_READY), which then lists it. Whatever needs the catalog first
   (a command, a file to open) waits for the thread in known_join. A menu does not, except
   Choose Calculator itself (known_menu_open). */
#define KNOWN_READY (WM_APP+43)
static HANDLE known_thread;
static HWND known_notify;
static np_known_calculators known_loading;
static char known_loading_root[4096],known_loading_pacs[4096];
static DWORD WINAPI known_worker(LPVOID unused) {
  (void)unused;
  known_scan_all(known_loading_root,known_loading_pacs,&known_loading);
  PostMessage(known_notify,KNOWN_READY,0,0);
  return 0;
}
static void known_join(void) {
  if(!known_thread)return;
  WaitForSingleObject(known_thread,INFINITE);
  CloseHandle(known_thread);known_thread=NULL;
  known_calculators=known_loading;
}
static void known_find_root(void) {
  char executable[4096];DWORD n=GetModuleFileNameA(NULL,executable,sizeof executable);
  calculators_root[0]=0;
  if(n && n<sizeof executable)settings_parent(executable);
  else executable[0]=0;
  const char *roots[]={"faceplates","calculators"};
  for(unsigned location=0;location<2&&!calculators_root[0];location++){
    for(unsigned i=0;i<2;i++){
      char candidate[4096];
      if(location==0 && (!executable[0] ||
         snprintf(candidate,sizeof candidate,"%s/%s",executable,roots[i])>=(int)sizeof candidate))continue;
      if(location==1){
        DWORD count=GetFullPathNameA(roots[i],sizeof candidate,candidate,NULL);
        if(!count||count>=sizeof candidate)continue;
      }
      DWORD attr=GetFileAttributesA(candidate);
      if(attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY)){
        strcpy(calculators_root,candidate);break;
      }
    }
  }
}
/* Begin reading the catalog on its own thread, for the window w, unless it was read already. */
static void known_start(HWND w) {
  known_find_root();
  char watched[4096];
  snprintf(watched,sizeof watched,"%s",calculators_root);
  if(watched[0])settings_parent(watched);
  if(!known_changed(watched))return;
  known_read=true;
  known_pac_root();
  snprintf(known_loading_root,sizeof known_loading_root,"%s",calculators_root);
  snprintf(known_loading_pacs,sizeof known_loading_pacs,"%s",pac_search_root);
  known_notify=w;
  xmlInitParser();   /* before a second thread parses */
  known_thread=CreateThread(NULL,0,known_worker,NULL,0,NULL);
  if(!known_thread)known_read_catalog();   /* no thread: read it here, as before */
}
static void known_refresh(void) {
  known_join();
  known_find_root();
  bool changed;
  {
    char watched[4096];
    snprintf(watched,sizeof watched,"%s",calculators_root);
    if(watched[0])settings_parent(watched);
    changed=known_changed(watched);
    if(!changed&&known_listed==known_menu)return;   /* catalog and menu current */
    known_read=true;
  }
  /* At startup the catalog is read before the menu exists; the menu is then listed
     from that read, not read again (twice doubled the time to the first window). */
  if(changed)known_read_catalog();
  if(!known_menu)return;
  known_listed=known_menu;
  while(GetMenuItemCount(known_menu)>0)DeleteMenu(known_menu,0,MF_BYPOSITION);
  for(unsigned i=0;i<known_calculators.count;i++) {
    char title[320],label[640];size_t used=0;const np_known_calculator *item=&known_calculators.item[i];
    /* One entry per model (143): its default face, found as np_known_find
       finds it. The variants stay reachable by name (Open..., 35-v1). */
    if(np_known_find(&known_calculators,item->id)!=item)continue;
    np_known_menu_label(item,title,sizeof title);
    /* Escape menu mnemonics in source titles. */
    for(const char *p=title;*p&&used<sizeof label-2;p++){label[used++]=*p;if(*p=='&')label[used++]='&';}
    label[used]=0;
    wchar_t wide[640];
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,label,-1,wide,640))AppendMenuW(known_menu,MF_STRING,KNOWN_BASE+i,wide);
    else AppendMenuA(known_menu,MF_STRING,KNOWN_BASE+i,label);
  }
  if(!known_calculators.count)AppendMenuA(known_menu,MF_STRING|MF_GRAYED,0,"No prepared calculators found");
  if(known_calculators.overflow)AppendMenuA(known_menu,MF_STRING|MF_GRAYED,0,"Catalog exceeds 256 calculators; use Open...");
}
/* Choose Calculator opens. No file is read unless something changed under the calculators' folder since the
   catalog was listed. A window on the screen would not grow with its menu, so the submenu waits for the catalog
   before it is shown, for two seconds at most: from a very cold disk it says so, and lists it the next time. */
static void known_menu_open(void) {
  if(known_thread&&WaitForSingleObject(known_thread,2000)==WAIT_TIMEOUT) {
    if(!GetMenuItemCount(known_menu))AppendMenuA(known_menu,MF_STRING|MF_GRAYED,0,"Looking for calculators...");
    return;
  }
  if(known_read&&known_listed==known_menu&&known_watch!=INVALID_HANDLE_VALUE&&
     WaitForSingleObject(known_watch,0)==WAIT_TIMEOUT)return;
  known_refresh();
}
static bool paired_orientation(char *path,size_t size) {
  char root[4096];snprintf(root,sizeof root,"%s",current_skin);
  settings_parent(root);settings_parent(root);
  kml_orientation_t orientation=app->kml->orientation;
  if(!orientation)orientation=app->width>=app->height?KML_ORIENTATION_HORIZONTAL:KML_ORIENTATION_VERTICAL;
  return (root[0]&&np_known_pair(root,app->kml->model,orientation,path,size))||
     np_known_pair(calculators_root,app->kml->model,orientation,path,size);
}
static void rotate_orientation(HWND w) {
  if(!app)return;
  /* An adaptive skin whose KML names a landscape and a portrait face rotates in place: the window takes the other face's shape
     at the current scale (no larger than the screen), and np_set_render_size
     picks that face by shape. The calculator, held keys and the skin stay. */
  if(np_is_adaptive(app)&&app->face_alt) {
    /* As on Android: with the orientation locked, Rotate
       turns the calculator all the same and the lock follows it, so the locked
       face is the one np_set_render_size shows. */
    char lock=np_orientation_lock(app),other=np_shown_orientation(app)=='L'?'P':'L';
    if(IsZoomed(w)&&!IsIconic(w)) {
      /* A maximized window stays maximized: the other face is fitted in it. Unless the user locked an
         orientation (then the lock follows), the other face is held by a lock that is not saved and
         ends when the window is no longer maximized. */
      np_set_orientation_lock(app,other);
      RECT client;GetClientRect(w,&client);
      int room=client.bottom-np_cl_strip_height();
      if(client.right<=0||room<=0||!np_set_render_size_fitted(app,client.right,room)||np_shown_orientation(app)!=other) {
        np_set_orientation_lock(app,lock);
        resize_adaptive_client(w);
        MessageBoxA(w,"The other orientation of this face cannot be laid out at this size. The current state is unchanged.","Rotate Orientation",MB_OK|MB_ICONINFORMATION);
        return;
      }
      if(lock)orientation_lock_save(app->kml->model,other);
      else maximized_turn=true;
      orientation_remember();
      shape_window(w);InvalidateRect(w,NULL,FALSE);
      return;
    }
    if(IsIconic(w))ShowWindow(w,SW_RESTORE);
    double scale=current_scale(w);
    int width=np_face_design_width(app->face_alt),height=np_face_design_height(app->face_alt);
    if(lock)np_set_orientation_lock(app,other);
    if(!np_set_render_size(app,(int)(width*scale+.5),(int)(height*scale+.5))||
       np_face_design_width(app->face)!=width) {
      if(lock)np_set_orientation_lock(app,lock);
      resize_adaptive_client(w);   /* back to the window's own size and face */
      MessageBoxA(w,"The other orientation of this face cannot be laid out at this size. The current state is unchanged.","Rotate Orientation",MB_OK|MB_ICONINFORMATION);
      return;
    }
    if(lock)orientation_lock_save(app->kml->model,other);
    double most=largest_scale(w);
    fit_scale(w,scale<most?scale:most);
    orientation_remember();
    return;
  }
  char path[4096];
  if(paired_orientation(path,sizeof path))select_skin(w,path);
  else MessageBoxA(w,"No valid paired orientation skin is available for this calculator. The current state is unchanged.","Rotate Orientation",MB_OK|MB_ICONINFORMATION);
}
static bool settings_skin_point(HWND w,int cx,int cy,int *x,int *y) {
  if(!app)return false;RECT c;content_rect(w,&c);
  if(c.right<=c.left||c.bottom<=c.top||cx<c.left||cx>=c.right||cy<c.top||cy>=c.bottom)return false;
  *x=(int)((int64_t)(cx-c.left)*app->width/(c.right-c.left));
  *y=(int)((int64_t)(cy-c.top)*app->height/(c.bottom-c.top));return true;
}
static bool settings_drag_point(HWND w,int cx,int cy) {
  int x,y;return app&&app->pressed==NP_NO_KEY&&settings_skin_point(w,cx,cy,&x,&y)&&np_skin_drag(app->kml,x,y);
}
static void settings_context_menu(HWND w,LPARAM lp) {
  POINT p={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
  bool keyboard=p.x==-1&&p.y==-1;
  if(keyboard){p.x=12;p.y=12;ClientToScreen(w,&p);}
  else {POINT client=p;ScreenToClient(w,&client);int x,y;
    if(settings_skin_point(w,client.x,client.y,&x,&y)&&np_skin_control(app->kml,x,y))return;
  }
  /* Choose Calculator reads the catalog when it opens (WM_INITMENUPOPUP). */
  printer_mode_menu(w);
  HMENU popup=CreatePopupMenu();if(!popup)return;
  for(int i=0;i<GetMenuItemCount(np_main_menu(w));i++) {
    char label[96];GetMenuStringA(np_main_menu(w),i,label,sizeof label,MF_BYPOSITION);
    AppendMenuA(popup,MF_POPUP,(UINT_PTR)GetSubMenu(np_main_menu(w),i),label);
  }
  UINT command=TrackPopupMenu(popup,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,w,NULL);
  /* These submenus belong to the persistent main menu, not this temporary root. */
  while(GetMenuItemCount(popup)>0)RemoveMenu(popup,0,MF_BYPOSITION);
  DestroyMenu(popup);if(command)SendMessage(w,WM_COMMAND,command,0);
}
/* WM_COPYDATA: 'NPOP' opens a document path (Single Instance); 'NPMQ' asks
   whether this window shows calculator model <id> (Single Instance per
   Calculator) and, when it does, restores it so the launcher can bring it
   forward. */
#define NP_COPYDATA_OPEN 0x4e504f50u
#define NP_COPYDATA_MODEL_QUERY 0x4e504d51u
static LRESULT settings_receive_document(HWND w,const COPYDATASTRUCT *data) {
  if(!data||data->cbData<2||data->cbData>4096||!data->lpData)return FALSE;
  const char *path=data->lpData;size_t n=data->cbData;
  if(path[n-1]||memchr(path,0,n-1))return FALSE;
  if(data->dwData==NP_COPYDATA_MODEL_QUERY) {
    if(!app||!app->kml||!app->kml->model||_stricmp(app->kml->model,path))return FALSE;
    if(IsIconic(w))ShowWindow(w,SW_RESTORE);
    return TRUE;
  }
  if(!IsWindowEnabled(w)||data->dwData!=NP_COPYDATA_OPEN||GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES)return FALSE;
  const char *extension=strrchr(path,'.');
  if(extension&&!_stricmp(extension,".nst"))return state_open(w,path);
  if(!extension||(_stricmp(extension,".kml")&&_stricmp(extension,".lod")))return FALSE;
  np_app *before=app;load_document(w,path);return app!=before;
}
/* Another window of this same executable that shows model, or NULL. */
static HWND settings_model_window(const char *model) {
  char self[4096];if(!model||!*model||!GetModuleFileNameA(NULL,self,sizeof self))return NULL;
  for(HWND h=FindWindowExA(NULL,NULL,"NonpareilNative",NULL);h;h=FindWindowExA(NULL,h,"NonpareilNative",NULL)) {
    DWORD pid=0;GetWindowThreadProcessId(h,&pid);if(pid==GetCurrentProcessId())continue;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);bool same=false;
    if(process){char image[4096];DWORD size=sizeof image;same=QueryFullProcessImageNameA(process,0,image,&size)&&!_stricmp(image,self);CloseHandle(process);}
    if(!same)continue;
    COPYDATASTRUCT query={NP_COPYDATA_MODEL_QUERY,(DWORD)strlen(model)+1,(void *)model};DWORD_PTR result=0;
    if(SendMessageTimeoutA(h,WM_COPYDATA,0,(LPARAM)&query,SMTO_ABORTIFHUNG|SMTO_BLOCK,3000,&result)&&result)return h;
  }
  return NULL;
}
/* Instance policy at startup (np_instance_decide, win32_cli.h). document is
   the resolved absolute .kml/.lod to open ("" for none); model the
   calculator it shows ("" when unknown, e.g. a .lod). Returns false when
   this process should exit because another window took the request. */
static bool settings_single_instance(const char *document,const char *model) {
  instance_mutex=CreateMutexA(NULL,FALSE,"Local\\NonpareilNative.SingleInstance.v1");
  DWORD error=GetLastError();
  bool single=(window_settings.flags&NP_WS_SINGLE)!=0,per_model=(window_settings.flags&NP_WS_SINGLE_MODEL)!=0;
  if(!instance_mutex){if(single){MessageBoxA(NULL,"Cannot enforce Single Instance. Startup cancelled.","Settings",MB_OK|MB_ICONERROR);return false;}return true;}
  HWND model_window=!single&&per_model?settings_model_window(model):NULL;
  np_instance_action action=np_instance_decide(single,per_model,error==ERROR_ALREADY_EXISTS,model&&*model,model_window!=NULL);
  if(action==NP_INSTANCE_START)return true;
  if(action==NP_INSTANCE_ACTIVATE) {
    ShowWindow(model_window,IsIconic(model_window)?SW_RESTORE:SW_SHOW);SetForegroundWindow(model_window);return false;
  }
  HWND existing=FindWindowA("NonpareilNative",NULL);bool owned=false;
  if(existing) {
    DWORD pid=0;GetWindowThreadProcessId(existing,&pid);HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    char image[4096],self[4096];DWORD size=sizeof image;
    if(process){owned=QueryFullProcessImageNameA(process,0,image,&size)&&GetModuleFileNameA(NULL,self,sizeof self)&&!_stricmp(image,self);CloseHandle(process);}
  }
  if(!owned){MessageBoxA(NULL,"Another instance is starting or belongs to a different executable. No document was opened. Activate it manually or try again.","Single Instance",MB_OK|MB_ICONINFORMATION);return false;}
  ShowWindow(existing,IsIconic(existing)?SW_RESTORE:SW_SHOW);SetForegroundWindow(existing);
  bool ok=true;
  if(document&&*document) {
    COPYDATASTRUCT data={NP_COPYDATA_OPEN,(DWORD)strlen(document)+1,(void *)document};DWORD_PTR result=0;
    ok=SendMessageTimeoutA(existing,WM_COPYDATA,0,(LPARAM)&data,SMTO_ABORTIFHUNG|SMTO_BLOCK,5000,&result)&&result;
  }
  if(!ok)MessageBoxA(NULL,"The existing instance did not acknowledge the requested document. It may be busy, or the arguments/path may be unsupported. Check that window and use File > Open; do not assume the document opened.","Single Instance",MB_OK|MB_ICONWARNING);
  return false;
}
static HWND settings_control(HWND w,const char *kind,const char *text,DWORD style,int x,int y,int width,int height,int id) {
  return CreateWindowExA(!strcmp(kind,"EDIT")?WS_EX_CLIENTEDGE:0,kind,text,WS_CHILD|WS_VISIBLE|style,x,y,width,height,w,(HMENU)(INT_PTR)id,GetModuleHandle(NULL),NULL);
}
static LRESULT CALLBACK settings_proc(HWND w,UINT message,WPARAM wp,LPARAM lp) {
  switch(message) {
  case WM_CREATE: {
    const bool beep = np_beep_supported(app);
    const int extra = beep ? 54 : 27;   /* the rows below Auto Save On Exit */
    settings_control(w,"BUTTON","General",BS_GROUPBOX,10,6,570,227+extra,0);
    for(int i=0;i<NP_WS_GENERAL_OPTIONS;i++) {settings_control(w,"BUTTON",np_ws_options[i].label,BS_AUTOCHECKBOX|WS_TABSTOP,24,28+i*27,np_ws_options[i].bit==NP_WS_EXIT_SAVE?270:540,24,10+i);CheckDlgButton(w,10+i,(window_settings.flags&np_ws_options[i].bit)?BST_CHECKED:BST_UNCHECKED);}
    /* Beside Auto Save On Exit: the dialog has no height to spare. */
    settings_control(w,"BUTTON","Clock from the computer",BS_AUTOCHECKBOX|WS_TABSTOP,300,163,264,24,45);
    CheckDlgButton(w,45,np_hp41_host_clock()?BST_CHECKED:BST_UNCHECKED);
    if (beep) {
      settings_control(w,"BUTTON","Allow Beep",BS_AUTOCHECKBOX|WS_TABSTOP,24,217,540,24,44);
      CheckDlgButton(w,44,(window_settings.flags&NP_WS_BEEP_DISABLED)?BST_UNCHECKED:BST_CHECKED);
    }
    settings_control(w,"STATIC","Choose Calculator,\r\nRecent Calculators:",0,24,191+extra,150,38,0);   /* ends above the lower line of General */
    HWND known=settings_control(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,180,193+extra,384,120,42);
    SendMessageA(known,CB_ADDSTRING,0,(LPARAM)"Ask whether to resume the model's latest saved state");
    SendMessageA(known,CB_ADDSTRING,0,(LPARAM)"Always resume the model's latest saved state");
    SendMessageA(known,CB_ADDSTRING,0,(LPARAM)"Always start a new calculator");
    SendMessage(known,CB_SETCURSEL,(window_settings.flags&NP_WS_KNOWN_RESUME)?1:(window_settings.flags&NP_WS_KNOWN_FRESH)?2:0,0);
    settings_control(w,"STATIC","Auto saves go to %LOCALAPPDATA%\\NonpareilPlus\\Autosave.\r\nOpen one with File > Open State; your files are untouched.",0,18,241+extra,560,56,0);
    settings_control(w,"BUTTON","Style",BS_GROUPBOX,10,301+extra,570,196,0);
    for(int i=NP_WS_GENERAL_OPTIONS;i<NP_WS_OPTION_COUNT;i++){settings_control(w,"BUTTON",np_ws_options[i].label,BS_AUTOCHECKBOX|WS_TABSTOP,24,323+extra+(i-NP_WS_GENERAL_OPTIONS)*26,200,24,10+i);CheckDlgButton(w,10+i,(window_settings.flags&np_ws_options[i].bit)?BST_CHECKED:BST_UNCHECKED);}
    settings_control(w,"STATIC","With title hidden, drag the non-key display area.\r\nRight-click off keys/switches for the main menu.",0,240,327+extra,320,50,0);
    settings_control(w,"STATIC","Smooth scaling:",0,24,395+extra,130,24,0);
    HWND scaling=settings_control(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,160,391+extra,240,120,40);
    for(int i=NP_WS_LANCZOS;i<=NP_WS_NEAREST;i++)SendMessageA(scaling,CB_ADDSTRING,0,(LPARAM)np_ws_scaling_labels[i]);
    SendMessage(scaling,CB_SETCURSEL,window_settings.scaling,0);
    /* The paper style is offered only while the HP
       printer font applies to the open calculator (np_paper_font_applies),
       i.e. to a printer the font can draw: the built-in ones (the 19C, 91,
       92, 95C, 97 and HP-10) and, now, the HP-41's
       thermal 82143A. On the built-in printers the font is the default;
       on the 82143A it is an option, Dot matrix by
       default, stored as the HP-41's own choice. A model without such a
       printer (the 82240A/B has no on-screen tape) leaves the row out and
       Keyboard moves up; OK then carries the stored choices over. The
       choices are one for every model, so without a calculator open the row
       stays. */
    int row=425+extra;
    /* Blue print color (View > Blue Print Color before): a printing calculator's paper in navy; one setting for
       every model, shown while a printer is open (or no calculator is). It sits beside the paper row, or alone. */
    bool blue_print=!app||(np_capabilities(app)&NP_CAP_PRINTER);
    if(!app||np_paper_font_applies(app)) {
      if(blue_print) {
        settings_control(w,"BUTTON","Blue print color",BS_AUTOCHECKBOX|WS_TABSTOP,420,row,150,24,46);
        CheckDlgButton(w,46,(window_settings.flags&NP_WS_BLUE_PRINT)?BST_CHECKED:BST_UNCHECKED);
      }
      settings_control(w,"STATIC","Printer paper:",0,24,row+4,130,24,0);
      HWND paper=settings_control(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,160,row,240,120,41);
      SendMessageA(paper,CB_ADDSTRING,0,(LPARAM)"Dot matrix (ROM patterns)");
      SendMessageA(paper,CB_ADDSTRING,0,(LPARAM)"HP printer font (smooth)");
      bool optional=app&&np_paper_font_optional(app);
      SendMessage(paper,CB_SETCURSEL,(optional?np_ws_paper_font_41:np_ws_paper_font)(window_settings.flags)?1:0,0);
      row+=34;
    }
    else if(blue_print) {
      settings_control(w,"BUTTON","Blue print color",BS_AUTOCHECKBOX|WS_TABSTOP,24,row,376,24,46);
      CheckDlgButton(w,46,(window_settings.flags&NP_WS_BLUE_PRINT)?BST_CHECKED:BST_UNCHECKED);
      row+=34;
    }
    settings_control(w,"STATIC","Keyboard:",0,24,row+4,130,24,0);
    HWND keys=settings_control(w,"COMBOBOX","",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,160,row,240,120,43);
    SendMessageA(keys,CB_ADDSTRING,0,(LPARAM)"Semantic");
    SendMessageA(keys,CB_ADDSTRING,0,(LPARAM)"Alphabetic");
    SendMessage(keys,CB_SETCURSEL,(window_settings.flags&NP_WS_ALPHA_KEYS)?1:0,0);
    settings_control(w,"BUTTON","Disassembler",BS_GROUPBOX,10,505+extra,570,146,0);
    arch_t arch=app?(arch_t)calcdef_get_arch(sim_get_calcdef(app->sim)):ARCH_MAX;
    for(int i=0;i<4;i++) {
      HWND radio=settings_control(w,"BUTTON",np_dialect_description((np_dialect_t)i),BS_AUTORADIOBUTTON|WS_TABSTOP|(i==0?WS_GROUP:0),24,527+extra+i*26,540,24,30+i);
      EnableWindow(radio,arch==ARCH_MAX||np_dialect_supported(arch,(np_dialect_t)i));
      CheckDlgButton(w,30+i,window_settings.dialect==(unsigned)i?BST_CHECKED:BST_UNCHECKED);
    }
    settings_control(w,"STATIC","Unavailable dialects use Nonpareil for this architecture.",0,18,657+extra,560,24,0);
    settings_control(w,"BUTTON","OK",BS_DEFPUSHBUTTON|WS_TABSTOP|WS_GROUP,370,693+extra,96,28,IDOK);
    settings_control(w,"BUTTON","Cancel",BS_PUSHBUTTON|WS_TABSTOP,476,693+extra,96,28,IDCANCEL);return 0;
  }
  case WM_COMMAND:
    if(LOWORD(wp)==IDOK) {
      /* Bits owned by other dialogs (card art) survive this dialog's OK. */
      np_window_settings next=window_settings;next.flags=window_settings.flags&NP_WS_BLUE_PRINT;
      /* The row is absent without a printer; the stored choice then stays. */
      if(GetDlgItem(w,46)) {
        if(IsDlgButtonChecked(w,46)==BST_CHECKED)next.flags|=NP_WS_BLUE_PRINT;else next.flags&=~NP_WS_BLUE_PRINT;
      }
      if (GetDlgItem(w,44) ? IsDlgButtonChecked(w,44)!=BST_CHECKED
                          : (window_settings.flags&NP_WS_BEEP_DISABLED)!=0)
        next.flags|=NP_WS_BEEP_DISABLED;
      for(int i=0;i<NP_WS_OPTION_COUNT;i++)if(IsDlgButtonChecked(w,10+i)==BST_CHECKED)next.flags|=np_ws_options[i].bit;
      for(unsigned i=0;i<4;i++)if(IsDlgButtonChecked(w,30+i)==BST_CHECKED)next.dialect=i;
      next.scaling=(uint32_t)SendDlgItemMessage(w,40,CB_GETCURSEL,0,0);
      /* The font is the default; only Dot matrix is a stored choice. A model without the row keeps its stored choice.
         The HP-41's 82143A writes its own choice, the font only when picked. */
      if(GetDlgItem(w,41)) {
        /* The row edits the open printer's own choice and carries the other over. */
        bool font=SendDlgItemMessage(w,41,CB_GETCURSEL,0,0)==1;
        if(app&&np_paper_font_optional(app)) {
          if(font)next.flags|=NP_WS_PAPER_FONT_41;
          next.flags|=window_settings.flags&NP_WS_PAPER_DOTS;
        } else {
          if(!font)next.flags|=NP_WS_PAPER_DOTS;
          next.flags|=window_settings.flags&NP_WS_PAPER_FONT_41;
        }
      } else next.flags|=window_settings.flags&(NP_WS_PAPER_DOTS|NP_WS_PAPER_FONT_41);
      if(SendDlgItemMessage(w,43,CB_GETCURSEL,0,0)==1)next.flags|=NP_WS_ALPHA_KEYS;
      LRESULT known_policy=SendDlgItemMessage(w,42,CB_GETCURSEL,0,0);
      if(known_policy==1)next.flags|=NP_WS_KNOWN_RESUME;else if(known_policy==2)next.flags|=NP_WS_KNOWN_FRESH;
      char path[4096];if(!settings_file(path,sizeof path)||!np_ws_write(path,&next)) {
        MessageBoxA(w,"Settings could not be written. Your active settings and the previous saved file are unchanged.","Settings",MB_OK|MB_ICONERROR);return 0;
      }
      bool beep_changed=((next.flags^window_settings.flags)&NP_WS_BEEP_DISABLED)!=0;
      next.checksum=np_ws_checksum(&next);window_settings=next;
      bool clock=IsDlgButtonChecked(w,45)==BST_CHECKED;
      if(clock!=np_hp41_host_clock()){host_clock_set(clock);host_clock_save(clock);}
      if (beep_changed) {
        bool allow=!(next.flags&NP_WS_BEEP_DISABLED);
        np_audio_allow_beep(allow);
        if (!allow) np_audio_flush();
      }
      np_dialect_set((np_dialect_t)next.dialect);
      if(app)np_release(app);
      np_set_keymap_scheme((next.flags&NP_WS_ALPHA_KEYS)?NP_KEYMAP_ALPHABETIC:NP_KEYMAP_SEMANTIC);
      if(app){np_keymap_labels_refresh(app);InvalidateRect(GetWindow(w,GW_OWNER),NULL,FALSE);}  /* the names follow the map */
      settings_apply_window(GetWindow(w,GW_OWNER));debug_refresh();
      /* The Printer Paper window redraws in the style just chosen, without waiting for a new line. */
      if(IsWindow(paper_window))InvalidateRect(paper_window,NULL,FALSE);
      SendMessage(w,WM_CLOSE,0,0);return 0;
    }
    if(LOWORD(wp)==IDCANCEL){SendMessage(w,WM_CLOSE,0,0);return 0;}break;
  case WM_CLOSE: {
    HWND owner=GetWindow(w,GW_OWNER);EnableWindow(owner,TRUE);DestroyWindow(w);settings_window=NULL;SetActiveWindow(owner);return 0;
  }
  }
  return DefWindowProcA(w,message,wp,lp);
}
static void settings_show(HWND w) {
  if(IsWindow(settings_window)){SetForegroundWindow(settings_window);return;}
  settings_window=CreateWindowExA(WS_EX_DLGMODALFRAME,"NonpareilSettings","Settings",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU,100,100,606,800+(np_beep_supported(app)?27:0),w,NULL,GetModuleHandle(NULL),NULL);
  tool_scale(settings_window);
  if(settings_window){EnableWindow(w,FALSE);ShowWindow(settings_window,SW_SHOW);SetFocus(GetDlgItem(settings_window,10));}
}
