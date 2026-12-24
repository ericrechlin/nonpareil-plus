; HP-12C improved: our own Nut patch on the original 12C ROM.
; It implements the 12C-mode behaviour that the "HP-12C CE Multi F2F2 TEST" guide
; (J. Gonzalez Divasson, 17 Nov 2026) documents, written from that guide and from
; the original ROM's own behaviour; none of the multi-firmware's ARM code is used.
; See ncd/12c/README.md.
 .arch nut

; Hooks in the original ROM (each replaces two words with a golong):
 .org 0x010b             ; was "? pt= 11 ; ?nc goto 0x011f": the CLx key's entry
        golong clx
 .org 0x17c3             ; was "c=reg 4 ; bc ex w" at the end of the entry display
        golong dispx

 .org 0x2000
; ---------------------------------------------------------------------------
; 1. CLx as backspace while a number is being typed.
; At 0x010b: A = the entry register (nibble 13 = integer digits - 1, 12..3 = the
; digits, unused ones f, 5..3 = the exponent once EEX is pressed: sign, tens, units),
; P = the prefix/pending state (12 idle, 11 f, 5 g, 9 STO, 10 RCL), S0 = program mode,
; S7 = a number is being typed, S6 = its point was typed, S8 = EEX was pressed.
; Everything but typing in RUN mode with nothing pending goes the original way.
clx:    ? s=1 0
        ?c golong orig
        ? s=1 7
        ?nc golong orig
        ? pt= 12
        ?nc golong orig
        ? s=1 8
        ?c golong expo
        gosub findl             ; P = the last digit's nibble
        ? pt= 13
        ?c golong origp
        ? s=1 6
        ?c golong pointed
        ? pt= 12                ; no point typed, one digit left: CLx as before
        ?c golong origp
        ac ex w
        a=c w                   ; C = A
        lc 15                   ; last digit := f
        a=c w
        a=a-1 s                 ; one integer digit fewer
        nop                     ; (golong jumps on no carry: clear it)
        golong done
pointed: pt= 11                 ; is there a digit after the point? nibble 11-e is one
        ac ex w
        a=c w
ploop:  ? c#0 s
        ?nc golong pchk
        c=c-1 s
        dec pt
        golong ploop
pchk:   ? pt= 2                 ; ten integer digits: none
        ?c golong nofrac
        ac ex w
        a=c w
        c=c+1 p                 ; carry if the nibble is f
        ?c golong nofrac
        gosub findl             ; delete the last fraction digit
        ac ex w
        a=c w
        lc 15
        a=c w
        golong done
nofrac: gosub findl             ; the point was just typed: delete it
        ? pt= 12
        ?nc golong delpt
        pt= 12                  ; ...unless the only digit is the 0 a leading point types
        ? a#0 p
        ?nc golong origp
delpt:  s=0 6
        golong done
expo:   pt= 4                   ; exponent digits shift right, then the sign, then EEX go
        ac ex w
        a=c w                   ; C = A
        ? c#0 p
        ?c golong shift
        dec pt
        ? c#0 p
        ?c golong shift
        pt= 5
        ? c#0 p
        ?c golong nosign
        s=0 8                   ; EEX goes: nibbles 5..3 are digits again
        pt= 5
        lc 15
        lc 15
        lc 15
        a=c w
        golong done
shift:  rcr 1                   ; units := tens, tens := 0
        pt= 3
        a=c p
        ac ex w
        a=c w
        pt= 4
        lc 0
        a=c w
        golong done
nosign: pt= 5
        lc 0
        a=c w
        golong done
done:   golong 0x004c           ; show it, as a digit key does
origp:  pt= 12
orig:   ? pt= 11                ; the original two words
        ?nc golong 0x011f
        golong 0x010d
; P = the nibble of the last digit in A (the first f, plus one); 3 if there are ten
findl:  pt= 12
fl1:    ac ex w
        a=c w
        c=c+1 p
        ?c golong fl2
        dec pt
        ? pt= 2
        ?nc golong fl1
fl2:    inc pt
        rtn

; ---------------------------------------------------------------------------
; 2. Number entry shown as on the 11C/15C/16C: no point until the point key is
; pressed.  Entered from 0x17c3, the end of the entry display routine: its registers
; are all set, A and C are dead here (the next two instructions replace C), B is
; what the callers go on to use, so B, P/Q's other half, M and N stay as they are.
; While a number is typed (S7) and its point is not (S6), clear the point's segments,
; the 'h' and the comma tail 'i' of display cell 1+e (a comma radix is h+i; e = integer
; digits - 1, reg 4's nibble 13).  Cells 1-5
; are in register 9, 6-10 in register 10.
dispx:  ? s=1 7
        ?nc golong dxend
        ? s=1 6
        ?c golong dxend
        c=reg 4
        rcr 13
        pt= 0
        a=c p
        a=a-1 p
        ?c golong cell0
        a=a-1 p
        ?c golong cell1
        a=a-1 p
        ?c golong cell2
        a=a-1 p
        ?c golong cell3
        a=a-1 p
        ?c golong cell4
        a=a-1 p
        ?c golong cell5
        a=a-1 p
        ?c golong cell6
        a=a-1 p
        ?c golong cell7
        a=a-1 p
        ?c golong cell8
        golong cell9
cell0:  c=reg 9
        a=c w
        c=0 w
        pt= 9
        lc 12
        c=c&a
        a=a-c w
        ac ex w
        reg=c 9
        golong dxend
cell1:  c=reg 9
        a=c w
        c=0 w
        pt= 3
        lc 12
        c=c&a
        a=a-c w
        ac ex w
        reg=c 9
        golong dxend
cell2:  c=reg 9
        a=c w
        c=0 w
        pt= 13
        lc 12
        c=c&a
        a=a-c w
        ac ex w
        reg=c 9
        golong dxend
cell3:  c=reg 9
        a=c w
        c=0 w
        pt= 9
        lc 3
        c=c&a
        a=a-c w
        ac ex w
        reg=c 9
        golong dxend
cell4:  c=reg 9
        a=c w
        c=0 w
        pt= 2
        lc 12
        c=c&a
        a=a-c w
        ac ex w
        reg=c 9
        golong dxend
cell5:  c=reg 10
        a=c w
        c=0 w
        pt= 4
        lc 3
        c=c&a
        a=a-c w
        ac ex w
        reg=c 10
        golong dxend
cell6:  c=reg 10
        a=c w
        c=0 w
        pt= 6
        lc 3
        c=c&a
        a=a-c w
        ac ex w
        reg=c 10
        golong dxend
cell7:  c=reg 10
        a=c w
        c=0 w
        pt= 9
        lc 3
        c=c&a
        a=a-c w
        ac ex w
        reg=c 10
        golong dxend
cell8:  c=reg 10
        a=c w
        c=0 w
        pt= 8
        lc 12
        c=c&a
        a=a-c w
        ac ex w
        reg=c 10
        golong dxend
cell9:  c=reg 10
        a=c w
        c=0 w
        pt= 10
        lc 12
        c=c&a
        a=a-c w
        ac ex w
        reg=c 10
        golong dxend
dxend:  pt= 4                   ; as the original left the pointer
        c=reg 4                 ; the two replaced instructions
        bc ex w
        golong 0x17c5

; ROM checksum word: the original's unused last word, set so that the 6K chip still
; sums to 1 (the ON/x self-test's answer) after the hook words above.
 .org 0x17ff
 .dw 0x157
