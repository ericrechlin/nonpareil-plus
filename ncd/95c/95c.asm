; HP-95C (reconstructed): NOT HP's ROM. HP's HP-95C ROM was never
; dumped. This is Nonpareil's reconstruction from HP's published handbooks
; (doc/native/hp95c-spec.md), derived from Eric Smith's HP-97 sources in
; ncd/67-97, whose copyright and licence it keeps: 97.asm, 6797.asm and 97b1.asm,
; merged into this one source so that code can grow and shrink (the 97's files
; refer to each other by fixed addresses). The shared package 6797math.asm is
; included unchanged at its fixed address.
;
; uasm does not stop on a jump to the wrong ROM block or on two .org sections
; writing one address; tests/rom_95c.py fails the build on either.
; 97 ROM disassembly - quad 0 (@0000-@1777)
; Copyright 2007, 2008, 2022 Eric Smith <spacewar@gmail.com>

	.arch woodstock

;Entry points:
;	clr_reg_x	(from common)
;	getpc	(from common)
;	incpc	(from common)
;	incpc9	(from common)
;	L0026	(from common)
;	sst	(from b1) - not referenced in 67
;	run_stop	(from common)
;	halt	(from common)
;	L0063	(from common)
;	L0073	(from common, b1q2)
;	L0074	(from common)
;	L0076	(from common)
;	L0100	(from common)
;	op_done_b	(from common)
;	op_done	(from common)
;	L0114	(from common)
;	L0124	(from common)
;	L0125	(from common, b1)
;	L0142   (from b1) - not referenced in 67
;	prt_prgm (from b1)
;	clr_prgm (from b1)
;	del_x   (from b1)
;	bst   (from b1)
;	L1367	(from common)
;	err0	(from common, b1)
;	L1373	(from common)
;	op_prstk	(from common)
;	op_preg	(from common)
;	op_space	(from common)
;	op_prtx	(from common)
;	L1545   (from b1) - not referenced in 67
;	L1554   (from b1) - not referenced in 67

; External references to common:

; External references to b1:


; 95C: no CRC (card reader) chip. The 97's uses of its flags became:
;   PRGM-RUN, MAN-TRACE-NORM switches: the ACT key scanner, read by the
;     bank 1 helpers sw_prgm, sw_man, sw_ntrace (end of this file);
;   pause: the PAUSE loop itself (s2 set in the idle loop = pausing);
;   merge, card present, buffer ready: gone with the card reader;
;   f4 (key held on the KE return line): s15, set by the ACT while a key
;     wired to its KE input (SST) is held;
;   f8 (print suppression after CLx and digit entry): digit 1 of the
;     status register 0x3e, the 97's flag F2 (f8_tc, f8_set).

	.bank 0
	.org @0000	; From ROM/anode driver p/n 1818-0267

        delayed rom @01
        go to reset0

clr_reg_x:
	delayed rom @01
        go to clr_reg

; ------------------------------------------------------------------
; code matches 67 after this point
; ------------------------------------------------------------------

; get the PC value (and return stack) into c
getpc:  p <- 1
        load constant 3
        c -> data address
        register -> c 13
        return

; get the instruction at PC into A
get_inst:
	c -> a[x]
        c -> data address
        data -> c
        a exchange c[w]
L0015:  rotate left a
        rotate left a
        c - 1 -> c[xs]
        if n/c go to L0015
        return

