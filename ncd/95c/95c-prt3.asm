; HP-95C (reconstructed): PRGM-mode TRACE verification of a keyed step (OH PDF 125 / p. 121).
; ROM bank 3, page 2 block @12 (95c-prt5.asm).
; pg_ins (bank 1) marks a successful insert with 0x30 C[13] = 2; the end of the insert
; (L0125 in 95c.asm) calls g_prt with P = 5 when the printer is at TRACE; if the mark is there
; it is cleared and the step at the PC (now stored) is printed as TRACE prints an executed
; step (pt_trace, 95c.asm), else nothing happens. Registers: C, P; the data address.

pt_ins:	delayed rom @16
	jsb pl_s30
	data -> c
	p <- 13
	c - 1 -> c[p]
	c - 1 -> c[p]
	if c[p] = 0
	  then go to pt_i1
	delayed rom @14
	go to b3_exit
pt_i1:	0 -> c[w]
	c -> data		; the mark is cleared
	delayed rom @16
	go to pt_trace
