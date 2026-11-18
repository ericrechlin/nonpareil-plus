; HP-95C (reconstructed) key decoder, part 4: bank 1 block @11 (@4644-@4777,
; the 97's card reader space): CLx and the keyboard actions. See 95c-decode.asm.

; CLx: s3 := digit entry or f8, the 97's rule (L14175, L15757), so that
; L1554 neither prints CLX nor clears f8
kd_clx:	delayed rom @13
	jsb kd_zs
	0 -> s 13
	0 -> s 3
	if 0 = s 12
	  then go to kd_clx1
	1 -> s 3
kd_clx1:	p <- 1
	load constant 3
	c -> data address
	register -> c 14
	p <- 1
	if c[p] = 0
	  then go to kd_clx2
	1 -> s 3
kd_clx2:	0 -> c[w]
	p <- 1
	load constant 3
	load constant 2
	delayed rom @13
	go to kd_emit3

; ---- keyboard actions (the 97's handlers for now; partitions later in
; phase 3 make them work on one program)
kd_sst:	delayed rom @13
	jsb kd_zs
	0 -> s 13
	0 -> c[w]
	delayed rom @00
	go to sst
kd_bst:	delayed rom @13
	jsb kd_zs
	0 -> s 13
	delayed rom @11		; at step 000 it stays (95c-prog.asm)
	go to pg_bst
kd_del:	if 0 = s 11		; DELETE in RUN only cancels the f
	  then go to k_cancel	;   (OH PDF 130)
	delayed rom @13
	jsb kd_zs
	0 -> s 13
	delayed rom @11		; this program shrinks (95c-prog.asm), then
	go to pg_del		;   the 97's delete
kd_prt:	delayed rom @13
	jsb kd_zs
	0 -> s 13
	delayed rom @03		; C[1:0] = 10-13: the program (95c-prt.asm, bank 3)
	go to prt_list
; CLEAR A-D in RUN only cancels the g (OH PDF 129). In PRGM it clears one
; program, moving the programs after it down (spec section 5, phase 4):
; bank 2 (95c-clr.asm), through the gate b2_gate.
	; (kd_clr is in block @13, after 95c-run.asm)


k_cancel:	delayed rom @13
	go to kd_cancel

; EEX: not printed as it is keyed (s3, L14267). CHS: not printed during digit
; entry (s3 = s12, L14314)
kd_eex:	0 -> c[w]
	p <- 1
	load constant 1
	load constant 13
	1 -> s 3
	delayed rom @13
	go to kd_emits
kd_chs:	0 -> c[w]
	p <- 1
	load constant 1
	load constant 12
	0 -> s 3
	if 0 = s 12
	  then go to kd_chs1
	1 -> s 3
kd_chs1:	delayed rom @13
	go to kd_emits