incpc:  delayed rom @17		; 95C: within this program (pg_inc, through
        go to g_inc		;   bank 0's g_inc); else the 97's incpc0

incpc9: c -> register 13
        return

L0026:  m2 exchange c
        delayed rom @04
        jsb S2007
        b exchange c[w]
        c -> a[s]
        a exchange c[w]
        go to op_done

sst:	1 -> s 1		; set SST flag
        if 1 = s 11		; 95C: PRGM: on; RUN: on only from this
          then go to L0043	;   program's step 000 (pg_at0)
        delayed rom @16
        jsb g_at0
        go to L0044
L0043:  jsb incpc
L0044:  0 -> s 13
        go to L0301


run_stop:
	if 1 = s 2		; running?
          then go to halt	;   yes, halt
        if 1 = s 1		; doing an SST?
          then go to L0064	;   yes, done (neutral)
        1 -> s 2		; start running
        0 -> s 12
        delayed rom @16		; 95C: from this program's step 000, to its
        jsb g_at0		;   step 1 (pg_at0)
L0060:  go to L0044


halt:   delayed rom @02         ; R/S or RTN: leave the PC at the next step
        go to halt_step
	
; reenter here from GTO/GSB
L0063:  nop                    ; branches, returns, and stops are neutral (OH pp. 209-212)
L0064:  binary
        0 -> s 12
        delayed rom @02
        jsb clear_misc_flags
        go to L0135

L0073:  b exchange c[w]
L0074:  b -> c[w]
        1 -> s 9		; eanble stack lift
L0076:  0 -> s 12
        go to L0124

L0100:  0 -> s 9		; disable stack lift
        go to L0106

op_done_b:
	b exchange c[w]
op_done:
	1 -> s 9		; enable stack lift
result_neutral: delayed rom @05
        jsb $over0
L0106:  b exchange c[w]
        if 0 = s 3
          then go to L0114
        jsb inc_pc_if_running
        0 -> s 2		; clear run
        0 -> s 1		; clear SST
L0114:  0 -> s 12

; ------------------------------------------------------------------
; code matches 67 before this point
; ------------------------------------------------------------------

        delayed rom @17		; 95C: s3 := printer switch not at TRACE
        jsb sw_ntrace
        if 0 = s 3		; TRACE: print x
          then go to op_prtx

; ------------------------------------------------------------------
; code matches 67 after this point
; ------------------------------------------------------------------

L0124:  nop			; 95C: no merge flag
L0125r: binary
        0 -> s 3
        delayed rom @02
        jsb clear_misc_flags
        delayed rom @16		; 95C: the end of the program while running
        jsb g_run		;   (pg_run). PAUSE: pause_go.
        nop
        jsb inc_pc_if_running
L0135:  b -> c[w]
        if 1 = s 2
          then go to L0213
        0 -> c[w]
        0 -> s 1
L0142:			; (was an .equ in another 97 source file)
        0 -> s 3

; ------------------------------------------------------------------
; code matches 67 before this point
; ------------------------------------------------------------------

        pick key?		; check for key pressed
        if 1 = s 3
          then go to L0233

; ------------------------------------------------------------------
; code matches 67 after this point - addresses different
; ------------------------------------------------------------------

        0 -> c[s]
        m1 exchange c
        if 1 = s 11
          then go to L0301

L0152:  delayed rom @17
        jsb get_reg_3f
        a exchange b[w]
        a -> b[w]
        if 1 = s 12
          then go to L0162
        delayed rom @04
        jsb S2007
L0162:  delayed rom @02
        jsb S1017

; ------------------------------------------------------------------
; code matches 67 before this point - addresses different
; ------------------------------------------------------------------

L0164:  if 0 = s 5		; paper advance button pressed?
          then go to key_paper_adv	;   yes

; ------------------------------------------------------------------
; code matches 67 after this point - addresses different
; ------------------------------------------------------------------

        hi i'm woodstock
        display off
        display toggle

; ------------------------------------------------------------------
; code matches 67 before this point - addresses different
; this is the main wait-for-key loop
; ------------------------------------------------------------------

L0171:  nop			; 95C: no CRC flags to reset (these keep the
        nop			;   loop's timing, and so the PAUSE's length,
        nop			;   near the 97's)

; ------------------------------------------------------------------
; code matches 67 after this point - address @0167
; ------------------------------------------------------------------

        nop
        if 1 = s 2		; 95C: running in the idle loop means pausing
          then go to L0244

        0 -> s 1

        delayed rom @17		; 95C: s3 := PRGM-RUN switch at PRGM
        jsb sw_prgm
        if 1 = s 3
          then go to L0211

        if 0 = s 11
          then go to L0213
        0 -> s 11
        b exchange c[w]
        p <- 2
        delayed rom @14
        jsb g_break
        go to L0076

L0211:  if 0 = s 11
          then go to L0277

; ------------------------------------------------------------------
; code matches 67 before this point - addresses different
; ------------------------------------------------------------------

L0213:  0 -> s 5		; paper advance button pressed?
        if 0 = s 5
          then go to key_paper_adv	;   yes
	
        if 1 = s 2
          then go to L0266
L0220:  0 -> s 3
        pick key?		; check for key pressed
        if 0 = s 3
          then go to L0171
        if 1 = s 2		; 95C: a key during a PAUSE ends the pause; the
          then go to pause_end	;   run loop (L0266) then finds the key and halts
				;   after the PAUSE, X kept, key unused (spec D9)
        nop
        display off
        0 -> s 3
        b exchange c[w]
        m1 exchange c
L0233:  a exchange c[w]
        p <- 1
        jsb get_pick_keycode
        delayed rom @07
        go to L3771

; ------------------------------------------------------------------
; code matches 67 after this point - addresses different
; ------------------------------------------------------------------

L0240:  0 -> c[w]
        m1 exchange c
        nop			; 95C: no pause flag
        go to L0152


; here to process a pause
L0244:  nop			; 95C: no pause flag
        p + 1 -> p		; increment pause counter 1

; 67 has four nop instructions inserted here

        if p # 13		; pause counter 1 at limit?
          then go to L0220	;   no, loop

        m1 exchange c		; get pause counter 2
        c + 1 -> c[s]		; increment pause counter 2
        if n/c go to L0257	;   not at limit

        nop			; 95C: no pause flag
        m1 exchange c		; restore pause counter 2
pause_end:			; 95C: also when a key ends the pause (L0220)
        0 -> s 3
        go to result_neutral    ; done with pause, stack lift unchanged

L0257:  m1 exchange c		; restore pause counter 2
        go to L0220		; loop


; ------------------------------------------------------------------
; code matches 67 before this point
; ------------------------------------------------------------------

; get keycode from PICK
; assumes caller already checked that there is at least one keycode available
get_pick_keycode:
	0 -> c[w]
        c - 1 -> c[w]
        c -> data address
        register -> c 15
        return

L0266:  0 -> s 3
        pick key?		; check for key pressed
        if 0 = s 3
          then go to L0337
        if 1 = s 12             ; OH p. 161: finish the number and the next operation
          then go to L0337
        p <- 1
        delayed rom @14
        jsb g_break
        go to L0274

L0273:  jsb inc_pc_if_running
L0274:  jsb get_pick_keycode
        0 -> s 2
        go to L0064


; ------------------------------------------------------------------
; code matches 67 after this point - addresses different (L0315)
; ------------------------------------------------------------------

L0277:  b exchange c[w]
        p <- 2
        delayed rom @14
        jsb g_break
        1 -> s 11
L0301:  jsb getpc
        delayed rom @01
        go to L0527

; Neutral operations leave s9 (stack lift) as the previous key set it.
neutral_c: b exchange c[w]      ; X returned in C
neutral_b: b -> c[w]            ; X already in B
        go to L0076

L0311:  if 1 = s 11
          then go to L0164
        b exchange c[w]
        jsb getpc
        if 1 = s 1
          then go to L0340
        if 1 = s 2
          then go to L0340
        go to L0063

; ------------------------------------------------------------------
; code matches 67 before this point - addresses different
; ------------------------------------------------------------------

insert:  delayed rom @17		; 95C: SEE 2 when full; this program grows
        jsb g_ins		;   (pg_ins, bank 1)
        0 -> s 3		; increment pc (it cannot wrap: 200 steps)
        jsb incpc
        delayed rom @13
        go to L5616

; check for a key pressed, and abort if so
; used in print program and print registers functions
chk_key_abort:
	0 -> s 3		; check for key pressed
        pick key?
        if 1 = s 3
          then go to L0273
        return

L0337:  jsb getpc		; get PC
L0340:  delayed rom @03
        jsb fetch_save
        jsb get_inst		; get instruction at PC
        display toggle
        a exchange c[w]		; store instruction into m1
        m1 exchange c

        delayed rom @17		; 95C: s3 := printer switch not at TRACE
        jsb sw_ntrace
        if 1 = s 3
          then go to L1610
	
; OK, were in trace mode

        p <- 3			; 95C: the executed step's line (A-001 X2): bank 3, the PC's step
        delayed rom @16
        jsb g_prt
        delayed rom @03
        go to L1610		; execute the step (the 97 printed the listing here too; 95c-prt.asm)

; The 97 math package's insert ends with go to L0125 (L5706): here (the 95C's own L0125r is the real
; one). PRGM mode, TRACE: the keyed step, now stored, is verified on the paper (OH PDF 125 / p. 121):
; bank 3, mode 5, prints its line if pg_ins marked the insert (0x30 C[13] = 2)
L0125:  binary
        delayed rom @17
        jsb sw_ntrace		; s3 := not TRACE
        if 1 = s 3
          then go to L0125r
        p <- 5
        delayed rom @16
        jsb g_prt
        go to L0125r
	.fillnop @0372		; (inc_pc_if_running is pinned)

; ------------------------------------------------------------------
; following code matches 67 at address S0116
; ------------------------------------------------------------------

inc_pc_if_running:
	if 1 = s 2		; running?
          then go to L0376	;   yes, increment pc
        if 0 = s 1		; SST?
          then go to L0377	;   no, don't increment pc
L0376:  go to incpc		; return via incpc

L0377:  return

; ------------------------------------------------------------------
; preceding code matches 67 at different address
; ------------------------------------------------------------------

        nop
reset0: go to reset1		; could have been a jsb

; ------------------------------------------------------------------
; following code almost matches 67 at address @1001
; ------------------------------------------------------------------

reset2: reset twf
        delayed rom @16		; 95C: Continuous Memory (pg_pwr, bank 1);
        go to g_pwr		;   the rest of the 97's power-on is only
        nop			;   clr_prgm's (from L0412)
        p <- 1
        load constant 3
        c -> data address
        clear data registers
L0412:  register -> c 14
        if c[w] # 0
          then go to L0425
        0 -> c[w]
        p <- 7
        load constant 1		; RAD mode
        load constant 2		; 2 digits
        load constant 2		; FIX mode (22)
        load constant 2
        nop			; 67 doesn't have this nop
        c -> register 14	; writes status reg

L0425:  jsb S0440

        p <- 1			; clear program
        c + 1 -> c[p]
        c -> data address
        clear data registers
        c + 1 -> c[p]
        c -> data address
        clear data registers

        clear status
L0436:  delayed rom @00
        go to L0074

S0440:  delayed rom @00
        jsb getpc
        0 -> c[w]
        c -> register 13
        return

clr_reg:
	0 -> c[w]
        p <- 0
        load constant 10	; R0-R9 (the loop starts at 09), not I (0f)
        p <- 0
        jsb clr_16_reg
        go to clr_rd		; and R.0-R.5, then L0436


; Clear a block of 16 registers, enter with addr 0xn0 in C,
; will clear 0xn0..0xnf.
clr_16_reg:
	a exchange c[w]
        binary
        0 -> c[w]
        a - 1 -> a[p]
L0455:  a exchange c[w]
        c -> data address
        a exchange c[w]
        c -> data
        a - 1 -> a[p]
        if n/c go to L0455
        return

; ------------------------------------------------------------------
; preceding code matches 67 at different address
; ------------------------------------------------------------------

clr_prgm:
        0 -> c[w]
        p <- 1
        load constant 2
        jsb clr_16_reg
        p <- 1
        load constant 1
        jsb clr_16_reg
        jsb S0440
        c -> register 14
        go to L0412

; (L0476, the 97's step display builder: dead since dsp_main.) CLEAR REG's
; second half (spec D33): R.0-R.5 are the registers 0x33-0x38. clr_reg goes
; on to it, and its loop on in cr_b (after L0540, in a free run of this block).
clr_rd: 0 -> a[w]
        p <- 2
        load constant 5		; A[2] counts six registers
        load constant 3
        load constant 9		; C = 0x539
        a exchange c[w]		; A = 0x539, C = 0
        p <- 0
cr1:    a - 1 -> a[p]		; the register address - 1
        a exchange c[w]		; C = the address, A = 0
        go to cr_b

; ------------------------------------------------------------------
; following code matches 67 at @1105
; ------------------------------------------------------------------

dsp_o:  b exchange c[w]		; (95C: the step display, dsp_main, comes here)
        display off
        display toggle

L0515:  jsb held_wait		; wait for key release (95C: held_wait)
        nop
        nop
        nop
        nop
        nop
        nop

        display off
L0525:  delayed rom @00
        go to L0311

; ------------------------------------------------------------------
; following code matches 67 at L1117
; ------------------------------------------------------------------

L0527:  delayed rom @04
        jsb S2362
        m1 -> c
        a exchange c[ms]
        if 1 = s 13
          then go to L0540
        0 -> c[x]
        delayed rom @02
        jsb clear_misc_flags
L0540:  m1 exchange c
        register -> c 13
        delayed rom @16		; 95C: the step in 95C keycodes (dsp_main, bank
        jsb g_dsp		;   2: A = the digits, C = their flags), then
        go to dsp_o		;   the 97's display tail
cr_b:   c -> data address	; (clr_rd's loop, continued)
        a exchange c[w]		; A = the address, C = 0
        c -> data
        a - 1 -> a[xs]
        if n/c go to cr1
        delayed rom @00
        go to neutral_b

; ------------------------------------------------------------------
; preceding code matches 67 at different address
; ------------------------------------------------------------------

; 95C: STO . 5 (fe) and RCL . 5 (ff): R.5 is 0x38, which dot_map cannot
; reach from the byte's low digit (f is the I register). A[0] = 14 or 15.
; (The 97's display digit builder S0554-L0573 was here: its only caller,
; L0476, is dead since dsp_main.) S6350's work with the register fixed,
; then the tail of STO n (L6322) or RCL n (L6327).
dff_r5: 1 -> s 4		; s4 is free while a step executes: 1 = RCL
        p <- 0
        load constant 15
        p <- 0
        if a >= c[p]
          then go to dff_r5c
        0 -> s 4
dff_r5c: b -> c[w]
        m1 exchange c
        p <- 1
        load constant 3
        load constant 8		; C[1:0] = 0x38
        delayed rom @14
        jsb L6354
        if 1 = s 4
          then go to dff_r5r
        delayed rom @14
        go to L6322
dff_r5r: delayed rom @14
        go to L6327
	.fillnop @0600

del_x:  delayed rom @13
        go to del

; ------------------------------------------------------------------
; following code almost matches 67 at L0370
; clear C, M1, M2, and proceed with initialization
; ------------------------------------------------------------------

reset1: hi i'm woodstock
        0 -> c[w]
        m2 exchange c
        0 -> c[w]
        m1 exchange c
        0 -> c[w]
        go to reset2

; ------------------------------------------------------------------
; preceding code almost matches 67 at different address
; ------------------------------------------------------------------

; ------------------------------------------------------------------
; 95C: f8 (print suppression after CLx and digit-entry termination) lives
; in digit 1 of status register 0x3e, the 97's flag F2; the 95C has no
; user flags. These use C, P and the data address.
; ------------------------------------------------------------------

f8_tc:	p <- 1			; s3 := f8, f8 := 0
        load constant 3
        c -> data address
        register -> c 14
        0 -> s 3
        p <- 1
        if c[p] = 0
          then go to f8_tc9
        1 -> s 3
        load constant 0
        c -> register 14
f8_tc9: return

f8_set: p <- 1			; f8 := 1
        load constant 3
        c -> data address
        register -> c 14
        p <- 1
        load constant 1
        c -> register 14
        return

f8_set_76:			; f8 := 1, on to L0076 (CLx)
	jsb f8_set
        delayed rom @00
        go to L0076

f8_set_124:			; f8 := 1, on to L0124 (digit entry)
	jsb f8_set
        delayed rom @00
        go to L0124

; 95C: wait while a key wired to the ACT's KE input (SST) is held: the ACT
; sets s15 while it is. s0 is the RAD flag (op_rad); while it is set, the
; switch common (KE, conditional on s0) would hold s15 set too, so s0 is
; cleared for the wait and restored after. Ends with s3 clear, as the
; 97's wait did.
held_wait:
	0 -> s 3
        if 0 = s 0
          then go to hw_1
        1 -> s 3		; s3: s0 was set
        0 -> s 0
hw_1:   0 -> s 15
hw_2:   p - 1 -> p
        if p # 5
          then go to hw_2
        if 1 = s 15
          then go to hw_1
        if 0 = s 3
          then go to hw_9
        1 -> s 0
hw_9:   0 -> s 3
        return

; 95C PAUSE (op_pause): the 97 set its CRC pause flag and went through
; L0125; the 95C does what L0125 did and starts the pause at L0240.
pause_go:
	binary
        0 -> s 3
        delayed rom @02
        jsb clear_misc_flags
        delayed rom @00
        go to L0240
; 95C: FIX n (60-69), SCI n (6a-6f, 58-5b) and ENG n (8a-8f, fa-fd) are
; one step each (D23): the 97's FIX, SCI or ENG (the display mode digits
; C[5:4] of register 0x3e), then its DSP n (L7462). A[x] = the byte.
; Entries: L7460 (0x6_), dsp15 (0x58-0x5b), ds14 (0x8_), dspf_f (0xf_).
dspf_f: binary			; 0xf_: fa-fd ENG; f0-f9 LBL n; fe, ff
        p <- 0			;   STO . 5 and RCL . 5 (dff_r5)
        0 -> c[w]
        load constant 10
        p <- 0
        if a >= c[p]
          then go to dff_1
dff_no: delayed rom @00
        go to neutral_b
dff_1:  load constant 14
        p <- 0
        if a >= c[p]
          then go to dff_r5
dspf:   binary
        0 -> s 4		; s4: ENG; s7: SCI
        0 -> s 7
        0 -> c[w]
        p <- 1
        load constant 8
        p <- 1
        if a >= c[p]
          then go to df_e	; 8_, f_: ENG
        p <- 1
        load constant 6
        p <- 1
        if a >= c[p]
          then go to df_6
        p <- 0			; 58-5b: SCI 6-9
        load constant 2
df_s:   1 -> s 7
        go to df_n
df_6:   p <- 0
        load constant 10
        p <- 0
        if a >= c[p]
          then go to df_s	; 6a-6f: SCI 0-5
        0 -> c[w]		; 60-69: FIX 0-9
        go to df_n
df_e:   1 -> s 4
        p <- 1
        load constant 15
        p <- 1
        if a >= c[p]
          then go to df_f
        p <- 0			; 8a-8f: ENG 0-5
        load constant 10
        go to df_n
df_f:   0 -> c[w]		; fa-fd: ENG 6-9
        p <- 0
        load constant 4
df_n:   p <- 0
        a - c -> a[p]		; A[0] := n
        delayed rom @17
        jsb get_reg_3f
        register -> c 14
        p <- 5
        load constant 2		; FIX: 2 2
        load constant 2
        if 0 = s 7
          then go to df_m
        p <- 5
        load constant 0		; SCI: 0 0
        load constant 0
df_m:   if 0 = s 4
          then go to df_w
        p <- 5
        load constant 4		; ENG: 4 0
        load constant 0
df_w:   c -> register 14
        delayed rom @17
        go to L7462
        .fillnop @1000

; ------------------------------------------------------------------
; following code matches 67 at address S1143
; ------------------------------------------------------------------

S1000:  c -> a[x]
        if b[s] = 0
          then go to L1004
S1003:  a - 1 -> a[xs]
L1004:  p <- 12
        shift right c[wp]
L1006:  if c[xs] = 0
          then go to L1013
        shift right a[m]
        c - 1 -> c[xs]
        if n/c go to L1006
L1013:  shift right c[wp]
        shift right c[wp]
        shift right c[wp]
        return

S1017:  jsb S1000
        p <- 3
        shift left a[w]
        0 -> c[m]
L1023:  if c[s] = 0
          then go to L1031
        p + 1 -> p
        a - 1 -> a[p]
        c - 1 -> c[s]
        if n/c go to L1023
L1031:  if c[xs] = 0
          then go to L1036
        c - 1 -> c[xs]
        p + 1 -> p
        go to L1031

L1036:  shift right a[wp]
        load constant 3
        b exchange c[w]
        return


clear_misc_flags:
	0 -> s 4
        0 -> s 6
        0 -> s 7
        0 -> s 8
        0 -> s 10
        0 -> s 13
        return


S1051:  p <- 2
        load constant 6
        load constant 2
        c -> a[w]
        p <- 1
        load constant 3
        c -> data address
        register -> c 13
        if c[x] = 0
          then go to L1071
        c + 1 -> c[xs]
        if a >= c[xs]
          then go to L1100
        0 -> c[xs]
        c + 1 -> c[p]
        if n/c go to L1100
L1071:  p <- 1
L1072:  c + 1 -> c[p]
        if a >= c[p]
          then go to L1100
        0 -> c[p]
        if 1 = s 3
          then go to L1072
L1100:  c -> register 13
        return

; ------------------------------------------------------------------
; preceding code matches 67 at different address
; ------------------------------------------------------------------

prt_reg:  nop			; (the 97 fed a blank line first: the book's tapes start with the header)
        nop
        1 -> s 8
        1 -> s 10
        0 -> c[w]
        p <- 12
        load constant 15
        load constant 14
        p <- 3
        load constant 9
        go to L1141

L1115:  m1 -> c
        c -> data address
        data -> c
        b exchange c[w]
        c -> data
        m1 -> c
        delayed rom @00
        jsb chk_key_abort
        p <- 3
        c - 1 -> c[p]
        if n/c go to L1136
        if 1 = s 13
          then go to L1710
        delayed rom @03		; 95C: the second batch is R.0-R.5, registers 0x33-0x38 (prm_sw), not
        go to prm_sw		;   the 97's 0x0a-0x0f
        nop
        nop
L1136:  p <- 10
        c + 1 -> c[p]
        c + 1 -> c[w]
L1141:  c -> data address
        m1 exchange c
        data -> c
        b exchange c[w]
        c -> data
        m1 -> c
        delayed rom @03
        go to L1670

        delayed rom @04
        go to L2261

prstk:  nop			; (the 97 fed a blank line first: the book's tapes start with the header)
        nop
        0 -> c[w]
        p <- 12
        load constant 3
        load constant 7
        load constant 11
        load constant 5
        load constant 7
        load constant 0
        load constant 11
        load constant 4
        1 -> s 8
        delayed rom @03
        go to L1704

; 95C: the error is shown as SEE n, n in register 0x3b C[9] (the rest 0;
; spec section 6). The 97's errors (err0, L1373: improper math) are SEE 5;
; SEE 1-4 come to see_x with n set.
L1172:  delayed rom @17
        jsb get_reg_3f
        0 -> c[w]
        p <- 9
        load constant 5
        c -> register 11
see_x:  delayed rom @17		; 95C: s3 := printer switch at MAN
        jsb sw_man
        if 1 = s 3
          then go to L1177
        jsb S1266

; ------------------------------------------------------------------
; matches L1247 in 67:
; ------------------------------------------------------------------

L1177:  0 -> a[w]
        delayed rom @17		; 95C: SEE n
        jsb get_reg_3f
        register -> c 11	; C[9] = n
        0 -> s 2		; halt
        p <- 13
        load constant 5		; S
        load constant 14	; E
        load constant 14	; E
        load constant 15	; (blank)
        p <- 8
        binary
        c - 1 -> c[wp]
        a exchange c[w]
        b exchange c[w]
        display off
        display toggle
        m1 exchange c
        p <- 2
        load constant 4
L1221:  c - 1 -> c[x]
        if n/c go to L1221

        display toggle		; flush PICK keyboard buffer
        a exchange b[w]
        a - 1 -> a[p]
L1226:  delayed rom @00
        jsb get_pick_keycode
        a - 1 -> a[p]
        if n/c go to L1226
        0 -> a[w]                ; no flush counter in the SEE display punctuation mask
        a exchange b[w]
        display toggle

        m1 exchange c
L1236:  jsb sw_prgm_02		; 95C: s3 := PRGM
        if 0 = s 3
          then go to L1250

        0 -> s 5		; paper advance button pressed?
        if 0 = s 5
          then go to L1257

        0 -> s 3		; check for key pressed
        pick key?
        if 0 = s 3
          then go to L1236

L1250:  jsb sw_prgm_02		; 95C: s3 := PRGM

        0 -> s 5		; paper advance button pressed?
        if 0 = s 5
          then go to L1257
	
        pick key?		; check for key pressed
        if 0 = s 3
          then go to L1250
	
L1257:  display toggle
        b exchange c[w]
        nop			; 95C: no card reader
        delayed rom @00		; discard keycode
        jsb get_pick_keycode
        delayed rom @00
        go to L0064

S1266:  delayed rom @07		; 95C: the error line, SEE n (the 97 printed ERROR): bank 2, 95c-lab.asm; it waits
        go to S3764		;   for the printer and prints it, and returns to S1266's caller (two stack levels: no jsb)
; the end of Sigma+ and Sigma-: an overflow of any of the six sums ($over0 set s3) leaves them stored saturated;
; X is n and SEE 6 is shown (OH PDF 92 / p. 88); otherwise as the 97 ended it
sig_end: if 1 = s 3
          then go to sig_ovf
        delayed rom @00
        go to L0100
sig_ovf: 0 -> s 9
        b exchange c[w]
        delayed rom @03
        go to see6b
	.fillnop @1310

; ------------------------------------------------------------------
; code matches 67 at L1324
; ------------------------------------------------------------------

; card insertion detected in main loop

L1310:  jsb clear_misc_flags
        delayed rom @07
        go to L3770


L1313:  p <- 2			; wait for printer to home
        display off

L1315:  p + 1 -> p

L1316:  0 -> s 3
        pick print cr?
        if 1 = s 3
          then go to L1346
        c + 1 -> c[s]
        if n/c go to L1316

        if p # 2
          then go to L1315

        pick print cr?
        if 1 = s 3
          then go to L1346

        pick print home?
        if 1 = s 3
          then go to L1335

        go to L1315

L1335:  if 0 = s 8
          then go to L1177
        if 0 = s 10
          then go to L1346

        m1 -> c
        c -> data address
        data -> c
        b exchange c[w]
        go to L1177

L1346:  p <- 13
        load constant 15
        return

sw_prgm_02:			; 95C: one-word call to sw_prgm from this block
        delayed rom @17
        go to sw_prgm
halt_step: delayed rom @00
        jsb incpc
        p <- 3
        delayed rom @14
        go to g_break
        .fillnop @1366		; (bst and the entries after it are pinned)

; ------------------------------------------------------------------
; code almost matches 67 after this point
; ------------------------------------------------------------------

bst:    1 -> s 3
L1367:  jsb S1051
        delayed rom @00
        go to L0044

err0:   b exchange c[w]
L1373:  go to L1172

op_prstk:
	go to prstk

op_preg:
	go to prt_reg

        nop
        nop

op_space:
	jsb S1631
        jsb S1442
        delayed rom @00
        go to L0076             ; OH p. 122: SPACE terminates digit entry

op_prtx:
	jsb f8_tc_03		; 95C: f8 := 0
        binary
        0 -> s 8
        0 -> c[w]
        c - 1 -> c[w]
        p <- 4
        jsb S1622
        p <- 2
        if 1 = s 12
          then go to L1421
        load constant 13
        load constant 13
        load constant 13
L1421:  jsb S1633
        0 -> s 6
L1423:  delayed rom @17
        jsb get_reg_3f
        a exchange b[w]
        a -> b[w]
        if 1 = s 12
          then go to L1433
L1431:  delayed rom @04
        jsb S2007
L1433:  jsb S1444
        if 1 = s 6
          then go to L1607
L1436:  0 -> s 12
        if 0 = s 8
          then go to L0124
        go to L1675

S1442:  delayed rom @02		; wait for printer to home
        go to L1313

S1444:  c -> a[x]
        delayed rom @02
        jsb S1003
        a exchange c[m]
        a exchange c[w]
        0 -> c[ms]
        c - 1 -> c[ms]
        p <- 0
        if a[p] # 0
          then go to L1464
        p <- 2
        if c[xs] = 0
          then go to L1541
        load constant 11
L1462:  jsb S1442
        pick print 3
L1464:  register -> c 14
        p <- 4
L1466:  shift right c[w]
        p - 1 -> p
        if p # 0
          then go to L1466
        if c[p] = 0
          then go to L1476
        go to L1534		; Pad to the FIX digits also a keyed number with an exponent (A[1:0] = 0
        nop			;   then); the book prints 15.60+12, 1.00+06 (OH PDF 45, 46, 71, 77)
L1476:  a exchange c[m]
        0 -> c[s]
        p <- 13
        if b[s] = 0
          then go to L1543
        load constant 11
        go to L1510

L1505:  shift right c[w]
        p - 1 -> p
        c - 1 -> c[s]
L1510:  a - 1 -> a[s]
        if n/c go to L1505
        if p # 2
          then go to L1516
        p <- 4
        load constant 14
L1516:  p <- 1
L1517:  p + 1 -> p
        a - 1 -> a[xs]
        if n/c go to L1517
        shift right c[wp]
        load constant 10
        shift right c[w]
        c - 1 -> c[s]
        shift right c[w]
        jsb S1442
        pick print 3
        return

L1532:  a - 1 -> a[s]
        a + 1 -> a[xs]
L1534:  if a >= c[xs]
          then go to L1476
        if a[s] # 0
          then go to L1532
        go to L1476

L1541:  load constant 12
        go to L1462

L1543:  load constant 14
        go to L1510

; ------------------------------------------------------------------
; code matches 67 at L1755 - not used in 97?
; ------------------------------------------------------------------

L1545:			; (was an .equ in another 97 source file)
        c - 1 -> c[xs]
        0 -> s 8
        b exchange c[w]
        m1 exchange c
        b exchange c[w]
        delayed rom @04
        go to L2261

; ------------------------------------------------------------------
; code matches 67 before this point
; ------------------------------------------------------------------
	
L1554:			; (was an .equ in another 97 source file)
        c -> a[w]
        m1 exchange c
        delayed rom @02
        jsb clear_misc_flags
        if 1 = s 11		; program mode?
          then go to insert	;   yes, go insert the instruction
        if 1 = s 3
          then go to L1611

        jsb sw_man_03		; MAN mode? (95C: s3 := MAN)
        if 1 = s 3
          then go to L1610	;   yes, don't print

; function is being executed in NORM or TRACE mode, print mnemonic
        p <- 4			; 95C: the symbol, right-justified (bank 3; it waits and prints)
        delayed rom @16
        jsb g_prt
        1 -> s 6
        if 1 = s 3		; pt_norm leaves s3 = 1 for PRINT x, which prints no symbol (OH PDF 80-81:
          then go to L1607	;   the tape shows only the value and ***); s6 is cleared there

        if 1 = s 12
          then go to L1423
        delayed rom @01		; 95C: s3 := f8, f8 := 0
        jsb f8_tc
        if 1 = s 3
          then go to L1423
        p <- 2
        jsb S1622
        jsb S1442
        pick print 3
L1607:  0 -> s 6

L1610:  jsb f8_tc_03		; 95C: f8 := 0
L1611:  delayed rom @14
        go to execute		; execute the instruction


S1613:  jsb S1442
        0 -> s 3
L1615:  pick print home?
        if 0 = s 3
          then go to L1615
        pick print 6
        return


S1622:  binary			; set up to print blanks using PRINT 3
        0 -> c[w]		; fill word with 'f' from 13..p+1, 
        c - 1 -> c[w]		;   and 'e' from p..0
L1625:  load constant 14
        if p # 13
          then go to L1625
        return

S1631:  p <- 7			; load c with 'fffffffeeeeeee'
        jsb S1622
S1633:  jsb S1442		; wait for printer to home
        0 -> s 3
L1635:  pick print home?
        if 0 = s 3
          then go to L1635
        pick print 3
        return

key_paper_adv:
	b exchange c[w]
        jsb S1631
        jsb S1442
        delayed rom @00
        go to L0064               ; terminate digit entry as for a keyboard operation (OH p. 123)

see6b:  delayed rom @17		; SEE 6 (storage register overflow; L6765, Sigma+: sig_see6)
        jsb get_reg_3f
        0 -> c[w]
        p <- 9
        load constant 6
        c -> register 11
        delayed rom @02
        go to see_x
        nop

L1656:  p <- 10
        b exchange c[w]
        down rotate
        down rotate
        down rotate
        b exchange c[w]
        0 -> c[wp]
        p <- 11
        shift right c[wp]
        load constant 14
L1670:  delayed rom @07		; 95C: the label of the line (PRINT STACK/REG/SIGMA): bank 2 (95c-lab.asm)
        jsb L3775		;   waits for the printer and prints it
        nop			; (the 97 printed the mnemonic here: jsb S1613)
        1 -> s 8
        go to L1431

L1675:  if 1 = s 10
          then go to L1115
        m1 -> c
        c -> a[w]
        shift left a[m]
        shift left a[m]
        a exchange c[w]
L1704:  m1 exchange c
        m1 -> c
        if c[m] # 0
          then go to L1656
L1710:  nop			; (the 97 fed a blank line here; the book's PRINT STACK/REG/SIGMA tapes have none)
        0 -> s 8
        jsb S1442
        go to L1436

; (the 97's print_prgm_line, L1647 and the code of its listing: dead since PRINT A-D is bank 3's)
prm_sw:	load constant 5		; PRINT REG, after R9: C[3] = 5: six registers more,
        p <- 12
        load constant 3		;   C[12] = 3: they are R.0-R.5 (95c-lab.asm), at 0x33-0x38:
        1 -> s 13
        p <- 1
        load constant 3
        load constant 2		;   C[1:0] = 0x32, one before R.0: L1136 adds 1
        delayed rom @02
        go to L1136

; PRINT SIGMA (0x44): the 97's PRINT REG loop over n, Sigma x, Sigma x^2, Sigma y, Sigma y^2, Sigma xy
; (R.0-R.5, 0x33-0x38), labelled by 95c-lab.asm (C[12] = 7)
prt_sig: nop
        1 -> s 8
        1 -> s 10
        1 -> s 13
        0 -> c[w]
        p <- 12
        load constant 7
        load constant 14
        p <- 3
        load constant 5
        p <- 1
        load constant 3
        load constant 3
        delayed rom @02
        go to L1141
; Save the last-executed position for a keyboard stop (95c-break.asm).
; C is the PC. M1 is free until the fetched instruction is placed there.
fetch_save: m1 exchange c
        register -> c 10
        c -> a[w]
        0 -> c[w]
        c -> data address
        a exchange c[w]
        c -> register 11
        m1 -> c
        c -> register 10
        return
	.fillnop @1764

f8_tc_03:			; 95C: one-word calls from this block
	delayed rom @01
        go to f8_tc
sw_man_03:
	delayed rom @17
        go to sw_man
prt_list: p <- 0		; PRINT A-D (kd_prt): the listing (mode 0), in bank 3 (95c-prt.asm)
        delayed rom @16
        jsb g_prt
        delayed rom @00
        go to L0064		; @1770-@1774; then done, as the 97's listing was
        nop			; @1775-@1776: free
        nop
g_math: bank toggle		; @1777: L.R., y-hat, %Sigma, CLEAR Sigma (bank 1 @2000, 95c-stat.asm)


; ==================================================================
; Formerly 95cx.asm (from 6797.asm): bank 0, @2000-@7777
; ==================================================================

; HP-95C (reconstructed): NOT HP's ROM. HP's HP-95C ROM was never
; dumped. This is Nonpareil's reconstruction from HP's published handbooks
; (doc/native/hp95c-spec.md), derived from Eric Smith's HP-97 sources in
; ncd/67-97 (6797.asm), whose copyright and licence it keeps.
; 67/97 common ROM disassembly
; Copyright 2007, 2008, 2022 Eric Smith <spacewar@gmail.com>


; External references:

; Entry points
;	S2007
;	S2261
;	S2362
;	$over0
;	incpc0
;	L5616
;       del
;	execute
;	get_reg_3f

; Entry points for bank 1:
;	S3764
;	L3766
;	L3767
;	L3770
;	op_wdata_x
;	L3774
;	L3775

; CRC flags:
crc_f2        .equ 2    ; purpose unknown
crc_f3        .equ 3    ; not used in 67
hms_minus     .equ @3350   ; the unused HMS- entry of 6797math.asm: hms_plus (@3346) + 2 (pinned: its addresses are fixed)

	.bank 0
	.org @2000	; from ROM/RAM p/n 1818-0550

L2000:  p <- 6
        0 -> c[w]
        load constant 9
        go to L2014

L2004:  if 0 = s 12
          then go to L2000
        0 -> b[w]
S2007:  p <- 1
        load constant 3
        c -> data address
        0 -> s 3
        register -> c 14
L2014:  decimal
        jsb S2137
        if 1 = s 3
          then go to L2023
        p <- 4
        if c[p] # 0
          then go to L2066
L2023:  jsb S2162
        a exchange c[x]
        c -> a[x]
        p <- 5
        if c[p] = 0
          then go to L2060
        p <- 6
        a + 1 -> a[xs]
L2033:  a - 1 -> a[x]
        if n/c go to L2050
        a - 1 -> a[x]
        c - 1 -> c[p]
        if n/c go to L2055
        c - 1 -> c[s]
L2041:  c - 1 -> c[s]
        0 -> c[p]
L2043:  a - 1 -> a[x]
L2044:  a + 1 -> a[x]
        a + c -> a[x]
        a exchange c[x]
        go to L2060

L2050:  a - 1 -> a[x]
        if n/c go to L2053
        go to L2044

L2053:  a - 1 -> a[x]
        if n/c go to L2033
L2055:  c - 1 -> c[p]
        if n/c go to L2043
        go to L2041

L2060:  c + 1 -> c[xs]
        if n/c go to L2063
        0 - c -> c[x]
L2063:  binary
        0 -> s 3
        return

L2066:  p <- 6
        b -> c[x]
        if c[xs] = 0
          then go to L2124
        p <- 12
L2073:  c + 1 -> c[m]
        if c[p] = 0
          then go to L2107
        c - 1 -> c[p]
        c + 1 -> c[x]
        if n/c go to L2073
        jsb S2162
        if 0 = s 3
          then go to L2105
        c - 1 -> c[m]
L2105:  c + 1 -> c[xs]
        if n/c go to L2063
L2107:  c + 1 -> c[x]
        if n/c go to L2004
        jsb S2233
        if 0 = s 3
          then go to L2004
        c - 1 -> c[m]
        if n/c go to L2105
L2116:  if 1 = s 3
          then go to L2105
        jsb S2162
        if 0 = s 3
          then go to L2105
        c + 1 -> c[x]
L2124:  if c[x] = 0
          then go to L2116
        if c[s] = 0
          then go to L2133
        c - 1 -> c[s]
L2131:  c - 1 -> c[x]
        if n/c go to L2124
L2133:  if c[p] = 0
          then go to L2000
        c - 1 -> c[p]
        if n/c go to L2131
S2137:  c -> a[w]
        0 -> c[w]
        p <- 3
        0 -> a[wp]
        p <- 6
        a exchange c[wp]
        c -> a[p]
L2146:  c - 1 -> c[s]
        a - 1 -> a[p]
        if n/c go to L2146
        c -> a[s]
        p <- 12
L2153:  c - 1 -> c[p]
        a - 1 -> a[s]
        if n/c go to L2153
        return

L2157:  c - 1 -> c[s]
        p <- 6
        c + 1 -> c[p]
S2162:  p <- 3
        c -> a[w]
L2164:  c + 1 -> c[s]
        a - 1 -> a[p]
        if n/c go to L2164
        c - 1 -> c[s]
        0 -> s 3
        p <- 12
        a exchange b[wp]
        a -> b[wp]
        if b[m] = 0
          then go to L2232
        if c[s] = 0
          then go to L2232
        0 - c -> c[s]
        c - 1 -> c[s]
        a exchange c[s]
L2203:  0 -> a[p]
        p - 1 -> p
        a - 1 -> a[s]
        if n/c go to L2203
        a + b -> a[m]
        0 -> a[wp]
        a exchange b[w]
        a -> b[s]
        a -> b[x]
        a exchange b[w]
        if a[m] # 0
          then go to L2232
        shift left a[ms]
L2220:  a + 1 -> a[s]
        shift right a[ms]
        1 -> s 3
        if a[xs] # 0
          then go to L2231
        a + 1 -> a[x]
        if a[xs] # 0
          then go to L2157
        go to L2232

L2231:  a + 1 -> a[x]
L2232:  return

S2233:  0 -> s 3
        a exchange b[w]
        a -> b[w]
        a + b -> a[m]
        if n/c go to L2232
        0 -> a[ms]
        go to L2220

L2242:  if a[x] # 0
          then go to L2245
        a + 1 -> a[x]
L2245:  a - 1 -> a[x]
        a - c -> a[x]
        if n/c go to L2257
        p <- 2
        load constant 1
        load constant 0
        load constant 4
        a - c -> a[x]
        if n/c go to L2257
        a - c -> a[x]
L2257:  a + 1 -> a[x]
        a exchange c[x]
L2261:  decimal
        if c[x] = 0
          then go to L2321
        0 -> c[ms]
        c - 1 -> c[x]
        c -> a[w]
        p <- 2
        load constant 2
        load constant 2
        load constant 4
L2273:  a - c -> a[x]
        if n/c go to L2273
        a exchange c[w]
        0 - c -> c[x]
        c - 1 -> c[x]
        a exchange c[x]
        shift left a[w]
        shift left a[w]
        shift left a[w]
        p <- 3
        load constant 7
        go to L2311

L2307:  binary
        a + 1 -> a[x]
L2311:  decimal
        a - c -> a[ms]
        if n/c go to L2307
        a + c -> a[ms]
        shift left a[x]
        a + 1 -> a[xs]
        shift right a[w]
        a exchange c[w]
L2321:  c -> a[w]
        delayed rom @14
        go to L6240

L2324:  p <- 13
        load constant 2
        load constant 3
        load constant 2
        go to L2376

L2331:  1 -> s 7		; STO i / RCL i: c[m] = I (BCD, 0-19) counted into C[0], decimal
        jsb S2356
        if 0 = s 3
          then go to L2351	; I < 10: R0-R9
        p <- 1			; I >= 10 (the 97's secondary registers 0x30-0x39, which hold the
        load constant 3		;   programs' lengths and the signature): R.0-R.5 are 0x33-0x38,
        load constant 4		;   so C[1:0] = 0x34 and the count, k = I - 10, carries out of C[0]
        p <- 0			;   (decimal) when k >= 6: SEE 7
        jsb S2356
        if 1 = s 3
          then go to L2343
        c - 1 -> c[p]		; 0x33 + k
        nop
        go to L2351
L2343:  delayed rom @15		; SEE 7
        go to see7
        .fillnop @2351
L2351:  m1 exchange c
        b -> c[w]
        m1 exchange c
        delayed rom @14
        go to L6354

S2356:  delayed rom @15
        go to S6716

L2360:  delayed rom @02
        go to L1373

S2362:  decimal
        0 -> c[ms]
        0 -> a[w]
        p <- 1
        if c[p] = 0
          then go to L2412
        c - 1 -> c[p]
        if c[p] = 0
          then go to L2324
        p <- 13
        load constant 1
        load constant 2
L2376:  a exchange c[ms]
        p <- 11
        load constant 7
        p <- 0
L2402:  a - c -> a[ms]
        c - 1 -> c[p]
        if n/c go to L2402
        p <- 11
        load constant 1
L2407:  a - c -> a[ms]
        c - 1 -> c[xs]
        if n/c go to L2407
L2412:  p <- 10
        binary
        a - 1 -> a[wp]
        return

S2416:  if c[m] = 0
          then go to err0_x
        delayed rom @06
        go to S3120

S2422:  delayed rom @06
        go to L3260

S2424:  a exchange c[w]
S2425:  if 0 = s 13
          then go to L2430
S2427:  0 - c - 1 -> c[s]
L2430:  delayed rom @06
        go to addax

; Store register, dealing with overflow if necessary
sto_over:
	jsb $over0
        c -> data
        return

mul_x:  delayed rom @06
        go to mul

$over0: if c[m] # 0
          then go to overf3
        0 -> c[w]
overf3: if c[xs] = 0		; positive exp
          then go to overf4	; zero exp sign, os good
        decimal
        c - 1 -> c[x]		; offset for -100
        c + 1 -> c[xs]
        c - 1 -> c[xs]		; look for 9
        if n/c go to overf1	; bad here
        c + 1 -> c[x]		; unoffset
overf4: return

overf1: p <- 12			; mark as bad news
        c + c -> c[xs]		; too positive or too neg
        if n/c go to overf2	; positive
        0 -> c[w]		; underflow
        go to L2464

overf2: 0 -> c[wp]		; overflow
        c - 1 -> c[wp]		; all 9s
        0 -> c[xs]		; positive exp
        1 -> s 3		; mark as too big or small
L2464:  p <- 13
        return

; select statistical registers (secondary registers
sel_stat_reg:
	p <- 1
        load constant 3
        c -> data address
        return

op_sigma_minus:			; 0x25 Sigma-
	1 -> s 13
op_sigma_plus:			; 0x05 Sigma+
	m2 exchange c
        jsb sel_stat_reg
        register -> c 4
        a exchange c[w]
        m2 -> c
        jsb S2425
        jsb sto_over
        m2 -> c
        c -> a[w]
        jsb mul_x
        a exchange c[w]
        register -> c 5
        jsb S2424
        jsb sto_over
        register -> c 6
        y -> a
        jsb S2424
        jsb sto_over
        y -> a
        a exchange c[w]
        c -> a[w]
        jsb mul_x
        a exchange c[w]
        register -> c 7
        jsb S2424
        jsb sto_over
        y -> a
        m2 -> c
        jsb mul_x
        a exchange c[w]
        register -> c 8
        jsb S2424
        jsb sto_over
        0 -> c[w]
        p <- 12
        c + 1 -> c[p]
        a exchange c[w]
        register -> c 3
        jsb S2424
        jsb sto_over
        delayed rom @02		; the end of Sigma+/-: sig_end (block @02)
        go to sig_end
        nop

op_std_dev:			; 0x23 std dev
	m1 exchange c	
        jsb sel_stat_reg
        0 -> c[w]
        p <- 12
        c + 1 -> c[p]
        a exchange c[w]
        register -> c 3
        jsb S2427
        b exchange c[w]
        b -> c[w]
        m1 exchange c
        if b[m] = 0
          then go to err0_x
        if b[s] = 0
          then go to err0_x
        m2 exchange c
        register -> c 6
L2567:  c -> a[w]
        jsb mul_x
        register -> c 3
        jsb S2416
        register -> c 5
        if 1 = s 13
          then go to L2577
        register -> c 7
L2577:  jsb S2427
        m1 -> c
        jsb S2416
        0 -> c[s]
        jsb S2422
        if 1 = s 13
          then go to L3001
        1 -> s 13
        jsb $over0
        stack -> a
        c -> stack
        register -> c 4
        go to L2567

op_mean:			; 0x22 mean
	b exchange c[w]
        jsb sel_stat_reg
        register -> c 3
        b exchange c[w]
        if b[m] = 0
          then go to err0_x
        m2 exchange c
        register -> c 6
L2624:  a exchange c[w]
        register -> c 3
        jsb S2416
        if 1 = s 13
          then go to L3001
        1 -> s 13
        stack -> a
        c -> stack
        register -> c 4
        go to L2624

	.org @2636	; the shared package starts here, pinned (its addresses are fixed: bank toggles @3764-@3776, del @5717)
	.include "../67-97/6797math.asm"	; the math package, shared with the HP-95C reconstruction

	.org @6000	; from ROM/RAM p/n 1818-0232 (67)
			; and ROM p/n 1818-0233 (97)

; addr 6000: dispatch table for 0x0x..0xfx
        go to L6034		; 0x00..0x0f misc
        go to L6041		; 0x10..0x1f digit entry, divide
        go to L6034		; 0x20..0x2f misc
        go to L6046		; 0x30..0x3f misc
        go to L6046		; 0x40..0x4f misc
        go to L6030		; 0x50..0x5f compares, F? 0-3, ISZ, DSZ
        go to L6040		; 0x60..0x6f DSP 0-9, DSP (i), CF 0-3
        go to L6326		; 0x70..0x7f RCL n
        go to L6266		; 0x80..0x8f STO / n, STO / (i), SF 0-3
        go to L6321		; 0x90..0x9f STO n
        go to L6274		; 0xa0..0xaf STO - n
        go to op_gsb		; 0xb0..0xbf GSB n
        go to L6307		; 0xc0..0xcf STO + n
        go to op_gto		; 0xd0..0xdf GTO n
        go to L6313		; 0xe0..0xef STO * n

L6017:  delayed rom @01		; 0xf0..0xff LBL; 95C: ENG 6-9 (dspf_f)
        go to dspf_f

; execute user instruction in low order byte of m1
execute:
	m1 -> c	
        c -> a[x]
        0 -> a[xs]
        b -> c[w]
        p <- 12
        0 -> s 3
        a -> rom address		; @6000-63777

; 0x50..0x5f compares, F? 0-3, ISZ, DSZ

; 95C: @6030 is the bank toggle to the label search (bank 1 @6031, twin of
; this word); the 97's L6030 is below (op_gto), going on to L6034.
g_scn:  bank toggle		; @6030
        nop
g_break: bank toggle            ; @6032: checkpoint/inspect the interrupted step
        .fillnop @6034

L6034:  decimal			; 0x00..0x0f, 0x20..0x2f misc
        shift left a[x]
        delayed rom @15
        a -> rom address		; @6400-6777

; 0x60..0x6f DSP 0-9, DSP (i), CF 0-3

L6040:  1 -> s 6

; 0x10..0x1f digit entry, divide

L6041:  p <- 0
        load constant 10	; check for 0-9
        p <- 0
        delayed rom @17
        go to L7476

; 0x30..0x4f misc

L6046:  decimal
        shift left a[x]
        delayed rom @16
        a -> rom address	; dispatch table at T7060

; 95C: GTO n (0xd0-0xd9), GSB n (0xb0-0xb9) and JUMP X n (the bytes
; 0xa_-0xe_ with a low digit a-f, 95c-steps.tsv; 0xa_, 0xc_ and 0xe_ come
; through S6335). The 97's search of all memory was here; the label is
; searched within one program (spec section 5, D4, D5; SEE 4).
op_gsb:
op_gto:
L6073:  m1 -> c			; (L6073: the 97's GTO (i), dead)
        c -> a[w]
        0 -> a[xs]
        binary
        0 -> c[w]
        p <- 0
        load constant 10
        p <- 0
        if a >= c[p]
          then go to lb_j	; a-f: JUMP
        0 -> s 8
        p <- 1
        load constant 12
        p <- 1
        if a >= c[p]
          then go to lb_n	; 0xd_: GTO n
        1 -> s 8		; 0xb_: GSB n
lb_n:   0 -> c[w]		; M1 := LBL n (0xf0 + n)
        p <- 0
        a exchange c[p]
        p <- 1
        load constant 15
        m1 exchange c
; The search (95c-search.asm, bank 1 @2000, D24 and D40) goes a register at
; a time: from the step after the PC through this program's last step, then
; from its step 001 round to the PC itself (D4). It leaves the label's PC in
; the PC register (the returns kept) and s3 = 1, or s3 = 0 when there is none.
; M1: [1:0] LBL n, [4:2] the PC the search started from.
lb_s:   display off		; (blank while it searches, D10)
        delayed rom @00
        jsb getpc
        0 -> c[m]
        0 -> c[s]
        c -> a[w]
        shift left a[w]
        shift left a[w]
        m1 -> c
        binary
        a + c -> c[w]
        m1 exchange c
        jsb g_scn		; the search
        if 0 = s 3
          then go to L6240	; none
        if 1 = s 8		; LBL n
          then go to lb_gs
lb_go:  delayed rom @00		; on from the label (GTO n, JUMP)
        go to L0063
L6240:  delayed rom @16		; SEE 4, the PC as it was (see4). (L6240:
        go to see4		;   the 97's GTO . nnn, dead)
L6030:  m1 exchange c		; 0x50..0x5f compares, F? 0-3, ISZ, DSZ (moved
        delayed rom @17		;   here from @6030)
        jsb get_reg_3f
        m1 -> c
        go to L6034
; GSB n running (or SST): push the GSB step, then on from the label. From
; the keyboard: run from the label, the returns forgotten (OH PDF 175).
lb_gs:  delayed rom @00
        jsb getpc
        c -> a[w]
        if 1 = s 2
          then go to lb_ps
        if 1 = s 1
          then go to lb_ps
        0 -> c[w]
        a exchange c[x]
        c -> register 13
        1 -> s 2
        go to lb_go
lb_ps:  m1 -> c
        shift right c[w]
        shift right c[w]	; C[x] = the GSB step
        a exchange c[x]
        m1 exchange c		; M1 := the label's PC
        a exchange c[w]
        c -> register 13
        delayed rom @16
        jsb g_psh		; (pg_push)
        delayed rom @00
        jsb getpc
        c -> a[w]
        m1 -> c
        a exchange c[x]
        a exchange c[w]
        c -> register 13
        go to lb_go
; JUMP X n: the byte is 0xaa + 16 r + c (r 0-4, c 0-5); 6 r + c = 10 (k - 1)
; + n (95c-steps.tsv), k the programs on to X.
lb_j:   0 -> c[w]
        p <- 1
        load constant 10
        load constant 10
        a - c -> a[x]		; A[1] = r, A[0] = c
        if n/c go to lj_0
        a + c -> a[x]		; 0x8f: ENG 5
ds14:   delayed rom @01
        go to dspf
lj_0:
        0 -> c[w]
        p <- 0
        a exchange c[p]
        shift left a[x]
        a exchange c[p]		; A[2] = r, A[0] = c
        load constant 6
        decimal
        p <- 1
lj_1:   if a[xs] # 0
          then go to lj_2
        go to lj_3
lj_2:   a + c -> a[wp]		; + 6, r times (BCD)
        a - 1 -> a[xs]
        if n/c go to lj_1
lj_3:   0 -> c[w]		; M1 := LBL n
        p <- 0
        a exchange c[p]
        p <- 1
        load constant 15
        m1 exchange c
        shift right a[x]	; P := k
        p <- 1
lj_4:   if a[x] # 0
          then go to lj_5
        delayed rom @16		; X, and its step 000 (pg_jmp)
        jsb g_jmp
        go to lb_s		; the search: from X's step 001
lj_5:   p + 1 -> p
        a - 1 -> a[x]
        if n/c go to lj_4

; The register of STO n, RCL n (S6350): C[1:0] = the step's byte on entry,
; the register's address on return (a leaf; A and P are free there). Digits
; 0-9 are R0-R9 and 0f is I as the 97 has them; 0a-0e are R.0-R.4, which the
; 95C keeps at 0x33-0x37 (spec D33; the 97's A-E are gone): R.k is 0x33 + k,
; R.5 (STO . 5 = fe, RCL . 5 = ff) is 0x38 (dff_r5, below).
dot_map: binary
        p <- 1
        c -> a[wp]		; A[1:0] = the byte
        0 -> a[p]		; A = 0n, n the low digit
        load constant 0		; (p = 1)
        load constant 15	; C[1:0] = 0f
        p <- 0
        if a >= c[p]
          then go to dm_r	; n = f: the I register
        p <- 0
        load constant 10
        p <- 0
        if a >= c[p]
          then go to dm_m	; n = a-e: R.0-R.4
dm_r:   p <- 1
        a exchange c[wp]	; C[1:0] = 0n
        return
dm_m:   p <- 1
        load constant 2
        load constant 9		; C[1:0] = 29
        p <- 1
        a + c -> c[wp]		; 29 + n = 33-37
        return

        .fillnop @6266

L6266:  jsb S6335		; 0x80..0x8f STO / n, STO / (i), SF 0-3
        if 1 = s 12		; 95C: 0x8a-0x8e ENG 0-4 (the 97's SF 0-3)
          then go to ds14
        delayed rom @05
        jsb S2416
        go to L6302

L6274:  jsb S6335
        if 1 = s 12
          then go to op_gsb
        0 - c - 1 -> c[s]
L6300:  delayed rom @06
        jsb addax
L6302:  delayed rom @05
        jsb $over0
        if 1 = s 3
          then go to L6765
        go to L6322

L6307:  jsb S6335
        if 1 = s 12
          then go to op_gto
        go to L6300

L6313:  jsb S6335
        if 1 = s 12		; 95C: 0xea-0xef are JUMP X n
          then go to op_gto
        delayed rom @06
        jsb mul
        go to L6302

L6321:  jsb S6350		; 0x90..0x9f STO n
L6322:  c -> data
        m1 -> c
        delayed rom @00
        go to L0073

L6326:  jsb S6350		; 0x70..0x7f RCL n
L6327:  if 0 = s 9		; stack lift if enabled
          then go to L6332
        c -> stack
L6332:  a exchange c[w]
        delayed rom @00
        go to op_done

S6335:  a exchange c[x]
        c -> a[x]
        p <- 0
        c + 1 -> c[p]
        if n/c go to L6344
        go to op_gto		; 95C: 0x8f ENG 5; af cf ef JUMP (the 97's
        nop			;   STO / - + x (i))

L6344:  load constant 10
        1 -> s 12
        if a >= c[x]
          then go to L6362
S6350:  b -> c[w]
        m1 exchange c
        jsb dot_map		; 95C: the register of the step's byte
        nop
L6354:  c -> data address
        data -> c
        a exchange b[w]
        a exchange c[w]
        decimal
        0 -> s 12
L6362:  return


clear_return_stack:
	delayed rom @16		; 95C: to this program's step 000 (pg_crs)
        go to g_crs
        nop


op_pause:			; 0x20 PAUSE
        0 -> s 12		; 95C: no pause flag; pause_go starts the
        nop                     ;   pause loop (stack lift unchanged)
        delayed rom @01
        go to pause_go
        nop

L6373:  if 1 = s 3
          then go to L7256
        delayed rom @00
        go to L0114

        nop

; addr 6400: dispatch table for 0x00..0x0f
        go to op_rs		; 0x00 R/S
        go to op_1_over_x	; 0x01 1/x
        go to op_x_squared	; 0x02 x^2
        go to op_sqrt		; 0x03 sqrt(x)
        go to op_percent_x	; 0x04 %
        go to op_sigma_plus_x	; 0x05 Sigma+
        go to op_y_to_x		; 0x06 y^x
        go to op_ln		; 0x07 ln
        go to op_e_to_x_x	; 0x08 e^x
        go to op_r_to_p_x	; 0x09 R->P
        go to op_sin		; 0x0a sin
        go to op_cos		; 0x0b cos
        go to op_tan		; 0x0c tan
        go to op_p_to_r_x	; 0x0d R<-P
        go to op_rtn_x		; 0x0e RTN

        delayed rom @06		; 0x0f RCL Sigma
        go to op_rcl_sigma

op_1_over_x:
	delayed rom @05		; 0x01 1/x
        jsb S2636
        go to L6426

op_x_squared:
	delayed rom @06		; 0x02 x^2
        jsb S3112
L6426:  delayed rom @00
        go to op_done

op_abs: m2 exchange c		; 0x26 ABS - save Lastx
        m2 -> c
        0 -> c[s]		; make positive
        go to L6426

op_pause_x:
	delayed rom @14		; 0x20 PAUSE
        go to op_pause

op_percent_x:
	delayed rom @05		; 0x04 %
        go to op_percent

; addr 6440: dispatch table for 0x20..0x3f
        go to op_pause_x	; 0x20 PAUSE
        go to op_fact_x		; 0x21 n!
        go to op_mean_x		; 0x22 mean
        go to op_std_dev_x	; 0x23 std dev
        go to op_pct_chg_x	; 0x24 %CH
        go to op_sigma_minus_x	; 0x25 Sigma-
        go to op_abs		; 0x26 ABS
        go to op_log		; 0x27 Log
        go to op_10_to_x	; 0x28 10^x
        go to op_int		; 0x29 INT
        go to op_arcsin		; 0x2a arcsin
        go to op_arccos		; 0x2b arccos
        go to op_arctan		; 0x2c arctan
        go to op_frac		; 0x2d FRAC
        go to op_rnd		; 0x2e RND

        p <- 2			; 0x2f (95C: GTO C)
        go to g_gbc

op_sqrt:
	delayed rom @06		; 0x03 sqrt(x)
        jsb sqrt
        go to L6426

op_sigma_plus_x:
	delayed rom @05		; 0x05 Sigma+
        go to op_sigma_plus

op_e_to_x_x:
	delayed rom @07		; 0x08 e^x
        go to op_e_to_x

op_r_to_p_x:
	delayed rom @10		; 0x09 R->P
        go to op_r_to_p

op_p_to_r_x:
	delayed rom @12		; 0x0d R<-P
        go to op_p_to_r

op_y_to_x:
	stack -> a		; 0x06 y^x
        c -> stack
        a exchange c[w]
        1 -> s 10
op_log: 1 -> s 6		; 0x27 Log
op_ln:  1 -> s 8		; 0x07 Ln
        delayed rom @10
        go to L4044

op_cos: 1 -> s 10		; 0x0b cos
op_sin: 1 -> s 6		; 0x0a sin
op_tan: delayed rom @12		; 0x0c tan
        go to trig

op_rnd:	p <- 1			; 95C: 0x2e GTO b, 0x2f GTO C (the 97's RND
g_gbc:  delayed rom @16		;   and spare were here)
        go to g_gto
        nop

op_rtn_x:
	delayed rom @16		; 0x0e RTN
        go to op_rtn

op_fact_x:
	delayed rom @06		; 0x21 n!
        go to op_fact

; addr 6520: dispatch table for 0x50..0x5f
        go to op_x_ne_y		; 0x50 x!=y
        go to op_x_eq_y		; 0x51 x=y
        go to op_x_gt_y		; 0x52 x>y
        go to op_x_ne_0		; 0x53 x!=0
        go to op_x_eq_0		; 0x54 x=0
        go to op_x_gt_0		; 0x55 x>0
        go to op_x_lt_0		; 0x56 x<0
        go to op_x_le_y		; 0x57 x<=y

        go to dsp15		; 0x58 (95C: SCI 6)
        go to dsp15		; 0x59 (95C: SCI 7)
        go to dsp15		; 0x5a (95C: SCI 8)
        go to dsp15		; 0x5b (95C: SCI 9)

        1 -> s 4		; 0x5c ISZ
        go to op_isz_dsz	; 0x5d ISZ (i) (95C: CLEAR STACK, cl_x)

        1 -> s 4		; 0x5e DSZ
        1 -> s 13		; 0x5f DSZ (i) (95C: CLEAR SIGMA, cl_x)


; ISZ (s13=0) or DSZ (s13=1)
; arg is I if s4=1, (i) if s4=0

op_isz_dsz:  0 -> c[w]
        c -> data address
        register -> c 15
        if 0 = s 4		; 95C: the (i) forms are CLEAR STACK and
          then go to cl_x	;   CLEAR SIGMA (cl_x)
        a exchange c[w]
L6546:  delayed rom @05
        go to L2645

cl_sig: delayed rom @16		; 95C: CLEAR SIGMA (0x5f): s_math, on to bank 1
        go to s_math		;   (A still holds the opcode, 0x5f0)

op_x_eq_y:			; 0x51 x=y
	y -> a
        a - c -> c[w]
op_x_eq_0:			; 0x54 x=0
	if c[w] = 0
          then go to noskip
        go to skip

op_x_ne_y:			; 0x50 x!=y
	y -> a
        a - c -> c[w]
op_x_ne_0:			; 0x53 x!=0
	if c[w] # 0
          then go to noskip
skip:   delayed rom @00
        jsb incpc
        0 -> s 3
noskip: m1 -> c
        delayed rom @00
        go to neutral_c

op_x_le_y:			; 0x57 x<=y
	y -> a
        1 -> s 13
        go to L6576

op_x_gt_y:			; 0x52 x>y
	y -> a
        a exchange c[w]
L6576:  0 - c - 1 -> c[s]
        delayed rom @06
        jsb addax
        go to op_x_gt_0

op_x_lt_0:			; 0x56 x<0
	0 - c - 1 -> c[s]
op_x_gt_0:			; 0x55 x>0
	if c[m] # 0
          then go to L6610
        if 1 = s 13
          then go to noskip
        go to skip

L6610:  if c[s] = 0
          then go to noskip
        go to skip


; On entry, P contains (3 - flag number)
op_flag_test:			; 95C: no flags; SCI 6-9 (0x58-0x5b) instead
dsp15:  shift right a[x]	;   (the rest of the 97's F? is not used)
        delayed rom @01
        go to dspf
        nop
        if p = 3
          then go to L6624
        load constant 0
        p + 1 -> p
        c -> data
L6624:  if a[p] # 0
          then go to noskip
        go to skip

L6627:  shift right c[m]
        shift right c[m]
        jsb S6740
        jsb S6716
        a exchange c[w]
        delayed rom @17
        go to L7462

op_mean_x:
	delayed rom @05		; 0x22 mean
        go to op_mean

op_std_dev_x:
	delayed rom @05		; 0x23 std dev
        go to op_std_dev

op_pct_chg_x:
	delayed rom @05		; 0x24 %CH
        go to op_pct_chg

op_10_to_x:
	1 -> s 8		; 0x28 10^x
        delayed rom @07
        go to L3546

op_sigma_minus_x:
	delayed rom @05		; 0x25 Sigma-
        go to op_sigma_minus

op_arccos:
	1 -> s 10		; 0x2b arccos
op_arcsin:
	1 -> s 6		; 0x2a arcsin
op_arctan:
	1 -> s 13		; 0x2c arctan
        delayed rom @11
        go to inv_trig

op_int:
	jsb S6671		; 0x29 INT
        0 -> c[wp]
        a exchange c[x]
        go to L6426

op_frac:
	jsb S6671		; 0x2d FRAC
        0 -> a[x]
        delayed rom @06
        jsb S3235
        c - 1 -> c[x]
        a exchange c[m]
        go to L6426

S6671:  delayed rom @16
        go to L7036

; indirect (s10=0 for STO/RCL, s10=1 for GTO/GSB)
S6673:  0 -> c[w]		; get I register
        c -> data address
        register -> c 15
S6676:  p <- 7
L6677:  p - 1 -> p
        shift right c[m]
        if p # 0
          then go to L6677
        if c[xs] = 0
          then go to L6706
        0 -> c[w]
L6706:  if 1 = s 10
          then go to L6773

; indirect STO/RCL
        if 1 = s 6
          then go to L6627
        shift right c[m]
        jsb s7chk		; 95C: I < 10 only (SEE 7)
        delayed rom @04
        go to L2331

S6716:  0 -> s 3
        if c[m] = 0
          then go to L6731
        decimal
        c - 1 -> c[m]
        if 1 = s 7
          then go to S6726
        binary
S6726:  c + 1 -> c[p]
        if n/c go to S6716
        1 -> s 3
L6731:  return

S6732:  if c[x] = 0
          then go to L6743
        c - 1 -> c[x]
S6735:  if c[x] = 0
          then go to L6744
        c - 1 -> c[x]
S6740:  if c[x] = 0
          then go to L6745
        go to L6767

L6743:  shift right c[m]
L6744:  shift right c[m]
L6745:  p <- 0
        return

; 95C: the 97's GSB/GTO (i) (L6747, L6773: no such 95C functions) were
; here. STO i and RCL i: I >= 10 (its exponent not 0) is SEE 7 for now; I
; 10-15 become R.0-R.5 in phase 4 (spec section 4). Without this, I 10-19
; would reach the 97's secondary registers 0x30-0x39, which hold the
; programs' lengths and the Continuous Memory signature.
s7chk:  if c[x] # 0
          then go to s7hi
        shift right c[m]	; (as S6735 does for I < 10)
        p <- 0
        return
s7hi:   c - 1 -> c[x]		; I >= 10: only 10-19 are looked at (L2331), a larger exponent is SEE 7
        if c[x] # 0
          then go to see7
        p <- 0			; c[m] = the two digits, as BCD
        return
see7:   delayed rom @16		; SEE 7 (see7b, block 16)
        go to see7b
L6765:  c -> data		; storage arithmetic overflow (OH PDF 70-71): the operation is performed, the register
        m1 -> c			;   holds 9.999999999E99 ($over0 left that in C), X is back, and SEE 6 is shown
        b exchange c[w]
        delayed rom @03
        go to see6b
L6767:  delayed rom @02
        go to L1373

op_rs:  delayed rom @00		; 0x00 R/S
        go to run_stop

; 95C: the 97's ISZ (i) and DSZ (i) bytes (0x5d, 0x5f; s13 = DSZ) are
; CLEAR STACK and CLEAR SIGMA (cl_sig). CLEAR STACK clears X, Y, Z and T,
; lift unchanged (L0076). L6773 (the 97's GTO/GSB (i), from S6673 with
; s10) is never reached.
L6773:
cl_x:   if 1 = s 13
          then go to cl_sig
        clear regs
        delayed rom @00
        go to L0076
s_math: delayed rom @03		; @7000: L.R. 0x46, %Sigma 0x45, y-hat 0x4c, CLEAR Sigma
        go to g_math		;   0x5f: bank 1 (95c-stat.asm); A = the opcode << 4
see7b:  delayed rom @17		; @7002: SEE 7 (see7, block @15)
        jsb get_reg_3f
        0 -> c[w]
        p <- 9
        load constant 7
        c -> register 11
        delayed rom @02
        go to see_x
        nop			; @7013-@7014: free
        nop

; 95C: the 97's FIX, ENG and SCI (0x34, 0x33, 0x36: GTO d and the
; user-key calls now) were here; dspf sets the mode with its digits.
; Continuous Memory keeps the trig mode (spec section 1): op_rad, op_deg
; and op_grad come here with C[3] = 0 DEG, 1 RAD, 2 GRD, which goes to
; 0x3e C[3] (the 97's flag F0); pw_trg reads it at power-on. (The table
; at @7060 below is reached by its position: these 13 words stay.)
trg_sv: c -> a[w]
        delayed rom @17
        jsb get_reg_3f
        register -> c 14
        p <- 3
        a exchange c[p]
        c -> register 14
        go to L7313
        nop
        nop
        nop
        nop
        nop

op_done_b_x:  delayed rom @00
        go to op_done_b

op_prtx_x:	
	delayed rom @03		; 0x35 PRTx
        go to op_prtx

L7036:  jsb save_lastx_2
        c -> a[w]
        if c[xs] = 0
          then go to L7044
        c + 1 -> c[x]
        return

L7044:  c + 1 -> c[x]
L7045:  if c[x] = 0
          then go to L7054
        c - 1 -> c[x]
        shift left a[m]
        p - 1 -> p
        if a[m] # 0
          then go to L7045
L7054:  return

op_merge:			; 0x45 MERGE
	nop			; 95C: no card reader, no merge flag
        delayed rom @00
        go to L0125

; addr 7060: dispatch table for 0x30..0x4f
        go to op_x_exch_y	; 0x30 x<>y
        go to op_roll_down	; 0x31 RDN
        go to op_clx		; 0x32 CLx
        go to g_gd		; 0x33 (95C: GTO d)
        go to g_cA		; 0x34 (95C: A, a user-key call)
        go to op_prtx_x		; 0x35 PRTx
        go to g_cb		; 0x36 (95C: b)
        go to op_plus		; 0x37 +
        go to op_minus		; 0x38 -
        go to op_multiply	; 0x39 *
        go to g_cC		; 0x3a (95C: C)
        go to g_cd		; 0x3b (95C: d)
        go to op_h_to_hms	; 0x3c H->HMS
        go to op_hms_to_h	; 0x3d H<-HMS
        go to op_sto_ind	; 0x3e STO (i)
        go to op_rcl_ind	; 0x3f RCL (i)
        go to op_hms_plus	; 0x40 HMS+
        go to op_space_x	; 0x41 SPACE
        go to op_prstk_x	; 0x42 PRSTK
        go to op_lastx		; 0x43 LASTx
        go to op_prsig_x	; 0x44 PRINT SIGMA
        go to s_math		; 0x45 %Sigma
        go to s_math		; 0x46 L.R.
        go to op_roll_up	; 0x47 R^
        go to op_pi		; 0x48 Pi
        go to op_deg		; 0x49 DEG
        go to op_rad		; 0x4a RAD
        go to op_grad		; 0x4b GRAD
        go to s_math		; 0x4c y-hat (the 97's P<>S, which would
				;   swap R0-R9 with 0x30-0x39, is dead)
        go to op_clr_reg	; 0x4d CLREG
        go to op_preg_x		; 0x4e PREG
        go to op_hms_minus	; 0x4f H.MS-

op_preg_x:
	delayed rom @02		; 0x4e PREG
        go to op_preg

op_h_to_hms:			; 0x3c H->HMS
	1 -> s 8
op_hms_to_h:			; 0x3d H<-HMS
	jsb save_lastx_2
        delayed rom @06
        go to hms_conv

op_rcl_ind:			; 0x3f RCL (i)
	delayed rom @15
        jsb S6673
        delayed rom @14
        go to L6327

op_plus:			; 0x37 +
	jsb save_lastx_2
        go to L7136

op_minus:			; 0x38 -
	jsb save_lastx_2
        0 - c - 1 -> c[s]	; negate
L7136:  stack -> a
        delayed rom @06
        jsb addax
        go to op_done_x


op_multiply:			; 0x39 *
	delayed rom @06
        jsb mulxy
        go to op_done_x


save_lastx_2:  m2 exchange c
        m2 -> c
        return

op_hms_plus:			; 0x40 HMS+
	b exchange c[w]
        delayed rom @06
        go to hms_plus

op_lastx:			; 0x43 LASTx
	jsb cond_stack_lift
        m2 -> c
        go to op_done_x


op_wdata_x2:
	delayed rom @07		; 0x44 WDATA
        go to op_wdata_x


op_x_exch_i:			; 0x46 x<>I
	0 -> c[w]
        c -> data address
        register -> c 15	; get I into C
        b exchange c[w]		; move I into B, X into C
        c -> register 15	; save prev X into I
        go to op_done_b_x


cond_stack_lift:
	if 0 = s 9		; stack lift if enabled
          then go to L7171
        c -> stack
L7171:  return


op_pi:  jsb cond_stack_lift	; 0x48 Pi
        delayed rom @12		; get pi/4
        jsb trc10
        c + c -> c[w]		; multiply by 4
        c + c -> c[w]
        shift right c[w]	; position appropriately
        c + 1 -> c[m]		; round
        0 -> c[x]		; clear exponent
        go to op_done_x


op_rad: 1 -> s 0		; 0x4a RAD
        0 -> s 14
        0 -> c[w]
        p <- 3
        load constant 1
        go to trg_sv

op_deg: 0 -> s 0		; 0x49 DEG
        0 -> s 14
        0 -> c[w]
        go to trg_sv

op_grad:			; 0x4b GRAD
	0 -> s 0
        1 -> s 14
        0 -> c[w]
        p <- 3
        load constant 2
        go to trg_sv		; 95C: the trig mode is kept

op_clr_reg:			; 0x4d CLREG
	delayed rom @00
        go to clr_reg_x

op_pri_exch_sec:		; 0x4c P<>S - save X in m1
	m1 exchange c
        0 -> c[w]		; start at address 0
L7217:  p <- 1			; block 0
        0 -> c[p]
        c -> data address
        b exchange c[w]
        data -> c
        a exchange c[w]
        b -> c[w]
        load constant 3		; block 3
        c -> data address
        data -> c
        a exchange c[w]
        c -> data
        b -> c[w]
        c -> data address
        a exchange c[w]
        c -> data
        b -> c[w]
        c + 1 -> c[p]
        if n/c go to L7217

        m1 exchange c		; restore X from m1
        delayed rom @00
        go to L0073


op_x_exch_y:			; 0x30 x<>y
	stack -> a
        c -> stack
        a exchange c[w]
        go to op_done_x


op_clx: 0 -> b[w]		; 0x32 CLx
        0 -> s 9		; disable stack lift
        delayed rom @01		; 95C: s3 := f8, f8 := 0 (f8_tc)
        jsb f8_tc
        if 0 = s 12
          then go to L6373
L7256:  delayed rom @01		; 95C: f8 := 1, on to L0076
        go to f8_set_76




op_rtn: b exchange c[w]		; 0x0e RTN
        p <- 1			; get stack register
        load constant 3
        c -> data address
        register -> c 13
        if 1 = s 1		; single-step?
          then go to L7300	;   yes, do it
        if 0 = s 2		; running?
          then go to clear_return_stack	;   no, kill return stack
L7300:  0 -> c[s]		; shift stack to the right
        shift right c[w]
        shift right c[w]
        shift right c[w]
        if c[w] # 0		; stack empty?
          then go to L7310
halt_x: delayed rom @00		;   yes, halt
        go to halt

L7310:  go to g_rtn		; 95C: pg_rtn writes the stack back, and
op_hms_minus:			;   this program is the caller's again
        delayed rom @06		; 0x4f H.MS-: the 97's unused HMS- entry, 2 words
        go to hms_minus		;   after hms_plus (save LAST x, negate x, on as HMS+)
L7313:  delayed rom @00		; angle mode set, stack lift unchanged
        go to neutral_b


L7315:  decimal
        b -> c[w]
        delayed rom @06
        jsb S3114
        go to op_done_x


; 95C: the 97's D->R and R->D (@7322-@7362; not 95C functions) were here.
; The user-key call steps (0x34 A, 0x36 b, 0x3a C, 0x3b d) and GTO d (0x33)
; come here from the dispatch table @7060: P := the program (0-3).
g_cA:   p <- 0			; @7322
        go to g_cal
g_cb:   p <- 1
        go to g_cal
g_cC:   p <- 2
        go to g_cal
g_cd:   p <- 3
        go to g_cal
g_gd:   p <- 3
        go to g_gto
see4:   0 -> c[w]		; 95C: SEE 4, a missing label (op_gto;
        p <- 9			;   block 3 selected)
        load constant 4
        c -> register 11
        delayed rom @02
        go to see_x
op_prsig_x: delayed rom @03	; @7344: 0x44 PRINT SIGMA (prt_sig)
        go to prt_sig
        nop
        nop
g_prt:  bank toggle		; @7350: PRINT A-D (bank 1 @7351 is bank3 on)
g_dsp:  bank toggle		; @7351: the PRGM step display (bank 1 @7352 is bank2 on)
; Entries to bank 1: a bank toggle at @N continues in bank 1 at @N+1,
; whose twin (95c.asm, after 95c-keyh16.asm) goes on to the routine.
g_run:  bank toggle		; @7352: the end of a program (pg_run)
g_rtn:  bank toggle		; @7353: RTN, the 97 popped (pg_rtn)
g_gto:  bank toggle		; @7354: GTO A-d, P = the program (pg_gto)
g_cal:  bank toggle		; @7355: the user-key calls (pg_cal)
g_at0:  bank toggle		; @7356: at this program's step 000? (pg_at0)
g_crs:  bank toggle		; @7357: RTN from the keyboard (pg_crs)
g_psh:  bank toggle		; @7360: GSB n pushes a return (pg_push)
g_jmp:  bank toggle		; @7361: JUMP: the program X (pg_jmp)
g_pwr:  bank toggle		; @7362: power-on (pg_pwr)

op_sto_ind:			; 0x3e STO (i)
	delayed rom @15
        jsb S6673
        delayed rom @14
        go to L6322

op_roll_up:			; 0x47 R^
	down rotate
        down rotate
op_roll_down:			; 0x31 RDN
	down rotate

op_done_x:
	delayed rom @00
        go to op_done

op_space_x:
	delayed rom @03		; 0x41 SPACE
        go to op_space

op_prstk_x:
	delayed rom @02		; 0x42 PRSTK
        go to op_prstk


S7400:  jsb get_reg_3f
        p <- 5
        if c[p] # 0
          then go to L7405
        1 -> s 4
L7405:  p <- 11
        if c[p] = 0
          then go to L7411
        1 -> s 7
L7411:  p <- 6
        return


; 0x6a..0x6f: CF 0-3, illegal, DSP (i)
L7413:  a + 1 -> a[p]
        if n/c go to err_17	; 95C: CF is not a 95C function
        delayed rom @15		; do DSP indirect
        go to S6673

; 95C: the 97's CF and SF (the 95C has no flags) became the error exit
; and the entries to the bank 1 switch helpers. Each entry is a bank
; toggle at G whose bank 1 twin at G+1 goes to the helper; a helper's
; return goes back to its page 0 caller, which selects bank 0 again.
err_17: delayed rom @02		; CF, SF: not 95C functions
        go to err0
sw_prgm: bank toggle		; @7421: s3 := PRGM-RUN switch at PRGM
        nop
sw_man: bank toggle		; @7423: s3 := printer switch at MAN
        nop
sw_ntrace: bank toggle		; @7425: s3 := printer switch not at TRACE
L7426:  delayed rom @00
        go to L0074

; 95C: entries to bank 1 (each a bank toggle; its bank 1 twin at the next
; address goes on), the return to bank 0, and a way back to incpc0
g_inc:  bank toggle		; @7430: incpc (pg_inc)
g_ins:  bank toggle		; @7431: insert (pg_ins)
g_gtA:  p <- 0			; @7432: 0x1f GTO A
        delayed rom @16
        go to g_gto		; @7434
        nop			; @7435
        return			; @7436: after b_ret
        delayed rom @05		; @7437: after b_inc97: the 97's incpc
        go to incpc0		; @7440


L7441:  shift left a[x]		; 0x1a..0x1f, 0x6a..0x6f decimal, ENTER, CHS,
                                ; EEX, divide, CF0-3, DSP (i)
        a + 1 -> a[xs]
        a -> rom address		; @7400-7777

L7444:  b exchange c[w]
        0 - c - 1 -> c[s]
        delayed rom @00
        go to op_done

L7450:  delayed rom @16
        go to L7315

        go to L7733
        go to L7773
        go to L7747
        go to L7713
        go to L7450
        go to g_gtA		; 0x1f (95C: GTO A)

; 0x60..0x6f DSP 0-9, DSP (i), CF 0-3

L7460:  delayed rom @01		; 95C: FIX n, SCI n (dspf)
        go to dspf

; DSP 0-9
L7462:  jsb get_reg_3f
        register -> c 14
        p <- 6
        load constant 5
        p <- 6
L7467:  shift left a[w]
        c - 1 -> c[p]
        if n/c go to L7467
        a exchange c[p]
        c -> register 14
        delayed rom @00
        go to L0114

; 0x10..0x1f digit entry, divide,
; 0x60..0x6f DSP 0-9, DSP (i), CF 0-3, continued

L7476:  if 1 = s 6		; 0x60..0x6f?
          then go to L7460	;   yes
        if a >= c[p]		; 0x10..0x19, 0x60..0x69?
          then go to L7441	;   no
        if 1 = s 12
          then go to L7506
        jsb S7651
        go to L7507

L7506:  jsb S7400
L7507:  if 1 = s 4
          then go to L7566
        if c[s] = 0
          then go to L7643
        if 0 = s 7
          then go to L7516
        c + 1 -> c[p]
L7516:  p <- 10
        c - 1 -> c[s]
        shift left a[x]
        shift left a[x]
        if c[p] # 0
          then go to L7532
        if a[xs] # 0
          then go to L7535
        c + 1 -> c[m]
        if 1 = s 7
          then go to L7542
        go to L7546

L7532:  if 1 = s 7
          then go to L7546
        go to L7544

L7535:  if 0 = s 7
          then go to L7545
        c + 1 -> c[p]
        p <- 9
        go to L7545

L7542:  p <- 9
        load constant 1
L7544:  p <- 7
L7545:  c + 1 -> c[p]
L7546:  c -> register 15
        shift right c[wp]
        c + 1 -> c[s]
        p <- 2
L7552:  c - 1 -> c[s]
L7553:  p + 1 -> p
        shift left a[wp]
        if c[s] # 0
          then go to L7552
        if c[xs] = 0
          then go to L7563
        c - 1 -> c[xs]
        if n/c go to L7553
L7563:  a exchange b[wp]
        register -> c 15
        go to L7574

L7566:  p <- 1
        a exchange c[x]
        shift left a[wp]
        p <- 0
        c -> a[p]
        a exchange c[x]
L7574:  c -> register 15
        c -> a[x]
        p <- 7
L7577:  shift right c[w]
        p - 1 -> p
        if p # 0
          then go to L7577
        decimal
        if b[m] = 0
          then go to L7643
        a - 1 -> a[xs]
        a -> b[x]
        if c[xs] = 0
          then go to L7615
        0 -> c[xs]
        0 - c -> c[x]
        c - 1 -> c[x]
L7615:  if a[xs] # 0
          then go to L7620
        go to L7622

L7620:  0 -> a[xs]
        0 - c -> c[x]
L7622:  a + c -> a[x]
        a exchange c[w]
        if a[xs] # 0
          then go to L7637
        if c[xs] = 0
          then go to L7637
        0 -> c[w]
        if b[xs] = 0
          then go to L7645
L7633:  b exchange c[w]
        0 -> s 12
        delayed rom @01		; 95C: f8 := 1, on to L0124 (as L7643)
        go to f8_set_124

L7637:  if b[xs] = 0
          then go to L7642
        0 - c -> c[x]
L7642:  b exchange c[x]
L7643:  delayed rom @00
        go to L0124

L7645:  c - 1 -> c[w]
        0 -> c[xs]
        b exchange c[s]
        go to L7633


S7651:  1 -> s 12
        if 0 = s 9		; stack lift from B if enabled
          then go to L7656
        b -> c[w]
        c -> stack
L7656:  1 -> s 9		; enable stack lift
        jsb get_reg_3f
        register -> c 14
        p <- 0
        load constant 1
        nop			; 95C: no pause flag (no digit entry
        nop			;   during a PAUSE on the 95C)
        nop
        if 1 = s 2		; running?
          then go to L7673
        go to L7672

L7671:  nop			; 95C: no pause flag
L7672:  c -> register 14
L7673:  0 -> c[w]
        0 -> s 3
        b exchange c[w]
        0 -> c[w]
        c + 1 -> c[xs]
        load constant 10
        p <- 5
        load constant 2
        load constant 2
        p <- 6
        return


get_reg_3f:
	p <- 1
        load constant 3
        c -> data address
        register -> c 15
        return


L7713:  if 0 = s 12
          then go to L7721
        jsb get_reg_3f
        p <- 10
        if c[p] # 0
          then go to L7727
L7721:  jsb S7651
        b exchange c[w]
        p <- 12
        load constant 1
        b exchange c[w]
        c - 1 -> c[s]
L7727:  p <- 5
        load constant 0
        load constant 0
        go to L7740

L7733:  if 1 = s 12
          then go to L7742
        jsb S7651
        p <- 11
L7737:  c + 1 -> c[p]
L7740:  c -> register 15
        go to L7643

L7742:  jsb get_reg_3f
        p <- 11
        if c[p] = 0
          then go to L7737
        go to L7740

L7747:  decimal
        if 0 = s 12
          then go to L7444
        jsb S7400
        if 1 = s 4
          then go to L7763
        b exchange c[w]
        if c[m] = 0
          then go to L7761
        0 - c - 1 -> c[s]
L7761:  b exchange c[w]
        go to L7643

L7763:  p <- 2
        c - 1 -> c[xs]
        if c[xs] = 0
          then go to L7771
        load constant 1
        go to L7574

L7771:  load constant 3
        go to L7574

L7773:  b -> c[w]
        c -> stack
        0 -> s 9		; disable stack lift
        delayed rom @00
        go to L0076


; ==================================================================
; Formerly 95cb1.asm (from 97b1.asm): bank 1
; ==================================================================

; HP-95C (reconstructed): NOT HP's ROM. HP's HP-95C ROM was never
; dumped. This is Nonpareil's reconstruction from HP's published handbooks
; (doc/native/hp95c-spec.md), derived from Eric Smith's HP-97 sources in
; ncd/67-97 (97b1.asm), whose copyright and licence it keeps.
; 97 ROM disassembly - bank 1
; Copyright 2007, 2008, 2009 Eric Smith <eric@brouhaha.com>
; $Id$
;

; External references:

; CRC flags:

	.bank 1
	.org @2000	; from ROM/RAM p/n 1818-0229
	.include "95c-search.asm"	; the label search (D40)
	.include "95c-stat.asm"		; L.R., y-hat, %Sigma, CLEAR Sigma (D41-D44)

; bank 1 page 1 (@2000-@3777): the 97's printer mnemonic engine (about 1K
; words of per-opcode tables and a converter) is gone: the 95C prints its own
; mnemonics (spec D31; the printer step of phase 4). Its entries, the bank 1
; twins of bank 0's toggles @3764, @3766 and @3775, are below; until that
; step they return an empty mnemonic, so the 97 print code prints none. The
; words @2000-@3757 are free (bank 1 page 1).

	.fillnop @3000
; pg_ins's end (95c-prog.asm): mark a successful insert for the PRGM-mode TRACE verification
; (0x30 C[13] = 2; consumed at L0125, which the 97 insert ends with), then back to bank 0.
pgi_mk:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address
	0 -> c[w]
	p <- 13
	load constant 2
	c -> data
	delayed rom @17
	go to b_ret
	.include "95c-push.asm"
	.include "95c-break.asm"
	.fillnop @3760
eng_empty: 0 -> c[w]		; @3760: C = all f: `pick print 6` and `pick print 3`
        c - 1 -> c[w]		;   of it send nothing
        return
	.fillnop @3765
        bank2 on		; @3765: from S3764 (the 97's opcode to mnemonic; now the error line SEE n):
				;   bank 2's @3766-@3767 go to lab_er (95c-lab.asm)
        nop
        go to eng_empty		; @3767: from L3766 (opcode to keycode digits)
; ------------------------------------------------------------------
; Bank switch entry points

        select rom @13 (L15771)	; from L3767

        select rom @13 (L15772)	; from L3770

        select rom @13 (L15773)	; from L3771 - key decode

        select rom @13 (L15774)	; from L3772 - WDATA

        select rom @13 (L15775)	; from L3773 (not used)

        select rom @13 (L15776)	; from L3774 - card inserted

        bank2 on		; @3776: from L3775 (the 97's mnemonic converter; now the label of a PRINT STACK/REG/SIGMA
				;   line): the overlay on, bank 2's @3777 and @4000 go to lab_main (95c-lab.asm)

        nop			; from L3776 (not used)

	.bank 1
; 95C: the 97's keyboard tables (@14000-@14643) are not used: the 95C's
; key decoder replaces them (95c-decode.asm). Their space holds the
; partitions (95c-prog.asm).
	.org @4000
	.include "95c-prog.asm"
	.fillnop @4644

; ------------------------------------------------------------------
; separate source file contains card reader code from
; 14644..15735.  Code in 67 and 97 is almost identical.
; ------------------------------------------------------------------

; 95C: no card reader. The 97 included its card reader code, 6797cr.asm,
; here (@14644-@15735). The 95C's key decoder uses part of the space:
; the key table in block @12 and the decoder in blocks @11 and @13.
	.include "95c-decode11.asm"	; @4644-
; Power-on, cold, continued (pw_cold): the 97's defaults (FIX 2; DEG, as
; the status is cleared), and SEE 1 (spec D17).
pw_c2:	0 -> c[w]
	p <- 7
	load constant 1
	load constant 2
	load constant 2
	load constant 2
	c -> register 14
	0 -> c[w]
	p <- 9
	load constant 1
	c -> register 11
	clear status
	delayed rom @02
	go to see_x

; JUMP X n (kd_jumpx, 95c-decode12.asm): X is the letter chosen, in s4 (1)
; and s7 (2). Turn it into k = X - (this program) mod 4, in the same flags,
; so that k = 0 (its own program) is stored as GTO n. A leaf; does not touch
; A. (jx_a and jx_b, the flag steps, are at the end of 95c-prog.asm.)
jx_rel:	p <- 1
	load constant 3
	c -> data address
	register -> c 10	; C[12] = this program
jx_l:	p <- 12
	if c[p] = 0
	  then go to jx_e
	c - 1 -> c[p]
	if 0 = s 4		; k - 1 mod 4 in (s7 s4)
	  then go to jx_a
	0 -> s 4
	go to jx_l
jx_e:	return
	.fillnop @5000
	.include "95c-keys.asm"		; @5000- (generated)
	.include "95c-decode12.asm"
pg_push: delayed rom @06
        go to pg_push_frame

; Power-on, warm (pg_pwr, 95c-prog.asm): the trig mode back from 0x3e C[3]
; (trg_sv, 95c.asm: 0 DEG, 1 RAD, 2 GRD), then the main loop. Block 3 is
; selected.
pw_trg:	register -> c 14
	p <- 3
	if c[p] = 0
	  then go to pwt_on
	c - 1 -> c[p]
	if c[p] = 0
	  then go to pwt_rd
	1 -> s 14
	go to pwt_on
pwt_rd:	1 -> s 0
pwt_on:	delayed rom @00
	go to L0074

; SST and R/S (RUN) at the last step, after it ran: on from step 000
; (pg_at0's pa_r, 95c-run.asm, says why). SST stops there; R/S goes on to
; step 1, as from step 000. Returns to pg_at0's caller.
pa_w:	register -> c 10
	c -> a[w]		; A[x] = the last step's PC
	register -> c 13
	a - c -> a[x]
	if a[x] # 0
	  then go to pa_x	; not the last step
	c -> a[w]		; A = the PC register
	0 -> c[w]
	c -> data address
	register -> c 10	; 0x0a: the PC of the step that ran last
	a - c -> c[x]
	if c[x] # 0
	  then go to pa_s	; the last step has not run
	delayed rom @10
	jsb pg_sel		; block 3 again
	register -> c 10	; to step 000
	shift right c[w]
	shift right c[w]
	shift right c[w]
	a exchange c[x]
	a exchange c[w]
	c -> register 13
	if 1 = s 1
	  then go to pw_ss	; SST: stays at step 000
	delayed rom @10		; R/S: on from the top,
	jsb pc_next		;   step 1, as pg_at0 does from step 000
	c -> register 13
pw_ss:	0 -> s 1		; SST: shown while held, nothing runs (R/S: s1 is 0)
	return
pa_s:	delayed rom @10
	jsb pg_sel
pa_x:	return
	.fillnop @5400
	.include "95c-decode.asm"	; @5400-
	.include "95c-run.asm"		; (on into the free @5736-@5770 below)

; CLEAR A-D (action 14-17 in C[1:0]): in RUN it only cancels the g (OH PDF
; 129); in PRGM bank 2 clears the program (95c-clr.asm, through the gate
; b2_gate), and the pointer at its marker is shown, as BST shows a step.
kd_clr:	if 0 = s 11
	  then go to kd_cancel
	jsb kd_zs
	0 -> s 13
	delayed rom @14
	jsb b2_gate
	0 -> c[w]
	delayed rom @00
	go to L0044

; ------------------------------------------------------------------
; hardware keycode to opcode mapping
; ------------------------------------------------------------------

; Hardware keycodes are 0xYZ where Y is 0, 1, 4, or 8 and Z is 1..e.

; Move the high digit of the hardware keycode from C[2] to C[0].
; Leave the low digit in C[1] unchanged.

; 95C: the 97's keycode conversion and table dispatch (@15736-@15770) are
; not used (kd95). Free.
	.fillnop @5771

; ------------------------------------------------------------------
; Entry points from bank 0 by way of bank 1 quad 1:

L15771: nop
L15772: go to L15774		; from L3770 (card inserted: an error)

L15773: go to L15776		; from L3771 - key decode: the 95C's (kd95)

L15774: delayed rom @02		; from L3772 - WDATA. 95C: no card reader,
L15775: go to err0		;   so W/DATA and a card insertion cannot
				;   happen; error if they ever did
L15776: delayed rom @13		; from L3774 (card inserted, which cannot
        go to kd95		;   happen) and L15773: the key decoder


; ==================================================================
; HP-95C additions: bank 1, @6000-@7777 (a ROM the 97 does not have)
; ==================================================================

	.bank 1

; The PRGM-RUN and MAN-TRACE-NORM switches reach the ACT key scanner, as
; the 92's do (ncd/95c/95c.ncd.tmpl). With s0 set, the scanner reports
; PRGM*4 + mode, mode MAN 1, TRACE 2, NORM 3, and keys -> rom address
; jumps to that offset in the current 256-word block. Offsets 0 and 4
; never occur. Each question has its own table at a block start; each
; helper sets s3 to the answer and leaves s0 as it found it: s0 is the
; RAD flag (op_rad). s15, which the ACT sets while s0 is 1, is only used
; by held_wait, which clears s0 and s15 first. Callers are in page 0 (via sw_prgm, sw_man,
; sw_ntrace @7421-@7425), so the return selects bank 0 again.

	.org @6000		; s3 := PRGM
        nop
        go to sw_pg0		; RUN, MAN
        go to sw_pg0		; RUN, TRACE
        go to sw_pg0		; RUN, NORM
        nop
        go to sw_pg1		; PRGM, MAN
        go to sw_pg1		; PRGM, TRACE
        go to sw_pg1		; PRGM, NORM
sw_pg:  0 -> s 3		; s3: s0 (the RAD flag) is set
        if 0 = s 0
          then go to sw_pgk
        1 -> s 3
sw_pgk: 1 -> s 0
        keys -> rom address
sw_pg1: if 1 = s 3
          then go to sw_pgr1
        0 -> s 0
sw_pgr1: 1 -> s 3
        return
sw_pg0: if 1 = s 3
          then go to sw_pgr0
        0 -> s 0
sw_pgr0: 0 -> s 3
        return

; Bank 2 (D28): a helper in bank 1 enters it with "bank2 on", the bank 2 words
; that share the next addresses run, "bank2 off" leaves, and the next bank 1
; word returns. The overlay never touches the bank bit, so the caller is back
; in bank 1. This one is the pattern's first user, and the test of it
; (tests/hp95c.c): bank 2's body leaves C = 9 (b2_probe_body, below).
b2_gate: bank2 on		; @6030; the next fetch is bank 2's @6031
	delayed rom @04		; @6031: the twin of bank 0's g_scn @6030 (the label search;
	go to scan		;   with the overlay off bank 1's @6031 runs; bank 2 shadows it when on)
	delayed rom @06           ; @6033: bank 0 g_break enters here
	go to break_state
        return			; @6035: bank 2's "bank2 off" at @6034 continues here
	.fillnop @6040
	.include "95c-keyh14.asm"
	.fillnop @6400

	.org @6400		; s3 := MAN
        nop
        go to sw_mn1		; RUN, MAN
        go to sw_mn0		; RUN, TRACE
        go to sw_mn0		; RUN, NORM
        nop
        go to sw_mn1		; PRGM, MAN
        go to sw_mn0		; PRGM, TRACE
        go to sw_mn0		; PRGM, NORM
sw_mn:  0 -> s 3		; s3: s0 (the RAD flag) is set
        if 0 = s 0
          then go to sw_mnk
        1 -> s 3
sw_mnk: 1 -> s 0
        keys -> rom address
sw_mn1: if 1 = s 3
          then go to sw_mnr1
        0 -> s 0
sw_mnr1: 1 -> s 3
        return
sw_mn0: if 1 = s 3
          then go to sw_mnr0
        0 -> s 0
sw_mnr0: 0 -> s 3
        return
; kd_gto (95c-decode17.asm): GTO n, GTO A-d and, in state 22 (s10), GTO . X: the pointer to the
; program's top, which in PRGM mode must not be inserted (OH PDF 137): the step is executed, and the
; idle loop, finding PRGM with s11 clear, shows the step again (L0277)
kd_gto15: delayed rom @17
        jsb kd_cls
        if 0 = s 10
          then go to kd_gx2
        0 -> s 11
kd_gx2:  delayed rom @17
        go to kd_t2
	.fillnop @6440
	.include "95c-keyh15.asm"
	.fillnop @7000

	.org @7000		; s3 := not TRACE
        nop
        go to sw_nt1		; RUN, MAN
        go to sw_nt0		; RUN, TRACE
        go to sw_nt1		; RUN, NORM
        nop
        go to sw_nt1		; PRGM, MAN
        go to sw_nt0		; PRGM, TRACE
        go to sw_nt1		; PRGM, NORM
sw_nt:  0 -> s 3		; s3: s0 (the RAD flag) is set
        if 0 = s 0
          then go to sw_ntk
        1 -> s 3
sw_ntk: 1 -> s 0
        keys -> rom address
sw_nt1: if 1 = s 3
          then go to sw_ntr1
        0 -> s 0
sw_ntr1: 1 -> s 3
        return
sw_nt0: if 1 = s 3
          then go to sw_ntr0
        0 -> s 0
sw_ntr0: 0 -> s 3
        return
h_psh:	delayed rom @12		; (twin @7361) GSB n: push, back to bank 0
	jsb pg_push
	delayed rom @17
	go to b_ret
h_jmp:	delayed rom @11		; (twin @7362)
	go to pg_jmp
h_pwr:	delayed rom @10		; (twin @7363)
	go to pg_pwr
	.fillnop @7040
	.include "95c-decode16.asm"
	.include "95c-keyh16.asm"	; (generated for @7300-@7377; it follows the decoder)
	.fillnop @7351
	bank3 on		; @7351: twin of g_prt: the bank 3 overlay on; bank 3's @7352 goes to prt_main
	bank2 on		; @7352: twin of g_dsp: the overlay on; bank 2's @7353 goes to dsp_main
	go to h_run		; @7353: twins of g_run ...
	go to h_rtn
	go to h_gto
	go to h_cal
	go to h_at0
	go to h_crs		; @7360: ... g_crs
	go to h_psh		; @7361: g_psh
	go to h_jmp		; @7362: g_jmp
	go to h_pwr		; @7363: g_pwr
h_run:	delayed rom @13
	go to pg_run
h_rtn:	delayed rom @13
	go to pg_rtn
h_gto:	delayed rom @11
	go to pg_gto
h_cal:	delayed rom @11
	go to pg_cal
h_at0:	delayed rom @13
	go to pg_at0
h_crs:	delayed rom @13
	go to pg_crs

; Power-on, cold (pg_pwr): all memory cleared, the signature, then pw_c2
; (block @11): FIX 2, DEG, SEE 1. Block 3 selected; decimal.
pw_cold: 0 -> c[w]		; blocks 3, 2, 1, 0
	p <- 1
	load constant 3
	p <- 1
pwc_1:	c -> data address
	clear data registers
	c - 1 -> c[p]
	if n/c go to pwc_1
	p <- 1
	load constant 3
	c -> data address
	0 -> c[w]
	c - 1 -> c[m]
	c -> register 1		; the signature, A's length 0
	delayed rom @11
	go to pw_c2
	.fillnop @7422

; Bank 1 twins of the bank 0 entries sw_prgm, sw_man, sw_ntrace.
        delayed rom @14
        go to sw_pg
        delayed rom @15
        go to sw_mn
        delayed rom @16
        go to sw_nt
        nop			; @7430
        go to h_inc		; @7431: twin of g_inc
        go to h_ins		; @7432: twin of g_ins
        nop			; @7433
        nop			; @7434
b_ret:  bank toggle		; @7435: return to the caller, in bank 0
b_inc97: bank toggle		; @7436: the 97's incpc, in bank 0

; The rest of the key decoder (95c-decode.asm): the action table, the
; prefixes and the operand states.
	.include "95c-decode17.asm"	; @7440-

; 95C: from the twins above to the partitions (95c-prog.asm, block @10)
h_inc:	delayed rom @10
	go to pg_inc
h_ins:	delayed rom @11
	go to pg_ins

	.fillnop @10000		; free for the 95C's own microcode


; ==================================================================
; HP-95C bank 2 (D28): reached with "bank2 on" only
; ==================================================================

	.bank 2
	.include "95c-dtab.asm"	; page 1 and @6000-@6377, and the first stage @7000-@7036
				; (GENERATED from 95c-steps.tsv by tools/gen_95c_dtab.py)

	.org @6030		; the gate b2_gate (bank 1 @6030, bank2 on) and the exit
	nop			; @6030 (bank 1's bank2 on)
	delayed rom @17		; @6031: CLEAR A-D (95c-clr.asm)
	go to pg_clr
	nop			; @6033
b2_exit: bank2 off		; @6034, back to bank 1, whose @6035 is a return
	nop			; @6035

	.include "95c-dsp.asm"	; @7037- the PRGM step display (dsp_main)
	.fillnop @7353
	go to dsp_main		; @7353: bank 1's @7352 (bank2 on) came here
	.fillnop @7400

	.include "95c-clr.asm"	; block @17: CLEAR A-D
	.fillnop @10000

	.org @6412		; block @15: CLEAR's copies of the partitions' leaf helpers
	.include "95c-clrlib.asm"
	.fillnop @7000
	.org @3766		; (reserved in the display table) bank 1's @3765 (bank2 on): the error line
	delayed rom @10
	go to lab_er
	.org @3777		; (reserved in the display table) bank 1's @3776 (bank2 on) continues here: the label
				;   code of PRINT STACK/REG/SIGMA
	delayed rom @10
	.include "95c-lab.asm"	; bank 2 page 2 (GENERATED by tools/gen_95c_lab.py)

; ==================================================================
; HP-95C bank 3 (D36), pages 1 and 3: the printer. Reached with "bank3 on" only,
; through the gate g_prt (bank 0 @7350, bank 1 @7351).
; ==================================================================

	.bank 3
	.include "95c-ptab.asm"	; the mnemonic handlers (blocks @04-@07, @14, @15, @17) and the
				; first stage @7000-@7044 (GENERATED by tools/gen_95c_ptab.py)
	.org @6034
b3_exit: bank3 off		; @6034: back to bank 1, whose @6035 is a return
	.include "95c-prt.asm"	; block @16 from @7045: the line builder and PRINT A-D
pt_in1:	delayed rom @12		; (@7347-@7350, free after the builder) mode 5: the insert's verification
	go to pt_ins
pl_jph:	delayed rom @12		; the listing's JUMP hook, in place of pl_ds's first instruction
	jsb pl_jpq
	p <- 12
	if a[p] # 0
	  then go to pl_nm	; printed: on to the step number
	0 -> c[w]
	go to pl_ds1
	.fillnop @7352
	if p = 3		; @7352: bank 1's @7351 (bank3 on) came here. P = the mode: 3 a TRACE
	  then go to pt_trace	;   line for the PC, 4 a NORM symbol for the step in A[1:0], else the listing
	if p = 4
	  then go to pt_nm1
	if p = 5
	  then go to pt_in1
	go to prt_main
; TRACE: the one line of the step at the PC (0x3d), as the listing prints it; B (the 97's X) is
; kept in 0x3b and M1 (the step the 97 executes next) is not touched.
pt_trace: jsb pl_s30
	b -> c[w]
	c -> register 11
	register -> c 13	; C[2:0] = the PC (the rest of 0x3d is not looked at)
	p <- 13
	load constant 1		; C[13] = 1: one line only
	c -> a[w]
	go to pl_wr
pt_nm1:	delayed rom @12
	go to pt_norm
pl_endt: jsb pl_s30
	register -> c 11
	b exchange c[w]		; B := the saved
	delayed rom @14
	go to b3_exit
	.fillnop @7400

; page 2 of bank 3 (@4000-@5777): the printer's helpers and the NORM keys (95c-prt5.asm)
	.org @4000
	.include "95c-prt5.asm"
