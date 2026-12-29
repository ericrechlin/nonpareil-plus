/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Opt-in regressions. Run from the repository root with prepared calculators.
   Each invocation uses a private window station (including its clipboard)
   and fresh APPDATA, LOCALAPPDATA and TEMP under build/. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *scenario;
static wchar_t command_line[256];
static BOOL fixture_ctrl_down;
static int cancellation_seen;
static int restore_warning;
static int result = 2;
static BOOL audit_dispatch(MSG *msg, HWND filter, UINT first, UINT last);

static void require(int condition, const char *description) {
  if (!condition) {
    fprintf(stderr, "SETUP FAILED: %s (Win32 error %lu)\n", description, GetLastError());
    exit(2);
  }
}

/* A file of the source tree, "pacs/..." or the like: beside the working directory when it is the source
   directory (ctest), else in the nearest folder above the executable that has it (a copy of the build
   run from elsewhere, as under Wine). */
static void source_file(char *path, size_t size, const char *relative) {
  snprintf(path, size, "%s", relative);
  if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
  char folder[MAX_PATH];
  DWORD n = GetModuleFileNameA(NULL, folder, sizeof folder);
  require(n > 0 && n < sizeof folder, "the executable's folder");
  for (;;) {
    char *slash = strrchr(folder, '\\');
    if (!slash) break;
    *slash = 0;
    snprintf(path, size, "%s\\%s", folder, relative);
    if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) return;
  }
  snprintf(path, size, "%s", relative);
  require(0, relative);
}

/* The Stack and Registers Yes/No questions. The case
   chooses the answer and reads the question back. */
static int stack_answer = IDNO, stack_questions;
static const char *open_during_question;   /* the calculator opened in the main window while a question is up */
static void open_behind_question(void);
static char discard_prompt[1024];
static int discard_answer = IDOK, discard_questions;
/* A question shown as the system's own message box; while it is up, a second start of the program hands the main
   window another calculator (live_open), as Single Instance does. */
static const char *live_open;
static int live_answer = IDYES;
static int live_box(HWND w, const char *text, const char *title, UINT flags);
static void live_switch(void);
static char stack_question[1024];
static int audit_dialog_w(HWND w, const wchar_t *text, const wchar_t *title, UINT flags) {
  (void)w;
  char t[1024], ti[128];
  WideCharToMultiByte(CP_UTF8, 0, text, -1, t, sizeof t, NULL, NULL);
  WideCharToMultiByte(CP_UTF8, 0, title, -1, ti, sizeof ti, NULL, NULL);
  if (live_open && (flags & MB_TYPEMASK) != MB_OK) return live_box(w, t, ti, flags);
  if ((flags & MB_YESNO) && !strcmp(ti, "Stack and Registers")) {
    snprintf(stack_question, sizeof stack_question, "%s", t);
    stack_questions++;
    return stack_answer;
  }
  printf("Dialog %s: %s\n", ti, t);
  if (open_during_question && (flags & MB_ICONQUESTION) == MB_ICONQUESTION) open_behind_question();
  if ((!strcmp(ti, "Program Memory") && strstr(t, "discards the unapplied edits here. Continue?")) ||
      !strcmp(ti, "Discard edits?")) {
    snprintf(discard_prompt, sizeof discard_prompt, "%s", t);
    discard_questions++;
    if (strstr(t, "This discards") == t) require((flags & MB_DEFMASK) == MB_DEFBUTTON2, "Cancel is the default");
    return discard_answer;
  }
  return IDOK;
}
static int paper_text_notices;
/* "From file..." with a .ROM image. The case names the file the
   open dialog returns and answers the layout question. */
static char rom_question[1200], rom_refusal[600], rom_open_path[MAX_PATH];
static char state_open_path[MAX_PATH];
static bool card_default;
static bool hp75_defaults;
static const char *load_default, *dos_default;
static int rom_questions, rom_answer = IDCANCEL, rom_opens;
static BOOL WINAPI choose_open(OPENFILENAMEA *dialog) {
  if (hp75_defaults) { load_default = dialog->lpstrDefExt; return FALSE; }
  if (!strcmp(scenario,"blank-card"))
    card_default = dialog->lpstrDefExt && !strcmp(dialog->lpstrDefExt,"prog") && !(dialog->Flags & OFN_FILEMUSTEXIST);
  if (live_open) live_switch();
  if (*state_open_path) { strcpy(dialog->lpstrFile, state_open_path); return TRUE; }   /* File > Open State */
  if (!*rom_open_path) { fprintf(stderr, "Unexpected open dialog\n"); exit(2); }
  require(strlen(rom_open_path) < dialog->nMaxFile && dialog->lpstrFilter &&
          !strcmp(dialog->lpstrFilter + strlen(dialog->lpstrFilter) + 1, "*.mod;*.rom"),
          "the open dialog's first filter is .MOD and .ROM files");
  strcpy(dialog->lpstrFile, rom_open_path);
  rom_opens++;
  return TRUE;
}
#define GetOpenFileNameA choose_open
static int close_save_errors;
static int rotate_dialogs;
/* Load Program's messages (the result, and Replace?, answered No) */
static char load_result[1024];
static int load_replace_questions;
static int hpil_conflicts;
static int doslink_warnings;
static int paper_messages;
static int paper_message_shown(HWND w, const char *text, const char *title, UINT flags);
static int state_messages;
static int recent_questions, recent_warnings, recent_answer;
static int kept_messages;
static char kept_message[5000];
static void closing_timer(HWND w);
static int closing_note_seen;
static int startup_notices;
static char reset_text[512];
/* What happens while a message is up. */
static void (*message_open)(void);
static int blank_questions, blank_answer = IDCANCEL;
static int replace_questions, replace_answer = IDCANCEL;
static bool session_modules;
static int session_answer = IDCANCEL;
static int firmware_questions, firmware_answer = IDOK;
static int audit_dialog(HWND w, const char *text, const char *title, UINT flags) {
  if (!strcmp(title,"New HP-41 session")) {
    printf("%s\n",text);
    session_modules = strstr(text,"modules") != NULL;
    require((flags & MB_TYPEMASK) == (session_modules ? MB_YESNOCANCEL : MB_OKCANCEL), "session choices");
    return session_answer;
  }
  if (!strcmp(scenario,"firmware-draft-80") && !strcmp(title,"Firmware") && (flags & MB_TYPEMASK)==MB_OKCANCEL)
    return IDOK;
  if (!strcmp(scenario,"menu-firmware") && !strcmp(title,"Firmware") && (flags & MB_TYPEMASK)==MB_OKCANCEL)
    return IDOK;
  if (!strncmp(scenario,"firmware-click",14) && !strcmp(title,"Firmware")) {
    require((flags & MB_TYPEMASK)==MB_OKCANCEL && strstr(text,"clears the calculator's memory"), text);
    firmware_questions++;
    return firmware_answer;
  }
  if (message_open) message_open();
  if (!strcmp(title,"Factory Reset")) {
    snprintf(reset_text,sizeof reset_text,"%s",text);
    printf("Factory Reset: %s\n",text);
    return IDCANCEL;
  }
  if (!strcmp(scenario, "read-card-41") && !strcmp(title, "Read Card") && (flags & MB_TYPEMASK) == MB_OKCANCEL) {
    require((flags & MB_DEFMASK) == MB_DEFBUTTON2, "Cancel is the default for replacement");
    require(strstr(text, "no END") && strstr(text, "replace") && strstr(text, "GTO . ."), text);
    printf("Read Card: %s\n", text);
    replace_questions++;
    return replace_answer;
  }
  if (!strcmp(scenario, "blank-card") && !strcmp(title, "Insert Card") && strstr(text, "Cannot find"))
    return IDOK;
  if (!strcmp(scenario, "blank-card") && !strcmp(title, "Blank card")) {
    require((flags & MB_TYPEMASK) == MB_OKCANCEL && (flags & MB_DEFMASK) == MB_DEFBUTTON2, "Cancel by default");
    require(strstr(text, "RUN") && strstr(text, "erase") && strstr(text, "W/PRGM") && strstr(text, "record"), text);
    printf("Blank card: %s\n", text);
    blank_questions++;
    return blank_answer;
  }
  if ((!strcmp(scenario, "startup-error") || !strcmp(scenario, "startup-off")) && !strcmp(title, "Command line")) {
    printf("%s: %s\n", title, text);
    startup_notices++;
    return IDOK;
  }
  if (!strcmp(scenario, "running-change-41") && !strcmp(title, "Auto Save On Exit")) {
    closing_timer(w);
    return IDOK;
  }
  if (!strcmp(scenario, "doslink-75c") && !strcmp(title, "DOSLINK")) {
    printf("  %s\n", text);
    doslink_warnings++;
    return IDOK;
  }
  if (!strcmp(title, "HP-75 HP-IL Devices") && strstr(text, "DOSLINK")) {
    hpil_conflicts++;
    return IDOK;
  }
  if (!strcmp(title, "Printer Paper")) {
    printf("%s: %s\n", title, text);
    paper_messages++;
    return getenv("NP_REVIEW_SCREENSHOTS") ? paper_message_shown(w, text, title, flags) : IDOK;
  }
  if (!strcmp(title, "Load Program")) {
    if (flags & MB_YESNO) { load_replace_questions++; return live_open ? live_box(w, text, title, flags) : IDNO; }
    snprintf(load_result, sizeof load_result, "%s", text);
    printf("Load Program: %s\n", text);
    return IDOK;
  }
  if (live_open && (flags & MB_TYPEMASK) != MB_OK) return live_box(w, text, title, flags);
  if (!strncmp(scenario, "calculator-question", 19)) {   /* what the old code said or asked after the switch */
    printf("%s: %s\n", title, text);
    return IDYES;
  }
  if (!strncmp(scenario, "orientation-lock", 16) && !strcmp(title, "Rotate Orientation")) {
    printf("Rotate Orientation dialog: %s\n", text);
    rotate_dialogs++;
    return IDOK;
  }
  if ((!strncmp(scenario, "state-", 6) || !strcmp(scenario, "change-question-25")) &&
      (!strcmp(title, "Restore state") || !strcmp(title, "DM41 import"))) {
    printf("%s: %s\n", title, text);
    state_messages++;
    return IDOK;
  }
  if (!strcmp(scenario, "reopen-last") && (!strcmp(title, "Reopen Last Calculator") || !strcmp(title, "Restore state"))) {
    printf("  %s: %s\n", title, text);
    state_messages++;
    return IDOK;
  }
  if (!strcmp(title, "Saved Calculator Kept")) {
    printf("%s: %s\n", title, text);
    snprintf(kept_message, sizeof kept_message, "%s", text);
    kept_messages++;
    return IDOK;
  }
  if ((!strcmp(scenario, "recent-resume") || !strcmp(scenario, "fresh-start")) && !strcmp(title, "Choose Calculator")) {
    printf("  %s\n", text);
    if ((flags & MB_TYPEMASK) == MB_YESNOCANCEL) { recent_questions++; return recent_answer; }
    recent_warnings++;
    return IDOK;
  }
  if (!strcmp(scenario, "close-question-25") && !strcmp(title, "Save state") && strstr(text, "Cannot save state.")) {
    close_save_errors++;
    return IDOK;
  }
  if (!strcmp(title, "Autosave") && strstr(text, "operation was cancelled")) {
    cancellation_seen++;
    return IDOK;
  }
  if (!strncmp(scenario,"paper-text",10) && !strcmp(title,"Printer")) {
    printf("Printer notice: %s\n",text);
    paper_text_notices++;
    return IDOK;
  }
  if (!strcmp(scenario,"paste-repeat") && !strcmp(title,"Paste as entry into X")) {
    printf("Repeat dialog: %s\n",text);
    return IDOK;
  }
  if (!strcmp(scenario,"module-rom") && !strcmp(title,"Load ROM Image") && (flags & MB_YESNOCANCEL)) {
    snprintf(rom_question,sizeof rom_question,"%s",text);
    rom_questions++;
    return rom_answer;
  }
  if (!strcmp(scenario,"module-rom") && !strcmp(title,"HP-41 Modules") && strstr(text,"Nothing changed.")) {
    snprintf(rom_refusal,sizeof rom_refusal,"%s",text);
    return IDOK;
  }
  if (!strcmp(scenario,"module-rom") && !strcmp(title,"HP-41 Modules")) {   /* a module error: shown in the failure */
    fprintf(stderr, "Unexpected %s dialog: %s\n", title, text);
    exit(2);
  }
  if (!strcmp(scenario,"module-resume") && !strcmp(title,"Choose Calculator") &&
      strstr(text,"could not be restored")) {
    restore_warning++;
    return IDOK;
  }
  fprintf(stderr, "Unexpected %s dialog: %s\n", title, text);
  exit(2);
}

/* Pick a disposable sibling file in the card export dialog. */
static char export_path[MAX_PATH];
static bool export_cancelled;   /* Cancel in that dialog */
static int export_dialogs;
static BOOL WINAPI choose_export(OPENFILENAMEA *dialog) {
  export_dialogs++;
  if (export_cancelled) return FALSE;
  if (hp75_defaults) { dos_default = dialog->lpstrDefExt; return FALSE; }
  require(*export_path && strlen(export_path) < dialog->nMaxFile, "test export destination");
  strcpy(dialog->lpstrFile,export_path);
  return TRUE;
}
#define GetSaveFileNameA choose_export

/* The same for the Program Memory export, which also picks a file type. */
static WCHAR export_wide[MAX_PATH], export_filter[640], export_suggestion[MAX_PATH];
static DWORD export_type;
static BOOL WINAPI choose_typed_export(OPENFILENAMEW *dialog) {
  require(*export_wide && wcslen(export_wide) < dialog->nMaxFile, "test export destination");
  lstrcpynW(export_suggestion, dialog->lpstrFile, MAX_PATH);
  wcscpy(dialog->lpstrFile, export_wide);
  /* Keep the labels and patterns, separated by "|". */
  size_t used = 0;
  for (const WCHAR *p = dialog->lpstrFilter; *p && used + wcslen(p) + 2 < 640; p += wcslen(p) + 1)
    used += (size_t)swprintf(export_filter + used, 640 - used, L"%ls|", p);
  dialog->nFilterIndex = export_type;
  return TRUE;
}
#define GetSaveFileNameW choose_typed_export

/* Keep real user preferences out of every case. For the folder-name
   case, supply the REG_SZ that View > Variant saves for model 35. For the
   Back Label window, stand in for its one registry key
   with a small table, so its remembered size and position can be checked
   without a registry; every other key is absent, and cannot be written. */
#define NP_REVIEW_BACK_KEY "Software\\NonpareilPlus\\BackLabelWindow"
#define NP_REVIEW_BACK_HKEY ((HKEY)(UINT_PTR)2)
static char review_back_values[8][2][96];
static unsigned review_back_value_count;
/* Stack and Registers' Edit Mode, the one value of
   Software\NonpareilPlus itself that is kept (absent until written). */
#define NP_REVIEW_ROOT_HKEY ((HKEY)(UINT_PTR)3)
static DWORD review_stack_edit_mode;
static int review_stack_edit_mode_saved;
static DWORD review_keep;
static int review_keep_saved;
/* View > Compact Mode's per-model values. */
#define NP_REVIEW_COMPACT_KEY "Software\\NonpareilPlus\\CompactMode"
#define NP_REVIEW_COMPACT_HKEY ((HKEY)(UINT_PTR)4)
static char review_compact_models[8][16];
/* Help > Show Keyboard Mappings' per-model values. */
#define NP_REVIEW_KEYMAP_KEY "Software\\NonpareilPlus\\KeyboardMappings"
#define NP_REVIEW_KEYMAP_HKEY ((HKEY)(UINT_PTR)5)
static char review_keymap_models[8][16];
/* The per-model table of a DWORD 1 key (Compact Mode's, Show Keyboard Mappings'), or NULL. */
static char (*review_models(HKEY key))[16] {
  return key == NP_REVIEW_COMPACT_HKEY ? review_compact_models : key == NP_REVIEW_KEYMAP_HKEY ? review_keymap_models : NULL;
}
/* The orientation each model was last shown in (Rotate Orientation), REG_SZ "L" or "P"
   per model. */
#define NP_REVIEW_SHOWN_KEY "Software\\NonpareilPlus\\ShownOrientation"
#define NP_REVIEW_SHOWN_HKEY ((HKEY)(UINT_PTR)6)
static char review_shown[8][2][16];
static char review_shown_orientation(const char *model) {
  for (unsigned i = 0; i < 8; i++) if (!strcmp(review_shown[i][0],model)) return review_shown[i][1][0];
  return 0;
}
/* The recently used third-party modules, a REG_SZ of
   Software\NonpareilPlus (absent until written). */
static char review_recent_modules[1024];
static int review_recent_modules_saved;
/* ... and the HP-41 Modules Browser's splitter, a REG_DWORD there. */
static DWORD review_browser_split;
static int review_browser_split_saved;
/* LastState's "kept.MODEL" values, in the case that puts files aside. */
#define NP_REVIEW_KEPT_KEY "Software\\NonpareilPlus\\LastState"
#define NP_REVIEW_KEPT_HKEY ((HKEY)(UINT_PTR)7)
static struct { char name[80], value[4096]; } review_kept[4];
static int review_kept_find(const char *name) {
  for (int i = 0; name && *name && i < 4; i++) if (!strcmp(review_kept[i].name,name)) return i;
  return -1;
}
static LSTATUS fixture_enum(HKEY key,DWORD index,char *name,DWORD *length,DWORD *type,BYTE *out,DWORD *size) {
  for (int i = 0; key == NP_REVIEW_KEPT_HKEY && i < 4; i++) if (*review_kept[i].name && !index--) {
    DWORD n = (DWORD)strlen(review_kept[i].value) + 1;
    if (strlen(review_kept[i].name) >= *length || n > *size) return ERROR_MORE_DATA;
    strcpy(name,review_kept[i].name);
    *length = (DWORD)strlen(name);
    memcpy(out,review_kept[i].value,n); *type = REG_SZ; *size = n;
    return ERROR_SUCCESS;
  }
  return ERROR_NO_MORE_ITEMS;
}
static LSTATUS fixture_key(const char *name,HKEY *out) {
  if (!strcmp(scenario,"fresh-start") && !strcmp(name,NP_REVIEW_KEPT_KEY)) { *out = NP_REVIEW_KEPT_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_BACK_KEY)) { *out = NP_REVIEW_BACK_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_COMPACT_KEY)) { *out = NP_REVIEW_COMPACT_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_KEYMAP_KEY)) { *out = NP_REVIEW_KEYMAP_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_SHOWN_KEY)) { *out = NP_REVIEW_SHOWN_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,"Software\\NonpareilPlus")) { *out = NP_REVIEW_ROOT_HKEY; return ERROR_SUCCESS; }
  if (strcmp(scenario,"named-variant") || strcmp(name,"Software\\NonpareilPlus\\ModelVariant"))
    return ERROR_FILE_NOT_FOUND;
  *out = (HKEY)(UINT_PTR)1;
  return ERROR_SUCCESS;
}

static LSTATUS fixture_value(HKEY key,const char *name,DWORD *type,BYTE *out,DWORD *size) {
  const char saved[] = "35-v1";
  if (key == NP_REVIEW_KEPT_HKEY) return review_kept_find(name) < 0 || out ? ERROR_FILE_NOT_FOUND : ERROR_SUCCESS;   /* only asked whether it is there */
  if (review_models(key)) {
    char (*models)[16] = review_models(key);
    for (unsigned i = 0; i < 8; i++) if (!strcmp(models[i],name)) {
      DWORD one = 1;
      if (*size < sizeof one) return ERROR_MORE_DATA;
      memcpy(out,&one,sizeof one); *type = REG_DWORD; *size = sizeof one;
      return ERROR_SUCCESS;
    }
    return ERROR_FILE_NOT_FOUND;
  }
  if (key == NP_REVIEW_SHOWN_HKEY) {
    for (unsigned i = 0; i < 8; i++) if (!strcmp(review_shown[i][0],name)) {
      if (*size < 2) return ERROR_MORE_DATA;
      memcpy(out,review_shown[i][1],2); *type = REG_SZ; *size = 2;
      return ERROR_SUCCESS;
    }
    return ERROR_FILE_NOT_FOUND;
  }
  if (key == NP_REVIEW_ROOT_HKEY && name && !strcmp(name,"RecentModules")) {
    if (!review_recent_modules_saved) return ERROR_FILE_NOT_FOUND;
    DWORD n = (DWORD)strlen(review_recent_modules) + 1;
    if (*size < n) return ERROR_MORE_DATA;
    memcpy(out,review_recent_modules,n);
    *type = REG_SZ; *size = n;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_ROOT_HKEY && name && !strcmp(name,"ModuleBrowserSplit")) {
    if (!review_browser_split_saved) return ERROR_FILE_NOT_FOUND;
    if (*size < sizeof review_browser_split) return ERROR_MORE_DATA;
    memcpy(out,&review_browser_split,sizeof review_browser_split);
    *type = REG_DWORD; *size = sizeof review_browser_split;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_ROOT_HKEY && name && !strcmp(name,"KeepProportions")) {
    if (!review_keep_saved) return ERROR_FILE_NOT_FOUND;
    if (*size < sizeof review_keep) return ERROR_MORE_DATA;
    memcpy(out,&review_keep,sizeof review_keep);
    *type = REG_DWORD; *size = sizeof review_keep;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_ROOT_HKEY) {
    if (strcmp(name,"StackEditMode") || !review_stack_edit_mode_saved) return ERROR_FILE_NOT_FOUND;
    if (*size < sizeof review_stack_edit_mode) return ERROR_MORE_DATA;
    memcpy(out,&review_stack_edit_mode,sizeof review_stack_edit_mode);
    *type = REG_DWORD; *size = sizeof review_stack_edit_mode;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_BACK_HKEY) {
    for (unsigned i = 0; i < review_back_value_count; i++) if (!strcmp(review_back_values[i][0],name)) {
      DWORD n = (DWORD)strlen(review_back_values[i][1]) + 1;
      if (*size < n) return ERROR_MORE_DATA;
      memcpy(out,review_back_values[i][1],n);
      *type = REG_SZ; *size = n;
      return ERROR_SUCCESS;
    }
    return ERROR_FILE_NOT_FOUND;
  }
  if (key != (HKEY)(UINT_PTR)1 || strcmp(name,"35")) return ERROR_FILE_NOT_FOUND;
  if (*size < sizeof saved) return ERROR_MORE_DATA;
  memcpy(out,saved,sizeof saved);
  *type = REG_SZ;
  *size = sizeof saved;
  return ERROR_SUCCESS;
}
static LSTATUS fixture_create(const char *name,HKEY *out) {
  if (!strcmp(scenario,"fresh-start") && !strcmp(name,NP_REVIEW_KEPT_KEY)) { *out = NP_REVIEW_KEPT_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,"Software\\NonpareilPlus")) { *out = NP_REVIEW_ROOT_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_COMPACT_KEY)) { *out = NP_REVIEW_COMPACT_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_KEYMAP_KEY)) { *out = NP_REVIEW_KEYMAP_HKEY; return ERROR_SUCCESS; }
  if (!strcmp(name,NP_REVIEW_SHOWN_KEY)) { *out = NP_REVIEW_SHOWN_HKEY; return ERROR_SUCCESS; }
  if (strcmp(name,NP_REVIEW_BACK_KEY)) return ERROR_ACCESS_DENIED;
  *out = NP_REVIEW_BACK_HKEY; return ERROR_SUCCESS;
}
static LSTATUS fixture_set(HKEY key,const char *name,DWORD reserved,DWORD type,const BYTE *data,DWORD size) {
  (void)reserved;
  if (key == NP_REVIEW_KEPT_HKEY) {
    int at = review_kept_find(name);
    for (int i = 0; at < 0 && i < 4; i++) if (!*review_kept[i].name) at = i;
    if (at < 0 || strncmp(name,"kept.",5) || type != REG_SZ || strlen(name) >= sizeof review_kept[at].name || size > sizeof review_kept[at].value)
      return ERROR_ACCESS_DENIED;
    strcpy(review_kept[at].name,name);
    memcpy(review_kept[at].value,data,size);
    return ERROR_SUCCESS;
  }
  if (review_models(key)) {
    char (*models)[16] = review_models(key);
    if (!name || type != REG_DWORD || size != sizeof(DWORD) || *(const DWORD *)data != 1 || strlen(name) >= 16)
      return ERROR_ACCESS_DENIED;
    for (unsigned i = 0; i < 8; i++) if (!strcmp(models[i],name)) return ERROR_SUCCESS;
    for (unsigned i = 0; i < 8; i++) if (!models[i][0]) { strcpy(models[i],name); return ERROR_SUCCESS; }
    return ERROR_ACCESS_DENIED;
  }
  if (key == NP_REVIEW_SHOWN_HKEY) {
    if (!name || type != REG_SZ || size != 2 || strlen(name) >= 16 || (data[0] != 'L' && data[0] != 'P') || data[1])
      return ERROR_ACCESS_DENIED;
    for (unsigned i = 0; i < 8; i++) if (!strcmp(review_shown[i][0],name) || !review_shown[i][0][0]) {
      strcpy(review_shown[i][0],name); memcpy(review_shown[i][1],data,2); return ERROR_SUCCESS;
    }
    return ERROR_ACCESS_DENIED;
  }
  if (key == NP_REVIEW_ROOT_HKEY && name && !strcmp(name,"RecentModules")) {
    if (type != REG_SZ || !data || !size || size > sizeof review_recent_modules || data[size - 1]) return ERROR_ACCESS_DENIED;
    memcpy(review_recent_modules,data,size);
    review_recent_modules_saved = 1;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_ROOT_HKEY && name && !strcmp(name,"ModuleBrowserSplit")) {
    if (type != REG_DWORD || size != sizeof review_browser_split) return ERROR_ACCESS_DENIED;
    memcpy(&review_browser_split,data,size);
    review_browser_split_saved = 1;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_ROOT_HKEY && name && !strcmp(name,"KeepProportions")) {
    if (type != REG_DWORD || size != sizeof review_keep) return ERROR_ACCESS_DENIED;
    memcpy(&review_keep,data,size);
    review_keep_saved = 1;
    return ERROR_SUCCESS;
  }
  if (key == NP_REVIEW_ROOT_HKEY) {
    if (!name || strcmp(name,"StackEditMode") || type != REG_DWORD || size != sizeof review_stack_edit_mode)
      return ERROR_ACCESS_DENIED;
    memcpy(&review_stack_edit_mode,data,size);
    review_stack_edit_mode_saved = 1;
    return ERROR_SUCCESS;
  }
  if (key != NP_REVIEW_BACK_HKEY || type != REG_SZ || !name || !data || size < 2 || size >= sizeof review_back_values[0][1])
    return ERROR_ACCESS_DENIED;
  for (unsigned i = 0; i < review_back_value_count; i++) if (!strcmp(review_back_values[i][0],name)) {
    memcpy(review_back_values[i][1],data,size); return ERROR_SUCCESS;
  }
  if (review_back_value_count >= sizeof review_back_values / sizeof review_back_values[0]) return ERROR_ACCESS_DENIED;
  snprintf(review_back_values[review_back_value_count][0],sizeof review_back_values[0][0],"%s",name);
  memcpy(review_back_values[review_back_value_count][1],data,size);
  review_back_value_count++;
  return ERROR_SUCCESS;
}

/* The cases that take the host-prepared tree for the release's "calculators" folder. */
static int prepared_tree_case(void) {
  static const char *const names[] = {"named-variant", "modules-choose", "wand", "calculator-question-41", "modules-open",
    "paper-kept", "module-browser", "module-rom", "startup-responsive", "state-other-35", "state-replaced", "recent-resume", "state-argument", "startup-off", "startup-error",
    "fresh-start", "change-question-25", "running-change-41", "state-front-25", "state-dump-41", "menu-letters", "autosave-files", "recent-calculators", "doslink-75c", "reopen-families", "reopen-last", "menu-start", "menu-list", "menu-list-mouse", "menu-list-slow", "menu-list-slow-mouse", "menu-firmware", "firmware-click", "firmware-click-mouse", "firmware-click-right", "menu-delivery-25", "menu-delivery-41cx", "menu-delivery-75c", "menu-delivery-97"};
  for (unsigned i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(scenario,names[i])) return 1;
  return 0;
}
/* The program looks beside itself first, where a build directory has a "calculators" of its own with few faces. */
static DWORD WINAPI fixture_attributes(LPCSTR path) {
  const char *name = strrchr(path,'/');
  if (name && (!strcmp(name,"/calculators") || !strcmp(name,"/faceplates")) && prepared_tree_case()) {
    SetLastError(ERROR_FILE_NOT_FOUND);
    return INVALID_FILE_ATTRIBUTES;
  }
  return GetFileAttributesA(path);
}
static DWORD WINAPI fixture_full_path(LPCSTR path,DWORD size,LPSTR out,LPSTR *file) {
  if (prepared_tree_case() && !strcmp(path,"calculators"))
    path = "build/all-calculators";
  return GetFullPathNameA(path,size,out,file);
}
static SHORT WINAPI fixture_key_state(int key) {
  if (key == VK_CONTROL || key == VK_LCONTROL)
    return fixture_ctrl_down ? (SHORT)0x8000 : 0;
  return GetKeyState(key);
}
static BOOL disk_full;
static BOOL fixture_copy(const char *from,const char *to,BOOL fail_if_exists) {
  if (disk_full) { SetLastError(ERROR_DISK_FULL); return FALSE; }
  return CopyFileA(from,to,fail_if_exists);
}
#define CopyFileA fixture_copy
#define GetKeyState fixture_key_state
static WCHAR shell_opened[512];
static int shell_opens;
static HINSTANCE WINAPI fixture_shell_execute(HWND w, LPCWSTR verb, LPCWSTR file, LPCWSTR parameters, LPCWSTR directory, INT show) {
  (void)w; (void)verb; (void)parameters; (void)directory; (void)show;
  lstrcpynW(shell_opened, file ? file : L"", 512);
  shell_opens++;
  return (HINSTANCE)(INT_PTR)33;
}
#define ShellExecuteW fixture_shell_execute
#define RegOpenKeyExA(root,name,options,access,out) fixture_key(name,out)
#define RegQueryValueExA(key,name,reserved,type,out,size) fixture_value(key,name,type,out,size)
#define RegCloseKey(key) ERROR_SUCCESS
#define RegCreateKeyExA(a,b,c,d,e,f,g,h,i) fixture_create(b,h)
#define RegSetValueExA(a,b,c,d,e,f) fixture_set(a,b,c,d,e,f)
#define RegEnumValueA(key,index,name,length,reserved,type,out,size) fixture_enum(key,index,name,length,type,out,size)
static LSTATUS fixture_delete(HKEY key,const char *name) {
  if (key == NP_REVIEW_KEPT_HKEY) {
    int at = review_kept_find(name);
    if (at < 0) return ERROR_FILE_NOT_FOUND;
    *review_kept[at].name = 0;
    return ERROR_SUCCESS;
  }
  char (*models)[16] = review_models(key);
  if (!models || !name) return ERROR_ACCESS_DENIED;
  for (unsigned i = 0; i < 8; i++) if (!strcmp(models[i],name)) models[i][0] = 0;
  return ERROR_SUCCESS;
}
#define RegDeleteValueA(a,b) fixture_delete(a,b)
#define GetFullPathNameA fixture_full_path
#define GetFileAttributesA fixture_attributes
#define MessageBoxA audit_dialog
#define MessageBoxW audit_dialog_w
#define GetCommandLineW() command_line
#undef GetMessage
#define GetMessage audit_dispatch
/* When the main window is shown, and how long WinMain takes to reach its message loop. */
static ULONGLONG shown_at, loop_after_show = (ULONGLONG)-1;
static BOOL audit_show_window(HWND w, int command) {
  char class_name[32];
  if (!shown_at && GetClassNameA(w, class_name, sizeof class_name) && !strcmp(class_name, "NonpareilNative"))
    shown_at = GetTickCount64();
  return ShowWindow(w, command);
}
#define ShowWindow audit_show_window
#define WinMain audit_application_main
/* What a question's answer is carried out on: a calculator closed meanwhile is named before it is used. */
#include "hp41_program.h"
#include "wand_programs.h"
#include "program_library.h"
static np_app *answered_for(np_app *a);
#define np_program_library_load(a, ...) np_program_library_load(answered_for(a), __VA_ARGS__)
#define np_program_library_load_dup(a, ...) np_program_library_load_dup(answered_for(a), __VA_ARGS__)
#define np_hp41_import_raw_report(a, ...) np_hp41_import_raw_report(answered_for(a), __VA_ARGS__)
/* A disk that is full: half of a write reaches the file. */
static BOOL disk_full;
static size_t review_fwrite(const void *bytes, size_t size, size_t count, FILE *file) {
  return fwrite(bytes, size, disk_full ? count / 2 : count, file);
}
#define fwrite review_fwrite
/* Don't Save, whenever another calculator takes the place of a changed one, but where the question itself is tested. */
static INT_PTR CALLBACK changes_ask_dialog(HWND, UINT, WPARAM, LPARAM);
static bool changes_answered;
static INT_PTR review_dialog_box(HINSTANCE module, LPCDLGTEMPLATEA dialog, HWND owner, DLGPROC proc, LPARAM lp) {
  if (proc == changes_ask_dialog && !changes_answered) return IDNO;
  return DialogBoxIndirectParamA(module, dialog, owner, proc, lp);
}
#undef DialogBoxIndirectParamA
#define DialogBoxIndirectParamA review_dialog_box
/* Pick the first medium when creating a cassette in HP-IL Devices. */
static bool pick_cassette;
#define TrackPopupMenu(menu, ...) (pick_cassette ? GetMenuItemID(menu, 0) : TrackPopupMenu(menu, __VA_ARGS__))
#include "../native/win32.c"
#include "win32_file_reads.h"
static void firmware_settle(HWND w);
#include "dm41.h"
#include "hp65_card.h"
#undef TrackPopupMenu
#undef fwrite
static char live_title[128];
static HWND live_main;
static void (*live_after)(void);
static int live_boxes, live_enabled, live_switched;
static void live_switch(void) {
  COPYDATASTRUCT data = {.dwData = NP_COPYDATA_OPEN, .cbData = (DWORD)strlen(live_open) + 1, .lpData = (void *)live_open};
  const np_app *before = app;
  live_enabled += IsWindowEnabled(live_main);
  SendMessageA(live_main, WM_COPYDATA, 0, (LPARAM)&data);
  if (app == before) return;
  live_switched++;
  live_open = NULL;
  if (live_after) live_after();
}
static VOID CALLBACK live_timer(HWND h, UINT msg, UINT_PTR id, DWORD now) {
  (void)h; (void)msg; (void)now;
  HWND box = FindWindowA("#32770", live_title);
  if (!box) return;
  KillTimer(NULL, id);
  live_switch();
  PostMessageA(box, WM_COMMAND, (WPARAM)live_answer, 0);
}
static int live_box(HWND w, const char *text, const char *title, UINT flags) {
  int (WINAPI *real)(HWND, LPCSTR, LPCSTR, UINT) = NULL;
  FARPROC found = GetProcAddress(GetModuleHandleA("user32.dll"), "MessageBoxA");
  memcpy(&real, &found, sizeof real);
  require(real != NULL, "the system's message box");
  snprintf(live_title, sizeof live_title, "%s", title);
  live_boxes++;
  SetTimer(NULL, 0, 50, live_timer);
  return real(w, text, title, flags);
}
static int closed_calculator_used, question_calculators;
static np_app *answered_for(np_app *a) {
  if (a != app) {
    closed_calculator_used++;
    printf("the answer is carried out on a CLOSED calculator\n");
    fflush(stdout);
  }
  return a;
}
static void open_behind_question(void) {
  const char *path = open_during_question;
  open_during_question = NULL;
  require(load(GetWindow(np_pl.window ? np_pl.window : np_pm.window, GW_OWNER), path), "another calculator opened behind the question");
  question_calculators++;
}
#undef ShowWindow
#undef WinMain

static void closing_timer(HWND w) {
  uint64_t before = sim_get_cycle_count(app->sim);
  last_tick = GetTickCount64() - 50;
  SendMessage(w, WM_TIMER, 1, 0);
  uint64_t after = sim_get_cycle_count(app->sim);
  printf("CPU cycles during Auto Save On Exit message: %llu\n", (unsigned long long)(after - before));
  require(after == before, "a timer ran after the exit save");
  closing_note_seen++;
}

static int console_start(HWND w) {
  /* /console opens the Internal Debugger, one window (it used to open Registers). */
  require(debugger.window != NULL && IsWindowVisible(debugger.window), "Internal Debugger opened");
  UINT state = GetMenuState(GetMenu(w), PAUSE, MF_BYCOMMAND);
  require(state != (UINT)-1, "Pause menu item exists");
  int checked = !!(state & MF_CHECKED);
  uint64_t before = sim_get_cycle_count(app->sim);
  last_tick = GetTickCount64() - 50;
  SendMessage(w, WM_TIMER, 1, 0);
  uint64_t after = sim_get_cycle_count(app->sim);
  printf("Pause checked=%d, CPU running=%d, cycles advanced=%llu\n",
         checked, sim_running(app->sim), (unsigned long long)(after - before));
  require(checked && !sim_running(app->sim) && after == before, "console starts paused");

  HWND debug = debugger.window;
  MSG key = {.hwnd = db_control(DB_RUN), .message = WM_KEYDOWN, .wParam = VK_F5};
  require(db_translate(&key) && sim_running(app->sim), "F5 from a child starts the CPU");

  /* Once Run is disabled, Windows delivers keys to the active frame
     as system key messages with the Alt context bit clear. */
  key = (MSG){.hwnd = debug, .message = WM_SYSKEYDOWN, .wParam = VK_F11, .lParam = 1L << 29};
  db_translate(&key);
  require(sim_running(app->sim), "Alt+F11 leaves the CPU running");
  key.lParam = 0;
  require(db_translate(&key) && !sim_running(app->sim), "F11 breaks with no child focused");
  return 0;
}

static int cancelled_resume(HWND w) {
  np_known_calculator item = {0};
  strcpy(item.id, "35");
  strcpy(item.path, current_skin);
  sim_stop(app->sim);
  chip_t *cpu = sim_get_next_chip(app->sim, NULL);
  int reg = sim_find_register(app->sim, cpu, "m");
  uint64_t saved = 0x111, live = 0x222, actual = 0;
  char path[4096];
  require(reg >= 0 && sim_write_register(app->sim, cpu, reg, 0, &saved), "set saved M");
  require(autosave_path(path, sizeof path) && np_state_save(app, path), "write earlier recovery file");
  require(sim_write_register(app->sim, cpu, reg, 0, &live), "change live M");
  /* A held key is one documented reason for cancelling a checkpoint. */
  np_key(app, '2', true);
  require(app->pressed != NP_NO_KEY, "hold calculator key");
  window_settings.flags |= NP_WS_AUTOSAVE | NP_WS_KNOWN_RESUME;
  known_open(w, &item);
  require(cancellation_seen == 1, "checkpoint cancellation shown");
  cpu = sim_get_next_chip(app->sim, NULL);
  require(sim_read_register(app->sim, cpu, reg, 0, &actual), "read M after cancellation");
  printf("Autosave cancelled the switch. M before=%llx, M after=%llx, old snapshot=%llx\n",
         (unsigned long long)live, (unsigned long long)actual, (unsigned long long)saved);
  return actual != live;
}

/* The release of a key never comes: the periodic save waits ten seconds for it and is then made, without the key. */
static int lost_key(HWND w) {
  char path[4096];
  require(autosave_path(path, sizeof path), "recovery folder");
  DeleteFileA(path);
  window_settings.flags |= NP_WS_AUTOSAVE;
  np_key(app, '2', true);
  sim_advance(app->sim, 4000);
  require(!np_inputs_idle(app), "hold calculator key");
  const ULONGLONG now = 500000;
  autosave_last = now - 60001;
  autosave_timer(w, now);
  autosave_timer(w, now + 9999);
  bool early = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
  autosave_timer(w, now + 10000);
  bool saved = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES, down = false;
  if (saved) {
    static char text[1 << 20];
    FILE *f = fopen(path, "rb");
    require(f != NULL, "read recovery file");
    text[fread(text, 1, sizeof text - 1, f)] = 0;
    fclose(f);
    const char *flag = strstr(text, "\"key_flag\""), *data = flag ? strstr(flag, "data=\"") : NULL;
    require(data != NULL, "the recovery file names the key");
    down = data[6] != '0';
  }
  bool still = !np_inputs_idle(app);
  SendMessage(w, WM_KILLFOCUS, 0, 0);
  bool idle = np_inputs_idle(app);
  printf("Key held: saved early=%d, after ten seconds=%d, key down in the file=%d, still held=%d, up without the focus=%d\n",
         early, saved, down, still, idle);
  return early || !saved || down || !still || !idle;
}

/* A state file with 12.5 in a register, saved on an HP-25. */
static bool state_holds(const char *text) {
  char *fields = np_register_fields(app);
  bool found = fields && strstr(fields, text);
  free(fields);
  return found;
}
static void state_of_a_25(const char *path) {
  np_app *a = np_open("build/all-calculators/25-adaptive/25.kml");
  require(a != NULL, "open an HP-25");
  for (int i = 0; i < 100; i++) np_tick(a, 0.02);
  const char *labels[] = {"R0", "R00", "0", "00"};
  char why[256];
  bool set = false;
  for (int i = 0; i < 4 && !set; i++) set = np_register_set(a, 'R', labels[i], "12.5", why, sizeof why);
  require(set && np_state_save(a, path), "a state with 12.5 in a register");
  np_close(a);
}
static int state_other(HWND w) {
  char folder[MAX_PATH], path[4096], bad[4096], kept[4096];
  require(GetEnvironmentVariableA("TMP",folder,sizeof folder) > 0, "test scratch directory");
  snprintf(path,sizeof path,"%s\\carried.nst",folder);
  snprintf(bad,sizeof bad,"%s\\bad.nst",folder);
  state_of_a_25(path);
  window_settings.flags |= NP_WS_AUTOSAVE;
  require(!strcmp(app->kml->model,"35") && autosave_path(kept,sizeof kept), "an HP-35 is in front");
  int failures = 0;
  const char *ways[] = {"Open State", "dropped on the window", "from a second start"};
  for (int way = 0; way < 3; way++) {
    DeleteFileA(kept);
    np_set_changed(app, true);   /* used: there is something to save */
    if (way == 0) settings_restore_state(w,path);
    else if (way == 1) {
      size_t n = strlen(path);
      HGLOBAL memory = GlobalAlloc(GHND, sizeof(DROPFILES) + n + 2);
      DROPFILES *drop = GlobalLock(memory);
      drop->pFiles = sizeof *drop;
      memcpy((char *)(drop + 1), path, n);
      GlobalUnlock(memory);
      SendMessageA(w, WM_DROPFILES, (WPARAM)memory, 0);
    } else {
      COPYDATASTRUCT data = {.dwData = NP_COPYDATA_OPEN, .cbData = (DWORD)strlen(path) + 1, .lpData = path};
      SendMessageA(w, WM_COPYDATA, 0, (LPARAM)&data);
    }
    bool saved = GetFileAttributesA(kept) != INVALID_FILE_ATTRIBUTES;
    bool ok = !strcmp(app->kml->model,"25") && state_holds("12.5") && saved;
    printf("%s: HP-%s in front, its register %s, the HP-35 %s%s\n", ways[way], app->kml->model, state_holds("12.5") ? "12.5" : "is not there",
           saved ? "saved" : "NOT saved", ok ? "" : ": WRONG");
    failures += !ok;
    require(load(w,"build/all-calculators/35-adaptive/35.kml"), "the HP-35 again");
  }
  /* A file that cannot be read: everything stays. */
  static char text[1 << 20];
  FILE *f = fopen(path,"rb");
  require(f != NULL, "read the state");
  size_t length = fread(text,1,sizeof text,f);
  fclose(f);
  for (int pass = 0; pass < 2; pass++) {
    f = fopen(bad,"wb");
    require(f && fwrite(pass ? "no state" : text, 1, pass ? 8 : length / 2, f), "write a damaged state");
    fclose(f);
    np_app *before = app;
    int messages = state_messages;
    bool opened = settings_restore_state(w,bad), ok = !opened && app == before && state_messages == messages + 1;
    printf("%s: %s\n", pass ? "not a state" : "half a state", ok ? "said so, the HP-35 stays" : "WRONG");
    failures += !ok;
  }
  return failures;
}
/* File > Recent Calculators offers what the calculator last held, as Choose Calculator does. */
static void recent_pick(HWND w, const char *part) {
  for (int i = 0; i < recent_count; i++) if (strstr(recent_paths[i], part)) {
    SendMessageA(w, WM_COMMAND, RECENT_BASE + i, 0);
    return;
  }
  require(false, "the calculator is in the list");
}
static bool kept_named(const char *own, char *newest, size_t size);
static int recent_resume(HWND w) {
  static const struct { const char *name; unsigned policy; int answer, questions, warnings; bool opens, held, damaged, adaptive; } step[] = {
    {"Yes", 0, IDYES, 1, 0, true, true, false, true},
    {"Yes, the other skin", 0, IDYES, 1, 0, true, true, false, false},
    {"No", 0, IDNO, 1, 0, true, false, false, true},
    {"Cancel", 0, IDCANCEL, 1, 0, false, false, false, true},
    {"always resume", NP_WS_KNOWN_RESUME, IDCANCEL, 0, 0, true, true, false, true},
    {"always new", NP_WS_KNOWN_FRESH, IDCANCEL, 0, 0, true, false, false, true},
    {"a damaged state", NP_WS_KNOWN_RESUME, IDCANCEL, 0, 1, true, false, true, true},
  };
  const char *labels[] = {"R0", "R00", "0", "00"};
  char kept[4096], why[256];
  int failures = 0;
  window_settings.flags |= NP_WS_AUTOSAVE;
  for (unsigned i = 0; i < sizeof step / sizeof *step; i++) {
    const char *skin = step[i].adaptive ? "25-adaptive" : "all-calculators/25/";
    bool set = false;
    require(load(w,step[i].adaptive ? "build/all-calculators/25-adaptive/25.kml" : "build/all-calculators/25/25.kml"), "the HP-25");
    for (int k = 0; k < 4 && !set; k++) set = np_register_set(app, 'R', labels[k], "12.5", why, sizeof why);
    require(set && autosave_path(kept, sizeof kept) && load(w,"build/all-calculators/35-adaptive/35.kml"), "12.5 in a register, then the HP-35");
    require(GetFileAttributesA(kept) != INVALID_FILE_ATTRIBUTES, "the HP-25 was saved");
    if (step[i].damaged) {
      FILE *f = fopen(kept, "wb");
      require(f && fwrite("no state", 1, 8, f) == 8, "damage the saved state");
      fclose(f);
    }
    np_app *front = app;
    window_settings.flags = (window_settings.flags & ~(NP_WS_KNOWN_RESUME | NP_WS_KNOWN_FRESH)) | step[i].policy;
    recent_questions = recent_warnings = 0;
    recent_answer = step[i].answer;
    recent_pick(w, skin);
    bool opened = !strcmp(app->kml->model, "25"), held = opened && state_holds("12.5");
    bool ok = opened == step[i].opens && held == step[i].held && recent_questions == step[i].questions && recent_warnings == step[i].warnings &&
              (opened ? strstr(current_skin, skin) != NULL : app == front);
    printf("%s: HP-%s, %s, %d question(s), %d warning(s), %s%s\n", step[i].name, app->kml->model, held ? "12.5 is back" : "no 12.5",
           recent_questions, recent_warnings, current_skin, ok ? "" : ": WRONG");
    failures += !ok;
    if (!opened) continue;
    if (step[i].damaged) {
      require(autosave_not_own, "failed restore never owns the damaged file");
      bool used = false;
      for (int k = 0; k < 4 && !used; ++k) used = np_register_set(app, 'R', labels[k], "77", why, sizeof why);
      char newest[4400], bytes[9] = "";
      require(used && autosave_checkpoint(w,true) && kept_named(kept,newest,sizeof newest), "keep the damaged autosave");
      FILE *copy = fopen(newest, "rb");
      require(copy && fread(bytes,1,sizeof bytes,copy) == 8 && !memcmp(bytes,"no state",8), "kept file has the original bytes");
      fclose(copy);
      puts("PASS damaged state kept byte for byte after saving the new calculator");
    }
    window_settings.flags = (window_settings.flags & ~NP_WS_KNOWN_RESUME) | NP_WS_KNOWN_FRESH;
  }
  return failures;
}
/* A calculator that is started new leaves what the session saved before it under another name. */
static int kept_with(HWND w, const char *value, int *count) {
  char folder[4096], pattern[4200], paths[8][4400];
  WIN32_FIND_DATAA found;
  int holding = 0;
  *count = 0;
  require(autosave_path(folder, sizeof folder), "recovery folder");
  *strrchr(folder, '\\') = 0;
  snprintf(pattern, sizeof pattern, "%s\\25-kept-*.nst", folder);
  HANDLE find = FindFirstFileA(pattern, &found);
  if (find == INVALID_HANDLE_VALUE) return 0;
  do if (*count < 8) snprintf(paths[(*count)++], sizeof paths[0], "%s\\%s", folder, found.cFileName);
  while (FindNextFileA(find, &found));
  FindClose(find);
  for (int i = 0; value && i < *count; i++) {
    require(load(w,"build/all-calculators/35-adaptive/35.kml") && settings_restore_state(w, paths[i]), "a kept state opens its HP-25");
    holding += state_holds(value);
  }
  return holding;
}
static bool kept_named(const char *own, char *newest, size_t size) {
  char pattern[4200], folder[4096];
  WIN32_FIND_DATAA found;
  snprintf(folder, sizeof folder, "%s", own);
  *strrchr(folder, '\\') = 0;
  snprintf(pattern, sizeof pattern, "%s\\25-kept-*.nst", folder);
  *newest = 0;
  HANDLE find = FindFirstFileA(pattern, &found);
  if (find == INVALID_HANDLE_VALUE) return false;
  do {
    char path[4400];
    snprintf(path, sizeof path, "%s\\%s", folder, found.cFileName);
    if (strcmp(path, newest) > 0) snprintf(newest, size, "%s", path);
  } while (FindNextFileA(find, &found));
  FindClose(find);
  return true;
}
/* Whether a state file has this value, seen in a calculator of its own. */
static bool file_holds(const char *path, const char *value) {
  np_app *front = app, *other = np_open("build/all-calculators/25-adaptive/25.kml");
  require(other && np_state_restore(other, path), "a saved state opens");
  app = other;
  bool holds = state_holds(value);
  app = front;
  np_close(other);
  return holds;
}
static int fresh_start(HWND w) {
  const char *labels[] = {"R0", "R00", "0", "00"};
  char why[256], value[16];
  int failures = 0, count, was;
  window_settings.flags |= NP_WS_AUTOSAVE;
  for (int i = 1; i <= 2; i++) {   /* No, then always new */
    bool set = false;
    require(load(w,"build/all-calculators/25-adaptive/25.kml"), "the HP-25");
    snprintf(value, sizeof value, "%d.25", i);
    int label = 0;
    for (int k = 0; k < 4 && !set; k++) if ((set = np_register_set(app, 'R', labels[k], value, why, sizeof why))) label = k;
    require(set && load(w,"build/all-calculators/35-adaptive/35.kml"), "a value in a register, then the HP-35");
    window_settings.flags = (window_settings.flags & ~(NP_WS_KNOWN_RESUME | NP_WS_KNOWN_FRESH)) | (i == 2 ? NP_WS_KNOWN_FRESH : 0);
    recent_answer = IDNO;
    recent_pick(w, "25-adaptive");
    require(!strcmp(app->kml->model, "25") && !state_holds(value), "a new HP-25");
    char own[4096];
    require(autosave_path(own, sizeof own), "its file");
    bool saved = autosave_save(w, true);
    bool untouched = file_holds(own, value);   /* nothing was done with the new one yet */
    printf("not used: %s\n", untouched ? "nothing written" : "written over: WRONG");
    failures += !untouched;
    require(np_register_set(app, 'R', labels[label], "9", why, sizeof why), "a value in the new one");
    saved = saved && autosave_save(w, true);
    Sleep(20);
    saved = saved && autosave_save(w, true);   /* the next one, and the one at the close */
    int held = kept_with(w, value, &count);
    printf("%s: %d kept, %d with %s%s\n", i == 1 ? "No" : "always new", count, held, value, saved && held ? "" : ": WRONG");
    failures += !saved || !held;
  }
  int first = kept_with(w, "1.25", &was);
  window_settings.flags = (window_settings.flags & ~NP_WS_KNOWN_FRESH) | NP_WS_KNOWN_RESUME;
  for (int i = 0; i < 3; i++) {
    recent_pick(w, "25-adaptive");
    require(!strcmp(app->kml->model, "25") && autosave_save(w, true), "resumed and saved");
  }
  kept_with(w, "1.25", &count);
  printf("resumed three times: %d kept before, %d after%s\n", was, count, first && count == was ? "" : ": WRONG");
  failures += !first || count != was;
  /* The same calculator again while it was changed since its last save: the change is saved first and is what is
     offered. Yes brings it back, No keeps it in a file of its own. */
  bool set = false;
  window_settings.flags &= ~(NP_WS_KNOWN_RESUME | NP_WS_KNOWN_FRESH);
  recent_answer = IDYES;
  recent_pick(w, "25-adaptive");
  require(!strcmp(app->kml->model, "25") && autosave_save(w, true), "the HP-25, saved");
  for (int k = 0; k < 4 && !set; k++) set = np_register_set(app, 'R', labels[k], "4.25", why, sizeof why);
  require(set, "a value after the save");
  Sleep(50);
  recent_pick(w, "25-adaptive");
  bool back = state_holds("4.25");
  Sleep(50);
  require(!strcmp(app->kml->model, "25") && autosave_save(w, true), "the offered state, saved");
  kept_with(NULL, NULL, &count);
  printf("Yes, over a change since the last save: %s, %d kept%s\n", back ? "it is back" : "it is not back", count, back && count == was ? "" : ": WRONG");
  failures += !back || count != was;
  recent_answer = IDNO;
  recent_pick(w, "25-adaptive");
  set = false;
  require(!state_holds("4.25"), "a new HP-25 after No");
  for (int k = 0; k < 4 && !set; k++) set = np_register_set(app, 'R', labels[k], "6.25", why, sizeof why);
  require(set && autosave_save(w, true), "a value in it, saved");
  int held = kept_with(w, "4.25", &count);
  printf("No, over a change since the last save: %d with 4.25, %d kept%s\n", held, count, held == 1 && count == was + 1 ? "" : ": WRONG");
  failures += held != 1 || count != was + 1;
  /* The same contents a second time: one copy is enough. */
  char own[4096], newest[4400];
  set = false;
  recent_answer = IDNO;
  require(!strcmp(app->kml->model, "25") && autosave_path(own, sizeof own) && load(w,"build/all-calculators/35-adaptive/35.kml"), "the HP-35 in front");
  require(kept_named(own, newest, sizeof newest) && CopyFileA(newest, own, FALSE), "the newest copy as the session's file");
  recent_pick(w, "25-adaptive");
  for (int k = 0; k < 4 && !set; k++) set = np_register_set(app, 'R', labels[k], "5.25", why, sizeof why);
  require(set, "a value in the new one");
  kept_with(NULL, NULL, &was);
  bool saved = autosave_save(w, true);
  kept_with(NULL, NULL, &count);
  printf("the same contents: %d kept before, %d after%s\n", was, count, saved && count == was ? "" : ": WRONG");
  failures += !saved || count != was;
  /* Saved while it starts and runs by itself: it is unused all the same. */
  static const char *const starts[] = {"41cx-adaptive", "75c-adaptive"};
  for (int i = 0; i < 2; i++) {
    char face[160], copy[4400];
    snprintf(face, sizeof face, "build/all-calculators/%s/%.*s.kml", starts[i], (int)strcspn(starts[i], "-"), starts[i]);
    require(load(w,face), "the calculator that starts slowly");
    np_set_changed(app, true);
    require(autosave_save(w, true) && autosave_path(own, sizeof own), "it is saved");
    snprintf(copy, sizeof copy, "%s.copy", own);
    require(CopyFileA(own, copy, FALSE) && load(w,"build/all-calculators/35-adaptive/35.kml"), "a copy, then the HP-35");
    window_settings.flags = (window_settings.flags & ~NP_WS_KNOWN_RESUME) | NP_WS_KNOWN_FRESH;
    recent_pick(w, starts[i]);
    bool changed = false;
    for (int k = 0; k < 10; k++) { autosave_save(w, true); changed = changed || np_changed(app); np_tick(app, 0.05); }
    autosave_save(w, true);
    bool same = files_equal(own, copy);
    printf("%s, saved while it starts: %s, %s\n", starts[i], changed ? "changed: WRONG" : "unused", same ? "nothing written" : "written over: WRONG");
    failures += changed || !same;
    DeleteFileA(copy);
  }
  *strrchr(own, '\\') = 0;
  autosave_tell_kept(w); /* the next start */
  autosave_tell_kept(w); /* and the one after it */
  bool told = kept_messages == 1 && strstr(kept_message, own) && strstr(kept_message, "HP-25") && strstr(kept_message, "File > Open State");
  printf("told %d time(s)%s\n", kept_messages, told ? "" : ": WRONG");
  return failures + !told;
}
/* What the HP-25 held in this session stays in a file when a state file opens the HP-25; the newest five of those the program made. */
static int state_copies(char *newest) {
  char autosave[4096], pattern[4200];
  WIN32_FIND_DATAA found;
  int count = 0;
  *newest = 0;
  require(autosave_path(autosave,sizeof autosave), "recovery folder");
  *strrchr(autosave,'\\') = 0;
  snprintf(pattern,sizeof pattern,"%s\\25-saved-*.nst",autosave);
  HANDLE find = FindFirstFileA(pattern,&found);
  if (find == INVALID_HANDLE_VALUE) return 0;
  do {
    char path[4400];
    snprintf(path,sizeof path,"%s\\%s",autosave,found.cFileName);
    if (strcmp(path,newest) > 0) strcpy(newest,path);
    count++;
  } while (FindNextFileA(find,&found));
  FindClose(find);
  return count;
}
/* While the message is up, the user saves another state over the newest copy. */
static char swapped_copy[4400], swapped_from[4096];
static void swap_copy(void) {
  if (*swapped_copy) return;
  state_copies(swapped_copy);
  require(*swapped_copy && CopyFileA(swapped_from, swapped_copy, FALSE), "another state over the copy");
}
static int state_replaced(HWND w) {
  char folder[MAX_PATH], path[4096], bad[4096], newest[4400], why[256], latest[4096];
  FILETIME when = {0};
  bool autosaved;
  int failures = 0;
  require(GetEnvironmentVariableA("TMP",folder,sizeof folder) > 0, "test scratch directory");
  snprintf(path,sizeof path,"%s\\carried.nst",folder);
  snprintf(bad,sizeof bad,"%s\\bad.nst",folder);
  state_of_a_25(path);
  window_settings.flags |= NP_WS_AUTOSAVE;
  settings_restore_state(w,path);
  bool none = state_copies(newest) == 0;
  printf("the HP-25 held nothing before: %s\n", none ? "no copy" : "a copy: WRONG");
  failures += !none;
  /* A file of the user's own with such a name. */
  char mine[4400];
  require(autosave_path(mine,sizeof mine - 32), "recovery folder");
  strcpy(strrchr(mine,'\\') + 1,"25-saved-1.nst");
  require(CopyFileA(path,mine,TRUE), "the user's file");
  for (int i = 1; i <= 20; i++) {
    char value[16];
    bool set = false;
    snprintf(value,sizeof value,"%d.25",i);
    for (int k = 0; k < 4 && !set; k++) set = np_register_set(app,'R',(const char *[]){"R0","R00","0","00"}[k],value,why,sizeof why);
    require(set && load(w,"build/all-calculators/35-adaptive/35.kml"), "another value, then the HP-35");
    Sleep(20);
    require(settings_restore_state(w,path) && state_holds("12.5"), "the state file opens the HP-25");
  }
  int count = state_copies(newest);
  bool resumed = latest_state("25",latest,sizeof latest,&when,&autosaved) && strstr(latest,"-saved-");
  bool held = *newest && settings_restore_state(w,newest) && state_holds("20.25");
  printf("after twenty: %d copies, the newest %s, %s%s\n", count, held ? "opens with 20.25" : "does not hold 20.25",
         resumed ? "resumed by itself" : "never resumed by itself", count == 6 && held && !resumed ? "" : ": WRONG");
  failures += count != 6 || !held || resumed;
  /* An opening that fails leaves no copy and takes none away. */
  static char text[1 << 20];
  FILE *f = fopen(path,"rb");
  require(f != NULL, "read the state");
  size_t length = fread(text,1,sizeof text,f);
  fclose(f);
  f = fopen(bad,"wb");
  require(f && fwrite(text,1,length / 2,f), "write half a state");
  fclose(f);
  require(load(w,"build/all-calculators/35-adaptive/35.kml"), "the HP-35 again");
  char before[4400];   /* opening the newest one has kept what was in front */
  const int left = state_copies(before);
  bool opened = settings_restore_state(w,bad);
  count = state_copies(newest);
  bool same = count == left && !strcmp(before,newest);
  printf("half a state: %s, %d copies, before it %d%s\n", opened ? "OPENED" : "not opened", count, left,
         !opened && same ? ", the same" : ": WRONG");
  failures += opened || !same;
  /* No room for the copy: nothing opens. */
  np_app *front = app;
  int messages = state_messages;
  disk_full = TRUE;
  opened = settings_restore_state(w,path);
  disk_full = FALSE;
  count = state_copies(newest);
  same = count == left && !strcmp(before,newest) && app == front && state_messages == messages + 1;
  printf("a full disk: %s, %d copies, before it %d%s\n", opened ? "OPENED" : "not opened", count, left,
         !opened && same ? ", said so, the HP-35 stays" : ": WRONG");
  failures += opened || !same;
  /* One of the program's own that the user saved over, and then a list that is damaged: they stay. */
  char changed[4400],list[4400],other[16];
  state_copies(changed);
  require(CopyFileA(path,changed,FALSE), "a copy saved over");
  strcpy(list,mine);
  strcpy(strrchr(list,'\\') + 1,"25-saved.list");
  int most = 0;
  for (int i = 30; i < 38; i++) {
    bool set = false;
    if (i == 37) { f = fopen(list,"a"); require(f && fputs("damaged\n",f) >= 0 && !fclose(f), "a damaged list"); most = state_copies(newest); }
    snprintf(other,sizeof other,"%d.25",i);
    require(settings_restore_state(w,path), "the state once more");
    for (int k = 0; k < 4 && !set; k++) set = np_register_set(app,'R',(const char *[]){"R0","R00","0","00"}[k],other,why,sizeof why);
    require(set && load(w,"build/all-calculators/35-adaptive/35.kml"), "another value, then the HP-35");
    Sleep(20);
  }
  count = state_copies(newest);
  same = files_equal(changed,path);
  printf("a copy the user saved over: %s\n", same ? "stays" : "GONE: WRONG");
  printf("a damaged list: %d copies, before it %d%s\n", count, most, count == most + 1 ? "" : ": WRONG");
  failures += !same + (count != most + 1);
  /* An opening that fails with a message: the copy made for it goes, but not what the user puts there meanwhile. */
  strcpy(swapped_from,path);
  strcpy(before,newest);
  message_open = swap_copy;
  opened = settings_restore_state(w,bad);
  message_open = NULL;
  same = !opened && strcmp(before,swapped_copy) && files_equal(swapped_copy,path);
  printf("a file put in the copy's place while a message is up: %s\n", same ? "stays" : "GONE: WRONG");
  failures += !same;
  /* The same with the session's own file between two automatic saves. */
  char session[4096], aside[4400];
  window_settings.flags = (window_settings.flags & ~NP_WS_KNOWN_FRESH) | NP_WS_KNOWN_RESUME;
  recent_pick(w,"25-adaptive");
  np_register_set(app,'R',"R0","41.5",why,sizeof why) || np_register_set(app,'R',"0","41.5",why,sizeof why);
  np_set_changed(app,true);
  require(autosave_save(w,true) && autosave_path(session,sizeof session) && CopyFileA(path,session,FALSE), "the user's state over the session's file");
  np_set_changed(app,true);
  require(autosave_save(w,true), "the next save");
  autosave_newest(aside,sizeof aside,"kept");
  same = *aside && files_equal(aside,path) && !files_equal(session,path);
  printf("a state put in the place of the session's file: %s\n", same ? "kept beside it" : "WRITTEN OVER: WRONG");
  failures += !same;
  same = files_equal(mine,path);
  printf("the user's file: %s\n", same ? "as it was" : "GONE or changed: WRONG");
  return failures + !same;
}
/* Saving a dark display or an error, then launching with a file, must not type a key. */
static char startup_display[80];
static const char *startup_listing_path;
static void startup_state(const char *path) {
  const bool off = !strcmp(scenario, "startup-off");
  startup_listing_path = off ? "build/np-start-off.txt" : "build/np-start-error.txt";
  FILE *listing = fopen(startup_listing_path, "wb");
  require(listing && fprintf(listing, "model: %s\n001 1 1\n", off ? "12c" : "15c") > 0 &&
          !fclose(listing), "write listing");
  np_app *a = np_open(off ? "build/all-calculators/12c/12c.kml" : "build/all-calculators/15c/15c.kml");
  require(a != NULL, "open Voyager");
  for (int i = 0; i < 30; i++) np_tick(a, .1);
  bool dark = !np_display_text(a)[strspn(np_display_text(a), " ")];
  if (dark && !off) {
    sim_key(a->sim, 41, true); np_tick(a, .08); sim_key(a->sim, 41, false);
    for (int j = 0; j < 10; j++) np_tick(a, .1);
  }
  const int keys[] = {35, 37, 36, 47, 10};
  for (int i = 0; i < (off ? !dark : 5); i++) {
    int code = off ? 41 : keys[i];
    sim_key(a->sim, code, true);
    np_tick(a, .08);
    sim_key(a->sim, code, false);
    for (int j = 0; j < 5; j++) np_tick(a, .1);
  }
  snprintf(startup_display, sizeof startup_display, "%s", np_display_text(a));
  require(off ? !startup_display[strspn(startup_display, " ")] : strstr(startup_display, "Error") != NULL, "saved display");
  require(np_state_save(a, path), "save Voyager");
  np_close(a);
}
static int startup_keys(HWND w) {
  (void)w;
  printf("%s display: '%s' -> '%s'\n", scenario, startup_display, np_display_text(app));
  return startup_notices != 1 || strcmp(startup_display, np_display_text(app)) != 0;
}

/* nonpareil.exe FILE.nst, as a double click in Explorer starts it. */
static int state_argument(HWND w) {
  (void)w;
  bool ok = app && !strcmp(app->kml->model,"25") && state_holds("12.5");
  printf("a state on the command line: HP-%s%s\n", app ? app->kml->model : "none", ok ? " with its register" : ": WRONG");
  return !ok;
}

static int module_resume(HWND w) {
  char state[4096], original[MAX_PATH], moved[MAX_PATH], folder[MAX_PATH];
  require(autosave_path(state,sizeof state), "create recovery folder");
  require(GetEnvironmentVariableA("TMP",folder,sizeof folder) > 0, "test scratch directory");
  require(snprintf(original,sizeof original,"%s\\TravelPrinter.MOD",folder) < (int)sizeof original,
          "module path fits");
  require(snprintf(moved,sizeof moved,"%.*s\\TravelPrinter.MOD",
                   (int)(strrchr(state,'\\')-state),state) < (int)sizeof moved, "sibling path fits");
  require(CopyFileA("ncd/41c/82143a.mod",original,TRUE), "stage private module");
  require(np_module_load(app,original) && app->printer_chip, "install printer");
  require(np_state_save(app,state) && MoveFileA(original,moved), "move module beside saved state");
  require(settings_restore_state(w,state) && app->printer_chip, "Open State found sibling module");
  np_known_calculator item = {0};
  strcpy(item.id,"41cv");
  strcpy(item.path,current_skin);
  window_settings.flags |= NP_WS_KNOWN_RESUME;
  known_open(w,&item);
  printf("Same HP-41 state: Open State loaded printer=1, Choose Calculator loaded printer=%d, restore warning=%d\n",
         app->printer_chip != NULL, restore_warning);
  return restore_warning || !app->printer_chip;
}

static void ctrl_state(bool held) {
  require((GetKeyState(VK_LCONTROL) < 0) == fixture_ctrl_down, "read keyboard state");
  fixture_ctrl_down = held;
  require((GetKeyState(VK_CONTROL) < 0) == held, "set Ctrl state on test thread");
}

static double paste_number(HWND w,bool repeat) {
  /* Use the real clipboard on the noninteractive test window station. */
  USEROBJECTFLAGS station_flags = {0};
  DWORD length;
  require(GetUserObjectInformationA(GetProcessWindowStation(),UOI_FLAGS,&station_flags,
                                   sizeof station_flags,&length) && !(station_flags.dwFlags & WSF_VISIBLE),
          "isolated clipboard");
  require(clipboard_unicode_writer(w,"234",4), "publish numeric input");
  sim_advance(app->sim,1000000);
  np_key(app,'0',true);
  sim_advance(app->sim,4000);
  np_key(app,'0',false);
  sim_advance(app->sim,20000);
  ctrl_state(true);
  np_set_speed(app,.25);
  SendMessage(w,WM_KEYDOWN,'V',1 | (0x2fL << 16));
  require(paste_replay.active, "first V started a paste");
  uint64_t now = paste_replay.started;
  bool repeated = false;
  for (int i=0; i<2000 && paste_replay.active; i++) {
    now += 16;
    np_tick(app,.016);
    require(np_wp_tick(&paste_replay,app,paste_generation,now) != NP_WP_CANCELLED,
            "paste continued at the current speed");
    if (repeat && i == 15) { /* 256 ms after key-down, a normal typematic delay */
      SendMessage(w,WM_KEYDOWN,'V',1 | (0x2fL << 16) | (1L << 30));
      repeated = true;
    }
  }
  require(repeated == repeat && !paste_replay.active, "replay finished");
  sim_advance(app->sim,20000);
  char value[NP_VALUE_CAPACITY];
  require(np_display_value(app,value,sizeof value)==NP_VALUE_NUMBER, "read final display");
  ctrl_state(false);
  return strtod(value,NULL);
}

static int paste_repeat(HWND w) {
  double control = paste_number(w,false);
  require(control == 234, "ordinary Ctrl+V entered 234");
  char skin[sizeof current_skin];
  strcpy(skin,current_skin);
  load(w,skin);
  double repeated = paste_number(w,true);
  printf("Clipboard=234, normal Ctrl+V=%.0f, Ctrl+V with one repeat=%.0f\n",control,repeated);
  return repeated != control;
}

/* F12 alone is the speed hold: Ctrl+Tab changes no speed and holds no key. */
static int turbo_repress(HWND w) {
  ctrl_state(true);
  SendMessage(w,WM_KEYDOWN,VK_CONTROL,1);
  SendMessage(w,WM_KEYDOWN,VK_TAB,1);
  double both = app->speed_ratio;
  unsigned held = app->held_input_count;
  ctrl_state(false);
  SendMessage(w,WM_KEYUP,VK_CONTROL,1);
  SendMessage(w,WM_KEYDOWN,VK_TAB,1 | (1L << 30));
  held += app->held_input_count;
  SendMessage(w,WM_KEYUP,VK_TAB,1);
  held += app->held_input_count;
  SendMessage(w,WM_KEYDOWN,VK_F12,1);
  double first = app->speed_ratio;
  SendMessage(w,WM_KEYUP,VK_F12,1);
  double released = app->speed_ratio;
  SendMessage(w,WM_KEYDOWN,VK_F12,1);
  double second = app->speed_ratio;
  SendMessage(w,WM_KILLFOCUS,0,0);
  double lost = app->speed_ratio;
  printf("Ctrl+Tab %.0fx, %u keys held; F12 down %.0fx, up %.0fx, down again %.0fx, focus lost %.0fx\n",
         both,held,first,released,second,lost);
  return both != 1 || held || first != 16 || released != 1 || second != 16 || lost != 1;
}

static int bitmap_rotate(HWND w) {
  require(!np_is_adaptive(app) && app->width < app->height, "portrait bitmap opened");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  UINT state = GetMenuState(view_menu, ROTATE_ORIENTATION, MF_BYCOMMAND);
  require(state != (UINT)-1, "Rotate Orientation item exists");
  SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
  require(app->width > app->height, "rotation handler opened landscape sibling");
  printf("Working landscape sibling: View > Rotate Orientation is %s\n",
         state & MF_GRAYED ? "disabled" : "enabled");
  return !!(state & (MF_DISABLED | MF_GRAYED));
}

/* Dragging an edge snaps a bitmap face to the 0.5x and half-step
   sizes, and leaves an adaptive face at any size. Snapping applies with the
   title and menu bars hidden (borderless_resize); a corner drag proposing
   1.47x lands on 1.5x for a bitmap face and stays at 1.47x for an adaptive one. */
static int drag_snap(HWND w) {
  window_settings.flags &= ~(NP_WS_TITLE | NP_WS_MENU);
  settings_apply_window(w);
  require(borderless_resize(w), "title and menu bars hidden");
  RECT outer, client;
  GetWindowRect(w, &outer);
  GetClientRect(w, &client);
  long frame_w = outer.right - outer.left - client.right, frame_h = outer.bottom - outer.top - client.bottom;
  long strip = np_cl_strip_height();
  double one = one_x_scale(w), want = 1.47;
  RECT r = {outer.left, outer.top, outer.left + frame_w + lround(base_width() * one * want),
            outer.top + frame_h + strip + lround(base_height() * one * want)};
  SendMessage(w, WM_SIZING, WMSZ_BOTTOMRIGHT, (LPARAM)&r);
  double got = (r.right - r.left - frame_w) / (base_width() * one);
  bool adaptive = np_is_adaptive(app);
  printf("%s face: dragged to %.2fx, sized %.3fx\n", adaptive ? "adaptive" : "bitmap", want, got);
  require(adaptive ? fabs(got - want) < 0.01 : fabs(got - 1.5) < 0.005,
          adaptive ? "adaptive face not snapped" : "bitmap face snapped to 1.5x");
  return 0;
}
static int settings_size(HWND w) {
  require(np_is_adaptive(app) && !keep_proportions, "freely resizable adaptive face");
  SetWindowPos(w, NULL, 0, 0, 720, 530, SWP_NOMOVE | SWP_NOZORDER);
  RECT before, after;
  GetClientRect(w, &before);
  SendMessage(w, WM_COMMAND, SETTINGS, 0);
  require(IsWindow(settings_window), "Settings opened");
  SendMessage(settings_window, WM_COMMAND, IDOK, 0);
  require(!IsWindow(settings_window), "Settings accepted");
  GetClientRect(w, &after);
  printf("Settings OK without edits: client %ldx%ld -> %ldx%ld\n",
         before.right, before.bottom, after.right, after.bottom);
  return !EqualRect(&before, &after);
}

static uint32_t *client_pixels(HWND window, int *W, int *H);
static void save_review_bitmap(const char *name, const uint32_t *pixels, int width, int height);
static void save_screen(const char *name, HWND window, int below);

/* Blue print color is a Settings row, not a View menu item, and the saved value still works. */
static void pump(int rounds);
static bool menu_has_text(HMENU menu, const char *text) {
  for (int i = 0; i < GetMenuItemCount(menu); i++) {
    char label[128] = "";
    GetMenuStringA(menu, i, label, sizeof label, MF_BYPOSITION);
    if (strstr(label, text)) return true;
    HMENU sub = GetSubMenu(menu, i);
    if (sub && menu_has_text(sub, text)) return true;
  }
  return false;
}
static int blue_print_settings(HWND w) {
  require(np_capabilities(app) & NP_CAP_PRINTER, "a printing calculator");
  capabilities_menu(w);   /* the menus as the window shows them for this calculator */
  require(!menu_has_text(GetMenu(w), "Blue Print"), "no Blue Print Color item in the menus");
  require(!menu_has_text(view_menu, "Blue Print"), "no Blue Print Color item in the View menu");
  /* A value saved before: Settings shows it on, and OK without edits keeps it. */
  window_settings.flags |= NP_WS_BLUE_PRINT;
  SendMessage(w, WM_COMMAND, SETTINGS, 0);
  require(IsWindow(settings_window), "Settings opened");
  require(GetDlgItem(settings_window, 46) != NULL, "the Blue print color row");
  require(IsDlgButtonChecked(settings_window, 46) == BST_CHECKED, "the saved value shows");
  SendMessage(settings_window, WM_COMMAND, IDOK, 0);
  require(!IsWindow(settings_window) && (window_settings.flags & NP_WS_BLUE_PRINT), "OK keeps the saved value");
  /* Unchecked and OK turns it off, checked turns it on, and the paper reads it. */
  SendMessage(w, WM_COMMAND, SETTINGS, 0);
  CheckDlgButton(settings_window, 46, BST_UNCHECKED);
  SendMessage(settings_window, WM_COMMAND, IDOK, 0);
  require(!(window_settings.flags & NP_WS_BLUE_PRINT), "unchecked turns it off");
  SendMessage(w, WM_COMMAND, SETTINGS, 0);
  require(IsDlgButtonChecked(settings_window, 46) == BST_UNCHECKED, "the off value shows");
  RedrawWindow(settings_window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  pump(5);
  save_screen("blue-print-settings", settings_window, 0);
  CheckDlgButton(settings_window, 46, BST_CHECKED);
  SendMessage(settings_window, WM_COMMAND, IDOK, 0);
  require(window_settings.flags & NP_WS_BLUE_PRINT, "checked turns it on");
  printf("PASS %s: Blue print color is in Settings, not in View\n", app->kml->model);
  fflush(stdout);
  return 0;
}

static int paper_wheel(HWND w) {
  SendMessage(w, WM_COMMAND, PAUSE, 0);
  /* A long tape with a diagnostic pattern, including ink in its last column. */
  if (!app->paper) app->paper = calloc(NP_PAPER_LINES, NP_PAPER_WIDTH);
  require(app->paper != NULL, "paper fixture");
  app->paper_lines = 100;
  for (unsigned line = 0; line < app->paper_lines; line++) {
    uint8_t *row = app->paper + line * NP_PAPER_WIDTH;
    for (int x = 0; x < NP_PAPER_WIDTH; x++)
      row[x] = x % 7 < 5 ? (uint8_t)(0x40 | (0x1f & (x * (line + 3)))) : 0;
    row[NP_PAPER_WIDTH - 1] = 0xff;
  }
  window_settings.flags |= NP_WS_PAPER_DOTS;
  SendMessage(w, WM_COMMAND, PAPER, 0);
  require(IsWindow(paper_window), "printer window opened");
  int start = paper_scroll;
  SendMessage(paper_window, WM_MOUSEWHEEL, MAKEWPARAM(0,WHEEL_DELTA), 0);
  int full = start - paper_scroll;
  require(full > 0, "normal wheel detent scrolled up");
  SendMessage(paper_window, WM_VSCROLL, SB_BOTTOM, 0);
  for (int i = 0; i < 4; i++)
    SendMessage(paper_window, WM_MOUSEWHEEL, MAKEWPARAM(0,WHEEL_DELTA/4), 0);
  int partial = start - paper_scroll;
  printf("Printer scroll distance: one +120 event=%d px, four +30 events=%d px\n", full, partial);
  require(partial == full, "partial wheel deltas add up");
  RECT outer;
  GetWindowRect(paper_window, &outer);
  int outer_width = outer.right - outer.left, outer_height = outer.bottom - outer.top;
  SCROLLINFO info = {sizeof info, SIF_RANGE | SIF_PAGE};
  require(GetScrollInfo(paper_window, SB_VERT, &info), "initial paper range");
  int initial_range = info.nMax;
  require(SetWindowPos(paper_window, NULL, 0, 0, outer_width + 300, outer_height,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE), "widen paper");
  require(GetScrollInfo(paper_window, SB_VERT, &info) && info.nMax > initial_range,
          "widening the window scales the roll");
  int wide_range = info.nMax;
  UINT page = info.nPage;
  require(SetWindowPos(paper_window, NULL, 0, 0, outer_width + 300, outer_height + 100,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE), "increase paper height");
  require(GetScrollInfo(paper_window, SB_VERT, &info) && info.nMax == wide_range && info.nPage > page,
          "height shows more rows at the same scale");
  int width = 0, height = 0, edge = 0;
  uint32_t *pixels = client_pixels(paper_window, &width, &height);
  require(pixels != NULL, "paper pixels");
  for (int y = 0; y < height; y++)
    if (!(pixels[(size_t)y * width + width - 1] & 0xffffff)) edge++;
  require(edge > height / 2, "last printer column reaches the rightmost client pixel");
  printf("Printer roll range %d -> %d px; viewport height %u -> %u px; right-edge ink %d px of %d\n",
         initial_range, wide_range, page, info.nPage, edge, height);
  save_review_bitmap("win-paper-wide", pixels, width, height);
  free(pixels);
  return 0;
}

/* Tools > 82143A Printer Mode is the HP-41's 82143A
   alone (hp41 = 1: it is offered once that printer is plugged in); no other
   printing calculator shows it. */
static int tools_have_printer_mode(HWND w) {
  HMENU tools = GetSubMenu(GetMenu(w), 3);
  for (int i = 0; i < GetMenuItemCount(tools); i++)
    if (GetSubMenu(tools, i) == printer_mode_popup) return 1;
  return 0;
}
/* Printer paper as plain text: the known printouts of tests/fixtures/paper-text
   (the ROMs' own tapes, tests/paper_export.c) loaded as the per-model paper
   file is, then the menu commands. The clipboard (this station's own) and the
   saved file must hold the fixture's text with CR LF line ends. */
static char *review_file(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  require(f != NULL, path);
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  char *data = malloc((size_t)n + 1);
  require(data && fread(data, 1, (size_t)n, f) == (size_t)n, "read a file");
  fclose(f); data[n] = 0; *size = (size_t)n;
  return data;
}
static int paper_text_case(HWND w) {
  const char *name = scenario + strlen("paper-text-");
  if (!strcmp(name, "41")) {
    char why[600];
    require(np_module_load_checked(app, "ncd/41c/82143a.mod", why, sizeof why), why);
    np_cl_clear_active(); np_win32_registers_changed();
  }
  capabilities_menu(w);   /* as the first timer tick does (the case runs before it) */
  require(np_capabilities(app) & NP_CAP_PRINTER, "a printing calculator");
  char path[MAX_PATH];
  snprintf(path, sizeof path, "tests/fixtures/paper-text/%s.tape", name);
  require(np_paper_file(app, path, false) && app->paper_lines, "the fixture tape loaded as the paper file");
  snprintf(path, sizeof path, "tests/fixtures/paper-text/%s.txt", name);
  size_t lf_size = 0, size = 0;
  char *lf = review_file(path, &lf_size), *expected = malloc(lf_size * 2 + 1);
  require(expected != NULL, "memory");
  for (size_t i = 0; i < lf_size; i++) { if (lf[i] == '\n') expected[size++] = '\r'; expected[size++] = lf[i]; }
  expected[size] = 0;
  /* the commands: in Tools, and on the Printer Paper window's own menu */
  HMENU menu = np_main_menu(w);
  char label[64];
  require(GetMenuStringA(menu, PAPER_COPY_TEXT, label, sizeof label, MF_BYCOMMAND) && !strcmp(label, "Copy Printer Paper as Text"), "Tools: Copy Printer Paper as Text");
  require(GetMenuStringA(menu, PAPER_SAVE_TEXT, label, sizeof label, MF_BYCOMMAND) && !strcmp(label, "Save Printer Paper as Text..."), "Tools: Save Printer Paper as Text...");
  /* The HP-41 card items name no module, as none is needed */
  if (!strcmp(name, "41")) {
    require(GetMenuStringA(menu, CARD41_READ, label, sizeof label, MF_BYCOMMAND) && !strcmp(label, "Read Card..."), "Tools: Read Card...");
    require(GetMenuStringA(menu, CARD41_WRITE, label, sizeof label, MF_BYCOMMAND) && !strcmp(label, "Write Card..."), "Tools: Write Card...");
  }
  HMENU paper_menu = paper_context_menu();
  require(GetMenuStringA(paper_menu, PAPER_COPY_TEXT, label, sizeof label, MF_BYCOMMAND) && !strcmp(label, "Copy as Text"), "paper menu: Copy as Text");
  require(GetMenuStringA(paper_menu, PAPER_SAVE_TEXT, label, sizeof label, MF_BYCOMMAND) && !strcmp(label, "Save as Text..."), "paper menu: Save as Text...");
  DestroyMenu(paper_menu);
  /* Copy as Text */
  SendMessage(w, WM_COMMAND, PAPER_COPY_TEXT, 0);
  require(OpenClipboard(w), "open the clipboard");
  HANDLE data = GetClipboardData(CF_UNICODETEXT);
  const wchar_t *wide = data ? GlobalLock(data) : NULL;
  require(wide != NULL, "Unicode text on the clipboard");
  int n = WideCharToMultiByte(CP_UTF8, 0, wide, -1, NULL, 0, NULL, NULL);
  char *copied = malloc((size_t)n);
  require(copied && WideCharToMultiByte(CP_UTF8, 0, wide, -1, copied, n, NULL, NULL) == n, "clipboard text as UTF-8");
  GlobalUnlock(data); CloseClipboard();
  if (strcmp(copied, expected)) { fprintf(stderr, "FAIL clipboard:\n%s\nexpected:\n%s\n", copied, expected); return 1; }
  /* Save as Text... */
  char scratch[MAX_PATH];
  require(GetEnvironmentVariableA("TEMP", scratch, sizeof scratch), "scratch folder");
  snprintf(export_path, sizeof export_path, "%s\\paper-%s.txt", scratch, name);
  SendMessage(w, WM_COMMAND, PAPER_SAVE_TEXT, 0);
  size_t saved_size = 0;
  char *saved = review_file(export_path, &saved_size);
  if (saved_size != size || memcmp(saved, expected, size)) { fprintf(stderr, "FAIL saved file:\n%s\n", saved); return 1; }
  /* again on a full disk: the file never holds a part of the text */
  free(saved);
  disk_full = TRUE;
  SendMessage(w, WM_COMMAND, PAPER_SAVE_TEXT, 0);
  disk_full = FALSE;
  saved = review_file(export_path, &saved_size);
  if (saved_size != size || memcmp(saved, expected, size)) { fprintf(stderr, "FAIL a full disk left %u of %u bytes of the saved file\n", (unsigned)saved_size, (unsigned)size); return 1; }
  /* no paper: a notice, nothing copied */
  np_paper_clear(app);
  int notices = paper_text_notices;
  SendMessage(w, WM_COMMAND, PAPER_COPY_TEXT, 0);
  require(paper_text_notices == notices + 1, "an empty tape gives a notice");
  printf("PASS %s: Copy as Text and Save as Text give %s (%u bytes, CR LF) from the ROM's tape; menus in Tools and on the paper; an empty tape gives a notice\n",
         name, path, (unsigned)size);
  free(saved); free(copied); free(expected); free(lf);
  return 0;
}
static int printer_mode_item(HWND w) {
  if (!strcmp(scenario, "printer-mode-41")) {
    require(np_capabilities(app) & NP_CAP_HP41, "an HP-41 is open");
    require(!tools_have_printer_mode(w), "no 82143A Printer Mode without the printer");
    char why[600];
    require(np_module_load_checked(app, "ncd/41c/82143a.mod", why, sizeof why), why);
    np_cl_clear_active(); np_win32_registers_changed(); capabilities_menu(w);
    require(tools_have_printer_mode(w), "82143A Printer Mode is offered with the 82143A");
  } else {
    require((np_capabilities(app) & NP_CAP_PRINTER) && !(np_capabilities(app) & NP_CAP_PRINTER82143),
            "a printing calculator without the 82143A");
    require(!tools_have_printer_mode(w), "another printing calculator has no 82143A Printer Mode");
  }
  printf("82143A Printer Mode in Tools: %d (printer 82143A capability %d)\n",
         tools_have_printer_mode(w), (np_capabilities(app) & NP_CAP_PRINTER82143) != 0);
  return 0;
}

/* Every port's drop-down is blank until a module is
   picked, for an occupied port as for an empty one, instead of showing its
   first module (which read as the one plugged in). It rested on a
   "Choose..." entry, which did nothing when picked; No
   such entry, "Browse Modules..." first and "From file..." last. Load with
   nothing picked says so and changes nothing. */
static void combo_text(HWND combo, LRESULT index, char *out, size_t size) {
  out[0] = 0;
  SendMessageA(combo, CB_GETLBTEXT, (WPARAM)index, (LPARAM)out);
  out[size - 1] = 0;
}
static int not_blank(HWND window, int port) {
  HWND combo = GetDlgItem(window, MW_CHOICE + port);
  char text[96] = "";
  GetWindowTextA(combo, text, sizeof text);
  return SendMessageA(combo, CB_GETCURSEL, 0, 0) != CB_ERR || text[0];
}
/* The fixed entries: "Browse Modules..." first, "From file..." last, no "Choose...". */
static void require_fixed_entries(HWND combo) {
  LRESULT count = SendMessageA(combo, CB_GETCOUNT, 0, 0);
  char first[96] = "", last[96] = "", text[96];
  combo_text(combo, 0, first, sizeof first);
  combo_text(combo, count - 1, last, sizeof last);
  require(!strcmp(first, "Browse Modules...") && SendMessageA(combo, CB_GETITEMDATA, 0, 0) == MW_BROWSE,
          "Browse Modules... is the drop-down's first entry");
  require(!strcmp(last, "From file...") && SendMessageA(combo, CB_GETITEMDATA, (WPARAM)(count - 1), 0) == -1,
          "From file... is the drop-down's last entry");
  for (LRESULT k = 0; k < count; k++) {
    combo_text(combo, k, text, sizeof text);
    require(!strstr(text, "Choose") && !strstr(text, "More Third Party"), "no Choose... or More Third Party Modules... entry");
  }
}
/* Port's drop-down: its entry count, and the list opened, as the combo box
   notifies its parent as the list drops. The modules are
   listed then, not when the window opens. */
static LRESULT module_choices(int port) {
  return SendMessageA(GetDlgItem(module_window, MW_CHOICE + port), CB_GETCOUNT, 0, 0);
}
static void open_choices(int port) {
  HWND combo = GetDlgItem(module_window, MW_CHOICE + port);
  SendMessage(module_window, WM_COMMAND, MAKEWPARAM(MW_CHOICE + port, CBN_DROPDOWN), (LPARAM)combo);
}
static int modules_choose(HWND w) {
  SendMessage(w, WM_COMMAND, MODULE_REMOVE, 0);
  require(IsWindow(module_window), "HP-41 Modules window opened");
  for (int port = 1; port <= 4; port++) {
    char label[96] = "", last[96] = "";
    GetDlgItemTextA(module_window, MW_LABEL + port, label, sizeof label);
    require(!strcmp(label, "Empty") && !not_blank(module_window, port),
            "an empty port's drop-down is blank (it used to show the first module, then Choose...)");
    HWND combo = GetDlgItem(module_window, MW_CHOICE + port);
    require(module_choices(port) == 2, "a drop-down holds only Browse Modules... and From file... until its list opens");
    require_fixed_entries(combo);
    open_choices(port);
    LRESULT count = module_choices(port);
    combo_text(combo, count - 2, last, sizeof last);
    {char detail[160];snprintf(detail,sizeof detail,"port %d: %ld items once opened, last module \"%s\" (the bundled modules are read from build/all-calculators)",port,(long)count,last);
     require(count >= 3 && last[0], detail);}
    require_fixed_entries(combo);
    require(!not_blank(module_window, port), "opening the list picks nothing");
    if (port == 4) {
      HDC dc = GetDC(combo);
      HGDIOBJ old = SelectObject(dc, (HFONT)SendMessage(combo, WM_GETFONT, 0, 0));
      int width = SendMessage(combo, CB_GETDROPPEDWIDTH, 0, 0), longest = 0;
      for (int k = 0; k < count; k++) {
        SIZE size;
        combo_text(combo, k, label, sizeof label);
        require(GetTextExtentPoint32A(dc, label, strlen(label), &size), "module name width");
        if (size.cx > longest) longest = size.cx;
      }
      SelectObject(dc, old);
      ReleaseDC(combo, dc);
      printf("Port 4 list width %d, longest name %d\n", width, longest);
      require(width >= longest + GetSystemMetrics(SM_CXVSCROLL) + 4, "module names fit beside scrollbar");
    }
  }
  /* Load with nothing picked: nothing changes, and the status line says why. */
  np_app *opened = app;
  SendMessage(module_window, WM_COMMAND, MW_LOAD + 2, 0);
  char status[400] = "";
  GetDlgItemTextA(module_window, MW_STATUS, status, sizeof status);
  require(app == opened && strstr(status, "Choose"), "Load with nothing picked only says so");
  /* Pick port 2's first module and Load it: the port is occupied, and its
     drop-down is blank again, not the first of the other modules. */
  open_choices(2);
  HWND combo = GetDlgItem(module_window, MW_CHOICE + 2);
  char picked[96] = "", label[96] = "";
  combo_text(combo, 1, picked, sizeof picked);
  SendMessageA(combo, CB_SETCURSEL, 1, 0);
  SendMessage(module_window, WM_COMMAND, MW_LOAD + 2, 0);
  GetDlgItemTextA(module_window, MW_LABEL + 2, label, sizeof label);
  require(!strcmp(label, picked), "the picked module is in port 2");
  require(not_blank(module_window, 2) == 0, "an occupied port's drop-down is blank too");
  printf("HP-41 Modules: Browse Modules... first, From file... last, no Choose...; port 2 loaded \"%s\" by its "
         "drop-down; every drop-down then blank\n", picked);
  return 0;
}

/* Tools > HP-41 Modules opens at once. Nothing is listed
   until a drop-down opens, so the open reads no module list. For the log: the
   time from the command to the window shown and painted, the first time and
   opened again; then what one modules_refresh, one modules_fill (its headers
   cached by then) and reading every bundled module's header from the files
   cost here. Before the fix each drop-down read all 63 for each of the four
   ports, twice an open. */
static double elapsed_ms(LARGE_INTEGER from, LARGE_INTEGER to, LARGE_INTEGER frequency) {
  return (double)(to.QuadPart - from.QuadPart) * 1000.0 / (double)frequency.QuadPart;
}
static UINT diagnostic_suggestion(HWND w) {
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  for (int i = 0; i < GetMenuItemCount(overlay_menu); i++) {
    char label[80];
    if (GetMenuStringA(overlay_menu, (UINT)i, label, sizeof label, MF_BYPOSITION) &&
        !strcmp(label, "Diagnostic Module"))
      return GetMenuItemID(overlay_menu, i);
  }
  return 0;
}
static int modules_open(HWND w) {
  require(np_capabilities(app) & NP_CAP_HP41, "an HP-41 is open");
  const int commands[] = {MODULE_REMOVE, HP75_MODULES, HP75_HPIL};
  HWND *windows[] = {&module_window, &hp75_module_window, &hp75_hpil_window};
  for (int i=0;i<3;++i) {
    if (i==1) require(load(w,"build/all-calculators/75c-adaptive/75c.kml"), "open HP-75");
    SendMessage(w,WM_COMMAND,commands[i],0);
    HWND tool = *windows[i], first = GetFocus();
    require(IsChild(tool,first) && (GetWindowLong(first,GWL_STYLE)&WS_TABSTOP), "focus starts on a control");
    MSG key = {.hwnd=first,.message=WM_KEYDOWN,.wParam=VK_TAB,.lParam=1};
    require(module_dialog_message(&key) && GetFocus()!=first && IsChild(tool,GetFocus()), "Tab moves to another control");
    key.hwnd=GetFocus(); key.wParam=VK_ESCAPE;
    require(module_dialog_message(&key) && !IsWindow(tool), "Esc closes the tool");
  }
  require(load(w,"build/all-calculators/41cv-adaptive/41cv.kml"), "back to HP-41");
  LARGE_INTEGER frequency, started, ended;
  QueryPerformanceFrequency(&frequency);
  double first = 0, again = 0;
  for (int i = 0; i < 6; i++) {
    QueryPerformanceCounter(&started);
    SendMessage(w, WM_COMMAND, MODULE_REMOVE, 0);
    require(IsWindow(module_window), "HP-41 Modules window opened");
    RedrawWindow(module_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    QueryPerformanceCounter(&ended);
    double ms = elapsed_ms(started, ended, frequency);
    if (!i) first = ms;
    else if (!again || ms < again) again = ms;
    SendMessage(module_window, WM_COMMAND, MW_CLOSE, 0);
    require(!IsWindow(module_window), "HP-41 Modules window closed");
  }
  SendMessage(w, WM_COMMAND, MODULE_REMOVE, 0);
  require(IsWindow(module_window), "HP-41 Modules window opened");
  HWND note = GetDlgItem(module_window, MW_CARD_TEXT);
  char sentence[256];
  require(note && GetWindowTextA(note, sentence, sizeof sentence) &&
          !strcmp(sentence, "Tools > Read Card and Write Card need no module. Plug the 82104A Card Reader into port 4 "
                            "to use its own functions and to load and translate HP-67/97 programs."),
          "the card reader note contains the full loading and translation sentence");
  RECT box;
  require(GetClientRect(note, &box), "card reader note bounds");
  RECT text = box;
  HDC dc = GetDC(note);
  require(dc != NULL, "card reader note drawing context");
  HGDIOBJ font = SelectObject(dc, (HFONT)SendMessage(note, WM_GETFONT, 0, 0));
  DrawTextA(dc, sentence, -1, &text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
  SelectObject(dc, font);
  ReleaseDC(note, dc);
  require(text.right <= box.right && text.bottom <= box.bottom, "the card reader note fits its control");
  printf("Card reader sentence fits: %ld x %ld pixels in %ld x %ld pixels. %s\n",
         text.right, text.bottom, box.right, box.bottom, sentence);
  QueryPerformanceCounter(&started);
  modules_refresh(module_window);
  QueryPerformanceCounter(&ended);
  double refresh = elapsed_ms(started, ended, frequency);
  char path[4096];
  np_port_module header;
  unsigned reads = 0;
  QueryPerformanceCounter(&started);
  for (unsigned i = 0; i < np_standard_module_count; i++) {
    modules_path(&np_standard_modules[i], path, sizeof path);
    reads += np_port_module_read(path, &header);
  }
  QueryPerformanceCounter(&ended);
  double headers = elapsed_ms(started, ended, frequency);
  printf("HP-41 Modules open: first %.2f ms, again (best of 5) %.2f ms; modules_refresh %.2f ms; "
         "%u bundled module header reads %.2f ms\n",
         first, again, refresh, reads, headers);
  /* Nothing is listed until a drop-down opens, so the open reads no module
     list; opened, the list is there. */
  for (int port = 1; port <= 4; port++)
    require(module_choices(port) == 2, "a drop-down holds only Browse Modules... and From file... until its list opens");
  QueryPerformanceCounter(&started);
  modules_fill(module_window, 3);
  QueryPerformanceCounter(&ended);
  require(module_choices(3) > 2, "a drop-down lists the modules once its list opens");
  { HWND combo = GetDlgItem(module_window, MW_CHOICE + 3);
    LRESULT count = SendMessageA(combo, CB_GETCOUNT, 0, 0);
    char first[96] = "", last[96] = "";
    combo_text(combo, 1, first, sizeof first);
    combo_text(combo, count - 2, last, sizeof last);
    printf("HP-41 Modules: port 3's drop-down holds %ld modules, from \"%s\" to \"%s\"\n", (long)count - 2, first, last); }
  /* The window, and with port 3's list dropped down (a popup of its own, so
     from the screen, once its messages have let it paint): evidence.
 */
  RedrawWindow(module_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW);
  save_screen("win-modules", module_window, 0);
  SendMessageA(GetDlgItem(module_window, MW_CHOICE + 3), CB_SHOWDROPDOWN, TRUE, 0);
  for (int i = 0; i < 20; i++) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    Sleep(10);
  }
  save_screen("win-modules-list", module_window, 320);
  SendMessageA(GetDlgItem(module_window, MW_CHOICE + 3), CB_SHOWDROPDOWN, FALSE, 0);
  SendMessage(module_window, WM_COMMAND, MW_CLOSE, 0);

  char why[512];
  require(np_overlay_library_open("nui/overlays/overlays.xml", why, sizeof why), why);
  require(!diagnostic_suggestion(w), "no top-level Diagnostic suggestion before installation");
  require(np_module_install(app, "roms/41-modules/SERVICE.MOD", 1, why, sizeof why), why);
  UINT id = diagnostic_suggestion(w);
  require(id >= OVERLAY_MODULE && id < OVERLAY_MODULE + OVERLAY_MODULE_MAX,
          "View > Overlay lists Diagnostic Module at its top level with the HP Service Module installed");
  SendMessage(w, WM_COMMAND, id, 0);
  require(np_overlay_shown(app) && !strcmp(np_overlay_name(np_overlay_shown(app)), "Diagnostic Module"),
          "the suggested menu item applies the Diagnostic overlay");
  int width, height;
  uint32_t *pixels = client_pixels(w, &width, &height);
  require(pixels != NULL, "the calculator renders with the Diagnostic overlay");
  save_review_bitmap("win-diagnostic-overlay", pixels, width, height);
  free(pixels);
  require(np_module_remove(app, 1) && !diagnostic_suggestion(w),
          "unplugging the HP Service Module removes its top-level suggestion");
  puts("Diagnostic Module appears in View > Overlay only while the HP Service Module is installed, and the menu item applies it.");
  return 0;
}

/* The port drop-downs list HP's modules, the third-party
   module in the port and the recent ones; "Browse Modules..." (first)
   opens the HP-41 Modules Browser, whose Select puts the module in the
   drop-down; Load plugs it in and the calculator runs it. */
static void pump(int rounds) {
  for (int i = 0; i < rounds; i++) {
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    Sleep(10);
  }
}
static LRESULT combo_find(HWND combo, LPARAM data) {
  LRESULT count = SendMessageA(combo, CB_GETCOUNT, 0, 0);
  for (LRESULT k = 0; k < count; k++) if (SendMessageA(combo, CB_GETITEMDATA, (WPARAM)k, 0) == data) return k;
  return -1;
}
static int idx_of(const char *file) {
  for (unsigned i = 0; i < np_standard_module_count; i++) if (!strcmp(np_standard_modules[i].file, file)) return (int)i;
  require(0, "bundled module");
  return -1;
}
static int browser_rows(void) { return ListView_GetItemCount(GetDlgItem(module_browser_window, BR_LIST)); }
static void browser_filter_set(int which) {
  SendDlgItemMessageW(module_browser_window, BR_FILTER, CB_SETCURSEL, (WPARAM)which, 0);
  SendMessageW(module_browser_window, WM_COMMAND, MAKEWPARAM(BR_FILTER, CBN_SELCHANGE),
               (LPARAM)GetDlgItem(module_browser_window, BR_FILTER));
}
static void browser_pick_index(int want) {
  HWND list = GetDlgItem(module_browser_window, BR_LIST);
  for (int row = 0; row < ListView_GetItemCount(list); row++) {
    LVITEMW item = {0}; item.mask = LVIF_PARAM; item.iItem = row;
    if (ListView_GetItem(list, &item) && item.lParam == want) {
      ListView_SetItemState(list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
      return;
    }
  }
  require(0, "the module is listed in the browser");
}
static void browser_pick(const char *file) { browser_pick_index(idx_of(file)); }
/* Browse Modules... picked in the open list: the browser opens once the
   list has closed, and the drop-down is blank again. */
static void open_more(int port) {
  open_choices(port);
  HWND combo = GetDlgItem(module_window, MW_CHOICE + port);
  require_fixed_entries(combo);
  SendMessageA(combo, CB_SETCURSEL, 0, 0);
  SendMessage(module_window, WM_COMMAND, MAKEWPARAM(MW_CHOICE + port, CBN_SELCHANGE), (LPARAM)combo);
  SendMessage(module_window, WM_COMMAND, MAKEWPARAM(MW_CHOICE + port, CBN_CLOSEUP), (LPARAM)combo);
  pump(5);
  require(not_blank(module_window, port) == 0, "the drop-down is blank again");
  require(IsWindow(module_browser_window), "the HP-41 Modules Browser opened");
}
static int module_browser_case(HWND w) {
  require(np_capabilities(app) & NP_CAP_HP41, "an HP-41 is open");
  SendMessage(w, WM_COMMAND, MODULE_REMOVE, 0);
  require(IsWindow(module_window), "HP-41 Modules window opened");
  /* No recents yet: Browse Modules..., HP's modules only, From file... */
  open_choices(3);
  HWND combo = GetDlgItem(module_window, MW_CHOICE + 3);
  LRESULT count = SendMessageA(combo, CB_GETCOUNT, 0, 0);
  for (LRESULT k = 1; k < count - 1; k++) {
    LRESULT data = SendMessageA(combo, CB_GETITEMDATA, (WPARAM)k, 0);
    require(data >= 0 && np_module_infos[data].hp, "only HP's modules until a third-party one is used");
  }
  printf("Port 3 before: %ld HP modules, no third-party module\n", (long)count - 2);
  /* Arrowing through the closed drop-down onto Browse Modules... (no list
     open, no close-up) does not open the browser; Load does. */
  SendMessageA(combo, CB_SETCURSEL, 0, 0);
  SendMessage(module_window, WM_COMMAND, MAKEWPARAM(MW_CHOICE + 3, CBN_SELCHANGE), (LPARAM)combo);
  pump(3);
  require(!IsWindow(module_browser_window), "passing over Browse Modules... with the list closed opens nothing");
  SendMessage(module_window, WM_COMMAND, MW_LOAD + 3, 0);
  require(IsWindow(module_browser_window), "Load on Browse Modules... opens the browser");
  SendMessage(module_browser_window, WM_COMMAND, BR_CANCEL, 0);
  pump(2);
  require(!IsWindow(module_browser_window) && IsWindowEnabled(module_window), "Cancel closes it");
  /* The browser: third-party modules first; the filter shows HP's or all. */
  open_more(3);
  require(!IsWindowEnabled(module_window), "the Modules window waits while the browser is open");
  int third = browser_rows();
  browser_filter_set(1); int hp = browser_rows();
  browser_filter_set(2); int all = browser_rows();
  printf("Browser rows: third party %d, HP %d, all %d\n", third, hp, all);
  require(hp == 33 && third == all - hp && all == (int)np_module_info_count && all == (int)np_standard_module_count,
          "the filter shows third-party, HP and all modules: every one is bundled");
  SetDlgItemTextW(module_browser_window, BR_SEARCH, L"zenrom");
  int found = browser_rows();
  SetDlgItemTextW(module_browser_window, BR_SEARCH, L"");
  require(found >= 1 && found < all && browser_rows() == all, "the search narrows the list");
  browser_filter_set(0);
  browser_pick("CCD.MOD");
  WCHAR wide[4096]; char details[4096];
  GetDlgItemTextW(module_browser_window, BR_DETAILS, wide, 4096);
  WideCharToMultiByte(CP_UTF8, 0, wide, -1, details, sizeof details, NULL, NULL);
  require(strstr(details, "CCD (third party)") && strstr(details, "W&W") && strstr(details, "Overlay: ") &&
          strstr(details, "https://literature.hpcalc.org/items/1187"), "the details say all that is known");
  require(IsWindowEnabled(GetDlgItem(module_browser_window, BR_MANUAL)), "a module with a manual can open it");
  SendMessage(module_browser_window, WM_COMMAND, BR_MANUAL, 0);
  require(shell_opens == 1 && !wcscmp(shell_opened, L"https://literature.hpcalc.org/items/1187"),
          "the manual button opens the manual's page");
  WCHAR button[64];
  GetDlgItemTextW(module_browser_window, BR_MANUAL, button, 64);
  require(!wcscmp(button, L"Open manual (literature.hpcalc.org)"), "the button names literature.hpcalc.org");
  RedrawWindow(module_browser_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  save_screen("win-module-browser", module_browser_window, 0);
  /* a manual only hp41.org has: the module's page there */
  browser_pick("FORTH.MOD");
  GetDlgItemTextW(module_browser_window, BR_MANUAL, button, 64);
  SendMessage(module_browser_window, WM_COMMAND, BR_MANUAL, 0);
  require(!wcscmp(button, L"Open manual (hp41.org)") && shell_opens == 2 &&
          !wcscmp(shell_opened, L"http://www.hp41.org/LibView.cfm?Command=View&ItemID=637"),
          "a manual on hp41.org opens the module's page there");
  RedrawWindow(module_browser_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  save_screen("win-module-browser-hp41org", module_browser_window, 0);
  browser_pick("CONTOUR.MOD");     /* a manual on systemyde.com */
  GetDlgItemTextW(module_browser_window, BR_MANUAL, button, 64);
  require(!wcscmp(button, L"Open manual (systemyde.com)"), "the button names the manual's site");
  RedrawWindow(module_browser_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  save_screen("win-module-browser-systemyde", module_browser_window, 0);
  browser_pick("FUNSTUFF.MOD");
  require(!IsWindowEnabled(GetDlgItem(module_browser_window, BR_MANUAL)), "no manual, no button");
  /* The modules of hp41.org's list left out because they need hardware
     (roms/41-modules/not-bundled.tsv) are not listed at all. */
  SetDlgItemTextW(module_browser_window, BR_SEARCH, L"Zeprom");   /* Assembler 3 (ZEPROM) only, not Zeprom itself */
  {HWND list = GetDlgItem(module_browser_window, BR_LIST); WCHAR name[96];
   for (int row = 0; row < browser_rows(); row++) {
     ListView_GetItemText(list, row, 0, name, 96);
     require(wcscmp(name, L"Zeprom") != 0, "Zeprom (it needs an EPROM programmer) is not listed");
   }}
  SetDlgItemTextW(module_browser_window, BR_SEARCH, L"");
  for (unsigned i = 0; i < np_module_info_count; i++)
    require(np_module_infos[i].available && strcmp(np_module_infos[i].name, "CLUTILS"), "only bundled modules are listed");
  /* The splitter between the list and the details: dragged 120 pixels up,
     the list is shorter and the details taller; it is remembered. */
  require(GetWindowLongW(module_browser_window, GWL_STYLE) & WS_CLIPCHILDREN,
          "the browser clips its children, so a resize does not paint over them (the flicker)");
  RECT list_rect, details_rect;
  GetWindowRect(GetDlgItem(module_browser_window, BR_LIST), &list_rect);
  MapWindowPoints(NULL, module_browser_window, (POINT *)&list_rect, 2);
  int gap_y = list_rect.bottom + 4, list_height = list_rect.bottom - list_rect.top;
  SendMessageW(module_browser_window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(300, gap_y));
  SendMessageW(module_browser_window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(300, gap_y - 120));
  SendMessageW(module_browser_window, WM_LBUTTONUP, 0, MAKELPARAM(300, gap_y - 120));
  GetWindowRect(GetDlgItem(module_browser_window, BR_LIST), &list_rect);
  GetWindowRect(GetDlgItem(module_browser_window, BR_DETAILS), &details_rect);
  int dragged = list_rect.bottom - list_rect.top;
  {char detail[200]; snprintf(detail, sizeof detail, "the splitter moves: list %d -> %d pixels, saved %d (%lu)",
                              list_height, dragged, review_browser_split_saved, (unsigned long)review_browser_split);
   require(abs(dragged - (list_height - 120)) <= 2 && details_rect.top - list_rect.bottom == 8 &&
           review_browser_split_saved && review_browser_split > 50 && review_browser_split < 550, detail);}
  printf("Splitter: list %d -> %d pixels, ModuleBrowserSplit %lu\n", list_height, dragged,
         (unsigned long)review_browser_split);
  browser_pick("CCD.MOD");
  /* Select: CCD is picked in port 3's drop-down and is the most recent. */
  SendMessage(module_browser_window, WM_COMMAND, BR_SELECT, 0);
  pump(2);
  require(!IsWindow(module_browser_window) && IsWindowEnabled(module_window), "Select closes the browser");
  char text[96];
  combo_text(combo, SendMessageA(combo, CB_GETCURSEL, 0, 0), text, sizeof text);
  require(!strcmp(text, "CCD"), "Select puts the module in the drop-down, picked");
  require(review_recent_modules_saved && !strcmp(review_recent_modules, "CCD.MOD\n"), "CCD is the recent module");
  /* Load runs it: the calculator is on with CCD in port 3. */
  SendMessage(module_window, WM_COMMAND, MW_LOAD + 3, 0);
  char label[96] = "";
  GetDlgItemTextA(module_window, MW_LABEL + 3, label, sizeof label);
  require(!strcmp(label, "CCD"), "CCD is in port 3");
  /* Port 3 is pages C and D: CCD's function tables (XROM 9 and 11) are there
     (tests/hp41_module_run.c runs functions of modules loaded this way). */
  rom_word_t c = 0, d = 0;
  require(sim_read_rom(app->sim, 0, 0xc000, &c) && sim_read_rom(app->sim, 0, 0xd000, &d) && c == 9 && d == 11,
          "CCD's pages are in port 3");
  /* Cancel changes nothing. Opened again, the browser keeps the splitter where it was dragged. */
  open_more(1);
  GetWindowRect(GetDlgItem(module_browser_window, BR_LIST), &list_rect);
  require(list_rect.bottom - list_rect.top == dragged, "the splitter is remembered");
  browser_pick("HEPAX.MOD");
  SendMessage(module_browser_window, WM_COMMAND, BR_CANCEL, 0);
  require(!IsWindow(module_browser_window) && not_blank(module_window, 1) == 0 &&
          !strcmp(review_recent_modules, "CCD.MOD\n"), "Cancel closes the browser and changes nothing");
  /* Port 3 lists the CCD it holds; port 1 lists CCD as a recent module.
     Picking PPC in port 1 makes it the most recent. */
  open_choices(3);
  require(combo_find(combo, idx_of("CCD.MOD")) > 0, "the third-party module in the port is listed");
  open_more(1);
  browser_pick("PPC.MOD");
  SendMessage(module_browser_window, WM_COMMAND, BR_SELECT, 0);
  require(!strcmp(review_recent_modules, "PPC.MOD\nCCD.MOD\n"), "the newest pick is the most recent");
  open_choices(1);
  HWND one = GetDlgItem(module_window, MW_CHOICE + 1);
  LRESULT ppc = combo_find(one, idx_of("PPC.MOD")), ccd = combo_find(one, idx_of("CCD.MOD"));
  /* CCD is recent too, but it is in port 3 and no module goes in twice: the
     port rules leave it out of port 1's list (tests/hp41_module_browser.c
     checks the order of several recent modules). */
  require(ppc > 0 && ppc == SendMessageA(one, CB_GETCOUNT, 0, 0) - 2 && ccd < 0,
          "the recent module follows HP's; one already plugged in elsewhere is left out");
  RedrawWindow(module_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  pump(5);
  save_screen("win-module-ports", module_window, 0);
  SendMessageA(one, CB_SHOWDROPDOWN, TRUE, 0);
  pump(20);
  save_screen("win-module-dropdown", module_window, 320);
  SendMessageA(one, CB_SHOWDROPDOWN, FALSE, 0);
  printf("HP-41 Modules Browser: Select, Load, Cancel and the recents work; port 1 lists PPC after HP's modules, not CCD (in port 3)\n");
  return 0;
}

/* On Windows: the printer paper keeps its contents
   when a module is plugged in through the HP-41 Modules window, and the
   Printer Paper window goes on showing it. The tape is paper_wheel's
   fixture; tests/hp41_module_paper.c prints it with the 82143A. */
static int paper_kept(HWND w) {
  require(np_capabilities(app) & NP_CAP_HP41, "an HP-41 is open");
  if (!app->paper) app->paper = calloc(NP_PAPER_LINES, NP_PAPER_WIDTH);
  require(app->paper != NULL, "paper fixture");
  static uint8_t tape[NP_PAPER_LINES * NP_PAPER_WIDTH];
  app->paper_lines = 60;
  for (unsigned line = 0; line < app->paper_lines; line++) {
    uint8_t *row = app->paper + line * NP_PAPER_WIDTH;
    for (int x = 0; x < NP_PAPER_WIDTH; x++)
      row[x] = x % 7 < 5 ? (uint8_t)(0x40 | (0x1f & (x * (line + 3)))) : 0;
  }
  unsigned lines = app->paper_lines;
  memcpy(tape, app->paper, (size_t)lines * NP_PAPER_WIDTH);
  app->paper_revision++;
  SendMessage(w, WM_COMMAND, PAPER, 0);
  require(IsWindow(paper_window), "printer window opened");
  SendMessage(w, WM_COMMAND, MODULE_REMOVE, 0);
  require(IsWindow(module_window), "HP-41 Modules window opened");
  /* Plug port 2's first module, as the user picks it from the drop-down. */
  np_app *opened = app;
  open_choices(2);
  HWND combo = GetDlgItem(module_window, MW_CHOICE + 2);
  char picked[96] = "", label[96] = "";
  combo_text(combo, 1, picked, sizeof picked);
  SendMessageA(combo, CB_SETCURSEL, 1, 0);
  SendMessage(module_window, WM_COMMAND, MW_LOAD + 2, 0);
  GetDlgItemTextA(module_window, MW_LABEL + 2, label, sizeof label);
  require(!strcmp(label, picked), "the picked module is in port 2");
  SendMessage(module_window, WM_COMMAND, MW_CLOSE, 0);
  require(!IsWindow(module_window), "HP-41 Modules window closed");
  require(app == opened && app->paper_lines == lines &&
              !memcmp(app->paper, tape, (size_t)lines * NP_PAPER_WIDTH),
          "the printer paper keeps its contents when a module is plugged in");
  int width = 0, height = 0;
  uint32_t *pixels = client_pixels(paper_window, &width, &height);
  require(pixels != NULL, "paper pixels");
  int ink = 0;
  for (size_t i = 0; i < (size_t)width * height; i++) if (!(pixels[i] & 0xffffff)) ink++;
  require(ink > 0, "the Printer Paper window still shows the tape");
  save_review_bitmap("win-paper-kept", pixels, width, height);
  printf("Printer paper with \"%s\" plugged into port 2: %u lines kept, %d ink pixels of %d in the window\n",
         picked, lines, ink, width * height);
  free(pixels);
  SendMessage(paper_window, WM_CLOSE, 0, 0);
  return 0;
}

/* Printed paper that cannot be written: said once, and tried again when something is printed or the calculator is closed. */
static void paper_print(unsigned lines) {
  app->paper_lines = lines;
  memset(app->paper, 0x15, (size_t)lines * NP_PAPER_WIDTH);
  app->paper_revision++;
}
static void paper_pass(HWND w, unsigned ms) {
  ULONGLONG end = GetTickCount64() + ms;
  while (GetTickCount64() < end) { SendMessage(w, WM_TIMER, 1, 0); Sleep(20); }
}
static long long paper_size(const char *path) {
  WIN32_FILE_ATTRIBUTE_DATA found;
  return GetFileAttributesExA(path, GetFileExInfoStandard, &found) ? (long long)found.nFileSizeLow : -1;
}
static VOID CALLBACK paper_message_timer(HWND h, UINT msg, UINT_PTR id, DWORD now) {
  (void)h; (void)msg; (void)now;
  HWND box = FindWindowA("#32770", "Printer Paper");
  if (!box) return;
  KillTimer(NULL, id);
  save_screen("win-paper-message", box, 0);
  PostMessageA(box, WM_COMMAND, IDOK, 0);
}
static int paper_message_shown(HWND w, const char *text, const char *title, UINT flags) {
  int (WINAPI *real)(HWND, LPCSTR, LPCSTR, UINT) = NULL;
  FARPROC found = GetProcAddress(GetModuleHandleA("user32.dll"), "MessageBoxA");
  memcpy(&real, &found, sizeof real);
  SetTimer(NULL, 0, 400, paper_message_timer);
  return real(w, text, title, flags);
}
static int paper_folder(HWND w) {
  char path[4096], folder[4096];
  require(app->paper && paper_keep_path(app, path, sizeof path), "the HP-97 has paper and a folder for it");
  snprintf(folder, sizeof folder, "%s", path);
  *strrchr(folder, '\\') = 0;
  paper_print(2);
  require(autosave_save(w, false) && paper_size(path) == 2 * NP_PAPER_WIDTH, "the recovery save keeps the last print without waiting for the timer");
  for (int round = 0; round < 2; round++) {
    DeleteFileA(path);
    require(RemoveDirectoryA(folder), "remove the paper's folder");
    HANDLE block = CreateFileA(folder, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL); /* a file where the folder belongs */
    require(block != INVALID_HANDLE_VALUE, "block the paper's folder");
    CloseHandle(block);
    paper_messages = 0;
    paper_print(6 + round);
    paper_pass(w, 5200);
    printf("round %d: %d messages\n", round, paper_messages);
    require(paper_messages == 1, "said once");
    require(app->paper_lines == 6u + round, "the paper stays in the window");
    require(DeleteFileA(folder), "free the paper's folder");
    paper_pass(w, 4800);
    require(paper_size(path) == -1, "not tried again while nothing is printed");
    if (round) paper_keep(app); /* as the calculator closes */
    else { paper_print(8); paper_pass(w, 2800); }
    require(paper_size(path) == (round ? 7 : 8) * NP_PAPER_WIDTH, "written by the next print, and as the calculator closes");
  }
  require(paper_messages == 1, "nothing more is said");
  /* A companion opened before the first window's last print. */
  np_claim_release(keeper);
  keeper = NULL;
  companion = true;
  np_paper_clear(app);
  paper_saved_revision = paper_kept_revision = app->paper_revision;
  keeper_timer(keeper_retry + 5001);
  require(!companion && paper_keep(app) && app->paper_lines == 7 && app->paper[0] == 0x15 &&
          paper_size(path) == 7 * NP_PAPER_WIDTH, "an idle companion keeps the last printout");
  np_claim_release(keeper);
  keeper = NULL;
  companion = true;
  paper_print(9);
  keeper_timer(keeper_retry + 5001);
  require(!companion && paper_keep(app) && paper_size(path) == 9 * NP_PAPER_WIDTH,
          "the companion's own printout becomes the current roll");
  char pattern[4096];
  snprintf(pattern, sizeof pattern, "%s\\97-other-window-*.paper", folder);
  WIN32_FIND_DATAA found;
  HANDLE match = FindFirstFileA(pattern, &found);
  require(match != INVALID_HANDLE_VALUE && found.nFileSizeLow == 7 * NP_PAPER_WIDTH,
          "both windows printed, the first roll is still beside the second");
  FindClose(match);
  return 0;
}

/* Closing the window or changing the calculator while the paper cannot be written: a question before anything happens. */
static char asked_folder[4096];
static int asked_answers[4], asked_next, asked_count; /* 0: Escape; with IDRETRY the folder is free again */
static HWND asked_box;
static VOID CALLBACK paper_question_timer(HWND h, UINT msg, UINT_PTR id, DWORD now) {
  (void)h; (void)msg; (void)id; (void)now;
  HWND box = FindWindowA("#32770", "Printer Paper");
  if (!box || !GetDlgItem(box, IDNO)) { asked_box = NULL; return; }
  if (box == asked_box) return;
  asked_box = box;
  int answer = asked_next < 4 ? asked_answers[asked_next++] : IDCANCEL;
  if (!asked_count++) {
    char label[80];
    static const struct { int id; const char *label; } buttons[] = {{IDRETRY, "Try Again"}, {IDYES, "Save As..."}, {IDNO, "Continue Without Paper"}, {IDCANCEL, "Cancel"}};
    for (int i = 0; i < 4; i++) {
      GetDlgItemTextA(box, buttons[i].id, label, sizeof label);
      require(!strcmp(label, buttons[i].label), "the question's buttons");
    }
    require(LOWORD(SendMessageA(box, DM_GETDEFID, 0, 0)) == IDCANCEL, "Cancel is the default");
    require(GetFocus() == GetDlgItem(box, IDCANCEL), "Cancel has the focus");
    save_screen("win-paper-question", box, 0);
  }
  if (answer == IDRETRY) require(DeleteFileA(asked_folder), "free the paper's folder");
  if (answer) PostMessageA(box, WM_COMMAND, MAKEWPARAM(answer, BN_CLICKED), (LPARAM)GetDlgItem(box, answer));
  else PostMessageA(GetDlgItem(box, IDCANCEL), WM_KEYDOWN, VK_ESCAPE, 1);
}
static void paper_block(void) {
  RemoveDirectoryA(asked_folder);
  HANDLE block = CreateFileA(asked_folder, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
  require(block != INVALID_HANDLE_VALUE, "block the paper's folder");
  CloseHandle(block);
}
static void paper_answers(int first, int second) {
  asked_answers[0] = first; asked_answers[1] = second; asked_answers[2] = asked_answers[3] = IDCANCEL;
  asked_next = asked_count = 0;
}
static int paper_question(HWND w) {
  static const char *const p35 = "build/all-calculators/35/35.kml", *const p97 = "build/all-calculators/97/97.kml";
  char path[4096];
  require(app->paper && paper_keep_path(app, path, sizeof path), "the HP-97 has paper and a folder for it");
  snprintf(asked_folder, sizeof asked_folder, "%s", path);
  *strrchr(asked_folder, '\\') = 0;
  snprintf(export_path, sizeof export_path, "%.200s-elsewhere.png", asked_folder);
  SetTimer(NULL, 0, 30, paper_question_timer);
  paper_block();
  paper_answers(IDCANCEL, IDCANCEL);
  np_app *first = app;
  require(load(w, p35) && !asked_count, "nothing printed, no question");
  require(load(w, p97), "the HP-97 again");
  first = app;
  paper_print(6);
  for (int i = 0; i < 2; i++) {
    paper_answers(i ? 0 : IDCANCEL, IDCANCEL);
    require(!load(w, p35) && app == first && app->paper_lines == 6 && asked_count == 1, i ? "Escape stays" : "Cancel stays");
    paper_answers(i ? 0 : IDCANCEL, IDCANCEL);
    SendMessage(w, WM_CLOSE, 0, 0);
    require(IsWindow(w) && app == first && asked_count == 1, i ? "Escape keeps the window" : "Cancel keeps the window");
    require(!main_timer_active, "the timer can run again after a cancelled close");
  }
  paper_answers(IDCANCEL, IDCANCEL);
  SendMessage(w, WM_QUERYENDSESSION, 0, 0);
  SendMessage(w, WM_ENDSESSION, TRUE, 0);
  require(!asked_count && app == first, "no question at the end of the session");
  paper_answers(IDRETRY, IDCANCEL);
  require(load(w, p35) && asked_count == 1 && paper_size(path) == 6 * NP_PAPER_WIDTH, "Try Again writes it");
  require(load(w, p97) && app->paper_lines == 6, "the paper is back");
  require(DeleteFileA(path), "remove the paper");
  paper_block();
  paper_print(7);
  paper_answers(IDYES, IDCANCEL);
  bool gone = load(w, p35);
  char png[8] = "";
  FILE *f = fopen(export_path, "rb");
  size_t got = f ? fread(png, 1, sizeof png, f) : 0;
  if (f) fclose(f);
  printf("Save As: changed %d, %d questions, %lld bytes\n", gone, asked_count, paper_size(export_path));
  require(gone && asked_count == 1 && got == 8 && !memcmp(png, "\x89PNG", 4), "Save As writes it elsewhere");
  require(load(w, p97), "the HP-97 again");
  paper_print(8);
  paper_answers(IDNO, IDCANCEL);
  require(load(w, p35) && asked_count == 1, "Continue Without Paper goes on");
  require(load(w, p97) && DeleteFileA(asked_folder), "free the paper's folder");
  paper_print(9);
  paper_answers(IDCANCEL, IDCANCEL);
  SendMessage(w, WM_CLOSE, 0, 0);
  require(!IsWindow(w) && !asked_count && paper_size(path) == 9 * NP_PAPER_WIDTH, "closing the window writes it at once");
  puts("PASS the question about the paper");
  return 0;
}

/* Closing the window after a change, with Auto Save On Exit off: Save, Don't Save or Cancel. */
static int close_answer, close_asked;   /* 0: Escape */
static char close_text[512];
static HWND close_box;
static const char *replace_while_asking;
static VOID CALLBACK close_question_timer(HWND h, UINT msg, UINT_PTR id, DWORD now) {
  (void)h; (void)msg; (void)id; (void)now;
  HWND box = FindWindowA("#32770", "Save Changes");
  if (!box || !GetDlgItem(box, IDNO)) { close_box = NULL; return; }
  if (box == close_box) return;
  close_box = box;
  if (replace_while_asking) {
    HANDLE f = CreateFileA(replace_while_asking, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    FILETIME time;
    DWORD n;
    require(f != INVALID_HANDLE_VALUE && GetFileTime(f,NULL,NULL,&time) &&
            WriteFile(f,"!",1,&n,NULL) && n == 1 && SetFileTime(f,NULL,NULL,&time) && CloseHandle(f),
            "another writer changes the state without changing its size or date");
    replace_while_asking = NULL;
  }
  if (!close_asked++) {
    static const struct { int id; const char *label; } buttons[] = {{IDYES, "Save..."}, {IDNO, "Don't Save"}, {IDCANCEL, "Cancel"}};
    char label[80];
    for (int i = 0; i < 3; i++) {
      GetDlgItemTextA(box, buttons[i].id, label, sizeof label);
      require(!strcmp(label, buttons[i].label), "the question's buttons");
    }
    require(LOWORD(SendMessageA(box, DM_GETDEFID, 0, 0)) == IDYES && GetFocus() == GetDlgItem(box, IDYES), "Save is the default");
    require(GetDlgItemTextA(box, 0, close_text, sizeof close_text) > 0, "the question's text");
    save_screen(companion ? "win-companion-question" : !strcmp(scenario, "change-question-25") ? "win-change-question" :
                !strcmp(app->kml->model, "25") ? "win-close-question" : app->kml->model, box, 0);
  }
  if (close_answer) PostMessageA(box, WM_COMMAND, MAKEWPARAM(close_answer, BN_CLICKED), (LPARAM)GetDlgItem(box, close_answer));
  else PostMessageA(GetDlgItem(box, IDCANCEL), WM_KEYDOWN, VK_ESCAPE, 1);
}
static int close_with(HWND w, int answer) {
  close_answer = answer;
  close_asked = 0;
  SendMessage(w, WM_CLOSE, 0, 0);
  return close_asked;
}
static void close_run(int frames) {   /* as the window's timer does: one long step is cut short */
  while (frames--) np_tick(app, 0.02);
}
static void close_key(int key) {
  np_key(app, key, true);
  close_run(10);
  np_key(app, key, false);
  close_run(25);
}
#include "running_41.h"
/* Another calculator or a state file in the place of a changed calculator, with Auto Save Files off. */
static bool shows(const char *text) {
  close_run(10);
  printf("the display: [%s], looked for %s\n", np_display_text(app), text);
  return strstr(np_display_text(app), text) != NULL;
}
static int change_question(HWND w) {
  static const char *const p25 = "build/all-calculators/25/25.kml", *const p35 = "build/all-calculators/35/35.kml";
  char folder[MAX_PATH], seven[MAX_PATH + 40], other[MAX_PATH + 40], path[4096];
  require(GetTempPathA(sizeof folder, folder) != 0, "a folder");
  snprintf(seven, sizeof seven, "%.200s\\change-7.nst", folder);
  snprintf(other, sizeof other, "%.200s\\change-35.nst", folder);
  snprintf(export_path, sizeof export_path, "%.200s\\change-74.nst", folder);
  window_settings.flags &= ~(NP_WS_AUTOSAVE | NP_WS_EXIT_SAVE);
  np_app *second = np_open(p35);
  for (int i = 0; second && i < 100; i++) np_tick(second, 0.02);
  require(second && np_state_save(second, other), "a state of the HP-35");
  np_close(second);
  changes_answered = true;
  SetTimer(NULL, 0, 30, close_question_timer);
  close_run(50);   /* it drops a key while it starts */
  close_key('7');
  require(np_state_save(app, seven), "a state of the HP-25");
  close_key('4');
  np_app *mine = app;
  close_answer = IDCANCEL;
  close_asked = 0;
  char bad[MAX_PATH + 40];
  snprintf(bad, sizeof bad, "%.200s\\bad.nst", folder);
  require(np_write_file_atomic(bad, "bad save\n", 9), "write plain text");
  require(!settings_restore_state(w, bad) && app == mine && np_changed(app) && shows("74"), "bad file keeps 74");
  printf("Plain text: %d save questions, %d restore errors\n", close_asked, state_messages);
  int failures = close_asked != 0 || state_messages != 1;
  close_asked = 0;
  require(!load(w, p35) && app == mine && close_asked == 1, "Cancel keeps the calculator");
  require(!settings_restore_state(w, seven) && app == mine && shows("74") && close_asked == 2, "Cancel: its own state is not opened");
  require(!settings_restore_state(w, other) && app == mine && shows("74") && close_asked == 3, "Cancel: a state of the HP-35 is not opened");
  close_answer = IDNO;
  close_asked = 0;
  require(settings_restore_state(w, seven) && shows("7") && !shows("74") && close_asked == 1, "Don't Save opens the state");
  close_key('4');
  close_answer = IDYES;
  close_asked = 0;
  require(settings_restore_state(w, other) && !strcmp(app->kml->model, "35") && close_asked == 1, "Save, then the HP-35: one question");
  close_asked = 0;
  require(load(w, p25) && !close_asked, "nothing changed: no question");
  require(settings_restore_state(w, export_path) && shows("74") && !close_asked, "the saved file holds what was on the display");
  close_key('1');
  require(autosave_path(path, sizeof path), "a place for the save");
  window_settings.flags |= NP_WS_EXIT_SAVE;
  close_answer = IDCANCEL;
  require(!load(w, p35) && close_asked == 1, "Auto Save On Exit saves only at the end: the question is asked");
  window_settings.flags = (window_settings.flags & ~NP_WS_EXIT_SAVE) | NP_WS_AUTOSAVE;
  close_asked = 0;
  companion = true;
  require(!load(w, p35) && close_asked == 1 && shows("741"), "Cancel keeps the second window's changes");
  printf("Second window: %s\n", close_text);
  failures += !strstr(close_text, "another window") || !strstr(close_text, "name") || strstr(close_text, "Auto Save Files");
  companion = false;
  close_asked = 0;
  require(load(w, p35) && !close_asked && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES, "Auto Save Files saves without a question");
  window_settings.flags = (window_settings.flags & ~(NP_WS_AUTOSAVE | NP_WS_KNOWN_FRESH)) | NP_WS_KNOWN_RESUME;
  own_file original, changed, kept;
  require(own_look(path,&original), "the session's save");
  np_set_changed(app,true);
  close_answer = IDNO;
  close_box = NULL;
  replace_while_asking = path;
  const np_known_calculator *item = np_known_find(&known_calculators,"25");
  require(item && known_open(w,item) && !replace_while_asking && shows("741"), "resume the copy made before asking");
  require(own_look(path,&changed) && changed.size == original.size && changed.time == original.time && !own_same(&changed,&original),
          "same size and date as the session file");
  close_key('2');
  require(autosave_save(w,true), "save the resumed calculator");
  char aside[4400];
  autosave_newest(aside,sizeof aside,"kept");
  require(*aside && own_look(aside,&kept) && own_same(&changed,&kept), "keep the replacement byte for byte");
  if (failures) return failures;
  puts("PASS the question when the calculator changes");
  return 0;
}
/* A program that is running when another calculator comes, with Auto Save Files on: the save made for the change is of that moment. */
static int running_change(HWND w) {
  static const char *const p41 = "build/all-calculators/41cv/41cv.kml";
  char path[4096];
  window_settings.flags |= NP_WS_AUTOSAVE;
  require(!strcmp(app->kml->model, "41cv") && autosave_path(path, sizeof path), "the HP-41CV is open");
  close_run(50);   /* it drops a key while it starts */
  require(running_41_start(app), "a program runs on the HP-41CV");
  require(autosave_save(w, false), "a save while it counts");
  close_run(750);
  const double before = running_41_count(app);
  require(load(w, "build/all-calculators/35/35.kml"), "the HP-35 opens");
  const double saved = running_41_saved(np_open(p41), path);
  require(settings_restore_state(w, path) && !strcmp(app->kml->model, "41cv"), "the running HP-41CV comes back");
  const double back = running_41_count(app);
  close_run(150);
  require(running_41_goes_on(before, saved, back, running_41_count(app)), "the running HP-41CV comes back as it was");
  companion = true;
  window_settings.flags |= NP_WS_EXIT_SAVE;
  SendMessage(w, WM_CLOSE, 0, 0);
  require(closing_note_seen == 1 && !IsWindow(w), "the companion saved and closed");
  puts("PASS a running program when the calculator changes");
  return 0;
}
/* The copies of what a calculator held, all of them and those that show the text; `clear` deletes them. */
static int front_copies(const char *kml, const char *text, int *with, bool clear) {
  char folder[4096], pattern[4200];
  WIN32_FIND_DATAA found;
  int count = 0;
  *with = 0;
  require(autosave_path(folder, sizeof folder), "recovery folder");
  *strrchr(folder, '\\') = 0;
  snprintf(pattern, sizeof pattern, "%s\\%s-saved-*.nst", folder, app->kml->model);
  HANDLE find = FindFirstFileA(pattern, &found);
  if (find == INVALID_HANDLE_VALUE) return 0;
  do {
    char path[4400];
    snprintf(path, sizeof path, "%s\\%s", folder, found.cFileName);
    if (clear) { DeleteFileA(path); continue; }
    np_app *a = np_open(kml);
    if (a && np_state_restore(a, path) && strstr(np_display_text(a), text)) ++*with;
    if (a) np_close(a);
    count++;
  } while (FindNextFileA(find, &found));
  FindClose(find);
  return count;
}
/* The files of the HP-25 in the recovery folder that show the text; `clear` deletes all of them. */
static int files_with(const char *kml, const char *text, bool clear) {
  char folder[4096], pattern[4200];
  WIN32_FIND_DATAA found;
  int count = 0;
  require(autosave_path(folder, sizeof folder), "recovery folder");
  *strrchr(folder, '\\') = 0;
  snprintf(pattern, sizeof pattern, "%s\\*25*.nst", folder);
  HANDLE find = FindFirstFileA(pattern, &found);
  if (find == INVALID_HANDLE_VALUE) return 0;
  do {
    char path[4400];
    snprintf(path, sizeof path, "%s\\%s", folder, found.cFileName);
    if (clear) { DeleteFileA(path); continue; }
    np_app *a = np_open(kml);
    if (a && np_state_restore(a, path) && strstr(np_display_text(a), text)) count++;
    if (a) np_close(a);
  } while (FindNextFileA(find, &found));
  FindClose(find);
  return count;
}
/* A state file for the calculator in front: what it held stays in a copy. */
static int state_front(HWND w) {
  static const char *const p25 = "build/all-calculators/25/25.kml", *const p35 = "build/all-calculators/35/35.kml";
  static const struct { unsigned flags; const char *name; } modes[] = {
    {NP_WS_AUTOSAVE, "Auto Save Files"}, {NP_WS_AUTOSAVE | NP_WS_EXIT_SAVE, "both"}, {0, "neither, Don't Save"}};
  char folder[MAX_PATH], other[MAX_PATH + 40], own[4096], path[4400], kept[4400];
  int failures = 0, with;
  require(GetTempPathA(sizeof folder, folder) != 0, "a folder");
  snprintf(other, sizeof other, "%.200s\\front-123.nst", folder);
  changes_answered = true;
  SetTimer(NULL, 0, 30, close_question_timer);
  close_answer = IDNO;
  window_settings.flags &= ~(NP_WS_AUTOSAVE | NP_WS_EXIT_SAVE);
  close_run(50);
  close_key('1'); close_key('2'); close_key('3');
  require(shows("123") && np_state_save(app, other), "a state with 123");
  for (unsigned m = 0; m < 3; m++) {
    window_settings.flags = (window_settings.flags & ~(NP_WS_AUTOSAVE | NP_WS_EXIT_SAVE)) | modes[m].flags;
    np_set_saved(app);
    require(load(w, p35) && autosave_path(own, sizeof own), "the HP-35");
    require(load(w, p25) && autosave_path(own, sizeof own), "a new HP-25");
    DeleteFileA(own);
    front_copies(p25, "", &with, true);
    require(settings_restore_state(w, other) && shows("123"), "123 opens");
    bool none = front_copies(p25, "", &with, false) == 0;
    require(load(w, p35) && load(w, p25), "a new HP-25 again");
    DeleteFileA(own);
    front_copies(p25, "", &with, true);
    close_run(50);
    close_key('7'); close_key('8'); close_key('9');
    require(shows("789"), "789 is keyed in");
    *strrchr(strcpy(path, own), '\\') = 0;
    snprintf(kept, sizeof kept, "%.4000s\\25-kept-20260101-000000000.nst", path);
    require(CopyFileA(other, kept, FALSE), "one put aside");
    for (int i = 0; i < 5; i++) {   /* copies of a clock that was ahead */
      char ahead[4400];
      snprintf(ahead, sizeof ahead, "%.4000s\\25-saved-2999010%d-000000000.nst", path, i + 1);
      require(CopyFileA(other, ahead, FALSE), "an older copy");
    }
    bool opened = settings_restore_state(w, other) && shows("123");
    if (modes[m].flags) require(autosave_save(w, false), "the next save");
    int count = front_copies(p25, "789", &with, false);
    bool ok = none && opened && with == 1 && count == 6 && files_equal(kept, other);
    printf("%s: %s, 123 %s, 789 in %d of %d copies, the one put aside %s%s\n", modes[m].name, none ? "a new one makes no copy" : "A COPY OF A NEW ONE",
           opened ? "opens" : "DOES NOT OPEN", with, count, files_equal(kept, other) ? "stays" : "IS GONE", ok ? "" : ": WRONG");
    failures += !ok;
    front_copies(p25, "", &with, true);
    for (int i = 0; i < 7; i++) { Sleep(5); require(settings_restore_state(w, other), "123 opens again"); }
    count = front_copies(p25, "123", &with, false);
    printf("  opened seven times more: %d copies%s\n", count, count <= 1 ? "" : ": WRONG");
    failures += count > 1;
    DeleteFileA(kept);
    front_copies(p25, "", &with, true);
  }
  /* 789 in this session's file, then a new HP-25 that no one uses: a state file opened in it, and the next save, leave 789. */
  for (int m = 0; m < 2; m++) {
    window_settings.flags = (window_settings.flags & ~(NP_WS_AUTOSAVE | NP_WS_EXIT_SAVE)) | (m ? NP_WS_EXIT_SAVE : NP_WS_AUTOSAVE);
    np_set_saved(app);
    require(load(w, p35) && load(w, p25), "a new HP-25 for 789");
    files_with(p25, "", true);
    close_run(50);
    close_key('7'); close_key('8'); close_key('9');
    require(shows("789") && autosave_save(w, false) && files_with(p25, "789", false) == 1, "789 in this session's file");
    np_set_saved(app);
    require(load(w, p35) && load(w, p25), "a new HP-25 that is not used");
    int copies = front_copies(p25, "", &with, false);
    bool there = settings_restore_state(w, other) && shows("123") && autosave_save(w, false);
    int held = files_with(p25, "789", false);
    copies = front_copies(p25, "", &with, false) - copies;
    printf("%s, 789 of this session, a new one not used: 123 %s, 789 in %d file(s), %d new copies%s\n", m ? "On Exit alone" : "Auto Save Files",
           there ? "opens and is saved" : "DOES NOT OPEN", held, copies, there && held == 1 && !copies ? "" : ": WRONG");
    failures += !there || held != 1 || copies;
    files_with(p25, "", true);
  }
  /* Resumed from an earlier session's file, and no key: that file has a name of its own and stays, so no copy is made. */
  char earlier[4400], found[4096];
  FILETIME when = {0};
  bool autosaved;
  window_settings.flags = (window_settings.flags & ~NP_WS_AUTOSAVE) | NP_WS_EXIT_SAVE;
  np_set_saved(app);
  require(load(w, p35) && load(w, p25), "a new HP-25");
  DeleteFileA(own);
  close_run(50);
  close_key('7'); close_key('8'); close_key('9');
  snprintf(earlier, sizeof earlier, "%.4000s\\01d0000000000000-1-25.nst", path);
  require(shows("789") && np_state_save(app, earlier), "an earlier session's file");
  np_set_saved(app);
  require(load(w, p35) && load(w, p25), "a new HP-25");
  DeleteFileA(own);
  require(latest_state("25", found, sizeof found, &when, &autosaved) && !_stricmp(found, earlier), "the earlier session's file is offered");
  require(settings_restore_state(w, earlier) && shows("789"), "789 is back");
  require(settings_restore_state(w, other) && shows("123") && autosave_save(w, false), "123, and the save at exit");
  bool still = np_state_restore(app, earlier) && shows("789");
  printf("On Exit alone, 789 of an earlier session, no key: %s\n", still ? "still in its file" : "LOST: WRONG");
  failures += !still;
  DeleteFileA(earlier);
  return failures;
}
/* The automatic saves of the HP-25 after one session after the other: each writes a file of its own, and the newest ten of
   a row stay. Deleted is only what this version wrote and a later session went on from. */
static int saves_of_25(char paths[128][4400], bool companions) {
  char folder[4096], pattern[4200];
  WIN32_FIND_DATAA found;
  int count = 0;
  require(settings_directory("LOCALAPPDATA", folder, sizeof folder), "recovery folder");
  strcat(folder, "\\Autosave");
  snprintf(pattern, sizeof pattern, "%s\\*.nst", folder);
  HANDLE find = FindFirstFileA(pattern, &found);
  if (find == INVALID_HANDLE_VALUE) return 0;
  do if (count < 128 && (np_autosave_for_model(found.cFileName, "25") || (companions && strstr(found.cFileName, "-25.companion.nst"))))
    snprintf(paths[count++], 4400, "%s\\%s", folder, found.cFileName);
  while (FindNextFileA(find, &found));
  FindClose(find);
  return count;
}
static int saves_with(int first, int last) {   /* how many of the values are in a file */
  static char paths[128][4400];
  int count = saves_of_25(paths, false), held = 0;
  for (int v = first; v <= last; v++) {
    char value[16];
    snprintf(value, sizeof value, "1.%02d", v);
    for (int i = 0; i < count; i++) if (file_holds(paths[i], value)) { held++; break; }
  }
  return held;
}
static void set_25(int value) {
  const char *labels[] = {"R0", "R00", "0", "00"};
  char text[16], why[256];
  bool set = false;
  snprintf(text, sizeof text, "1.%02d", value);
  for (int k = 0; k < 4 && !set; k++) set = np_register_set(app, 'R', labels[k], text, why, sizeof why);
  require(set, "a value in a register");
}
/* One start of the program: the HP-25 resumed or new, a value (0: nothing is done), Auto Save On Exit. */
static void session_25(HWND w, int value, bool fresh) {
  autosave_identity[0] = 0;
  window_settings.flags = (window_settings.flags & ~(NP_WS_KNOWN_RESUME | NP_WS_KNOWN_FRESH)) | (fresh ? NP_WS_KNOWN_FRESH : NP_WS_KNOWN_RESUME);
  recent_pick(w, "25-adaptive");
  require(!strcmp(app->kml->model, "25"), "the HP-25 opens");
  close_run(50);   /* as a window that is open for a second: the display is lit */
  if (value) set_25(value);
  Sleep(20);
  require(autosave_save(w, true), "the save at exit");
  np_set_saved(app);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the end of the session");
}
static int report(const char *what, int is, int wanted) {
  printf("%s: %d%s\n", what, is, is == wanted ? "" : ": WRONG");
  return is != wanted;
}
static int autosave_files(HWND w) {
  static char paths[128][4400];
  char folder[4096], file[4400], other[4400];
  int failures = 0;
  window_settings.flags &= ~(NP_WS_AUTOSAVE | NP_WS_EXIT_SAVE);
  require(load(w, "build/all-calculators/25-adaptive/25.kml") && settings_directory("LOCALAPPDATA", folder, sizeof folder), "the HP-25");
  strcat(folder, "\\Autosave");
  require(CreateDirectoryA(folder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS, "recovery folder");
  for (int i = 1; i <= 3; i++) {   /* three sessions of version 1.0 */
    set_25(i);
    snprintf(file, sizeof file, "%s\\01d000000000000%d-%d-25.nst", folder, i, i);
    require(np_state_save(app, file), "a file of version 1.0");
    Sleep(20);
  }
  np_set_saved(app);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the HP-35");
  for (int i = 4; i <= 17; i++) session_25(w, i, false);
  failures += report("fourteen sessions after three of 1.0, files", saves_of_25(paths, false), 13);
  failures += report("  the three of 1.0", saves_with(1, 3), 3);
  failures += report("  the newest ten", saves_with(8, 17), 10);
  for (int i = 0; i < 6; i++) session_25(w, 0, false);
  failures += report("six sessions in which nothing is done, files", saves_of_25(paths, false), 13);
  failures += report("  the newest nine values", saves_with(9, 17), 9);
  failures += report("  the three of 1.0", saves_with(1, 3), 3);

  /* A new calculator, and the sessions after it: what was there before it stays. */
  session_25(w, 21, true);
  for (int i = 22; i <= 33; i++) session_25(w, i, false);
  failures += report("a new calculator and twelve sessions, files", saves_of_25(paths, false), 23);
  failures += report("  of the earlier calculator", saves_with(9, 17), 9);
  failures += report("  the newest ten", saves_with(24, 33), 10);

  /* The user saved another calculator over the oldest of the row: it is the user's file now. */
  int count = saves_of_25(paths, false);
  *other = 0;
  for (int i = 0; i < count; i++) if (file_holds(paths[i], "1.24")) snprintf(other, sizeof other, "%s", paths[i]);
  require(*other && CopyFileA(file, other, FALSE), "a file saved over");
  require(load(w, "build/all-calculators/25-adaptive/25.kml"), "a new HP-25");
  set_25(99);
  require(np_state_save(app, other), "99 saved over it");
  /* It is newer than the calculator's own, and is resumed: the row ends there. */
  np_set_saved(app);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the HP-35");
  for (int i = 41; i <= 52; i++) session_25(w, i, false);
  failures += report("resumed from a file saved over: that file", saves_with(99, 99), 1);
  failures += report("  the others of its row", saves_with(25, 33), 9);
  failures += report("  the newest ten", saves_with(43, 52), 10);

  /* Two windows. The second one's files have a name of their own, and none is deleted by it. */
  count = saves_of_25(paths, false);
  for (int i = 61; i <= 63; i++) {
    autosave_identity[0] = 0;
    recent_pick(w, "25-adaptive");
    companion = true;
    set_25(i);
    Sleep(20);
    require(autosave_save(w, true), "the second window saves");
    companion = false;
    np_set_saved(app);
    require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the second window ends");
  }
  failures += report("a second window: files", saves_of_25(paths, false), count);
  failures += report("  and its own", saves_of_25(paths, true), count + 3);
  /* The first window writes its file again after it was resumed here: this one went on from what
     was in it before, and what is in it now stays. */
  autosave_identity[0] = 0;
  recent_pick(w, "25-adaptive");
  char *newest = NULL;
  int now = saves_of_25(paths, false);
  for (int i = 0; i < now; i++) if (file_holds(paths[i], "1.52")) newest = paths[i];
  require(newest != NULL, "the first window's file");
  snprintf(other, sizeof other, "%s", newest);
  set_25(53);
  require(np_state_save(app, other), "the first window saves again");
  set_25(54);
  require(autosave_save(w, true), "and this one");
  np_set_saved(app);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the end");
  for (int i = 55; i <= 66; i++) session_25(w, i, false);
  failures += report("written again by another window: its file", saves_with(53, 53), 1);
  /* The states before it are found by content: these came before 54 as well, and ten newer ones are there. */
  failures += report("  the states before both", saves_with(43, 51), 0);
  failures += report("  the newest ten", saves_with(57, 66), 10);

  /* Both windows have it open. The first saves and closes while the second is open, with its line in the list; the second
     closes with nothing done. It went on from what the file held before, not from what is in it now. */
  autosave_identity[0] = 0;
  recent_pick(w, "25-adaptive");
  set_25(71);
  Sleep(20);
  require(autosave_path(other, sizeof other) && autosave_save(w, true), "the first window's file");
  np_set_saved(app);
  char first_name[96], first_from[65], second_from[65];
  own_file first_last = session_file;
  strcpy(first_name, autosave_identity);
  strcpy(first_from, autosave_from);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the HP-35");
  autosave_identity[0] = 0;
  recent_pick(w, "25-adaptive");
  strcpy(second_from, autosave_from);
  np_app *second = app, *first = np_open("build/all-calculators/25-adaptive/25.kml");
  char second_name[96];
  require(autosave_path(file, sizeof file), "the second window's name");
  strcpy(second_name, autosave_identity);
  require(first && np_state_restore(first, other), "the first window");
  app = first;
  strcpy(autosave_identity, first_name);
  strcpy(autosave_from, first_from);
  session_file = first_last;
  set_25(72);
  Sleep(20);
  require(autosave_write(other, false), "the first window saves and closes");
  app = second;
  np_close(first);
  strcpy(autosave_identity, second_name);
  strcpy(autosave_from, second_from);
  autosave_touched = false;
  Sleep(20);
  require(autosave_save(w, true), "the second one closes");
  np_set_saved(app);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the end");
  for (int i = 73; i <= 86; i++) session_25(w, i, false);
  failures += report("saved by the first window while the second was open: its value", saves_with(72, 72), 1);
  failures += report("  the newest ten", saves_with(77, 86), 10);
  snprintf(file, sizeof file, "%s\\01d0000000000001-1-25.nst", folder);

  /* A list that is damaged, or cannot be read: nothing goes. */
  char list[4400];
  snprintf(list, sizeof list, "%s\\25-autosave.list", folder);
  FILE *damaged = fopen(list, "a");
  require(damaged && fputs("25.nst 1 2\n", damaged) >= 0 && !fclose(damaged), "a damaged list");
  session_25(w, 87, false);
  failures += report("a damaged list: the values", saves_with(77, 87), 11);

  /* A new calculator with nothing done to it leaves no file, and a state opened in it no copy. */
  count = saves_of_25(paths, false);
  for (int i = 0; i < 3; i++) session_25(w, 0, true);
  failures += report("three new calculators, nothing done: new files", saves_of_25(paths, false) - count, 0);
  autosave_identity[0] = 0;
  recent_pick(w, "25-adaptive");
  require(autosave_save(w, true) && load(w, "build/all-calculators/35-adaptive/35.kml"), "saved when the calculator changes");
  require(settings_restore_state(w, file), "a state opened");
  char copies[4400];
  autosave_newest(copies, sizeof copies, "saved");
  failures += report("a state opened after an unused calculator: empty copies", *copies != 0, 0);
  np_set_saved(app);
  require(load(w, "build/all-calculators/35-adaptive/35.kml"), "the HP-35");
  puts(failures ? "FAILED" : "PASS the automatic saves of many sessions");
  return failures;
}
/* The import of a DM41 dump replaces the memory of the HP-41 in front. */
static int state_dump(HWND w) {
  static const char *const p41 = "build/all-calculators/41cv/41cv.kml";
  char folder[MAX_PATH], dump[MAX_PATH + 40], bad[MAX_PATH + 40];
  int with;
  require(GetTempPathA(sizeof folder, folder) != 0, "a folder");
  snprintf(dump, sizeof dump, "%.200s\\front.d41", folder);
  snprintf(bad, sizeof bad, "%.200s\\bad.d41", folder);
  FILE *f = fopen(bad, "wb");
  require(f && fputs("no dump", f) >= 0 && !fclose(f), "a bad dump");
  window_settings.flags |= NP_WS_AUTOSAVE;
  close_run(50);
  require(np_hp41_export_dump(app, dump), "a dump");
  close_key('7'); close_key('8'); close_key('9');
  require(shows("789") && autosave_save(w, false), "789 is saved");
  require(!dump_import(w, bad) && shows("789") && !front_copies(p41, "789", &with, false), "a bad dump changes nothing and leaves no copy");
  require(dump_import(w, dump) && autosave_save(w, false), "the dump, and the next save");
  int count = front_copies(p41, "789", &with, false);
  printf("789 in %d of %d copies%s\n", with, count, with == 1 && count == 1 ? "" : ": WRONG");
  return with != 1 || count != 1;
}
/* Without a setting, Auto Save On Exit and Keep Proportions are on. A choice made with 1.0 stays, also off. */
static int defaults(HWND w) {
  require((window_settings.flags & NP_WS_EXIT_SAVE) && keep_proportions, "both are on without settings");
  SendMessage(w, WM_COMMAND, KEEP_PROPORTIONS, 0);
  require(!keep_proportions, "Keep Proportions switched off");
  keep_proportions = true;
  keep_proportions_load();
  require(!keep_proportions, "off, as stored");
  SendMessage(w, WM_COMMAND, KEEP_PROPORTIONS, 0);
  keep_proportions = false;
  keep_proportions_load();
  require(keep_proportions, "on, as stored");
  /* 1.0 with only Always On Top chosen: its file has every switch. */
  np_window_settings released = {0x4e505753u, 2, NP_WS_TOP | NP_WS_TITLE | NP_WS_MENU, 0, 0, 0};
  released.checksum = np_ws_checksum(&released);
  char path[4096];
  require(settings_file(path, sizeof path) && np_write_file_atomic(path, &released, sizeof released), "settings of 1.0");
  settings_load();
  require(window_settings.flags == released.flags, "Auto Save On Exit stays off");
  puts("PASS the defaults, and the choices of 1.0");
  return 0;
}
static int close_question(HWND w) {
  changes_answered = true;
  require(!(window_settings.flags & NP_WS_EXIT_SAVE), "Auto Save On Exit starts off");
  if (!close_box) SetTimer(NULL, 0, 30, close_question_timer);
  close_asked = 0;
  require(changes_may_go(w, true) && !close_asked, "a calculator just opened: no question");
  if (!strcmp(scenario, "close-question-25")) {
    const char *faces[] = {"01", "80", "75c"};
    int failures = 0;
    for (int i = 0; i < 3; i++) {
      char face[128];
      snprintf(face, sizeof face, "build/all-calculators/%s-adaptive/%s.kml", faces[i], faces[i]);
      require(load(w, face), face);
      SendMessage(w,WM_COMMAND,FACTORY_RESET,0);
      require(strstr(reset_text,"Clear") && (strstr(reset_text,"programs")!=NULL)==(i==2) &&
              (strstr(reset_text,"modules")!=NULL)==(i==2), "reset names only what this model has");
      np_set_changed(app, true);
      require(close_with(w, IDCANCEL) == 1 && IsWindow(w), "Cancel after a change");
      printf("HP-%s: %s\n", faces[i], close_text);
      failures += i == 2 ? !strstr(close_text, "programs and data") :
                           !strstr(close_text, "Unsaved changes will be lost.") || strstr(close_text, "programs");
      np_set_changed(app, false);  /* Undo the test change even while the HP-75 starts. */
    }
    require(load(w, "build/all-calculators/25/25.kml"), "back to HP-25");
    if (failures) return failures;
  }
  close_run(50);   /* it drops a key while it starts */
  close_key('7');
  if (!strcmp(scenario, "close-dont-save-25")) {
    require(close_with(w, IDNO) == 1 && !IsWindow(w), "Don't Save closes the window");
    puts("PASS Don't Save");
    return 0;
  }
  if (!strcmp(scenario, "close-exit-save-25")) {
    char path[4096];
    require(autosave_path(path, sizeof path), "a place for the save");
    window_settings.flags |= NP_WS_EXIT_SAVE;
    require(!close_with(w, IDCANCEL) && !IsWindow(w) && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES, "Auto Save On Exit saves without a question");
    puts("PASS Auto Save On Exit");
    return 0;
  }
  np_app *mine = app;
  require(close_with(w, IDCANCEL) == 1 && IsWindow(w) && app == mine, "Cancel keeps the window");
  require(strstr(close_text, "programs and data") != NULL, "HP-25 warns about programs");
  require(close_with(w, 0) == 1 && IsWindow(w) && app == mine, "Escape keeps the window");
  close_asked = 0;
  SendMessage(w, WM_QUERYENDSESSION, 0, 0);
  SendMessage(w, WM_ENDSESSION, TRUE, 0);
  require(!close_asked && app == mine, "no question at the end of the session");
  export_cancelled = true;
  require(close_with(w, IDYES) == 1 && IsWindow(w), "no file chosen keeps the window");
  export_cancelled = false;
  char folder[MAX_PATH];
  require(GetTempPathA(sizeof folder, folder) != 0, "a folder");
  snprintf(export_path, sizeof export_path, "%.200s\\no-such-folder\\25.nst", folder);
  require(close_with(w, IDYES) == 1 && IsWindow(w) && close_save_errors == 1, "a save that fails says so and keeps the window");
  require(autosave_save(w, false), "Auto Save Files");
  close_asked = 0;
  require(changes_may_go(w, true) && !close_asked, "saved a moment ago: no question");
  close_key('4');
  snprintf(export_path, sizeof export_path, "%.200s\\close-25.nst", folder);
  char shown[128];
  snprintf(shown, sizeof shown, "%s", np_display_text(app));
  printf("the display: [%s]\n", shown);
  require(strstr(shown, "74") != NULL, "74 is on the display");
  require(close_with(w, IDYES) == 1 && !IsWindow(w), "Save closes the window");
  np_app *again = np_open("build/all-calculators/25/25.kml");
  require(again && np_state_restore(again, export_path), "the file opens");
  for (int i = 0; i < 10; i++) np_tick(again, 0.02);
  require(!strcmp(np_display_text(again), shown), "the file holds what was on the display");
  np_close(again);
  puts("PASS the question at close");
  return 0;
}

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif
/* A window's client pixels as it paints them: a malloc'd BGRA array W x H
   (as tests/win32_settings_window.c reads the Printer Paper window). */
static uint32_t *read_client_pixels(HWND window, int *W, int *H, bool repaint) {
  RECT c;
  require(GetClientRect(window, &c) && c.right > 0 && c.bottom > 0, "a client area");
  *W = c.right; *H = c.bottom;
  BITMAPINFO bi = {0};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = *W; bi.bmiHeader.biHeight = -*H;
  bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
  void *bits = NULL;
  HDC dc = CreateCompatibleDC(NULL);
  require(dc != NULL, "memory dc");
  HBITMAP dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
  require(dib != NULL && bits != NULL, "dib");
  HGDIOBJ old = SelectObject(dc, dib);
  memset(bits, 0xee, (size_t)*W * *H * 4);
  if (repaint) {
    RedrawWindow(window, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_UPDATENOW);
    PrintWindow(window, dc, PW_CLIENTONLY | PW_RENDERFULLCONTENT);
  }
  GdiFlush();
  /* Where PrintWindow leaves the buffer untouched (Wine on a private
     desktop), read the window's own surface instead. */
  bool painted = false;
  const uint32_t *seen = bits;
  for (size_t i = 0; i < (size_t)*W * *H; i++) if (seen[i] != 0xeeeeeeeeu) { painted = true; break; }
  if (!painted) {
    HDC own = GetDC(window);
    BOOL printed = own && BitBlt(dc, 0, 0, *W, *H, own, 0, 0, SRCCOPY);
    if (own) ReleaseDC(window, own);
    GdiFlush();
    painted = printed != FALSE;
  }
  uint32_t *copy = painted ? malloc((size_t)*W * *H * 4) : NULL;
  if (copy) memcpy(copy, bits, (size_t)*W * *H * 4);
  SelectObject(dc, old); DeleteObject(dib); DeleteDC(dc);
  return copy;
}
static uint32_t *client_pixels(HWND window, int *W, int *H) {
  return read_client_pixels(window, W, H, true);
}
/* Optional client-area screenshots for local evidence, in the caller's directory. */
static void save_review_bitmap(const char *name, const uint32_t *pixels, int width, int height) {
  const char *dir = getenv("NP_REVIEW_SCREENSHOTS");
  if (!dir) return;
  char path[MAX_PATH];
  snprintf(path, sizeof path, "%s/%s.bmp", dir, name);
  FILE *out = fopen(path, "wb");
  require(out != NULL, "review screenshot file");
  DWORD bytes = width * height * 4;
  BITMAPFILEHEADER file = {0x4d42, sizeof file + sizeof(BITMAPINFOHEADER) + bytes,
                          0, 0, sizeof file + sizeof(BITMAPINFOHEADER)};
  BITMAPINFOHEADER info = {sizeof info, width, -height, 1, 32, BI_RGB, bytes};
  require(fwrite(&file, sizeof file, 1, out) == 1 &&
          fwrite(&info, sizeof info, 1, out) == 1 &&
          fwrite(pixels, bytes, 1, out) == 1, "review screenshot pixels");
  require(!fclose(out), "close review screenshot");
}

/* A window and `below` pixels under it (a drop-down's list) as the screen
   shows them, for local evidence like save_review_bitmap. */
static void save_screen(const char *name, HWND window, int below) {
  const char *dir = getenv("NP_REVIEW_SCREENSHOTS");
  if (!dir) return;
  RECT r;
  require(GetWindowRect(window, &r), "review screenshot window");
  if (wand_window && !strncmp(name, "win32-wand", 10)) {
    RECT tool;
    GetWindowRect(wand_window, &tool);
    UnionRect(&r, &r, &tool);
  }
  int width = r.right - r.left, height = r.bottom - r.top + below;
  /* What lies past the screen's bottom edge cannot be copied (Wine then
     copies nothing): stop at it. */
  int screen_bottom = GetSystemMetrics(SM_CYVIRTUALSCREEN) + GetSystemMetrics(SM_YVIRTUALSCREEN);
  if (r.top + height > screen_bottom && screen_bottom > r.top) height = screen_bottom - r.top;
  HDC screen = GetDC(NULL), memory = CreateCompatibleDC(screen);
  require(screen && memory, "review screenshot dc");
  BITMAPINFO bi = {0};
  bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = width; bi.bmiHeader.biHeight = -height;
  bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
  void *bits = NULL;
  HBITMAP dib = CreateDIBSection(memory, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
  require(dib && bits, "review screenshot dib");
  HGDIOBJ old = SelectObject(memory, dib);
  memset(bits, 0xee, (size_t)width * height * 4);
  BOOL copied = BitBlt(memory, 0, 0, width, height, screen, r.left, r.top, SRCCOPY);
  GdiFlush();
  require(copied, "review screenshot blit");
  save_review_bitmap(name, bits, width, height);
  SelectObject(memory, old); DeleteObject(dib); DeleteDC(memory); ReleaseDC(NULL, screen);
}
/* Whether the Back Label window shows exactly the label the core paints for
   its client size: the layout its shape selects (a reflowable label's), at
   the scale that fits, centred over the dark letterbox. */
static int back_label_matches(HWND back) {
  int W = 0, H = 0;
  uint32_t *pixels = client_pixels(back, &W, &H);
  require(pixels != NULL, "label pixels");
  const char *model = np_back_diagram_orient(app->kml->model, H > W);
  int dw = 0, dh = 0, w = 0, h = 0;
  bool ok = np_back_diagram_size(model, &dw, &dh) && dw > 0 && dh > 0;
  double scale = ok ? (double)W / dw : 0;
  if (ok && (double)H / dh < scale) scale = (double)H / dh;
  if (ok) { w = (int)lround(dw * scale); h = (int)lround(dh * scale); }
  uint32_t *want = ok ? np_back_diagram_render_view(model, scale, 0, 0, w, h) : NULL;
  ok = want != NULL;
  long wrong = -1;
  if (ok) {
    int x = (W - w) / 2, y = (H - h) / 2;
    wrong = 0;
    for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < W; xx++) {
      uint32_t p = pixels[(size_t)yy * W + xx] & 0xffffff;
      bool inside = xx >= x && xx < x + w && yy >= y && yy < y + h;
      if (inside ? p != (want[(size_t)(yy - y) * w + (xx - x)] & 0xffffff) : p != 0x001e1e1eu) wrong++;
    }
  }
  printf("Back Label window %dx%d: label %s %dx%d, %ld wrong pixels\n", W, H, model, w, h, wrong);
  free(want); free(pixels);
  return wrong != 0;
}

/* View > Back Label opens the label in a window of its
   own: not modal, resizable, one per calculator, following the calculator's
   model (closing when the model has no label); the calculator window itself
   no longer changes. Size and position memory needs the real registry:
   tests/win32_presentation.c. */
/* The Collector's Edition face has a back label of its own, black on silver:
   an open Back Label window follows the face. */
static int back_brightness(HWND back, const char *shot) {
  UpdateWindow(back);
  int width = 0, height = 0;
  uint32_t *pixels = client_pixels(back, &width, &height);
  require(pixels != NULL, "Back Label pixels");
  long long sum = 0;
  for (size_t i = 0; i < (size_t)width * height; i++) sum += pixels[i] >> 8 & 255;
  save_review_bitmap(shot, pixels, width, height);
  free(pixels);
  return (int)(sum / ((long long)width * height));
}
static int back_collector_case(HWND w) {
  SendMessage(w, WM_COMMAND, PAUSE, 0);
  SendMessage(w, WM_COMMAND, BACK_VIEW, 0);
  HWND back = FindWindowA("NonpareilBackLabel", NULL);
  require(back != NULL, "Back Label window opened");
  int plain = back_brightness(back, "win-back-15c");
  require(!GetUpdateRect(back, NULL, FALSE), "nothing left to paint");
  select_skin(w, "build/all-calculators/15c-ce/15c.kml");
  require(GetUpdateRect(back, NULL, FALSE), "a face switch repaints the open label");
  int metal = back_brightness(back, "win-back-15c-ce");
  select_skin(w, "build/all-calculators/15c-adaptive/15c.kml");
  int again = back_brightness(back, "win-back-15c-again");
  printf("Back Label mean brightness: 15C %d, 15C CE %d, 15C again %d\n", plain, metal, again);
  require(plain < 80 && metal > 140 && again == plain, "the open label follows the face");
  return 0;
}
static int back_window_case(HWND w) {
  SendMessage(w, WM_COMMAND, PAUSE, 0);
  int W = 0, H = 0;
  uint32_t *before = client_pixels(w, &W, &H);
  require(before != NULL, "calculator pixels");
  SendMessage(w, WM_COMMAND, BACK_VIEW, 0);
  HWND back = FindWindowA("NonpareilBackLabel", NULL);
  require(back != NULL, "Back Label window opened (the label used to replace the calculator)");
  require(GetWindow(back, GW_OWNER) == w && IsWindowEnabled(w), "owned by the calculator window and not modal");
  require((GetWindowLongPtr(back, GWL_STYLE) & WS_THICKFRAME) != 0, "resizable");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  require((GetMenuState(view_menu, BACK_VIEW, MF_BYCOMMAND) & MF_CHECKED) != 0, "View > Back Label is checked while the window is open");
  /* Default size: as wide as the emulator window for a wide label (as tall
     for a tall one), at the label's proportions, never more than half the
     monitor's work area in either dimension, and on that work area. */
  RECT emulator, label, client, work = {0};
  GetWindowRect(w, &emulator); GetWindowRect(back, &label); GetClientRect(back, &client);
  MONITORINFO monitor = {sizeof monitor};
  require(GetMonitorInfo(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &monitor), "monitor");
  work = monitor.rcWork;
  int dw = 0, dh = 0;
  require(np_back_diagram_size(app->kml->model, &dw, &dh) && dw > dh, "a wide label");
  long want = emulator.right - emulator.left, half_w = (work.right - work.left) / 2, half_h = (work.bottom - work.top) / 2;
  if (want > half_w) want = half_w;
  printf("Back Label window %ldx%ld at %ld,%ld; calculator window %ldx%ld, label %dx%d, work area %ldx%ld\n",
         label.right - label.left, label.bottom - label.top, label.left, label.top,
         emulator.right - emulator.left, emulator.bottom - emulator.top, dw, dh,
         work.right - work.left, work.bottom - work.top);
  require(label.right - label.left == want, "as wide as the emulator window, at most half the work area");
  require(label.bottom - label.top <= half_h, "at most half the work area high");
  require(labs((long)client.right * dh - (long)client.bottom * dw) <= dw, "the window has the label's proportions");
  require(label.left >= work.left && label.top >= work.top && label.right <= work.right && label.bottom <= work.bottom,
          "the window opens on the work area");
  /* The calculator window is unchanged: the label is no longer drawn over it. */
  int W2 = 0, H2 = 0;
  uint32_t *after = client_pixels(w, &W2, &H2);
  bool same = after != NULL && W2 == W && H2 == H && !memcmp(before, after, (size_t)W * H * 4);
  free(before); free(after);
  require(same, "the calculator window still shows the calculator");
  require(!back_label_matches(back), "the label at its exact size");
  /* One window per calculator: the command again brings the same window forward. */
  SendMessage(w, WM_COMMAND, BACK_VIEW, 0);
  require(FindWindowA("NonpareilBackLabel", NULL) == back, "one Back Label window");
  /* The sizing loop has to present a preview before returning from a resize. */
  require(SetWindowPos(back, NULL, work.left + 10, work.top + 10, 0, 0,
                       SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE), "place the preview on screen");
  GetWindowRect(back, &label);
  LARGE_INTEGER frequency, start, end;
  QueryPerformanceFrequency(&frequency);
  SendMessage(back, WM_ENTERSIZEMOVE, 0, 0);
  double worst_ms = 0, total_ms = 0;
  for (int width = 1500; width <= 1900; width += 40) {
    int height = 600 + (width - 1500) / 2;
    RECT proposed = {label.left, label.top, label.left + width, label.top + height};
    SendMessage(back, WM_SIZING, WMSZ_BOTTOMRIGHT, (LPARAM)&proposed);
    QueryPerformanceCounter(&start);
    require(SetWindowPos(back, NULL, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE), "live resize");
    QueryPerformanceCounter(&end);
    double ms = 1000.0 * (end.QuadPart - start.QuadPart) / frequency.QuadPart;
    if (ms > worst_ms) worst_ms = ms;
    total_ms += ms;
    require(back_stretched_w > 0 && !GetUpdateRect(back, NULL, FALSE), "resize painted before releasing the mouse");
  }
  printf("Back Label live paint: 11 sizes, up to 1900x800, mean %.2f ms, worst %.2f ms\n",
         total_ms / 11, worst_ms);
  int live_width = 0, live_height = 0;
  uint32_t *live = client_pixels(back, &live_width, &live_height);
  require(live != NULL, "live Back Label screenshot pixels");
  save_review_bitmap("win-back-live", live, live_width, live_height);
  free(live);
  SendMessage(back, WM_EXITSIZEMOVE, 0, 0);
  /* Crossing orientations during a drag keeps the preview, then lays out
     the exact portrait label once the drag settles. */
  SendMessage(back, WM_ENTERSIZEMOVE, 0, 0);
  require(SetWindowPos(back, NULL, 0, 0, 520, 560, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE), "irregular resize");
  require(back_stretched_w > 0 && !GetUpdateRect(back, NULL, FALSE), "orientation switch previews during drag");
  SendMessage(back, WM_EXITSIZEMOVE, 0, 0);
  require(!back_label_matches(back), "a reflowable label after an irregular resize");
  /* Its size and position are remembered per calculator: moved and closed,
     it opens again where it was. */
  RECT moved = {300, 200, 820, 760}, again;
  require(SetWindowPos(back, NULL, moved.left, moved.top, moved.right - moved.left, moved.bottom - moved.top, SWP_NOZORDER | SWP_NOACTIVATE), "moved");
  SendMessage(back, WM_EXITSIZEMOVE, 0, 0);
  /* Closing is the window's close button; the menu item shows which. */
  SendMessage(back, WM_CLOSE, 0, 0);
  require(!IsWindow(back), "closes");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  require((GetMenuState(view_menu, BACK_VIEW, MF_BYCOMMAND) & MF_CHECKED) == 0, "View > Back Label is unchecked once closed");
  SendMessage(w, WM_COMMAND, BACK_VIEW, 0);
  back = FindWindowA("NonpareilBackLabel", NULL);
  require(back != NULL, "opens again");
  GetWindowRect(back, &again);
  printf("Back Label window reopened at %ld,%ld %ldx%ld (left at %ld,%ld %ldx%ld)\n", again.left, again.top,
         again.right - again.left, again.bottom - again.top, moved.left, moved.top, moved.right - moved.left, moved.bottom - moved.top);
  require(EqualRect(&again, &moved), "the remembered size and position");
  /* It follows the calculator's model: the HP-41's tall, fixed label shows
     in the same window, and dragging keeps that label's proportions. */
  load(w, "build/all-calculators/41cx/41cx.kml");
  require(FindWindowA("NonpareilBackLabel", NULL) == back, "the window follows the model change");
  GetWindowRect(back, &again);
  require(EqualRect(&again, &moved), "switching calculators moved the back label");
  require(!back_label_matches(back), "the HP-41's label after the model change");
  require(np_back_diagram_size(app->kml->model, &dw, &dh) && dh > dw, "a tall label");
  RECT drag, outer;
  GetWindowRect(back, &drag); drag.right += 240; drag.bottom += 40;
  require(SendMessage(back, WM_SIZING, WMSZ_BOTTOMRIGHT, (LPARAM)&drag) != FALSE, "a drag of the fixed label is constrained");
  GetWindowRect(back, &outer); GetClientRect(back, &client);
  long frame_w = outer.right - outer.left - client.right, frame_h = outer.bottom - outer.top - client.bottom;
  long cw = drag.right - drag.left - frame_w, ch = drag.bottom - drag.top - frame_h;
  printf("HP-41 label drag to %ldx%ld client: %ld x %ld (label %dx%d)\n", drag.right - drag.left, drag.bottom - drag.top, cw, ch, dw, dh);
  require(labs(cw * dh - ch * dw) <= dw, "a fixed label keeps its proportions when dragged");
  /* Back on the 15C: that model's own remembered size and position. */
  load(w, "build/all-calculators/15c-adaptive/15c.kml");
  require(FindWindowA("NonpareilBackLabel", NULL) == back, "follows back to the 15C");
  GetWindowRect(back, &again);
  require(EqualRect(&again, &moved), "each model's window is where that model left it");
  /* A model without a back label: the window closes. */
  load(w, "build/all-calculators/25c/25c.kml");
  require(!IsWindow(back), "closed for a model without a back label");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  require((GetMenuState(view_menu, BACK_VIEW, MF_BYCOMMAND) & (MF_DISABLED | MF_GRAYED)) != 0, "View > Back Label is disabled without a label");
  puts("PASS Back Label window not modal, resizable, one per calculator, default size and placement, calculator window unchanged, exact label, follows the model and closes without one");
  return 0;
}

/* An HP-25: two digits. */
static void check_step_cell(int row) {
  char number[24] = "", expected[24];
  ListView_GetItemText(np_pm.list, row, 0, number, sizeof number);
  snprintf(expected, sizeof expected, "%02d", row + 1);
  require(!strcmp(number, expected), "visible Step column agrees with row number");
}

/* Program Memory is open while the program changes behind it: by a Program Library load (program-load-25) or by
   File > Open State (program-restore-25). It shows the new program, and Apply does not put the old one back. */
static void live_program(char *codes, size_t size) {
  np_program_editor live = {0};
  require(np_editor_open(&live, app, 0) && live.draft, "read the calculator's program");
  *codes = 0;
  for (int i = 0; i < live.draft->count; i++)
    snprintf(codes + strlen(codes), size - strlen(codes), "%s,", live.draft->row[i].codes);
  np_editor_close(&live);
}
static void shown_program(char *codes, size_t size) {
  *codes = 0;
  for (int i = 0; i < ListView_GetItemCount(np_pm.list); i++) {
    char cell[64] = "";
    ListView_GetItemText(np_pm.list, i, 1, cell, sizeof cell);
    snprintf(codes + strlen(codes), size - strlen(codes), "%s,", cell);
  }
}
static int program_memory_changed(HWND w) {
  static char old_program[4096], loaded[4096], shown[4096], after[4096];
  bool restore = !strcmp(scenario, "program-restore-25");
  char path[MAX_PATH], status[256] = "";
  sim_advance(app->sim,300000);
  require(GetTempPathA(sizeof path - 16, path), "temporary folder");
  strcat(path, "empty.nst");
  live_program(old_program, sizeof old_program);
  if (restore) require(np_state_save(app, path), "save the state without a program");
  if (!restore) SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  np_pl_show(w, &app, ui_font);
  require(np_pl.library && np_pl.rows > 0, "the Program Library has programs for the HP-25");
  np_pl_load(np_pl.window);
  np_pl_close();
  live_program(loaded, sizeof loaded);
  require(strcmp(old_program, loaded), "the Program Library loaded a program");
  if (restore) {
    SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
    ListView_SetItemState(np_pm.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    SendMessage(np_pm.window,WM_COMMAND,NP_PM_REMOVE,0);
    require(*np_editor_action(&np_pm.editor, false), "an edit that is not applied");
    discard_answer = IDCANCEL;
    require(!settings_restore_state(w, path) && discard_questions == 1, "ask about edits before Open State");
    require(!load(w, current_skin) && discard_questions == 2, "ask even for this same calculator");
    require(*np_editor_action(&np_pm.editor, false), "Cancel leaves the edits");
    discard_answer = IDOK;
    strcpy(state_open_path, path);
    SendMessage(w,WM_COMMAND,RESTORE,0);
    *state_open_path = 0;
    live_program(after, sizeof after);
    require(!strcmp(after, old_program), "Open State brought the saved program memory back");
    GetWindowTextA(np_pm.status, status, sizeof status);
  }
  const char *now = restore ? old_program : loaded;
  require(IsWindow(np_pm.window) && np_pm.ready, "Program Memory is open");
  shown_program(shown, sizeof shown);
  bool same = !strcmp(shown, now);
  printf("Program Memory shows the %s program\n", same ? "new" : "OLD");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_APPLY,0);
  live_program(after, sizeof after);
  printf("after Apply the calculator has the %s program\n", strcmp(after, now) ? "OLD" : "new");
  fflush(stdout);
  require(!strcmp(after, now), "Apply keeps the program that is in the calculator");
  require(same, "Program Memory shows the calculator's program");
  if (restore) require(strstr(status, "unapplied edits were discarded") != NULL, "the discarded edits are named");
  return 0;
}

/* A question of the Program Library or of a .raw import is up while the main window opens another calculator, which
   frees the one the question was about. The answer then changes nothing. */
static int calculator_closed_by_question(HWND w) {
  static const struct { const char *face; int kind; } models[] = {
    {"build/all-calculators/41cx-adaptive/41cx.kml", 41}, {"build/all-calculators/75c-adaptive/75c.kml", 75},
    {"build/all-calculators/65-adaptive/65.kml", 65}, {"build/all-calculators/25/25.kml", 25}};
  static char before[16384], after[16384];
  const char *other = "build/all-calculators/67-adaptive/67.kml";
  int asked = 0;
  for (int i = 0; i < 4; i++) {
    require(load(w, models[i].face), models[i].face);
    sim_advance(app->sim, 300000);
    np_pl.every65 = true;   /* the HP-65 is offered the programs of other models */
    np_pl_show(w, &app, ui_font);
    int row = -1;
    for (int r = 0; r < np_pl.rows && row < 0; r++) {
      size_t index = (size_t)np_pl.entry_of_row[r];
      const np_program_entry *e = np_program_library_entry(np_pl.library, index);
      np_program_capacity room;
      np_program_library_capacity(np_pl.library, index, app, &room);
      bool raw = np_program_entry_hp41(e) && !np_pl_converts(e), hp75 = np_program_entry_hp75_raw(e) || np_program_entry_hp75(e);
      if (room.lacking <= 0 && (models[i].kind == 41 ? raw : models[i].kind == 75 ? hp75 : !raw && !hp75)) row = r;
    }
    printf("HP-%d: row %d of %d\n", models[i].kind, row, np_pl.rows);
    require(row >= 0, "a program for this calculator");
    ListView_SetItemState(np_pl.list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    open_during_question = other;
    np_pl_load(np_pl.window);
    require(!open_during_question, "a question was asked");
    asked++;
    require(!strcmp(app->kml->model, "67"), "the other calculator is open");
    np_pl_close();
  }
  require(load(w, models[0].face), models[0].face);
  sim_advance(app->sim, 300000);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  require(IsWindow(np_pm.window), "open Program Memory");
  np_pm_text_mode(true);
  static const uint8_t program[] = {0xC0, 0, 0xF2, 0, 'A', 0x40, 0xC0, 0, 0x0D};
  open_during_question = other;
  np_pm_import_raw(program, sizeof program);
  require(!open_during_question, "the .raw import asked");
  live_program(before, sizeof before);
  pump(20);
  live_program(after, sizeof after);
  printf("%d questions, %d calculators opened behind them, %d answers on a closed calculator\n", asked + 1,
         question_calculators, closed_calculator_used);
  fflush(stdout);
  require(!closed_calculator_used, "an answer never goes to a closed calculator");
  require(!strcmp(before, after) && !strcmp(app->kml->model, "67"), "the other calculator is unchanged");
  return 0;
}

/* Esc and Enter in Live Registers: the pending edits and the clipboard stay as they are. */
static int live_registers_keys(HWND w) {
  np_win32_registers_show(w, &app);
  require(np_rw.window && np_rw.visible > 1, "Live Registers is open");
  KillTimer(np_rw.window, 1);
  HWND edit = np_rw.slots[0].edit;
  SetFocus(edit);
  SetWindowTextA(edit, "0123");
  require(np_rw.slots[0].dirty, "an edit is pending");
  MSG key = {.hwnd = edit, .message = WM_KEYDOWN, .wParam = VK_ESCAPE, .lParam = 1};
  np_win32_registers_message(&key);
  char text[32] = "";
  GetWindowTextA(edit, text, sizeof text);
  bool kept = np_rw.window && np_rw.slots[0].dirty && !strcmp(text, "0123");
  require(OpenClipboard(np_rw.window) && EmptyClipboard() && CloseClipboard(), "empty the clipboard");
  SetFocus(np_rw.window);
  key = (MSG){.hwnd = np_rw.window, .message = WM_KEYDOWN, .wParam = VK_RETURN, .lParam = 1};
  np_win32_registers_message(&key);
  bool copied = IsClipboardFormatAvailable(CF_TEXT) || IsClipboardFormatAvailable(CF_UNICODETEXT);
  printf("Esc: the edit is %s; Enter outside a field: the clipboard is %s\n", kept ? "kept" : "LOST", copied ? "REPLACED" : "kept");
  fflush(stdout);
  require(kept && !copied, "Esc and Enter change nothing");
  SendMessage(np_rw.copy, BM_CLICK, 0, 0);
  require(IsClipboardFormatAvailable(CF_TEXT) || IsClipboardFormatAvailable(CF_UNICODETEXT), "Copy registers copies");
  SendMessage(np_rw.discard, BM_CLICK, 0, 0);
  require(!np_rw_dirty(), "Discard edits discards");
  np_win32_registers_close();
  return 0;
}

/* Two windows, each with its own copy of the Recent list, take turns: neither drops what the other added or brings
   back what the other removed. */
static int recent_windows(HWND w) {
  (void)w;
  static char first[RECENT_MAX][4096];
  char folder[MAX_PATH];
  require(GetTempPathA(sizeof folder - 16, folder), "temporary folder");
  strcat(folder, "np-recent");
  CreateDirectoryA(folder, NULL);
  require(SetEnvironmentVariableA("APPDATA", folder), "a settings folder of its own");
  char file[MAX_PATH];
  require(recent_file(file, sizeof file), "the list's file");
  DeleteFileA(file);
  recent_count = 0;
  recent_touch("one.kml");
  memcpy(first, recent_paths, sizeof first);
  recent_touch("two.kml");                      /* the second window */
  memcpy(recent_paths, first, sizeof first);    /* back in the first, which knows only its own */
  recent_count = 1;
  recent_touch("three.kml");
  recent_count = 0;
  recent_load();
  printf("Recent list:");
  for (int i = 0; i < recent_count; i++) printf(" %s", recent_paths[i]);
  puts("");
  fflush(stdout);
  require(recent_count == 3 && !strcmp(recent_paths[0], "three.kml") && !strcmp(recent_paths[1], "two.kml") &&
          !strcmp(recent_paths[2], "one.kml"), "the entries of both windows are kept");
  return 0;
}

/* Files and folders whose names are outside the system's code page (here 1252), as the file dialogs and the
   environment give them: the settings, the Recent list, a saved state, a module's folder, and the command line. */
static bool there(const WCHAR *path) { return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES; }
static void as_given(const WCHAR *path, char *out, int size) {   /* as the A functions of the system hand it over */
  require(WideCharToMultiByte(CP_ACP, 0, path, -1, out, size, NULL, NULL) > 0, "a name");
}
static int any_file_name(HWND w) {
  WCHAR base[MAX_PATH], folder[MAX_PATH], path[MAX_PATH + 64], module[MAX_PATH + 64];
  char name[MAX_PATH * 3], why[600] = "";
  int bad = 0;
#define NAMES(ok, what) do { bool good = (ok); bad += !good; printf("%s: %s\n", good ? "works" : "FAULT", what); fflush(stdout); } while (0)
  printf("code page %u\n", GetACP());
  require(GetTempPathW(MAX_PATH - 40, base), "temporary folder");
  swprintf(folder, MAX_PATH, L"%ls\x0394\x8a08", base);
  require(CreateDirectoryW(folder, NULL), "a user's folder");
  require(SetEnvironmentVariableW(L"APPDATA", folder), "a user's settings folder");
  swprintf(path, MAX_PATH + 64, L"%ls\\NonpareilPlus\\settings-v1.bin", folder);
  NAMES(settings_file(name, sizeof name) && np_ws_write(name, &window_settings) && there(path), "the settings are saved in the user's folder");
  swprintf(path, MAX_PATH + 64, L"%ls\\NonpareilPlus\\recent.cfg", folder);
  recent_count = 0;
  recent_touch("one.kml");
  NAMES(there(path), "the Recent list is saved in the user's folder");
  swprintf(path, MAX_PATH + 64, L"%ls\\\x0394.nst", folder);
  as_given(path, name, sizeof name);
  NAMES(np_state_save(app, name) && there(path), "a state is saved under the name asked for");
  np_app *again = np_open("build/all-calculators/41cx-adaptive/41cx.kml");
  NAMES(again && np_state_restore(again, name), "and opened again");
  if (again) np_close(again);
  swprintf(module, MAX_PATH + 64, L"%ls\\M\x00f3" L"d.mod", folder);
  WCHAR math[MAX_PATH];
  require(GetFullPathNameW(L"build/all-calculators/modules/MATH.MOD", MAX_PATH, math, NULL) && CopyFileW(math, module, FALSE), "a module of the user's");
  as_given(module, name, sizeof name);
  bool plugged = np_module_install(app, name, 1, why, sizeof why);
  NAMES(plugged, "a module in the user's folder is plugged in");
  /* In a folder that the code page does have, so that it is there on the old code too. */
  swprintf(module, MAX_PATH + 64, L"%lsM\x00f3" L"d.mod", base);
  require(CopyFileW(math, module, FALSE), "a module with an accent");
  as_given(module, name, sizeof name);
  if (plugged) np_module_remove(app, 1);
  require(np_module_install(app, name, 1, why, sizeof why), why);
  char state[MAX_PATH];
  require(GetTempPathA(MAX_PATH - 16, state), "temporary folder");
  strcat(state, "accent.nst");
  NAMES(np_state_save(app, state), "a calculator with a module named M\\xf3d is saved");
  /* The command line: a program file with such a name. */
  swprintf(command_line, sizeof command_line / sizeof *command_line, L"audit.exe \"%ls\x0394.lod\"", base);
  static startup_request request;
  static command_line_args args;
  read_arguments(&args);
  startup_arguments(&request,&args);
  WCHAR document[MAX_PATH] = L"";
  MultiByteToWideChar(CP_ACP, 0, request.document, -1, document, MAX_PATH);
  NAMES(!request.usage[0] && wcsstr(document, L"\x0394.lod"), "the command line takes such a name");
#undef NAMES
  (void)w;
  printf("%d of 7 fail\n", bad);
  fflush(stdout);
  require(!bad, "every name works");
  return 0;
}

/* The same for a card: one fed through the HP-67's reader and one loaded from the Card Library. A data card leaves
   the program, and so the edits, alone. */
static void card_through(HWND w, const char *path) {
  unsigned completed = app->card_completed;
  strcpy(state_open_path, path);
  SendMessage(w,WM_COMMAND,CARD_OPEN,0);
  *state_open_path = 0;
  for (int i = 0; i < 300 && (app->card_busy || app->card_completed == completed); i++) pump(5);
  require(!app->card_busy && app->card_completed != completed, "the card went through the reader");
  pump(60);
}
static int read_card_41(HWND w) {
  sim_advance(app->sim, 300000);
  char why[512] = "";
  require(np_module_install(app, "build/all-calculators/modules/WAND.MOD", 1, why, sizeof why), why);
  sim_advance(app->sim, 300000);
  capabilities_menu(w);
  unsigned char card[] = {0xc0, 0, 0xf2, 0, 'P', 0x11, 0xc0, 0, 0x0d};
  GetTempPathA(sizeof state_open_path, state_open_path);
  strcat(state_open_path, "np-read-card.raw");
  FILE *f = fopen(state_open_path, "wb");
  require(f && fwrite(card, 1, sizeof card, f) == sizeof card && !fclose(f), "write first card");
  SendMessage(w, WM_COMMAND, CARD41_READ, 0);
  require(!replace_questions && np_hp41_has_global_label(app, "P"), "no question with empty memory");
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  SendMessage(w, WM_COMMAND, WAND_WINDOW, 0);
  WCHAR name[96];
  GetWindowTextW(np_pm.catalog, name, ARRAYSIZE(name));
  require(name[0] == 'P' && wand.snapshot && strstr(wand.snapshot, "XEQ \"P\""), "P in both tools");
  card[4] = 'Q';
  card[5] = 0x12;
  f = fopen(state_open_path, "wb");
  require(f && fwrite(card, 1, sizeof card, f) == sizeof card && !fclose(f), "write second card");
  SendMessage(w, WM_COMMAND, CARD41_READ, 0);
  require(replace_questions == 1 && np_hp41_has_global_label(app, "P") && !np_hp41_has_global_label(app, "Q"),
          "Read Card must ask before replacing an open program");
  replace_answer = IDOK;
  SendMessage(w, WM_COMMAND, CARD41_READ, 0);
  require(replace_questions == 2 && !np_hp41_has_global_label(app, "P") && np_hp41_has_global_label(app, "Q"),
          "OK replaces the open program");
  GetWindowTextW(np_pm.catalog, name, ARRAYSIZE(name));
  require(name[0] == 'Q', "Read Card must update the selected program before export");
  require(strstr(wand.snapshot, "XEQ \"Q\"") && !strstr(wand.snapshot, "XEQ \"P\""), "Wand CAT 1 follows Read Card");
  for (int raw = 0; raw <= 1; raw++) {
    require(GetTempPathW(MAX_PATH, export_wide), "temporary folder");
    wcscat(export_wide, raw ? L"np-read-back.raw" : L"np-read-back.txt");
    export_type = 1;
    SendMessage(np_pm.window, WM_COMMAND, NP_PM_FILE_OUT, 0);
    require(!wcscmp(export_suggestion, L"Q"), "both exports suggest Q");
    char saved[512] = "";
    f = _wfopen(export_wide, L"rb");
    require(f && fread(saved, 1, sizeof saved - 1, f), "read exported program");
    fclose(f);
    DeleteFileW(export_wide);
    require(raw ? saved[4] == 'Q' && saved[5] == 0x12 : strstr(saved, "\"Q\"") != NULL, "both exports contain Q");
  }
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  SendMessageW(np_pm.listing, EM_SETSEL, 0, 0);
  SendMessageW(np_pm.listing, EM_REPLACESEL, TRUE, (LPARAM)L"; typed\r\n");
  card[4] = 'R';
  f = fopen(state_open_path, "wb");
  require(f && fwrite(card, 1, sizeof card, f) == sizeof card && !fclose(f), "write third card");
  SendMessage(w, WM_COMMAND, CARD41_READ, 0);
  DeleteFileA(state_open_path);
  *state_open_path = 0;
  GetWindowTextW(np_pm.listing, name, ARRAYSIZE(name));
  require(np_hp41_has_global_label(app, "R") && wcsstr(name, L"; typed") && np_pm_has_edits() &&
          np_pm.changed_under_draft && !IsWindowEnabled(np_pm.apply) && np_pm_raw_blocked(), "keep draft over R");
  require(strstr(wand.snapshot, "XEQ \"R\"") != NULL, "Wand follows the live calculator even with a draft");
  return 0;
}
static int blank_card(HWND w) {
  sim_advance(app->sim, 300000);
  HMENU tools = capability_menus[1];
  export_cancelled = true;
  int unavailable = 0;
  for (int i=0;i<2;i++) {
    if (i) strcpy(app->shown.id,"label");
    SendMessage(w,WM_INITMENUPOPUP,(WPARAM)tools,0);
    SendMessage(w,WM_COMMAND,CARD_SAVE,0);
    unavailable += !export_dialogs && (GetMenuState(tools,CARD_SAVE,MF_BYCOMMAND)&MF_GRAYED);
  }
  *app->shown.id=0;
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  require(np_card_band(app) && !blank_questions, "unmodified power-on program takes a blank card");
  SendMessage(w,WM_INITMENUPOPUP,(WPARAM)tools,0);
  SendMessage(w,WM_COMMAND,CARD_SAVE,0);
  printf("Save disabled without a card: %d/2, file dialogs: %d\n",unavailable,export_dialogs);
  require(!(GetMenuState(tools,CARD_SAVE,MF_BYCOMMAND)&MF_GRAYED), "save a returned card");
  export_cancelled=false;
  GetTempPathA(sizeof state_open_path, state_open_path);
  strcat(state_open_path, "np-empty.prog");
  require(np_card_save(app, state_open_path), "save the empty card");
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  const char *program = "PROG 2\n84\n24\n";
  char why[256], *copy = NULL;
  require(np_hp65_import_text(app, program, why, sizeof why), "seed HP-65");
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  char before[4096], after[4096], live[4096];
  shown_program(before, sizeof before);
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  require(blank_questions == 1 && !np_card_band(app), "Insert Blank Card must ask before erasing the program");
  SendMessage(w, WM_COMMAND, CARD_OPEN, 0);
  DeleteFileA(state_open_path);
  char path[4096]="";
  require(!choose(w,path,false,card_open_filter()), "reject a missing card file");
  *state_open_path = 0;
  require(blank_questions == 2 && !np_card_band(app), "opening a blank file must ask too");
  require(card_default, "Insert Card defaults to .prog before checking that the file exists");
  require(np_hp65_card_text(app, &copy) && !strcmp(copy, program), "Cancel keeps the program");
  free(copy);
  sim_set_switch(app->sim, 1, 1);
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  require(blank_questions == 2 && app->card && !strcmp(app->card, program), "W/PRGM records without asking");
  sim_set_switch(app->sim, 1, 0);
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  require(!np_card_band(app) && blank_questions == 2, "removing does not ask");
  blank_answer = IDOK;
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  require(blank_questions == 3 && np_hp65_card_text(app, &copy) && !strcmp(copy, "PROG 0\n"), "OK reads the blank card");
  shown_program(after, sizeof after);
  live_program(live, sizeof live);
  require(strcmp(before, after) && !strcmp(after, live), "Insert Blank Card must refresh Program Memory");
  require(unavailable==2 && export_dialogs==1, "only a completed card opens the file dialog");
  free(copy);
  return 0;
}
static int program_memory_card(HWND w) {
  static char before[16384], shown[16384], now[16384], draft[16384];
  char path[MAX_PATH], data[MAX_PATH], line[256], status[256] = "";
  sim_advance(app->sim,300000);
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  require(IsWindow(np_pm.window) && np_pm.ready, "open Program Memory on the HP-67");
  shown_program(before, sizeof before);
  ListView_SetItemState(np_pm.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_REMOVE,0);
  require(*np_editor_action(&np_pm.editor, false), "an edit that is not applied");
  shown_program(draft, sizeof draft);
  source_file(path, sizeof path, "pacs/cards-hp67-97-business/BD-03A.xml");
  card_through(w, path);
  live_program(now, sizeof now);
  require(strcmp(before, now), "the card's program is in the calculator");
  shown_program(shown, sizeof shown);
  GetWindowTextA(np_pm.status, status, sizeof status);
  save_screen("program-memory-card",np_pm.window,0);
  require(!strcmp(shown,draft) && np_pm_has_edits(), "a program card keeps the draft");
  require(!IsWindowEnabled(np_pm.apply) && strstr(status,"Reload"), "warn about changed memory and disable Apply");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_APPLY,0);
  live_program(shown, sizeof shown);
  require(!strcmp(shown,now), "Apply cannot overwrite a program read from a card");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_RELOAD,0);
  shown_program(shown, sizeof shown);
  bool reader = !strcmp(shown, now) && !np_pm_has_edits();
  printf("after Reload Program Memory shows the %s program: %s\n", reader ? "card's" : "OLD", status);
  np_cl_show(w,&app,ui_font);
  require(np_cl.selected_library >= 0, "the Card Library has cards for the HP-67");
  strcpy(before, now);
  SendMessage(np_cl.window,WM_COMMAND,2102,0);
  pump(60);
  live_program(now, sizeof now);
  require(strcmp(before, now), "the Card Library loaded another program");
  shown_program(shown, sizeof shown);
  bool library = !strcmp(shown, now);
  printf("after the Card Library it shows the %s program\n", library ? "card's" : "OLD");
  SendMessage(np_cl.window,WM_CLOSE,0,0);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_APPLY,0);
  live_program(shown, sizeof shown);
  bool applied = !strcmp(shown, now);
  printf("after Apply the calculator has the %s program\n", applied ? "card's" : "OLD");
  fflush(stdout);
  require(applied, "Apply keeps the program the card brought");
  require(reader && library, "Program Memory shows the card's program");
  /* the same track marked as data */
  require(GetTempPathA(sizeof data - 16, data), "temporary folder");
  strcat(data, "data-card.xml");
  FILE *in = fopen(path, "r"), *out = fopen(data, "w");
  require(in && out, "write a data card");
  for (bool first = true; fgets(line, sizeof line, in);) {
    char *word = first ? strstr(line, "<word>3") : NULL;
    if (word) { word[6] = '1'; first = false; }
    fputs(line, out);
  }
  fclose(in); fclose(out);
  ListView_SetItemState(np_pm.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_REMOVE,0);
  card_through(w, data);
  require(*np_editor_action(&np_pm.editor, false), "a data card leaves the unapplied edits");
  puts("a data card leaves the unapplied edits");
  return 0;
}

static int program_memory_text(HWND w) {
  sim_advance(app->sim,300000);
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  require(IsWindow(np_pm.window) && np_pm.ready,"open Program Memory");
  require(!IsWindowEnabled(GetDlgItem(np_pm.window, NP_PM_EXPORT_ALL)), "Export All only on the 41");
  require(!strstr(np_pm.editor.message, "bytes"), "no bytes on the 25");
  /* A calculator that cannot be read: Export, Copy and Edit as Text say why. */
  sim_stop(app->sim);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_RELOAD,0);
  const int unread[] = {NP_PM_FILE_OUT, NP_PM_COPY, NP_PM_TEXT};
  for (int i = 0; i < 3; i++) {
    char said[256] = "";
    SetWindowTextA(np_pm.status, "");
    SendMessage(np_pm.window,WM_COMMAND,unread[i],0);
    GetWindowTextA(np_pm.status, said, sizeof said);
    require(!strcmp(said, "Could not read any program (the calculator paused, "
                          "or PRGM step 0 was unreachable)."), "an unreadable calculator is named");
  }
  save_screen("win-export-unread",np_pm.window,0);
  sim_start(app->sim);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_RELOAD,0);
  require(np_pm.ready, "read again once it runs");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_COPY,0);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_PASTE,0);
  require(np_pm_count() == 49, "clipboard round trip");
  /* Paste over typed text asks first, and Cancel keeps it; over text nobody touched it does not ask. */
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_TEXT,0);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_PASTE,0);
  require(!discard_questions && !IsWindowVisible(np_pm.listing), "untouched text is replaced without a question");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_TEXT,0);
  SendMessageW(np_pm.listing,EM_SETSEL,0,0);
  SendMessageW(np_pm.listing,EM_REPLACESEL,TRUE,(LPARAM)L"; typed\r\n");
  discard_answer = IDCANCEL;
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_PASTE,0);
  {
    char typed[16] = "";
    GetWindowTextA(np_pm.listing, typed, 8);
    bool kept = IsWindowVisible(np_pm.listing) && !strcmp(typed, "; typed");
    printf("typed text after Paste: %s, %d question(s)\n", kept ? "kept" : "LOST", discard_questions);
    fflush(stdout);
    require(kept && discard_questions == 1, "Paste asks before it replaces typed text");
  }
  discard_answer = IDOK;
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_PASTE,0);
  require(discard_questions == 2 && !IsWindowVisible(np_pm.listing) && np_pm_count() == 49, "OK pastes the listing");
  require(GetTempPathW(MAX_PATH, export_wide), "temporary folder");
  wcscat(export_wide, L"np-review-export.txt");
  export_type = 3;
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_FILE_OUT,0);
  require(wcsstr(export_filter, L"Nonpareil program listing (*.txt)|*.txt|"
                                L"Torsten Manz format (*.25)|*.25|"
                                L"Panamatik emulator program (*.txt)|*.txt|"), "25 file types");
  {
    char saved[64] = "";
    FILE *f = _wfopen(export_wide, L"rb");
    require(f && fread(saved, 1, sizeof saved - 1, f), "read the Panamatik file");
    fclose(f);
    require(!strncmp(saved, "HP25\n\nPROGRAM 1\nNAME ", 21), "Panamatik file heading");
    DeleteFileW(export_wide);
  }
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_TEXT,0);
  require(IsWindowVisible(np_pm.listing),"edit listing");
  SetWindowTextW(np_pm.listing,L"model: 25\r\n01  99 99");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_ACCEPT,0);
  require(np_pm_count() == 49 && IsWindowVisible(np_pm.listing), "invalid listing keeps draft");
  char status[256] = "";
  GetWindowTextA(np_pm.status, status, sizeof status);
  require(!strncmp(status, "Error: ", 7) && !strstr(status + 7, "Error: "), "a refused listing is marked, once");
  SetWindowTextW(np_pm.listing,L"model: 25\r\n01  decimal  73");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_ACCEPT,0);
  require(np_pm_count() == 1 && !strcmp(np_pm.editor.draft->row[0].mnemonic, "."),
          "decimal point import");
  check_step_cell(0);
  ListView_SetItemState(np_pm.list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
  SetFocus(np_pm.list);
  SendMessage(np_pm.list,WM_KEYDOWN,VK_F2,0);
  check_step_cell(0);
  HWND field = np_pm.inline_edit;
  require(field!=NULL,"F2 opens in-place edit");
  require(!ListView_GetEditControl(np_pm.list), "step label is painted while code editor is open");
  RedrawWindow(np_pm.window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("win-in-place",np_pm.window,0);
  SetWindowTextA(field,"31");
  SetFocus(np_pm.list);
  require(!strcmp(np_pm.editor.draft->row[0].codes, "31"), "inline edit commits");
  check_step_cell(0);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_APPLY,0);
  require(!strcmp(np_pm.editor.draft->row[0].codes, "31"), "edited instruction read from ROM");
  GetWindowTextA(np_pm.status, status, sizeof status);
  require(strncmp(status, "Error: ", 7), "a good apply is not marked");
  NMITEMACTIVATE hit = {.hdr = {np_pm.list, NP_PM_LIST, NM_DBLCLK}, .iItem = 0, .iSubItem = 2};
  SendMessage(np_pm.window, WM_NOTIFY, NP_PM_LIST, (LPARAM)&hit);
  HWND combo = np_pm.inline_edit;
  require(combo && np_pm.inline_picker, "double click mnemonic opens row combo");
  COMBOBOXINFO info = {.cbSize = sizeof info};
  require(GetComboBoxInfo(combo,&info), "combo has an editable filter");
  for (const WCHAR *q=L"GTO"; *q; q++) SendMessageW(info.hwndItem,WM_CHAR,*q,0);
  WCHAR query[144];
  GetWindowTextW(info.hwndItem,query,144);
  require(!wcscmp(query,L"GTO") && SendMessage(combo,CB_GETCOUNT,0,0)>1,
          "typing successive characters filters the instruction list");
  RedrawWindow(np_pm.window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  UpdateWindow(info.hwndList);
  MSG pending;
  while (PeekMessage(&pending,NULL,0,0,PM_REMOVE)) {
    TranslateMessage(&pending);
    DispatchMessage(&pending);
  }
  require(IsWindowVisible(combo) && IsWindowVisible(info.hwndList), "filtered in-row picker remains visible");
  save_screen("win-mnemonic-filter",np_pm.window,0);
  SendMessage(info.hwndItem,EM_SETSEL,0,-1);
  for (const WCHAR *q=L"73: ."; *q; q++) SendMessageW(info.hwndItem,WM_CHAR,*q,0);
  require(SendMessage(combo,CB_GETCOUNT,0,0)==1,"filter to the decimal instruction");
  SendMessage(combo,CB_SETCURSEL,0,0);
  SendMessage(info.hwndItem,WM_KEYDOWN,VK_RETURN,0);
  require(!strcmp(np_pm.editor.draft->row[0].codes, "73"),
          "filtered item maps to original catalog code");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_UNDO,0);
  require(!strcmp(np_pm.editor.draft->row[0].codes, "31"), "undo restores previous instruction");
  SendMessage(np_pm.window, WM_NOTIFY, NP_PM_LIST, (LPARAM)&hit);
  combo=np_pm.inline_edit;
  require(GetComboBoxInfo(combo,&info),"reopen picker");
  SetWindowTextW(info.hwndItem,L"ZZZZ-invalid");
  SendMessage(np_pm.window,WM_COMMAND,MAKEWPARAM(NP_PM_ROW_PICKER,CBN_EDITCHANGE),(LPARAM)combo);
  require(!SendMessage(combo,CB_GETCOUNT,0,0),"unknown mnemonic has zero matches");
  SendMessage(info.hwndItem,WM_KEYDOWN,VK_RETURN,0);
  require(!strcmp(np_pm.editor.draft->row[0].codes, "31"), "invalid input preserves the draft");
  puts("PASS owner-drawn mnemonic dropdown, filter, validation, and Undo");
  puts("PASS Windows Program Memory clipboard, atomic validation, period, inline editing and Apply");
  return 0;
}

static int named_variant(HWND w) {
  const np_known_calculator *requested = np_known_folder(&known_calculators,"35-v2");
  require(requested != NULL, "requested folder is in the catalog");
  printf("Remembered 35-v1, requested /model 35-v2, opened %s\n",app->kml->label);
  return !same_path(current_skin,requested->path);
}

static void history_shortcut(UINT key) {
  ctrl_state(true);
  MSG message = {.hwnd = np_pm.list, .message = WM_KEYDOWN, .wParam = key};
  require(np_win32_program_memory_message(&message), "editor handles Ctrl history shortcut");
  ctrl_state(false);
}

static int program_catalog_rows(HWND w) {
  sim_advance(app->sim, 300000);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  bool hp41 = np_pm.editor.kind == NP_PROGMEM_HP41_CATALOG;
  require(np_pm.ready && np_pm.catalog && np_pm.mnemonic_picker, "catalog opens in shared editor");
  if (!hp41) {
    SendMessageW(np_pm.catalog, CB_SETCURSEL, 2, 0);
    SendMessageW(np_pm.window, WM_COMMAND, MAKEWPARAM(NP_PM_PROGRAM, CBN_SELCHANGE),
                 (LPARAM)np_pm.catalog);
  }
  SendMessageW(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  SetWindowTextW(np_pm.listing, hp41 ? L"LBL \"ROW\"\r\n1\r\nEND" : L"model: 95c\r\nC-001  1");
  SendMessageW(np_pm.window, WM_COMMAND, NP_PM_ACCEPT, 0);
  int at = hp41 ? 1 : 0;
  ListView_SetItemState(np_pm.list, at, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  SendMessageW(np_pm.list, WM_KEYDOWN, VK_F2, 0);
  require(np_pm.inline_edit != NULL, "F2 on catalog row");
  SetWindowTextW(np_pm.inline_edit, hp41 ? L"12" : L"2");
  SendMessageW(np_pm.inline_edit, WM_KEYDOWN, VK_RETURN, 0);
  require(!strcmp(np_pm.editor.draft->row[at].mnemonic, "2"), "row code maps to digit 2");
  SendMessageW(np_pm.window, WM_COMMAND, NP_PM_REMOVE, 0);
  history_shortcut('Z');
  require(!strcmp(np_pm.editor.draft->row[at].mnemonic, "2"), "undo deletion");
  SendMessageW(np_pm.window, WM_COMMAND, NP_PM_UNDO, 0);
  require(!strcmp(np_pm.editor.draft->row[at].mnemonic, "1"), "undo replacement");
  history_shortcut('Y');
  require(!strcmp(np_pm.editor.draft->row[at].mnemonic, "2"), "redo replacement");
  SendMessageW(np_pm.window, WM_COMMAND, NP_PM_APPLY, 0);
  require(!*np_editor_action(&np_pm.editor, false) &&
              !strcmp(np_pm.editor.draft->row[at].mnemonic, "2"),
          "Apply writes the selected program and clears history");
  ListView_SetItemState(np_pm.list, at, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  NMITEMACTIVATE hit = {.hdr = {np_pm.list, NP_PM_LIST, NM_DBLCLK}, .iItem = at, .iSubItem = 2};
  SendMessageW(np_pm.window, WM_NOTIFY, NP_PM_LIST, (LPARAM)&hit);
  COMBOBOXINFO info = {.cbSize = sizeof info};
  require(GetComboBoxInfo(np_pm.inline_edit, &info), "row mnemonic combo");
  SetWindowTextW(info.hwndItem, hp41 ? L"SIN" : L"JUMP");
  SendMessageW(np_pm.window, WM_COMMAND, MAKEWPARAM(NP_PM_ROW_PICKER, CBN_EDITCHANGE),
               (LPARAM)np_pm.inline_edit);
  require(SendMessageW(np_pm.inline_edit, CB_GETCOUNT, 0, 0) > 1,
          "catalog filter has matching instructions");
  RedrawWindow(np_pm.window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  UpdateWindow(info.hwndList);
  MSG pending;
  while (PeekMessage(&pending, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&pending);
    DispatchMessage(&pending);
  }
  save_screen(hp41 ? "win-41-rows" : "win-95c-rows", np_pm.window, 0);
  printf("PASS %s selected program, F2, mnemonic filter, deletion, two undos, redo and ROM Apply\n",
         np_pm_model());
  return 0;
}

/* Torsten Manz's HP-15C Simulator stores UTF-16 with a byte order mark. */
static int program_memory_formats(HWND w) {
  sim_advance(app->sim,300000);
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  require(IsWindow(np_pm.window) && np_pm.ready,"open Program Memory");
  require(GetTempPathW(MAX_PATH, export_wide), "temporary folder");
  wcscat(export_wide, L"np-review-export.15c");
  export_type = 3;
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_FILE_OUT,0);
  require(wcsstr(export_filter, L"|NutEm/PC listing (*.15Clst)|*.15Clst|"
                                L"Torsten Manz format (HP-15C Simulator, JRPN, VoyagerCalc) (*.15c)|*.15c|"
                                L"RLM-15C (*.15c)|*.15c|"), "15c file types");
  unsigned char saved[512] = {0};
  FILE *f = _wfopen(export_wide, L"rb");
  size_t n = f ? fread(saved, 1, sizeof saved, f) : 0;
  if (f) fclose(f);
  require(n > 8 && !memcmp(saved, "\xff\xfe#\0 \0-\0", 8), "UTF-16 simulator file");
  DeleteFileW(export_wide);
  printf("PASS HP-15C export file types and the UTF-16 simulator file\n");
  return 0;
}


/* the HP-16C file from JRPN: Program Memory lists it as the Program Debugger does, its text in DejaVu
   Sans Mono, and exports the 16C's simulator file. Screenshots (NP_REVIEW_SCREENSHOTS): the step list and the listing being edited. */
static void program_memory_pump(void);
/* Program Memory and the Program Debugger: one frame, one header row, the same text in each row, one font. */
static void program_windows_alike(HWND w, const char *model, const WCHAR *code, const WCHAR *first) {
  SendMessage(w,WM_COMMAND,PROGRAM_DEBUGGER,0);
  require(IsWindow(pd.window) && IsWindowVisible(pd.window), "open the Program Debugger");
  const LONG_PTR frame = WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
  LONG_PTR style = GetWindowLongPtr(pd.window, GWL_STYLE) & frame;
  require(style == (GetWindowLongPtr(np_pm.window, GWL_STYLE) & frame) &&
          !(style & (WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) && (style & WS_THICKFRAME) &&
          (GetWindowLongPtr(pd.window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) &&
          !SendMessage(pd.window, WM_GETICON, ICON_SMALL, 0), "the debugger has the sizable frame of Program Memory");
  HWND header = ListView_GetHeader(np_pm.list);
  const WCHAR *want[] = {L"Step", code, L"Mnemonic"};
  for (int i = 0; i < 3; i++) {
    WCHAR one[64] = L"", two[64] = L"";
    HDITEMW a = {.mask = HDI_TEXT, .pszText = one, .cchTextMax = 64}, b = {.mask = HDI_TEXT, .pszText = two, .cchTextMax = 64};
    SendMessageW(header, HDM_GETITEMW, i, (LPARAM)&a);
    SendMessageW(ListView_GetHeader(pd.list), HDM_GETITEMW, i + 1, (LPARAM)&b);
    require(!wcscmp(one, want[i]) && !wcscmp(two, want[i]), "both windows have the same header row");
  }
  int rows = ListView_GetItemCount(pd.list);
  require(rows == np_pm_count() && rows > 0, "both windows list the same steps");
  for (int i = 0; i < rows; i++)
    for (int c = 0; c < 3; c++) {
      WCHAR cell[1024] = L"", listed[1024] = L"";
      LVITEMW item = {.iSubItem = c, .pszText = cell, .cchTextMax = 1024};
      SendMessageW(np_pm.list, LVM_GETITEMTEXTW, i, (LPARAM)&item);
      item = (LVITEMW){.iSubItem = c + 1, .pszText = listed, .cchTextMax = 1024};
      SendMessageW(pd.list, LVM_GETITEMTEXTW, i, (LPARAM)&item);
      /* On an HP-41 the debugger shows the bytes in memory, with links and distances; the editor what Apply writes. */
      if ((c != 1 || wcscmp(code, L"Opcode (hex)")) && wcscmp(cell, listed)) {
        fprintf(stderr, "step %d column %d: \"%ls\" and \"%ls\"\n", i + 1, c, cell, listed);
        require(false, "a step reads the same in both windows");
      }
      if (!i && !c) require(!wcscmp(listed, first), "the first step number");
    }
  /* The header inside the frame, then rows of one height, at the scale of this screen. */
  RECT memory_row, debugger_row, memory_head, debugger_head;
  GetWindowRect(header, &memory_head);
  GetWindowRect(ListView_GetHeader(pd.list), &debugger_head);
  MapWindowPoints(NULL, np_pm.list, (POINT *)&memory_head, 2);
  MapWindowPoints(NULL, pd.list, (POINT *)&debugger_head, 2);
  require(ListView_GetItemRect(np_pm.list, ListView_GetTopIndex(np_pm.list), &memory_row, LVIR_BOUNDS) &&
          ListView_GetItemRect(pd.list, ListView_GetTopIndex(pd.list), &debugger_row, LVIR_BOUNDS), "a row's place");
  printf("%d dpi: headers %ld-%ld and %ld-%ld, first rows %ld-%ld and %ld-%ld\n", np_pm_px(96), memory_head.top,
         memory_head.bottom, debugger_head.top, debugger_head.bottom, memory_row.top, memory_row.bottom,
         debugger_row.top, debugger_row.bottom);
  require(memory_head.top == debugger_head.top && memory_head.bottom == debugger_head.bottom && memory_head.top >= 0,
          "the header is inside the frame in both windows");
  require(memory_row.top == debugger_row.top && memory_row.bottom == debugger_row.bottom &&
          memory_row.bottom - memory_row.top == np_step_row_height(pd.window, pd.font, ui_font), "both windows have one row height");
  require(((GetWindowLongPtr(np_pm.list, GWL_EXSTYLE) ^ GetWindowLongPtr(pd.list, GWL_EXSTYLE)) & (WS_EX_CLIENTEDGE | WS_EX_STATICEDGE)) == 0,
          "both lists have one frame");
  LOGFONTW memory, debugger_face;
  GetObjectW((HFONT)SendMessageW(np_pm.list, WM_GETFONT, 0, 0), sizeof memory, &memory);
  GetObjectW((HFONT)SendMessageW(pd.list, WM_GETFONT, 0, 0), sizeof debugger_face, &debugger_face);
  require(!wcscmp(memory.lfFaceName, debugger_face.lfFaceName) && memory.lfHeight == debugger_face.lfHeight,
          "both windows have one font");
  /* A breakpoint is still set from a clicked row. */
  if (np_theme.dark) np_theme_window(pd.window, 0);
  int row = rows > 3 ? 3 : rows - 1;
  RECT item;
  ListView_EnsureVisible(pd.list, row, FALSE);
  ListView_GetItemRect(pd.list, row, &item, LVIR_BOUNDS);
  LPARAM at = MAKELPARAM(item.left + 6, (item.top + item.bottom) / 2);
  SendMessage(pd.list, WM_LBUTTONDOWN, MK_LBUTTON, at);
  SendMessage(pd.list, WM_LBUTTONUP, 0, at);
  SendMessage(pd.window, WM_COMMAND, DB_TOGGLE, 0);
  sim_program_position target = {pd.program, (unsigned)row + 1};
  require(sim_program_breakpoint(app->sim, target) == 1, "a breakpoint on the clicked step");
  char name[80];
  program_memory_pump();
  snprintf(name, sizeof name, "win-program-debugger-%s", model);
  save_screen(name, pd.window, 0);
  RECT area;
  GetWindowRect(pd.window, &area);
  SetWindowPos(pd.window, NULL, 0, 0, np_pm_px(360), np_pm_px(420), SWP_NOMOVE | SWP_NOZORDER);
  program_memory_pump();
  snprintf(name, sizeof name, "win-program-debugger-%s-narrow", model);
  save_screen(name, pd.window, 0);
  SetWindowPos(pd.window, NULL, 0, 0, area.right - area.left, area.bottom - area.top, SWP_NOMOVE | SWP_NOZORDER);
  SendMessage(pd.window, WM_COMMAND, DB_TOGGLE, 0);
  SendMessage(pd.window, WM_COMMAND, DB_TOGGLE, 0);
  DestroyWindow(pd.window);
}
/* The two program windows on an HP-41 whose program has run, so that its GTO carries a distance, on an HP-65,
   whose memory ends in NOP, on an HP-95C and with the 224 steps of an HP-67. */
static int program_windows_case(HWND w) {
  sim_advance(app->sim, 300000);
  bool hp41 = !strncmp(app->kml->model, "41", 2);
  if (hp41) {
    static const uint8_t code[] = {0xc0,0,0xf4,0,'G','C','D', 0x01, 0x67, 0xb2,0x50, 0x4b, 0x76, 0x71, 0xb1,0x04,
                                   0x02, 0x40, 0xc0,0,0x0d};
    char error[160] = "";
    require(np_hp41_append_program(app, code, sizeof code, true, error, sizeof error), error);
    /* XEQ ALPHA GCD ALPHA */
    static const int keys[] = {32, 4, 'G', 'C', 'D', 4};
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
      for (int down = 1; down >= 0; down--) {
        if (keys[i] > 64) np_key(app, keys[i], down); else sim_key(app->sim, keys[i], down);
        sim_advance(app->sim, down ? 1000 : 5000);
      }
    sim_advance(app->sim, 30000);
    uint8_t stored[64] = {0};
    size_t length = np_hp41_program_bytes(app, 0, stored, sizeof stored), at = 0;
    while (at + 1 < length && stored[at] != 0xb2) at++;
    if (at + 1 >= length || !stored[at + 1]) {
      fprintf(stderr, "display \"%s\", bytes", np_display_text(app));
      for (size_t i = 0; i < length; i++) fprintf(stderr, " %02X", stored[i]);
      fputc('\n', stderr);
    }
    require(at + 1 < length && stored[at + 1], "the run stored the distance of GTO 01");
  }
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  require(IsWindow(np_pm.window) && np_pm.ready, "open Program Memory");
  if (np_pm.editor.kind == NP_PROGMEM_HP95C_SLOTS) {
    require(np_editor_import(&np_pm.editor, "model: 95c\nA-001  1\nA-002  2\n") && np_editor_apply(&np_pm.editor, ""),
            np_pm.editor.message);
    SendMessage(np_pm.window, WM_COMMAND, NP_PM_RELOAD, 0);
  }
  if (hp41)
    require(!strcmp(np_pm.editor.draft->row[3].mnemonic, "GTO 01") && strstr(np_pm.editor.message, "11 steps"),
            np_pm.editor.message);
  if (!strcmp(app->kml->model, "65"))
    require(np_pm_count() == 100 && !strstr(np_pm.editor.message, "100 steps") &&
            strstr(np_pm.editor.message, "then NOP to the end"), np_pm.editor.message);
  program_memory_pump();
  char name[80];
  snprintf(name, sizeof name, "win-program-memory-%s", app->kml->model);
  save_screen(name, np_pm.window, 0);
  program_windows_alike(w, app->kml->model, hp41 ? L"Opcode (hex)" : L"Key code",
                        hp41 || !strcmp(app->kml->model, "65") ? L"01" : *app->kml->model == '9' ? L"A-001" : L"001");
  if (np_theme.panel && np_theme.field) {
    np_theme_mode(true);
    np_theme_window(np_pm.window, 0);
    snprintf(name, sizeof name, "%s-dark", app->kml->model);
    program_windows_alike(w, name, hp41 ? L"Opcode (hex)" : L"Key code",
                          hp41 || !strcmp(app->kml->model, "65") ? L"01" : *app->kml->model == '9' ? L"A-001" : L"001");
    ShowWindow(np_pm.window, SW_HIDE); /* repaint what the debugger covered */
    ShowWindow(np_pm.window, SW_SHOW);
    program_memory_pump();
    snprintf(name, sizeof name, "win-program-memory-%s-dark", app->kml->model);
    save_screen(name, np_pm.window, 0);
  }
  printf("PASS %s Program Memory and Program Debugger alike\n", app->kml->model);
  return 0;
}
static int program_memory_16c(HWND w) {
  sim_advance(app->sim,300000);
  FILE *sample = fopen("tests/jrpn-16c-towers.txt", "rb");
  static char text[1 << 16];
  size_t length = sample ? fread(text, 1, sizeof text - 1, sample) : 0;
  if (sample) fclose(sample);
  require(length > 0, "read the JRPN sample");
  static np_program program;
  static np_prog_report result;
  char error[256] = "";
  np_prog_options options = {.clear = true, .recover = true};
  require(np_program_read_listing(text, "16c", false, &program, error, sizeof error), error);
  require(np_program_load(app, &program, &options, &result) >= 0, "load the 16C program");
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  require(IsWindow(np_pm.window) && np_pm.ready,"open Program Memory");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_RELOAD,0);
  require(np_pm_count() == 91, "the 91 steps are listed");
  LOGFONTW face;
  require(GetObjectW((HFONT)SendMessageW(np_pm.list, WM_GETFONT, 0, 0), sizeof face, &face) &&
          !wcscmp(face.lfFaceName, L"Consolas"), "the step list has the font of the Program Debugger");
  require(GetObjectW((HFONT)SendMessageW(np_pm.listing, WM_GETFONT, 0, 0), sizeof face, &face) &&
          !wcscmp(face.lfFaceName, L"DejaVu Sans Mono"), "the listing is in DejaVu Sans Mono");
  /* The font is fixed-width: an i and an M take as many pixels, symbols included. */
  HDC dc = GetDC(np_pm.listing);
  HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(np_pm.listing, WM_GETFONT, 0, 0));
  SIZE narrow, wide, arrow;
  GetTextExtentPoint32W(dc, L"i", 1, &narrow);
  GetTextExtentPoint32W(dc, L"M", 1, &wide);
  GetTextExtentPoint32W(dc, L"⬇", 1, &arrow);
  SelectObject(dc, old);
  ReleaseDC(np_pm.listing, dc);
  require(narrow.cx == wide.cx && arrow.cx == wide.cx, "one width for i, M and R-down-arrow");
  program_memory_pump();
  save_screen("win-program-list-16c", np_pm.window, 0);
  program_windows_alike(w, "16c", L"Key code", L"001");
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_TEXT,0);
  require(IsWindowVisible(np_pm.listing),"edit listing");
  program_memory_pump();
  save_screen("win-program-text-16c", np_pm.window, 0);
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_CANCEL,0);
  require(GetTempPathW(MAX_PATH, export_wide), "temporary folder");
  wcscat(export_wide, L"np-review-export.16c");
  export_type = 3;
  SendMessage(np_pm.window,WM_COMMAND,NP_PM_FILE_OUT,0);
  require(wcsstr(export_filter, L"Torsten Manz format (JRPN, VoyagerCalc) (*.16c)|*.16c|"), "16c file type");
  unsigned char saved[1 << 14] = {0};
  FILE *f = _wfopen(export_wide, L"rb");
  size_t n = f ? fread(saved, 1, sizeof saved - 1, f) : 0;
  if (f) fclose(f);
  require(n > 90 && !memcmp(saved, "#  Program produced by", 21) && strstr((char *)saved, "   001 { 43 22  A } g LBL A\r\n"),
          "the 16C file is UTF-8 in the simulator's layout");
  DeleteFileW(export_wide);
  printf("PASS HP-16C listing in DejaVu Sans Mono and the JRPN file type\n");
  return 0;
}

/* An HP-41 program from the Program Library (lva.txt beside the test), in the
   window's list view and while its listing is edited, as the two mockups show them. */
static void program_memory_pump(void) {
  RedrawWindow(np_pm.window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  MSG pending;
  while (PeekMessage(&pending, NULL, 0, 0, PM_REMOVE)) {
    TranslateMessage(&pending);
    DispatchMessage(&pending);
  }
}
static int program_memory_layout(HWND w) {
  sim_advance(app->sim, 300000);
  static char text[65536];
  FILE *f = fopen("lva.txt", "rb");
  require(f != NULL, "lva.txt beside the test");
  text[fread(text, 1, sizeof text - 1, f)] = 0;
  fclose(f);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  require(np_pm.ready && np_pm.editor.kind == NP_PROGMEM_HP41_CATALOG, "41 Program Memory opens");
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  require(np_pm_show_text(text), "listing text");
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_ACCEPT, 0);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_APPLY, 0);
  WCHAR program[96] = L"";
  GetWindowTextW(np_pm.catalog, program, 96);
  printf("program %ls, %d rows: %s\n", program, np_pm_count(), np_pm.editor.message);
  require(!wcsncmp(program, L"LVA (113 bytes)", 15), "LVA applied and selected");
  ListView_SetItemState(np_pm.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  SetFocus(np_pm.list);
  program_memory_pump();
  save_screen("pm-41-list", np_pm.window, 0);
  /* 494: the bytes next to the steps. */
  require(strstr(np_pm.editor.message, " steps, ") && strstr(np_pm.editor.message, " bytes."),
          "the 41 counts bytes next to steps");
  /* 496: top to bottom, the program, the transfer row, the steps, the instruction list, the
     editing row and the status line; the groups are separated. */
  RECT r;
  int top_of[6];
  const int order[] = {NP_PM_PROGRAM, NP_PM_TEXT, NP_PM_LIST, NP_PM_MNEMONIC, NP_PM_RELOAD,
                       NP_PM_STATUS};
  for (int i = 0; i < 6; i++) {
    GetWindowRect(GetDlgItem(np_pm.window, order[i]), &r);
    top_of[i] = r.top;
    require(!i || top_of[i] > top_of[i - 1], "Program Memory rows in the mockups' order");
  }
  RECT client, status;
  GetClientRect(np_pm.window, &client);
  GetClientRect(np_pm.status, &status);
  require(status.bottom <= 20, "the status line is one line");
  const int same_row[][2] = {{NP_PM_TEXT, NP_PM_PASTE}, {NP_PM_RELOAD, NP_PM_APPLY}};
  for (int i = 0; i < 2; i++) {
    RECT a, b;
    GetWindowRect(GetDlgItem(np_pm.window, same_row[i][0]), &a);
    GetWindowRect(GetDlgItem(np_pm.window, same_row[i][1]), &b);
    require(a.top == b.top && a.left < b.left, "a button row");
  }
  for (int i = 0; i < NP_PM_SEPARATORS; i++)
    require(np_pm.separator[i] && IsWindowVisible(np_pm.separator[i]), "group separators");
  char label[64];
  const struct { int id; const char *text; } labels[] = {
      {NP_PM_INSERT, "&Insert Step"}, {NP_PM_CHANGE, "&Change Step"},
      {NP_PM_REMOVE, "Re&move Step"}, {NP_PM_EXPORT_ALL, "Export All..."}};
  for (int i = 0; i < 4; i++) {
    GetDlgItemTextA(np_pm.window, labels[i].id, label, sizeof label);
    require(!strcmp(label, labels[i].text), "the button labels");
  }
  require(IsWindowEnabled(GetDlgItem(np_pm.window, NP_PM_EXPORT_ALL)), "Export All on the 41");
  require(!IsWindowVisible(GetDlgItem(np_pm.window, NP_PM_ACCEPT)) &&
              !IsWindowVisible(GetDlgItem(np_pm.window, NP_PM_CANCEL)),
          "no Convert Text to Steps button outside the listing editor");
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  require(IsWindowVisible(np_pm.listing), "listing editor opens");
  require(!IsWindowEnabled(GetDlgItem(np_pm.window, NP_PM_TEXT)), "Edit as Text disabled while editing");
  GetDlgItemTextA(np_pm.window, NP_PM_TEXT, label, sizeof label);
  require(!strcmp(label, "Edit as Text"), "Edit as Text keeps its label");
  require(IsWindowVisible(GetDlgItem(np_pm.window, NP_PM_CANCEL)) &&
              IsWindowVisible(GetDlgItem(np_pm.window, NP_PM_ACCEPT)),
          "the Cancel / Convert Text to Steps bar");
  RECT bar, text_box;
  GetWindowRect(GetDlgItem(np_pm.window, NP_PM_ACCEPT), &bar);
  GetWindowRect(np_pm.listing, &text_box);
  require(bar.bottom <= text_box.top, "the bar sits above the listing");
  {
    /* The wording, wide enough for its words. */
    HWND accept = GetDlgItem(np_pm.window, NP_PM_ACCEPT);
    GetWindowTextA(accept, label, sizeof label);
    require(!strcmp(label, "Convert Text to Steps"), "the bar's button reads Convert Text to Steps");
    HDC dc = GetDC(accept);
    HGDIOBJ old = SelectObject(dc, (HGDIOBJ)SendMessage(accept, WM_GETFONT, 0, 0));
    SIZE words;
    GetTextExtentPoint32A(dc, label, (int)strlen(label), &words);
    SelectObject(dc, old);
    ReleaseDC(accept, dc);
    require(bar.right - bar.left > words.cx, "Convert Text to Steps fits its button");
  }
  require(!IsWindowEnabled(np_pm.reload) && !IsWindowEnabled(np_pm.apply) &&
              !IsWindowEnabled(np_pm.mnemonic_picker),
          "step editing waits for the listing");
  program_memory_pump();
  save_screen("pm-41-editing", np_pm.window, 0);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_CANCEL, 0);
  require(!IsWindowVisible(np_pm.listing) && IsWindowVisible(np_pm.list) &&
              !IsWindowVisible(GetDlgItem(np_pm.window, NP_PM_CANCEL)) &&
              IsWindowEnabled(GetDlgItem(np_pm.window, NP_PM_TEXT)),
          "Cancel closes the bar");
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_ACCEPT, 0);
  require(!IsWindowVisible(np_pm.listing) && !IsWindowVisible(GetDlgItem(np_pm.window, NP_PM_ACCEPT)),
          "Convert Text to Steps closes the bar");
  /* 495: .raw through Program Memory, as Get and Put HP-41 User Programs did. */
  uint8_t code[8192];
  size_t length = np_hp41_all_program_bytes(app, code, sizeof code);
  require(length > 100, "Export All's bytes");
  f = fopen("two-programs.raw", "rb");
  require(f != NULL, "two-programs.raw beside the test");
  uint8_t two[8192];
  size_t two_length = fread(two, 1, sizeof two, f);
  fclose(f);
  int programs = (int)SendMessageW(np_pm.catalog, CB_GETCOUNT, 0, 0);
  np_pm_import_raw(two, two_length);
  GetWindowTextA(np_pm.status, label, sizeof label);
  printf("raw import: %s\n", label);
  require((int)SendMessageW(np_pm.catalog, CB_GETCOUNT, 0, 0) == programs + 2 &&
              !strcmp(label, "Imported 2 programs."),
          ".raw import adds both programs");
  require((int)SendMessageW(np_pm.catalog, CB_GETCURSEL, 0, 0) == programs && np_pm.ready &&
              strstr(np_pm.editor.draft->row[0].mnemonic, "\"AA\""),
          "the first imported program is shown");
  require(np_hp41_all_program_bytes(app, code, sizeof code) > length, "Export All grows");
  program_memory_pump();
  save_screen("pm-41-imported", np_pm.window, 0);
  ListView_SetItemState(np_pm.list, 1, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_REMOVE, 0);
  require(np_pm_raw_blocked(), "a .raw export waits for Apply");
  HMENU file = GetSubMenu(GetMenu(w), 0);
  for (int i = 0; i < GetMenuItemCount(file); i++) {
    GetMenuStringA(file, (UINT)i, label, sizeof label, MF_BYPOSITION);
    require(!strstr(label, "User Programs") && !strstr(label, "Program Catalog"),
            "File has no HP-41 program items");
  }
  puts("PASS Program Memory layout, listing bar, bytes, .raw import and Export All");
  return 0;
}

static int maximize_proportions(HWND w) {
  const char *models[]={"91","92","95c","97"};
  int free_bounds[4];
  for (unsigned i=0; i<sizeof models/sizeof models[0]; i++) {
    char path[128];
    snprintf(path,sizeof path,"build/all-calculators/%s-adaptive/%s.kml",models[i],models[i]);
    require(load(w,path),"load adaptive Topcat");
    if (!keep_proportions) SendMessage(w,WM_COMMAND,KEEP_PROPORTIONS,0);
    ShowWindow(w,SW_MAXIMIZE);
    require(IsZoomed(w),"maximize");
    RECT client,content;
    GetClientRect(w,&client);
    content_rect(w,&content);
    double scale=fmin(client.right/(double)base_width(),
                      (client.bottom-np_cl_strip_height())/(double)base_height());
    require(abs(app->width-lround(base_width()*scale))<=1 &&
            abs(app->height-lround(base_height()*scale))<=1,"maximized design aspect");
    printf("%s client %ldx%ld face %dx%d at %ld,%ld\n",
           models[i],client.right,client.bottom,app->width,app->height,content.left,content.top);
    char name[48];
    snprintf(name,sizeof name,"maximize-%s",models[i]);
    if (getenv("NP_REVIEW_SCREENSHOTS")) {
      int width,height;
      uint32_t *pixels=client_pixels(w,&width,&height);
      require(pixels!=NULL,"capture maximized window");
      save_review_bitmap(name,pixels,width,height);
      free(pixels);
    }
    SendMessage(w,WM_COMMAND,KEEP_PROPORTIONS,0);
    require(app->width==client.right && app->height==client.bottom-np_cl_strip_height(),
            "turn off proportions while maximized");
    int body[5];
    require(np_face_rect(app,app->width,app->height,body),"unlocked face bounds");
    if (i==0) printf("Free stretch %d x %d at %d,%d\n",body[2],body[3],body[0],body[1]);
    if (i==0) memcpy(free_bounds,body,sizeof free_bounds);
    else require(!memcmp(free_bounds,body,sizeof free_bounds),"same Topcat free-stretch bounds");
    SendMessage(w,WM_COMMAND,KEEP_PROPORTIONS,0);
    require(abs(app->width-lround(base_width()*scale))<=1,"refit without restoring");
    ShowWindow(w,SW_RESTORE);
  }
  return 0;
}

static void register_keys(const int *codes, size_t count) {
  for (size_t i = 0; i < count; i++) {
    sim_key(app->sim, codes[i], true);
    sim_advance(app->sim, 4000);
    sim_key(app->sim, codes[i], false);
    sim_advance(app->sim, 70000);
  }
}

/* Cases that expect the default start from it, whatever ran before. */
static void stack_forget_edit_mode(void) {
  review_stack_edit_mode_saved = 0;
}

static void check_register_width(const char *name, const char *expected, RECT initial) {
  refresh_user_stack();
  HWND list = GetDlgItem(user_stack_window, STACK_LIST);
  RECT client, frame;
  GetClientRect(list, &client);
  GetWindowRect(user_stack_window, &frame);
  int extent = SendMessage(list, LB_GETHORIZONTALEXTENT, 0, 0);
  int rows = SendMessage(list, LB_GETCOUNT, 0, 0);
  int match = -1;
  for (int i = 0; i < rows; i++) {
    char line[260];
    SendMessageA(list, LB_GETTEXT, i, (LPARAM)line);
    if (strstr(line, expected)) { match = i; printf("%s: %s\n", name, line); break; }
  }
  require(match >= 0, expected);
  printf("%s: %d rows, list client %ld, extent %d, opening frame %ld x %ld\n",
         name, rows, client.right, extent, frame.right-frame.left, frame.bottom-frame.top);
  require(EqualRect(&frame, &initial), "opening size already fits the widest register");
  require(extent <= client.right && !(GetWindowLong(list,GWL_STYLE) & WS_HSCROLL),
          "registers fit without horizontal scrolling");
  SendMessage(list, LB_SETCURSEL, match, 0);
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen(name,user_stack_window,0);
}

static int register_width(HWND w) {
  stack_forget_edit_mode();
  const int on[] = {41,35}; /* ON, clear the first-start message */
  register_keys(on, sizeof on / sizeof *on);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  RECT opening;
  GetWindowRect(user_stack_window, &opening);
  if (!strcmp(app->kml->model, "16c")) {
    /* DEC 0 f WSIZE HEX, enter a full word and STO 1. */
    const int keys[] = {24,47,42,44,23,11,12,13,14,15,16,37,38,39,27,28,29,17,18,19,47,44,37};
    register_keys(keys, sizeof keys / sizeof *keys);
    check_register_width("16c-hex", "AbCdEF1234567890 h", opening);
    const int binary = 26;
    register_keys(&binary, 1);
    check_register_width("16c-binary", "1010101111001101111011110001001000110100010101100111100010010000 b", opening);
  } else {
    /* 3.030521 EEX -06 STO 1, f SCI 6. */
    const int keys[] = {39,48,47,39,47,28,38,37,26,16,47,29,44,37,42,18,29};
    register_keys(keys, sizeof keys / sizeof *keys);
    check_register_width("15c-scientific", "3.030521-06", opening);
  }
  SetWindowPos(user_stack_window,NULL,0,0,1,1,SWP_NOMOVE|SWP_NOZORDER);
  RECT minimum;
  GetWindowRect(user_stack_window,&minimum);
  /* Without Edit Mode the column is the field and
     Copy to Clipboard beside Edit Mode (256), not Undo and Set (356). */
  RECT expected = {0,0,stack_px(12+256+16+196+12),0};
  AdjustWindowRectEx(&expected,GetWindowLong(user_stack_window,GWL_STYLE),FALSE,
                     GetWindowLong(user_stack_window,GWL_EXSTYLE));
  require(minimum.right-minimum.left == expected.right-expected.left, "minimum width");
  require(minimum.bottom-minimum.top == opening.bottom-opening.top, "minimum height fits controls");
  printf("minimum width %ld, opening width %ld\n",minimum.right-minimum.left,opening.right-opening.left);
  if (!strcmp(app->kml->model,"16c")) {
    require(minimum.right < opening.right, "16C narrows below its opening width");
    register_keys(on+1,1);
    refresh_user_stack();
    RECT updated;
    GetWindowRect(user_stack_window,&updated);
    require(EqualRect(&minimum,&updated), "register refresh preserves user width");
    save_screen("16c-narrow",user_stack_window,0);
  }
  return 0;
}

/* Every label of the stack column fits its box in one line, and the field starts beyond it
   (the HP-10's "Accumulator" and "Auto decimal" were cut off). */
static int stack_labels_case(HWND w) {
  stack_forget_edit_mode();
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  require(stack_panel.stack > 0, "the window has stack rows");
  HDC dc = GetDC(user_stack_window);
  HFONT old = (HFONT)SelectObject(dc, ui_font);
  int failures = 0;
  for (int i = 0; i < stack_panel.stack; i++) {
    HWND label = GetDlgItem(user_stack_window, STACK_LABEL + i), field = GetDlgItem(user_stack_window, STACK_EDIT + i);
    wchar_t text[64];
    GetWindowTextW(label, text, 64);
    SIZE size;
    GetTextExtentPoint32W(dc, text, (int)wcslen(text), &size);
    RECT box, edit;
    GetWindowRect(label, &box);
    GetWindowRect(field, &edit);
    printf("%s label %-14ls text %3ld px in a box of %3ld px, field starts %ld px after it\n", app->kml->model, text, size.cx,
           box.right - box.left, edit.left - box.right);
    if (size.cx > box.right - box.left || edit.left < box.right) {
      printf("FAIL the label does not fit\n");
      failures++;
    }
  }
  SelectObject(dc, old);
  ReleaseDC(user_stack_window, dc);
  RedrawWindow(user_stack_window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  pump(5);
  save_screen(app->kml->model, user_stack_window, 0);
  require(!failures, "every stack label fits its box");
  printf("PASS %s: the stack labels fit\n", app->kml->model);
  fflush(stdout);
  return 0;
}

/* The HP-92's Stack and Registers lists every register it has: R0-R9,
   R.0-R.9, the six statistics registers under their names and the five financial ones. */
static int registers_92_case(HWND w) {
  stack_forget_edit_mode();
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  printf("%s: %d registers listed\n", app->kml->model, stack_panel.registers);
  require(stack_panel.registers == 31, "the HP-92 lists 20 general, 6 statistics and 5 financial registers");
  const char *wanted[] = {"R0", "R9", "R.0", "R.9", "n (Σ)", "Σxy", "FV"};
  for (unsigned i = 0; i < sizeof wanted / sizeof *wanted; i++) {
    bool found = false;
    for (int r = 0; r < stack_panel.registers; r++)
      found |= !strncmp(stack_panel.register_label[r], wanted[i], strlen(wanted[i]));
    if (!found)
      printf("FAIL no register row named %s\n", wanted[i]);
    require(found, "a register row of the HP-92");
  }
  RedrawWindow(user_stack_window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  pump(5);
  save_screen(app->kml->model, user_stack_window, 0);
  printf("PASS %s: all 31 registers are listed\n", app->kml->model);
  fflush(stdout);
  return 0;
}


/* Evidence: a View menu (or one of its submenus) as it opens, saved while
   TrackPopupMenu's modal loop shows it, then closed unchosen. */
static const char *menu_shot_name;
static int menu_shot_saved;
static VOID CALLBACK menu_shot_timer(HWND w, UINT message, UINT_PTR id, DWORD time) {
  (void)message; (void)time;
  KillTimer(w, id);
  HWND popup = FindWindowA("#32768", NULL);
  if (popup && IsWindowVisible(popup)) {
    RedrawWindow(popup, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    save_screen(menu_shot_name, popup, 0);
    menu_shot_saved = 1;
  }
  EndMenu();
}
static void menu_shot(HWND w, HMENU menu, const char *name) {
  menu_shot_name = name; menu_shot_saved = 0;
  RECT r; GetWindowRect(w, &r);
  SetTimer(w, 0x5157, 400, menu_shot_timer);
  TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_TOPALIGN, r.left + 30, r.top + 50, 0, w, NULL);
  KillTimer(w, 0x5157);
  MSG m; while (PeekMessage(&m, w, WM_COMMAND, WM_COMMAND, PM_REMOVE)) {}
  printf("menu %s: %s\n", name, menu_shot_saved ? "saved" : "not shown"); fflush(stdout);
}
static void print_menu(HMENU menu, const char *title) {
  printf("%s:\n", title);
  for (int i = 0; i < GetMenuItemCount(menu); i++) {
    char text[96] = "";
    GetMenuStringA(menu, (UINT)i, text, sizeof text, MF_BYPOSITION);
    UINT state = GetMenuState(menu, (UINT)i, MF_BYPOSITION);
    for (char *t = text; *t; t++) if (*t == '\t') *t = '|';
    printf("  %s%s%s\n", state & MF_SEPARATOR ? "----" : text, state & MF_GRAYED ? " (grayed)" : "",
           state & MF_CHECKED ? " (checked)" : "");
  }
  fflush(stdout);
}
static int view_menu_shot(HWND w) {
  fit_scale(w, one_x_scale(w)); RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  print_menu(view_menu, "View");
  menu_shot(w, view_menu, "view-menu");
  return 0;
}
/* View > Zoom: Zoom In, Zoom Out, Default Zoom, a separator,
   0.5x ... 3x. Zoom In and Out step from a step or a dragged size, are grayed
   with no fitting size beyond, and answer Ctrl+= and Ctrl+-; Ctrl+0 is
   Default Zoom. The calculator does not see those keys. */
static HMENU zoom_submenu(void) {
  for (int i = 0; i < GetMenuItemCount(view_menu); i++) {
    char text[32] = "";
    GetMenuStringA(view_menu, (UINT)i, text, sizeof text, MF_BYPOSITION);
    if (!strcmp(text, "&Zoom")) return GetSubMenu(view_menu, i);
  }
  return NULL;
}
static double zoom_now(HWND w) { return current_scale(w) / one_x_scale(w); }
static void ctrl_key(HWND w, WPARAM key) {
  fixture_ctrl_down = 1;
  SendMessage(w, WM_KEYDOWN, key, 1);
  fixture_ctrl_down = 0;
}
static int zoom_grayed(HWND w, UINT id) {
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  return (GetMenuState(zoom_submenu(), id, MF_BYCOMMAND) & MF_GRAYED) != 0;
}
static int zoom_menu_case(HWND w) {
  HMENU zoom = zoom_submenu();
  require(zoom != NULL, "View > Zoom submenu");
  for (int i = 0; i < GetMenuItemCount(view_menu); i++) {
    UINT id = GetMenuItemID(view_menu, i);
    require(id != DEFAULT_SIZE && id != ZOOM_IN && id != ZOOM_OUT && !(id >= ZOOM_BASE && id <= ZOOM_LAST),
            "no size item left in View itself");
  }
  static const char *want[] = {"Zoom &In|Ctrl+=", "Zoom &Out|Ctrl+-", "&Default Zoom|Ctrl+0", "",
                               "0.5x", "0.75x", "1x", "1.5x", "2x", "2.5x", "3x"};
  require(GetMenuItemCount(zoom) == 11, "Zoom holds 3 commands, a separator and 7 sizes");
  for (int i = 0; i < 11; i++) {
    char text[64] = "";
    GetMenuStringA(zoom, (UINT)i, text, sizeof text, MF_BYPOSITION);
    for (char *t = text; *t; t++) if (*t == '\t') *t = '|';
    require(i == 3 ? (GetMenuState(zoom, 3, MF_BYPOSITION) & MF_SEPARATOR) != 0 : !strcmp(text, want[i]),
            "Zoom item label and order");
  }
  fit_scale(w, one_x_scale(w));
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  print_menu(view_menu, "View"); print_menu(zoom, "View > Zoom");
  menu_shot(w, view_menu, "view-menu");
  menu_shot(w, zoom, "zoom-menu");
  require(fabs(zoom_now(w) - 1) < .01, "starts at 1x");
  ctrl_key(w, VK_OEM_PLUS); require(fabs(zoom_now(w) - 1.5) < .01, "Ctrl+= from 1x: 1.5x");
  ctrl_key(w, VK_OEM_MINUS); ctrl_key(w, VK_SUBTRACT); require(fabs(zoom_now(w) - .75) < .01, "Ctrl+- twice: 0.75x");
  fit_scale(w, 1.2 * one_x_scale(w));
  SendMessage(w, WM_COMMAND, ZOOM_IN, 0); require(fabs(zoom_now(w) - 1.5) < .01, "Zoom In from 1.2x: 1.5x");
  fit_scale(w, 1.2 * one_x_scale(w));
  SendMessage(w, WM_COMMAND, ZOOM_OUT, 0); require(fabs(zoom_now(w) - 1) < .01, "Zoom Out from 1.2x: 1x");
  ctrl_key(w, '0'); require(fabs(current_scale(w) - default_scale(w)) < .01, "Ctrl+0: Default Zoom");
  printf("Default Zoom here is %.3fx\n", zoom_now(w)); fflush(stdout);
  int largest = -1;
  zoom_geometry g = window_zoom_geometry(w);
  zoom_steps_update(g);
  for (int i = 0; i < zoom_step_count; i++) if (zoom_step_fits(g, i)) largest = i;
  require(largest >= 2 && largest < zoom_step_count - 1, "some sizes fit and 3x does not");
  require(zoom_step_count == 7 && zoom_grayed(w, ZOOM_BASE + zoom_step_count - 1), "3x the last, grayed");
  SendMessage(w, WM_COMMAND, ZOOM_BASE + largest, 0);
  require(zoom_grayed(w, ZOOM_IN) && !zoom_grayed(w, ZOOM_OUT), "at the largest size Zoom In is grayed");
  double before = zoom_now(w); ctrl_key(w, VK_OEM_PLUS);
  require(fabs(zoom_now(w) - before) < .001, "Ctrl+= at the largest size changes nothing");
  SendMessage(w, WM_COMMAND, ZOOM_BASE, 0);
  require(zoom_grayed(w, ZOOM_OUT) && !zoom_grayed(w, ZOOM_IN), "at 0.5x Zoom Out is grayed");
  printf("Zoom In/Out, Ctrl+=/-/0 and graying OK (largest fitting size %gx)\n", zoom_steps[largest]);
  return 0;
}
/* View > Compact Mode shows the face's compact rectangle; the
   keys keep their size and the window shrinks around them; the choice is
   remembered per model; unchecking restores the whole face at that size. A
   bitmap skin has no compact view: the item is grayed and does nothing. */
static void window_shot(HWND w, const char *name) {
  RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  save_screen(name, w, 0);
}
static int compact_state(HWND w) {
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
  UINT state = GetMenuState(view_menu, COMPACT_MODE, MF_BYCOMMAND);
  require(state != (UINT)-1, "View > Compact Mode exists");
  return (state & MF_GRAYED ? 2 : 0) | (state & MF_CHECKED ? 1 : 0);
}
static int compact_case(HWND w) {
  const char *model = app->kml->model;
  char shot[64];
  if (!np_is_adaptive(app)) {
    require(compact_state(w) == 2 && !np_has_compact(app), "a bitmap skin: Compact Mode grayed");
    RECT before; GetClientRect(w, &before);
    SendMessage(w, WM_COMMAND, COMPACT_MODE, 0);
    RECT after; GetClientRect(w, &after);
    require(!np_compact(app) && before.right == after.right && before.bottom == after.bottom &&
            !review_compact_models[0][0], "a bitmap skin: Compact Mode does nothing");
    printf("%s bitmap skin: Compact Mode grayed\n", model);
    return 0;
  }
  require(compact_state(w) == 0, "adaptive default face: Compact Mode enabled, unchecked");
  fit_scale(w, 1.5 * one_x_scale(w));
  RECT full; GetClientRect(w, &full);
  double scale = current_scale(w);
  int whole_w = np_face_design_width(app->face), whole_h = np_face_design_height(app->face);
  snprintf(shot, sizeof shot, "%s-full", model); window_shot(w, shot);
  SendMessage(w, WM_COMMAND, COMPACT_MODE, 0);
  RECT compact; GetClientRect(w, &compact);
  int cw = np_face_design_width(app->face), ch = np_face_design_height(app->face);
  printf("%s: whole face %dx%d, compact %dx%d; window %ldx%ld -> %ldx%ld at %.3fx\n", model, whole_w, whole_h,
         cw, ch, full.right, full.bottom, compact.right, compact.bottom, current_scale(w) / one_x_scale(w));
  fflush(stdout);
  require(compact_state(w) == 1 && np_compact(app), "Compact Mode checked");
  require(cw < whole_w && ch < whole_h, "the compact face is smaller both ways");
  require(fabs(current_scale(w) - scale) < .01 && fabs(current_scale(w) / one_x_scale(w) - 1.5) < .01,
          "the keys keep their size (1.5x still)");
  require(abs((int)compact.right - (int)lround(cw * scale)) <= 2 &&
          abs((int)compact.bottom - np_cl_strip_height() - (int)lround(ch * scale)) <= 2, "the window fits the compact face");
  require(!strcmp(review_compact_models[0], model), "remembered for the model");
  snprintf(shot, sizeof shot, "%s-compact", model); window_shot(w, shot);
  SendMessage(w, WM_COMMAND, ZOOM_OUT, 0);
  require(fabs(current_scale(w) / one_x_scale(w) - 1) < .01, "Zoom Out in Compact Mode: 1x of the whole face");
  SendMessage(w, WM_COMMAND, ZOOM_IN, 0);
  require(fabs(current_scale(w) / one_x_scale(w) - 1.5) < .01, "Zoom In in Compact Mode: 1.5x again");
  SendMessage(w, WM_COMMAND, COMPACT_MODE, 0);
  RECT back; GetClientRect(w, &back);
  require(compact_state(w) == 0 && !np_compact(app) && !review_compact_models[0][0], "unchecked and forgotten");
  require(abs((int)back.right - (int)full.right) <= 2 && abs((int)back.bottom - (int)full.bottom) <= 2,
          "the whole face again at the same size");
  printf("%s: Compact Mode on and off OK\n", model);
  return 0;
}
/* Help > Show Keyboard Mappings prints each key's computer key on a Default face,
   remembered per model, the window keeping its size; unchecked, the plain face again. A bitmap
   skin does not offer it: the item is grayed and does nothing. A key typed with the names
   shown still presses its key. */
static int keymap_state(HWND w) {
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)GetSubMenu(np_main_menu(w), GetMenuItemCount(np_main_menu(w)) - 1), 0);
  UINT state = GetMenuState(np_main_menu(w), KEYMAP_LABELS, MF_BYCOMMAND);
  require(state != (UINT)-1, "Help > Show Keyboard Mappings exists");
  return (state & MF_GRAYED ? 2 : 0) | (state & MF_CHECKED ? 1 : 0);
}
static int keymap_case(HWND w) {
  const char *model = app->kml->model;
  char shot[64];
  if (!np_is_adaptive(app)) {
    require(keymap_state(w) == 2 && !np_has_keymap_labels(app), "a bitmap skin: Show Keyboard Mappings grayed");
    SendMessage(w, WM_COMMAND, KEYMAP_LABELS, 0);
    require(!np_keymap_labels(app) && !review_keymap_models[0][0], "a bitmap skin: it does nothing");
    printf("%s bitmap skin: Show Keyboard Mappings grayed\n", model);
    return 0;
  }
  require(keymap_state(w) == 0, "a Default face: Show Keyboard Mappings enabled, unchecked");
  fit_scale(w, 1.5 * one_x_scale(w));
  RECT before; GetClientRect(w, &before);
  snprintf(shot, sizeof shot, "%s-plain", model); window_shot(w, shot);
  SendMessage(w, WM_COMMAND, KEYMAP_LABELS, 0);
  RECT after; GetClientRect(w, &after);
  require(keymap_state(w) == 1 && np_keymap_labels(app), "Show Keyboard Mappings checked");
  require(!strcmp(review_keymap_models[0], model), "remembered for the model");
  require(before.right == after.right && before.bottom == after.bottom, "the window keeps its size");
  long boxes = 0;
  for (int i = 0; i < app->width * app->height; i++) boxes += app->pixels[i] == NP_FACE_KEYMAP_BOX;
  require(boxes > 0, "the names are drawn");
  snprintf(shot, sizeof shot, "%s-keymap", model); window_shot(w, shot);
  printf("%s: Show Keyboard Mappings on, window %ldx%ld, %ld box pixels\n", model, after.right, after.bottom, boxes);
  fflush(stdout);
  SendMessage(w, WM_COMMAND, KEYMAP_LABELS, 0);
  require(keymap_state(w) == 0 && !np_keymap_labels(app) && !review_keymap_models[0][0], "unchecked and forgotten");
  printf("%s: Show Keyboard Mappings on and off OK\n", model);
  if (!strcmp(model,"41cx")) {
    char path[4096];
    require(load(w,"build/all-calculators/41cx-dmstyle/41cx.kml") && app->dm41 && np_blank(app) &&
            autosave_path(path,sizeof path) && autosave_save(w,true) && GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES,
            "a DM Style calculator left alone has no save");
    SendMessage(w,WM_KEYDOWN,VK_F8,0);
    SendMessage(w,WM_KEYUP,VK_F8,0);
    unsigned view = np_dm41_views(app->dm41);
    require(view && !np_blank(app) && autosave_save(w,true), "DISP alone counts as use");
    np_dm41_set_views(app->dm41,0);
    require(np_state_restore(app,path) && np_dm41_views(app->dm41)==view, "automatic save restores the DISP choice");
  }
  return 0;
}
static int realtime_menu(HWND w) {
  /* 1x during key presses and PSE is permanent; the
     speed menu has only the speeds. */
  require(GetMenuItemID(speed_menu,0)==SPEED_BASE,"speeds at top of HP-41 speed menu");
  for(int i=0;i<GetMenuItemCount(speed_menu);i++){
    char text[80]="";GetMenuStringA(speed_menu,(UINT)i,text,sizeof text,MF_BYPOSITION);
    require(!strstr(text,"1x during"),"no real-time checkboxes");
  }
  puts("Windows speed menu has no pacing options");
  return 0;
}
/* Edit Y (Undo, then Set), toggle a flag, set R0 below
   the list and copy everything; the calculator's own keys read them back. */
static void stack_click(int id) {
  SendMessage(user_stack_window,WM_COMMAND,MAKEWPARAM(id,BN_CLICKED),(LPARAM)GetDlgItem(user_stack_window,id));
}
/* The Edit Mode checkbox, clicked as a user does (BS_AUTOCHECKBOX). */
static void stack_edit_mode(bool on) {
  HWND box = GetDlgItem(user_stack_window,STACK_EDIT_MODE);
  if ((IsDlgButtonChecked(user_stack_window,STACK_EDIT_MODE) == BST_CHECKED) != on)
    SendMessage(box,BM_CLICK,0,0);
  require(stack_panel.edit_mode == on, on ? "Edit Mode on" : "Edit Mode off");
}
/* The HP-15C in Complex mode has ten stack rows, the five imaginary parts included. The window
   kept room for eight and cut Im X and Im Last X off. */
static int registers_15c_complex_case(HWND w) {
  const int on[] = {41,35};
  register_keys(on, sizeof on / sizeof *on);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  require(stack_panel.stack == 5, "the HP-15C outside Complex mode has X, Y, Z, T and LAST X");
  stack_answer = IDYES;
  stack_click(STACK_FLAG+8);
  require(IsDlgButtonChecked(user_stack_window,STACK_FLAG+8) == BST_CHECKED, "Yes sets flag 8 (Complex mode)");
  refresh_user_stack();
  printf("%s: %d stack rows listed in Complex mode\n", app->kml->model, stack_panel.stack);
  require(stack_panel.stack == 10, "Complex mode lists ten stack rows");
  for (int r = 0; r < stack_panel.stack; r++) printf("  row %d: %s\n", r, stack_panel.stack_label[r]);
  const char *wanted[] = {"X", "Y", "Z", "T", "Last X", "Im X", "Im Y", "Im Z", "Im T", "Im Last X"};
  for (unsigned i = 0; i < sizeof wanted / sizeof *wanted; i++) {
    bool found = false;
    for (int r = 0; r < stack_panel.stack; r++)
      found |= !strcmp(stack_panel.stack_label[r], wanted[i]);
    if (!found) printf("FAIL no stack row named %s\n", wanted[i]);
    require(found, "a stack row of the HP-15C in Complex mode");
  }
  for (int r = 0; r < 10; r++) {
    HWND label = GetDlgItem(user_stack_window, STACK_LABEL + r), edit = GetDlgItem(user_stack_window, STACK_EDIT + r);
    if (!label || !edit || !IsWindowVisible(label) || !IsWindowVisible(edit))
      printf("FAIL stack row %d has no visible label and field\n", r);
    require(label && edit && IsWindowVisible(label) && IsWindowVisible(edit), "every stack row is on the window");
  }
  RedrawWindow(user_stack_window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  pump(5);
  save_screen("15c-stack-complex", user_stack_window, 0);
  printf("PASS %s: all ten stack rows are listed in Complex mode\n", app->kml->model);
  fflush(stdout);
  return 0;
}

static int stack_row(const char *label) {
  for (int r = 0; r < stack_panel.stack; r++)
    if (!strcmp(stack_panel.stack_label[r], label)) return r;
  return -1;
}
/* Complex mode on and off adds and takes stack rows. What is typed and not yet Set stays, in its own row. */
static int register_draft_15c(HWND w) {
  const int on[] = {41,35};
  register_keys(on, sizeof on / sizeof *on);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  refresh_user_stack();
  stack_edit_mode(true);
  SetWindowTextA(GetDlgItem(user_stack_window,STACK_EDIT+stack_row("Y")), "12.5");
  SendDlgItemMessage(user_stack_window,STACK_LIST,LB_SETCURSEL,2,0);
  char name[32];
  strcpy(name, stack_panel.register_label[2]);
  stack_register_show();
  SetDlgItemTextA(user_stack_window,STACK_REG_EDIT,"-7.5");
  require(stack_panel.stack_dirty[stack_row("Y")] && stack_panel.register_dirty, "both edits are waiting");
  stack_answer = IDYES;
  bool kept = true;
  for (int pass = 0; pass < 2; pass++) {
    stack_click(STACK_FLAG+8);
    refresh_user_stack();
    require(stack_panel.stack == (pass ? 5 : 10), "Complex mode went on, then off");
    char y[256] = "", r[256] = "", x[256] = "";
    int row = stack_row("Y"), sel = (int)SendDlgItemMessage(user_stack_window,STACK_LIST,LB_GETCURSEL,0,0);
    GetDlgItemTextA(user_stack_window,STACK_EDIT+row,y,sizeof y);
    GetDlgItemTextA(user_stack_window,STACK_EDIT+stack_row("X"),x,sizeof x);
    GetDlgItemTextA(user_stack_window,STACK_REG_EDIT,r,sizeof r);
    bool here = !strcmp(y,"12.5") && stack_panel.stack_dirty[row] && IsWindowEnabled(GetDlgItem(user_stack_window,STACK_UNDO+row)) &&
                !strcmp(r,"-7.5") && sel >= 0 && !strcmp(stack_panel.register_label[sel],name) && strcmp(x,"12.5");
    printf("Complex mode %s: Y '%s', X '%s', %s '%s'%s\n", pass ? "off" : "on", y, x, name, r, here ? "" : ": LOST");
    kept &= here;
  }
  if (!kept) return 1;
  stack_click(STACK_SET+stack_row("Y"));
  stack_click(STACK_REG_SET);
  char y[256] = "";
  GetDlgItemTextA(user_stack_window,STACK_EDIT+stack_row("Y"),y,sizeof y);
  int sel = (int)SendDlgItemMessage(user_stack_window,STACK_LIST,LB_GETCURSEL,0,0);
  wchar_t r[192] = L"";
  require(!strcmp(y,"12.5000"), "Set writes Y");
  require(stack_register_value(sel,r,192) && wcsstr(r,L"-7.5"), "Set writes the register");

  /* The same model opened again has the same rows. What was typed for the calculator before is not for it. */
  for (int pass = 0; pass < 2; pass++) {
    SetWindowTextA(GetDlgItem(user_stack_window,STACK_EDIT+stack_row("Y")), "9.25");
    require(stack_panel.stack_dirty[stack_row("Y")], "an edit is waiting");
    require(load(w, "build/all-calculators/15c-adaptive/15c.kml"), "the HP-15C opens again");
    register_keys(on, sizeof on / sizeof *on);
    if (pass) stack_click(STACK_SET+stack_row("Y"));   /* before the window has looked at the calculator again */
    refresh_user_stack();
    GetDlgItemTextA(user_stack_window,STACK_EDIT+stack_row("Y"),y,sizeof y);
    bool gone = !stack_panel.stack_dirty[stack_row("Y")] && !strstr(y,"9.25");
    printf("opened again: Y '%s'%s\n", y, gone ? "" : ": FROM THE CALCULATOR BEFORE");
    if (!gone) return 1;
  }
  SetWindowTextA(GetDlgItem(user_stack_window,STACK_EDIT+stack_row("Y")), "12.5");
  stack_click(STACK_FLAG+8);
  refresh_user_stack();
  GetDlgItemTextA(user_stack_window,STACK_EDIT+stack_row("Y"),y,sizeof y);
  printf("opened again, Complex mode on: Y '%s'\n", y);
  require(stack_panel.stack == 10 && stack_panel.stack_dirty[stack_row("Y")] && !strcmp(y,"12.5"), "an edit stays in the calculator opened again");
  return 0;
}

static int register_edit(HWND w) {
  const int on[] = {41,35};
  register_keys(on, sizeof on / sizeof *on);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  stack_edit_mode(true);
  HWND y = GetDlgItem(user_stack_window,STACK_EDIT+2), undo = GetDlgItem(user_stack_window,STACK_UNDO+2);
  char text[256];
  require(y && !(GetWindowLong(y,GWL_STYLE) & ES_READONLY), "Y is editable");
  require(IsWindowVisible(undo) && !IsWindowEnabled(undo) && IsWindowEnabled(GetDlgItem(user_stack_window,STACK_SET+2)),
          "Set shown, Undo shown but disabled");
  save_screen("15c-stack-idle",user_stack_window,0);
  SetWindowTextA(y,"12.5");
  require(IsWindowEnabled(undo), "Undo is enabled after an edit");
  refresh_user_stack();
  GetWindowTextA(y,text,sizeof text);
  require(!strcmp(text,"12.5"), "refresh keeps the user's edit");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-stack-editing",user_stack_window,0);
  stack_click(STACK_UNDO+2);
  GetWindowTextA(y,text,sizeof text);
  require(!strcmp(text,"0.0000") && IsWindowVisible(undo) && !IsWindowEnabled(undo),
          "Undo restores the calculator's value and is disabled");
  SetWindowTextA(y,"12.5");
  stack_click(STACK_SET+2);
  require(!IsWindowEnabled(undo), "Set disables Undo");
  GetWindowTextA(y,text,sizeof text);
  require(!strcmp(text,"12.5000"), "Set rereads the calculator");
  const int swap[] = {34}; /* x<>y */
  register_keys(swap, 1);
  require(strstr(np_display_text(app),"12.5000") != NULL, "x<>y shows the value Set wrote");
  require(IsWindowEnabled(GetDlgItem(user_stack_window,STACK_FLAG+1)), "flag 1 is clickable");
  stack_click(STACK_FLAG+1);
  require(IsDlgButtonChecked(user_stack_window,STACK_FLAG+1) == BST_CHECKED, "a click sets flag 1");
  require(stack_questions == 0, "a user flag asks nothing");
  /* Flag 8 runs the calculator's own SF 8 after a Yes/No question; No
     changes nothing. Its tooltip names Complex mode. */
  HWND flag8 = GetDlgItem(user_stack_window,STACK_FLAG+8);
  require(IsWindowEnabled(flag8), "15C flag 8 is clickable");
  wchar_t tip_text[640] = L"";
  TOOLINFOW tip = {.cbSize = sizeof tip, .hwnd = user_stack_window, .uId = (UINT_PTR)flag8, .lpszText = tip_text};
  SendMessageW(stack_panel.tips, TTM_GETTEXTW, 640, (LPARAM)&tip);
  require(wcsstr(tip_text, L"Complex mode") != NULL, "flag 8's tooltip describes Complex mode");
  tip.uId = (UINT_PTR)GetDlgItem(user_stack_window,STACK_FLAG+1);
  SendMessageW(stack_panel.tips, TTM_GETTEXTW, 640, (LPARAM)&tip);
  require(!wcscmp(tip_text, L"User Flag"), "flag 1's tooltip says User Flag");
  stack_answer = IDNO;
  stack_click(STACK_FLAG+8);
  require(stack_questions == 1 && strstr(stack_question, "imaginary"), "flag 8 asks first");
  require(IsDlgButtonChecked(user_stack_window,STACK_FLAG+8) != BST_CHECKED, "No leaves flag 8 clear");
  stack_answer = IDYES;
  stack_click(STACK_FLAG+8);
  require(IsDlgButtonChecked(user_stack_window,STACK_FLAG+8) == BST_CHECKED, "Yes sets flag 8");
  flag8 = GetDlgItem(user_stack_window,STACK_FLAG+8);   /* Complex mode shows the imaginary stack too: the controls are new */
  require(flag8 != NULL, "flag 8 in Complex mode");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-stack-flag8",user_stack_window,0);
  {
    /* The tooltip, for its screenshot, where hovering shows it: just below
       flag 8. Only messages to the tooltip control: the user's pointer,
       keyboard and focus are never touched (tools/check_no_input_hijack.py).
       Flag 8's tool shows as a tracking tooltip at that spot for the shot,
       then gets its own flags back. */
    RECT r;
    GetWindowRect(flag8, &r);
    wchar_t shown[640] = L"";
    TOOLINFOW track = {.cbSize = sizeof track, .hwnd = user_stack_window, .uId = (UINT_PTR)flag8, .lpszText = shown};
    require(SendMessageW(stack_panel.tips, TTM_GETTOOLINFOW, 0, (LPARAM)&track), "flag 8's tool");
    UINT flags = track.uFlags;
    track.uFlags = flags | TTF_TRACK | TTF_ABSOLUTE;
    SendMessageW(stack_panel.tips, TTM_SETTOOLINFOW, 0, (LPARAM)&track);
    SendMessageW(stack_panel.tips, TTM_ACTIVATE, TRUE, 0);
    SendMessageW(stack_panel.tips, TTM_TRACKPOSITION, 0, MAKELPARAM(r.left + 6, r.bottom + 4));
    SendMessageW(stack_panel.tips, TTM_TRACKACTIVATE, TRUE, (LPARAM)&track);
    for (int i = 0; i < 30; i++) {
      MSG m;
      while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
      Sleep(10);
    }
    require(IsWindowVisible(stack_panel.tips), "flag 8's tooltip shows");
    save_screen("15c-stack-flag8-tooltip",user_stack_window,stack_px(80));
    SendMessageW(stack_panel.tips, TTM_TRACKACTIVATE, FALSE, (LPARAM)&track);
    track.uFlags = flags;
    SendMessageW(stack_panel.tips, TTM_SETTOOLINFOW, 0, (LPARAM)&track);
  }
  stack_click(STACK_FLAG+8);
  require(IsDlgButtonChecked(user_stack_window,STACK_FLAG+8) != BST_CHECKED && strstr(stack_question, "leaves Complex"),
          "Yes clears flag 8");
  stack_answer = IDNO;
  HWND list = GetDlgItem(user_stack_window,STACK_LIST);
  int r0 = -1;
  for (int i = 0; i < SendMessage(list,LB_GETCOUNT,0,0) && r0 < 0; i++) {
    SendMessageA(list,LB_GETTEXT,i,(LPARAM)text);
    if (!strncmp(text,"R0\t",3)) r0 = i;
  }
  require(r0 >= 0, "R0 listed");
  SendMessage(list,LB_SETCURSEL,r0,0);
  SendMessage(user_stack_window,WM_COMMAND,MAKEWPARAM(STACK_LIST,LBN_SELCHANGE),(LPARAM)list);
  GetDlgItemTextA(user_stack_window,STACK_REG_EDIT,text,sizeof text);
  require(!strcmp(text,"0.0000"), "the editor shows the selected register");
  SetDlgItemTextA(user_stack_window,STACK_REG_EDIT,"-3e-7");
  stack_click(STACK_REG_SET);
  SendMessageA(list,LB_GETTEXT,r0,(LPARAM)text);
  require(strstr(text,"-3.0000") != NULL, "the list shows the register Set wrote");
  const int recall[] = {45,47}; /* RCL 0 */
  register_keys(recall, 2);
  require(strstr(np_display_text(app),"-3.0000") != NULL, "RCL 0 shows the value Set wrote");
  stack_click(STACK_COPY);
  require(OpenClipboard(user_stack_window), "open clipboard");
  HANDLE data = GetClipboardData(CF_UNICODETEXT);
  const wchar_t *copied = data ? GlobalLock(data) : NULL;
  bool labeled = copied && wcsstr(copied,L"Stack and Registers") && wcsstr(copied,L"\r\nFlags\r\n  Set: 1\r\n") &&
                 wcsstr(copied,L"  R0           -3.0000");
  if (copied) GlobalUnlock(data);
  CloseClipboard();
  require(labeled, "Copy to Clipboard copies labeled stack, flags and registers");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-stack-after-set",user_stack_window,0);
  puts("Stack and Registers: Undo, Set, flag click, register Set and Copy to Clipboard");
  return 0;
}

/* Settings at any scale of the screen: all of it, with OK and Cancel, on the screen, and every text inside its control. */
static BOOL CALLBACK settings_fits_child(HWND child,LPARAM lp) {
  HWND frame=(HWND)lp;char cls[32]="",text[512]="",message[640];RECT r,client,need={0};
  if(GetParent(child)!=frame)return TRUE;
  GetClassNameA(child,cls,sizeof cls);GetWindowTextA(child,text,sizeof text);
  GetWindowRect(child,&r);GetClientRect(frame,&client);MapWindowPoints(NULL,frame,(POINT *)&r,2);
  snprintf(message,sizeof message,"control '%s' is inside the window (%ld..%ld of %ld)",text,r.top,r.bottom,client.bottom);
  require(r.left>=0&&r.top>=0&&r.right<=client.right&&(r.bottom<=client.bottom||!lstrcmpiA(cls,"ComboBox")),message);
  bool label=!lstrcmpiA(cls,"Static"),button=!lstrcmpiA(cls,"Button");
  if(!text[0]||!(label||button)||!(GetWindowLongA(child,GWL_STYLE)&WS_VISIBLE)||(label&&(GetWindowLongA(child,GWL_STYLE)&(SS_ENDELLIPSIS|SS_PATHELLIPSIS))))return TRUE;
  HDC dc=GetDC(child);HGDIOBJ old=SelectObject(dc,(HFONT)SendMessageA(child,WM_GETFONT,0,0));TEXTMETRICA tm;GetTextMetricsA(dc,&tm);
  need.right=r.right-r.left;DrawTextA(dc,text,-1,&need,DT_CALCRECT|(label?DT_WORDBREAK:DT_SINGLELINE));
  if(button)need.right+=tm.tmHeight+4;   /* the box of a check box, the ends of a group's line */
  SelectObject(dc,old);ReleaseDC(child,dc);
  snprintf(message,sizeof message,"'%s' needs %ld x %ld, its control is %ld x %ld",text,need.right,need.bottom,r.right-r.left,r.bottom-r.top);
  require(need.right<=r.right-r.left&&need.bottom<=r.bottom-r.top,message);
  return TRUE;
}
static int settings_fits_case(HWND w) {
  settings_show(w);
  require(IsWindow(settings_window),"Settings opened");
  UpdateWindow(settings_window);
  RECT frame,ok;MONITORINFO monitor={sizeof monitor};
  GetWindowRect(settings_window,&frame);GetWindowRect(GetDlgItem(settings_window,IDOK),&ok);
  require(GetMonitorInfo(MonitorFromWindow(settings_window,MONITOR_DEFAULTTONEAREST),&monitor),"the screen's work area");
  HDC dc=GetDC(NULL);int dpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(NULL,dc);
  printf("Settings at %d dpi: %ld,%ld to %ld,%ld, OK button %ld..%ld, work area to %ld,%ld\n",dpi,frame.left,frame.top,frame.right,frame.bottom,
         ok.top,ok.bottom,monitor.rcWork.right,monitor.rcWork.bottom);
  fflush(stdout);
  /* A label paints its whole rectangle: none may reach the line of the box it stands in. */
  HWND general=FindWindowExA(settings_window,NULL,"Button","General"),label=FindWindowExA(settings_window,NULL,"Static","Choose Calculator,\r\nRecent Calculators:");
  InvalidateRect(label,NULL,TRUE);UpdateWindow(label);   /* as when another window was over it */
  RECT box,text;require(general&&label&&GetWindowRect(general,&box)&&GetWindowRect(label,&text),"General and its label");
  save_screen("settings",settings_window,0);
  require(frame.left>=monitor.rcWork.left&&frame.top>=monitor.rcWork.top&&frame.right<=monitor.rcWork.right&&frame.bottom<=monitor.rcWork.bottom,
          "all of Settings is on the screen");
  EnumChildWindows(settings_window,settings_fits_child,(LPARAM)settings_window);
  printf("the label ends %ld pixels above the end of General\n",box.bottom-text.bottom);fflush(stdout);
  require(text.bottom<=box.bottom-3,"the label leaves the lower line of General whole");
  SendMessage(settings_window,WM_COMMAND,IDCANCEL,0);
  require(!settings_window&&IsWindowEnabled(w),"Cancel closes Settings");
  puts("Settings fits the screen and its texts fit their controls");
  return 0;
}
/* Program Memory, Label Card and About at any scale of the screen: every text inside its control. */
static const char *fits_title;
static int fits_seen;
static VOID CALLBACK fits_timer(HWND w, UINT message, UINT_PTR id, DWORD time) {
  (void)message; (void)time;
  HWND d = FindWindowA("#32770", fits_title);
  if (!d) return;
  KillTimer(w, id);
  RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  save_screen(fits_title, d, 0);
  EnumChildWindows(d, settings_fits_child, (LPARAM)d);
  fits_seen++;
  SendMessage(d, WM_COMMAND, IDCANCEL, 0);
}
static int windows_fit_case(HWND w) {
  fits_title = "About Nonpareil+";
  SetTimer(w, 0x5159, 300, fits_timer);
  about_show(w);
  sim_advance(app->sim, 300000);
  SendMessage(w, WM_COMMAND, CARD_NEW, 0);
  sim_advance(app->sim, 300000);
  require(np_card_band(app) != NULL, "a card to label");
  fits_title = "Label Card";
  SetTimer(w, 0x5159, 300, fits_timer);
  SendMessage(w, WM_COMMAND, CARD_LABEL, 0);
  require(fits_seen == 2, "About and Label Card were open");
  puts("About and Label Card: every text fits its control");
  fflush(stdout);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  require(IsWindow(np_pm.window), "Program Memory opened");
  pump(5);
  save_screen("program-memory", np_pm.window, 0);
  RECT status;
  HDC dc = GetDC(np_pm.status);
  HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageA(np_pm.status, WM_GETFONT, 0, 0));
  TEXTMETRICA tm;
  GetTextMetricsA(dc, &tm);
  SelectObject(dc, old);
  ReleaseDC(np_pm.status, dc);
  GetClientRect(np_pm.status, &status);
  int step = ListView_GetColumnWidth(np_pm.list, 0), need = ListView_GetStringWidth(np_pm.list, "Step");
  printf("Program Memory: the status line is %ld high for text of %ld, the Step column %d wide for %d\n", status.bottom, tm.tmHeight, step, need);
  fflush(stdout);
  require(status.bottom >= tm.tmHeight && step >= need, "the status line and the Step heading show whole");
  for (HWND child = GetWindow(np_pm.window, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
    char cls[16] = "";
    GetClassNameA(child, cls, sizeof cls);
    if (!lstrcmpiA(cls, "Button")) settings_fits_child(child, (LPARAM)np_pm.window);
  }
  puts("Program Memory: every button shows its whole text");
  return 0;
}

/* Edit Mode. Off (the default), the stack is read only,
   Undo, Set and the register editor are hidden, the window is 100 px
   narrower and the list reaches the bottom. On, it is the window above; a
   click on a register puts its value, selected, in the box below. The
   choice is remembered. */
static int stack_edit_mode_case(HWND w) {
  stack_forget_edit_mode();
  const int on[] = {41,35};
  register_keys(on, sizeof on / sizeof *on);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  HWND box = GetDlgItem(user_stack_window,STACK_EDIT_MODE), copy = GetDlgItem(user_stack_window,STACK_COPY);
  HWND list = GetDlgItem(user_stack_window,STACK_LIST), editor = GetDlgItem(user_stack_window,STACK_REG_EDIT);
  require(box && IsWindowVisible(box) && IsDlgButtonChecked(user_stack_window,STACK_EDIT_MODE) != BST_CHECKED,
          "Edit Mode is shown, off by default");
  RECT rc_box, rc_copy;
  GetWindowRect(box,&rc_box);
  GetWindowRect(copy,&rc_copy);
  require(rc_box.left >= rc_copy.right && rc_box.top < rc_copy.bottom && rc_box.bottom > rc_copy.top,
          "Edit Mode is to the right of Copy to Clipboard");
  for (int i = 0; i < stack_panel.stack; i++) {
    require(!IsWindowVisible(GetDlgItem(user_stack_window,STACK_UNDO+i)) &&
            !IsWindowVisible(GetDlgItem(user_stack_window,STACK_SET+i)), "no Undo or Set without Edit Mode");
    require(GetWindowLong(GetDlgItem(user_stack_window,STACK_EDIT+i),GWL_STYLE) & ES_READONLY,
            "the stack is read only without Edit Mode");
  }
  require(!IsWindowVisible(editor) && !IsWindowVisible(GetDlgItem(user_stack_window,STACK_REG_SET)),
          "no register editor without Edit Mode");
  RECT off_frame, off_list, client;
  GetWindowRect(user_stack_window,&off_frame);
  GetWindowRect(list,&off_list);
  GetClientRect(user_stack_window,&client);
  MapWindowPoints(NULL,user_stack_window,(POINT*)&off_list,2);
  require(off_list.bottom == client.bottom-stack_px(12), "the list reaches the bottom without Edit Mode");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-view-mode",user_stack_window,0);

  stack_edit_mode(true);
  RECT on_frame, on_list;
  GetWindowRect(user_stack_window,&on_frame);
  GetWindowRect(list,&on_list);
  printf("width %ld without Edit Mode, %ld with it; list %ld and %ld px tall\n",
         off_frame.right-off_frame.left, on_frame.right-on_frame.left,
         off_list.bottom-off_list.top, on_list.bottom-on_list.top);
  require(on_frame.right-on_frame.left == off_frame.right-off_frame.left+stack_px(356-256), "Edit Mode widens by Undo and Set");
  require(on_frame.bottom-on_frame.top == off_frame.bottom-off_frame.top, "Edit Mode keeps the height");
  require(on_list.bottom-on_list.top == off_list.bottom-off_list.top-stack_px(36), "the editor takes the list's last line");
  for (int i = 0; i < stack_panel.stack; i++) {
    HWND undo = GetDlgItem(user_stack_window,STACK_UNDO+i);
    require(IsWindowVisible(undo) && !IsWindowEnabled(undo) && IsWindowVisible(GetDlgItem(user_stack_window,STACK_SET+i)),
            "Edit Mode shows Undo (disabled) and Set");
  }
  require(IsWindowVisible(editor), "Edit Mode shows the register editor");
  /* A click on R0, as the mouse does it. */
  char text[256];
  int r0 = -1;
  for (int i = 0; i < SendMessage(list,LB_GETCOUNT,0,0) && r0 < 0; i++) {
    SendMessageA(list,LB_GETTEXT,i,(LPARAM)text);
    if (!strncmp(text,"R0\t",3)) r0 = i;
  }
  require(r0 >= 0, "R0 listed");
  SendMessage(list,LB_SETTOPINDEX,r0,0);
  RECT item;
  SendMessage(list,LB_GETITEMRECT,r0,(LPARAM)&item);
  LPARAM at = MAKELPARAM(item.left+8,(item.top+item.bottom)/2);
  /* The click as the list receives it, in messages to the list alone; the
     focus is this thread's own (SetFocus), never taken from the user's
     foreground window (tools/check_no_input_hijack.py). */
  SetFocus(list);
  SendMessage(list,WM_LBUTTONDOWN,MK_LBUTTON,at);
  SendMessage(list,WM_LBUTTONUP,0,at);
  GetWindowTextA(editor,text,sizeof text);
  DWORD start = 0, end = 0;
  SendMessage(editor,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
  printf("clicked R0: box \"%s\", selection %lu-%lu, focus %s\n", text, start, end,
         GetFocus() == editor ? "in the box" : "elsewhere");
  require(SendMessage(list,LB_GETCURSEL,0,0) == r0 && !strcmp(text,"0.0000"), "the click shows R0 in the box");
  require(start == 0 && end == strlen(text) && GetFocus() == editor, "the value is selected, ready to type over");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-edit-mode",user_stack_window,0);
  SetWindowTextA(GetDlgItem(user_stack_window,STACK_EDIT+2),"7");
  require(IsWindowEnabled(GetDlgItem(user_stack_window,STACK_UNDO+2)), "an edit enables Undo");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-edit-mode-undo",user_stack_window,0);

  /* Off again: back to the narrower window, the edit dropped. */
  stack_edit_mode(false);
  RECT again;
  GetWindowRect(user_stack_window,&again);
  require(EqualRect(&again,&off_frame), "leaving Edit Mode restores the smaller window");
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen("15c-view-mode-again",user_stack_window,0);
  GetWindowTextA(GetDlgItem(user_stack_window,STACK_EDIT+2),text,sizeof text);
  require(!strcmp(text,"0.0000"), "leaving Edit Mode drops an edit not Set");
  /* Remembered: the window opens in Edit Mode after it was left on. */
  stack_edit_mode(true);
  DestroyWindow(user_stack_window);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  refresh_user_stack();
  printf("reopened: saved %d value %lu, mode %d, box %d, Set shown %d\n", review_stack_edit_mode_saved,
         review_stack_edit_mode, stack_panel.edit_mode, IsDlgButtonChecked(user_stack_window,STACK_EDIT_MODE) == BST_CHECKED,
         IsWindowVisible(GetDlgItem(user_stack_window,STACK_SET+0)));
  fflush(stdout);
  require(stack_panel.edit_mode && IsDlgButtonChecked(user_stack_window,STACK_EDIT_MODE) == BST_CHECKED &&
          IsWindowVisible(GetDlgItem(user_stack_window,STACK_SET+0)), "Edit Mode is remembered");
  /* A click on a register only shows it: the list losing the focus to the box must not write the rounded text back. */
  char why[160];
  require(np_register_set(app,'R',"R0","3.141592654",why,sizeof why), "R0 is set");
  stack_reread();
  list = GetDlgItem(user_stack_window,STACK_LIST);
  editor = GetDlgItem(user_stack_window,STACK_REG_EDIT);
  SendMessage(list,LB_SETTOPINDEX,r0,0);
  SendMessage(list,LB_GETITEMRECT,r0,(LPARAM)&item);
  at = MAKELPARAM(item.left+8,(item.top+item.bottom)/2);
  SetFocus(list);
  SendMessage(list,WM_LBUTTONDOWN,MK_LBUTTON,at);
  SendMessage(list,WM_LBUTTONUP,0,at);
  GetWindowTextA(editor,text,sizeof text);
  require(!strcmp(text,"3.1416") && GetFocus() == editor, "the click shows R0 rounded in the box");
  const int recall_all[] = {45,47,42,17,19}; /* RCL 0, f FIX 9 */
  register_keys(recall_all, sizeof recall_all / sizeof *recall_all);
  printf("R0 after the click: %s\n", np_display_text(app));
  require(strstr(np_display_text(app),"3.141592654") != NULL, "a click on a register keeps all its digits");
  /* Nor do Set and Enter without a change: the box holds the displayed, rounded text. */
  const int fix_4[] = {42,17,27}, fix_9[] = {42,17,19}, recall[] = {45,47};
  int x = 0;
  while (x < stack_panel.stack && strcmp(stack_panel.stack_label[x],"X")) x++;
  require(x < stack_panel.stack, "the X row");
  for (int enter = 0; enter < 2; enter++) {
    register_keys(fix_4, 3);
    require(np_register_set(app,'S',"X","2.718281828",why,sizeof why) &&
            np_register_set(app,'R',"R0","3.141592654",why,sizeof why), "X and R0 are set");
    stack_reread();
    SendMessage(list,LB_SETCURSEL,r0,0);
    stack_panel.register_dirty = false;
    stack_register_show();
    GetWindowTextA(editor,text,sizeof text);
    require(!strcmp(text,"3.1416"), "the box shows R0 rounded");
    if (enter) {
      SetFocus(editor);
      SendMessage(user_stack_window,WM_COMMAND,MAKEWPARAM(IDOK,BN_CLICKED),0);
      SetFocus(GetDlgItem(user_stack_window,STACK_EDIT+x));
      SendMessage(user_stack_window,WM_COMMAND,MAKEWPARAM(IDOK,BN_CLICKED),0);
    } else {
      SendMessage(user_stack_window,WM_COMMAND,MAKEWPARAM(STACK_REG_SET,BN_CLICKED),0);
      SendMessage(user_stack_window,WM_COMMAND,MAKEWPARAM(STACK_SET+x,BN_CLICKED),0);
    }
    register_keys(fix_9, 3);
    printf("X after %s: %s\n", enter ? "Enter" : "Set", np_display_text(app));
    bool x_kept = strstr(np_display_text(app),"2.718281828") != NULL;
    register_keys(recall, 2);
    printf("R0 after %s: %s\n", enter ? "Enter" : "Set", np_display_text(app));
    fflush(stdout);
    require(x_kept && strstr(np_display_text(app),"3.141592654"), "Set and Enter without a change keep all digits");
  }
  puts("Stack and Registers: Edit Mode hides and shows the editing controls, and is remembered");
  return 0;
}

/* The Nut RAM Editor's place in Tools, its tree, and
   in-place edits (Enter saves, Esc cancels, a bad value is refused). */
static HTREEITEM nut_ram_find(const char *prefix, char *text, size_t size) {
  for (size_t i = 0; i < nut_ram.count; i++) {
    wchar_t w[320];
    TVITEMW item = {.mask = TVIF_TEXT, .hItem = nut_ram.items[i], .pszText = w, .cchTextMax = 320};
    SendMessageW(nut_ram.tree, TVM_GETITEMW, 0, (LPARAM)&item);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, text, (int)size, NULL, NULL);
    if (!strncmp(text, prefix, strlen(prefix))) return nut_ram.items[i];
  }
  text[0] = 0;
  return NULL;
}
static void nut_ram_edit(HTREEITEM item, const char *bytes, bool cancel) {
  TreeView_SelectItem(nut_ram.tree, item);
  HWND edit = TreeView_EditLabel(nut_ram.tree, item);
  require(edit != NULL, "a register opens for editing");
  char text[64];
  GetWindowTextA(edit, text, sizeof text);
  require(strlen(text) == 20 && text[2] == ' ', "the editor holds the register's seven bytes");
  SetWindowTextA(edit, bytes);
  if (cancel) /* the Esc key */
    SendMessageW(edit, WM_KEYDOWN, VK_ESCAPE, 0);
  else /* Enter, or clicking away */
    TreeView_EndEditLabelNow(nut_ram.tree, FALSE);
  require(!TreeView_GetEditControl(nut_ram.tree), "the edit ended");
  MSG m;
  while (PeekMessageA(&m, nut_ram_window, WM_TIMER, WM_TIMER, PM_REMOVE)) DispatchMessageA(&m);
}
/* Let Wine flush the windows' surfaces before a screen capture. */
static void nut_ram_settle(void) {
  for (int i = 0; i < 20; i++) {
    MSG m;
    for (int n = 0; n < 200 && PeekMessageA(&m, NULL, 0, 0, PM_REMOVE); n++) {
      if (m.message == WM_TIMER && m.hwnd == nut_ram_window) continue;
      TranslateMessage(&m);
      DispatchMessageA(&m);
    }
    Sleep(10);
  }
}
static int nut_ram_tools_position(HWND w, UINT *before, UINT *two_before) {
  capabilities_menu(w); /* as opening the menu does */
  HMENU tools = capability_menus[1]; /* the Tools items that follow the calculator */
  for (int i = 0; i < GetMenuItemCount(tools); i++)
    if (GetMenuItemID(tools, i) == NUT_RAM) {
      *before = i > 0 ? GetMenuItemID(tools, i - 1) : 0;
      *two_before = i > 1 ? GetMenuItemID(tools, i - 2) : 0;
      return i;
    }
  return -1;
}
static int nut_ram_15c(HWND w) {
  UINT before = 0, two_before = 0;
  require(nut_ram_tools_position(w, &before, &two_before) > 0, "Tools has Nut RAM Editor");
  require(before == 0 && two_before == PROGRAM_LIBRARY,
          "on a Voyager it is its own section below Program Library");
  const int keys[] = {41, 35, 38, 36, 39, 42, 23, 11, 42, 16, 37, 17, 44, 11}; /* DIM A 2x3, 7 STO A */
  register_keys(keys, sizeof keys / sizeof *keys);
  SendMessage(w, WM_COMMAND, NUT_RAM, 0);
  require(IsWindowVisible(nut_ram_window), "Nut RAM Editor opened");
  char text[320];
  require(nut_ram_find("Matrix A (2×3) (D7–D2)", text, sizeof text) != NULL, "Matrix A group");
  require(nut_ram_find("D2: 07 00 00 00 00 00 00   a1,1", text, sizeof text) != NULL, "a1,1 tagged");
  HTREEITEM run = nut_ram_find("18 empty registers (D1–C0)", text, sizeof text);
  require(run && !(TreeView_GetItemState(nut_ram.tree, run, TVIS_EXPANDED) & TVIS_EXPANDED),
          "empty registers are listed but collapsed");
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  save_screen("15c-nut-ram", nut_ram_window, 0);
  HTREEITEM r0 = nut_ram_find("10: ", text, sizeof text);
  require(r0 && strstr(text, "R0"), "R0 row");
  nut_ram_edit(r0, "04 20 00 00 00 00 00", false);
  nut_ram_find("10: ", text, sizeof text);
  require(strstr(text, "10: 04 20 00 00 00 00 00") != NULL, "Enter saves and the row shows it");
  const int recall[] = {45, 47}; /* RCL 0 */
  register_keys(recall, 2);
  require(strstr(np_display_text(app), "4.2000") != NULL, "RCL 0 shows the edited register");
  nut_ram_edit(r0, "99 99 99 99 99 99 99", true);
  nut_ram_find("10: ", text, sizeof text);
  require(strstr(text, "10: 04 20 00") != NULL, "Esc cancels");
  nut_ram_edit(r0, "12 34", false);
  MSG m;
  require(PeekMessageA(&m, nut_ram_window, NUT_RAM_ERROR, NUT_RAM_ERROR, PM_REMOVE) &&
              strstr(nut_ram.error, "14 hexadecimal"), "a short value is refused with a message");
  require(!PeekMessageA(&m, nut_ram_window, NUT_RAM_ERROR, NUT_RAM_ERROR, PM_NOREMOVE), "the message is shown once");
  nut_ram_find("10: ", text, sizeof text);
  require(strstr(text, "10: 04 20 00") != NULL, "a refused value writes nothing");
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  nut_ram_settle();
  save_screen("15c-nut-ram-after-edit", nut_ram_window, 0);
  puts("Nut RAM Editor: 15C tree, Enter saves, Esc cancels, bad value refused");
  return 0;
}
/* Complex mode and a finished SOLVE, as the Nut RAM
   Editor labels them. */
static int nut_ram_15c_labels(HWND w) {
  const int keys[] = {41, 35, 43, 27, 18,                          /* SF 8 */
                      43, 31, 42, 21, 11, 38, 30, 43, 32, 43, 31,  /* LBL A 2 - RTN */
                      37, 36, 37, 47, 42, 10, 11};                 /* 1 ENTER 10 SOLVE A */
  register_keys(keys, sizeof keys / sizeof *keys);
  sim_advance(app->sim, 20000000);
  SendMessage(w, WM_COMMAND, NUT_RAM, 0);
  require(IsWindowVisible(nut_ram_window), "Nut RAM Editor opened");
  char text[320];
  for (size_t i = 0; i < nut_ram.count; i++) {
    TreeView_Expand(nut_ram.tree, nut_ram.items[i], TVE_EXPAND);
  }
  HTREEITEM top = nut_ram_find("Data (", text, sizeof text);
  if (top) TreeView_SelectSetFirstVisible(nut_ram.tree, top);
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  nut_ram_settle();
  save_screen("15c-nut-ram-labels", nut_ram_window, 0);
  require(nut_ram_find("SOLVE (C4–C0)", text, sizeof text) != NULL, "SOLVE from the pool up");
  require(nut_ram_find("Imaginary stack (Complex mode) (C9–C5)", text, sizeof text) != NULL,
          "the imaginary stack just below the data");
  require(nut_ram_find("C4: 02 00 00 00 00 00 00   SOLVE: next estimate", text, sizeof text) != NULL,
          "the root, labeled");
  require(nut_ram_find("C9: 00 00 00 00 00 00 00   Im X", text, sizeof text) != NULL, "Im X, labeled though zero");
  puts("Nut RAM Editor: 15C complex and SOLVE labels");
  return 0;
}
/* Evidence of the 12C's TVM tags and the 16C's word-size tags. */
static int nut_ram_voyager(HWND w, const int *keys, size_t count, const char *expect, const char *shot) {
  register_keys(keys, count);
  capabilities_menu(w);
  SendMessage(w, WM_COMMAND, NUT_RAM, 0);
  require(IsWindowVisible(nut_ram_window), "Nut RAM Editor opened");
  char text[320];
  require(nut_ram_find(expect, text, sizeof text) != NULL, expect);
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  nut_ram_settle();
  save_screen(shot, nut_ram_window, 0);
  printf("Nut RAM Editor: %s\n", text);
  return 0;
}
static int nut_ram_12c(HWND w) {
  const int keys[] = {41, 35, 37, 47, 11, 28, 12, 37, 47, 47, 16, 13}; /* 10 n, 5 i, -100 PV */
  return nut_ram_voyager(w, keys, sizeof keys / sizeof *keys, "EF: 01 00 00 00 00 00 01   n", "12c-nut-ram");
}
static int nut_ram_16c(HWND w) {
  /* DEC 20 WSIZE, HEX; 1..4 into R0..R3, so R2 straddles E0/E1. */
  const int keys[] = {41, 35, 24, 38, 47, 42, 44, 23, 37, 44, 47, 38, 44, 37, 39, 44, 38, 27, 44, 39};
  return nut_ram_voyager(w, keys, sizeof keys / sizeof *keys, "E1: ", "16c-nut-ram");
}
/* Brief r8: the Laitram XQ2 overlay, a board of sixteen buttons over the whole
   keyboard. With its module plugged in it is chosen from View > Overlay > 3rd Party; a click on
   a pad button (the window's own WM_LBUTTONDOWN and WM_LBUTTONUP at the button's place in the
   client area) presses the 41 key under it, which the module reads as the pad's key; a click
   where a hidden key stood (between two buttons) presses nothing, and a held button looks
   pressed. Screenshots (NP_REVIEW_SCREENSHOTS): at rest and with + held. */
static void board_run(double s) { for (; s > 0; s -= .01) np_tick(app, .01); }
static POINT board_point(HWND w, int code) {
  const kml_button_t *k = NULL;
  for (int b = 0; b < KML_MAX_BUTTON; b++)
    if (app->kml->button[b] && app->kml->button[b]->user_keycode == code) k = app->kml->button[b];
  require(k && k->size.width > 0, "the key has a button on the board");
  RECT c;
  content_rect(w, &c);
  double sx = k->offset.x + k->size.width / 2.0, sy = k->offset.y + k->size.height / 2.0;
  return (POINT){c.left + (LONG)(sx * (c.right - c.left) / app->width + .5),
                 c.top + (LONG)(sy * (c.bottom - c.top) / app->height + .5)};
}
static const char *board_click_at(HWND w, POINT p) {
  SendMessage(w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, p.y));
  board_run(.1);
  SendMessage(w, WM_LBUTTONUP, 0, MAKELPARAM(p.x, p.y));
  board_run(.6);
  return np_display_text(app);
}
static int overlay_board(HWND w) {
  char why[600];
  require(np_module_install(app, "roms/41-modules/Laitram-XQ2.mod", 1, why, sizeof why), why);
  np_win32_registers_changed();
  board_run(1);
  /* The test's executable has no overlays folder beside it: the repository's library. */
  require(np_overlay_library_open("nui/overlays/overlays.xml", why, sizeof why), why);
  overlay_menu_sync();
  HMENU third = NULL;
  for (int i = 0; i < GetMenuItemCount(overlay_menu); i++) {
    char label[64];
    if (GetSubMenu(overlay_menu, i) && GetMenuStringA(overlay_menu, (UINT)i, label, sizeof label, MF_BYPOSITION) &&
        !strcmp(label, "3rd Party"))
      third = GetSubMenu(overlay_menu, i);
  }
  require(third != NULL, "View > Overlay > 3rd Party");
  UINT id = 0;
  for (int i = 0; i < GetMenuItemCount(third); i++) {
    char label[64];
    if (GetMenuStringA(third, (UINT)i, label, sizeof label, MF_BYPOSITION) && !strcmp(label, "Laitram XQ2"))
      id = GetMenuItemID(third, i);
  }
  require(id >= OVERLAY_BUILTIN && id < OVERLAY_BROWSE, "3rd Party lists Laitram XQ2");
  SendMessage(w, WM_COMMAND, id, 0);
  require(np_overlay_has_board(np_overlay_shown(app)), "the board is shown");
  pump(5);
  int W = 0, H = 0;
  uint32_t *rest = client_pixels(w, &W, &H);
  require(rest != NULL, "the window's pixels");
  save_review_bitmap("laitram-xq2-rest", rest, W, H);
  static const struct { const char *pad; int code; const char *shown; } run[] = {
    {"1", 52, "1_"}, {"+", 31, "1.0000"}, {"2", 53, "2_"}, {"+", 31, "3.0000"}, {"3", 54, "3_"}, {"+", 31, "6.0000"},
    {"4", 32, "4_"}, {"+", 31, "10.0000"}, {"5", 34, "5_"}, {"+", 31, "15.0000"}, {"6", 35, "6_"}, {"+", 31, "21.0000"},
    {"7", 12, "7_"}, {"+", 31, "28.0000"}, {"8", 14, "8_"}, {"+", 31, "36.0000"}, {"9", 15, "9_"}, {"+", 31, "45.0000"},
    {"5", 34, "5_"}, {"-", 11, "40.0000"}, {"2", 53, "2_"}, {"x", 51, "80.0000"}, {"4", 32, "4_"}, {"/", 71, "20.0000"},
    {"1", 52, "1_"}, {"SHIFT", 72, "1._"}, {"5", 34, "1.5_"}, {"+", 31, "21.5000"}, {"0", 73, "0_"}};
  int bad = 0;
  for (size_t i = 0; i < sizeof run / sizeof *run; i++) {
    const char *shown = board_click_at(w, board_point(w, run[i].code));
    bool ok = strstr(shown, run[i].shown) != NULL;
    bad += !ok;
    printf("%s pad %-5s (41 key %d): [%s]\n", ok ? "PASS" : "FAIL", run[i].pad, run[i].code, shown);
  }
  /* Between the + button and the listing under it: a hidden key's place, and no button. */
  POINT plus = board_point(w, 31), one = board_point(w, 52);
  char before[64];
  snprintf(before, sizeof before, "%s", np_display_text(app));
  POINT gap = {one.x, plus.y + (plus.y - board_point(w, 11).y) / 3};
  const char *after = board_click_at(w, gap);
  bool still = !strcmp(after, before);
  bad += !still;
  printf("%s a click at (%ld, %ld), off the buttons: [%s]\n", still ? "PASS" : "FAIL", gap.x, gap.y, after);
  /* The press look: + held. */
  SendMessage(w, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(plus.x, plus.y));
  board_run(.05);
  uint32_t *held = client_pixels(w, &W, &H);
  require(held != NULL, "the window's pixels, held");
  save_review_bitmap("laitram-xq2-plus-held", held, W, H);
  size_t changed = 0;
  for (size_t i = 0; i < (size_t)W * H; i++) changed += held[i] != rest[i];
  SendMessage(w, WM_LBUTTONUP, 0, MAKELPARAM(plus.x, plus.y));
  board_run(.6);
  printf("%s + held changes %zu pixels of the window\n", changed > 1000 ? "PASS" : "FAIL", changed);
  bad += changed <= 1000;
  free(rest); free(held);
  SendMessage(w, WM_COMMAND, OVERLAY_DEFAULT, 0);
  require(!np_overlay_shown(app), "Default");
  return bad != 0;
}
static int nut_ram_41(HWND w) {
  UINT before = 0, two_before = 0;
  const int on[] = {1}, back[] = {44};
  sim_advance(app->sim, 300000); /* the ROM's power-on */
  if (strspn(np_display_text(app), " ") == strlen(np_display_text(app))) register_keys(on, 1);
  if (!strpbrk(np_display_text(app), "0123456789")) register_keys(back, 1); /* MEMORY LOST */
  require(strpbrk(np_display_text(app), "0123456789") != NULL, "the HP-41 is on");
  require(nut_ram_tools_position(w, &before, &two_before) > 0 && before == 0 && two_before == MODULE_REMOVE,
          "on the HP-41 it opens the group after HP-41 Modules");
  SendMessage(w, WM_COMMAND, NUT_RAM, 0);
  require(IsWindowVisible(nut_ram_window), "Nut RAM Editor opened");
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  save_screen("41cx-nut-ram-open", nut_ram_window, 0);
  char text[320];
  require(nut_ram_find("Status (first page) (00F–000)", text, sizeof text) != NULL, "status group");
  HTREEITEM x = nut_ram_find("003: ", text, sizeof text);
  require(x && strstr(text, "   X"), "X tagged");
  require(nut_ram_find("X-Functions (0BF–040)", text, sizeof text) != NULL, "X-Functions group");
  nut_ram_edit(x, "01 50 00 00 00 00 00", false);
  require(strstr(np_display_text(app), "1.5000") != NULL, "editing X redraws the display");
  /* Screen captures: keep the editor above the calculator's own windows. */
  RECT calculator;
  GetWindowRect(w, &calculator);
  SetWindowPos(nut_ram_window, HWND_TOPMOST, calculator.right + 8, 20, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
  TreeView_EnsureVisible(nut_ram.tree, x);
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  nut_ram_settle();
  save_screen("41cx-nut-ram-after-x", nut_ram_window, 0);
  /* HEPAX RAM below the Nut RAM, closed, a row edited in place. */
  require(np_module_load(app, "roms/41-modules/HEPAX.MOD"), "HEPAX plugged in");
  nut_ram_refresh(true);
  HTREEITEM page = nut_ram_find("Standard HEPAX Module: RAM page ", text, sizeof text);
  require(page && !(TreeView_GetItemState(nut_ram.tree, page, TVIS_EXPANDED) & TVIS_EXPANDED),
          "a HEPAX RAM page, closed");
  TreeView_Expand(nut_ram.tree, page, TVE_EXPAND);
  HTREEITEM row = TreeView_GetChild(nut_ram.tree, page); /* a row, or a run of empty rows */
  if (row && TreeView_GetChild(nut_ram.tree, row)) row = TreeView_GetChild(nut_ram.tree, row);
  require(row != NULL, "its top row");
  TVITEMW item = {.mask = TVIF_PARAM, .hItem = row};
  SendMessageW(nut_ram.tree, TVM_GETITEMW, 0, (LPARAM)&item);
  int block = (int)((item.lParam & ~NUT_RAM_WORDS_TAG) >> NUT_RAM_BLOCK_SHIFT);
  unsigned address = (unsigned)(item.lParam & 0xffff);
  TreeView_SelectItem(nut_ram.tree, row);
  HWND edit = TreeView_EditLabel(nut_ram.tree, row);
  char words[64] = "";
  if (edit) GetWindowTextA(edit, words, sizeof words);
  require(edit && strlen(words) == 31 && words[3] == ' ' && words[27] == ' ', "the row opens with its eight words");
  SetWindowTextA(edit, "001 2 03 3FF 100 0 0 1A2");
  TreeView_EndEditLabelNow(nut_ram.tree, FALSE);
  uint16_t got[8] = {0};
  require(np_nut_ram_row(app, block, address, got) && got[0] == 1 && got[3] == 0x3ff && got[7] == 0x1a2,
          "Enter writes the row");
  nut_ram_refresh(true);
  TreeView_EnsureVisible(nut_ram.tree, nut_ram_find("Standard HEPAX Module: RAM page ", text, sizeof text));
  RedrawWindow(nut_ram_window, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  nut_ram_settle();
  save_screen("41cx-nut-ram-hepax", nut_ram_window, 0);
  puts("Nut RAM Editor: HP-41 groups, an X edit that redraws the display, a HEPAX RAM row");
  return 0;
}

/* Tools holds the universal items, then the calculator's own in the groups
   (1 modules; 2 the HP-41's memory and ROMs; 3 cards; 4 HP-IL; 5 printers and paper),
   each group after one separator, none inside a group, and none left over where a group is hidden:
   no leading, trailing or doubled separator. tools_groups: the groups a model shows. */
static const UINT tools_order[] = {
  MODULE_REMOVE, HP75_MODULES,
  NUT_RAM, MODULE_PAGES, MODULE_REPORT, MEMORY_EDIT,
  CARD41_READ, CARD41_WRITE, CARD_OPEN, CARD_NEW, CARD_RECORD, CARD_LABEL, CARD_SAVE,
  HPIL, PILBOX_SERIAL, HP75_HPIL,
  INFRARED, THERMAL_UDP, THERMAL_SERIAL, 0xffff /* 82143A Printer Mode */, PAPER, PAPER_SAVE,
  PAPER_COPY_TEXT, PAPER_SAVE_TEXT, PAPER_CLEAR};
static const int tools_order_group[] = {1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5};
_Static_assert(sizeof tools_order / sizeof tools_order[0] == sizeof tools_order_group / sizeof tools_order_group[0],
               "a group for each Tools item");
static int tools_groups(const char *model) {   /* a bit per group */
  /* A 41CX with no HP-IL or printer module plugged in: its modules, memory and card reader. */
  if (!strcmp(model, "41cx")) return 1 << 1 | 1 << 2 | 1 << 3;
  if (!strcmp(model, "67")) return 1 << 3;
  if (!strcmp(model, "97")) return 1 << 3 | 1 << 5;
  /* The HP-75C: its modules, HP-IL (Virtual HP-IL, PIL-Box, its HP-IL Devices), its HP-IL
     printer's paper. */
  if (!strcmp(model, "75c")) return 1 << 1 | 1 << 4 | 1 << 5;
  return 1 << 2;                               /* the 15C: the Nut RAM Editor (a Voyager is a Nut) */
}
/* The 41's File menu without Get / Put HP-41 User Programs and the HP-41 Program
   Catalog; New HP-41 Session stays. */
static int file_menu_41(HWND w) {
  HMENU file = capability_menus[0];
  last_capabilities = ~0u; capabilities_menu(w);
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)file, 0);
  print_menu(file, "File (41cx)");
  bool session = false;
  for (int i = 0; i < GetMenuItemCount(file); i++) {
    char text[96] = "";
    GetMenuStringA(file, (UINT)i, text, sizeof text, MF_BYPOSITION);
    require(!strstr(text, "User Programs") && !strstr(text, "Program Catalog"), "no HP-41 program items");
    session |= strstr(text, "New &HP-41 Session") != NULL;
  }
  require(session, "New HP-41 Session stays");
  menu_shot(w, file, "file-menu-41cx");
  sim_advance(app->sim,300000);
  unsigned char program[] = {0xc0,0,0xf2,0,'P',0x11,0xc0,0,0x0d};
  require(np_hp41_import_raw_bytes(app,program,sizeof program), "load P");
  SendMessage(w,WM_COMMAND,HP41_NEW,0);
  require(!session_modules && np_hp41_has_global_label(app,"P"), "empty ports, Cancel keeps P");
  session_answer = IDOK;
  SendMessage(w,WM_COMMAND,HP41_NEW,0);
  sim_advance(app->sim,300000);
  require(!np_hp41_has_global_label(app,"P"), "OK clears P");
  char why[256];
  require(np_module_install(app,"build/all-calculators/modules/WAND.MOD",1,why,sizeof why),why);
  session_answer = IDNO;
  SendMessage(w,WM_COMMAND,HP41_NEW,0);
  require(session_modules && sim_get_next_module(app->sim,NULL), "No keeps the module");
  puts("PASS File menu without the HP-41 program items");
  return 0;
}
static void load_program_case(HWND w, HMENU tools);
static void hp75_type_line(const char *line) {
  for (; *line; line++) { np_key(app, *line, true); np_key(app, *line, false); }
  for (int i = 0; i < 70; i++) np_tick(app, .05);
}
static void hp75_assign_loop(void) {
  char names[64], assign[110];
  capricorn_loop_names(app->sim, names, sizeof names);
  snprintf(assign, sizeof assign, "ASSIGN IO '%s'\r", names);
  hp75_type_line(assign);
}
static int tools_case(HWND w) {
  const char *model = app->kml->model;
  HMENU tools = capability_menus[1];
  last_capabilities = ~0u; capabilities_menu(w);
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)tools, 0);
  char title[64]; snprintf(title, sizeof title, "Tools (%s)", model);
  print_menu(tools, title);
  int n = GetMenuItemCount(tools), last_rank = -1, last_group = 0, seen = 0;
  bool separator_before = false, any = false;
  for (int i = 0; i < n; i++) {
    MENUITEMINFOA info = {sizeof info}; info.fMask = MIIM_FTYPE | MIIM_ID | MIIM_SUBMENU;
    GetMenuItemInfoA(tools, (UINT)i, TRUE, &info);
    if (info.fType & MFT_SEPARATOR) {
      require(any && !separator_before && i < n - 1, "no leading, doubled or trailing separator");
      separator_before = true;
      continue;
    }
    UINT id = info.hSubMenu == printer_mode_popup ? 0xffff : info.wID;
    int rank = -1;
    for (unsigned k = 0; k < sizeof tools_order / sizeof tools_order[0]; k++) if (tools_order[k] == id) rank = (int)k;
    int group = rank < 0 ? 0 : tools_order_group[rank];
    if (group) {
      require(rank > last_rank, "the calculator's tools in the order");
      require(group == last_group ? !separator_before : separator_before, "one separator between groups, none within");
      last_rank = rank; seen |= 1 << group;
    } else
      require(!last_group, "the universal tools come first");
    last_group = group; separator_before = false; any = true;
  }
  require(seen == tools_groups(model), "the groups this calculator has");
  char shot[64]; snprintf(shot, sizeof shot, "tools-%s", model);
  menu_shot(w, tools, shot);
  printf("%s: Tools groups 0x%x in order, separators only between groups\n", model, seen);
  if (!strcmp(model, "41cx")) {
    close_run(100);  /* Let the HP-41 initialize its memory before reading the division. */
    close_key('1');
    stack_forget_edit_mode();
    SendMessage(w, WM_COMMAND, USER_STACK, 0);
    pump(5);
    require(stack_panel.note && stack_panel.storage, "HP-41 memory and register labels");
    int failures = 0;
    for (int on = 1; on >= 0; --on) {
      stack_edit_mode(on);
      pump(5);
      save_screen(on ? "stack-on" : "stack-off", user_stack_window, 0);
      /* A full repaint must not change the text that the resize left on screen. */
      HWND label = GetDlgItem(user_stack_window, on ? STACK_NOTE : STACK_STORAGE_TITLE);
      int width, height, x, y;
      uint32_t *before = read_client_pixels(label, &width, &height, false);
      RedrawWindow(label, NULL, NULL, RDW_ERASE | RDW_INVALIDATE | RDW_UPDATENOW);
      uint32_t *after = read_client_pixels(label, &x, &y, false);
      require(before && after && width == x && height == y, "stack label pixels");
      int changed = 0;
      for (int i = 0; i < width * height; ++i) changed += ((before[i] ^ after[i]) & 0xffffff) != 0;
      free(before); free(after);
      printf("Edit Mode %s: %d label pixels changed on repaint\n", on ? "on" : "off", changed);
      failures += changed != 0;
    }
    return failures;
  }
  if (!strcmp(model, "75c")) {
    /* HP-75 HP-IL Devices, with a new cassette image in HDRIVE2 */
    char intro[2048], keys[8192];
    np_keyboard_intro(app,0,intro,sizeof intro);
    np_keyboard_help(app,0,keys,sizeof keys);
    require(strstr(intro,"CTL D") && strstr(intro,"CTL Q") && strstr(keys,"Shift+F11") && !strstr(keys,"F12"),
            "F12 is reserved for turbo, with or without Shift");
    char text[64] = "";
    GetMenuStringA(tools, HP75_HPIL, text, sizeof text, MF_BYCOMMAND);
    require(!strcmp(text, "HP-75 HP-IL Devices..."), "Tools > HP-75 HP-IL Devices...");
    np_hp75_hpil saved, h;
    np_hp75_get_hpil(app, &saved);
    h = saved;
    char temp[MAX_PATH], error[200], about[200];
    GetTempPathA(sizeof temp, temp);
    snprintf(h.disc[1], sizeof h.disc[1], "%sreview-cassette.dat", temp);
    require(np_hp75_new_image(h.disc[1], 0, error, sizeof error), "a new cassette image");
    h.devices |= NP_HP75_DISC2;
    np_hp75_set_hpil(app, &h);
    SendMessage(w, WM_COMMAND, HP75_HPIL, 0);
    require(IsWindow(hp75_hpil_window), "the HP-75 HP-IL Devices window opens");
    hp75_defaults = true;
    hp75_load_choose(w);
    hp75_hpil_command(hp75_hpil_window, HP75IL_DOS_OUT_CHOOSE);
    hp75_defaults = false;
    printf("HP-75 default extensions: Load Program %s, DOSLINK output %s\n",
           load_default ? load_default : "-", dos_default ? dos_default : "-");
    require(load_default && !strcmp(load_default,"dat") && dos_default && !strcmp(dos_default,"dat"),
            "HP-75 file defaults stay .dat");
    GetDlgItemTextA(hp75_hpil_window, HP75IL_DRIVE_ABOUT + 1, about, sizeof about);
    require(strstr(about, "128 KB") != NULL, "HDRIVE2 shows its cassette");
    require(IsDlgButtonChecked(hp75_hpil_window, HP75IL_DRIVE2_ON) == BST_CHECKED, "HDRIVE2 is on the loop");
    require(IsDlgButtonChecked(hp75_hpil_window, HP75IL_DRIVE1_ON) == BST_CHECKED, "HDRIVE1 is on the loop");
    char names[64];
    capricorn_loop_names(app->sim, names, sizeof names);
    require(strstr(names, ":D1,:D2,:PR") != NULL, "HDRIVE2 comes right after HDRIVE1, before the printer");
    pump(30);
    save_screen("hp75-hpil-devices", hp75_hpil_window, 0);
    /* Copy to the cassette without closing the window. */
    HWND focus = GetFocus();
    hp75_type_line("");   /* finish startup */
    hp75_assign_loop();
    hp75_type_line("10 DISP 1\r");
    hp75_type_line("NAME 'ONE'\r");
    hp75_type_line("COPY 'ONE' TO 'ONE:D2'\r");
    require(np_hp75_check_image(h.disc[1], about, sizeof about) && strstr(about, "1 file"), "COPY to HDRIVE2");
    pump(60);
    GetDlgItemTextA(hp75_hpil_window, HP75IL_DRIVE_ABOUT + 1, about, sizeof about);
    printf("HDRIVE2 after COPY: %s\n", about);
    require(strstr(about, "1 file") && GetFocus() == focus, "the file count follows COPY without taking focus");
    /* HDRIVE1's On the loop, as a click: off the loop, its buttons grayed */
    SendDlgItemMessageA(hp75_hpil_window, HP75IL_DRIVE1_ON, BM_CLICK, 0, 0);
    pump(10);
    capricorn_loop_names(app->sim, names, sizeof names);
    require(!(np_hp75_hpil_devices(app) & NP_HP75_DISC) && !strstr(names, ":D1") && !strncmp(names, ":D2", 3),
            "HDRIVE1 off the loop, HDRIVE2 first");
    require(!IsWindowEnabled(GetDlgItem(hp75_hpil_window, HP75IL_DRIVE_CHOOSE)), "HDRIVE1's Choose... is grayed");
    save_screen("hp75-hpil-devices-hdrive1-off", hp75_hpil_window, 0);
    /* DOSLINK output first. Neither Choose nor New may assign it as a drive. */
    h.disc[0][0] = 0;
    h.devices |= NP_HP75_DOSLINK;
    strcpy(h.dos_out, h.disc[1]);
    h.disc[1][0] = 0;
    np_hp75_set_hpil(app, &h);
    strcpy(state_open_path, h.dos_out);
    hp75_hpil_drive_choose(hp75_hpil_window, 1);
    state_open_path[0] = 0;
    strcpy(export_path, h.dos_out);
    pick_cassette = true;
    hp75_hpil_drive_new(hp75_hpil_window, 1);
    pick_cassette = false;
    export_path[0] = 0;
    np_hp75_get_hpil(app, &h);
    require(hpil_conflicts == 2 && !*h.disc[1], "DOSLINK output refused by both drive pickers");
    strcpy(h.disc[1], h.dos_out);
    h.read_only[1] = true;
    np_hp75_set_hpil(app, &h);
    require(np_hp75_hpil_refused(app) == NP_HP75_DOSLINK, "restored DOSLINK cannot overwrite the cassette");
    DestroyWindow(hp75_hpil_window);
    np_hp75_set_hpil(app, &saved);
    hp75_assign_loop();   /* Load Program needs the original loop again. */
    DeleteFileA(h.disc[1]);
    printf("75c: HP-75 HP-IL Devices shows HDRIVE2's cassette [%s]; HDRIVE1 off: [%s]\n", about, names);
    load_program_case(w, tools);
  }
  return 0;
}

/* Load Program's checklist, saved while its modal loop shows
   it, then Load chosen. */
static int load_listed, load_checked;
static VOID CALLBACK load_shot_timer(HWND w, UINT message, UINT_PTR id, DWORD time) {
  (void)message; (void)time;
  KillTimer(w, id);
  HWND d = FindWindowA("#32770", "Load Program");
  if (!d) return;
  HWND list = GetDlgItem(d, HP75LD_LIST);
  load_listed = ListView_GetItemCount(list);
  load_checked = 0;
  for (int i = 0; i < load_listed; i++) load_checked += ListView_GetCheckState(list, i) != 0;
  RedrawWindow(d, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  save_screen("hp75-load-program", d, 0);
  EnumChildWindows(d, settings_fits_child, (LPARAM)d);
  SendMessage(d, WM_COMMAND, IDOK, 0);
}
static void load_program_case(HWND w, HMENU tools) {
  char text[64] = "";
  GetMenuStringA(tools, HP75_LOAD, text, sizeof text, MF_BYCOMMAND);
  require(!strcmp(text, "Load Program..."), "Tools > Load Program...");
  /* the Program Library lists a LEX file by its bytes and says how it loads */
  np_pl_show(w, &app, ui_font);
  require(np_pl.library != NULL, "the Program Library (programs/ beside the executable)");
  size_t lex = 0, count = np_program_library_count(np_pl.library);
  while (lex < count && strcmp(np_program_library_entry(np_pl.library, lex)->name, "HPILCMDS")) lex++;
  require(lex < count && np_program_entry_hp75_raw(np_program_library_entry(np_pl.library, lex)),
          "the I/O Utilities LEX file (HPILCMDS) in the library");
  int choices = (int)SendMessageW(np_pl.books, CB_GETCOUNT, 0, 0), book = 0;
  while (book < choices && np_pl.book_of_choice[book] != (int)np_program_library_entry(np_pl.library, lex)->book) book++;
  require(book < choices, "the I/O Utilities book offered on the HP-75");
  SendMessageW(np_pl.books, CB_SETCURSEL, book, 0);
  np_pl_rows();
  int row = 0;
  while (row < np_pl.rows && np_pl.entry_of_row[row] != (int)lex) row++;
  require(row < np_pl.rows, "HPILCMDS listed");
  ListView_SetItemState(np_pl.list, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  np_pl_details();
  WCHAR size[32], info[2048];
  LVITEMW cell = {.iSubItem = 1, .pszText = size, .cchTextMax = 32};
  SendMessageW(np_pl.list, LVM_GETITEMTEXTW, (WPARAM)row, (LPARAM)&cell);
  GetWindowTextW(np_pl.info, info, 2048);
  require(!wcscmp(size, L"1252 bytes") && wcsstr(info, L"HP-75 LEX file, loaded as the file HPILCMDS") &&
          wcsstr(info, L"Length: 1252 bytes") && wcsstr(info, L"Manual: https://literature.hpcalc.org/items/1081") &&
          !wcsstr(info, L"worked example"), "the LEX file's row and details");
  pump(10);
  save_screen("hp75-library-lex", np_pl.window, 0);
  np_pl_close();
  /* a LIF image of the Program Library's three LEX files */
  static const char *names[] = {"HPILCMDS", "MCOPY", "INSTALL"};
  np_hp75_load_set all = {0};
  char why[600], path[MAX_PATH], image[MAX_PATH];
  for (int i = 0; i < 3; i++) {
    np_hp75_load_set one;
    char relative[64];
    snprintf(relative, sizeof relative, "pacs/programs-hp75-lex/%s.75", names[i]);
    source_file(path, sizeof path, relative);
    require(np_hp75_load_read_file(path, &one, why, sizeof why) && one.count == 1, why);
    np_hp75_load_file *more = realloc(all.files, (all.count + 1) * sizeof *more);
    require(more != NULL, "memory");
    all.files = more;
    all.files[all.count++] = one.files[0];
    free(one.files);
  }
  GetTempPathA(sizeof path, path);
  snprintf(image, sizeof image, "%sreview-lex.lif", path);
  require(np_hp75_load_image(&all, NULL, image, why, sizeof why), why);
  np_hp75_load_free(&all);
  SetTimer(w, 0x5158, 600, load_shot_timer);
  hp75_load_path(w, image);
  KillTimer(w, 0x5158);
  require(load_listed == 3 && load_checked == 3, "the checklist lists the image's three LEX files, checked");
  require(strstr(load_result, "HPILCMDS (LEX, 1252 bytes)") && strstr(load_result, "INSTALL (LEX, 306 bytes)"),
          "the LEX files are in the HP-75's memory");
  require(np_hp75_has_file(app, "MCOPY"), "MCOPY in the HP-75's directory");
  for (const char *c = "CAT 'HPILCMDS'\r"; *c; c++) {   /* as typed: its catalog line */
    capricorn_type(app->sim, (uint8_t)*c);
    pump(6);
  }
  pump(40);
  save_screen("hp75-load-program-done", w, 0);
  /* again: each name asks Replace?, and No (the default) loads nothing */
  load_result[0] = 0;
  live_main = w;   /* as the system's own boxes, which leave no way to open another calculator behind them */
  live_answer = IDNO;
  live_open = "build/all-calculators/67-adaptive/67.kml";
  const np_app *asked = app;
  SetTimer(w, 0x5158, 600, load_shot_timer);
  hp75_load_path(w, image);
  KillTimer(w, 0x5158);
  live_open = NULL;
  live_answer = IDYES;
  printf("Load Program questions: main window %s, the other calculator %s\n", live_enabled ? "ENABLED" : "disabled", app == asked ? "refused" : "OPENED");
  require(live_boxes == 3 && !live_enabled && app == asked, "no calculator opens behind Replace?");
  require(load_replace_questions == 3 && !load_result[0], "Replace? for each, and No leaves them");
  DeleteFileA(image);
  printf("75c: Load Program listed %d, checked %d; %d Replace? answered No\n", load_listed, load_checked,
         load_replace_questions);
}

/* Another calculator is opened while a tool window's question or file dialog is up. The answer must not change it.
   The firmware switch, and Load Program on the HP-75, ask from the main window, which takes no calculator then. */
static char live_module[4096];
static const char *live_flag;
static void live_state(char *out, size_t size) {
  *out = 0;
  if (np_is_hp75(app)) {
    for (int p = 1; p <= NP_HP75_PORTS; p++) {
      char label[96] = ""; np_hp75_port_label(app, p, label, sizeof label);
      snprintf(out + strlen(out), size - strlen(out), "[%s]", label);
    }
    snprintf(out + strlen(out), size - strlen(out), " memory module %d", np_hp75_ram_module(app));
    return;
  }
  np_port_module ports[4];
  np_ports_current(app, ports);
  for (int p = 0; p < 4; p++) {
    char label[96] = ""; np_port_module_label(&ports[p], label, sizeof label);
    snprintf(out + strlen(out), size - strlen(out), "[%s]", label);
  }
  if (live_flag) {
    char line[64], *fields = np_register_fields(app);
    snprintf(line, sizeof line, "\nF\t%s\t1", live_flag);
    snprintf(out + strlen(out), size - strlen(out), " flag %s %s", live_flag, fields && strstr(fields, line) ? "set" : "clear");
    free(fields);
  }
}
static char live_before[1024];
static void live_plug(void) {   /* a module in port 1, so that there is something to lose */
  char why[600] = "";
  sim_advance(app->sim, 300000);
  if (np_is_hp75(app)) {
    /* A new HP-75 asks for the date first, and does not turn off for a module until it has it. */
    for (const char *c = " 12092026120000\r"; *c; c++) {
      if (*c != ' ') capricorn_type(app->sim, (uint8_t)*c);
      for (int tenths = 0; tenths < 50 && (tenths < 2 || !capricorn_machine(app->sim)->light_sleep); tenths++) sim_advance(app->sim, 10000);
    }
    if (!np_hp75_ram_module(app)) require(np_hp75_ram_change(app, true, why, sizeof why), why);
    require(np_hp75_port_change(app, 1, live_module, why, sizeof why), why);
  } else require(np_module_install(app, live_module, 1, why, sizeof why), why);
  live_state(live_before, sizeof live_before);
}
static int calculator_question(HWND w) {
  static const char *const names[] = {"Replace", "Remove", "Move", "From file...", "flag", "HP-75 Replace", "HP-75 Remove",
                                      "HP-75 memory module"};
  static char other_module[4096];
  int changed = 0;
  live_main = w;
  for (int i = 0; i < 8; i++) {
    const bool hp75 = i >= 5;
    const char *face = hp75 ? "build/all-calculators/75c-adaptive/75c.kml" : "build/all-calculators/41cx-adaptive/41cx.kml";
    const char *other = hp75 ? face : "build/all-calculators/41cv-adaptive/41cv.kml";
    live_flag = NULL;
    require(load(w, face), face);
    if (hp75) {
      unsigned m = 0;
      while (m < np_hp75_module_count && !np_hp75_module_available(app, m)) m++;
      require(m < np_hp75_module_count, "an HP-75 module");
      snprintf(live_module, sizeof live_module, "%s", np_hp75_modules[m].file);
    } else {
      live_module[0] = other_module[0] = 0;
      for (unsigned m = 0; m < np_standard_module_count; m++) {
        const char *file = np_standard_modules[m].file;
        if (!strcmp(file, "MATH.MOD")) modules_path(&np_standard_modules[m], live_module, sizeof live_module);
        if (!strcmp(file, "STAT.MOD")) modules_path(&np_standard_modules[m], other_module, sizeof other_module);
      }
      require(np_known_file(live_module) && np_known_file(other_module), "two HP-41 modules");
    }
    live_plug();
    HWND window;
    if (i == 4) {
      SendMessage(w, WM_COMMAND, USER_STACK, 0);
      refresh_user_stack();
      window = user_stack_window;
      char question[1024];
      for (int f = 0; f < 56 && !live_flag; f++)
        if (stack_panel.flag_writable[f] && np_flag_question(app, np_flag_number(stack_panel.flag_label[f]), true, question, sizeof question) &&
            IsDlgButtonChecked(window, STACK_FLAG + f) != BST_CHECKED) {
          static char label[16];
          snprintf(label, sizeof label, "%s", stack_panel.flag_label[f]);
          live_flag = label;
          live_answer = STACK_FLAG + f;
        }
      require(live_flag != NULL, "a flag that asks");
    } else {
      SendMessage(w, WM_COMMAND, hp75 ? HP75_MODULES : MODULE_REMOVE, 0);
      window = hp75 ? hp75_module_window : module_window;
      if (hp75) hp75_modules_refresh(window); else modules_refresh(window);
    }
    require(IsWindow(window), "the tool window is open");
    WPARAM press = i == 0 ? MW_LOAD + 1 : i == 1 ? MW_REMOVE + 1 : i == 2 ? MW_MOVE + 1 : i == 3 ? MW_LOAD + 2 : i == 4 ? (WPARAM)live_answer :
                   i == 5 ? H75_LOAD + 1 : i == 6 ? H75_REMOVE + 1 : H75_MEMORY;
    live_answer = IDYES;
    if (i == 0) { open_choices(1); SendMessageA(GetDlgItem(window, MW_CHOICE + 1), CB_SETCURSEL, 1, 0); }
    if (i == 3) {
      HWND combo = GetDlgItem(window, MW_CHOICE + 2);
      SendMessageA(combo, CB_SETCURSEL, (WPARAM)(module_choices(2) - 1), 0);
      strcpy(state_open_path, other_module);
    }
    if (i == 5) SendMessageA(GetDlgItem(window, H75_CHOICE + 1), CB_SETCURSEL, 2, 0);
    live_after = live_plug;
    live_open = other;
    int before = live_switched;
    SendMessage(window, WM_COMMAND, press, 0);
    *state_open_path = 0;
    live_open = NULL;
    require(live_switched == before + 1, "another calculator was opened behind the question");
    char after[1024];
    live_state(after, sizeof after);
    bool same = !strcmp(after, live_before);
    changed += !same;
    printf("%s: the other calculator is %s\n   %s\n   %s\n", names[i], same ? "unchanged" : "CHANGED", live_before, after);
    fflush(stdout);
    if (IsWindow(window)) DestroyWindow(window);
  }
  /* The firmware switch: the main window asks, so nothing can be opened behind it. */
  live_after = NULL;
  require(load(w, "build/all-calculators/15c-adaptive/15c.kml"), "the HP-15C");
  sim_advance(app->sim, 300000);
  int f = 0;
  while (np_firmware_name(app, f) && !strcmp(np_firmware_name(app, f), np_firmware_current(app))) f++;
  require(np_firmware_name(app, f) != NULL, "another firmware");
  const np_app *asked = app;
  int boxes = live_boxes, enabled = live_enabled;
  live_answer = IDCANCEL;
  live_open = "build/all-calculators/67-adaptive/67.kml";
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)capability_menus[0], 0);
  firmware_settle(w);
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)firmware_menu, 0);
  SendMessage(w, WM_COMMAND, GetMenuItemID(firmware_menu, f), 0);
  live_open = NULL;
  live_answer = IDYES;
  printf("firmware question: main window %s, the other calculator %s\n", live_enabled > enabled ? "ENABLED" : "disabled",
         app == asked ? "refused" : "OPENED");
  printf("%d of 8 answers changed the other calculator\n", changed);
  fflush(stdout);
  require(live_boxes == boxes + 1 && live_enabled == enabled && app == asked, "no calculator opens behind the firmware question");
  require(!changed, "an answer never changes another calculator");
  return 0;
}

/* File > Recent Calculators names each calculator in full, as its caption does,
   with its face when it isn't the Default one; any other file by its file name. */
static HMENU recent_submenu(HWND w) {
  HMENU file = GetSubMenu(np_main_menu(w), 0);
  for (int i = 0; i < GetMenuItemCount(file); i++) {
    char label[64] = "";
    GetMenuStringA(file, (UINT)i, label, sizeof label, MF_BYPOSITION);
    if (!strcmp(label, "&Recent Calculators")) return GetSubMenu(file, i);
  }
  return NULL;
}
static int recent_case(HWND w) {
  require(recent_submenu(w) != NULL, "File > Recent Calculators");
  /* As a user does: from the catalog beside nonpareil.exe (calculators/). */
  require(known_calculators.count > 0, "a catalog of calculators (calculators/ beside the executable)");
  require(load(w, "build/all-calculators/15c-adaptive/15c.kml"), "open the 15C");
  require(load(w, "build/all-calculators/41cx-adaptive/41cx.kml"), "open the 41CX");
  require(load(w, "build/all-calculators/15c-dmstyle/15c.kml"), "open the DM-style 15C");
  recent_touch("C:\\Users\\user\\Documents\\my session.lod");
  rebuild_recent_menu(w);
  HMENU recent = recent_submenu(w);
  print_menu(recent, "File > Recent Calculators");
  static const char *want[] = {"&1 my session.lod", "&2 HP-15C Programmable Scientific Calculator (DM Style)",
                               "&3 HP-41CX Programmable Scientific Calculator",
                               "&4 HP-15C Programmable Scientific Calculator"};
  for (int i = 0; i < 4; i++) {
    char text[320] = "";
    GetMenuStringA(recent, (UINT)i, text, sizeof text, MF_BYPOSITION);
    if (strcmp(text, want[i])) printf("entry %d: [%s], want [%s]\n", i + 1, text, want[i]);
    require(!strcmp(text, want[i]), "a Recent Calculators entry by its full name, or a file by its name");
  }
  SendMessage(w, WM_COMMAND, RECENT_BASE + 2, 0);   /* the 41CX entry opens the 41CX */
  require(!strcmp(app->kml->model, "41cx"), "the entry opens its calculator");
  menu_shot(w, recent, "recent-calculators");
  puts("Recent Calculators: full names, the face's when not the Default, a file's name otherwise");
  return 0;
}

/* "From file..." takes a .ROM image. SANDBOX.ROM (SandBox's
   words) loads into port 1, converted into %LOCALAPPDATA%\NonpareilPlus\
   ConvertedROMs, and 2 XEQ "SINH" gives 3.6269; IR-PRINT.ROM (a page and a
   bank with no function table) asks how its pages are laid out: Cancel
   changes nothing, No loads them as banks of one page; an image of 8191 bytes
   is refused and changes nothing. */
static void rom_from_module(const char *mod_path, const char *rom_path) {
  FILE *f = fopen(mod_path, "rb");
  require(f != NULL, "bundled module for the ROM image");
  static unsigned char mod[729 + 8 * 5188];
  size_t n = fread(mod, 1, sizeof mod, f); fclose(f);
  require(n >= 729 + 5188 && !memcmp(mod, "MOD1", 4), "a MOD1 module");
  f = fopen(rom_path, "wb");
  require(f != NULL, "write the ROM image");
  for (unsigned i = 0; i < mod[696]; i++)
    for (unsigned k = 0; k < 1024; k++) {
      const unsigned char *p = mod + 729 + i * 5188 + 36 + 5 * k;
      unsigned w[4] = {p[0] | (p[1] & 3u) << 8, (p[1] >> 2) | (p[2] & 0xfu) << 6, (p[2] >> 4) | (p[3] & 0x3fu) << 4,
                       (p[3] >> 6) | (unsigned)p[4] << 2};
      for (unsigned j = 0; j < 4; j++) { fputc((int)(w[j] >> 8), f); fputc((int)(w[j] & 0xff), f); }
    }
  fclose(f);
}
static void rom_load(int port, const char *rom_path) {
  snprintf(rom_open_path, sizeof rom_open_path, "%s", rom_path);
  HWND combo = GetDlgItem(module_window, MW_CHOICE + port);
  LRESULT from = combo_find(combo, -1);
  char text[96]; combo_text(combo, from, text, sizeof text);
  require(from > 0 && !strcmp(text, "From file..."), "From file... is in the drop-down");
  SendMessageA(combo, CB_SETCURSEL, (WPARAM)from, 0);
  SendMessage(module_window, WM_COMMAND, MW_LOAD + port, 0);
  pump(2);
}
static void rom_run(double seconds) {
  double rate = calcdef_get_clock_frequency(sim_get_calcdef(app->sim)) /
                get_arch_info(calcdef_get_arch(sim_get_calcdef(app->sim)))->word_length;
  sim_advance(app->sim, (uint64_t)(seconds * rate));
}
static void rom_key(int key) { sim_key(app->sim, key, true); rom_run(0.1); sim_key(app->sim, key, false); rom_run(0.4); }
static void rom_char(char c) { np_key(app, c, true); rom_run(0.1); np_key(app, c, false); rom_run(0.2); }
static HTREEITEM wand_heading(const wchar_t *name) {
  for (HTREEITEM row = TreeView_GetRoot(wand.tree); row; row = TreeView_GetNextSibling(wand.tree, row)) {
    WCHAR text[128];
    TVITEMW item = {.mask = TVIF_TEXT, .hItem = row, .pszText = text, .cchTextMax = ARRAYSIZE(text)};
    if (SendMessageW(wand.tree, TVM_GETITEMW, 0, (LPARAM)&item) && !wcsncmp(text, name, wcslen(name))) return row;
  }
  return NULL;
}

static int wand_case(HWND w) {
  char why[600] = "";
  const char *path = "build/all-calculators/modules/WAND.MOD";
  HMENU menu = capability_menus[1];
  rom_run(3); rom_key(44);
  require(GetMenuState(menu, WAND_WINDOW, MF_BYCOMMAND) == (UINT)-1, "no Wand without its module");
  require(np_module_install(app, path, 1, why, sizeof why), why);
  require(np_module_install(app, "build/all-calculators/modules/MATH.MOD", 3, why, sizeof why), why);
  require(np_module_install(app, "build/all-calculators/modules/CARD-RDR.MOD", 4, why, sizeof why), why);
  rom_run(3); rom_key(44);
  capabilities_menu(w);
  require(GetMenuState(menu, WAND_WINDOW, MF_BYCOMMAND) != (UINT)-1, "Tools offers the Wand");
  SendMessage(w, WM_COMMAND, WAND_WINDOW, 0);
  HWND window = wand_window;
  require(IsWindowVisible(window), "Wand window");
  if (getenv("NP_REVIEW_SCREENSHOTS")) {
    MoveWindow(w, 24, 30, 450, 770, TRUE);
    pump(6);
    RECT face;
    GetWindowRect(w, &face);
    MoveWindow(window, face.right + 12, face.top, 610, face.bottom - face.top, TRUE);
  }
  WCHAR title[64];
  GetMenuStringW(menu, WAND_WINDOW, title, ARRAYSIZE(title), MF_BYCOMMAND);
  require(!wcscmp(title, L"82153A Barcode Wand..."), "Wand command");
  GetWindowTextW(window, title, ARRAYSIZE(title));
  require(!wcscmp(title, L"82153A Barcode Wand"), "Wand title");
  HTREEITEM cat = TreeView_GetRoot(wand.tree);
  require(cat && cat == wand_heading(L"My programs") && strstr(wand.snapshot, "\tNo programs in memory\t\t!\n"),
          "empty CAT 1 comes first");
  for (HTREEITEM row = cat; row; row = TreeView_GetNextSibling(wand.tree, row))
    require(!(TreeView_GetItemState(wand.tree, row, TVIS_EXPANDED) & TVIS_EXPANDED), "start collapsed");
  pump(6);
  save_screen("win32-wand-closed", w, 0);
  wand_activate(cat);
  wand_activate(TreeView_GetChild(wand.tree, cat));
  require(!GetWindowTextLengthW(wand.status), "empty message does not scan");
  pump(6);
  save_screen("win32-wand-empty", w, 0);
  require(np_hp41_import_raw_bytes(app, wand_programs, sizeof wand_programs), "load program labels");
  SendMessageW(window, WM_TIMER, 1, 0);
  require(!strstr(wand.snapshot, "No programs") && strstr(wand.snapshot, "GTO \"DOUBLE\""), "live CAT 1");
  HTREEITEM program = TreeView_GetRoot(wand.tree);
  while (program) {
    TVITEMW item = {.mask = TVIF_PARAM, .hItem = program};
    SendMessageW(wand.tree, TVM_GETITEMW, 0, (LPARAM)&item);
    if (item.lParam && strstr((const char *)item.lParam, ":XEQ \"ANSWER\"")) break;
    program = TreeView_GetNextVisible(wand.tree, program);
  }
  if (program) {
    TreeView_SelectItem(wand.tree, program);
    wand_activate(program);
    rom_run(2);
  }
  RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  RedrawWindow(window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  pump(8);
  save_screen("win32-wand", w, 0);
  RECT treeBefore, treeAfter;
  GetWindowRect(wand.tree, &treeBefore);
  for (int i = WAND_NUMBER; i <= WAND_APPEND; i++)
    require(!IsWindowVisible(GetDlgItem(window, i)), "empty Wand field hides scan buttons");
  require(GetNextDlgTabItem(window, wand.entry, FALSE) == wand.tree, "Tab to paper keyboard");
  HWND numeric = GetDlgItem(window, WAND_NUMBER);
  SetWindowTextW(wand.entry, L"1E-");
  require(!IsWindowEnabled(numeric), "incomplete exponent");
  SetWindowTextW(wand.entry, L"1E-2");
  require(IsWindowVisible(numeric) && IsWindowEnabled(numeric) &&
          GetNextDlgTabItem(window, wand.entry, FALSE) == numeric, "Tab to Number");
  GetWindowRect(wand.tree, &treeAfter);
  require(treeAfter.top > treeBefore.top && treeAfter.bottom == treeBefore.bottom, "empty field gives the tree more space");
  GetWindowTextW(GetDlgItem(window, WAND_APPEND), title, ARRAYSIZE(title));
  require(!wcscmp(title, L"Append to ALPHA"), "append label");
  SetWindowTextW(wand.entry, L"");
  RECT cleared;
  GetWindowRect(wand.tree, &cleared);
  require(EqualRect(&treeBefore, &cleared), "clearing returns the tree to its original height");
  TVITEMW selected = {.mask = TVIF_PARAM, .hItem = TreeView_GetSelection(wand.tree)};
  require(SendMessageW(wand.tree, TVM_GETITEMW, 0, (LPARAM)&selected) && selected.lParam &&
          strstr((const char *)selected.lParam, ":XEQ \"ANSWER\""), "return to the selected program");
  HTREEITEM chars = wand_heading(L"Characters");
  TreeView_Expand(wand.tree, chars, TVE_EXPAND);
  TreeView_SelectSetFirstVisible(wand.tree, TreeView_GetChild(wand.tree, chars));
  require(TreeView_GetFirstVisible(wand.tree) == TreeView_GetChild(wand.tree, chars), "scroll to the first character");
  SetWindowTextW(wand.entry, L"character");
  HTREEITEM match = TreeView_GetRoot(wand.tree);
  require(match && TreeView_GetFirstVisible(wand.tree) == match, "start a search at the top");
  for (int i = 0; i < 40 && match; i++) match = TreeView_GetNextVisible(wand.tree, match);
  require(match != NULL, "enough matching characters to scroll");
  TreeView_SelectSetFirstVisible(wand.tree, match);
  require(TreeView_GetFirstVisible(wand.tree) == match, "scroll through matches");
  SetWindowTextW(wand.entry, L"CHARACTER");
  require(TreeView_GetFirstVisible(wand.tree) == TreeView_GetRoot(wand.tree), "edited search starts at the top");
  SetWindowTextW(wand.entry, L"");
  chars = wand_heading(L"Characters");
  require(TreeView_GetFirstVisible(wand.tree) == TreeView_GetChild(wand.tree, chars), "return to the first visible character");
  SetWindowTextW(wand.entry, L"answer");
  require(!IsWindowEnabled(numeric) && GetNextDlgTabItem(window, wand.entry, FALSE) ==
          GetDlgItem(window, WAND_TEXT), "Tab skips disabled Number");
  pump(6);
  save_screen("win32-wand-search", w, 0);
  printf("XEQ ANSWER: [%s]\n", np_display_text(app));
  require(program && atoi(np_display_text(app)) == 42, "scan XEQ ANSWER");
  SetWindowTextW(wand.entry, L"avogadro");
  HTREEITEM group = TreeView_GetChild(wand.tree, TreeView_GetRoot(wand.tree));
  HTREEITEM constant = TreeView_GetChild(wand.tree, group);
  require(group && constant && strstr(wand.snapshot, wand.superscripts ? "6.02214076E23 mol⁻¹" :
                                     "6.02214076E23 mol^-1"), "Avogadro constant");
  TreeView_SelectItem(wand.tree, constant);
  wand_activate(constant);
  rom_run(1);
  uint64_t x;
  require(sim_read_ram(app->sim, 3, &x) && x == 0x06022140760023ULL, "scanned constant in X");
  SetWindowTextW(wand.entry, L"physical constants");
  pump(6);
  save_screen("win32-wand-constants", w, 0);
  rom_key(44);
  SetWindowTextW(wand.entry, L"Y");
  require(!wand_heading(L"Numbers and keys") && strstr(wand.snapshot, "\tY\tCharacter"), "Y matches visible rows");
  pump(6);
  save_screen("win32-wand-y", w, 0);
  SetWindowTextW(wand.entry, L"Character 00");
  require(strstr(wand.snapshot, "Character 002  LCD star"), "character LCD note");
  pump(6);
  save_screen("win32-wand-characters", w, 0);
  SetWindowTextW(wand.entry, L"wndd");
  require(strstr(wand.snapshot, "WNDDTA") && !strstr(wand.snapshot, "WNDSUB"), "filtered module");
  SetWindowTextW(wand.entry, L"7");
  HTREEITEM number = TreeView_GetChild(wand.tree, wand_heading(L"Numbers and keys"));
  require(number != NULL, "digit row");
  TreeView_SelectItem(wand.tree, number);
  NMTVKEYDOWN key = {.hdr = {wand.tree, WAND_TREE, TVN_KEYDOWN}, .wVKey = VK_RETURN};
  SendMessageW(window, WM_NOTIFY, WAND_TREE, (LPARAM)&key);
  rom_run(1);
  printf("wand 7: [%s]\n", np_display_text(app));
  require(atoi(np_display_text(app)) == 7, "scan from Wand tree");
  GetWindowRect(wand.tree, &cleared);
  require(EqualRect(&treeAfter, &cleared) && TreeView_GetSelection(wand.tree) == number,
          "a scan keeps the selected key in place");
  pump(6);
  save_screen("win32-wand-filled", w, 0);
  RECT client;
  GetClientRect(window, &client);
  MapWindowPoints(window, NULL, (POINT *)&client, 2);
  printf("Wand bottom margin %ld px\n", client.bottom - cleared.bottom);
  require(client.bottom - cleared.bottom == wand_px(8), "no Wand footer below the list");
  GetWindowTextW(wand.status, title, ARRAYSIZE(title));
  require(!wcscmp(title, L"Scanned 7") && IsWindowVisible(wand.status), "Wand announces a scan");
  HTREEITEM top = TreeView_GetFirstVisible(wand.tree);
  for (int i = 0; i < 100 && GetWindowTextLengthW(wand.status); i++) pump(5);
  GetWindowRect(wand.tree, &cleared);
  require(!GetWindowTextLengthW(wand.status) && EqualRect(&treeAfter, &cleared) &&
          TreeView_GetFirstVisible(wand.tree) == top, "feedback clears in place");
  SetWindowTextW(wand.entry, L"123456789012345");
  SendMessageW(window, WM_COMMAND, WAND_TEXT, 0);
  require(GetWindowTextLengthW(wand.status) > 0, "Wand error visible");
  SetWindowTextW(wand.entry, L"7");
  require(!GetWindowTextLengthW(wand.status), "editing clears an error");
  SendMessageW(window, WM_CLOSE, 0, 0);
  SendMessage(w, WM_COMMAND, WAND_WINDOW, 0);
  window = wand_window;
  require(wand.filtered && TreeView_GetRoot(wand.tree) &&
          !(TreeView_GetItemState(wand.tree, TreeView_GetRoot(wand.tree), TVIS_EXPANDED) & TVIS_EXPANDED),
          "reopen with draft and collapsed results");
  RECT before, after;
  GetWindowRect(window, &before);
  require(np_module_move_to(app, 1, 2, why, sizeof why), why);
  capabilities_menu(w);
  SendMessageW(window, WM_TIMER, 1, 0);
  GetWindowRect(window, &after);
  require(window == wand_window && EqualRect(&before, &after) && IsWindowVisible(window), "move keeps the window");
  SetWindowTextW(wand.entry, L"6.02214076E+23");
  require(np_module_remove_checked(app, 2, why, sizeof why), why);
  capabilities_menu(w);
  require(!wand_window && GetMenuState(menu, WAND_WINDOW, MF_BYCOMMAND) == (UINT)-1, "unplug closes Wand");
  require(np_module_install(app, path, 1, why, sizeof why), why);
  capabilities_menu(w);
  require(!wand_window, "plugging back in does not open a tool");
  SendMessage(w, WM_COMMAND, WAND_WINDOW, 0);
  wchar_t saved[64];
  GetWindowTextW(wand.entry, saved, 64);
  require(!wcscmp(saved, L"6.02214076E+23"), "unscanned number survives reopening");
  require(IsWindowVisible(GetDlgItem(wand_window, WAND_NUMBER)) &&
          IsWindowEnabled(GetDlgItem(wand_window, WAND_NUMBER)), "number action restored");
  return 0;
}
static int module_rom_case(HWND w) {
  require(np_capabilities(app) & NP_CAP_HP41, "an HP-41 is open");
  char scratch[MAX_PATH], sandbox[MAX_PATH], irprint[MAX_PATH], bad[MAX_PATH], label[96], status[600];
  require(GetEnvironmentVariableA("TMP", scratch, sizeof scratch) > 0, "test scratch directory");
  snprintf(sandbox, sizeof sandbox, "%s\\SANDBOX.ROM", scratch);
  snprintf(irprint, sizeof irprint, "%s\\IR-PRINT.ROM", scratch);
  snprintf(bad, sizeof bad, "%s\\SHORT.ROM", scratch);
  rom_from_module("build/all-calculators/modules/SANDBOX.MOD", sandbox);
  rom_from_module("build/all-calculators/modules/IR-PRINT.MOD", irprint);
  { FILE *f = fopen(bad, "wb"); require(f != NULL, "short image"); for (int i = 0; i < 8191; i++) fputc(0, f); fclose(f); }
  SendMessage(w, WM_COMMAND, MODULE_REMOVE, 0);
  require(IsWindow(module_window), "HP-41 Modules window opened");
  rom_run(1); rom_key(44); rom_run(0.5);   /* a fresh calculator shows MEMORY LOST */

  /* SANDBOX.ROM into port 1: converted, loaded, named by its file */
  rom_load(1, sandbox);
  GetDlgItemTextA(module_window, MW_LABEL + 1, label, sizeof label);
  GetDlgItemTextA(module_window, MW_STATUS, status, sizeof status);
  printf("SANDBOX.ROM: port 1 \"%s\"; status \"%s\"\n", label, status);
  require(rom_opens == 1 && rom_questions == 0 && !strcmp(label, "SANDBOX"), "SANDBOX.ROM loaded into port 1 without a question");
  char converted[MAX_PATH];
  snprintf(converted, sizeof converted, "%s\\NonpareilPlus\\ConvertedROMs\\SANDBOX.MOD", scratch);
  plugin_module_t *in = plugin_module_get_by_port(app->sim, 1);
  const char *loaded = in ? plugin_module_get_path(in) : "";
  printf("port 1's module file: %s\n", loaded);
  require(GetFileAttributesA(converted) != INVALID_FILE_ATTRIBUTES && loaded && !strcmp(loaded, converted),
          "the converted module is in LOCALAPPDATA\\NonpareilPlus\\ConvertedROMs and the port loads it");
  rom_char('2'); rom_key(41);
  rom_key(32); rom_key(4); for (const char *c = "SINH"; *c; c++) rom_char(*c); rom_key(4);
  rom_run(2);
  printf("2 XEQ \"SINH\": display \"%s\"\n", np_display_text(app));
  require(strstr(np_display_text(app), "3.6269") != NULL, "SINH of SANDBOX.ROM runs");
  rom_key(44);

  /* IR-PRINT.ROM into port 2: the question; Cancel changes nothing */
  rom_answer = IDCANCEL;
  rom_load(2, irprint);
  GetDlgItemTextA(module_window, MW_LABEL + 2, label, sizeof label);
  printf("IR-PRINT.ROM asks: %s\n-> Cancel: port 2 \"%s\"\n", rom_question, label);
  require(rom_questions == 1 && strstr(rom_question, "Yes: A lower and an upper page.") &&
          strstr(rom_question, "No: Banks of one page.") && !strcmp(label, "Empty"), "Cancel loads nothing");
  /* No: banks of one page */
  rom_answer = IDNO;
  rom_load(2, irprint);
  GetDlgItemTextA(module_window, MW_LABEL + 2, label, sizeof label);
  printf("-> No: port 2 \"%s\"\n", label);
  require(rom_questions == 2 && !strcmp(label, "IR-PRINT"), "No loads IR-PRINT.ROM as banks");
  in = plugin_module_get_by_port(app->sim, 2);
  np_port_module header;
  require(in && np_port_module_read(plugin_module_get_path(in), &header) && header.pages == 2, "two banks");
  { FILE *f = fopen(plugin_module_get_path(in), "rb"); unsigned char r[40]; require(f != NULL, "converted IR-PRINT");
    fseek(f, 729 + 5188, SEEK_SET); require(fread(r, 1, sizeof r, f) == sizeof r, "second record"); fclose(f);
    require(r[29] == 0x1f && r[31] == 2 && r[32] == 1, "the second page is bank 2 of the first"); }

  /* 8191 bytes: refused, nothing changed */
  rom_load(3, bad);
  GetDlgItemTextA(module_window, MW_LABEL + 3, label, sizeof label);
  GetDlgItemTextA(module_window, MW_STATUS, status, sizeof status);
  printf("SHORT.ROM (8191 bytes): \"%s\"; port 3 \"%s\"\n", rom_refusal, label);
  require(strstr(rom_refusal, "8191 bytes") && !strcmp(status, rom_refusal) && !strcmp(label, "Empty"), "a short image is refused");
  RedrawWindow(module_window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
  save_screen("win-modules-rom", module_window, 0);
  printf("HP-41 Modules: From file... loads .ROM images\n");
  return 0;
}

/* View > Lock Orientation locks the orientation shown; Rotate
   Orientation still turns a locked calculator, without a dialog, and the lock
   follows it (as on Android); and no sequence of rotating, locking and
   unlocking changes the size of either orientation's window: each orientation
   keeps the client size it first had, to the pixel. Run with Keep Proportions
   off and on. */
static int orientation_failures;
static void orientation_expect(int ok, const char *what) {
  if (!ok) { printf("FAIL %s\n", what); orientation_failures++; }
}
static int orientation_lock_case(HWND w) {
  require(np_is_adaptive(app) && np_has_two_orientations(app), "an adaptive face with two orientations");
  char standard = np_standard_orientation(app), other = standard == 'L' ? 'P' : 'L';
  for (int proportions = 0; proportions < 2; proportions++) {
    keep_proportions = proportions;
    np_set_orientation_lock(app, 0);
    if (np_shown_orientation(app) != standard) SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
    fit_scale(w, one_x_scale(w));
    RECT size[2] = {{0}};   /* [0] the standard orientation's client, [1] the other's */
    GetClientRect(w, &size[0]);
    int dialogs = rotate_dialogs;
    char message[220];
#define SIZE_OF(o) (&size[(o) == standard ? 0 : 1])
    for (int cycle = 0; cycle < 6; cycle++) {
      for (int side = 0; side < 2; side++) {
        char want = side ? standard : other, away = want == 'L' ? 'P' : 'L';
        RECT now;
        SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);   /* unlocked: to the other side */
        GetClientRect(w, &now);
        RECT *first = SIZE_OF(want);
        if (!first->right) *first = now;
        snprintf(message, sizeof message, "keep proportions %d, cycle %d: rotated to %c: shown %c, client %ldx%ld (first %ldx%ld)",
                 proportions, cycle, want, np_shown_orientation(app), now.right, now.bottom, first->right, first->bottom);
        orientation_expect(np_shown_orientation(app) == want && now.right == first->right && now.bottom == first->bottom, message);
        SendMessage(w, WM_COMMAND, ORIENTATION_LOCK, 0);
        GetClientRect(w, &now);
        snprintf(message, sizeof message, "keep proportions %d, cycle %d: locked in %c: lock %c, shown %c, client %ldx%ld",
                 proportions, cycle, want, np_orientation_lock(app) ? np_orientation_lock(app) : '-', np_shown_orientation(app),
                 now.right, now.bottom);
        orientation_expect(np_orientation_lock(app) == want && np_shown_orientation(app) == want &&
                           now.right == first->right && now.bottom == first->bottom, message);
        SendMessage(w, WM_INITMENUPOPUP, (WPARAM)view_menu, 0);
        UINT state = GetMenuState(view_menu, ROTATE_ORIENTATION, MF_BYCOMMAND);
        snprintf(message, sizeof message, "keep proportions %d, cycle %d: Rotate Orientation offered while locked in %c",
                 proportions, cycle, want);
        orientation_expect(state != (UINT)-1 && !(state & (MF_GRAYED | MF_DISABLED)), message);
        /* Rotate while locked: it turns, the lock follows, each side keeps its size; and back. */
        for (int turn = 0; turn < 2; turn++) {
          char to = turn ? want : away;
          RECT *expected = SIZE_OF(to);
          SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
          GetClientRect(w, &now);
          if (!expected->right) *expected = now;
          snprintf(message, sizeof message, "keep proportions %d, cycle %d: Rotate while locked, to %c: lock %c, shown %c, "
                   "client %ldx%ld (first %ldx%ld), face %dx%d",
                   proportions, cycle, to, np_orientation_lock(app) ? np_orientation_lock(app) : '-', np_shown_orientation(app),
                   now.right, now.bottom, expected->right, expected->bottom, app->width, app->height);
          orientation_expect(np_orientation_lock(app) == to && np_shown_orientation(app) == to &&
                             now.right == expected->right && now.bottom == expected->bottom && app->width == now.right, message);
        }
        SendMessage(w, WM_COMMAND, ORIENTATION_LOCK, 0);   /* unlock */
        GetClientRect(w, &now);
        snprintf(message, sizeof message, "keep proportions %d, cycle %d: unlocked in %c: lock %c, shown %c, client %ldx%ld",
                 proportions, cycle, want, np_orientation_lock(app) ? np_orientation_lock(app) : '-', np_shown_orientation(app),
                 now.right, now.bottom);
        orientation_expect(!np_orientation_lock(app) && np_shown_orientation(app) == want &&
                           now.right == first->right && now.bottom == first->bottom, message);
      }
    }
#undef SIZE_OF
    snprintf(message, sizeof message, "keep proportions %d: %d Rotate Orientation dialogs", proportions, rotate_dialogs - dialogs);
    orientation_expect(rotate_dialogs == dialogs, message);
    printf("keep proportions %d: %c client %ldx%ld, %c client %ldx%ld after 6 cycles\n", proportions,
           standard, size[0].right, size[0].bottom, other, size[1].right, size[1].bottom);
  }
  printf("%s Lock Orientation and Rotate Orientation: %d failures\n", orientation_failures ? "FAIL" : "PASS",
         orientation_failures);
  fflush(stdout);
  return orientation_failures ? 1 : 0;
}

/* Switching calculators remembers the orientation, as it does the size and Compact
   Mode. Rotate Orientation (unlocked) on this calculator, open another, and open this one again:
   it comes back in the orientation it was turned to, at that face's own proportions; the other
   calculator, never turned, opens in its standard one. */
static int orientation_memory_case(HWND w) {
  require(np_is_adaptive(app) && np_has_two_orientations(app), "an adaptive face with two orientations");
  const char *first = "build/all-calculators/25-adaptive/25.kml", *second = "build/all-calculators/15c-adaptive/15c.kml";
  char model[16];
  snprintf(model, sizeof model, "%s", app->kml->model);
  char standard = np_standard_orientation(app), other = standard == 'L' ? 'P' : 'L';
  require(np_shown_orientation(app) == standard && !review_shown_orientation(model), "opens in the standard orientation, nothing remembered");
  SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
  require(np_shown_orientation(app) == other && !np_orientation_lock(app), "Rotate Orientation turns it, unlocked");
  require(review_shown_orientation(model) == other, "the turned orientation is remembered for the model");
  RECT turned; GetClientRect(w, &turned);
  require(load(w, second), "the other calculator opens");
  require(strcmp(app->kml->model, model) != 0, "another calculator is open");
  char second_standard = np_standard_orientation(app);
  require(np_shown_orientation(app) == second_standard && !review_shown_orientation(app->kml->model),
          "a calculator never turned opens in its standard orientation");
  require(load(w, first), "this calculator opens again");
  RECT again; GetClientRect(w, &again);
  char message[160];
  snprintf(message, sizeof message, "back on %s: shown %c (turned to %c), client %ldx%ld (turned %ldx%ld)", model,
           np_shown_orientation(app), other, again.right, again.bottom, turned.right, turned.bottom);
  require(!strcmp(app->kml->model, model) && np_shown_orientation(app) == other && !np_orientation_lock(app), message);
  require((again.right >= again.bottom) == (other == 'L'), "the window has the remembered orientation's shape");
  SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
  require(np_shown_orientation(app) == standard && review_shown_orientation(model) == standard, "turned back, remembered again");
  require(load(w, second), "the other calculator opens");
  require(load(w, first), "this calculator opens again");
  require(np_shown_orientation(app) == standard, "back in the standard orientation after another round trip");
  printf("PASS %s: the orientation is remembered when switching calculators\n", model);
  fflush(stdout);
  return 0;
}

/* Rotate Orientation in a maximized window keeps it maximized: the window does not un-maximize, the other
   face is fitted in it, rotating again turns it back, and once the window is restored the shape of the
   window decides again (the turn was not a lock). */
static void review_maximized_shot(const char *name, HWND w) {
  int width, height;
  uint32_t *pixels = client_pixels(w, &width, &height);
  require(pixels != NULL, "capture the maximized window");
  save_review_bitmap(name, pixels, width, height);
  free(pixels);
}
static int rotate_maximized_case(HWND w) {
  require(np_is_adaptive(app) && np_has_two_orientations(app), "an adaptive face with two orientations");
  char model[16];
  snprintf(model, sizeof model, "%s", app->kml->model);
  ShowWindow(w, SW_MAXIMIZE);
  require(IsZoomed(w), "maximize");
  char start = np_shown_orientation(app), other = start == 'L' ? 'P' : 'L';
  char message[200];
  RECT client;
  for (int turn = 0; turn < 4; turn++) {
    char want = turn % 2 == 0 ? other : start;
    if (turn == 0) review_maximized_shot("rotate-maximized-before", w);
    SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
    GetClientRect(w, &client);
    if (turn == 0) review_maximized_shot("rotate-maximized-after", w);   /* also when the check below fails */
    int room = client.bottom - np_cl_strip_height();
    snprintf(message, sizeof message, "%s turn %d: maximized %d, shown %c (want %c), face %dx%d in %ldx%d", model, turn,
             IsZoomed(w) != 0, np_shown_orientation(app), want, app->width, app->height, client.right, room);
    require(IsZoomed(w) && np_shown_orientation(app) == want, message);
    require(app->width <= client.right + 1 && app->height <= room + 1 &&
            (abs(app->width - client.right) <= 1 || abs(app->height - room) <= 1), "the face is fitted in the window");
  }
  SendMessage(w, WM_COMMAND, ROTATE_ORIENTATION, 0);
  require(IsZoomed(w) && np_shown_orientation(app) == other, "turned again");
  ShowWindow(w, SW_RESTORE);
  GetClientRect(w, &client);
  snprintf(message, sizeof message, "%s restored: shown %c, client %ldx%ld, lock %c", model, np_shown_orientation(app),
           client.right, client.bottom, np_orientation_lock(app) ? np_orientation_lock(app) : '-');
  require(!IsZoomed(w) && !np_orientation_lock(app) &&
          np_shown_orientation(app) == ((client.right >= client.bottom - np_cl_strip_height()) ? 'L' : 'P'), message);
  printf("PASS %s: Rotate Orientation keeps a maximized window maximized\n", model);
  fflush(stdout);
  return 0;
}

/* Matrices entered with the calculator's keys, shown in
   the grid, edited there and read back on the calculator. */
static void matrix_keys(const char *what) {
  /* Digits, '.', 'e' for ENTER; other keys are given as codes. */
  static const int digit[] = {47,37,38,39,27,28,29,17,18,19};
  for (; *what; what++) {
    int key = *what == '.' ? 48 : *what == 'e' ? 36 : digit[*what - '0'];
    register_keys(&key, 1);
  }
}
static void matrix_key3(int a, int b, int c) {
  const int keys[] = {a, b, c};
  register_keys(keys, c ? 3 : 2);
}
static const char *matrix_lcd(void) {
  sim_advance(app->sim, 2000000);
  return np_display_text(app);
}
static const wchar_t *matrix_value(const char *label) {
  for (int i = 0; i < matrices.cells; i++)
    if (!strcmp(matrices.cell[i].label, label))
      return matrices.cell[i].value;
  return L"";
}
static int matrix_at_label(const char *label) {
  for (int i = 0; i < matrices.cells; i++)
    if (!strcmp(matrices.cell[i].label, label))
      return i;
  require(false, "matrix element shown");
  return -1;
}
static void matrix_shot(const char *name) {
  RedrawWindow(user_stack_window,NULL,NULL,RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_INVALIDATE);
  save_screen(name,user_stack_window,0);
}
static int matrices_case(HWND w) {
  stack_forget_edit_mode();
  const int on[] = {41,35};
  register_keys(on, 2);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  require(!GetDlgItem(user_stack_window,MATRIX_GRID), "no matrix section without a matrix");
  matrix_keys("2e3");
  matrix_key3(42, 23, 11);              /* f DIM A */
  matrix_key3(42, 16, 37);              /* f MATRIX 1 */
  matrix_key3(42, 45, 0);               /* f USER */
  for (const char *v = "123456"; *v; v++) {
    const char one[] = {*v, 0};
    matrix_keys(one);
    matrix_key3(44, 11, 0);             /* STO A */
  }
  matrix_keys("3e3");
  matrix_key3(42, 23, 12);              /* f DIM B */
  matrix_key3(42, 16, 37);
  for (const char *v = "123456789"; *v; v++) {
    const char one[] = {*v, 0};
    matrix_keys(one);
    matrix_key3(44, 12, 0);
  }
  matrix_key3(42, 45, 0);
  refresh_user_stack();
  HWND grid = GetDlgItem(user_stack_window,MATRIX_GRID), edit = GetDlgItem(user_stack_window,MATRIX_EDIT);
  require(grid && IsWindowVisible(grid), "matrix section shown");
  require(matrices.matrices == 2 && matrices.cells == 15, "A 2x3 and B 3x3");
  require(!wcscmp(matrices.matrix[0].title, L"Matrix A, 2\u00d73, RESULT") &&
          !wcscmp(matrices.matrix[1].title, L"Matrix B, 3\u00d73"), "matrix titles");
  require(!wcscmp(matrix_value("a2,3"), L"6.0000") && !wcscmp(matrix_value("b3,2"), L"8.0000"),
          "elements match what was keyed in");
  require(!IsWindowVisible(edit), "no element box without Edit Mode");
  matrix_shot("15c-matrices-view");
  stack_edit_mode(true);
  require(IsWindowVisible(edit), "Edit Mode shows the element box");
  matrix_select(grid, matrix_at_label("a2,3"), true);
  wchar_t text[64];
  GetWindowTextW(edit,text,64);
  require(!wcscmp(text,L"6.0000") && GetFocus() == edit, "the selected value is in the box");
  HWND undo = GetDlgItem(user_stack_window,MATRIX_UNDO);
  SetWindowTextA(edit,"-1.234567891E-12");
  require(IsWindowEnabled(undo), "Undo is enabled after an edit");
  stack_click(MATRIX_UNDO);
  GetWindowTextW(edit,text,64);
  require(!wcscmp(text,L"6.0000") && !IsWindowEnabled(undo), "Undo restores the value");
  SetWindowTextA(edit,"-1.234567891E-12");
  stack_click(MATRIX_SET);
  matrix_keys("2");
  matrix_key3(44, 47, 0);               /* STO 0: row */
  matrix_keys("3");
  matrix_key3(44, 37, 0);               /* STO 1: column */
  matrix_key3(45, 11, 0);               /* RCL A */
  printf("RCL A shows %s\n", matrix_lcd());
  require(strstr(np_display_text(app),"-1.2346") != NULL, "RCL A reads the edit back");
  matrix_key3(42, 26, 12);              /* f RESULT B */
  matrix_key3(45, 16, 12);              /* RCL MATRIX B */
  matrix_key3(42, 16, 19);              /* MATRIX 9: LU form in B */
  matrix_lcd();
  refresh_user_stack();
  require(!wcscmp(matrices.matrix[1].title, L"Matrix B, 3\u00d73, LU decomposed (B--), RESULT"), "LU title");
  matrix_select(grid, matrix_at_label("b1,1"), false);
  matrix_shot("15c-matrices-lu");
  matrix_key3(42, 16, 47);              /* MATRIX 0 */
  refresh_user_stack();
  require(!GetDlgItem(user_stack_window,MATRIX_GRID) && !matrices.cells, "MATRIX 0 removes the section");
  matrix_keys("1");
  matrix_key3(42, 23, 24);              /* DIM (i): room for 64 */
  matrix_keys("8e8");
  matrix_key3(42, 23, 15);              /* f DIM E */
  matrix_lcd();
  refresh_user_stack();
  grid = GetDlgItem(user_stack_window,MATRIX_GRID);
  require(grid && matrices.cells == 64, "8x8 shown");
  matrix_select(grid, matrix_at_label("e8,8"), false);
  require(matrices.x > 0 || matrices.y > 0, "the grid scrolled to the last element");
  matrix_shot("15c-matrices-8x8");
  matrix_keys("1e6");
  matrix_key3(42, 23, 15);              /* 1x6: the section only changes size */
  matrix_lcd();
  refresh_user_stack();
  require(matrices.cells == 6 && matrices.matrix[0].columns == 6, "DIM change shown");
  puts("Stack and Registers: HP-15C matrices shown, edited and read back");
  return 0;
}

/* The HP-55's TIMER lights two decimal points (after the hours and after the minutes): the
   display, Copy Display as text and as an image, and Stack and Registers must all carry them. */
static int timer_55_case(HWND w) {
  sim_advance(app->sim, 20000);
  sim_set_switch(app->sim, 1, 0);             /* TIMER */
  sim_advance(app->sim, 40000);
  const int start[] = {84};                   /* R/S */
  register_keys(start, 1);
  sim_advance(app->sim, 20000);
  const char *shown = np_display_text(app);
  int h, m, sec, c, used = 0;
  require(sscanf(shown, " %d.%d.%d %d%n", &h, &m, &sec, &c, &used) == 4 && !shown[used] &&
          m < 60 && sec < 60 && c < 100 && strchr(shown, '.') != strrchr(shown, '.'),
          "TIMER shows H.MM.SS  CC with both periods");
  require(sec > 0 || m > 0 || c > 0, "and counts");
  SendMessage(w, WM_COMMAND, COPY_DISPLAY_TEXT, 0);
  require(OpenClipboard(w), "open the clipboard");
  HANDLE data = GetClipboardData(CF_UNICODETEXT);
  const wchar_t *wide = data ? GlobalLock(data) : NULL;
  char copied[64] = "";
  require(wide && WideCharToMultiByte(CP_UTF8, 0, wide, -1, copied, sizeof copied, NULL, NULL) > 0, "copied text");
  GlobalUnlock(data); CloseClipboard();
  const char *a = shown, *b = copied;
  while (*a == ' ') a++;
  while (*b == ' ') b++;
  size_t nb = strlen(b);
  while (nb && (b[nb - 1] == '\r' || b[nb - 1] == '\n' || b[nb - 1] == ' ')) nb--;
  if (nb != strlen(a) || strncmp(a, b, nb) != 0) {
    /* the display moved on between the copy and the read: both must still be a timer reading */
    int h2, m2, s2, c2, u2 = 0;
    require(sscanf(copied, " %d.%d.%d %d%n", &h2, &m2, &s2, &c2, &u2) == 4, "Copy Display as Text keeps both periods");
  }
  require(strchr(copied, '.') != strrchr(copied, '.'), "the copied text has two periods");
  SendMessage(w, WM_COMMAND, COPY_DISPLAY_IMAGE, 0);
  require(OpenClipboard(w) && (IsClipboardFormatAvailable(CF_BITMAP) || IsClipboardFormatAvailable(CF_DIB)), "Copy Display as Image");
  CloseClipboard();
  const int stop[] = {84};
  register_keys(stop, 1);                      /* stopped: the reading holds */
  sim_advance(app->sim, 20000);
  InvalidateRect(w, NULL, TRUE);
  RedrawWindow(w, NULL, NULL, RDW_ALLCHILDREN | RDW_UPDATENOW | RDW_INVALIDATE);
  save_screen("55-timer", w, 0);
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  require(IsWindowVisible(user_stack_window), "Stack and Registers opened");
  refresh_user_stack();
  stack_click(STACK_COPY);
  require(OpenClipboard(user_stack_window), "open the clipboard");
  data = GetClipboardData(CF_UNICODETEXT);
  const wchar_t *report = data ? GlobalLock(data) : NULL;
  const wchar_t *x = report ? wcsstr(report, L"\r\n  X ") : NULL;
  int xh = 0, xm = 0, xs = 0, xc = 0;
  bool xok = x && swscanf(x + 6, L" %d.%d.%d %d", &xh, &xm, &xs, &xc) == 4;
  if (!xok && report) fwprintf(stderr, L"report:\n%ls\n", report);
  if (report) GlobalUnlock(data);
  CloseClipboard();
  require(xok, "the X row of Stack and Registers reads H.MM.SS  CC");
  save_screen("55-timer-stack", user_stack_window, 0);
  puts("HP-55 TIMER: both periods on the display, in Copy Display as text and image, and in Stack and Registers");
  return 0;
}

/* The hourglass. Windows shows the starting cursor until the program first asks for a
   message, so nothing may take long between showing the window and the message loop. The catalog of
   Choose Calculator (every faceplate and pac, the bulk of the work) is read after, on a thread, and
   arrives as a message. A bare start opens no calculator, so the window shows at once. */
/* Opens a menu as the user does and says what was read for it. */
static file_reads menu_opened(HWND w, HMENU menu, const char *name) {
  file_reads mine = reads_window;
  const ULONGLONG at = GetTickCount64();
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)menu, 0);
  mine = reads_since(&reads_window, &mine);
  char what[64]; snprintf(what, sizeof what, "%s (%llu ms)", name, (unsigned long long)(GetTickCount64() - at));
  reads_print(what, "window", &mine);
  return mine;
}
/* Every menu and every submenu that is not gray: the number of times the window's thread turned to the file system. */
static LONG menus_opened(HWND w) {
  LONG n = 0;
  HMENU top = np_main_menu(w);
  for (int i = 0; i < GetMenuItemCount(top); i++) {
    char name[64] = "";
    GetMenuStringA(top, i, name, sizeof name, MF_BYPOSITION);
    HMENU menu = GetSubMenu(top, i);
    file_reads r = menu_opened(w, menu, name);
    n += reads_total(&r);
    for (int j = 0; j < GetMenuItemCount(menu); j++) {
      if (!GetSubMenu(menu, j) || (GetMenuState(menu, j, MF_BYPOSITION) & MF_GRAYED)) continue;
      char sub[64] = "  ";
      GetMenuStringA(menu, j, sub + 2, 50, MF_BYPOSITION);
      r = menu_opened(w, GetSubMenu(menu, j), sub);
      n += reads_total(&r);
    }
  }
  return n;
}
static void menu_pump(HWND w) {
  MSG m;
  Sleep(5);
  while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
  SendMessage(w, WM_TIMER, 1, 0);
}
/* Until the firmware of the open calculator is known and nothing is being looked for. */
static void firmware_settle(HWND w) {
  bool current = false;
  for (int i = 0; i < 2000; i++) {
    menu_pump(w);
    np_firmware_listed(app, &current);
    if (current && !firmware_thread && !firmware_wanted) return;
  }
  require(0, "the firmware search ends");
}
static void menu_line(HMENU menu, int i, char *text, size_t size) {
  *text = 0;
  GetMenuStringA(menu, (UINT)i, text, (int)size, MF_BYPOSITION);
}
static int firmware_line(const char *text) {
  char line[128];
  for (int i = 0; i < GetMenuItemCount(firmware_menu); i++) {
    menu_line(firmware_menu, i, line, sizeof line);
    if (!strcmp(line, text)) return i;
  }
  return -1;
}
static int firmware_item_enabled(void) {
  HMENU file = capability_menus[0];
  for (int i = 0; i < GetMenuItemCount(file); i++)
    if (GetSubMenu(file, i) == firmware_menu) return !(GetMenuState(file, i, MF_BYPOSITION) & (MF_GRAYED | MF_DISABLED));
  require(0, "File has Firmware");
  return 0;
}
/* A start on a slow disk: the thread that reads the catalog is held at a file while the menus are opened. */
/* File > Choose Calculator for real, in the menu's own loop, right after a start whose catalog needs a while more:
   by keyboard or mouse, up to a click on the third calculator. */
static struct { bool mouse, slow; int step, ticks; ULONGLONG at; HWND file; LONG first, kept, again; unsigned file_ms, list_ms; int entries; } list_try;
static LONG menu_window(HMENU menu, HWND *window, RECT *r) {
  shown_menu m = {menu, NULL};
  EnumThreadWindows(GetCurrentThreadId(), shown_menu_window, (LPARAM)&m);
  if (window) *window = m.window;
  return m.window && GetWindowRect(m.window, r) ? r->bottom - r->top : 0;
}
static DWORD WINAPI catalog_later(LPVOID ms) { Sleep((DWORD)(ULONG_PTR)ms); SetEvent(reads_gate); return 0; }
/* The line of an open menu: 16 pixels each here. */
static void list_point(const RECT *r, int x, int y, bool click) {
  PostMessageA(live_main, WM_MOUSEMOVE, 0, MAKELPARAM(r->left + x, r->top + y));
  if (!click) return;
  PostMessageA(live_main, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(r->left + x, r->top + y));
  PostMessageA(live_main, WM_LBUTTONUP, 0, MAKELPARAM(r->left + x, r->top + y));
}
static void list_pick(const RECT *list, int line) {
  if (list_try.mouse) { list_point(list, 60, 11 + 16 * line, true); return; }
  for (int i = 0; i < line; i++) PostMessageA(live_main, WM_KEYDOWN, VK_DOWN, 1);
  PostMessageA(live_main, WM_KEYDOWN, VK_RETURN, 1);
}
static VOID CALLBACK list_timer(HWND h, UINT message, UINT_PTR id, DWORD time) {
  (void)h; (void)message; (void)time;
  RECT file, list;
  if (++list_try.ticks > 2000) { KillTimer(NULL, id); EndMenu(); return; }
  switch (list_try.step) {
  case 0:
    if (!menu_window(GetSubMenu(np_main_menu(live_main), 0), &list_try.file, &file)) return;
    list_try.file_ms = (unsigned)(GetTickCount64() - list_try.at);
    list_try.at = GetTickCount64();
    CloseHandle(CreateThread(NULL, 0, catalog_later, (LPVOID)(ULONG_PTR)(list_try.slow ? 5000 : 1000), 0, NULL));
    if (list_try.mouse) list_point(&file, 50, 36, false);
    else PostMessageA(live_main, WM_CHAR, 'c', 1);
    list_try.step = 1;
    return;
  case 1:
    if (!(list_try.first = menu_window(known_menu, NULL, &list))) return;
    list_try.list_ms = (unsigned)(GetTickCount64() - list_try.at);
    if (!list_try.slow) { KillTimer(NULL, id); list_try.step = 9; list_pick(&list, 2); return; }
    list_try.step = 2;
    return;
  case 2:   /* the list is there: the open line stays, and a click on it chooses nothing */
    if (known_thread) { list_try.ticks = 0; return; }
    if (list_try.ticks < 10) return;   /* its message has been handled, too */
    list_try.kept = menu_window(known_menu, NULL, &list);
    list_try.entries = GetMenuItemCount(known_menu);
    if (list_try.mouse) list_point(&list, 60, 11, true);
    else PostMessageA(live_main, WM_KEYDOWN, VK_RETURN, 1);
    list_try.step = 3; list_try.ticks = 0;
    return;
  case 3:   /* closed and opened again; Enter on the gray line has closed all of the menu */
    if (list_try.ticks < 10) return;
    if (!menu_window(GetSubMenu(np_main_menu(live_main), 0), NULL, &file)) { KillTimer(NULL, id); list_try.step = 6; return; }
    if (list_try.mouse) list_point(&file, 50, 11, false);
    else PostMessageA(live_main, WM_KEYDOWN, VK_LEFT, 1);
    list_try.step = 4; list_try.ticks = 0;
    return;
  case 4:
    if (list_try.ticks < 10 || menu_window(known_menu, NULL, &list)) return;
    menu_window(GetSubMenu(np_main_menu(live_main), 0), NULL, &file);
    if (list_try.mouse) list_point(&file, 50, 36, false);
    else PostMessageA(live_main, WM_KEYDOWN, VK_RIGHT, 1);
    list_try.step = 5; list_try.ticks = 0;
    return;
  case 5:
    if (list_try.ticks < 10 || !(list_try.again = menu_window(known_menu, NULL, &list))) return;
    KillTimer(NULL, id); list_try.step = 9; list_pick(&list, 2);
    return;
  case 7:
    if (!menu_window(GetSubMenu(np_main_menu(live_main), 0), NULL, &file)) return;
    PostMessageA(live_main, WM_CHAR, 'c', 1);
    list_try.step = 5; list_try.ticks = 0;
  }
}
static int menu_list_case(HWND w) {
  int failures = 0;
#define LIST_CHECK(ok, what) do { const bool good = (ok); printf("%s %s\n", good ? "ok  " : "FAIL", what); failures += !good; } while (0)
  live_main = w;
  list_try.mouse = strstr(scenario, "mouse") != NULL;
  list_try.slow = strstr(scenario, "slow") != NULL;
  for (int i = 0; i < 6000 && !reads_held; i++) Sleep(5);
  require(reads_held > 0 && !app && known_thread, "the catalog is being read, no calculator is open");
  list_try.at = GetTickCount64();
  SetTimer(NULL, 0, 20, list_timer);
  SendMessage(w, WM_SYSCOMMAND, SC_KEYMENU, 'f');
  for (int i = 0; i < 100; i++) menu_pump(w);
  if (list_try.step == 6 && !app) {
    list_try.step = 7; list_try.ticks = 0;
    SetTimer(NULL, 0, 20, list_timer);
    SendMessage(w, WM_SYSCOMMAND, SC_KEYMENU, 'f');
    for (int i = 0; i < 100; i++) menu_pump(w);
  }
  printf("File after %u ms, Choose Calculator after %u ms: %ld pixels high, then %ld, opened again %ld; %s\n", list_try.file_ms, list_try.list_ms,
         list_try.first, list_try.kept, list_try.again, app ? app->kml->model : "no calculator");
  LIST_CHECK(list_try.step == 9, "every step came");
  LIST_CHECK(list_try.file_ms < 500, "File opens while the list is being read");
  if (list_try.slow) {
    LIST_CHECK(list_try.list_ms >= 1900 && list_try.list_ms < 3500 && list_try.first > 0 && list_try.first < 40, "after two seconds one line is shown");
    LIST_CHECK(list_try.kept == list_try.first && list_try.entries == 1, "the open line stays as it is when the list arrives");
    LIST_CHECK(list_try.again > 300, "opened again it is the whole list");
  } else LIST_CHECK(list_try.list_ms >= 900 && list_try.first > 300, "the whole list at the first opening");
  LIST_CHECK(app && !strcmp(app->kml->model, "10c"), "the third entry opens the HP-10C");
  return failures;
#undef LIST_CHECK
}
static int menu_start_case(HWND w) {
  char line[128];
  reads_print("start to the message loop", "window", &reads_window);
  for (int i = 0; i < 1000 && !reads_held; i++) Sleep(5);
  require(reads_held > 0 && !app && !known_calculators.count, "the catalog is being read, no calculator is open");
  LONG n = menus_opened(w);
  int failures = 0;
#define MENU_CHECK(ok, what) do { const bool good = (ok); printf("%s %s\n", good ? "ok  " : "FAIL", what); failures += !good; } while (0)
  MENU_CHECK(!reads_gate_late && known_thread, "the menus open while the catalog is still being read");
  MENU_CHECK(n == 0, "without a calculator no menu turns to the file system");
  menu_line(known_menu, 0, line, sizeof line);
  MENU_CHECK(GetMenuItemCount(known_menu) == 1 && !strcmp(line, "Looking for calculators..."), "Choose Calculator says what it waits for");
  SetEvent(reads_gate);
  for (int i = 0; i < 24000 && known_thread; i++) menu_pump(w);
  reads_print("start and catalog", "window", &reads_window);
  reads_print("start and catalog", "others", &reads_others);
  printf("%u faces in the catalog\n", known_calculators.count);
  MENU_CHECK(GetMenuItemCount(known_menu) > 20, "then it lists the calculators, without being opened again");
  MENU_CHECK(menus_opened(w) == 0, "and no menu turns to the file system");
  return failures;
}
static int firmware_replaced(HWND w, const char *skin) {
  np_set_saved(app);
  return load(w, skin);
}
static int menu_firmware_case(HWND w) {
  int failures = 0;
  const char *folder = "build/all-calculators/15c-adaptive";
  char own[MAX_PATH], line[128];
  snprintf(own, sizeof own, "%s/15c-review.ncd", folder);
  DeleteFileA(own);
  known_refresh();
  require(!strcmp(app->kml->model, "15c") && np_firmware_listed(app, NULL) < 0, "a 15C whose firmware nobody has looked for");
  /* The first click, before the timer has run once. */
  ResetEvent(reads_gate);
  const DWORD before = (DWORD)reads_held;
  LONG n = menus_opened(w);
  MENU_CHECK(n == 0, "a very early click: no menu turns to the file system");
  MENU_CHECK(firmware_item_enabled(), "Firmware is there at once for a model with choices");
  menu_line(firmware_menu, 0, line, sizeof line);
  MENU_CHECK(GetMenuItemCount(firmware_menu) == 1 && !strcmp(line, "Looking for firmware..."), "and says what it waits for");
  SendMessage(w, WM_COMMAND, GetMenuItemID(firmware_menu, 0), 0);
  MENU_CHECK(!strcmp(np_firmware_current(app), "15c"), "a click on that line does nothing");
  for (int i = 0; i < 1000 && (DWORD)reads_held == before; i++) menu_pump(w);
  MENU_CHECK((DWORD)reads_held > before && !reads_gate_late, "the search runs beside the window");
  n = menus_opened(w);
  MENU_CHECK(n == 0 && !reads_gate_late, "the menus open during the search");
  SetEvent(reads_gate);
  file_reads others = reads_others;
  firmware_settle(w);
  others = reads_since(&reads_others, &others);
  reads_print("firmware search", "others", &others);
  MENU_CHECK(GetMenuItemCount(firmware_menu) == 3 && firmware_line("15C CE (99 registers)") == 1 &&
             (GetMenuState(firmware_menu, 0, MF_BYPOSITION) & MF_CHECKED), "the open submenu is completed");
  n = menus_opened(w);
  MENU_CHECK(n == 0, "after the search no menu turns to the file system");
  firmware_settle(w);

  /* A new file: seen without a restart, once the window is active again or File opens. */
  require(CopyFileA(app->ncd, own, TRUE), "a file beside the calculator");
  SendMessage(w, WM_ACTIVATEAPP, TRUE, 0);
  firmware_settle(w);
  MENU_CHECK(firmware_line("15c-review") == 3, "a new file is there when the window is active again");
  require(DeleteFileA(own), "remove it");
  menu_opened(w, capability_menus[0], "File");
  MENU_CHECK(firmware_line("15c-review") == 3, "File shows the present list");
  firmware_settle(w);
  MENU_CHECK(GetMenuItemCount(firmware_menu) == 3, "and is corrected when the search ends");

  /* A click made before the search ends means the names that were shown, though the list is another by then. */
  require(CopyFileA(app->ncd, own, TRUE), "a file beside the calculator");
  SendMessage(w, WM_ACTIVATEAPP, TRUE, 0);
  firmware_settle(w);
  char early[MAX_PATH];
  snprintf(early, sizeof early, "%s/15c-ahead.ncd", folder);
  require(CopyFileA(app->ncd, early, TRUE), "one that sorts before it");
  firmware_wanted = true;
  firmware_look(w);
  if (firmware_thread) WaitForSingleObject(firmware_thread, INFINITE);
  PostMessage(w, WM_COMMAND, GetMenuItemID(firmware_menu, 3), 0);
  firmware_settle(w);
  MENU_CHECK(!strcmp(np_firmware_current(app), "15c-review"), "a quick click switches to the name it was on");
  firmware_settle(w);
  MENU_CHECK(firmware_line("15c-ahead") == 3 && firmware_line("15c-review") == 4, "and the list follows");
  menu_opened(w, firmware_menu, "Firmware");
  MENU_CHECK(GetMenuState(firmware_menu, 4, MF_BYPOSITION) & MF_CHECKED, "with the mark at the new firmware");
  SendMessage(w, WM_COMMAND, GetMenuItemID(firmware_menu, 0), 0);
  MENU_CHECK(!strcmp(np_firmware_current(app), "15c"), "and back to the original");
  require(DeleteFileA(own) && DeleteFileA(early), "remove both");

  /* Another calculator while the search runs: its result is not taken. */
  firmware_settle(w);
  ResetEvent(reads_gate);
  LONG held = reads_held;
  firmware_wanted = true;
  for (int i = 0; i < 1000 && reads_held == held; i++) menu_pump(w);
  require(firmware_replaced(w, "build/all-calculators/35-adaptive/35.kml"), "another calculator during the search");
  menu_opened(w, capability_menus[0], "File");
  SetEvent(reads_gate);
  firmware_settle(w);
  menu_opened(w, firmware_menu, "Firmware");
  MENU_CHECK(firmware_line("35 (later microcode)") == 0 && firmware_line("15C CE (99 registers)") < 0, "another calculator has its own list");
  require(firmware_replaced(w, "build/all-calculators/10c-adaptive/10c.kml"), "a calculator without choices");
  firmware_settle(w);
  menu_opened(w, capability_menus[0], "File");
  MENU_CHECK(!firmware_item_enabled(), "Firmware is gray without choices");

  /* The window closes while a search runs (the harness destroys it now). */
  ResetEvent(reads_gate);
  held = reads_held;
  firmware_wanted = true;
  for (int i = 0; i < 1000 && reads_held == held; i++) menu_pump(w);
  MENU_CHECK(reads_held > held && !reads_gate_late, "the window closes during a search");
  return failures;
#undef MENU_CHECK
}
/* A line of a menu, chosen for real in the menu's own loop: opened from the menu bar, or on the calculator by the
   right button, then keyboard or mouse. path: the open menus from the first one down, the last has the line. */
static struct { HMENU path[4]; int place[4], depth, line, ticks; bool mouse, done; UINT id; } choice;
static HMENU choice_root;
static BOOL CALLBACK choice_window(HWND window, LPARAM lp) {
  if (IsWindowVisible(window) && GetClassLong(window, GCW_ATOM) == 0x8000) *(HMENU *)lp = (HMENU)SendMessageA(window, 0x01E1, 0, 0);
  return TRUE;
}
static VOID CALLBACK choice_timer(HWND h, UINT message, UINT_PTR id, DWORD time) {
  (void)h; (void)message; (void)time;
  if (++choice.ticks > 400) { KillTimer(NULL, id); EndMenu(); return; }
  for (int i = 1; i < choice.depth; i++)   /* HP Documentation has new submenus each time it opens */
    choice.path[i] = GetSubMenu(choice.path[i - 1], choice.place[i]);
  int at = choice.depth - 1;
  while (at >= 0 && !menu_is_open(choice.path[at])) at--;
  HMENU menu = at >= 0 ? choice.path[at] : NULL;
  if (!menu) {   /* the menu of the right button, which has the main menus */
    choice_root = NULL;
    EnumThreadWindows(GetCurrentThreadId(), choice_window, (LPARAM)&choice_root);
    if (!(menu = choice_root)) return;
  }
  const bool last = at == choice.depth - 1;
  int line = last ? choice.line : 0;
  while (!last && line < GetMenuItemCount(menu) && GetSubMenu(menu, line) != choice.path[at + 1]) line++;
  if (choice.mouse) {
    RECT r;
    if (!GetMenuItemRect(NULL, menu, (UINT)line, &r)) return;
    const LPARAM point = MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    PostMessageA(live_main, WM_MOUSEMOVE, 0, point);
    if (!last) return;
    PostMessageA(live_main, WM_LBUTTONDOWN, MK_LBUTTON, point);
    PostMessageA(live_main, WM_LBUTTONUP, 0, point);
  } else {
    if (!(GetMenuState(menu, (UINT)line, MF_BYPOSITION) & MF_HILITE)) { PostMessageA(live_main, WM_KEYDOWN, VK_DOWN, 1); return; }
    PostMessageA(live_main, WM_KEYDOWN, last ? VK_RETURN : VK_RIGHT, 1);
    if (!last) return;
  }
  choice.id = GetMenuItemID(menu, line);
  choice.done = true;
  KillTimer(NULL, id);
}
/* letter: the menu's in the menu bar; 0: the menu of the right button. False when the line was not reached. */
static bool choose_line(HWND w, char letter, const HMENU *path, int depth, int line, bool mouse) {
  memset(&choice, 0, sizeof choice);
  memcpy(choice.path, path, (size_t)depth * sizeof *path);
  choice.depth = depth; choice.line = line; choice.mouse = mouse;
  for (int i = 1; i < depth; i++) {
    const int n = GetMenuItemCount(path[i - 1]);
    while (choice.place[i] < n && GetSubMenu(path[i - 1], choice.place[i]) != path[i]) choice.place[i]++;
    require(choice.place[i] < n, "the submenu is in its menu");
  }
  live_main = w;
  UINT_PTR timer = SetTimer(NULL, 0, 10, choice_timer);
  if (letter) SendMessage(w, WM_SYSCOMMAND, SC_KEYMENU, letter);
  else settings_context_menu(w, MAKELPARAM(-1, -1));
  KillTimer(NULL, timer);
  for (int i = 0; i < 10; i++) menu_pump(w);
  return choice.done;
}
/* Windows takes MNS_NOTIFYBYPOS from the menu at the top only ("a menu header style", MENUINFO in its documentation)
   and sends WM_COMMAND from the submenus; Wine takes it from a submenu too. Without it Wine does what Windows does. */
static void styles_as_windows(HMENU menu, bool top) {
  MENUINFO info = {.cbSize = sizeof info, .fMask = MIM_STYLE};
  if (!top && GetMenuInfo(menu, &info) && (info.dwStyle & MNS_NOTIFYBYPOS)) {
    puts("a submenu has MNS_NOTIFYBYPOS, which Windows ignores");
    info.dwStyle &= ~MNS_NOTIFYBYPOS;
    SetMenuInfo(menu, &info);
  }
  for (int i = 0; i < GetMenuItemCount(menu); i++) if (GetSubMenu(menu, i)) styles_as_windows(GetSubMenu(menu, i), false);
}
/* What runs: the ROM, or Panamatik's board, which has the same ROM beside its own program. */
static unsigned running_rom(void) {
  unsigned sum = 2166136261u ^ (unsigned)np_lp_present(app->sim);
  rom_word_t word;
  for (int bank = 0; bank < sim_get_max_rom_bank(app->sim); bank++)
    for (int at = 0; at < sim_get_max_rom_addr(app->sim); at++)
      if (sim_read_rom(app->sim, (bank_t)bank, (addr_t)at, &word)) sum = (sum ^ word ^ (unsigned)bank << 16) * 16777619u;
  return sum;
}
static int firmware_marked(void) {
  int marked = -1;
  for (int i = 0; i < GetMenuItemCount(firmware_menu); i++)
    if (GetMenuItemID(firmware_menu, i) != LP_NO_SLEEP && GetMenuItemID(firmware_menu, i) != LP_GUISE &&
        (GetMenuState(firmware_menu, (UINT)i, MF_BYPOSITION) & MF_CHECKED)) marked = marked < 0 ? i : 1000;
  return marked;
}
/* File > Firmware on every calculator that has a choice: each line by its number and by a real choice. */
static int firmware_click_case(HWND w) {
  int failures = 0, calculators = 0, lines = 0;
#define CLICK_CHECK(ok, ...) do { if (!(ok)) { printf("FAIL %s, %s: ", model, name); printf(__VA_ARGS__); putchar('\n'); fflush(stdout); failures++; } } while (0)
  const bool mouse = strstr(scenario, "mouse") != NULL, right = strstr(scenario, "right") != NULL;
  require(known_calculators.count > 20, "a list of calculators");
  styles_as_windows(np_main_menu(w), true);
  char seen[4096] = "|";
  for (unsigned k = 0; k < known_calculators.count; k++) {
    char path[1024], model[64], key[80], name[64] = "";
    snprintf(path, sizeof path, "%s", known_calculators.item[k].path);
    require(firmware_replaced(w, path), path);
    snprintf(model, sizeof model, "%s", app->kml->model);
    snprintf(key, sizeof key, "|%s|", model);
    if (strstr(seen, key)) continue;
    strcat(seen, key + 1);
    menu_opened(w, capability_menus[0], "File");
    firmware_settle(w);
    menu_opened(w, firmware_menu, "Firmware");
    const int n = np_firmware_listed(app, NULL);
    if (n < 2) continue;
    calculators++;
    const int stock = firmware_marked();
    require(stock >= 0 && stock < n, "one line is marked");
    for (int i = 0; i < n; i++)
      for (int j = 0; j < i; j++)
        CLICK_CHECK(GetMenuItemID(firmware_menu, i) && GetMenuItemID(firmware_menu, i) != GetMenuItemID(firmware_menu, j),
                    "lines %d and %d have the number %u", j, i, GetMenuItemID(firmware_menu, i));
    /* First every other line by its number, as Windows sends it, then the same for real. */
    for (int real = 0; real < 2; real++)
      for (int step = 1; step <= n; step++) {
        const int i = (stock + step) % n;
        const HMENU way[] = {capability_menus[0], firmware_menu};
        snprintf(name, sizeof name, "%s", np_firmware_name(app, i));
        for (int answer = 0; answer < 2; answer++) {
          const unsigned rom = running_rom();
          const int asked = firmware_questions;
          char was[64]; snprintf(was, sizeof was, "%s", np_firmware_current(app));
          np_app *before = app;
          sim_t *sim = app->sim;
          firmware_answer = answer ? IDOK : IDCANCEL;
          if (real) CLICK_CHECK(choose_line(w, right ? 0 : 'f', way, 2, i, mouse), "the line was not reached");
          else SendMessage(w, WM_COMMAND, GetMenuItemID(firmware_menu, i), 0);
          require(app == before, "the calculator stays open");
          CLICK_CHECK(firmware_questions == asked + 1, "%s, %s: %d questions", real ? "real choice" : "number", answer ? "OK" : "Cancel", firmware_questions - asked);
          if (answer) {
            CLICK_CHECK(!strcmp(np_firmware_current(app), name) && running_rom() != rom, "%s: %s runs, the ROM is %s", real ? "real choice" : "number",
                        np_firmware_current(app), running_rom() == rom ? "the same" : "another");
            lines++;
          } else CLICK_CHECK(!strcmp(np_firmware_current(app), was) && running_rom() == rom && app->sim == sim, "Cancel changed it");
        }
        firmware_settle(w);
        menu_opened(w, firmware_menu, "Firmware");
        CLICK_CHECK(firmware_marked() == i, "the mark is at line %d, not %d", firmware_marked(), i);
      }
    printf("HP-%s: %d firmwares\n", model, n); fflush(stdout);
  }
  printf("%d calculators with a choice, %d switches, %d failures\n", calculators, lines, failures);
  return failures || calculators < 20;
#undef CLICK_CHECK
}
/* Every line of the menu bar's menus, chosen for real: the window gets WM_COMMAND with the number of that line, which
   no other line has (but for a face in Select skin and Variant). Nothing is carried out here. */
static WNDPROC delivery_proc;
static struct { UINT message, number; int count; } delivered;
static LRESULT CALLBACK delivery_window(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_COMMAND || msg == WM_MENUCOMMAND) {
    delivered.message = msg; delivered.number = LOWORD(wp); delivered.count++;
    return 0;
  }
  return CallWindowProcA(delivery_proc, w, msg, wp, lp);
}
static int delivery_failures, delivery_lines, delivery_gray, delivery_numbers;
static UINT delivery_number[2048];
static HMENU delivery_from[2048];
static bool same_faces(HMENU a, HMENU b) {   /* a face has one number in File > Select skin and View > Variant */
  return (a == skin_menu && b == variant_menu) || (a == variant_menu && b == skin_menu);
}
static void delivery_menu(HWND w, char letter, HMENU *path, int depth, const char *title) {
  HMENU menu = path[depth - 1];
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)menu, 0);
  const int n = GetMenuItemCount(menu);
  for (int i = 0; i < n; i++) {
    char line[160], text[128];
    menu_line(menu, i, text, sizeof text);
    snprintf(line, sizeof line, "%s > %s", title, text);
    const UINT state = GetMenuState(menu, (UINT)i, MF_BYPOSITION);
    HMENU sub = GetSubMenu(menu, i);
    if (sub) {
      if (state & MF_GRAYED) { delivery_gray++; continue; }
      require(depth < 4, "the depth of the menus");
      path[depth] = sub;
      delivery_menu(w, letter, path, depth + 1, line);
      menu = path[depth - 1];
      continue;
    }
    const UINT number = GetMenuItemID(menu, i);
    if (state & MF_SEPARATOR) continue;
    if (number) {
      for (int j = 0; j < delivery_numbers; j++)
        if (delivery_number[j] == number && !same_faces(delivery_from[j], menu)) { printf("FAIL %s: another line has the number %u, too\n", line, number); delivery_failures++; }
      require(delivery_numbers < 2048, "room for the numbers");
      delivery_from[delivery_numbers] = menu;
      delivery_number[delivery_numbers++] = number;
    }
    if (state & MF_GRAYED) { delivery_gray++; continue; }
    if (n > 24 && i > 1 && i < n - 1) continue;   /* a long list: its first two and its last */
    memset(&delivered, 0, sizeof delivered);
    const bool reached = choose_line(w, letter, path, depth, i, false);
    memcpy(path, choice.path, (size_t)depth * sizeof *path);
    menu = path[depth - 1];
    delivery_lines++;
    if (!reached || delivered.count != 1 || delivered.message != WM_COMMAND || delivered.number != number || choice.id != number) {
      printf("FAIL %s: number %u; %s, %d messages, the last %s %u\n", line, number, reached ? "chosen" : "not reached", delivered.count,
             delivered.message == WM_MENUCOMMAND ? "WM_MENUCOMMAND" : "WM_COMMAND", delivered.number);
      fflush(stdout);
      delivery_failures++;
    }
  }
}
static int menu_delivery_case(HWND w) {
  if (!strcmp(app->kml->model, "25")) require(np_firmware_select(app, "25-lp"), "the menu with Panamatik's lines");
  firmware_settle(w);
  delivery_proc = (WNDPROC)SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)delivery_window);
  HMENU top = np_main_menu(w);
  for (int i = 0; i < GetMenuItemCount(top); i++) {
    char title[64];
    menu_line(top, i, title, sizeof title);
    const char *letter = strchr(title, '&');
    require(letter && GetSubMenu(top, i), title);
    HMENU path[4] = {GetSubMenu(top, i)};
    delivery_menu(w, (char)tolower((unsigned char)letter[1]), path, 1, title);
  }
  SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)delivery_proc);
  printf("HP-%s: %d lines chosen, %d gray, %d numbers, %d failures\n", app->kml->model, delivery_lines, delivery_gray, delivery_numbers, delivery_failures);
  return delivery_failures || delivery_lines < 30;
}
static int startup_responsive_case(HWND w) {
  printf("main window shown to the message loop: %llu ms\n", (unsigned long long)loop_after_show);
  require(shown_at != 0, "the main window was shown");
  if (loop_after_show > 200) {
    fprintf(stderr, "FAIL: %llu ms between showing the window and the message loop (200 ms at most)\n",
            (unsigned long long)loop_after_show);
    return 1;
  }
  /* known_refresh() above waited for the catalog; it must have been read, and listed in File > Choose Calculator. */
  if (!known_calculators.count || GetMenuItemCount(known_menu) < 1) {
    fputs("FAIL: Choose Calculator lists nothing\n", stderr);
    return 1;
  }
  puts("Choose Calculator lists the catalog read on the thread");
  return 0;
}

/* Alt and a letter picks an entry at once only when no other entry of the menu has the letter. */
static int menu_letters_of(HMENU menu, const char *name, bool all) {
  char seen[128][160] = {""};
  int failures = 0;
  for (int i = 0; i < GetMenuItemCount(menu); i++) {
    MENUITEMINFOA info = {sizeof info};
    char text[160] = "", path[400];
    info.fMask = MIIM_FTYPE | MIIM_STRING; info.dwTypeData = text; info.cch = sizeof text;
    if (!GetMenuItemInfoA(menu, (UINT)i, TRUE, &info) || (info.fType & MFT_SEPARATOR)) continue;
    const char *mark = text;
    while ((mark = strchr(mark, '&')) && mark[1] == '&') mark += 2;
    const int letter = mark ? toupper((unsigned char)mark[1]) : 0;
    snprintf(path, sizeof path, "%s > %s", name, text);
    if (!letter && all) { printf("no letter: %s\n", path); failures++; }
    if (letter > 0 && letter < 128) {
      if (*seen[letter]) { printf("%c twice: %s and %s\n", letter, path, seen[letter]); failures++; }
      snprintf(seen[letter], sizeof seen[letter], "%s", text);
    }
    HMENU sub = GetSubMenu(menu, i);
    if (sub) failures += menu_letters_of(sub, path, false);
  }
  return failures;
}
static int file_firmware_enabled(HWND w) {
  HMENU file = capability_menus[0];
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)file, 0);
  firmware_settle(w);   /* what the thread finds completes the open menu */
  for (int i = 0; i < GetMenuItemCount(file); ++i)
    if (GetSubMenu(file, i) == firmware_menu) {
      char label[64];
      GetMenuStringA(file, i, label, sizeof label, MF_BYPOSITION);
      require(!strcmp(label, "F&irmware"), "Firmware still uses I");
      return !(GetMenuState(file, i, MF_BYPOSITION) & (MF_GRAYED | MF_DISABLED));
    }
  require(0, "File has Firmware");
  return 0;
}
static int menu_letters(HWND w) {
  char scratch[MAX_PATH], skin[MAX_PATH], copy[MAX_PATH];
  require(GetEnvironmentVariableA("TMP", scratch, sizeof scratch) > 0, "scratch folder");
  snprintf(skin, sizeof skin, "%s\\10c.kml", scratch);
  snprintf(copy, sizeof copy, "%s\\10c-test.ncd", scratch);
  np_set_saved(app);
  require(load(w, "build/all-calculators/10c-adaptive/10c.kml"), "open HP-10C");
  np_firmware_skin(app, skin);
  require(!file_firmware_enabled(w), "Firmware must be gray on a stock 10C");
  require(CopyFileA(app->ncd, copy, TRUE) && file_firmware_enabled(w), "File sees a new firmware beside the KML");
  require(DeleteFileA(copy), "remove firmware while File is open");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)firmware_menu, 0);
  require(GetMenuItemCount(firmware_menu) == 2, "stock and own firmware");
  require(!file_firmware_enabled(w), "File sees the removed firmware");
  require(CopyFileA(app->ncd, copy, TRUE) && np_firmware_select(app, "10c-test"), "run own firmware");
  char error[256], state[MAX_PATH];
  snprintf(state, sizeof state, "%s\\10c-dm.nst", scratch);
  require(np_select_skin(app, "build/all-calculators/10c-dmstyle/10c.kml", error, sizeof error), "select DM Style");
  require(np_state_save(app, state), "save with DM Style");
  require(file_firmware_enabled(w), "File still offers Firmware");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)firmware_menu, 0);
  int kept = GetMenuItemCount(firmware_menu) == 2 && settings_restore_state(w, state);
  require(DeleteFileA(state) && DeleteFileA(copy), "remove test files");
  require(kept, "DM Style lost the running firmware");
  require(file_firmware_enabled(w), "can return to stock after removing running firmware");
  SendMessage(w, WM_INITMENUPOPUP, (WPARAM)firmware_menu, 0);
  require(GetMenuItemCount(firmware_menu) == 1 && !strcmp(np_firmware_name(app, 0), "10c"), "only stock remains");
  require(np_firmware_select(app, "10c") && !file_firmware_enabled(w), "gray after returning to stock");
  /* A standalone skin literally named .kml uses .ncd. It saves and restores
     even though there is no firmware name to look up in the catalog. */
  const char *dot = "build/all-calculators/10c-adaptive/.kml", *ncd = "build/all-calculators/10c-adaptive/.ncd";
  require(CopyFileA("build/all-calculators/10c-adaptive/10c.kml", dot, TRUE) && CopyFileA(app->ncd, ncd, TRUE), "standalone skin");
  require(load(w, dot) && !*np_firmware_current(app) && np_state_save(app, state), "save with .ncd");
  np_set_changed(app, true);
  bool restored = settings_restore_state(w, state);
  require(DeleteFileA(state) && DeleteFileA(dot) && DeleteFileA(ncd), "remove standalone files");
  printf("Open State with .ncd: %s\n", restored ? "restored" : "rejected");
  require(restored, "a state with an empty firmware stem opens");
  static const char *const faces[] = {"41cx-adaptive/41cx", "15c-adaptive/15c", "97-adaptive/97", "75c-adaptive/75c", "35/35"};
  int failures = 0;
  for (unsigned f = 0; f < sizeof faces / sizeof *faces; f++) {
    char face[160];
    snprintf(face, sizeof face, "build/all-calculators/%s.kml", faces[f]);
    np_set_saved(app);
    require(load(w, face), "the calculator opens");
    last_capabilities = ~0u; capabilities_menu(w);
    HMENU top = np_main_menu(w);
    for (int i = 0; i < GetMenuItemCount(top); i++) SendMessage(w, WM_INITMENUPOPUP, (WPARAM)GetSubMenu(top, i), i);
    failures += menu_letters_of(top, app->kml->model, true);
    failures += menu_letters_of(capability_menus[0], "File", true);
    HMENU other = db_menu();
    failures += menu_letters_of(other, "Internal Debugger", true);
    DestroyMenu(other);
  }
  printf("%s: every menu has each letter once, every File entry has one\n", failures ? "FAILED" : "PASS");
  return failures;
}

static int firmware_draft_80(HWND w) {
  sim_advance(app->sim,300000);
  require(!strcmp(np_firmware_current(app),"80"),"start with the HP-80 patent firmware");
  SendMessage(w,WM_COMMAND,USER_STACK,0);
  refresh_user_stack();
  stack_edit_mode(true);
  db_show(w);
  HWND stack=user_stack_window, debug=debugger.window;
  int y=stack_row("Y");
  require(stack && debug && y>=0 && stack_panel.stack_writable[y],"editable HP-80 stack and debugger");
  SetDlgItemTextA(stack,STACK_EDIT+y,"123.5");
  const unsigned before=calculator_number;
  char value[128];
  for(int attempt=0;attempt<2;attempt++){
    discard_answer=attempt?IDOK:IDCANCEL;
    require(file_firmware_enabled(w), "HP-80 firmware choices");
    SendMessage(w,WM_INITMENUPOPUP,(WPARAM)firmware_menu,0);
    require(np_firmware_count(app)==2 && !strcmp(np_firmware_name(app,1),"80-regular"),"second HP-80 firmware");
    SendMessage(w,WM_COMMAND,GetMenuItemID(firmware_menu,1),0);
    require(discard_questions==attempt+1 && strstr(discard_prompt,"Stack and Registers"),"question names the stack");
    require(stack==user_stack_window && debug==debugger.window && IsWindowVisible(stack) && IsWindowVisible(debug),
            "both tools stay open");
    y=stack_row("Y");
    require(y>=0 && GetDlgItemTextA(stack,STACK_EDIT+y,value,sizeof value),"Y is displayed");
    if(!attempt)require(calculator_number==before && !strcmp(np_firmware_current(app),"80") &&
                        !strcmp(value,"123.5") && stack_panel.stack_dirty[y],"Cancel keeps the firmware and draft");
  }
  char *report=np_register_fields(app);
  require(calculator_number!=before && !strcmp(np_firmware_current(app),"80-regular") && debugger.sim==app->sim &&
          stack_panel.owner==calculator_number && !stack_panel.stack_dirty[y] && strcmp(value,"123.5") &&
          report && stack_panel.report && !strcmp(stack_panel.report,report),"both tools show the new firmware");
  free(report);
  puts("PASS HP-80 firmware: Cancel keeps Y, Discard refreshes Stack and Registers and Internal Debugger");
  return 0;
}

static int board_drafts(HWND w) {
  require(np_firmware_select(app,"25-lp"),"start HP-25 LP");
  sim_advance(app->sim,6000);
  for(int i=0;i<2;i++){
    sim_key(app->sim,34,true);sim_advance(app->sim,600);
    sim_key(app->sim,34,false);sim_advance(app->sim,1200);
  }
  SendMessage(w,WM_TIMER,1,0);
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  require(np_pm.window!=NULL,"open Program Memory");
  np_pm_text_mode(true);
  SetWindowTextA(np_pm.listing,"UNFINISHED");
  SendMessage(np_pm.listing,EM_SETMODIFY,TRUE,0);
  const int keys[]={62,51,31}; /* hold 1, +, ENTER */
  for(unsigned i=0;i<ARRAYSIZE(keys);i++){
    sim_key(app->sim,keys[i],true);sim_advance(app->sim,i?600:13000);
    sim_key(app->sim,keys[i],false);sim_advance(app->sim,1500);
  }
  sim_advance(app->sim,12000);
  require(!strcmp(np_active_model(app),"27"),"HP-27E LP running");
  SendMessage(w,WM_TIMER,1,0);
  char title[256]={0},listing[64]={0};
  GetWindowTextA(np_pm.window,title,sizeof title);
  GetWindowTextA(np_pm.listing,listing,sizeof listing);
  bool memory=IsWindowVisible(np_pm.listing) && strstr(title,"HP-25") && !strcmp(listing,"UNFINISHED") &&
    (GetWindowLongA(np_pm.listing,GWL_STYLE)&ES_READONLY) && !IsWindowEnabled(np_pm.apply);
  printf("HP-25 drafts read only on HP-27E LP: program %d\n",memory);
  return !memory;
}

static int debugger_draft(HWND w) {
  sim_advance(app->sim,300000);
  // An idle Nut sleeps. Break while it is scanning a key, as in debugger.c.
  np_key(app,'+',true);
  sim_advance(app->sim,2000);
  sim_stop(app->sim);
  db_show(w);
  db_refresh();
  require(IsWindowEnabled(db_control(DB_INTO)),"paused with the CPU awake");
  SetWindowTextA(db_control(DB_ADDRESS),"003");
  SendMessage(db_control(DB_ADDRESS),EM_SETMODIFY,TRUE,0);
  SendMessage(debugger.window,WM_COMMAND,DB_GO,0);
  SendMessage(db_control(DB_REGS),LB_SETCURSEL,0,0);
  db_select_value(DB_REGS);
  int target=db_selection(DB_REGS);
  require(debugger.edit_list==DB_REGS && target>=0,"selected a writable register");
  SetWindowTextA(db_control(DB_VALUE),"42");
  SendMessage(db_control(DB_VALUE),EM_SETMODIFY,TRUE,0);
  uint64_t cycle=sim_get_cycle_count(app->sim);
  SendMessage(db_control(DB_REGS),LB_RESETCONTENT,0,0);
  db_execute(w,DB_INTO);
  db_execute(w,DB_PC);
  char value[64];
  GetWindowTextA(db_control(DB_VALUE),value,sizeof value);
  printf("Step with a draft: %llu cycles, %d lines, target %d now %d, value %s\n",
         (unsigned long long)(sim_get_cycle_count(app->sim)-cycle),debugger.count,target,db_selection(DB_REGS),value);
  require(sim_get_cycle_count(app->sim)>cycle && debugger.count>0,"paused debugger redraws after stepping");
  require(db_selection(DB_REGS)==target && !strcmp(value,"42") && IsWindowEnabled(db_control(DB_WRITE)),
          "register destination and draft survive redraw");
  SendMessage(db_control(DB_VALUE),EM_SETMODIFY,FALSE,0);
  np_set_saved(app);
  require(load(w,"build/all-calculators/35-adaptive/35.kml") && discard_questions==0,"an address alone does not ask");
  return 0;
}

static int tool_answer, tool_asked;
static VOID CALLBACK tool_question_timer(HWND h, UINT msg, UINT_PTR id, DWORD now) {
  (void)h; (void)msg; (void)id; (void)now;
  HWND box = FindWindowA("#32770", "Unapplied edits");
  if (!box || !GetDlgItem(box, IDCANCEL)) return;
  if (!tool_asked++) {
    char label[80];
    GetDlgItemTextA(box, IDYES, label, sizeof label);
    require(!strcmp(label, "Apply"), "Apply offered before closing");
    GetDlgItemTextA(box, IDNO, label, sizeof label);
    require(!strcmp(label, "Discard edits"), "Discard edits offered before closing");
    require(LOWORD(SendMessage(box, DM_GETDEFID, 0, 0)) == IDCANCEL &&
            GetFocus() == GetDlgItem(box, IDCANCEL), "Cancel is the default");
    save_screen("win-close-tool", box, 0);
  }
  PostMessage(box, WM_COMMAND, tool_answer, 0);
}

static void close_editor(HWND window, int answer) {
  int before = tool_asked;
  tool_answer = answer;
  SendMessage(window, WM_CLOSE, 0, 0);
  require(tool_asked - before == (answer != 0), answer ? "Close must ask about the draft" : "clean close must not ask");
}

static int close_drafts(HWND w) {
  sim_advance(app->sim, 300000);
  UINT_PTR timer = SetTimer(NULL, 0, 40, tool_question_timer);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  require(IsWindowVisible(np_pm.listing), "Edit as Text on HP-65");
  SendMessageW(np_pm.listing, EM_SETSEL, 0, 0);
  SendMessageW(np_pm.listing, EM_REPLACESEL, TRUE, (LPARAM)L"; typed\r\n");
  close_editor(np_pm.window, IDCANCEL);
  char text[128];
  GetWindowTextA(np_pm.listing, text, sizeof text);
  require(IsWindowVisible(np_pm.listing) && !strncmp(text, "; typed", 7), "Cancel keeps HP-65 text");
  close_editor(np_pm.window, IDNO);
  require(!np_pm.window, "Discard closes HP-65 Program Memory");
  require(load(w, "build/all-calculators/41cx-adaptive/41cx.kml"), "open HP-41CX");
  sim_advance(app->sim, 300000);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  require(IsWindowVisible(np_pm.listing), "Edit as Text on HP-41CX");
  SendMessageW(np_pm.listing, EM_SETSEL, 0, -1);
  SendMessageW(np_pm.listing, EM_REPLACESEL, TRUE, (LPARAM)L"UNFINISHED");
  require(np_pm_has_edits(), "typed listing");
  close_editor(np_pm.window, IDCANCEL);
  close_editor(np_pm.window, IDYES);
  GetWindowTextA(np_pm.listing, text, sizeof text);
  require(IsWindowVisible(np_pm.listing) && !strcmp(text, "UNFINISHED"), "Cancel and failed Apply keep the listing");
  SendMessageW(np_pm.listing, EM_SETSEL, 0, -1);
  SendMessageW(np_pm.listing, EM_REPLACESEL, TRUE, (LPARAM)L"LBL \"ROW\"\r\n1\r\nEND");
  close_editor(np_pm.window, IDYES);
  require(!np_pm.window, "Apply closes after writing the listing");
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  require(np_pm_count() >= 2 && !strcmp(np_pm.editor.draft->row[1].mnemonic, "1"), "reopen the applied program");
  close_editor(np_pm.window, 0);
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_TEXT, 0);
  SendMessageW(np_pm.listing, EM_SETSEL, 0, -1);
  SendMessageW(np_pm.listing, EM_REPLACESEL, TRUE, (LPARAM)L"LBL \"ROW\"\r\n2\r\nEND");
  SendMessage(np_pm.window, WM_COMMAND, NP_PM_ACCEPT, 0);
  close_editor(np_pm.window, IDNO);
  require(!np_pm.window, "Discard closes Program Memory");
  SendMessage(w, WM_COMMAND, PROGRAM_MEMORY, 0);
  require(np_pm_count() >= 2 && !strcmp(np_pm.editor.draft->row[1].mnemonic, "1"), "Discard did not write the program");
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  refresh_user_stack();
  stack_edit_mode(true);
  int y = stack_row("Y");
  require(y >= 0 && stack_panel.stack_writable[y], "Y is editable");
  SetDlgItemTextA(user_stack_window, STACK_EDIT + y, "12.5");
  close_editor(user_stack_window, IDCANCEL);
  GetDlgItemTextA(user_stack_window, STACK_EDIT + y, text, sizeof text);
  require(!strcmp(text, "12.5") && stack_panel.stack_dirty[y], "Cancel keeps Y");
  close_editor(user_stack_window, IDYES);
  require(!user_stack_window, "Apply closes Stack and Registers");
  SendMessage(w, WM_COMMAND, USER_STACK, 0);
  refresh_user_stack();
  GetDlgItemTextA(user_stack_window, STACK_EDIT + stack_row("Y"), text, sizeof text);
  require(strstr(text, "12.5"), "Apply wrote Y");
  SendMessage(w, WM_COMMAND, MEMORY_EDIT, 0);
  SetDlgItemTextA(memory_edit_window, 7, "NOTES");
  SendDlgItemMessage(memory_edit_window, 7, EM_SETMODIFY, TRUE, 0);
  close_editor(memory_edit_window, IDCANCEL);
  close_editor(memory_edit_window, IDYES);
  require(!memory_edit_window && np_mem_alpha_read(app, text) == NP_MEM_OK && !strcmp(text, "NOTES"), "Apply wrote ALPHA");
  np_win32_registers_show(w, &app);
  SetWindowTextA(np_rw.slots[0].edit, "123");
  close_editor(np_rw.window, IDCANCEL);
  require(np_rw_dirty(), "Live Registers keeps the value");
  close_editor(np_rw.window, IDNO);
  require(!np_rw.window, "Discard closes Live Registers");
  KillTimer(NULL, timer);
  puts("PASS closing Program Memory, Stack and Registers, Memory Editor and Live Registers");
  return 0;
}

static int tool_drafts(HWND w) {
  sim_advance(app->sim,300000);
  char path[MAX_PATH], alpha[32], draft[32];
  require(GetTempPathA(sizeof path - 16,path), "temporary folder");
  strcat(path,"drafts.nst");
  require(np_state_save(app,path),"save HP-41 state");
  np_set_saved(app);
  SendMessage(w,WM_COMMAND,MEMORY_EDIT,0);
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  SendMessage(w,WM_COMMAND,USER_STACK,0);
  refresh_user_stack();
  stack_edit_mode(true);
  SetWindowTextA(GetDlgItem(user_stack_window,STACK_EDIT+stack_row("Y")),"12.5");
  np_win32_registers_show(w,&app);
  require(np_rw.window && np_rw.visible,"open Live Registers");
  SetWindowTextA(np_rw.slots[0].edit,"123");
  SendMessage(w,WM_COMMAND,BREAKPOINTS,0);
  SetDlgItemTextA(breakpoint_window,1,"0042");
  SendDlgItemMessage(breakpoint_window,1,EM_SETMODIFY,TRUE,0);
  db_show(w);
  debugger.edit_list=DB_REGS;
  SetWindowTextA(db_control(DB_VALUE),"42");
  SendMessage(db_control(DB_VALUE),EM_SETMODIFY,TRUE,0);
  SendMessage(w,WM_COMMAND,STEP_MULTIPLE,0);
  SendMessage(w,WM_COMMAND,TRACE_STEPS,0);
  SetDlgItemTextA(stepn_window,1,"22");
  SendDlgItemMessage(stepn_window,1,EM_SETMODIFY,TRUE,0);
  SetDlgItemTextA(trace_window,20,"0042");
  SendDlgItemMessage(trace_window,20,EM_SETMODIFY,TRUE,0);
  const int ids[]={2,5,10};
  for(unsigned i=0;i<ARRAYSIZE(ids);i++){
    SetDlgItemTextA(memory_edit_window,ids[i],"1");
    SendDlgItemMessage(memory_edit_window,ids[i],EM_SETMODIFY,TRUE,0);
  }
  SetDlgItemTextA(memory_edit_window,7,"BENCH NOTES");
  SendDlgItemMessage(memory_edit_window,7,EM_SETMODIFY,TRUE,0);
  np_pm_text_mode(true);
  SetWindowTextA(np_pm.listing,"UNFINISHED");
  SendMessage(np_pm.listing,EM_SETMODIFY,TRUE,0);
  discard_answer=IDCANCEL;
  memory_editor_refresh(memory_edit_window);
  require(!settings_restore_state(w,path),"Cancel keeps the calculator");
  GetDlgItemTextA(memory_edit_window,7,alpha,sizeof alpha);
  GetWindowTextA(np_pm.listing,draft,sizeof draft);
  require(!strcmp(alpha,"BENCH NOTES")&&!strcmp(draft,"UNFINISHED"),"Cancel keeps both drafts");
  const char *names[]={"Program Memory","Stack and Registers","Live Registers","Internal Debugger",
    "Memory Editor ALPHA","Memory Editor RAM"};
  bool named=true;
  for(unsigned i=0;i<ARRAYSIZE(names);i++)
    if(!strstr(discard_prompt,names[i])){printf("Missing draft: %s\n",names[i]);named=false;}
  require(!strstr(discard_prompt,"Instructions") && !strstr(discard_prompt,"trace") &&
          !strstr(discard_prompt,"Breakpoints") && !strstr(discard_prompt,"checksum") &&
          !strstr(discard_prompt,"flags"),"navigation is not a draft");
  require(np_rw_dirty() && stack_panel.stack_dirty[stack_row("Y")],"Cancel keeps register and stack drafts");
  discard_answer=IDOK;
  require(settings_restore_state(w,path),"accept Open State");
  GetDlgItemTextA(memory_edit_window,7,alpha,sizeof alpha);
  require(strcmp(alpha,"BENCH NOTES")&&!IsWindowVisible(np_pm.listing),"both tools refreshed");
  printf("Draft questions: %d, all tools named: %d\n",discard_questions,named);
  require(discard_questions==2 && strstr(discard_prompt,"Memory Editor ALPHA"), "two questions name ALPHA");
  require(load(w,"build/all-calculators/75c-adaptive/75c.kml"), "open HP-75");
  SendMessage(w,WM_COMMAND,HPIL,0);
  SendMessage(w,WM_COMMAND,PILBOX_SERIAL,0);
  SetDlgItemTextA(hpil_window,2,"60012");
  link_accept(hpil_window,NP_EDIT_HPIL);   /* as after a successful connection */
  SetDlgItemTextA(hpil_window,2,"42");
  SendDlgItemMessage(hpil_window,2,EM_SETMODIFY,TRUE,0);
  SetDlgItemTextA(serial_window,1,"COM5");
  SendDlgItemMessage(serial_window,1,EM_SETMODIFY,TRUE,0);
  discard_answer=IDCANCEL;
  require(!load(w,current_skin) && GetDlgItemInt(hpil_window,2,NULL,FALSE)==42, "Cancel keeps the edited port");
  discard_answer=IDOK;
  require(load(w,"build/all-calculators/75c-adaptive/75c.kml"), "Discard the two link drafts");
  GetDlgItemTextA(serial_window,1,draft,sizeof draft);
  require(!strcmp(draft,"COM3") && GetDlgItemInt(hpil_window,2,NULL,FALSE)==60012 &&
          !tool_pending(NULL,NP_EDIT_HPIL) && !tool_pending(NULL,NP_EDIT_PILBOX), "Discard restores link fields");
  return !named||discard_questions!=4;
}

static int follow_windows(HWND w) {
  SendMessage(w,WM_COMMAND,PROGRAM_MEMORY,0);
  SendMessage(w,WM_COMMAND,PROGRAM_DEBUGGER,0);
  SendMessage(w,WM_COMMAND,USER_STACK,0);
  require(np_pm.window && pd.window && user_stack_window,"three tools opened");
  MoveWindow(np_pm.window,710,30,680,490,TRUE);
  MoveWindow(pd.window,710,540,680,480,TRUE);
  MoveWindow(user_stack_window,1410,30,480,800,TRUE);
  RECT original;
  GetWindowRect(np_pm.window,&original);
  int bad=0;
  const char *models[]={"15c","41cx","35","12c"};
  for(int i=0;i<4;i++) {
    char path[128],shot[64];
    snprintf(path,sizeof path,"build/all-calculators/%s-adaptive/%s.kml",models[i],models[i]);
    np_set_saved(app);
    if(i)require(load(w,path),"open calculator");
    RECT r;
    bool memory=IsWindowVisible(np_pm.window),debug=IsWindowVisible(pd.window),stack=IsWindowVisible(user_stack_window);
    printf("%s program memory %d, debugger %d, stack %d\n",models[i],memory,debug,stack);
    bad+=memory!=(i<2)||debug!=(i<2)||!stack;
    if(i<2 && memory)bad+=!GetWindowRect(np_pm.window,&r)||!EqualRect(&r,&original)||
         strcmp(np_pm.model,np_pm_model())||!!np_pm.catalog!=(i==1);
    if(i==1)bad+=pd.sim!=app->sim;
    if(getenv("NP_REVIEW_SCREENSHOTS")) {
      SetWindowPos(w,NULL,20,30,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
      RedrawWindow(w,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
      HWND tools[]={np_pm.window,pd.window,user_stack_window};
      for(int j=0;j<3;j++)if(IsWindow(tools[j]))RedrawWindow(tools[j],NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
      snprintf(shot,sizeof shot,"switch-%s",models[i]);save_screen(shot,GetDesktopWindow(),0);
    }
  }
  return !!bad;
}

/* DOSLINK's output across program starts. Each step is a start of this program of its own, on one shared
   APPDATA: write AB, continue with C, be refused beside a program that has the file, switch DOSLINK off and
   on. doslink_programs runs them in turn; a step returns nonzero when the file is not as it should be. */
static const char *program_step;
static char program_folder[MAX_PATH + 1];
static HANDLE doslink_event(const char *name) {
  char full[96], run[32];
  require(GetEnvironmentVariableA("NP_PROGRAM_RUN", run, sizeof run) > 0, "started by the case itself");
  snprintf(full, sizeof full, "Local\\np-doslink-%s-%s", run, name);
  HANDLE event = CreateEventA(NULL, TRUE, FALSE, full);
  require(event != NULL, "event between the programs");
  return event;
}
static int doslink_is(const char *want, const char *when) {
  np_hp75_hpil h;
  char got[64];
  np_hp75_get_hpil(app, &h);
  FILE *f = fopen(h.dos_out, "rb");
  size_t n = f ? fread(got, 1, sizeof got - 1, f) : 0;
  if (f) fclose(f);
  got[n] = 0;
  bool ok = n == strlen(want) && !memcmp(got, want, n);
  printf("%s %s, %s: [%s]%s\n", ok ? "ok  " : "FAIL", program_step, when, got, ok ? "" : " WRONG");
  if (!ok) printf("     expected [%s]\n", want);
  return !ok;
}
/* The calculator's own time, not the clock's: the result does not depend on the load. */
static void program_ticks(int count) { while (count--) np_tick(app, .07); }
static void doslink_line(const char *text) {
  np_key(app, 27, true); program_ticks(1); np_key(app, 27, false); program_ticks(8);
  for (const char *c = text; *c; c++) { np_key(app, *c, true); program_ticks(1); np_key(app, *c, false); program_ticks(1); }
  np_key(app, 13, true); program_ticks(1); np_key(app, 13, false); program_ticks(28);
  hp75_display_t d;
  if (capricorn_display(app->sim, &d)) printf("     %s -> [%s]\n", text, d.lcd);
}
static void doslink_click(HWND w, int id) {
  SendMessage(w, WM_COMMAND, HP75_HPIL, 0);
  require(hp75_hpil_window && IsWindowEnabled(GetDlgItem(hp75_hpil_window, id)), "HP-75 HP-IL Devices");
  SendDlgItemMessageA(hp75_hpil_window, id, BM_CLICK, 0, 0);
}
static void doslink_off_on(HWND w) {
  doslink_click(w, HP75IL_DOS_ON);
  require(!(np_hp75_hpil_devices(app) & NP_HP75_DOSLINK), "DOSLINK off the loop");
  program_ticks(10);
  doslink_click(w, HP75IL_DOS_ON);
  require(np_hp75_hpil_devices(app) & NP_HP75_DOSLINK, "DOSLINK on the loop again");
  program_ticks(10);
}
static void program_save(const char *name) {
  char path[MAX_PATH + 16];
  snprintf(path, sizeof path, "%s\\%s.nst", program_folder, name);
  require(np_state_save(app, path), "save the state");
  np_set_saved(app);
}
static void doslink_wait(HANDLE event, const char *what) {
  for (int i = 0; i < 1200 && WaitForSingleObject(event, 100) != WAIT_OBJECT_0; i++) pump(1);
  require(WaitForSingleObject(event, 0) == WAIT_OBJECT_0, what);
}
static int doslink_case(HWND w) {
  int bad = 0;
  require(np_is_hp75(app), "the HP-75C is open");
  if (!strcmp(program_step, "write")) {
    require(!np_hp75_hpil_refused(app), "DOSLINK is free");
    program_ticks(60);
    doslink_line("ASSIGN IO ':D1,:PR,:DL'");
    doslink_line("PRINTER IS ':DL'");
    doslink_line("PRINT 'AB';");
    bad += doslink_is("AB", "first output");
    program_save("ab");
  } else if (!strcmp(program_step, "append")) {
    bad += doslink_is("AB", "opened again");
    doslink_line("PRINT 'C';");
    bad += doslink_is("ABC", "after C");
    doslink_off_on(w);
    bad += doslink_is("ABC", "DOSLINK off and on");
    program_save("abc");
  } else if (!strcmp(program_step, "hold")) {
    require(!np_hp75_hpil_refused(app), "the first program has DOSLINK");
    SetEvent(doslink_event("held"));
    doslink_wait(doslink_event("leave"), "the first program is asked to close");
  } else if (!strcmp(program_step, "refused")) {
    /* This program was saved after AB; the file has gone on to ABC. */
    unsigned off = np_hp75_hpil_refused(app);   /* HDRIVE1's image, too: both programs have the same folder */
    bool refused = off == (NP_HP75_DOSLINK | NP_HP75_DISC);
    printf("%s refused, the other program has the files: DOSLINK %s, HDRIVE1 %s\n", refused ? "ok  " : "FAIL",
           off & NP_HP75_DOSLINK ? "off the loop" : "ON", off & NP_HP75_DISC ? "off the loop" : "ON");
    bad += !refused;
    doslink_line("PRINT 'D';");
    bad += doslink_is("ABC", "D sent while the other program has the file");
    SetEvent(doslink_event("asked"));
    doslink_wait(doslink_event("gone"), "the first program closed");
    doslink_click(w, HP75IL_DRIVE_PROTECT);   /* any change of a device asks for the files again */
    require(!np_hp75_hpil_refused(app), "DOSLINK back when the other program has closed");
    doslink_line("PRINTER IS ':DL'");
    doslink_line("PRINT 'D';");
    bad += doslink_is("ABC", "D sent from the older state");
    pump(30);   /* the main window shows the warning */
    unsigned status = capricorn_reg(app->sim)->doslink.status;
    bool warned = status == 29 && doslink_warnings == 1;
    printf("%s refused, status %u and %d warning\n", warned ? "ok  " : "FAIL", status, doslink_warnings);
    bad += !warned;
  } else {
    doslink_off_on(w);
    bad += doslink_is("ABC", "DOSLINK off and on before any output");
    doslink_line("PRINT 'D';");
    bad += doslink_is("ABCD", "and D after it");
  }
  return !!bad;
}
static HANDLE program_start(const char *step) {
  char self[MAX_PATH], line[MAX_PATH + 64];
  DWORD n = GetModuleFileNameA(NULL, self, sizeof self);
  require(n > 0 && n < sizeof self, "the executable's name");
  snprintf(line, sizeof line, "\"%s\" %s %s", self, scenario, step);
  STARTUPINFOA startup = {.cb = sizeof startup, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = GetStdHandle(STD_INPUT_HANDLE),
                          .hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE), .hStdError = GetStdHandle(STD_ERROR_HANDLE)};
  PROCESS_INFORMATION process;
  fflush(stdout);
  require(CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &process), "start the program again");
  CloseHandle(process.hThread);
  return process.hProcess;
}
static int program_end(HANDLE process, const char *step) {
  DWORD code = 1;
  if (WaitForSingleObject(process, 180000) != WAIT_OBJECT_0) {
    TerminateProcess(process, 3);
    WaitForSingleObject(process, 10000);
  }
  GetExitCodeProcess(process, &code);
  CloseHandle(process);
  if (code) printf("FAIL the program for %s ended with %lu\n", step, code);
  return code != 0;
}
/* Waits for a step's word, or for its end if it fails before that. */
static void doslink_word(HANDLE event, HANDLE process) {
  HANDLE both[] = {event, process};
  WaitForMultipleObjects(2, both, FALSE, 120000);
}
static int doslink_programs(void) {
  char run[32];
  snprintf(run, sizeof run, "%lu", GetCurrentProcessId());
  require(SetEnvironmentVariableA("NP_PROGRAM_RUN", run), "name the run");
  int bad = program_end(program_start("write"), "write");
  bad += program_end(program_start("append"), "append");
  HANDLE held = doslink_event("held"), asked = doslink_event("asked"), leave = doslink_event("leave"), gone = doslink_event("gone");
  HANDLE first = program_start("hold");
  doslink_word(held, first);
  HANDLE second = program_start("refused");
  doslink_word(asked, second);
  SetEvent(leave);
  bad += program_end(first, "hold");
  SetEvent(gone);
  bad += program_end(second, "refused");
  bad += program_end(program_start("switch"), "switch");
  CloseHandle(held); CloseHandle(asked); CloseHandle(leave); CloseHandle(gone);
  printf("DOSLINK in five starts of the program: %s\n", bad ? "WRONG" : "ABC kept, D only behind it");
  return !!bad;
}

/* One model of every family, saved in one start of the program and opened by its file in the next. */
static const struct { const char *family, *model; } reopen_families[] = {
  {"Classic","45"}, {"Woodstock","25"}, {"Topcat","97"}, {"Hawkeye","67"}, {"Spice","34c"}, {"Clyde","19c"},
  {"Voyager","15c"}, {"Coconut","41cx"}, {"Cricket","01"}, {"Kiss","10"}, {"Kangaroo","75c"}};
#define REOPEN_FAMILIES (sizeof reopen_families / sizeof reopen_families[0])
static void reopen_text(char *out, size_t size) {
  hp75_display_t d;
  snprintf(out, size, "%s", np_is_hp75(app) && capricorn_display(app->sim, &d) ? d.lcd : np_display_text(app));
}
static void reopen_key(HWND w, int key) {
  SendMessage(w, WM_CHAR, key, 1); program_ticks(4);
  SendMessage(w, WM_KEYUP, key, 1); program_ticks(10);
}
static int reopen_case(HWND w) {
  const char *model = strchr(program_step, ':') + 1;
  char path[MAX_PATH + 32], shown[128], saved[128] = "";
  require(!strcmp(app->kml->model, model), "the model of this step is open");
  snprintf(path, sizeof path, "%s\\%s.txt", program_folder, model);
  if (!strncmp(program_step, "open:", 5)) {
    reopen_text(shown, sizeof shown);
    FILE *f = fopen(path, "rb");
    require(f != NULL, "what the first start showed");
    saved[fread(saved, 1, sizeof saved - 1, f)] = 0;
    fclose(f);
    bool same = !strcmp(shown, saved);
    printf("%s HP-%s opened again: [%s]\n", same ? "ok  " : "FAIL", model, shown);
    if (!same) printf("     expected [%s]\n", saved);
    return !same;
  }
  program_ticks(60);
  reopen_text(shown, sizeof shown);
  if (!shown[strspn(shown, " ")]) { reopen_key(w, 27); reopen_text(shown, sizeof shown); }   /* off: ON */
  if (strstr(shown, "rror")) reopen_key(w, 8);   /* a new one's Pr Error takes the first key */
  for (const char *c = "789"; *c; c++) reopen_key(w, *c);
  program_ticks(20);
  reopen_text(shown, sizeof shown);
  char digits[8] = ""; size_t n = 0;
  for (const char *c = shown; *c && n < sizeof digits - 1; c++) if (*c >= '0' && *c <= '9') digits[n++] = *c;
  digits[n] = 0;
  if (!strstr(digits, "789")) { printf("FAIL HP-%s shows [%s], not the 789 typed\n", model, shown); return 1; }
  FILE *f = fopen(path, "wb");
  require(f && fwrite(shown, 1, strlen(shown), f) == strlen(shown) && !fclose(f), "note what is shown");
  program_save(model);
  return 0;
}
static int reopen_programs(void) {
  known_find_root();
  known_read_catalog();
  printf("%u entries in the list of calculators\n", known_calculators.count);
  require(known_calculators.count > 0, "THE LIST OF CALCULATORS IS EMPTY: no state could be opened by its file");
  char run[32];
  snprintf(run, sizeof run, "%lu", GetCurrentProcessId());
  require(SetEnvironmentVariableA("NP_PROGRAM_RUN", run), "name the run");
  int bad = 0;
  for (unsigned i = 0; i < known_calculators.count; i++) {   /* a family added later belongs in the table */
    bool named = false;
    for (unsigned k = 0; k < REOPEN_FAMILIES; k++) named |= !strcmp(known_calculators.item[i].family, reopen_families[k].family);
    if (!named) { printf("FAIL no model of the family %s of HP-%s is tested\n", known_calculators.item[i].family, known_calculators.item[i].id); bad++; }
  }
  for (unsigned k = 0; k < REOPEN_FAMILIES; k++) {
    const char *model = reopen_families[k].model;
    const np_known_calculator *item = np_known_find(&known_calculators, model);
    if (!item || strcmp(item->id, model) || strcmp(item->family, reopen_families[k].family)) {
      printf("FAIL HP-%s, for the family %s, is not in the list of calculators\n", model, reopen_families[k].family);
      bad++;
      continue;
    }
    char step[32];
    snprintf(step, sizeof step, "save:%s", model);
    int failed = program_end(program_start(step), step);
    if (!failed) { snprintf(step, sizeof step, "open:%s", model); failed = program_end(program_start(step), step); }
    bad += failed;
  }
  printf("%u families saved and opened again, %d wrong\n", (unsigned)REOPEN_FAMILIES, bad);
  return !!bad;
}

/* Settings > Reopen Last Calculator On Start, each start of the program a process of its own. A step says what the start must
   show and what is done then: MODEL,DISPLAY,KEYS,END,MESSAGES ("-": no calculator, any display, no keys). */
static int reopen_last_box(HWND w) {
  require(!app, "off: the window is empty");
  window_settings.flags |= NP_WS_EXIT_SAVE;
  SendMessage(w, WM_COMMAND, SETTINGS, 0);
  int id = 0;
  char label[80];
  for (int i = 10; i < 20 && !id; i++)
    if (GetDlgItemTextA(settings_window, i, label, sizeof label) && !strcmp(label, "Reopen Last Calculator On Start")) id = i;
  require(id && IsDlgButtonChecked(settings_window, id) == BST_UNCHECKED, "the check box, off");
  CheckDlgButton(settings_window, id, BST_CHECKED);
  RedrawWindow(settings_window, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
  save_screen("reopen-setting", settings_window, 0);
  SendMessage(settings_window, WM_COMMAND, IDOK, 0);
  np_window_settings saved;
  char path[4096];
  require(settings_file(path, sizeof path) && np_ws_read(path, &saved) == 1 && (saved.flags & NP_WS_REOPEN), "OK keeps it");
  SendMessage(w, WM_CLOSE, 0, 0);
  return 0;
}
static int reopen_last_case(HWND w) {
  char model[16], text[32], keys[16], end[16], path[4096], skin[4096], state[4096], last[64];
  int messages = 0;
  if (!strcmp(program_step, "box")) return reopen_last_box(w);
  require(sscanf(program_step, "%15[^,],%31[^,],%15[^,],%15[^,],%d", model, text, keys, end, &messages) == 5, "a step");
  require(settings_file(path, sizeof path) && np_ws_read(path, &window_settings) == 1, "the settings of this start");
  const char *is = app ? app->kml->model : "-";
  bool ok = !strcmp(is, model) && state_messages == messages;
  if (app) {
    close_run(50);
    if (*text != '-') ok = ok && shows(text);
    if (!strcmp(getenv("NP_PROGRAM_ARGUMENTS"), " ") && !getenv("NP_REOPEN_MOVED"))
      ok = ok && last_closed_read(last, skin, state) && same_path(skin, current_skin);
  }
  printf("%s start %s: HP-%s, %d message(s), %s; step %s\n", ok ? "ok  " : "FAIL", getenv("NP_PROGRAM_ARGUMENTS"), is, state_messages,
         current_skin, program_step);
  if (!ok) return 1;
  if (app && *text != '-') {
    InvalidateRect(w, NULL, FALSE);
    UpdateWindow(w);
    save_screen("reopened", w, 0);
  }
  for (const char *k = keys; *k && *k != '-'; k++) close_key(*k);
  if (!strcmp(end, "end")) {   /* Windows shuts down: no WM_CLOSE */
    SendMessage(w, WM_ENDSESSION, TRUE, 0);
    return 0;
  }
  if (!strcmp(end, "hold")) {
    SetEvent(doslink_event("held"));
    doslink_wait(doslink_event("leave"), "the window is asked to close");
  }
  if (!strncmp(end, "firmware", 8)) {
    const char *other = np_firmware_name(app, 1);
    require(other != NULL, "a second firmware");
    if (end[8]) require(!strcmp(np_firmware_current(app), other), "the other firmware is back");
    else {
      char name[256];
      snprintf(name, sizeof name, "%s", other);
      require(strcmp(np_firmware_current(app), name), "the first firmware runs");
      firmware_apply(w, name, false);
      close_run(50);
      close_key('5');
    }
  }
  if (!strcmp(end, "ask")) {   /* Auto Save On Exit is off */
    changes_answered = true;
    snprintf(export_path, sizeof export_path, "%s\\mine.nst", program_folder);
    SetTimer(NULL, 0, 30, close_question_timer);
    require(close_with(w, IDCANCEL) == 1 && IsWindow(w), "unsaved changes: the question, and Cancel stays");
    require(close_with(w, IDYES) == 1, "the question again, and Save");
  } else SendMessage(w, WM_CLOSE, 0, 0);
  require(!IsWindow(w), "the window closed");
  return 0;
}
static HANDLE reopen_last_start(const char *arguments, const char *step) {
  require(SetEnvironmentVariableA("NP_PROGRAM_ARGUMENTS", *arguments ? arguments : " "), "the command line");
  return program_start(step);
}
static int reopen_last_step(const char *arguments, const char *step) { return program_end(reopen_last_start(arguments, step), step); }
static void reopen_last_settings(unsigned flags) {
  char path[4096];
  np_window_settings s = np_ws_defaults();
  /* Always start a new calculator: that is for Choose Calculator, and this setting does not follow it. */
  s.flags = NP_WS_TITLE | NP_WS_MENU | NP_WS_KNOWN_FRESH | flags;
  require(settings_file(path, sizeof path) && np_ws_write(path, &s), "the settings");
}
static bool reopen_last_bytes(const char *path, const char *text, size_t size) {
  static char now[1 << 20];
  FILE *f = fopen(path, "rb");
  size_t n = f ? fread(now, 1, sizeof now, f) : 0;
  if (f) fclose(f);
  return f && n == size && !memcmp(now, text, n);
}
static int reopen_last_programs(void) {
  static char whole[1 << 20];
  char run[32], folder[MAX_PATH + 1], file[MAX_PATH + 16], argument[MAX_PATH + 32], model[64], skin[4096], state[4096], aside[4200], record[4096];
  snprintf(run, sizeof run, "%lu", GetCurrentProcessId());
  require(SetEnvironmentVariableA("NP_PROGRAM_RUN", run) && GetEnvironmentVariableA("APPDATA", folder, sizeof folder), "name the run");
  HANDLE held = doslink_event("held"), leave = doslink_event("leave"), first;
  int bad = 0;
  reopen_last_settings(NP_WS_EXIT_SAVE);
  bad += reopen_last_step("/model 35", "35,-,7,close,0");
  bad += reopen_last_step("", "-,-,-,close,0");   /* off: as before */
  bad += reopen_last_step("", "box");
  bad += reopen_last_step("", "35,7,8,close,0");
  bad += reopen_last_step("", "35,78,-,close,0");
  if (bad) { puts("FAIL the setting"); return 1; }
  require(last_closed_read(model, skin, state) && *state, "the state of the HP-35");
  snprintf(file, sizeof file, "%s\\file.nst", folder);
  snprintf(argument, sizeof argument, "\"%s\"", file);
  require(CopyFileA(state, file, TRUE), "a state file");
  /* two windows, closed one after the other */
  first = reopen_last_start("/model 25", "25,-,4,hold,0");
  doslink_word(held, first);
  bad += reopen_last_step("/model 35", "35,-,9,close,0");
  bad += reopen_last_step("", "35,9,-,close,0");
  SetEvent(leave);
  bad += program_end(first, "hold");
  bad += reopen_last_step("", "25,4,-,close,0");
  /* open in another window */
  ResetEvent(held); ResetEvent(leave);
  first = reopen_last_start("/model 25", "25,-,6,hold,0");
  doslink_word(held, first);
  bad += reopen_last_step("", "-,-,-,close,0");
  SetEvent(leave);
  bad += program_end(first, "hold");
  bad += reopen_last_step("", "25,6,-,close,0");
  /* a file, then the end of the Windows session */
  bad += reopen_last_step(argument, "35,78,-,close,0");
  bad += reopen_last_step("", "35,78,1,end,0");
  bad += reopen_last_step("", "35,781,-,close,0");
  /* without Auto Save On Exit */
  reopen_last_settings(NP_WS_REOPEN);
  bad += reopen_last_step("", "35,781,2,ask,0");
  require(last_closed_read(model, skin, state), "the last calculator");
  if (!strstr(state, "\\mine.nst")) { printf("FAIL saved as mine.nst, noted as %s\n", state); bad++; }
  bad += reopen_last_step("", "35,7812,-,close,0");
  bad += reopen_last_step("/model 25", "25,-,-,close,0");
  bad += reopen_last_step("", "25,-,-,close,0");   /* never saved, never used: a new one of the same model */
  reopen_last_settings(NP_WS_REOPEN | NP_WS_EXIT_SAVE);
  bad += reopen_last_step("/model 80-adaptive", "80,-,-,firmware,0");
  bad += reopen_last_step("", "80,-,-,firmware2,0");
  /* a file that is gone, in use or damaged */
  bad += reopen_last_step("/model 35", "35,-,5,close,0");
  require(last_closed_read(model, skin, state) && last_closed_path(record, sizeof record), "the state of the HP-35");
  snprintf(aside, sizeof aside, "%s.aside", state);
  require(MoveFileA(state, aside), "take the state away");
  bad += reopen_last_step("", "-,-,-,close,1");
  require(GetFileAttributesA(state) == INVALID_FILE_ATTRIBUTES && MoveFileA(aside, state), "the state is back");
  HANDLE lock = CreateFileA(state, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
  require(lock != INVALID_HANDLE_VALUE, "lock the state");
  bad += reopen_last_step("", "-,-,-,close,1");
  CloseHandle(lock);
  FILE *f = fopen(state, "rb");
  size_t size = f ? fread(whole, 1, sizeof whole, f) : 0;
  require(f && size > 100 && size < sizeof whole && !fclose(f), "read the state");
  for (int i = 0; i < 3; i++) {   /* empty, not a state, half of one */
    const char *text = i == 1 ? "no state" : whole;
    const size_t n = i == 1 ? 8 : i == 2 ? size / 2 : 0;
    require((f = fopen(state, "wb")) && fwrite(text, 1, n, f) == n && !fclose(f), "damage the state");
    bad += reopen_last_step("", "-,-,-,close,1");
    if (!reopen_last_bytes(state, text, n)) { printf("FAIL the damaged file %d was changed\n", i); bad++; }
  }
  require((f = fopen(state, "wb")) && fwrite(whole, 1, size, f) == size && !fclose(f), "the whole state again");
  bad += reopen_last_step("", "35,5,-,close,0");
  /* File > New Window stays empty */
  SetEnvironmentVariableA(NEW_WINDOW_MARK, "1");
  bad += reopen_last_step("", "-,-,-,close,0");
  SetEnvironmentVariableA(NEW_WINDOW_MARK, NULL);
  /* the program was moved to another folder */
  require(last_closed_read(model, skin, state) && (f = fopen(record, "wb")), "the last calculator");
  fprintf(f, "35\nC:\\gone\\35.kml\n%s\n", state);
  fclose(f);
  SetEnvironmentVariableA("NP_REOPEN_MOVED", "1");
  bad += reopen_last_step("", "35,5,-,close,0");
  CloseHandle(held); CloseHandle(leave);
  printf("%s Reopen Last Calculator On Start\n", bad ? "FAIL" : "PASS");
  return !!bad;
}
static const struct review_case {
  const char *name;
  const wchar_t *arguments;
  int (*run)(HWND);
} cases[] = {
  {"close-drafts",L"build/all-calculators/65-adaptive/65.kml",close_drafts},
  {"firmware-draft-80",L"build/all-calculators/80-adaptive/80.kml",firmware_draft_80},
  {"board-drafts",L"build/all-calculators/25-adaptive/25.kml",board_drafts},
  {"debugger-draft",L"build/all-calculators/41cx-adaptive/41cx.kml",debugger_draft},
  {"tool-drafts",L"build/all-calculators/41cx-adaptive/41cx.kml",tool_drafts},
  {"follow-windows",L"build/all-calculators/15c-adaptive/15c.kml",follow_windows},
  {"view-menu-15c",L"build/all-calculators/15c-adaptive/15c.kml",view_menu_shot},
  {"menu-letters",L"build/all-calculators/15c-adaptive/15c.kml",menu_letters},
  {"zoom-menu-15c",L"build/all-calculators/15c-adaptive/15c.kml",zoom_menu_case},
  {"orientation-lock-25",L"build/all-calculators/25-adaptive/25.kml",orientation_lock_case},
  {"orientation-lock-15c",L"build/all-calculators/15c-adaptive/15c.kml",orientation_lock_case},
  {"orientation-memory-25",L"build/all-calculators/25-adaptive/25.kml",orientation_memory_case},
  {"rotate-maximized-25",L"build/all-calculators/25-adaptive/25.kml",rotate_maximized_case},
  {"rotate-maximized-15c",L"build/all-calculators/15c-adaptive/15c.kml",rotate_maximized_case},
  {"menu-start",L"",menu_start_case},
  {"menu-list",L"",menu_list_case},
  {"menu-list-mouse",L"",menu_list_case},
  {"menu-list-slow",L"",menu_list_case},
  {"menu-list-slow-mouse",L"",menu_list_case},
  {"menu-firmware",L"build/all-calculators/15c-adaptive/15c.kml",menu_firmware_case},
  {"firmware-click",L"build/all-calculators/15c-adaptive/15c.kml",firmware_click_case},
  {"firmware-click-mouse",L"build/all-calculators/15c-adaptive/15c.kml",firmware_click_case},
  {"firmware-click-right",L"build/all-calculators/15c-adaptive/15c.kml",firmware_click_case},
  {"menu-delivery-25",L"build/all-calculators/25-adaptive/25.kml",menu_delivery_case},
  {"menu-delivery-41cx",L"build/all-calculators/41cx-adaptive/41cx.kml",menu_delivery_case},
  {"menu-delivery-75c",L"build/all-calculators/75c-adaptive/75c.kml",menu_delivery_case},
  {"menu-delivery-97",L"build/all-calculators/97-adaptive/97.kml",menu_delivery_case},
  {"startup-responsive",L"",startup_responsive_case},
  {"compact-15c",L"build/all-calculators/15c-adaptive/15c.kml",compact_case},
  {"compact-41cx",L"build/all-calculators/41cx-adaptive/41cx.kml",compact_case},
  {"compact-97",L"build/all-calculators/97-adaptive/97.kml",compact_case},
  {"compact-bitmap-35",L"build/all-calculators/35/35.kml",compact_case},
  {"tools-41cx",L"build/all-calculators/41cx-adaptive/41cx.kml",tools_case},
  {"file-menu-41cx",L"build/all-calculators/41cx-adaptive/41cx.kml",file_menu_41},
  {"tools-15c",L"build/all-calculators/15c-adaptive/15c.kml",tools_case},
  {"tools-67",L"build/all-calculators/67-adaptive/67.kml",tools_case},
  {"tools-97",L"build/all-calculators/97-adaptive/97.kml",tools_case},
  {"tools-75c",L"build/all-calculators/75c-adaptive/75c.kml",tools_case},
  {"doslink-75c",L"build/all-calculators/75c-adaptive/75c.kml",doslink_case},
  {"reopen-families",L"",reopen_case},
  {"reopen-last",L"",reopen_last_case},
  {"recent-calculators",L"build/all-calculators/35/35.kml",recent_case},
  {"keymap-15c",L"build/all-calculators/15c-adaptive/15c.kml",keymap_case},
  {"keymap-41cx",L"build/all-calculators/41cx-adaptive/41cx.kml",keymap_case},
  {"keymap-25",L"build/all-calculators/25-adaptive/25.kml",keymap_case},
  {"keymap-bitmap-35",L"build/all-calculators/35/35.kml",keymap_case},
  {"realtime-menu",L"build/all-calculators/41cx-adaptive/41cx.kml",realtime_menu},
  {"stack-labels-10",L"build/all-calculators/10-adaptive/10.kml",stack_labels_case},
  {"stack-labels-80",L"build/all-calculators/80-adaptive/80.kml",stack_labels_case},
  {"registers-92",L"build/all-calculators/92-adaptive/92.kml",registers_92_case},
  {"register-draft-15c",L"build/all-calculators/15c-adaptive/15c.kml",register_draft_15c},
  {"registers-15c-complex",L"build/all-calculators/15c-adaptive/15c.kml",registers_15c_complex_case},
  {"register-width-16c",L"build/all-calculators/16c-adaptive/16c.kml",register_width},
  {"register-width-15c",L"build/all-calculators/15c-adaptive/15c.kml",register_width},
  {"register-edit-15c",L"build/all-calculators/15c-adaptive/15c.kml",register_edit},
  {"windows-fit-67",L"build/all-calculators/67-adaptive/67.kml",windows_fit_case},
  {"settings-fits-15c",L"build/all-calculators/15c-adaptive/15c.kml",settings_fits_case},
  {"stack-edit-mode-15c",L"build/all-calculators/15c-adaptive/15c.kml",stack_edit_mode_case},
  {"matrices-15c",L"build/all-calculators/15c-adaptive/15c.kml",matrices_case},
  {"timer-55",L"build/all-calculators/55-adaptive/55.kml",timer_55_case},
  {"nut-ram-15c",L"build/all-calculators/15c-adaptive/15c.kml",nut_ram_15c},
  {"nut-ram-15c-labels",L"build/all-calculators/15c-adaptive/15c.kml",nut_ram_15c_labels},
  {"nut-ram-41cx",L"build/all-calculators/41cx-adaptive/41cx.kml",nut_ram_41},
  {"nut-ram-12c",L"build/all-calculators/12c-adaptive/12c.kml",nut_ram_12c},
  {"nut-ram-16c",L"build/all-calculators/16c-adaptive/16c.kml",nut_ram_16c},
  {"maximize-proportions",L"build/all-calculators/91-adaptive/91.kml",maximize_proportions},
  {"program-41", L"build/all-calculators/41cv/41cv.kml", program_catalog_rows},
  {"progmem-layout-41", L"build/all-calculators/41cv/41cv.kml", program_memory_layout},
  {"program-95c", L"build/all-calculators/95c-adaptive/95c.kml", program_catalog_rows},
  {"program-question-41",L"build/all-calculators/41cx-adaptive/41cx.kml",calculator_closed_by_question},
  {"live-registers-25",L"build/all-calculators/25/25.kml",live_registers_keys},
  {"file-names-41",L"build/all-calculators/41cx-adaptive/41cx.kml",any_file_name},
  {"recent-windows",L"build/all-calculators/25/25.kml",recent_windows},
  {"calculator-question-41",L"build/all-calculators/41cx-adaptive/41cx.kml",calculator_question},
  {"program-load-25",L"build/all-calculators/25/25.kml",program_memory_changed},
  {"program-restore-25",L"build/all-calculators/25/25.kml",program_memory_changed},
  {"program-card-67",L"build/all-calculators/67-adaptive/67.kml",program_memory_card},
  {"program-text",L"build/all-calculators/25/25.kml",program_memory_text},
  {"program-formats",L"build/all-calculators/15c/15c.kml",program_memory_formats},
  {"program-16c",L"build/all-calculators/16c-adaptive/16c.kml",program_memory_16c},
  {"program-windows-41",L"build/all-calculators/41cx-adaptive/41cx.kml",program_windows_case},
  {"program-windows-65",L"build/all-calculators/65-adaptive/65.kml",program_windows_case},
  {"program-windows-67",L"build/all-calculators/67-adaptive/67.kml",program_windows_case},
  {"program-windows-95c",L"build/all-calculators/95c-adaptive/95c.kml",program_windows_case},
  {"checkpoint",L"build/all-calculators/35/35.kml",cancelled_resume},
  {"lost-key-25",L"build/all-calculators/25/25.kml",lost_key},
  {"paste-repeat",L"build/all-calculators/35/35.kml",paste_repeat},
  {"console",L"build/all-calculators/35/35.kml /console",console_start},
  {"state-other-35",L"build/all-calculators/35-adaptive/35.kml",state_other},
  {"recent-resume",L"build/all-calculators/35-adaptive/35.kml",recent_resume},
  {"fresh-start",L"build/all-calculators/35-adaptive/35.kml",fresh_start},
  {"state-replaced",L"build/all-calculators/35-adaptive/35.kml",state_replaced},
  {"state-front-25",L"build/all-calculators/25/25.kml",state_front},
  {"autosave-files",L"build/all-calculators/25-adaptive/25.kml",autosave_files},
  {"state-dump-41",L"build/all-calculators/41cv/41cv.kml",state_dump},
  {"startup-off",L"build/np-start-off.nst /program build/np-start-off.txt",startup_keys},
  {"startup-error",L"build/np-start-error.nst /program build/np-start-error.txt",startup_keys},
  {"state-argument",L"build/np-review-argument.nst",state_argument},
  {"module-resume",L"build/all-calculators/41cv/41cv.kml",module_resume},
  {"back-window",L"build/all-calculators/15c-adaptive/15c.kml",back_window_case},
  {"back-collector",L"build/all-calculators/15c-adaptive/15c.kml",back_collector_case},
  {"modules-choose",L"build/all-calculators/41cv/41cv.kml",modules_choose},
  {"wand",L"build/all-calculators/41cx-adaptive/41cx.kml",wand_case},
  {"blank-card",L"build/all-calculators/65/65.kml",blank_card},
  {"read-card-41",L"build/all-calculators/41cx/41cx.kml",read_card_41},
  {"modules-open",L"build/all-calculators/41cv-adaptive/41cv.kml",modules_open},
  {"paper-kept",L"build/all-calculators/41cv/41cv.kml",paper_kept},
  {"paper-question-97",L"build/all-calculators/97/97.kml",paper_question},
  {"close-question-25",L"build/all-calculators/25/25.kml",close_question},
  {"change-question-25",L"build/all-calculators/25/25.kml",change_question},
  {"running-change-41",L"build/all-calculators/41cv/41cv.kml",running_change},
  {"defaults",L"build/all-calculators/25/25.kml",defaults},
  {"close-dont-save-25",L"build/all-calculators/25/25.kml",close_question},
  {"close-exit-save-25",L"build/all-calculators/25/25.kml",close_question},
  {"paper-folder-97",L"build/all-calculators/97/97.kml",paper_folder},
  {"module-browser",L"build/all-calculators/41cv/41cv.kml",module_browser_case},
  {"module-rom",L"build/all-calculators/41cv/41cv.kml",module_rom_case},
  {"printer-mode-97",L"build/all-calculators/97/97.kml",printer_mode_item},
  {"printer-mode-41",L"build/all-calculators/41cv/41cv.kml",printer_mode_item},
  {"paper-text-97",L"build/all-calculators/97/97.kml",paper_text_case},
  {"paper-text-10",L"build/all-calculators/10-adaptive/10.kml",paper_text_case},
  {"paper-text-41",L"build/all-calculators/41cv/41cv.kml",paper_text_case},
  {"bitmap-rotate",L"build/all-calculators/35/35.kml",bitmap_rotate},
  {"named-variant",L"/model 35-v2",named_variant},
  {"settings-size",L"build/all-calculators/35-adaptive/35.kml",settings_size},
  {"blue-print-settings-97",L"build/all-calculators/97-adaptive/97.kml",blue_print_settings},
  {"drag-snap-adaptive",L"build/all-calculators/35-adaptive/35.kml",drag_snap},
  {"drag-snap-bitmap",L"build/all-calculators/35/35.kml",drag_snap},
  {"turbo-repress",L"build/all-calculators/35/35.kml",turbo_repress},
  {"paper-wheel",L"build/all-calculators/97/97.kml",paper_wheel},
  {"overlay-board-41",L"build/all-calculators/41cv-adaptive/41cv.kml",overlay_board},
};
static const struct review_case *selected;

static BOOL audit_dispatch(MSG *msg, HWND filter, UINT first, UINT last) {
  /* At the first GetMessage, WinMain has finished opening the calculator. */
  HWND w = FindWindowA("NonpareilNative", NULL);
  if (shown_at) loop_after_show = GetTickCount64() - shown_at;
  /* The catalog is read on its own thread at startup; the cases begin with it listed, as they did when
     the read came first. */
  if (strncmp(scenario, "menu-", 5) || !strcmp(scenario, "menu-letters") || !strncmp(scenario, "menu-delivery", 13)) { known_refresh(); rebuild_recent_menu(w); }
  require(w && GetWindowThreadProcessId(w,NULL) == GetCurrentThreadId() && (app || selected->run == menu_start_case || selected->run == menu_list_case || !strcmp(scenario,"startup-responsive") || !strcmp(scenario,"state-argument") || !strcmp(scenario,"reopen-last")), "own main window opened");
  /* The cases were written with these two off; "defaults" has what holds without a setting. */
  if (strcmp(scenario, "defaults")) { window_settings.flags &= ~NP_WS_EXIT_SAVE; keep_proportions = false; }
  result = selected->run(w);
  DestroyWindow(w);
  msg->wParam = result;
  return FALSE;
}

int main(int argc, char **argv) {
  if (argc==3 && (!strcmp(argv[1],"doslink-75c") || !strcmp(argv[1],"reopen-families") || !strcmp(argv[1],"reopen-last"))) program_step = argv[2];
  for (size_t i=0; (argc==2 || program_step) && i<sizeof cases/sizeof cases[0]; i++)
    if (!strcmp(argv[1],cases[i].name)) selected = &cases[i];
  if (!selected) {
    fputs("Supply one review case. Available cases:\n",stderr);
    for (size_t i=0; i<sizeof cases/sizeof cases[0]; i++) fprintf(stderr,"  %s\n",cases[i].name);
    return 2;
  }
  scenario = selected->name;
  swprintf(command_line, sizeof command_line / sizeof *command_line,L"audit.exe %ls",selected->arguments);
  char name[96], scratch[MAX_PATH+1] = {0};
  /* Cases run beside each other in Wine prefixes of their own can have the same process number and clock. */
  if (program_step) {   /* one of several programs on the files of the case that started it */
    require(GetEnvironmentVariableA("NP_PROGRAM_RUN",name,sizeof name) && GetEnvironmentVariableA("APPDATA",program_folder,sizeof program_folder),
            "started by the case itself");
    const char *model = strchr(program_step,':');
    if (!strcmp(scenario,"reopen-last"))
      swprintf(command_line, sizeof command_line / sizeof *command_line,L"audit.exe %hs",getenv("NP_PROGRAM_ARGUMENTS"));
    else if (model)
      swprintf(command_line, sizeof command_line / sizeof *command_line,
               strncmp(program_step,"open:",5) ? L"audit.exe /model %hs%hs" : L"audit.exe \"%hs\\%hs.nst\"",
               strncmp(program_step,"open:",5) ? "" : program_folder, model+1);
    else if (strcmp(program_step,"write"))
      swprintf(command_line, sizeof command_line / sizeof *command_line,L"audit.exe \"%hs\\%hs.nst\"",program_folder,
               !strcmp(program_step,"append") || !strcmp(program_step,"refused") ? "ab" : "abc");
  } else for (unsigned attempt = 0; ; attempt++) {
    snprintf(name,sizeof name,"build\\np-win32-review-%lu-%llu-%u", GetCurrentProcessId(),
             (unsigned long long)GetTickCount64(), attempt);
    DWORD length = GetFullPathNameA(name,MAX_PATH,scratch,NULL);
    require(length && length < MAX_PATH, "name of the scratch directory");
    if (CreateDirectoryA(scratch,NULL)) break;
    require(GetLastError() == ERROR_ALREADY_EXISTS && attempt < 1000, "create scratch directory");
  }
  scratch[strlen(scratch)+1] = 0; /* the cleanup below reads a double-NUL terminated list */
  require(program_step || (SetEnvironmentVariableA("APPDATA",scratch) && SetEnvironmentVariableA("LOCALAPPDATA",scratch)
          && SetEnvironmentVariableA("TMP",scratch) && SetEnvironmentVariableA("TEMP",scratch)), "isolate files");
  snprintf(name,sizeof name,"NpReview-%lu",GetCurrentProcessId());
  HWINSTA station = CreateWindowStationA(NULL,0,WINSTA_ALL_ACCESS,NULL);
  require(station && SetProcessWindowStation(station), "private window station");
  HDESK desktop = CreateDesktopA(name,NULL,NULL,0,GENERIC_ALL,NULL);
  require(desktop && SetThreadDesktop(desktop), "private desktop");
  if (selected->run == startup_keys) startup_state(!strcmp(scenario, "startup-off") ? "build/np-start-off.nst" : "build/np-start-error.nst");
  if (!strcmp(scenario,"state-argument")) state_of_a_25("build/np-review-argument.nst");
  /* A start with a state file finds the calculator in the list. A case that is missing from prepared_tree_case
     has an empty list, or one without the model, and must say so rather than look like a refused file. */
  wchar_t *state = wcsstr(command_line,L".nst");
  if (state) {
    char path[MAX_PATH+16];
    wchar_t *start = wcschr(command_line,L' ')+1;
    if (*start == L'"') start++;
    snprintf(path,sizeof path,"%.*ls",(int)(state+4-start),start);
    known_find_root();
    known_read_catalog();
    require(known_calculators.count > 0, "THE LIST OF CALCULATORS IS EMPTY: add this case to prepared_tree_case");
    require(state_calculator(path) != NULL, "the list of calculators lacks the model of this state: add this case to prepared_tree_case");
  }
  if (selected->run == doslink_case && !program_step) result = doslink_programs();
  else if (selected->run == reopen_case && !program_step) result = reopen_programs();
  else if (selected->run == reopen_last_case && !program_step) result = reopen_last_programs();
  else {
    if (selected->run == menu_start_case || selected->run == menu_list_case || selected->run == menu_firmware_case) {
      if (selected->run == menu_list_case) reads_hold_from = 1500;   /* nearly all of the catalog is read by then */
      reads_gate = CreateEventA(NULL, TRUE, selected->run == menu_firmware_case, NULL);
      require(reads_gate && file_reads_begin() >= 6, "the file system is watched");
    }
    audit_application_main(GetModuleHandle(NULL),NULL,NULL,SW_SHOWNORMAL);
  }
  if (program_step) return result;
  if (selected->run == startup_keys) {
    DeleteFileA(!strcmp(scenario, "startup-off") ? "build/np-start-off.nst" : "build/np-start-error.nst");
    DeleteFileA(startup_listing_path);
  }
  if (!strcmp(scenario,"state-argument")) DeleteFileA("build/np-review-argument.nst");
  SHFILEOPSTRUCTA cleanup = {0};
  cleanup.wFunc = FO_DELETE;
  cleanup.pFrom = scratch; /* owned, absolute, double-NUL terminated */
  cleanup.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
  require(!SHFileOperationA(&cleanup) && !cleanup.fAnyOperationsAborted,"remove test files");
  return result;
}
