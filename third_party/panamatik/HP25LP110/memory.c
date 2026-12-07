#include <stdlib.h>
#include "hp25lp.h"
#include "act.h"
#include "keyboard.h"
#include "memory.h"
#include "storage.h"
#include "sst25pf040.h"
#include "display.h"

#ifdef SHOWMEMORY

int8_t MemoryPage;

uint8_t IsRAMRegisterEmpty(uint8_t j)
{
//  if(HPType==0x32) j+=11; // 9 Registers start at reg 11
//  if(HPType>=0x37) j+=9; // HP-37/38registers start at reg 9
  getrampt(j);
	for(uint8_t i=0;i<WSIZE/2;i++)  // 7 byte each register
	{
		if(dest[i]!=0)
			return FALSE;
	}
  return TRUE;
}

// i index of Userregisterset 0-USERREGISTERS*8-1
uint8_t IsRegisterEmpty(uint8_t n)
{
  uint8_t i;
  uint16_t addr;

  i=HPTypeNr*5; // cannot overflow, because HPTypeNr<20
  addr=i<<8; // addr=STOADDR + HPTypeNr*0x500
  addr+=(n/8)*FPAGESIZE;
  addr+=(n % 8)*7;
  flags2|=F_ISEMPTYPRGM;
  i=RecallRegisters(REGISTERPAGE,addr,NULL,1);  // each register occupies 7 byte
  flags2&=~F_ISEMPTYPRGM;
  return i;
}

uint8_t ProgramEmpty(uint8_t i)
{
#ifdef SPICE //$$$ auch für Woodstock LP wichtig aber kein Speicherplatz
	if(HPType==0x34) // Sonderfall HP-34C hat dynamisches Programm
  {
  	uint16_t addr=GetProgramAddr(i+1)-35; // add Base Address of next Program area of this calculator, subtract 35 to point at Reg31[1]
    SST25Read(LibraryPage,addr,&i,1); //  read register 31[1], which contains HP-34 program index 0-7
    return i==0; // test reg31[1] 8-bit program index 1-7 if program not empty, 0 if program is empty
  }
#endif
  flags2|=F_ISEMPTYPRGM;
	i=ReadProgram(i);  // return 1 if program is empty
	flags2&=~F_ISEMPTYPRGM;
  return i;
}

// Show Memory available  P-nn nn FrEE  number of free programs, number of free registers
void ShowMemory()
{
	uint8_t i,j,n,m;
  uint8_t regs;

	TimerCnt=0;
	n=0;
	m=0;

  regs=RegisterPages*8;

	if(flags & F_PROGRAMMABLE)
	{
		for(i=0;i<MAXPROGRAMS+USERPROGRAMS;i++)
		{
      if(ProgramEmpty(i))
	  		n++;
		}
	}
	for(i=0;i<USERREGISTERS*regs;i++)  // test 10 ram banks = 80/160 registers, 4 byte each registers
    if(IsRegisterEmpty(i))
      m++;

  if(HPType==0x67)
  {
  	for(j=0;j<58;j++)  // 16 primary + 10 secondary + 32 gap = 58 registers of 7 byte
	  {
		  if(j==16)
			  j+=32; // skip gap at ram3,ram4
      getrampt(j);
		  for(i=0;i<WSIZE/2;i++)  // test 7 byte each register
		  {
			  if(dest[i]!=0)
			  	goto l2;
		  }
		  m++;
l2:;
	  }
  } 
  else
  {
  if(HPType==0x29) // || HPType==0x19)
    regs=16+14; // HP29 16 direct and 14 indirect registers
  else
    regs=8; // HP-25

	for(j=0;j<regs;j++)  // registers of 7 byte=56 byte
	{
    if(IsRAMRegisterEmpty(j))
      m++;
	}
  }

  ReadText(13); // "FREE",8);

#ifndef SPICE
	act_reg[WSIZE-1-0]='P';  // P.
#endif
  DisplayDecimal(n,1);
	act_reg[WSIZE-1-3]|=0x80;  // decimal dot between the numbers
  DisplayDecimal(m,4);

	flags3|=F_INFOTEXT;
}

// Zeigt an welche der 8 Register in den Registrersets belegt sind
// 
void ShowMemoryDetailed()
{
uint8_t n,i,j,regs,empty;

//  ClearInfo();

  regs=RegisterPages*8; // RegisterPages is 1 or 2

  if(ProgramPages==0)   // don't show Pr if calculator is not programmable
    flags4&=~F_SHOWPRGM;

  if(!(flags4 & F_SHOWPRGM))
  {
#ifdef SPICE
      if(classicflags & F_SHOWLABEL)
        GetText(58); // REGISTERS
#endif

      if(MemoryPage==0) // zeige register an
      {
#ifndef SPICE
        act_reg[WSIZE-1]='R';
        act_reg[WSIZE-2]='E';
        act_reg[WSIZE-3]='G';
#endif
      } else
      {
        n=MemoryPage-1;
#ifndef SPICE
        act_reg[WSIZE-1]='R';
        act_reg[WSIZE-2]=n;
#else
        if(classicflags & F_SHOWLABEL)
          act_reg[WSIZE-11]=n;
#endif
      }
      empty=TRUE;
      for(i=0;i<regs;i++)  // regs is 8 or 16
      {
         if(MemoryPage==0)
           j=IsRAMRegisterEmpty(i); // teste welche ram register leer sind
         else
           j=IsRegisterEmpty(n*regs+i); // // teste welche USERREGISTER Sets leer sind register number 0-79

         if(j==0) // not empty ?
         {
#ifdef SPICE
           if(!(classicflags & F_SHOWLABEL))
           {
             if(i<8)
               act_reg[WSIZE-4-i]=i;  // show register number
             else
              act_reg[WSIZE-4-(i & 7)]|=0x80;
           }
#else
           if(i<8)
             act_reg[WSIZE-5-i]=i;  // show register number
           else
            act_reg[WSIZE-5-(i & 7)]|=0x80;
#endif
           empty=FALSE;
         }
      }
      goto L1;
  }
  else   // zeige Programme an, 10 Stück pro Zeile
  {
#ifdef SPICE
    if(classicflags & F_SHOWLABEL)
      GetText(59); // PROGRAMS
#else
    act_reg[WSIZE-1]='P'; // P0-P9
    act_reg[WSIZE-2]='R'|0x80; // Pr.
#endif
    j=MAXPROGRAMS;
    if(MemoryPage!=0) // zeige fast access programms
    {
       n=MemoryPage-1;
#ifdef SPICE
       if(classicflags & F_SHOWLABEL)
         act_reg[WSIZE-11]=n;
#else
       act_reg[WSIZE-2]=n|0x80;
#endif
       j=n*10;
    }
    empty=TRUE;
    for(i=0;i<10;i++,j++)
    {
			if(!ProgramEmpty(j))
      {
#ifdef SPICE
      if(!(classicflags & F_SHOWLABEL))
        act_reg[WSIZE-2-i]=i; // Spice zeigt nur Zahlen an ohne Pr. weil nur 10 digits vorhanden sind
#else
        act_reg[WSIZE-3-i]=i;
#endif
        empty=FALSE;
      }
    }
L1:;
#ifdef SPICE
    if(!(classicflags & F_SHOWLABEL) && empty)  // complete register set empty? show "Empty" otherwise display would be blank
      GetText(60); // Empty
#endif
  }
  DoDisplay();
	classicflags &=~F_SHOWLABEL;
}

#endif // SHOWMEMORY

