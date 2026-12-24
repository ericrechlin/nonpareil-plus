; Parts from 97.asm (ncd/67-97), Copyright 2007, 2008, 2022 Eric Smith <spacewar@gmail.com>
; HP-95C (reconstructed): the printer's line builder and PRINT A-D
; (spec D34-D36). ROM bank 3 (D36), block @16: the first stage of the
; mnemonic table (95c-ptab.asm, generated) is @7000-@7044, this from @7045.
;
; PRINT A, b, C, d (kd_prt, bank 1 block @11) calls it through the gate g_prt
; (bank 0 @7350 toggle, bank 1 @7351 bank3 on, bank 3 @7352 go to prt_main) with
; C[1:0] = 10-13 (the key's action). It lists that program from the current step
; if it is the current program, else from its step 000, to its last step, one line
; per step, left-justified, `A-001 X2` (the marker `A-000 LBLA`):
;     8 blanks, the mnemonic's six columns (95c-ptab.asm), a blank, the step
;     number's three digits, '-', the program's letter,
; sent right to left as the printer wants (spec D34).
; The step number is the display builder's
; (95c-dsp.asm) counted from the program's step 000. A key aborts, as in the 97.
;
; Registers: A, B, C, P, s3 (printer waits), s5 (an operand follows the mnemonic,
; set by its handler), s6 (the operand is a letter: the marker); the data address
; (0x30: the step's PC, 0x3b: this program's 0x3a, restored at the end); M1 keeps
; the caller's B. Nothing here calls page 0 (that would put the bank bit back to
; 0): the printer waits are inline loops, and bank 1 page 2's leaf helpers pg_cache
; and pc_next are called (bank 3 has no chip on page 2). Return stack: the gate is
; one level, everything else a leaf.

	.org @7045

pl_s30:	0 -> c[w]		; data address 0x30 (block 3, register 0), leaf
	p <- 1
	load constant 3
	c -> data address
	return

pw_h:	0 -> s 3		; wait for the printer's home (a line is done), leaf
pw_h1:	pick print home?
	if 0 = s 3
	  then go to pw_h1
	return
pw_c:	0 -> s 3		; wait until the printer takes characters, leaf
pw_c1:	pick print cr?
	if 0 = s 3
	  then go to pw_c1
	return

pl_lt:	register -> c 10	; prints the program's letter (0x3a selected, the wait done), leaf
	c -> a[w]
	rotate left a
	rotate left a		; A[0] = the program
	0 -> c[w]
	c - 1 -> c[w]
	p <- 0
	load constant 10
	p <- 0
	a + c -> c[p]
	pick print 0
	return

pr_getinst: c -> a[x]		; the 97's get_inst: A[1:0] := the byte at the PC in C
	c -> data address
	data -> c
	a exchange c[w]
pr_g1:	rotate left a
	rotate left a
	c - 1 -> c[xs]
	if n/c go to pr_g1
	return

pm_x:	0 -> a[xs]		; the byte in A[1:0]: through the table (95c-ptab.asm); the
	a -> rom address	;   handler returns C = the mnemonic's pick print 6 word

prt_main: binary
	p <- 0
	0 -> a[w]
	c -> a[p]		; A[0] = the program (0-3)
	b exchange c[w]
	m1 exchange c		; M1 = the caller's B
	jsb pl_s30
	register -> c 10
	c -> register 11	; 0x3b := 0x3a (the current program, its step 000 and last step)
	p <- 12
	0 -> c[p]
pl_p:	p <- 0
	if a[p] # 0
	  then go to pl_p1
	go to pl_p9
pl_p1:	a - 1 -> a[p]
	p <- 12
	c + 1 -> c[p]
	p <- 0
	go to pl_p
