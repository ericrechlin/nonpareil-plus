; HP-95C (reconstructed) key decoder, part 3: bank 1 block @17 (@7440-):
; the action table, the prefixes and the operand states. See 95c-decode.asm.

	.fillnop @7440		; the action table: offset = 0x20 + action
	go to o_cancel		; 00 no function
	go to kd_setf		; 01 f
	go to kd_setg		; 02 g
	go to kd_setsto		; 03 STO
	go to kd_setrcl		; 04 RCL
	go to kd_setgto		; 05 GTO
	go to kd_setgsb		; 06 GSB
	go to a_sst		; 07 SST
	go to kd_setlbl		; 08 LBL
	go to kd_setfix		; 09 FIX
	go to kd_setsci		; 0a SCI
	go to kd_seteng		; 0b ENG
	go to a_bst		; 0c BST
	go to a_del		; 0d DELETE
	go to kd_setjmp		; 0e JUMP
	go to a_clx		; 0f CLx: a step, with the 97's s3 rule
	go to a_prt		; 10 PRINT A
	go to a_prt		; 11 PRINT b
	go to a_prt		; 12 PRINT C
	go to a_prt		; 13 PRINT d
	go to a_clr		; 14 CLEAR A
	go to a_clr		; 15 CLEAR b
	go to a_clr		; 16 CLEAR C
	go to a_clr		; 17 CLEAR d
	go to a_eex		; 18 EEX
	go to a_chs		; 19 CHS

; bridges to the keyboard actions in block @11
a_sst:	delayed rom @11
	go to kd_sst
a_bst:	delayed rom @11
	go to kd_bst
a_del:	delayed rom @11
	go to kd_del
a_prt:	delayed rom @11
	go to kd_prt
a_clr:	delayed rom @13		; (kd_clr: block @13, @5757-)
	go to kd_clr
a_clx:	delayed rom @11
	go to kd_clx
a_eex:	delayed rom @11
	go to kd_eex
a_chs:	delayed rom @11
	go to kd_chs

; ---- prefixes: clear the state, set the new one, wait for the next key
kd_setf:	delayed rom @13
	jsb kd_zs		; 1
	1 -> s 4
	delayed rom @13
	go to kd_pfx
kd_setg:	delayed rom @13
	jsb kd_zs		; 2
	1 -> s 6
	delayed rom @13
	go to kd_pfx
kd_setsto:	delayed rom @13
	jsb kd_zs		; 3
	1 -> s 4
	1 -> s 6
	delayed rom @13
	go to kd_pfx
kd_setrcl:	delayed rom @13
	jsb kd_zs		; 4
	1 -> s 7
	delayed rom @13
	go to kd_pfx
kd_setfix:	delayed rom @13
	jsb kd_zs		; 11
	1 -> s 4
	1 -> s 6
	1 -> s 8
	delayed rom @13
	go to kd_pfx
kd_setsci:	delayed rom @13
	jsb kd_zs		; 12
	1 -> s 7
	1 -> s 8
	delayed rom @13
	go to kd_pfx
kd_seteng:	delayed rom @13
	jsb kd_zs		; 13
	1 -> s 4
	1 -> s 7
	1 -> s 8
	delayed rom @13
	go to kd_pfx
kd_setgto:	delayed rom @13
	jsb kd_zs		; 14
	1 -> s 6
	1 -> s 7
	1 -> s 8
	delayed rom @13
	go to kd_pfx
kd_setgsb:	delayed rom @13
	jsb kd_zs		; 15
	1 -> s 4
	1 -> s 6
	1 -> s 7
	1 -> s 8
	delayed rom @13
	go to kd_pfx
kd_setlbl:	delayed rom @13
	jsb kd_zs		; 16
	1 -> s 10
	delayed rom @13
	go to kd_pfx
kd_setjmp:	delayed rom @13
	jsb kd_zs		; 17
	1 -> s 4
	1 -> s 10
	delayed rom @13
	go to kd_pfx


