/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "win32_settings.h"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
int main(void) {
 char folder[]="/tmp/np-scaling-settings-XXXXXX";assert(mkdtemp(folder));
 char path[256];snprintf(path,sizeof path,"%s/settings.bin",folder);
 np_window_settings s=np_ws_defaults(),read=s;
 assert(s.version==2&&s.scaling==NP_WS_LANCZOS&&np_ws_valid(&s));
 for(unsigned i=NP_WS_LANCZOS;i<=NP_WS_NEAREST;i++) {
  s.scaling=i;assert(np_ws_write(path,&s));assert(np_ws_read(path,&read)==1&&read.scaling==i);
 }
 np_window_settings before=read;s.scaling=3;assert(!np_ws_write(path,&s));
 assert(np_ws_read(path,&read)==1&&!memcmp(&before,&read,sizeof read));
 /* The HP printer font is the default, and only an
    explicit Dot matrix is a stored choice (NP_WS_PAPER_DOTS). */
 assert(np_ws_paper_font(np_ws_defaults().flags));
 s=np_ws_defaults();assert(np_ws_write(path,&s)&&np_ws_read(path,&read)==1&&np_ws_paper_font(read.flags));
 s.flags|=NP_WS_PAPER_DOTS;assert(np_ws_write(path,&s)&&np_ws_read(path,&read)==1&&!np_ws_paper_font(read.flags));
 s.flags&=~NP_WS_PAPER_DOTS;assert(np_ws_write(path,&s)&&np_ws_read(path,&read)==1&&np_ws_paper_font(read.flags));
 /* The unused bits 128 and 8192 are not valid settings. */
 s=np_ws_defaults();s.flags|=128u;s.checksum=np_ws_checksum(&s);assert(!np_ws_valid(&s));
 s=np_ws_defaults();s.flags|=8192u;s.checksum=np_ws_checksum(&s);assert(!np_ws_valid(&s));
 /* The HP-41's thermal 82143A has its own paper style
    (NP_WS_PAPER_FONT_41), off by default and independent of the built-in
    printers' (NP_WS_PAPER_DOTS); a record from before it (the bit clear)
    loads with the font off on the HP-41. */
 s=np_ws_defaults();assert(!np_ws_paper_font_41(s.flags)&&np_ws_valid(&s));
 s.flags|=NP_WS_PAPER_FONT_41;assert(np_ws_write(path,&s)&&np_ws_read(path,&read)==1&&np_ws_paper_font_41(read.flags)&&np_ws_paper_font(read.flags));
 s.flags|=NP_WS_PAPER_DOTS;assert(np_ws_write(path,&s)&&np_ws_read(path,&read)==1&&np_ws_paper_font_41(read.flags)&&!np_ws_paper_font(read.flags));
 s.flags&=~NP_WS_PAPER_FONT_41;assert(np_ws_write(path,&s)&&np_ws_read(path,&read)==1&&!np_ws_paper_font_41(read.flags)&&!np_ws_paper_font(read.flags));
 assert(np_ws_write(path,&read));assert(np_ws_read(path,&s)==1&&!memcmp(&s,&read,sizeof s));
 np_window_settings bad=read;bad.checksum^=1;assert(np_write_file_atomic(path,&bad,sizeof bad));before=read;
 assert(np_ws_read(path,&read)==-1&&!memcmp(&before,&read,sizeof read));
 assert(np_ws_write(path,&before));FILE *f=fopen(path,"ab");assert(f);fputc(0,f);assert(!fclose(f));
 assert(np_ws_read(path,&read)==-1&&!memcmp(&before,&read,sizeof read));
 /* A five-word record from before the scaling setting is not read: the defaults stay. */
 uint32_t five[]={0x4e505753u,1,NP_WS_TOP|NP_WS_MENU,3,0};
 assert(np_write_file_atomic(path,five,sizeof five));assert(np_ws_read(path,&read)==-1);
 assert(!unlink(path)&&!rmdir(folder));
 puts("PASS Lanczos default, all scaling choices persisted, invalid choice rejected atomically, paper font the default and dot matrix only when chosen, unused bits refused, the HP-41's font choice its own and off by default, corrupt/trailing/short records refused");return 0;
}
