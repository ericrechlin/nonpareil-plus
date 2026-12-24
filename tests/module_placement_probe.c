/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Placement probe for tools/compare_v41_placement.py: loads MOD files in order
   into a fresh calculator and prints mainframe pages and each module's pages.
   usage: np-module-placement-probe <kml> <mod>... */
#include "app.h"
#include <stdio.h>
#include <string.h>
/* usage: placeprobe kml mod... ; prints per module index: OK|FAIL then bank:page list */
int main(int c,char**v){np_app*a=np_open(v[1]);if(!a)return 3;
 printf("base ");for(int b=0;b<4;b++)for(int p=0;p<16;p++){plugin_module_t*o=NULL;if(sim_get_page_info(a->sim,b,p,&o,NULL,NULL)&&!o)printf("%d:%X,",b+1,p);}printf("\n");
 for(int i=2;i<c;i++){bool ok=np_module_load(a,v[i]);printf("load %d %s\n",i-2,ok?"OK":"FAIL");}
 int idx=0;for(plugin_module_t*m=sim_get_next_module(a->sim,NULL);m;m=sim_get_next_module(a->sim,m),idx++){
  printf("module port=%d path=%s pages=",plugin_module_get_port(m),plugin_module_get_path(m));
  for(int b=0;b<4;b++)for(int p=0;p<16;p++){plugin_module_t*o=NULL;if(sim_get_page_info(a->sim,b,p,&o,NULL,NULL)&&o==m)printf("%d:%X,",b+1,p);}
  printf("\n");}
 np_close(a);return 0;}