; ---- operand states with a class table (block @16: offset 0x20 + 16 *
; table + class; STO 0, RCL 1, GTO 2, GSB 3, JUMP 4)
kd_sto:	jsb kd_cls
	go to kd_t
kd_rcl:	jsb kd_cls
	go to kd_t1
kd_gto:	delayed rom @15		; GTO n, GTO A-d, and (state 22) GTO . X: kd_gto15 (95c.asm, bank 1 block @15)
	go to kd_gto15
kd_gsb:	jsb kd_cls
	go to kd_t3
kd_jump:	jsb kd_cls
	p <- 2
	a + 1 -> a[p]
kd_t3:	p <- 2
	a + 1 -> a[p]
kd_t2:	p <- 2
	a + 1 -> a[p]
kd_t1:	p <- 2
	a + 1 -> a[p]
kd_t:	p <- 2
	a + 1 -> a[p]
	a + 1 -> a[p]
	delayed rom @16
	a -> rom address

; A[2:1] := the key's class (C[9]); a key that is special alone (a prefix)
; cancels instead
kd_cls:	p <- 8
	if c[p] # 0
	  then go to o_cancel
	0 -> a[w]
	p <- 9
	a exchange c[p]
	shift right a[w]
	shift right a[w]
	shift right a[w]
	shift right a[w]
	shift right a[w]
	shift right a[w]
	shift right a[w]
	shift right a[w]	; (C[9] is now 0: the class moved to A)
	return

; the digit-only states: the key must be a digit. kd_digit leaves C = its
; byte 0x1d and A = the same.
kd_digit:
	p <- 9
	c - 1 -> c[p]
	if c[p] # 0
	  then go to o_cancel
	delayed rom @13
	jsb kd_take54
	c -> a[w]
	0 -> c[w]
	return

; C := A + the constant in C[1:0] (loaded by the caller after kd_digit), emit
kd_add:	a + c -> c[x]
	delayed rom @13
	go to kd_emit

kd_stoar:	jsb kd_digit		; STO+ (s4 s7) STO- (s6 s7) STOx (s4 s6 s7)
	p <- 1			;   STO/ (s8)
	if 1 = s 8
	  then go to kd_sar8
	if 0 = s 4
	  then go to kd_sarm
	if 1 = s 6
	  then go to kd_sarx
	load constant 11	; STO+ 0xb0
	go to kd_add
kd_sarm:	load constant 9		; STO- 0x90
	go to kd_add
kd_sarx:	load constant 13	; STOx 0xd0
	go to kd_add
kd_sar8:	load constant 7		; STO/ 0x70
	go to kd_add

kd_fix:	jsb kd_digit		; FIX 0x50
	p <- 1
	load constant 5
	go to kd_add
kd_lbl:	jsb kd_digit		; LBL 0xe0
	p <- 1
	load constant 14
	go to kd_add

; SCI and ENG: two runs, chosen by d >= 6 (d + 10 carries)
kd_sci:	jsb kd_digit
	p <- 0
	load constant 10
	p <- 0
	a + c -> c[p]		; d + 10: carry if d >= 6
	if n/c go to kd_sci1
	0 -> c[w]		; SCI 6-9: + 0x42
	p <- 1
	load constant 4
	load constant 2
	go to kd_add
kd_sci1:	0 -> c[w]		; SCI 0-5: + 0x5a
	p <- 1
	load constant 5
	load constant 10
	go to kd_add
kd_eng:	jsb kd_digit
	p <- 0
	load constant 10
	p <- 0
	a + c -> c[p]
	if n/c go to kd_eng1
	0 -> c[w]		; ENG 6-9: + 0xe4
	p <- 1
	load constant 14
	load constant 4
	go to kd_add
kd_eng1:	0 -> c[w]		; ENG 0-5: + 0x7a
	p <- 1
	load constant 7
	load constant 10
	go to kd_add


o_cancel:	delayed rom @13
	go to kd_cancel
o_emit:	delayed rom @13
	go to kd_emit
