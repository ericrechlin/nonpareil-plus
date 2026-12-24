/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdlib.h>
#include <string.h>
extern unsigned lodepng_crc32(const unsigned char *,size_t);
#define CHECK(x) do {if(!(x)){fprintf(stderr,"skin preflight line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void be32(unsigned char *p,unsigned n){p[0]=n>>24;p[1]=n>>16;p[2]=n>>8;p[3]=n;}
/* Header-only fixtures deliberately cannot decode: preflight must inspect
   metadata without allocating pixels. Full trial-open remains mandatory. */
static void png(const char *path,unsigned width,unsigned height,bool crc_valid){
 unsigned char h[33]={137,80,78,71,13,10,26,10,0,0,0,13,'I','H','D','R'};
 be32(h+16,width);be32(h+20,height);h[24]=8;h[25]=6;
 be32(h+29,lodepng_crc32(h+12,17)^(crc_valid?0:1));
 FILE *f=fopen(path,"wb");CHECK(f);CHECK(fwrite(h,1,sizeof h,f)==sizeof h);CHECK(!fclose(f));
}
static unsigned digit_dimension=1;
static void kml(const char *global,const char *extra){
 FILE *f=fopen("preflight-test.kml","wb");CHECK(f);
 CHECK(fprintf(f,"global model \"15c\" %s end\n"
  "display size 16 16 digits 1 size %u %u end segments image \"preflight-tiny.png\" end end\n%s\n",global,digit_dimension,digit_dimension,extra)>0);
 CHECK(!fclose(f));
}
/* A dot matrix display (the HP-75C's, as the Photo pac's 75C face declares
   it): no digit cells and no segment chart. */
