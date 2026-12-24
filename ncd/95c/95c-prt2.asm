; HP-95C (reconstructed): the printer's step number (D34-D36).
; ROM bank 3, page 2 block @12 (95c-prt5.asm): the
; leaf pl_num called by the line builder (95c-prt.asm): C[x] := the number of
; steps from the step 000 of the program (0x3a C[5:3]) to the PC in 0x30 C[x], BCD
; (the display builder's count, 95c-dsp.asm, which has the reasoning); uses A, B, C.

pl_num:	0 -> c[w]
	p <- 1
	load constant 3
	c -> data address	; 0x30
	data -> c
	if c[x] # 0
	  then go to pn_1
	p <- 2
	load constant 7
	load constant 2
	load constant 15
pn_1:	c -> a[x]
	a -> b[x]		; B[x] = the PC (000 as step 7 of register 2f)
	register -> c 10
	shift right c[w]
	shift right c[w]
	shift right c[w]
	if c[x] # 0
	  then go to pn_2
	p <- 2
	load constant 7
	load constant 2
	load constant 15
pn_2:	c -> a[x]
	p <- 1
	a - b -> a[wp]
	0 -> c[w]
pn_q:	p <- 1
	if a[wp] # 0
	  then go to pn_q1
	go to pn_q9
pn_q1:	decimal
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	c + 1 -> c[x]
	binary
	a - 1 -> a[wp]
	nop
	go to pn_q
pn_q9:	p <- 2
pn_p0:	if a[p] # 0
	  then go to pn_p1
	go to pn_p9
pn_p1:	decimal
	c + 1 -> c[x]
	binary
	a - 1 -> a[p]
	nop
	go to pn_p0
pn_p9:	p <- 2
	a exchange b[p]
pn_m0:	if a[p] # 0
	  then go to pn_m1
	go to pn_m9
pn_m1:	decimal
	c - 1 -> c[x]
	binary
	a - 1 -> a[p]
	nop
	go to pn_m0
pn_m9:	return
	

