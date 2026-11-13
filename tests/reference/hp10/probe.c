/* SPDX-License-Identifier: GPL-3.0-only */
/* Compile against an external unmodified x11-calc checkout, -DHP10. */
#include <stdio.h>
#include <stdlib.h>
#include "x11-calc-cpu.h"
static void press(oprocessor *p,int code){
 p->code=code;p->keypressed=1;for(int i=0;i<3000;i++)v_processor_tick(p);
 p->keypressed=0;for(int i=0;i<100000;i++)v_processor_tick(p);
}
static void show(oprocessor *p,const char *tag){
 printf("%-8s a=",tag);for(int i=13;i>=0;i--)printf("%x",p->reg[0]->nibble[i]);
 printf(" b=");for(int i=13;i>=0;i--)printf("%x",p->reg[1]->nibble[i]);printf(" p=%d\n",p->p);
}
int main(int argc,char **argv){
 if(argc!=2)return 2;int rom[ROM_SIZE]={0};FILE *f=fopen(argv[1],"r");if(!f)return 2;
 unsigned address,word;while(fscanf(f,"%o:%o",&address,&word)==2){if(address>=ROM_SIZE||word>01777)return 2;rom[address]=word;}fclose(f);
 oprocessor *p=h_processor_create(rom,ROM_SIZE);p->print=MANUAL;v_processor_reset(p);p->position=BUFSIZE;
 for(int i=0;i<100000;i++)v_processor_tick(p);show(p,"boot");
 press(p,00005);show(p,"7");press(p,00041);show(p,"7+");press(p,00007);show(p,"7+5");press(p,00041);show(p,"7+5=");
 p->print=TRACE;v_processor_reset(p);p->position=BUFSIZE;for(int i=0;i<100000;i++)v_processor_tick(p);
 press(p,00020);press(p,00041);press(p,00011);press(p,00041);press(p,00064);
 return 0;
}