pl_p9:	c -> register 10	; this program := the one to list (0x3b has the old)
	delayed rom @10
	jsb b3_cache		; its step 000 (0x3a C[5:3]) and last step (C[2:0])
	jsb pl_s30
	register -> c 11
	c -> a[w]		; A[12] = the current program
	register -> c 10
	p <- 12
	a - c -> a[p]		; A[12] = 0 if it is the one to list
	if a[p] # 0
	  then go to pl_pc0
	register -> c 13	; the current step
	go to pl_st
pl_pc0:	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]	; C[2:0] = its step 000
pl_st:	c -> a[w]
	0 -> a[s]		; A[13] = 0: the listing (1 is one line only: TRACE, pt_trace)
pl_wr:	jsb pl_s30
	a exchange c[w]
	c -> data		; 0x30 := the first PC to print

; ---- one line: the step at the PC in 0x30
pl_lp:	delayed rom @13
	go to pl_prepare
pl_ready: data -> c
	c -> a[x]		; A[x] = the PC
	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]	; C[x] = its step 000
	a - c -> c[x]
	if c[x] = 0
	  then go to pl_mk	; the marker: A-000 LBLA
	jsb pl_s30
	data -> c
	jsb pr_getinst		; A[1:0] = the step's byte
	0 -> c[w]		; A := the byte alone (A[13] = 0: the digit is the operand)
	a exchange c[x]
	a exchange c[w]
	go to pl_ds
pl_mk:	0 -> c[w]
	p <- 1
	load constant 15
	load constant 0
	p <- 13
	load constant 1
	a exchange c[w]		; A[1:0] = f0: LBL n, whose operand is the letter; A[13] = 1
pl_ds:	go to pl_jph		; A JUMP step prints its target program's letter (95c-prt5.asm, pl_jpq)
pl_ds1:	c - 1 -> c[w]		; C = all f
	jsb pm_x		; C = the handler's word, left-justified, the digit in it
	p <- 13
	if a[p] # 0		; A[13] = 1: the marker, whose digit is the letter
	  then go to pl_mq
pl_ln:	delayed rom @11
	jsb sc_len		; P = L, the characters of the word; B = the word
	jsb pw_h
	delayed rom @10
	jsb pl_pad14		; 14 - L blanks: the line is left-justified
	jsb pw_c
	b exchange c[w]
	pick print 6		; the mnemonic, as the book prints it after "A-001 "
pl_nm:	delayed rom @13		; the program-relative step number saved in 0x30
	jsb pl_cached		; cached before the first printer write
	c -> a[x]		; C := the print 3 word 'blank, u, t, h, -', f's above
	p <- 3
	shift left a[wp]	; A[3:1] = h, t, u
	0 -> c[w]
	c - 1 -> c[w]
	a exchange c[wp]
	p <- 4
	load constant 11
	p <- 0
	load constant 14
	jsb pw_c
	pick print 3
	jsb pl_s30		; the program's letter, print 0
	jsb pw_c
	jsb pl_lt
	; on: the last step? a key?
	jsb pl_s30
	register -> c 10
	c -> a[w]		; A[x] = the last step
	jsb pl_s30
	data -> c
	p <- 13
	if c[p] # 0		; C[13] = 1: TRACE, this one line only
	  then go to pl_endt
	a - c -> a[x]		; (C stays the PC, for pc_next)
	if a[x] # 0
	  then go to pl_nx
	go to pl_end
pl_nx:	0 -> s 3
	pick key?
	if 1 = s 3
	  then go to pl_end
	delayed rom @10
	jsb b3_next		; C[x] = the next step (bank 3 page 2: b3lib)
	c -> a[w]
	jsb pl_s30
	a exchange c[w]
	c -> data
	go to pl_lp

pl_end:	jsb pl_s30
	register -> c 11
	c -> register 10	; 0x3a as it was
	m1 -> c
	b exchange c[w]		; B = the caller's
	0 -> c[w]
	delayed rom @14
	go to b3_exit
pl_mq:	delayed rom @10		; the marker: the letter into the word (block 3 is selected), then as any line
	jsb pl_mkp
	go to pl_ln