static void matrix_kml(unsigned cols,unsigned rows,unsigned width,unsigned height){
 FILE *f=fopen("preflight-test.kml","wb");CHECK(f);
 CHECK(fprintf(f,"global model \"15c\" image \"preflight-tiny.png\" end\n"
  "display offset 0 0 size 16 16 transparent matrix %u %u size %u %u\n"
  " annunciators image \"preflight-tiny.png\" annunciator 1 size 4 4 offset 0 8 end end\nend\n",
  cols,rows,width,height)>0);
 CHECK(!fclose(f));
}
static void check(bool expected){
 np_skin_info info;memset(&info,0xaa,sizeof info);char error[256];
 bool ok=np_skin_preflight("preflight-test.kml",&info,error,sizeof error);
 if(ok!=expected)fprintf(stderr,"preflight: %s\n",error);
 CHECK(ok==expected);
 if(ok){CHECK(!strcmp(info.model,"15c"));CHECK(info.decoded_bytes>0);CHECK(!*error);}
 else{CHECK(!*info.model);CHECK(info.decoded_bytes==0);CHECK(*error);}
}
static void rejected_command(const char *body,const char *expected){
 kml("image \"preflight-tiny.png\"",body);
 np_skin_info info;memset(&info,0xaa,sizeof info);char error[256];
 CHECK(!np_skin_preflight("preflight-test.kml",&info,error,sizeof error));
 if(strcmp(error,expected))fprintf(stderr,"expected [%s], got [%s]\n",expected,error);
 CHECK(!strcmp(error,expected));CHECK(!info.model[0] && !info.decoded_bytes);
 char guard[3]={'A','B','C'};
 CHECK(!np_skin_preflight("preflight-test.kml",NULL,guard+1,1));
 CHECK(guard[0]=='A' && guard[1]==0 && guard[2]=='C');
 CHECK(!np_skin_preflight("preflight-test.kml",NULL,NULL,0));
}
int main(int argc,char **argv){
 const char nul_model[]="global model \"\0\" end\n";
 const char nul_image[]="global model \"15c\" image \"safe\0../unsafe.png\" end\n";
 FILE *f=fopen("preflight-test.kml","wb");CHECK(f);
 CHECK(fwrite(nul_model,1,sizeof nul_model-1,f)==sizeof nul_model-1);CHECK(!fclose(f));check(false);
 f=fopen("preflight-test.kml","wb");CHECK(f);
 CHECK(fwrite(nul_image,1,sizeof nul_image-1,f)==sizeof nul_image-1);CHECK(!fclose(f));check(false);
 png("preflight-tiny.png",16,16,true);
 const char *commands[]={"press 1","release 1","setflag 1","resetflag 1","menuitem 1","ifflag 1 map 0 1 else map 0 2 end"};
 const char *names[]={"press","release","setflag","resetflag","menuitem","ifflag"};
 for(unsigned i=0;i<sizeof commands/sizeof *commands;i++){
  char body[512],expected[128];
  snprintf(expected,sizeof expected,"Unsupported KML command '%s' in scancode 113.",names[i]);
  snprintf(body,sizeof body,"scancode \"q\" %s end",commands[i]);rejected_command(body,expected);
  snprintf(body,sizeof body,"scancode \"q\" ifpressed 987 ifpressed 0 %s end else map 0 1 end end",commands[i]);rejected_command(body,expected);
  snprintf(body,sizeof body,"scancode \"q\" ifpressed 987 map 0 1 else ifpressed 0 map 0 1 else %s end end end",commands[i]);rejected_command(body,expected);
 }
 rejected_command("scancode \"q\" PrEsS 1 end","Unsupported KML command 'press' in scancode 113.");
 rejected_command("button 7 ondown map 0 1 end end","Unsupported KML hook 'ondown' in button 7.");
 rejected_command("button 9 onup ifpressed 1 map 0 1 else map 0 2 end end end","Unsupported KML hook 'onup' in button 9.");
 kml("image \"preflight-tiny.png\" title \"press release ifflag ondown\" overlay default image \"preflight-tiny.png\" transparency 128",
      "# press 1; onup; setflag 9\nbutton 1 virtual nohold end\nscancode \"q\" ifpressed 987 map 0 1 else ifpressed 0 map \"q\" 1 else map 0 1 end end end");check(true);

 kml("IMAGE\"preflight-tiny.png\"", "# image \"../ignored.png\"\n");check(true);
 kml("BiTmAp\"preflight-tiny.png\"", "");check(true);
 const char *bad[]={"image\"../x.png\"","bitmap\"x/y.png\"","IMAGE\"x\\y.png\"",
 "image\"C:x.png\"","image\"..\"","image\".\"","image\"\"","image\"absent.png\""};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){kml(bad[i],"");check(false);}
 kml("image \"preflight-tiny.png\"","button 1 image\"../x.png\" end");check(false);
 kml("image \"preflight-tiny.png\"","annunciators bitmap\"../x.png\" end");check(false);
 kml("image \"preflight-tiny.png\"","switch 0 position 0 image\"../x.png\" end end");check(false);
 matrix_kml(8,2,16,8);check(true);
 matrix_kml(8,0,16,8);check(false);
 matrix_kml(8,2,0,8);check(false);
 matrix_kml(2000,2,16,8);check(false);
 png("preflight-large.png",512,512,true);
 char switches[4096]={0};
 for(unsigned i=0;i<KML_MAX_SWITCH;i++){
  char line[64];snprintf(line,sizeof line,"switch %u\n",i);strcat(switches,line);
  for(unsigned j=0;j<KML_MAX_SWITCH_POSITION;j++){
   snprintf(line,sizeof line,"position %u image \"preflight-large.png\" end\n",j);strcat(switches,line);
  }
  strcat(switches,"end\n");
 }
 kml("image \"preflight-tiny.png\"",switches);check(false);
 /* This canvas fits with point masks alone, but not the worst-case 17
    additional coverage planes at maximum digit dimensions. */
 png("preflight-large.png",1500,1500,true);
 kml("image \"preflight-large.png\"","");check(true);
 digit_dimension=512;kml("image \"preflight-large.png\"","");check(false);
 digit_dimension=1;
 png("preflight-large.png",4097,1,true);kml("image\"preflight-large.png\"","");check(false);
 png("preflight-large.png",1,1,false);check(false);
 png("preflight-large.png",0,1,true);check(false);
 png("preflight-large.png",1,1,true);check(true);
 char error[2]={'X','Y'};np_skin_info info;
 CHECK(!np_skin_preflight(NULL,&info,error,1));CHECK(error[0]==0 && error[1]=='Y');
 CHECK(!np_skin_preflight(NULL,NULL,error,0));CHECK(error[1]=='Y');
 CHECK(!np_skin_preflight(NULL,NULL,NULL,0));
 for(int i=1;i<argc;i++){
  char message[256];bool ok=np_skin_preflight(argv[i],&info,message,sizeof message);
  if(!ok)fprintf(stderr,"%s: %s\n",argv[i],message);
  CHECK(ok);
  printf("preflight %s: %llu budget bytes\n",info.model,(unsigned long long)info.decoded_bytes);
 }
 remove("preflight-test.kml");remove("preflight-tiny.png");remove("preflight-large.png");
 puts("Skin preflight PASS");return 0;
}
