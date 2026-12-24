; Parts from 97.asm (ncd/67-97), Copyright 2007, 2008, 2022 Eric Smith <spacewar@gmail.com>
; HP-95C (reconstructed): the PRGM-mode step display (the
; handbook's A-001 35 0, OH PDF 107-112). ROM bank 2 (spec D28), block @16
; from @7037, with the first stage of its table (95c-dtab.asm, generated)
; at @7000-@7036 and its handlers in bank 2 pages 1 and 3.
;
; L0540 (bank 0, page 0) calls it with jsb g_dsp: bank 0's g_dsp toggles to
; bank 1, whose twin turns the bank 2 overlay on, and bank 2's @7353 goes to
; dsp_main. The step is shown as the program's letter, '-', the step number
; within the program (000 at its marker), and the step's keycodes in up to
; three fields, right-justified:
;     A-001   35   0      C-012 62 63 d5      A-000   1b1   A  (its marker)
; (the Topcat display's digit A[2], the exponent sign, can only show a '-',
; so no field uses it)
; dsp_main leaves A = the display digits and C = the flags (C[12] = 2: the
; '-'), as the 97's display code did, and returns through bank 2's
; "bank2 off" (b2_exit), which falls into bank 1's return to L0540, which
; goes on to the 97's display tail.
;
; Registers: A, B, C and P, and the data address; the 97's M1 is the
; caller's, and B (X, through the display) is kept in 0x30 and returned. Stack: L0540's return is one level; nothing here calls
; more than one level deep, and the table's handlers jump, they do not call.
; This block does not call the 97's page 0: a call there puts the bank bit
; back to 0 (the CPU leaves bank 1 below @2000), and b2_exit's return is
; bank 1's.
;
; The program: 0x3a C[12] (0 A ... 3 d), the PC of its step 000 in 0x3a
; C[5:3]; the step number is the steps from there to the PC (97 layout:
; step i is register 2f - (i-1) div 7, byte 6 - (i-1) mod 7, 000 before the
; first). The program's letter is the display digit 10 + program (A b C d: the
; character generator of 95c.ncd.tmpl).
;
; While the table's handler runs: A[2:1] the byte, A[13] and B[13] the program
; (0-3), B[11:9] the step number, C[8:0] = 15 (blank), binary arithmetic.

	.org @7037

; C[x] := the PC, with 000 (before the first step) as byte 7 of register 2f,
; which is how many steps apart two PCs are (7 per register). Leaf.
dsp_nrm: if c[x] # 0
	  then go to dsp_nr9
	p <- 2
	load constant 7
	load constant 2
	load constant 15
dsp_nr9: return

dsp_getpc: p <- 1		; C := the PC (the 97's getpc and get_inst,
	load constant 3		; copied: a call into page 0 would put the
	c -> data address	; bank bit back to 0). Leaves A[1:0] = the
	register -> c 13	; step's byte (A[13:2] other bytes).
	return

dsp_getinst: c -> a[x]
	c -> data address
	data -> c
	a exchange c[w]
dsp_gi1: rotate left a
	rotate left a
	c - 1 -> c[xs]
	if n/c go to dsp_gi1
	return

dsp_main: binary
	b exchange c[w]		; B = the PC, C = the caller's B (the 97 keeps X in B
	c -> a[w]		;   through its display; the tail wants it back)
	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address	; 0x30, the scratch register
	a exchange c[w]
	c -> data		; 0x30 := the caller's B
	b -> c[w]		; C = the PC
	jsb dsp_nrm		; C[2:0] = the PC
	c -> a[x]
	a -> b[x]		; B[2:0] = the PC
	register -> c 10	; 0x3a (block 3 is selected): the program, its step 000
	c -> a[w]
	shift right c[w]
	shift right c[w]
	shift right c[w]	; C[2:0] = the PC of step 000
	shift left a[w]		; A[13] = the program
	p <- 13
	a exchange b[p]		; B[13] = the program
	jsb dsp_nrm
	c -> a[x]		; A[2:0] = the PC of step 000
	p <- 1
	a - b -> a[wp]		; A[1:0] = registers apart, A[2] its byte
	0 -> c[w]		; C[2:0] := the step number, BCD
dsp_q:	p <- 1
	if a[wp] # 0
	  then go to dsp_q1
	go to dsp_q9
dsp_q1:	decimal
	c + 1 -> c[x]		; seven steps a register
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	binary
	a - 1 -> a[wp]
	nop
	go to dsp_q
dsp_q9:	p <- 2
dsp_p0:	if a[p] # 0		; + the byte position of step 000
	  then go to dsp_p1
	go to dsp_p9
dsp_p1:	decimal
	c + 1 -> c[x]
	binary
	a - 1 -> a[p]
	nop
	go to dsp_p0
dsp_p9:	p <- 2
	a exchange b[p]		; A[2] = the PC's byte position
dsp_m0:	if a[p] # 0		; - the PC's
	  then go to dsp_m1
	go to dsp_m9
dsp_m1:	decimal
	c - 1 -> c[x]
	binary
	a - 1 -> a[p]
	nop
	go to dsp_m0
dsp_m9:	if c[x] = 0
	  then go to dsp_mk
	0 -> a[w]		; B[11:9] := the step number
	c -> a[x]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	shift left a[w]
	p <- 11
	a exchange b[wp]	; B[11:9] = the step number, B[8:0] = 0
	jsb dsp_getpc
	jsb dsp_getinst		; A[1:0] = the step's byte
	jsb dsp_x		; C[8:0] := the step's fields (the table)
	go to dsp_c

; A[1:0] = the byte. The table of high digits is at @7000: its entry jumps to
; a stub that puts the byte back in A[2:1] and jumps to the table of its block.
dsp_x:	0 -> a[xs]		; A[2:1] = the high digit
	p <- 13
	a exchange b[p]
	a -> b[p]		; A[13] = B[13] = the program
	p <- 8
	load constant 15	; C[8:0] := blank
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	a -> rom address

; the marker: A-000   1b1   A (the 7-segment display shows 'lbl' as 1b1)
dsp_mk:	p <- 11
	0 -> b[wp]		; B[11:9] = 000
	0 -> a[w]
	p <- 13
	a exchange b[p]		; A[13] = the program
	a -> b[p]
	p <- 8
	load constant 15	; C[8:0] := blank
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	load constant 15
	p <- 5
	load constant 1
	load constant 11
	load constant 1		; C[5:3] = 1b1 (A[2] can only show a '-')
	p <- 13
	load constant 10
	p <- 13
	a + c -> a[p]		; A[13] = the letter
	rotate left a		; A[0] = the letter
	p <- 0
	a exchange c[p]		; C[0] = the letter

; C[8:0] = the fields, B[13] the program, B[11:9] the step number
dsp_c:	0 -> a[w]
	p <- 8
	c -> a[wp]
	0 -> c[w]
	p <- 13
	load constant 10
	load constant 2
	a + c -> a[w]		; A[13:12] = 10, 2 (the '-' needs a digit of 2 or more)
	p <- 12
	0 -> b[p]
	a + b -> a[w]		; + the program, the step number
	a exchange b[w]		; B = the digits
	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address	; 0x30
	data -> c		; C = the caller's B
	b exchange c[w]		; B = the caller's B, C = the digits
	a exchange c[w]		; A = the digits
	0 -> c[w]
	p <- 12
	load constant 2		; C[12] = 2, the '-'
	delayed rom @14
	go to b2_exit
