#!/usr/bin/env python3
"""Compare native transitions to the actual local V41 R9O keyboard routines.
No V41 source is copied into this repository; pass the extracted V41 directory.
Usage: test_v41_rollover.py V41_SOURCE_DIR NP_ROLLOVER_TEST 41cv.kml
"""
import pathlib,sys,subprocess,tempfile
src=pathlib.Path(sys.argv[1])
def function(file,name):
 s=(src/file).read_text(errors='replace');a=s.index(name);a=s.rfind('\n',0,a)+1;b=s.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
methods='\n'.join([function('HP41Keyboard.cpp','bool HP41::IsKeyPressed'),function('HP41Keyboard.cpp','void HP41::SetKeyDown'),function('HP41Keyboard.cpp','void HP41::SetKeyUp'),function('HP41Kernel.cpp','void HP41::Subclass2'),function('HP41Kernel.cpp','void HP41::Subclass3')])
program=r'''
#include <cassert>
#include <cstdio>
#define ASSERT assert
#define TRUE true
#define FALSE false
using byte=unsigned char;using word=unsigned short;using uint=unsigned;
enum {eKeyboardNone,eKeyboardFull};enum{eKbdIdle,eKbdPressed,eKbdReleased};enum{eDeepSleep,eLightSleep,eAwake};
class HP41 {public:
 int eKeyboard=eKeyboardFull,eKeystate=eKbdIdle,sleep=eAwake;
 word KEYDOWN=0,KEY_REG=0,MinCLRKEY=0,ST_REG=0,XST_REG=0,Modifier=15,CARRY=0;
 byte keytable[256]={};word TypeA[16]={};
 int IsSleeping(){return sleep;}void Wakeup(){sleep=eAwake;}
 bool IsKeyPressed()const;void SetKeyDown(byte);void SetKeyUp(byte);void Subclass2();void Subclass3();
};
METHODS
int main(){HP41 r;
 const int ops[][2]={{'D',0x10},{'D',0x30},{'U',0x10},{'C',0},{'C',0},{'T',0},{'C',0},{'T',0},{'T',0},{'U',0x30},{'C',0},{'C',0},{'C',0},{'T',0},
 {'D',0x10},{'D',0x30},{'D',0x31},{'U',0x10},{'C',0},{'C',0},{'C',0},{'T',0},{'U',0x31},{'C',0},{'T',0},{'T',0}};
 for(unsigned i=0;i<sizeof ops/sizeof ops[0];i++){
 switch(ops[i][0]){case 'D':r.SetKeyDown(ops[i][1]);break;case 'U':r.SetKeyUp(ops[i][1]);break;case 'C':r.Subclass2();break;case 'T':r.Subclass3();break;}
 printf("TRACE %u %d %d %u\n",i,r.KEYDOWN,r.KEY_REG,r.MinCLRKEY);
 }}
'''.replace('METHODS',methods)
with tempfile.TemporaryDirectory(prefix='np-v41-rollover-') as d:
 p=pathlib.Path(d);(p/'reference.cpp').write_text(program)
 subprocess.run(['c++','-fsanitize=address,undefined','-g',str(p/'reference.cpp'),'-o',str(p/'reference')],check=True)
 ref=subprocess.check_output([str(p/'reference')],text=True)
 native=subprocess.check_output([sys.argv[2],sys.argv[3],'--reference-trace'],text=True)
 native='\n'.join(l for l in native.splitlines() if l.startswith('TRACE '))+'\n'
 assert native==ref,(native,ref)
 print('Actual V41 R9O source vs native:26 rollover/latch/column transition checkpoints MATCH')
