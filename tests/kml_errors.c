/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void test_bytes(const char *text,size_t length,bool valid){FILE *f=fopen("malformed-test.kml","wb");CHECK(f);CHECK(fwrite(text,1,length,f)==length);CHECK(!fclose(f));kml_t *k=read_kml_file("malformed-test.kml");if(!!k!=valid)fprintf(stderr,"INPUT: %s\n",text);CHECK(!!k==valid);if(k)free_kml(k);}
static void test(const char *text,bool valid){test_bytes(text,strlen(text),valid);}
int main(int argc,char **argv){
 if(argc>1){for(int i=1;i<argc;i++){kml_t *k=read_kml_file(argv[i]);CHECK(k);free_kml(k);}return 0;}
 const char leading_nul[]="global model \"\0\" end\n";
 const char middle_nul[]="global image \"safe\0../unsafe.png\" end\n";
 test_bytes(leading_nul,sizeof leading_nul-1,false);
 test_bytes(middle_nul,sizeof middle_nul-1,false);
 const char *bad[]={
 "switch 999 position 0 image \"x.png\" end end",
 "switch -1 offset 0 0 end",
 "switch 0 position 4 image \"x.png\" end end",
 "switch 0 default -1 end",
 "annunciators annunciator 1000 offset 0 0 end end",
 "annunciators annunciator -1 size 1 1 end end",
 "global color -1 0 0 0 end", "display color 999 0 0 0 end",
 "display segments segment '!' color 0 0 0 end end end",
 "display digits 999 size 1 1 end end",
 "button 9999 size 1 1 end",
 "button 1 offset 2147483647 0 end",
 "button 1 down -2147483648 0 end",
 "display size 2147483647 1 end",
 "display digits 1 offset 2147483647 0 end end",
 "display segments size 2147483647 1 end end",
 "global color 0 2147483647 0 0 end",
 "global title \"unfinished\"", "global image \"unfinished",
 "scancode 1 ifpressed 1 press 2 else release 2", // unattached command trees
 "scancode 1 press 2", "global model \"15c\" nonsense end",
 "global debug 99999999999999999999999999999999999999999 end",
 "global debug 0xffffffff end", "global debug @777777777777777777777 end",
 "global debug -999999999999999999999999999 end",
 "switch 0 offset 0 0 end switch 0 offset 0 0 end",
 "annunciators annunciator 0 size 1 1 end annunciator 0 size 1 1 end end",
 "global color 0 1 2 3 color 0 4 5 6 end"
 };
 for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++){test(bad[i],false);test("GLOBAL MODEL\"15c\" BITMAP\"a.png\" END",true);}
 char *many=calloc(1,1024*1024+32);CHECK(many);
 for(int i=0;i<256;i++)strcat(many,"button 1 size 1 1 end\n");test(many,true);
 strcat(many,"button 1 size 1 1 end\n");test(many,false);
 many[0]=0;strcat(many,"scancode 1 ");for(int i=0;i<1000;i++)strcat(many,"ifpressed 1 ");strcat(many,"press 1 ");for(int i=0;i<1000;i++)strcat(many,"end ");strcat(many,"end");test(many,true);
 strcat(many," junk");test(many,false);
 many[0]=0;strcat(many,"scancode 1 ");for(int i=0;i<5000;i++)strcat(many,"ifpressed 1 ");strcat(many,"press 1 ");for(int i=0;i<5000;i++)strcat(many,"end ");strcat(many,"end");test(many,false);
 memset(many,' ',1024*1024+1);many[1024*1024+1]=0;test(many,false);free(many);
 test("global title \"first\" title \"last\" model \"15c\" end",true);
 remove("malformed-test.kml");return 0;
}
