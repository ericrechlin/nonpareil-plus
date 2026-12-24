/* SPDX-License-Identifier: GPL-2.0-or-later
 * Additional primary-manual output contracts, using stock key/card helpers.
 */
#define NP_STANDARD_IDENTITY_NO_MAIN
#include "standard_identity.c"
static unsigned split(char *s,char **values) {
 unsigned count=0;for(char *p=strtok(s,",");p;p=strtok(NULL,",")){CHECK(count<128);values[count++]=p;}return count;
}
static void start_key(np_app *a,char label) {
 CHECK(strchr("ABCDEabcde",label));if(label>='a'){key(a,!strcmp(a->kml->model,"67")?31:16);label-=32;}
 sim_key(a->sim,11+label-'A',true);sim_advance(a->sim,2000);sim_key(a->sim,11+label-'A',false);
}
static void observe(np_app *a,char label,char *display_csv,char *paper_csv,const char *path) {
 char *wanted[128],*printed[128];unsigned count=split(display_csv,wanted),pc=split(paper_csv,printed),seen=0;bool need_display=!a->printer_chip||!strcmp(paper_csv,"-");
 np_paper_clear(a);FILE *f=fopen(path,"w");CHECK(f);start_key(a,label);char text[128],previous[128]="";
 for(unsigned i=0;i<50000;i++){sim_advance(a->sim,1000);compact(a,text);if(strcmp(text,previous)){fprintf(f,"%u [%s]\n",i*1000,text);if(seen<count&&!strcmp(text,wanted[seen]))seen++;strcpy(previous,text);}}
 fclose(f);fprintf(stderr,"REVIEW %c: ordered display %u/%u; final [%s]\n",label,seen,count,text);
 if(need_display)CHECK(seen==count);
 if(a->printer_chip&&strcmp(paper_csv,"-"))paper(a,path,(const char **)printed,pc);
 else CHECK(a->paper_lines==0);
}
static void moon(np_app *a,bool burn,const char *path) {
 bool hp67=!strcmp(a->kml->model,"67");np_paper_clear(a);FILE *f=fopen(path,"w");CHECK(f);
 const char *initial[]={"-50.0500","60.","3.","2.","1.","0."};unsigned seen=0;bool fired=false,final=false;char text[128],previous[128]="";
 start_key(a,'A');
 for(unsigned i=0;i<150000;i++){
  sim_advance(a->sim,500);compact(a,text);
  if(strcmp(text,previous)){fprintf(f,"%u [%s]\n",i*500,text);if(seen<6&&!strcmp(text,initial[seen]))seen++;strcpy(previous,text);}
  if(burn&&!fired&&seen==6){key(a,hp67?63:-43);fired=true;}
  if(seen==6&&!strcmp(text,burn?"-85.":"-90.")){final=true;break;}
 }
 fclose(f);fprintf(stderr,"MOON published initial contract %u/6; controlled %s trajectory terminal [%s] %s\n",seen,burn?"first-burn5":"zero-burn",text,final?"PASS":"FAIL");
 CHECK(seen==6&&final&&(!burn||fired));CHECK(!a->paper_lines);key(a,hp67?84:51);
}
int main(int argc,char **argv) {
 CHECK(argc==7);np_app *a=np_open(argv[1]);CHECK(a);sim_advance(a->sim,100000);if(a->printer_chip)sim_set_switch(a->sim,1,0);
 for(int side=2;side<4;side++)if(strcmp(argv[side],"-")){unsigned before=a->card_completed;CHECK(np_card_insert(a,argv[side],false,true)&&completed(a,before));}
 if(!strcmp(argv[4],"moving-restart")) {
  CHECK(examples(a,argv[5],false));key(a,12);char file[4096];snprintf(file,sizeof file,"%s-data.xml",argv[6]);CHECK(access(file,F_OK)!=0);
  unsigned before=a->card_completed;CHECK(np_card_insert(a,NULL,true,false)&&completed(a,before));CHECK(a->card&&((crc_card_side_t*)a->card)->dirty&&np_card_save(a,file));np_close(a);
  a=np_open(argv[1]);CHECK(a);sim_advance(a->sim,100000);if(a->printer_chip)sim_set_switch(a->sim,1,0);
  for(int side=2;side<4;side++){before=a->card_completed;CHECK(np_card_insert(a,argv[side],false,true)&&completed(a,before));}
  before=a->card_completed;CHECK(np_card_insert(a,file,false,true)&&completed(a,before));
  for(const char *digit="225";*digit;digit++){np_key(a,*digit,true);sim_advance(a->sim,2000);np_key(a,*digit,false);sim_advance(a->sim,20000);}
  start_key(a,'A');bool count=false,average=false;char value[128];
  for(unsigned i=0;i<20000;i++){sim_advance(a->sim,1000);compact(a,value);if(!strcmp(value,"7.00"))count=true;if(!strcmp(value,"212.50"))average=true;}
  CHECK(count&&average);fprintf(stderr,"PASS fresh power-on program reload + ROM data-card read: timed7.00 then212.50\n");np_close(a);return 0;
 }
 if(!strcmp(argv[4],"moon")){moon(a,false,argv[5]);moon(a,true,argv[6]);np_close(a);return 0;}
 FILE *plan=fopen(argv[4],"r");CHECK(plan);char line[4096];unsigned sequence=0;
 while(fgets(line,sizeof line,plan)) {
  char command[32],arg1[2048],arg2[1024],arg3[1024];int fields=sscanf(line,"%31s %2047s %1023s %1023s",command,arg1,arg2,arg3);
  if(fields<=0||command[0]=='#')continue;
  if(!strcmp(command,"setup")){CHECK(fields==2&&examples(a,arg1,false));}
  else if(!strcmp(command,"observe")){CHECK(fields==4&&strlen(arg1)==1);char path[4096];snprintf(path,sizeof path,"%s-%u.txt",argv[5],sequence++);observe(a,arg1[0],arg2,arg3,path);}
  else if(!strcmp(command,"physical")) {
   CHECK(fields==2);bool hp67=!strcmp(a->kml->model,"67");
   if(!strcmp(arg1,"EXP")){if(hp67){key(a,32);key(a,52);}else key(a,33);}
   else if(!strcmp(arg1,"PI")){key(a,hp67?35:16);key(a,hp67?73:-24);}
   else if(!strcmp(arg1,"RND")){key(a,hp67?31:16);key(a,24);}
   else CHECK(false);
  }else if(!strcmp(command,"swap")){CHECK(fields==2);unsigned before=a->card_completed;CHECK(np_card_insert(a,arg1,false,true)&&completed(a,before));}
  else if(!strcmp(command,"no-paper")){CHECK(!a->paper_lines);}
  else CHECK(false);
 }
 CHECK(!ferror(plan));fclose(plan);np_close(a);puts("PASS published model-specific output plan");return 0;
}
