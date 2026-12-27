/* SPDX-License-Identifier: GPL-2.0-or-later
 * Standalone Windows test of the production header. Uses temporary windows
 * and folders. Link against nonpareil_core and the usual Win32 libraries. */
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
static unsigned calculator_number;   /* No calculator switches in this test. */
#include "win32_cards.h"
#define CHECK(x) do {if(!(x)){fprintf(stderr,"discovery line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void write_text(const char *path,const char *text) {
  FILE *f=fopen(path,"wb");CHECK(f);fputs(text,f);CHECK(!fclose(f));
}
static void pack(const char *root,int i) {
  char path[4096],text[512];
  snprintf(path,sizeof path,"%s\\pack%03d",root,i);CHECK(CreateDirectoryA(path,NULL));strcat(path,"\\manifest.xml");
  snprintf(text,sizeof text,"<library version='1'><pac id='p'/><card kind='hp67-xml'>"
    "<pac>p</pac><id>C%03d</id><title>Fixture</title><file>card.xml</file>"
    "<provenance>Test metadata only</provenance></card></library>",i);
  write_text(path,text);
}
static const char *first_card(unsigned slot) {return np_card_entry_at(np_cl.libraries[slot],0)->card;}
static void check_status_and_preview(void) {
  HWND window=CreateWindowW(L"STATIC",L"",WS_POPUP|WS_VISIBLE,0,0,400,100,
                            NULL,NULL,GetModuleHandleW(NULL),NULL);
  CHECK(window);
  np_cl.status=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,0,0,400,20,
                             window,NULL,GetModuleHandleW(NULL),NULL);
  CHECK(np_cl.status);
  np_cl_status("Shown above A\xe2\x80\x93" "E");
  WCHAR status[64];
  CHECK(GetWindowTextW(np_cl.status,status,ARRAYSIZE(status)) && !wcscmp(status,L"Shown above A\x2013" L"E"));
  HWND preview=CreateWindowW(L"STATIC",L"",WS_CHILD|WS_VISIBLE,0,20,400,80,
                             window,NULL,GetModuleHandleW(NULL),NULL);
  CHECK(preview && ValidateRect(preview,NULL));
  CHECK(!GetUpdateRect(preview,NULL,FALSE));
  np_cl_preview_proc(preview,WM_SIZE,SIZE_RESTORED,MAKELPARAM(400,80));
  RECT update;
  CHECK(GetUpdateRect(preview,&update,FALSE) && update.left==0 && update.top==0 &&
        update.right==400 && update.bottom==80);
  DestroyWindow(window);
  np_cl.status=NULL;
}

/* argv: [cards folder [card count [models.json]]] checks a real package first. */
int main(int argc,char **argv) {
  check_status_and_preview();
  if(argc>1) {np_cl_discover(argv[1],argc>3?argv[3]:NULL);CHECK(np_cl.count>0 && !np_cl.notes[0]);
    if(argc>2)CHECK(np_cl_card_count()==strtoul(argv[2],NULL,10));
    bool statistics=false;for(unsigned i=0;i<np_cl.count;i++)if(strstr(np_cl.paths[i],"stat"))statistics=true;
    CHECK(statistics);printf("real cards folder: %u collections, %zu cards\n",np_cl.count,np_cl_card_count());np_cl_close();
  }
  char temp[MAX_PATH],root[MAX_PATH],path[4096],inventory[4096];
  CHECK(GetTempPathA(sizeof temp,temp));CHECK(GetTempFileNameA(temp,"npc",0,root));
  CHECK(DeleteFileA(root));CHECK(CreateDirectoryA(root,NULL));
  /* Reverse creation order must not influence discovery. An unreadable manifest is named
   * and takes no slot; a folder without one is no collection and goes unmentioned. */
  const int L=NP_CL_LIBRARIES;
  for(int i=L-1;i>=0;i--)pack(root,i);
  snprintf(path,sizeof path,"%s\\bad01",root);CHECK(CreateDirectoryA(path,NULL));
  strcat(path,"\\manifest.xml");write_text(path,"not XML");
  snprintf(path,sizeof path,"%s\\bad02",root);CHECK(CreateDirectoryA(path,NULL));
  np_cl_discover(root,NULL);CHECK(np_cl.count==(unsigned)L);
  for(int i=0;i<L;i++){char expected[24];snprintf(expected,sizeof expected,"C%03d",i);CHECK(!strcmp(first_card(i),expected));}
  CHECK(strstr(np_cl.notes,"bad01 (manifest.xml can't be read)") && !strstr(np_cl.notes,"bad02"));
  np_card_library *first=np_cl.libraries[0];
  np_cl_discover(root,NULL);CHECK(np_cl.count==(unsigned)L && np_cl.libraries[0]==first);   /* open ones are skipped */
  np_cl_close();
  /* One collection over the limit: the bundled one (models.json) comes first, the last of the rest is named. */
  pack(root,L);
  char text[256],first_id[8],skipped[80];
  snprintf(inventory,sizeof inventory,"%s\\models.json",root);
  snprintf(text,sizeof text,"{\"models\":[{\"id\":\"65\"}],\"card_pacs\":{\"version\":1,\"collections\":[{\"id\":\"pack%03d\",\"cards\":[]}]}}",L-1);
  write_text(inventory,text);
  snprintf(first_id,sizeof first_id,"C%03d",L-1);snprintf(skipped,sizeof skipped,"pack%03d (over the limit of %d collections",L,L);
  np_cl_discover(root,inventory);CHECK(np_cl.count==(unsigned)L && !strcmp(first_card(0),first_id) && !strcmp(first_card(1),"C000"));
  CHECK(strstr(np_cl.notes,skipped) && strstr(np_cl.notes,"bad01"));
  np_cl_close();
  CHECK(DeleteFileA(inventory));
  for(int i=L;i>=0;i--){snprintf(path,sizeof path,"%s\\pack%03d\\manifest.xml",root,i);CHECK(DeleteFileA(path));*strrchr(path,'\\')=0;CHECK(RemoveDirectoryA(path));}
  snprintf(path,sizeof path,"%s\\bad01\\manifest.xml",root);CHECK(DeleteFileA(path));*strrchr(path,'\\')=0;CHECK(RemoveDirectoryA(path));
  snprintf(path,sizeof path,"%s\\bad02",root);CHECK(RemoveDirectoryA(path));
  CHECK(RemoveDirectoryA(root));np_cl_discover(root,NULL);CHECK(!np_cl.count && !np_cl.notes[0]);
  puts("Windows status and preview repaint, discovery collection limit, bundled first, over-limit and unreadable folders named, duplicates, cleanup PASS");
  return 0;
}
